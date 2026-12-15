#include "storage/table/in_mem_chunked_node_group_collection.h"

#include "storage/buffer_manager/memory_manager.h"
#include "transaction/transaction.h"

using namespace koredb::common;
using namespace koredb::transaction;

namespace koredb {
namespace storage {

void InMemChunkedNodeGroupCollection::append(MemoryManager& memoryManager,
    const std::vector<ValueVector*>& vectors, row_idx_t startRowInVectors,
    row_idx_t numRowsToAppend) {
    constexpr auto capacity = common::StorageConfig::CHUNKED_NODE_GROUP_CAPACITY;
    row_idx_t numRowsAppended = 0;
    while (numRowsAppended < numRowsToAppend) {
        if (chunkedGroups.empty() || chunkedGroups.back()->getNumRows() == capacity) {
            chunkedGroups.push_back(std::make_unique<ChunkedNodeGroup>(memoryManager, types,
                false /*enableCompression*/, capacity, 0 /*startOffset*/,
                ResidencyState::IN_MEMORY));
        }
        auto& lastChunkedGroup = chunkedGroups.back();
        auto numRowsToAppendInGroup =
            std::min(numRowsToAppend - numRowsAppended, capacity - lastChunkedGroup->getNumRows());
        lastChunkedGroup->append(&DUMMY_TRANSACTION, vectors, startRowInVectors + numRowsAppended,
            numRowsToAppendInGroup);
        if (lastChunkedGroup->getNumRows() == capacity) {
            lastChunkedGroup->setUnused(memoryManager);
        }
        numRowsAppended += numRowsToAppendInGroup;
    }
}

void InMemChunkedNodeGroupCollection::merge(std::unique_ptr<ChunkedNodeGroup> chunkedGroup) {
    KU_ASSERT(chunkedGroup->getNumColumns() == types.size());
    for (auto i = 0u; i < chunkedGroup->getNumColumns(); i++) {
        KU_ASSERT(chunkedGroup->getColumnChunk(i).getDataType() == types[i]);
    }
    chunkedGroups.push_back(std::move(chunkedGroup));
}

void InMemChunkedNodeGroupCollection::merge(InMemChunkedNodeGroupCollection& other) {
    // A worker's partially filled tail is immutable after the merge. Many sparse
    // partitions can otherwise keep a full allocation per worker and direction.
    if (!other.chunkedGroups.empty()) {
        auto& tail = *other.chunkedGroups.back();
        if (tail.getNumRows() < tail.getCapacity()) {
            tail.setUnused(tail.getColumnChunk(0).getData().getMemoryManager());
        }
    }
    chunkedGroups.reserve(chunkedGroups.size() + other.chunkedGroups.size());
    for (auto& chunkedGroup : other.chunkedGroups) {
        merge(std::move(chunkedGroup));
    }
}

} // namespace storage
} // namespace koredb
