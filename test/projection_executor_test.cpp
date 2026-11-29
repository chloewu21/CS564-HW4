#include "executor/projection_executor.h"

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
TEST(ProjectionExecutorTest, ExampleTest) {
  // Set up a database with a buffer pool that has 16 frames.
  Database db(std::make_shared<LRUBufferManager>(16));

  // Set up a table with three rows, then create a ValuesExecutor that produces
  // these rows. You can use the ValuesExecutor as a child executor to input rows
  // to executors of your choice. This is helpful if you want to test out certain
  // scenarios without having to create a table and fill it with rows.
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

  // The plan has one expression for every column of the output. 
  const std::vector<ExprPtr> expressions{test::col(input, "University"), test::col(input, "Cost of Attendance")};
  const Schema output({Column("University", TypeId::Varchar), Column("Cost of Attendance", TypeId::Double)});
  
  // Create the physical plan and the projection executor. 
  auto plan = std::make_shared<PhysicalProjection>(test::values_plan(input), expressions,
                                                   output);
  ProjectionExecutor projection(db.context(), plan, std::move(child));

  // Run the projection executor and validate results.
  EXPECT_EQ(test::run(projection), (std::vector<Row>{
    {"University of Wisconsin-Madison", 65120.00}, 
    {"University of Wisconsin--Milwaukee", 24005.00}, 
    {"University of Wisconsin--Eau Claire", 19722.00}, 
    {"University of Wisconsin--La Crosse", 21109.00},
    {"University of Wisconsin--Green Bay", 17721.00}}));
}

}  // namespace
}  // namespace minirel
