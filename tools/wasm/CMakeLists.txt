add_executable(koredb_wasm
    src_cpp/main.cpp
    ${PROJECT_SOURCE_DIR}/src/c_api/connection.cpp
    ${PROJECT_SOURCE_DIR}/src/c_api/database.cpp
    ${PROJECT_SOURCE_DIR}/src/c_api/data_type.cpp
    ${PROJECT_SOURCE_DIR}/src/c_api/helpers.cpp
    ${PROJECT_SOURCE_DIR}/src/c_api/flat_tuple.cpp
    ${PROJECT_SOURCE_DIR}/src/c_api/prepared_statement.cpp
    ${PROJECT_SOURCE_DIR}/src/c_api/query_result.cpp
    ${PROJECT_SOURCE_DIR}/src/c_api/query_summary.cpp
    ${PROJECT_SOURCE_DIR}/src/c_api/value.cpp
    ${PROJECT_SOURCE_DIR}/src/c_api/version.cpp
)

file(GLOB JS_SOURCE_FILES ./src_js/*)

target_link_libraries(koredb_wasm PRIVATE koredb)

if(WASM_NODEFS)
    set(WASM_VARIANT nodejs)
elseif(SINGLE_THREADED)
    set(WASM_VARIANT single)
else()
    set(WASM_VARIANT multithreaded)
endif()
set(WASM_OUTPUT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/build/${WASM_VARIANT}")
set_target_properties(koredb_wasm
    PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${WASM_OUTPUT_DIR}/koredb"
)

file(COPY ${JS_SOURCE_FILES} DESTINATION "${WASM_OUTPUT_DIR}")
