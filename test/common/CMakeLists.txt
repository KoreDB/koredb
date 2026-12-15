add_koredb_test(types_test
        int128_test.cpp
        date_test.cpp
        interval_test.cpp
        null_mask_test.cpp
        string_format.cpp
        string_test.cpp
        time_test.cpp
        timestamp_test.cpp
        vfs_test.cpp
)
if(NOT SINGLE_THREADED AND NOT BUILD_WASM)
    add_koredb_test(task_scheduler_test task_scheduler_test.cpp)
endif()
