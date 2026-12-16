// End-to-end test with a file larger than the buffer pool. The separate reader
// can also be run under an OS process limit, independently of CSV generation.
#include <array>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>

#include "main/client_context.h"
#include "main/koredb.h"
#include "storage/buffer_manager/buffer_manager.h"

using namespace koredb::main;
namespace fs = std::filesystem;

namespace {

constexpr uint64_t BATCH_ROWS = 131072;
constexpr uint64_t MODULUS = 1000003;

// Deterministic, high-entropy integers prevent a constant column from making
// the store smaller than the pool. The checksum fits in a signed INT64.
uint64_t payload(uint64_t id) {
    auto x = id + 0x9e3779b97f4a7c15ULL;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
    return (x ^ (x >> 31)) >> 2;
}

void check(bool ok, const std::string& error) {
    if (!ok) {
        throw std::runtime_error(error);
    }
}

void execute(Connection& conn, const std::string& query) {
    auto result = conn.query(query);
    check(result->isSuccess(), result->getErrorMessage());
    check(!result->isTruncated(), "Incomplete execution of " + query);
}

void expect(Connection& conn, const std::string& query, uint64_t expected) {
    auto result = conn.query(query);
    check(result->isSuccess(), result->getErrorMessage());
    check(!result->isTruncated(), "Incomplete result for " + query);
    check(result->hasNext(), "No result for " + query);
    const auto value = result->getNext()->getValue(0)->toString();
    check(value == std::to_string(expected) && !result->hasNext(), "Wrong result for " + query);
}

void checkPool(Connection& conn, uint64_t limit) {
    const auto* bm = conn.getClientContext()->getMemoryManager()->getBufferManager();
    check(bm->getMemoryLimit() == limit && bm->getUsedMemory() <= limit, "Invalid pool usage");
    std::cout << "pool_bytes=" << limit << " used_bytes=" << bm->getUsedMemory() << '\n';
}

uint64_t expectedSum(uint64_t rows) {
    uint64_t checksum = 0;
    for (uint64_t i = 0; i < rows; ++i) {
        checksum += payload(i) % MODULUS;
    }
    return checksum;
}

void scanCSV(const fs::path& csv, uint64_t limit, uint64_t rows) {
    Database db(":memory:", SystemConfig{limit, 1});
    Connection conn(&db);
    expect(conn,
        "LOAD WITH HEADERS (id INT64, data INT64) FROM '" + csv.generic_string() +
            "' (HEADER=false, PARALLEL=false) RETURN sum(data % " + std::to_string(MODULUS) + ")",
        expectedSum(rows));
    checkPool(conn, limit);
    std::cout << "source_bytes=" << fs::file_size(csv) << '\n';
}

void writeStore(const fs::path& path, const fs::path& source, uint64_t limit, uint64_t rows) {
    const fs::path batch = path.string() + ".batch.csv";
    check(!fs::exists(path) && !fs::exists(source) && !fs::exists(batch),
        "Choose an unused database path");
    {
        std::ofstream out;
        out.exceptions(std::ios::failbit | std::ios::badbit);
        out.open(source, std::ios::binary);
        for (uint64_t i = 0; i < rows; ++i) {
            out << i << ',' << payload(i) << '\n';
        }
        out.close();
    }
    check(fs::file_size(source) > 2 * limit, "Source file is too small");
    scanCSV(source, limit, rows);
    std::ifstream input(source, std::ios::binary);
    input.exceptions(std::ios::failbit | std::ios::badbit);
    Database db(path.string(), SystemConfig{limit, 1});
    Connection conn(&db);
    execute(conn, "CREATE NODE TABLE Item(id INT64, data INT64, PRIMARY KEY(id))");
    std::string line;
    // Limit the lifetime of uncommitted index entries as well as column data.
    for (uint64_t first = 0; first < rows; first += BATCH_ROWS) {
        std::ofstream out;
        out.exceptions(std::ios::failbit | std::ios::badbit);
        out.open(batch, std::ios::binary);
        for (uint64_t i = 0; i < BATCH_ROWS; ++i) {
            std::getline(input, line);
            out << line << '\n';
        }
        out.close();
        execute(conn,
            "COPY Item FROM '" + batch.generic_string() + "' (HEADER=false, PARALLEL=false)");
        execute(conn, "CHECKPOINT");
    }
    fs::remove(batch);
    expect(conn, "MATCH (n:Item) RETURN count(*)", rows);
    checkPool(conn, limit);
}

void readStore(const fs::path& path, uint64_t limit, uint64_t rows) {
    Database db(path.string(), SystemConfig{limit, 1, true, true});
    Connection conn(&db);
    const auto checksum = expectedSum(rows);
    expect(conn, "MATCH (n:Item) RETURN count(*)", rows);
    expect(conn, "MATCH (n:Item) RETURN sum(n.id)", rows * (rows - 1) / 2);
    for (auto pass = 0; pass < 2; ++pass) {
        expect(conn, "MATCH (n:Item) RETURN sum(n.data % " + std::to_string(MODULUS) + ")",
            checksum);
        for (auto id : std::array<uint64_t, 5>{0, BATCH_ROWS - 1, BATCH_ROWS, rows / 2, rows - 1}) {
            expect(conn, "MATCH (n:Item {id:" + std::to_string(id) + "}) RETURN n.data",
                payload(id));
        }
        checkPool(conn, limit);
    }
    std::cout << "rows=" << rows << " checksum=" << checksum << '\n';
}

} // namespace

int main(int argc, char** argv) try {
    check(argc == 4 || (argc == 5 && std::string(argv[4]) == "--large"),
        "Usage: bounded_memory <write|read|roundtrip|small-read|small-scan> <path> <10|100> "
        "[--large]");
    const std::string mode = argv[1];
    fs::path path = argv[2];
    if (mode == "roundtrip") {
        // A previous interrupted CTest run may have left its fixture behind.
        path += "." + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    }
    const std::string size = argv[3];
    check(size == "10" || size == "100", "Expected a decimal MB limit of 10 or 100");
    const bool large = argc == 5;
    check(!large || size == "100", "The large fixture requires a 100 MB budget");
    check(mode == "write" || mode == "read" || mode == "roundtrip" || mode == "small-read" ||
              mode == "small-scan",
        "Invalid operation");
    check(path.generic_string().find('\'') == std::string::npos, "Unsupported quote in path");
    const auto budget = size == "10" ? 10000000ULL : 100000000ULL;
    const auto rows = BATCH_ROWS * (large ? 88 : (size == "10" ? 12 : 60));
    const fs::path source = path.string() + ".csv";
    // Leave headroom for the index, shadow-page metadata and native runtime.
    const auto smallPool = large ? 48ULL << 20 : (size == "10" ? 1ULL << 20 : 64ULL << 20);
    if (mode == "small-scan") {
        check(fs::file_size(source) > 2 * budget, "Source file is too small");
        scanCSV(source, smallPool, rows);
        return 0;
    }
    if (mode == "write" || mode == "roundtrip") {
        writeStore(path, source, large ? smallPool : budget, rows);
    }
    const auto fileSize = fs::file_size(path);
    const auto minBytes = large ? 500000000ULL : (size == "10" ? 20000000ULL : 100000000ULL);
    check(fileSize > minBytes, "Fixture is too small");
    std::cout << "database_bytes=" << fileSize << '\n';
    if (mode != "write") {
        // Leave headroom for the runtime when an external process limit is applied.
        const auto pool = large || mode == "small-read" ? smallPool : budget;
        readStore(path, pool, rows);
    }
    if (mode == "roundtrip") {
        fs::remove(source);
        fs::remove(path);
    }
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
