#include "catalog/catalog.h"
#include "common/constants.h"
#include "common/system_config.h"
#include "graph_test/private_graph_test.h"
#include "storage/storage_manager.h"
#include "storage/table/node_table.h"

using namespace koredb::common;
using namespace koredb::main;
using namespace koredb::storage;
using namespace koredb::testing;

// Note: ID and nodeOffset in this test are equal for each node, so we use nodeID and nodeOffset
// interchangeably.
class NodeInsertionDeletionTests : public DBTest {

public:
    void SetUp() override {
        DBTest::SetUp();
        initDBAndConnection();
    }

    std::string getInputDir() override {
        return TestHelper::appendKoreDBRootPath("dataset/node-insertion-deletion-tests/int64-pk/");
    }

    void initDBAndConnection() {
        conn->query("CHECKPOINT");
        readConn = std::make_unique<Connection>(database.get());
        conn->query("BEGIN TRANSACTION");
    }

    void deleteNode(offset_t id) {
        auto res = conn->query("MATCH (a:person) WHERE a.ID = " + std::to_string(id) + " DELETE a");
        ASSERT_TRUE(res->isSuccess()) << res->toString();
    }

    void addNode(offset_t id) {
        auto res = conn->query("CREATE (a:person {ID: " + std::to_string(id) + "})");
        ASSERT_TRUE(res->isSuccess()) << res->toString();
    }

public:
    std::unique_ptr<Connection> readConn;
};

TEST_F(NodeInsertionDeletionTests, SemiMaskIntersectsVisibleRows) {
    // Parallel imports need not assign offsets in primary key order.
    ASSERT_TRUE(conn->query("MATCH (p:person) WHERE offset(id(p)) = 7 DELETE p")->isSuccess());
    auto context = getClientContext(*conn);
    auto transaction = context->getTransaction();
    auto tableID = context->getCatalog()->getTableCatalogEntry(transaction, "person")->getTableID();
    auto table = context->getStorageManager()->getTable(tableID)->ptrCast<NodeTable>();
    auto state = std::make_shared<DataChunkState>();
    ValueVector ids{LogicalType::INTERNAL_ID(), nullptr, state};
    NodeTableScanState scan{&ids, {}, state};
    scan.setToTable(transaction, table, {});
    auto mask = SemiMaskUtil::createMask(table->getNumTotalRows(transaction));
    mask->enable();
    mask->mask(7);
    mask->mask(9);
    mask->mask(9999);
    scan.semiMask = mask.get();
    table->initScanState(transaction, scan, tableID, 0);
    offset_vec_t offsets;
    while (table->scan(transaction, scan)) {
        state->getSelVector().forEach(
            [&](sel_t pos) { offsets.push_back(ids.readNodeOffset(pos)); });
    }
    EXPECT_EQ(offsets, (offset_vec_t{9, 9999}));
}

TEST(SemiMaskTest, RangeAcross32BitBoundary) {
    constexpr offset_t boundary = offset_t{1} << 32;
    auto mask = SemiMaskUtil::createMask(boundary + 2);
    mask->mask(0);
    mask->mask(boundary - 1);
    mask->mask(boundary);
    mask->mask(boundary + 1);
    EXPECT_EQ(mask->range(boundary - 1, boundary + 1), (offset_vec_t{boundary - 1, boundary}));
}

TEST_F(NodeInsertionDeletionTests, DeleteAddMixedTest) {
    for (offset_t nodeOffset = 10; nodeOffset < 90; ++nodeOffset) {
        deleteNode(nodeOffset);
    }
    for (offset_t i = 10; i < 90; ++i) {
        addNode(i);
    }
    // Add additional node offsets
    for (int i = 0; i < 10; ++i) {
        addNode(10000 + i);
    }

    std::string query = "MATCH (a:person) RETURN count(*)";
    ASSERT_EQ(conn->query(query)->getNext()->getValue(0)->getValue<int64_t>(), 10010);
    ASSERT_EQ(readConn->query(query)->getNext()->getValue(0)->getValue<int64_t>(), 10000);
    conn->query("COMMIT");
    conn->query("BEGIN TRANSACTION");
    ASSERT_EQ(conn->query(query)->getNext()->getValue(0)->getValue<int64_t>(), 10010);
    ASSERT_EQ(readConn->query(query)->getNext()->getValue(0)->getValue<int64_t>(), 10010);

    for (offset_t nodeOffset = 0; nodeOffset < 10; ++nodeOffset) {
        deleteNode(nodeOffset);
    }

    ASSERT_EQ(conn->query(query)->getNext()->getValue(0)->getValue<int64_t>(), 10000);
    ASSERT_EQ(readConn->query(query)->getNext()->getValue(0)->getValue<int64_t>(), 10010);
    conn->query("COMMIT");
    conn->query("BEGIN TRANSACTION");
    ASSERT_EQ(conn->query(query)->getNext()->getValue(0)->getValue<int64_t>(), 10000);
    ASSERT_EQ(readConn->query(query)->getNext()->getValue(0)->getValue<int64_t>(), 10000);

    for (int i = 0; i < 5; ++i) {
        addNode(i);
    }

    ASSERT_EQ(conn->query(query)->getNext()->getValue(0)->getValue<int64_t>(), 10005);
    ASSERT_EQ(readConn->query(query)->getNext()->getValue(0)->getValue<int64_t>(), 10000);
    conn->query("COMMIT");
    conn->query("BEGIN TRANSACTION");
    ASSERT_EQ(conn->query(query)->getNext()->getValue(0)->getValue<int64_t>(), 10005);
    ASSERT_EQ(readConn->query(query)->getNext()->getValue(0)->getValue<int64_t>(), 10005);
    conn->query("COMMIT");
}

TEST_F(NodeInsertionDeletionTests, InsertManyNodesTest) {
    auto preparedStatement = conn->prepare("CREATE (:person {ID:$id});");
    for (int64_t i = 0; i < (int64_t)KOREDB_PAGE_SIZE; i++) {
        auto result =
            conn->execute(preparedStatement.get(), std::make_pair(std::string("id"), 10000 + i));
        ASSERT_TRUE(result->isSuccess()) << result->toString();
    }
    auto result = conn->query("MATCH (a:person) WHERE a.ID >= 10000 RETURN COUNT(*);");
    ASSERT_TRUE(result->hasNext());
    auto tuple = result->getNext();
    ASSERT_EQ(tuple->getValue(0)->getValue<int64_t>(), KOREDB_PAGE_SIZE);
    ASSERT_FALSE(result->hasNext());
    result = conn->query("MATCH (a:person) WHERE a.ID=10000 RETURN a.ID;");
    ASSERT_TRUE(result->hasNext());
    tuple = result->getNext();
    ASSERT_EQ(tuple->getValue(0)->getValue<int64_t>(), 10000);
    result = conn->query("MATCH (a:person) WHERE a.ID>=10000 RETURN a.ID ORDER BY a.ID;");
    int64_t i = 0;
    while (result->hasNext()) {
        tuple = result->getNext();
        EXPECT_EQ(10000 + i++, tuple->getValue(0)->getValue<int64_t>());
    }
    ASSERT_EQ(i, KOREDB_PAGE_SIZE);
}
