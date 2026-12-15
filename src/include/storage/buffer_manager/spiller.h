#pragma once

#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <unordered_set>

#include "storage/buffer_manager/memory_manager.h"
#include "storage/buffer_manager/spillable.h"

namespace koredb {
namespace common {
class VirtualFileSystem;
struct FileInfo;
}; // namespace common
namespace storage {
class ColumnChunkData;

// This should only be used with a LocalFileSystem
class Spiller {
public:
    Spiller(std::string tmpFilePath, common::VirtualFileSystem* vfs);
    // Registers a component whose (inactive) data may be spilled to disk to reclaim memory.
    void addUnusedComponent(SpillableComponent* component);
    // Deregisters a component so that it will no longer be considered for spilling (e.g. because
    // its data is about to be accessed again).
    void clearUnusedComponent(SpillableComponent* component,
        const std::function<void()>& reload = {});
    SpillResult spillToDisk(ColumnChunkData& chunk);
    void loadFromDisk(ColumnChunkData& chunk) const;
    // Reclaims memory from the next registered spillable component in the set and returns the
    // amount of memory reclaimed. If the set is empty, returns zero.
    SpillResult claimNextComponent();
    // Truncates only when no component still needs the file.
    void clearFile();
    ~Spiller();

private:
    std::string tmpFilePath;
    common::VirtualFileSystem* vfs;
    std::unordered_set<SpillableComponent*> spillableComponents;
    // A claimed component retains its file ranges until reload or destruction.
    // The flag is true while a worker is writing those ranges.
    std::unordered_map<SpillableComponent*, bool> claimed;
    std::condition_variable spillFinished;
    std::unique_ptr<common::FileInfo> dataFile;
    uint64_t nextOffset = 0;
    std::mutex spillableComponentsMtx;
    std::mutex fileMutex;
};

} // namespace storage
} // namespace koredb
