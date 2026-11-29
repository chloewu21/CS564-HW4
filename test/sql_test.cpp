// End-to-end tests: SQL statements that use several executors at once.

#include <gtest/gtest.h>

#include <memory>
#include <vector>

#include "test_util.h"

namespace minirel {
namespace {

// ============================================================
// Small Example Test
// ============================================================
TEST(SqlTest, ExampleTest) {
  // Set up a database with a buffer pool that has 16 frames.
  Database db(std::make_shared<LRUBufferManager>(16));

  // Create a table and add three rows to it using SQL.
  QueryResult result;
  ASSERT_EQ(db.execute("CREATE TABLE students (id INTEGER, name VARCHAR(20), gpa DOUBLE)",
                       result),
            Status::Ok)
      << result.message;
  ASSERT_EQ(db.execute("INSERT INTO students VALUES (1, 'Ada', 3.9); "
                       "INSERT INTO students VALUES (2, 'Alan', 3.5); "
                       "INSERT INTO students VALUES (3, 'Grace', 3.7)",
                       result),
            Status::Ok)
      << result.message;

  // test::query runs a query and returns the rows of its result in sorted
  // order, so the order of the rows is predictable. The sorting in test::query
  // uses test::sorted internally, which orders numeric values in ascending order 
  // and strings lexicographically.
  EXPECT_EQ(test::query(db, "SELECT name, gpa FROM students WHERE gpa > 3.6"),
            (std::vector<Row>{{"Ada", 3.9}, {"Grace", 3.7}}));
}

}  // namespace
}  // namespace minirel
