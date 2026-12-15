#include "storage/buffer_manager/spiller.h"

#include <mutex>

#include "common/assert.h"
#include "common/exception/io.h"
#include "common/file_system/virtual_file_system.h"
#include "common/types/types.h"
#include "storage/buffer_manager/memory_manager.h"
#include "storage/table/column_chunk_data.h"

namespace koredb {
namespace storage {

Spiller::Spiller(std::string tmpFilePath, common::VirtualFileSystem* vfs)
    : tmpFilePath{std::move(tmpFilePath)}, vfs{vfs} {
    // Clear the file if it already existed (e.g. from a previous run which
    // failed to clean up).
    vfs->removeFileIfExists(this->tmpFilePath);
}

void Spiller::addUnusedComponent(SpillableComponent* component) {
    std::unique_lock lock(spillableComponentsMtx);
    spillableComponents.insert(component);
}

void Spiller::clearUnusedComponent(SpillableComponent* component,
    const std::function<void()>& reload) {
    std::unique_lock lock(spillableComponentsMtx);
    if (spillableComponents.erase(component) || !claimed.contains(component)) {
        return;
    }
    spillFinished.wait(lock, [&] { return !claimed.at(component); });
    if (reload) {
        // Allocating a reload buffer may itself require spilling another component.
        lock.unlock();
        reload();
        lock.lock();
    }
    claimed.erase(component);
}

Spiller::~Spiller() {
    // This should be safe as long as the VFS is always using a local file system and the VFS is
    // destroyed after the buffer manager
    dataFile.reset();
    try {
        vfs->removeFileIfExists(this->tmpFilePath);
    } catch (common::IOException&) {} // NOLINT
}

SpillResult Spiller::spillToDisk(ColumnChunkData& chunk) {
    auto& buffer = *chunk.buffer;
    KU_ASSERT(!buffer.evicted);
    if (buffer.buffer.empty()) {
        return {};
    }
    // Spill I/O bypasses the cache. Reserve disjoint byte ranges without growing
    // the buffer manager's file handle vector or allocating page metadata.
    uint64_t offset;
    {
        std::unique_lock lock(fileMutex);
        if (!dataFile) {
            dataFile = vfs->openFile(tmpFilePath,
                common::FileOpenFlags{common::FileFlags::WRITE | common::FileFlags::READ_ONLY |
                                      common::FileFlags::CREATE_IF_NOT_EXISTS});
        }
        offset = nextOffset;
        nextOffset += buffer.buffer.size_bytes();
    }
    dataFile->writeFile(buffer.buffer.data(), buffer.buffer.size_bytes(), offset);
    return buffer.setSpilledToDisk(offset);
}

void Spiller::loadFromDisk(ColumnChunkData& chunk) const {
    auto& buffer = *chunk.buffer;
    if (buffer.evicted) {
        buffer.prepareLoadFromDisk();
        KU_ASSERT(dataFile);
        dataFile->readFromFile(buffer.buffer.data(), buffer.buffer.size(), buffer.filePosition);
    }
}

SpillResult Spiller::claimNextComponent() {
    SpillableComponent* componentToFlush = nullptr;
    {
        std::unique_lock lock(spillableComponentsMtx);
        if (!spillableComponents.empty()) {
            auto componentToFlushEntry = spillableComponents.begin();
            componentToFlush = *componentToFlushEntry;
            claimed.emplace(componentToFlush, true);
            spillableComponents.erase(componentToFlushEntry);
        }
    }
    if (componentToFlush == nullptr) {
        return SpillResult{};
    }
    const auto finish = [&] {
        std::unique_lock lock(spillableComponentsMtx);
        claimed.at(componentToFlush) = false;
        spillFinished.notify_all();
    };
    try {
        auto result = componentToFlush->spillToDisk();
        finish();
        return result;
    } catch (...) {
        finish();
        throw;
    }
}

void Spiller::clearFile() {
    std::unique_lock lock(spillableComponentsMtx);
    if (!claimed.empty()) {
        return;
    }
    if (nextOffset) {
        dataFile->truncate(0);
        nextOffset = 0;
    }
}

} // namespace storage
} // namespace koredb
