#pragma once

#include <memory>
#include <utility>

#include "catalog/catalog.h"
#include "catalog/schema.h"
#include "common/batch.h"
#include "common/status.h"
#include "planner/physical_plan.h"
#include "storage/buffer_manager.h"

namespace minirel {

/**
 * @brief Contains the catalog and buffer manager, which are passed to every executor.
 */
struct ExecutorContext {
  // The catalog, which contains the tables of the database.
  Catalog* catalog = nullptr;

  // The buffer manager (uses your implementation).
  std::shared_ptr<BufferManager> buffer_manager;
};

/**
 * @brief Represents an executor, which computes the output of one node of a physical
 * plan. This is the base class of the executors. There is one derived class for each
 * kind of physical plan node (SeqScanExecutor, ProjectionExecutor, HashJoinExecutor and
 * AggregationExecutor).
 *
 * Executors are stored in a tree structure that has the same shape as the physical plan
 * of the query. For example, the executor tree of the query
 * `SELECT name FROM Students WHERE class_year > 2` has a root of type
 * ProjectionExecutor, and its child is a SeqScanExecutor.
 *
 * An executor produces its output in batches of BATCH_SIZE rows. Only the last batch
 * of its output can have fewer rows. To run a query, the engine calls init() once on the 
 * executor at the root of the tree. Then, it calls next() on this executor repeatedly,
 * and each call returns the next batch of the query's result. The engine stops when next() 
 * returns an empty batch, which signals that there are no more rows to be processed. An 
 * executor gets its input rows in the same way, by calling init() and next() on its children.
 */
class Executor {
 public:
  /**
   * @brief Constructor.
   *
   * @param context Context of the executor
   * @param output_schema Schema of the batches that the executor produces
   */
  Executor(ExecutorContext context, Schema output_schema)
      : context_(std::move(context)), output_schema_(std::move(output_schema)) {}
  virtual ~Executor() = default;

  Executor(const Executor&) = delete;
  Executor& operator=(const Executor&) = delete;

  /**
   * @brief Prepares the executor to produce its output from the beginning. This
   * function is called before the first call to next(). It can also be called again at
   * any later time (e.g., after next() has produced only a part of the output, or after
   * it has produced all of it). After every call to this function, the following calls
   * to next() should produce the whole output of the executor again, starting from its
   * first row. Any state carried over from previous calls to next() should be reset.
   *
   * An executor is responsible for its children, so this function should also call
   * init() on each child of the executor.
   *
   * This function should propagate any errors returned by init() of a child. It should
   * return Ok on success.
   *
   * @return Status
   */
  [[nodiscard]] virtual Status init() = 0;

  /**
   * @brief Produces the next batch of the executor's output. On success, `batch`
   * contains the next rows of the output. `batch` can contain anything when this
   * function is called (e.g., the rows of the previous batch, or no columns at all),
   * and its previous contents should be discarded. The batch that this function
   * produces should have the columns of output_schema(), even if it has no rows. It
   * should have exactly BATCH_SIZE rows, unless the executor has fewer rows left to
   * produce. In that case, it should have all of the rows that are left. Once this 
   * function has returned an empty batch, it should keep returning empty batches 
   * until init() is called again.
   *
   * An executor should not make assumptions about the number of rows in a batch of its
   * child. This is because the tests give executors children that return batches of 
   * smaller sizes than BATCH_SIZE, to test smaller scenarios. A child has no more rows 
   * only when it returns an empty batch, so a batch of a child with fewer than BATCH_SIZE
   * rows does not mean that the child has no more input rows.
   *
   * This function should propagate any errors returned by next() of a child. It should
   * return Ok on success.
   *
   * @param batch Batch that the next rows of the output are written to
   * @return Status
   */
  [[nodiscard]] virtual Status next(Batch& batch) = 0;

  /**
   * @brief Returns the schema of the batches that the executor produces.
   */
  const Schema& output_schema() const { return output_schema_; }

 protected:
  // The executor context.
  ExecutorContext context_;

 private:
  // The schema of the batches that the executor produces.
  Schema output_schema_;
};

/**
 * @brief Builds the tree of executors for a physical plan.
 *
 * @param context Executor context
 * @param plan Physical plan to be executed
 * @return The executor at the root of the tree
 */
std::unique_ptr<Executor> create_executor(const ExecutorContext& context,
                                          const PhysicalPlanPtr& plan);

}  // namespace minirel
