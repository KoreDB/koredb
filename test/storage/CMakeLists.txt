add_koredb_test(node_insertion_deletion_test node_insertion_deletion_test.cpp)
add_koredb_test(compression_test compression_test.cpp compress_chunk_test.cpp)
add_koredb_test(column_chunk_metadata_test column_chunk_metadata_test.cpp)
add_koredb_test(local_hash_index_test local_hash_index_test.cpp)
add_koredb_test(buffer_manager_test buffer_manager_test.cpp)
add_koredb_test(rel_tests rel_scan_test.cpp rel_delete_test.cpp)
add_koredb_test(node_update_test node_update_test.cpp)

target_include_directories(compression_test PRIVATE ${PROJECT_SOURCE_DIR}/third_party/alp/include)

add_executable(bounded_memory bounded_memory.cpp)
target_link_libraries(bounded_memory PRIVATE koredb)
add_test(NAME BoundedMemory.LargerThanPool
    COMMAND bounded_memory roundtrip "${CMAKE_CURRENT_BINARY_DIR}/bounded-memory.db" 10)
set_tests_properties(BoundedMemory.LargerThanPool PROPERTIES LABELS "storage;integration")
