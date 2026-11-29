#include "executor/aggregation_executor.h"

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
TEST(AggregationExecutorTest, ExampleTest) {
  // Set up a database with a buffer pool that has 16 frames.
  Database db(std::make_shared<LRUBufferManager>(16));

  // Set up a table with five rows with ValuesExecutor.
  const Schema input({Column("University", TypeId::Varchar),
                      Column("Students Enrolled", TypeId::Integer),
                      Column("Cost of Attendance", TypeId::Double)});
  const std::vector<Row> rows{
    {"University of Wisconsin-Madison", 50940, 65120.00},
    {"University of Wisconsin--Milwaukee", 22662, 24005.00},
    {"University of Wisconsin--Eau Claire", 9001, 19722.00},
    {"University of Wisconsin--La Crosse", 10478, 21109.00},
    {"University of Wisconsin--Green Bay", 12059, 17721.00}
  };
  auto child = std::make_unique<test::ValuesExecutor>(db.context(), input, rows);

  // Set up aggregates to compute the maximum and average cost of attendance of these universities.
  const std::vector<AggregateCall> aggregates{
    {AggregateFunction::Max, test::col(input, "Cost of Attendance")},
    {AggregateFunction::Avg, test::col(input, "Cost of Attendance")}
  };

  // Create the physical plan and the aggregation executor.
  auto plan = std::make_shared<PhysicalAggregation>(test::values_plan(input), aggregates);
  AggregationExecutor aggregation(db.context(), plan, std::move(child));

  // Run the aggregation executor and validate results.
  ASSERT_EQ(aggregation.init(), Status::Ok);
  Batch batch;
  ASSERT_EQ(aggregation.next(batch), Status::Ok);
  ASSERT_EQ(batch.num_rows(), 1u);
  EXPECT_EQ(batch.row(0), (Row{65120.00, 29535.40}));

  // Assert that the next call to next() returns an empty batch.
  ASSERT_EQ(aggregation.next(batch), Status::Ok);
  EXPECT_TRUE(batch.empty());
}

}  // namespace
}  // namespace minirel
