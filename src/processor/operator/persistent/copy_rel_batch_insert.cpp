#include "processor/operator/persistent/copy_rel_batch_insert.h"

#include "storage/storage_utils.h"
#include "storage/table/csr_chunked_node_group.h"

namespace koredb {
namespace processor {

std::unique_ptr<RelBatchInsertExecutionState> CopyRelBatchInsert::initExecutionState(
    const PartitionerSharedState& partitionerSharedState, const RelBatchInsertInfo& relInfo,
    common::node_group_idx_t nodeGroupIdx) {
    auto& state = partitionerSharedState.constCast<CopyPartitionerSharedState>();
    auto result = std::make_unique<CopyRelBatchInsertExecutionState>(state.mm);
    result->groups =
        state.getPartitionBuffer(relInfo.partitioningIdx, nodeGroupIdx)->takeChunkedGroups();
    result->startNodeOffset = storage::StorageUtils::getStartOffsetOfNodeGroup(nodeGroupIdx);
    return result;
}

void CopyRelBatchInsert::populateCSRLengths(RelBatchInsertExecutionState& executionState,
    storage::ChunkedCSRHeader& csrHeader, common::offset_t numNodes,
    const RelBatchInsertInfo& relInfo) {
    auto& state = executionState.cast<CopyRelBatchInsertExecutionState>();
    KU_ASSERT(numNodes == csrHeader.length->getNumValues());
    auto lengths = reinterpret_cast<common::length_t*>(csrHeader.length->getData().getData());
    std::fill_n(lengths, numNodes, 0);
    // Keep only the current input group pinned. Even a single high-degree node can
    // have a partition larger than the memory left after allocating the CSR output.
    for (auto& group : state.groups) {
        group->loadFromDisk(state.mm);
        auto& offsets = group->getColumnChunk(relInfo.boundNodeOffsetColumnID).getData();
        for (auto i = 0u; i < offsets.getNumValues(); i++) {
            const auto node = offsets.getValue<common::offset_t>(i) - state.startNodeOffset;
            KU_ASSERT(node < numNodes);
            lengths[node]++;
        }
        group->setUnused(state.mm);
    }
}

void CopyRelBatchInsert::writeToTable(RelBatchInsertExecutionState& executionState,
    const storage::ChunkedCSRHeader& csrHeader, const RelBatchInsertLocalState& localState,
    BatchInsertSharedState& sharedState, const RelBatchInsertInfo& relInfo) {
    auto& state = executionState.cast<CopyRelBatchInsertExecutionState>();
    const auto numNodes = csrHeader.offset->getNumValues();
    // The finalized CSR header includes region gaps. Track the next output row
    // per node separately so we can assign row indices as each group is loaded.
    auto cursors = state.mm.allocateBuffer(false, numNodes * sizeof(common::offset_t));
    auto nextRow = reinterpret_cast<common::offset_t*>(cursors->getData());
    for (auto i = 0u; i < numNodes; ++i) {
        nextRow[i] = csrHeader.getStartCSROffset(i);
    }
    for (auto& group : state.groups) {
        group->loadFromDisk(state.mm);
        auto& offsets = group->getColumnChunk(relInfo.boundNodeOffsetColumnID).getData();
        for (auto i = 0u; i < offsets.getNumValues(); ++i) {
            const auto node = offsets.getValue<common::offset_t>(i) - state.startNodeOffset;
            offsets.setValue<common::offset_t>(nextRow[node]++, i);
        }
        sharedState.incrementNumRows(group->getNumRows());
        localState.chunkedGroup->write(*group, relInfo.boundNodeOffsetColumnID);
        group.reset();
    }
}

} // namespace processor
} // namespace koredb
