#include "executor/seq_scan_executor.h"

#include <gtest/gtest.h>

#include <memory>
#include <vector>

#include "test_util.h"

namespace minirel {
namespace {

// ============================================================
// Small Example Test
// ============================================================
TEST(SeqScanExecutorTest, ExampleTest) {
  // Set up a database with a buffer pool that has 16 frames.
  Database db(std::make_shared<LRUBufferManager>(16));

  // Create a table called "products" with three rows.
  const Schema schema({Column("name", TypeId::Varchar, 20), Column("quantity", TypeId::Integer),
                       Column("cost", TypeId::Double)});
  const std::vector<Row> rows{{"iPhone 17", 36, 899.99}, {"Hot Dog", 358, 1.50}, {"Vitamix Blender", 2, 299.99}};
  Table* table = test::create_table(db, "products", schema, rows);

  // Create a filter for this scan that keeps the rows whose cost is greater than $200.
  ExprPtr predicate = test::gt(test::col(schema, "cost"), test::lit(200.0));

  // Build the executor from a plan that scans the table with the filter.
  auto plan = std::make_shared<PhysicalSeqScan>(table, schema, predicate);
  SeqScanExecutor scan(db.context(), plan);

  // test::run calls init(), and then next() until it returns an empty batch.
  // A scan produces the rows in the order in which they are in the table.
  EXPECT_EQ(test::run(scan),
            (std::vector<Row>{{"iPhone 17", 36, 899.99}, {"Vitamix Blender", 2, 299.99}}));
}

}  // namespace
}  // namespace minirel
