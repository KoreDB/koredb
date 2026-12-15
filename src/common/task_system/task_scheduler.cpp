#include "common/task_system/task_scheduler.h"
#if defined(__APPLE__)
#include <pthread.h>

#include <pthread/qos.h>
#endif

using namespace koredb::common;

namespace koredb {
namespace common {

#ifndef __SINGLE_THREADED__

#if defined(__APPLE__)
TaskScheduler::TaskScheduler(uint64_t numWorkerThreads, uint32_t threadQos)
#else
TaskScheduler::TaskScheduler(uint64_t numWorkerThreads)
#endif
    : stopWorkerThreads{false}, nextScheduledTaskID{0} {
#if defined(__APPLE__)
    this->threadQos = threadQos;
#endif
    for (auto n = 0u; n < numWorkerThreads; ++n) {
        workerThreads.emplace_back([&] { runWorkerThread(); });
    }
}

TaskScheduler::~TaskScheduler() {
    lock_t lck{taskSchedulerMtx};
    stopWorkerThreads = true;
    lck.unlock();
    cv.notify_all();
    for (auto& thread : workerThreads) {
        thread.join();
    }
}

void TaskScheduler::scheduleTaskAndWaitOrError(const std::shared_ptr<Task>& task,
    processor::ExecutionContext* context, bool launchNewWorkerThread) {
    for (auto& dependency : task->children) {
        scheduleTaskAndWaitOrError(dependency, context);
        if (dependency->terminate()) {
            return;
        }
    }
    std::thread newWorkerThread;
    if (launchNewWorkerThread) {
        // Reserve a slot before publishing nested work to the pool.
        task->registerThread();
    }
    auto scheduledTask = pushTaskIntoQueue(task);
    if (launchNewWorkerThread) {
        try {
            newWorkerThread = std::thread(&TaskScheduler::runScheduledTask, this, scheduledTask);
        } catch (const std::system_error&) {
            // Nested work must make progress even when no new thread can be started.
            runScheduledTask(scheduledTask);
        }
    }
    // Only one worker can register for a serial task. A nested task has
    // already reserved that slot for its dedicated worker above.
    if (task->maxNumThreads == 1) {
        if (!launchNewWorkerThread) {
            cv.notify_one();
        }
    } else {
        cv.notify_all();
    }
    std::unique_lock<std::mutex> taskLck{task->taskMtx, std::defer_lock};
    while (true) {
        taskLck.lock();
        bool timedWait = false;
        auto timeout = 0u;
        if (task->isCompletedNoLock()) {
            taskLck.unlock();
            break;
        }
        if (context->clientContext->hasTimeout()) {
            timeout = context->clientContext->getTimeoutRemainingInMS();
            if (timeout == 0) {
                if (context->clientContext->isPartialResultOnTimeoutArmed()) {
                    // Stop the query gracefully so it returns the partial results collected so far
                    // instead of aborting with an error.
                    context->clientContext->setTimedOut();
                } else {
                    context->clientContext->interrupt();
                }
            } else {
                timedWait = true;
            }
        } else if (task->hasExceptionNoLock()) {
            // Interrupt tasks that errored, so other threads can stop working on them early.
            context->clientContext->interrupt();
        }
        if (timedWait) {
            task->cv.wait_for(taskLck, std::chrono::milliseconds(timeout));
        } else {
            task->cv.wait(taskLck);
        }
        taskLck.unlock();
    }
    if (newWorkerThread.joinable()) {
        newWorkerThread.join();
    }
    if (task->hasException()) {
        std::rethrow_exception(task->getExceptionPtr());
    }
}

void TaskScheduler::runWorkerThread() {
#if defined(__APPLE__)
    qos_class_t qosClass = (qos_class_t)threadQos;
    if (qosClass != QOS_CLASS_DEFAULT && qosClass != QOS_CLASS_UNSPECIFIED) {
        auto pthreadQosStatus = pthread_set_qos_class_self_np(qosClass, 0);
        KU_UNUSED(pthreadQosStatus);
    }
#endif
    while (true) {
        std::shared_ptr<ScheduledTask> scheduledTask;
        lock_t lck{taskSchedulerMtx};
        cv.wait(lck,
            [&] { return stopWorkerThreads || (scheduledTask = getTaskAndRegister()) != nullptr; });
        if (stopWorkerThreads) {
            return;
        }
        lck.unlock();
        runScheduledTask(scheduledTask);
    }
}

void TaskScheduler::runScheduledTask(const std::shared_ptr<ScheduledTask>& scheduledTask) {
    auto& task = *scheduledTask->task;
    try {
        task.run();
    } catch (...) {
        task.setException(std::current_exception());
    }
    {
        // Registration closes as soon as the first worker finishes. Remove the task
        // before finalizing so other workers never wait for its finalizer under the
        // queue lock. Existing workers retain shared ownership until they finish.
        lock_t lock{taskSchedulerMtx};
        std::erase(taskQueue, scheduledTask);
    }
    // The task mutex orders worker writes, finalization and the caller waiting
    // for completion. Unrelated connections can schedule work in the meantime.
    task.deRegisterThreadAndFinalizeTask();
}
#else
// Single-threaded version of TaskScheduler
TaskScheduler::TaskScheduler(uint64_t) : stopWorkerThreads{false}, nextScheduledTaskID{0} {}

TaskScheduler::~TaskScheduler() {
    stopWorkerThreads = true;
}

void TaskScheduler::scheduleTaskAndWaitOrError(const std::shared_ptr<Task>& task,
    processor::ExecutionContext* context, bool) {
    for (auto& dependency : task->children) {
        scheduleTaskAndWaitOrError(dependency, context);
        if (dependency->terminate()) {
            return;
        }
    }
    task->registerThread();
    // runTask deregisters, so we don't need to deregister explicitly here
    runTask(task.get());
    if (task->hasException()) {
        std::rethrow_exception(task->getExceptionPtr());
    }
}
#endif

std::shared_ptr<ScheduledTask> TaskScheduler::pushTaskIntoQueue(const std::shared_ptr<Task>& task) {
    lock_t lck{taskSchedulerMtx};
    auto scheduledTask = std::make_shared<ScheduledTask>(task, nextScheduledTaskID++);
    taskQueue.push_back(scheduledTask);
    return scheduledTask;
}

std::shared_ptr<ScheduledTask> TaskScheduler::getTaskAndRegister() {
    for (auto& scheduledTask : taskQueue) {
        if (scheduledTask->task->registerThread()) {
            return scheduledTask;
        }
    }
    return nullptr;
}

#ifdef __SINGLE_THREADED__
void TaskScheduler::runTask(Task* task) {
    try {
        task->run();
        task->deRegisterThreadAndFinalizeTask();
    } catch (std::exception& e) {
        task->setException(std::current_exception());
        task->deRegisterThreadAndFinalizeTask();
    }
}
#endif
} // namespace common
} // namespace koredb
