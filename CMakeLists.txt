cmake_minimum_required(VERSION 3.20)
project(QueryOperators LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build type" FORCE)
endif()

option(QO_BUILD_TESTS "Build the unit tests" ON)
option(QO_BUILD_BENCHMARKS "Build the benchmark suite" ON)

# Warnings for our own targets only (not third-party dependencies).
add_library(qo_warnings INTERFACE)
target_compile_options(qo_warnings INTERFACE -Wall -Wextra -Wpedantic)

# ---------------------------------------------------------------------------
# SQL parser (https://github.com/hyrise/sql-parser)
# ---------------------------------------------------------------------------
# A copy of the parser's source code is in third_party/sql-parser (commit
# ccd3f68 of 2025-10-30). It does not come with a CMake build, so we compile
# its sources into a library ourselves, with the same compiler and settings
# as the rest of the system.
set(sqlparser_SOURCE_DIR ${PROJECT_SOURCE_DIR}/third_party/sql-parser)
if(NOT EXISTS ${sqlparser_SOURCE_DIR}/src/SQLParser.h)
  message(FATAL_ERROR
    "The SQL parser is missing from third_party/sql-parser. It is part of "
    "the assignment's files, so please download them again.")
endif()

file(GLOB SQLPARSER_SOURCES
  ${sqlparser_SOURCE_DIR}/src/*.cpp
  ${sqlparser_SOURCE_DIR}/src/parser/*.cpp
  ${sqlparser_SOURCE_DIR}/src/sql/*.cpp
  ${sqlparser_SOURCE_DIR}/src/util/*.cpp
)
add_library(sqlparser STATIC ${SQLPARSER_SOURCES})
target_include_directories(sqlparser SYSTEM PUBLIC ${sqlparser_SOURCE_DIR}/src)
target_compile_options(sqlparser PRIVATE -w)

# ---------------------------------------------------------------------------
# Library
# ---------------------------------------------------------------------------
add_library(query_operators
  # Types shared by the whole system
  src/common/status.cpp
  src/common/types.cpp
  src/common/batch.cpp
  # Storage: files, the buffer managers (from the buffer manager assignment)
  # and tables
  src/storage/file.cpp
  src/storage/buffer_manager.cpp
  src/storage/clock_buffer_manager.cpp
  src/storage/lru_buffer_manager.cpp
  src/storage/table.cpp
  # Catalog: the tables of a database and their schemas
  src/catalog/schema.cpp
  src/catalog/catalog.cpp
  # Query planning: from the parser's AST to a physical plan
  src/binder/binder.cpp
  src/planner/expression.cpp
  src/planner/logical_plan.cpp
  src/planner/physical_plan.cpp
  src/optimizer/optimizer.cpp
  # Query execution
  src/executor/seq_scan_executor.cpp
  src/executor/projection_executor.cpp
  src/executor/hash_join_executor.cpp
  src/executor/aggregation_executor.cpp
  src/executor/executor_factory.cpp
  # The database, which runs SQL statements
  src/database/database.cpp
  src/database/tpch.cpp
)
# Headers are included with their directory, e.g. "storage/file.h".
target_include_directories(query_operators PUBLIC ${PROJECT_SOURCE_DIR}/src/include)
# In the buffer manager assignment, all headers were in one directory and
# were included by their file name alone, e.g. "buffer_manager.h" and
# "status.h". These two directories keep those includes working, so that
# buffer manager files copied from that assignment compile without changes.
target_include_directories(query_operators PUBLIC
  ${PROJECT_SOURCE_DIR}/src/include/storage
  ${PROJECT_SOURCE_DIR}/src/include/common
)
target_link_libraries(query_operators PRIVATE qo_warnings sqlparser)

# ---------------------------------------------------------------------------
# SQL shell
# ---------------------------------------------------------------------------
# The shell and the benchmark find the TPC-H data in the source tree.
set(QO_TPCH_DATA_DIR ${PROJECT_SOURCE_DIR}/tpch-data)

add_executable(shell shell/shell.cpp)
target_compile_definitions(shell PRIVATE QO_TPCH_DATA_DIR="${QO_TPCH_DATA_DIR}")
target_link_libraries(shell PRIVATE query_operators qo_warnings)

# ---------------------------------------------------------------------------
# Tests
# ---------------------------------------------------------------------------
if(QO_BUILD_TESTS)
  include(FetchContent)
  if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)  # use extraction time for timestamps
  endif()
  FetchContent_Declare(
    googletest
    URL https://github.com/google/googletest/archive/refs/tags/v1.15.2.tar.gz
  )
  set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
  FetchContent_MakeAvailable(googletest)

  enable_testing()
  include(GoogleTest)

  set(QO_TESTS
    seq_scan_executor_test
    projection_executor_test
    hash_join_executor_test
    aggregation_executor_test
    sql_test
  )
  foreach(test_name IN LISTS QO_TESTS)
    add_executable(${test_name} test/${test_name}.cpp)
    target_include_directories(${test_name} PRIVATE ${PROJECT_SOURCE_DIR}/test/include)
    target_link_libraries(${test_name} PRIVATE query_operators GTest::gtest_main qo_warnings)
    gtest_discover_tests(${test_name})
  endforeach()
endif()

# ---------------------------------------------------------------------------
# Benchmarks
# ---------------------------------------------------------------------------
if(QO_BUILD_BENCHMARKS)
  add_executable(benchmark benchmark/benchmark.cpp)
  target_compile_definitions(benchmark PRIVATE QO_TPCH_DATA_DIR="${QO_TPCH_DATA_DIR}")
  target_link_libraries(benchmark PRIVATE query_operators qo_warnings)
endif()

# ---------------------------------------------------------------------------
# Submission
# ---------------------------------------------------------------------------
set(QO_SUBMISSION_FILES
  src/include/executor/seq_scan_executor.h
  src/executor/seq_scan_executor.cpp
  src/include/executor/projection_executor.h
  src/executor/projection_executor.cpp
  src/include/executor/hash_join_executor.h
  src/executor/hash_join_executor.cpp
  src/include/executor/aggregation_executor.h
  src/executor/aggregation_executor.cpp
  benchmark/benchmark.cpp
)
add_custom_target(submit
  COMMAND ${CMAKE_COMMAND} -E rm -f ${CMAKE_BINARY_DIR}/submission.zip
  COMMAND ${CMAKE_COMMAND} -E tar cf ${CMAKE_BINARY_DIR}/submission.zip --format=zip ${QO_SUBMISSION_FILES}
  WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
  COMMENT "Creating ${CMAKE_BINARY_DIR}/submission.zip"
  VERBATIM
)
