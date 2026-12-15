#include "processor/operator/scan/scan_rel_table.h"

#include "binder/expression/expression_util.h"
#include "processor/execution_context.h"
#include "processor/operator/scan/scan_node_table.h"
#include "storage/local_storage/local_rel_table.h"

using namespace koredb::common;
using namespace koredb::storage;

namespace koredb {
namespace processor {

std::string ScanRelTablePrintInfo::toString() const {
    std::string result = "Tables: ";
    for (auto& tableName : tableNames) {
        result += tableName;
        if (tableName != tableNames.back()) {
            result += ", ";
        }
    }
    if (!alias.empty()) {
        result += ",Alias: ";
        result += alias;
    }
    result += ",Direction: (";
    result += boundNode->toString();
    result += ")";
    switch (direction) {
    case ExtendDirection::FWD: {
        result += "-[";
        result += rel->detailsToString();
        result += "]->";
    } break;
    case ExtendDirection::BWD: {
        result += "<-[";
        result += rel->detailsToString();
        result += "]-";
    } break;
    case ExtendDirection::BOTH: {
        result += "<-[";
        result += rel->detailsToString();
        result += "]->";
    } break;
    default:
        KU_UNREACHABLE;
    }
    result += "(";
    result += nbrNode->toString();
    result += ")";
    if (!properties.empty()) {
        result += ",Properties: ";
        result += binder::ExpressionUtil::toString(properties);
    }
    return result;
}

void ScanRelTableInfo::initScanState(TableScanState& scanState,
    const std::vector<ValueVector*>& outVectors, main::ClientContext* context) {
    auto transaction = context->getTransaction();
    scanState.setToTable(transaction, table, columnIDs, copyVector(columnPredicates), direction);
    initScanStateVectors(scanState, outVectors, context->getMemoryManager());
}

static bool useRandomLookup(PhysicalOperator& child) {
    if (child.getOperatorType() == PhysicalOperatorType::PRIMARY_KEY_SCAN_NODE_TABLE) {
        return true;
    }
    if (child.getOperatorType() != PhysicalOperatorType::SCAN_NODE_TABLE) {
        return false;
    }
    // A single-table extend has one bound node table. Its join mask is complete before
    // this pipeline starts. Only pay per-list lookup costs for small sets of bound nodes.
    constexpr auto MAX_RANDOM_LOOKUPS = 256;
    const auto mask = child.constCast<ScanNodeTable>().getSharedState(0).getSemiMask();
    return mask->isEnabled() && mask->getNumMaskedNodes() <= MAX_RANDOM_LOOKUPS;
}

void ScanRelTable::initLocalStateInternal(ResultSet* resultSet, ExecutionContext* context) {
    ScanTable::initLocalStateInternal(resultSet, context);
    auto clientContext = context->clientContext;
    auto boundNodeIDVector = resultSet->getValueVector(opInfo.nodeIDPos).get();
    auto nbrNodeIDVector = outVectors[0];
    scanState = std::make_unique<RelTableScanState>(*clientContext->getMemoryManager(),
        boundNodeIDVector, outVectors, nbrNodeIDVector->state, useRandomLookup(*children[0]));
    tableInfo.initScanState(*scanState, outVectors, clientContext);
}

bool ScanRelTable::getNextTuplesInternal(ExecutionContext* context) {
    const auto transaction = context->clientContext->getTransaction();
    while (true) {
        while (tableInfo.table->scan(transaction, *scanState)) {
            const auto outputSize = scanState->outState->getSelVector().getSelSize();
            if (outputSize > 0) {
                // No need to perform column cast because this is single table scan.
                metrics->numOutputTuple.increase(outputSize);
                return true;
            }
        }
        if (!children[0]->getNextTuple(context)) {
            return false;
        }
        tableInfo.table->initScanState(transaction, *scanState);
    }
}

} // namespace processor
} // namespace koredb
