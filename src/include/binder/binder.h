#pragma once

#include <string>
#include <vector>

#include "catalog/catalog.h"
#include "catalog/schema.h"
#include "common/types.h"
#include "planner/expression.h"
#include "planner/logical_plan.h"

// Types of the abstract syntax tree (AST) produced by the SQL parser. See
// the sql-parser library (in third_party/sql-parser) for details.
namespace hsql {
struct CreateStatement;
struct Expr;
struct InsertStatement;
struct SelectStatement;
struct TableRef;
}  // namespace hsql

namespace minirel {

/**
 * @brief Turns the abstract syntax tree (AST) produced by the SQL parser
 * into a logical plan.
 *
 * The AST only describes the text of a query, as it contains the names of
 * tables and columns as they were typed. The binder looks those names up in
 * the catalog ("binds" them), checks that the query makes sense 
 * (e.g., that it does not compare a string with a number), and builds the
 * tree of logical operators that computes the query's result.
 *
 * Every function of this class throws QueryError if the statement is not
 * supported (NotSupported) or is invalid (BindError).
 */
class Binder {
 public:
  explicit Binder(const Catalog& catalog) : catalog_(catalog) {}

  /**
   * @brief Builds the logical plan of a SELECT statement.
   */
  LogicalPlanPtr bind_select(const hsql::SelectStatement& statement) const;

  /**
   * @brief Returns the schema of the table that a CREATE TABLE statement
   * creates.
   */
  Schema bind_create(const hsql::CreateStatement& statement) const;

  /**
   * @brief Returns the row that an INSERT statement adds to `table`.
   */
  Row bind_insert(const hsql::InsertStatement& statement, const Table& table) const;

 private:
  struct AggregationContext;

  LogicalPlanPtr bind_table_ref(const hsql::TableRef* ref) const;
  ExprPtr bind_expression(const hsql::Expr* expr, const Schema& scope,
                          AggregationContext* aggregation) const;
  ExprPtr bind_column_ref(const hsql::Expr* expr, const Schema& scope) const;
  ExprPtr bind_operator(const hsql::Expr* expr, const Schema& scope,
                        AggregationContext* aggregation) const;
  ExprPtr bind_aggregate(const hsql::Expr* expr, const Schema& scope,
                         AggregationContext& aggregation) const;

  const Catalog& catalog_;
};

}  // namespace minirel
