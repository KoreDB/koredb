#pragma once

#include "processor/operator/persistent/rel_batch_insert.h"

namespace koredb {
namespace storage {
class CSRNodeGroup;
struct ChunkedCSRHeader;
} // namespace storage

namespace processor {

struct CopyRelBatchInsertExecutionState : RelBatchInsertExecutionState {
    explicit CopyRelBatchInsertExecutionState(storage::MemoryManager& mm) : mm{mm} {}

    storage::MemoryManager& mm;
    std::vector<std::unique_ptr<storage::ChunkedNodeGroup>> groups;
    common::offset_t startNodeOffset = 0;
};

class CopyRelBatchInsert final : public RelBatchInsertImpl {
public:
    std::unique_ptr<RelBatchInsertImpl> copy() override {
        return std::make_unique<CopyRelBatchInsert>(*this);
    }

    std::unique_ptr<RelBatchInsertExecutionState> initExecutionState(
        const PartitionerSharedState& partitionerSharedState, const RelBatchInsertInfo& relInfo,
        common::node_group_idx_t nodeGroupIdx) override;

    void populateCSRLengths(RelBatchInsertExecutionState& executionState,
        storage::ChunkedCSRHeader& csrHeader, common::offset_t numNodes,
        const RelBatchInsertInfo& relInfo) override;

    void writeToTable(RelBatchInsertExecutionState& executionState,
        const storage::ChunkedCSRHeader& csrHeader, const RelBatchInsertLocalState& localState,
        BatchInsertSharedState& sharedState, const RelBatchInsertInfo& relInfo) override;
};

} // namespace processor
} // namespace koredb
