#include "executor/hash_join_executor.h"

#include <gtest/gtest.h>

#include <memory>
#include <utility>
#include <vector>

#include "test_util.h"

namespace minirel {
namespace {

// ============================================================
// Small Example Test
// ============================================================
TEST(HashJoinExecutorTest, ExampleTest) {
  // Set up a database with a buffer pool that has 16 frames.
  Database db(std::make_shared<LRUBufferManager>(16));

  // Set up two tables with three rows each, then create a ValuesExecutor for
  // each table. These are the left and right child executors of the join.
  const Schema left_schema({Column("l_id", TypeId::Integer), Column("l_name", TypeId::Varchar)});
  const Schema right_schema({Column("r_id", TypeId::Integer), Column("r_score", TypeId::Double)});
  const std::vector<Row> left_rows{{1, "one"}, {2, "two"}, {3, "three"}};
  const std::vector<Row> right_rows{{2, 0.2}, {3, 0.3}, {4, 0.4}};
  auto left = std::make_unique<test::ValuesExecutor>(db.context(), left_schema, left_rows);
  auto right = std::make_unique<test::ValuesExecutor>(db.context(), right_schema, right_rows);

  // Set up the join keys so that the join condition is l_id = r_id.
  const std::vector<ExprPtr> left_keys{test::col(left_schema, "l_id")};
  const std::vector<ExprPtr> right_keys{test::col(right_schema, "r_id")};

  // Create the physical plan and the hash join executor.
  auto plan = std::make_shared<PhysicalHashJoin>(test::values_plan(left_schema),
                                                 test::values_plan(right_schema), left_keys,
                                                 right_keys);
  HashJoinExecutor join(db.context(), plan, std::move(left), std::move(right));

  // Run the hash join executor and validate results. A join can output its
  // rows in any order, so the rows are sorted before they are compared.
  // test::sorted returns the rows in sorted order, and uses std::sort internally,
  // so numeric values are sorted in ascending order and strings are ordered
  // lexicographically.
  EXPECT_EQ(test::sorted(test::run(join)),
            (std::vector<Row>{{2, "two", 2, 0.2}, {3, "three", 3, 0.3}}));
}

}  // namespace
}  // namespace minirel
