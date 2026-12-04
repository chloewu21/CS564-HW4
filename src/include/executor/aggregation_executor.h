#pragma once

#include <memory>

#include "executor/executor.h"

namespace minirel {

/**
 * @brief Implementation of the aggregation executor, which computes aggregate functions
 * over the rows of its child. This executor has one child, which produces its input
 * rows. Its physical plan node (PhysicalAggregation) contains the aggregate functions
 * the executor should compute (`aggregates`).
 *
 * The output of the aggregation executor is a single batch that contains exactly one
 * row. This row has one column for each aggregate function of the plan, in the order of
 * the plan's aggregates. Each aggregate function is an AggregateCall instance, which
 * contains the type of the function (`function`) and the expression that it aggregates
 * (`argument`). For example, the output of
 * `SELECT COUNT(*), AVG(class_year) FROM Students` can be represented as an aggregation
 * with two aggregate functions. The child executor would give the aggregation executor
 * the rows of the `Students` table. The aggregation physical plan node would store
 * `COUNT(*)` and `AVG(class_year)` in the `aggregates` vector, and the argument of
 * `AVG(class_year)` is `class_year` (a column reference expression). Then, we can
 * evaluate this argument on the rows of the child and aggregate its values to compute
 * the output of the aggregation.
 *
 * Below are the results of the aggregate functions, where x is the value of the
 * argument for a row.
 *
 *     COUNT(*)    the number of rows, as an Integer
 *     COUNT(x)    the number of rows, as an Integer
 *     SUM(x)      the sum of x, with the same type as x (Integer or Double)
 *     MIN(x)      the smallest x, with the same type as x
 *     MAX(x)      the largest x, with the same type as x
 *     AVG(x)      the sum of x divided by the number of rows, as a Double
 *
 * COUNT(*) has no argument, so the argument of its AggregateCall is null. COUNT(x) has
 * the same result as COUNT(*), since the engine has no NULL values. MIN and MAX compare
 * values with the < operator of the Value class, which orders strings in the same way
 * as std::string. If the child produces no rows, the output should still be one row. In
 * this row, COUNT is 0, and every other aggregate function returns the zero value of its 
 * result type.
 *
 * The aggregation executor needs every row of its child to compute its output row. 
 * The child can produce these rows over several batches. The aggregation executor 
 * also returns its output row only once. Subsequent calls to next() should return an
 * empty batch, until init() is called again.
 *
 * You should familiarize yourself with the API of the Expression class, Batch class, the
 * AggregateCall struct, and the Value class (see expression.h, batch.h and types.h), as
 * you will use these to evaluate the arguments, to compute the results of the aggregate
 * functions and to build the output batch.
 */
class AggregationExecutor : public Executor {
 public:
  /**
   * @brief Constructor.
   *
   * @param context Context of the executor
   * @param plan Plan of the aggregation
   * @param child Executor that produces the input rows
   */
  AggregationExecutor(ExecutorContext context,
                      std::shared_ptr<const PhysicalAggregation> plan,
                      std::unique_ptr<Executor> child);

  // Functions that you must implement for the aggregation executor.

  /**
   * @brief Initializes the aggregation executor. You can assume that this function 
   * is called before the first call to next(). This function should reset the state
   * appropriately so that the next call to next() computes the aggregate result again,
   * starting from the first row of the child. This function is responsible for
   * initializing its child executor, so it should call init() on the child (`child_`).
   * This function should also discard any state that the previous calls to next() left
   * behind.
   *
   * This function should propagate any errors returned by init() of the child. It
   * should return Ok on success.
   *
   * @return Status
   */
  [[nodiscard]] Status init() override;

  /**
   * @brief This function computes the output of the aggregation. You can assume that
   * init() is called before the first call to this function. The aggregation executor
   * produces its whole output in the first call to this function, since the output has
   * only one row. This call should get every batch of the child by calling next() on it
   * until the child returns an empty batch. Then it should compute the result of each
   * aggregate function of the plan over the rows of these batches. On success, 
   * `batch` contains the one output row of the aggregation. It has one column for each
   * aggregate function of the plan, and the i-th column holds the result of the i-th 
   * aggregate function. If the child produces no rows, `batch` should still contain one 
   * row, as described in the class comment above.
   *
   * Every call to this function after the first one should not read from the child or compute
   * the aggregate functions again. Instead, we should return an empty batch with the output
   * schema of the executor, until init() is called again.
   *
   * Since the argument of an aggregate function is an Expression instance, you can use
   * Expression::evaluate to compute its values from the child's input data. COUNT(*) has no
   * argument, so you should check that the argument is not null before you evaluate it.
   * You should familiarize yourself with the Expression API, Batch API, the
   * AggregateCall struct, and the Value class (see expression.h, batch.h and types.h),
   * as you will use these to evaluate the arguments, compute the results, and build the
   * output batch.
   *
   * This function should propagate any errors returned by next() of the child. It
   * should return Ok on success.
   *
   * @param batch Batch that the output row of the aggregation is written to
   * @return Status
   */
  [[nodiscard]] Status next(Batch& batch) override;

 private:
  // The physical plan node of the aggregation.
  std::shared_ptr<const PhysicalAggregation> plan_;

  // The child executor.
  std::unique_ptr<Executor> child_;

  bool done = false; // if executor has already been called and returned the aggregated row
};

}  // namespace minirel
