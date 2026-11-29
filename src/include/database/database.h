#pragma once

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

#include "catalog/catalog.h"
#include "catalog/schema.h"
#include "common/batch.h"
#include "common/status.h"
#include "executor/executor.h"
#include "optimizer/optimizer.h"
#include "planner/logical_plan.h"
#include "planner/physical_plan.h"
#include "storage/buffer_manager.h"

namespace minirel {

/**
 * @brief The result of running a SQL statement.
 */
struct QueryResult {
  // For a SELECT statement, these members contain the columns of the result and
  // the batches of rows that the query produced. Otherwise, they are empty.
  Schema schema;
  std::vector<Batch> batches;

  // A message for the user. This is used for both errors and output from EXPLAIN statements.
  std::string message;

  /**
   * @brief Returns the total number of rows in the result.
   */
  std::size_t num_rows() const;

  /**
   * @brief Returns every row of the result, in the order they were produced.
   */
  std::vector<Row> rows() const;

  /**
   * @brief Returns the result formatted as a table, for printing.
   */
  std::string to_string() const;
};

/**
 * @brief Database engine. It runs SQL statements and keeps the state of the engine 
 * (catalog, buffer manager, queries, etc.).
 */
class Database {
 public:
  /**
   * @brief Constructs an empty database.
   */
  explicit Database(std::shared_ptr<BufferManager> buf_mgr);

  /**
   * @brief Main function for executing queries. It runs one or more SQL statements.
   *
   * This function returns ParseError if `sql` is not valid SQL,
   * NotSupported if a statement uses a feature that the engine does not
   * support, and BindError (or TableNotFound, or TableExists) if a statement
   * is invalid. It also propagates any errors returned by the executors. It 
   * returns Ok on success.
   *
   * @param sql SQL statements to run
   * @param result Result of the last statement
   * @return Status
   */
  [[nodiscard]] Status execute(const std::string& sql, QueryResult& result);

  /**
   * @brief Appends the rows of a text file to a table. The file must be
   * formatted with one row per line, and the values of a row must be separated by 
   * the `|` character. The values of each row must also appear in the order of
   * the table's columns, and must be appropriately typed.
   *
   * This function returns TableNotFound if there is no table called
   * `table_name`, BadFile if the file cannot be opened, and InvalidArgument
   * if a line does not have one value of the right type for every column of
   * the table. It returns Ok on success.
   *
   * @param table_name Name of the table to append to
   * @param path Path of the text file
   * @param delimiter Character that separates the values of a row
   * @param result Result whose message reports the number of rows
   * @return Status
   */
  [[nodiscard]] Status import_file(const std::string& table_name,
                                   const std::string& path, char delimiter,
                                   QueryResult& result);

  /**
   * @brief Builds the logical plan of a SELECT statement.
   *
   * This function throws QueryError if the statement cannot be planned.
   *
   * @param sql A SELECT statement
   * @return The statement's logical plan
   */
  LogicalPlanPtr logical_plan(const std::string& sql) const;

  /**
   * @brief Builds the physical plan of a SELECT statement.
   *
   * This function throws QueryError if the statement cannot be planned.
   *
   * @param sql A SELECT statement
   * @return The statement's physical plan
   */
  PhysicalPlanPtr physical_plan(const std::string& sql) const;

  /**
   * @brief Executor engine method (runs a physical plan).
   *
   * This function returns InvalidBatch if the executor at the root of the
   * plan produces a batch that has more than BATCH_SIZE rows or does not
   * have the columns of the plan's schema. It also propagates any errors
   * returned by the executors. It returns Ok on success.
   *
   * @param plan Physical plan to run
   * @param result Result of the plan
   * @return Status
   */
  [[nodiscard]] Status run(const PhysicalPlanPtr& plan, QueryResult& result);

  Catalog& catalog() { return catalog_; }
  BufferManager& buffer_manager() { return *buf_mgr_; }

  /**
   * @brief Returns the context of the physical plans, used to construct executors. 
   */
  ExecutorContext context() { return ExecutorContext{&catalog_, buf_mgr_}; }

 private:
  std::shared_ptr<BufferManager> buf_mgr_;
  Catalog catalog_;
};

}  // namespace minirel
