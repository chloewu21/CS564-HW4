#pragma once

#include <cstddef>
#include <memory>

#include "executor/executor.h"

namespace minirel {

/**
 * @brief Implementation of the projection executor, which computes expressions on the
 * rows of its child and applies an optional filter. This executor has one child, which
 * produces its input rows. Its physical plan node (PhysicalProjection) contains the
 * expressions the executor should compute (`expressions`) and the filter expression it
 * uses (`predicate`).
 *
 * The schema of the output batches of the projection executor is defined by the output schema
 * of the node. These rows are computed by the expressions that are passed in with the physical
 * plan node. For example, the output of `SELECT name, 4 - class_year FROM Students`
 * can be represented as a projection with two expressions: `name` and `4 - class_year`. The child
 * executor would give the projection executor the rows of the `Students` table. The projection
 * physical plan node would store the two expressions `name` (a column reference expression) and 
 * `4 - class_year` (an arithmetic expression) in the `expressions` vector. Then, we can just 
 * evaluate these expressions on the row of the child to compute the output of the projection.
 * 
 * Additionally, the projection executor can have a filter expression (`predicate`) that is applied 
 * to the rows of the child. As a result, a batch of the output can contain the rows of several batches 
 * of the child, and the projection executor can return in the middle of a batch of a child. This
 * state must be handled by the projection executor. 
 * 
 * Since the filter is ran before the expression evaluation, the expressions should only be evaluated 
 * on the rows that satisfy the predicate. For example, the expression `100 / n` fails with DivisionByZero 
 * for a row in which `n` is 0. If the predicate is `n <> 0`, these rows should not be a part of the output,
 * so the projection should not fail.
 *
 * You should familiarize yourself with the API of the Expression and Batch classes (see
 * expression.h and batch.h), as you will use these to evaluate the expressions and to
 * build the output batches. You should take into account that the predicate can use columns
 * of the child that are not part of the output.
 */
class ProjectionExecutor : public Executor {
 public:
  /**
   * @brief Constructor.
   *
   * @param context Context of the executor
   * @param plan Plan of the projection
   * @param child Executor that produces the input rows
   */
  ProjectionExecutor(ExecutorContext context,
                     std::shared_ptr<const PhysicalProjection> plan,
                     std::unique_ptr<Executor> child);

  // Functions that you must implement for the projection executor.

  /**
   * @brief Initializes the projection executor. You can assume that this function is 
   * called before the first call to next(). This function should reset the projection. 
   * In other words, it should set state appropriately so that the next call to next() 
   * produces the output from the first row of its child. This function is responsible 
   * for initializing its child executor, so it should call init() on the child (`child_`).
   *
   * This function should propagate any errors returned by init() of the child. It
   * should also propagate any errors returned by any other operations that it performs.
   * It should return Ok on success.
   *
   * @return Status
   */
  [[nodiscard]] Status init() override;

  /**
   * @brief This function returns the next batch of the projection's output, and is
   * typically run in a loop to extract all the output rows from the projection executor.
   * You can assume that init() is called before the first call to this function. This function
   * should get the next batch of the child by calling next() on it, and keep the rows
   * that satisfy the predicate of the plan. If the plan has no predicate, it should
   * keep every row of the child's batch. Then, it should evaluate each expression of
   * the plan on the rows that it kept. On success, `batch` contains the next BATCH_SIZE
   * rows of the output, or all of the rows that are left if there are fewer. It has one
   * column for each expression of the plan, and the i-th column holds the results of the
   * i-th expression evaluated on the input rows. Additionally, the rows of the output batch
   * should be in the same order as the rows from the child executor.
   * 
   * An empty batch signals that the projection has no more rows. If some of the rows of
   * the child's batch do not satisfy the predicate, this function should get more
   * batches of the child until it has accumulated BATCH_SIZE rows or the child returns
   * an empty batch. The child has no more rows only when it returns an empty batch. 
   * If the projection has no rows left when the child returns an empty
   * batch, we should return an empty batch with the output schema of the executor. Once
   * this function has returned an empty batch, it should keep returning empty batches
   * until init() is called again.
   * 
   * The output batch can reach BATCH_SIZE rows partway through processing a child batch.
   * In that case, this function should return the full batch, but the remaining rows
   * of the child's batch should not be lost. They should appear in the output of
   * later calls to next().
   * 
   * Since both the predicate and the expressions are Expression instances, you can use 
   * Expression::evaluate to apply the predicates to input batches and to compute the 
   * output columns of the projection. The predicate will return an Integer for each row 
   * of the batch, and a row satisfies the predicate if the Integer value associated with 
   * the row is not 0. You should familiarize yourself with the Expression and Batch APIs
   * (see expression.h and batch.h), as you will use these to evaluate expressions, 
   * build output batches, and access a batch's internal state.
   *
   * This function should propagate any errors returned by next() of the child. It
   * should return Ok on success.
   *
   * @param batch Batch that the next rows of the output are written to
   * @return Status
   */
  [[nodiscard]] Status next(Batch& batch) override;

 private:
  // The physical plan node of the projection.
  std::shared_ptr<const PhysicalProjection> plan_;

  // The child executor.
  std::unique_ptr<Executor> child_;

  Batch curr_child_batch_; // input rows from latest child.next() call
  std::size_t next_row_ = 0; // index of next row to use from curr_child_batch
};

}  // namespace minirel
