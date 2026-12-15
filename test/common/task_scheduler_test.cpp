#include <chrono>
#include <future>
#include <vector>

#include "common/task_system/task_scheduler.h"
#include "gtest/gtest.h"
#include "main/koredb.h"

namespace koredb::testing {

using namespace std::chrono_literals;

class BlockingFinalizer final : public common::Task {
public:
    BlockingFinalizer() : Task{1} {}

    void run() override {}
    void finalize() override {
        entered.set_value();
        // Bound the wait so a regression fails instead of hanging the suite.
        EXPECT_EQ(release.get_future().wait_for(10s), std::future_status::ready);
    }

    std::promise<void> entered;
    std::promise<void> release;
};

TEST(TaskSchedulerTest, IndependentQueryCanRunDuringFinalization) {
    main::Database db{":memory:", main::SystemConfig{64 << 20, 2}};
    main::Connection first{&db};
    main::Connection second{&db};
    auto* client = first.getClientContext();
    processor::ExecutionContext context{nullptr, client, 0};
    for (bool dedicated : {false, true}) {
        auto task = std::make_shared<BlockingFinalizer>();
        auto done = std::async(std::launch::async, [&] {
            client->getTaskScheduler()->scheduleTaskAndWaitOrError(task, &context, dedicated);
        });
        ASSERT_EQ(task->entered.get_future().wait_for(10s), std::future_status::ready);
        auto result = second.query("RETURN 42");
        task->release.set_value();
        done.get();
        ASSERT_TRUE(result->isSuccess()) << result->getErrorMessage();
        EXPECT_EQ(result->getNext()->getValue(0)->getValue<int64_t>(), 42);
    }
}

TEST(TaskSchedulerTest, ConcurrentSerialQueriesShareTheWorkerPool) {
    main::Database db{":memory:", main::SystemConfig{64 << 20, 4}};
    std::vector<std::future<void>> callers;
    for (auto i = 0; i < 8; ++i) {
        callers.emplace_back(std::async(std::launch::async, [&db, i] {
            main::Connection conn{&db};
            conn.setMaxNumThreadForExec(1);
            const auto query = "UNWIND range(1, 10) AS n RETURN sum(n) + " + std::to_string(i);
            for (auto round = 0; round < 25; ++round) {
                auto result = conn.query(query);
                ASSERT_TRUE(result->isSuccess()) << result->getErrorMessage();
                ASSERT_TRUE(result->hasNext());
                ASSERT_EQ(result->getNext()->getValue(0)->toString(), std::to_string(55 + i));
            }
        }));
    }
    for (auto& caller : callers) {
        caller.get();
    }
}

} // namespace koredb::testing
