#pragma once

#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "catalog/schema.h"
#include "planner/expression.h"
#include "storage/table.h"

namespace minirel {

class LogicalPlan;

// Logical plan shared pointer type.
using LogicalPlanPtr = std::shared_ptr<const LogicalPlan>;

/**
 * @brief Enum of the different kinds of logical plan nodes.
 */
enum class LogicalPlanKind { Scan, Selection, Projection, Join, Aggregation };

/**
 * @brief Represents a node of a logical plan. A logical plan describes what a query
 * computes, but not how it is computed. The binder produces the logical plan of a
 * query, and the optimizer turns it into a physical plan.
 *
 * Logical plans are stored in a tree structure, where each node can have zero or
 * more children. For example, the logical plan of the query
 * `SELECT name FROM Students WHERE class_year > 2` has a root node of type
 * Projection representing `name`. Its child is a node of type Selection representing
 * `class_year > 2`, and the child of that node is a node of type Scan representing
 * the `Students` table.
 */
class LogicalPlan {
 public:
  virtual ~LogicalPlan() = default;

  /**
   * @brief Returns the kind of the node.
   */
  LogicalPlanKind kind() const { return kind_; }

  /**
   * @brief Returns the schema of the node's output.
   */
  const Schema& schema() const { return schema_; }

  /**
   * @brief Returns the children of the node.
   */
  const std::vector<LogicalPlanPtr>& children() const { return children_; }

  /**
   * @brief Returns this node formatted as text (without its children).
   */
  virtual std::string describe() const = 0;

  /**
   * @brief Returns the whole plan formatted as text, with one node per line.
   * You can use this function for debugging.
   */
  std::string to_string() const;

 protected:
  /**
   * @brief Constructor.
   *
   * @param kind Kind of the node
   * @param schema Schema of the node's output
   * @param children Children of the node
   */
  LogicalPlan(LogicalPlanKind kind, Schema schema,
              std::vector<LogicalPlanPtr> children = {})
      : kind_(kind), schema_(std::move(schema)), children_(std::move(children)) {}

 private:
  LogicalPlanKind kind_;
  Schema schema_;
  std::vector<LogicalPlanPtr> children_;
};

/**
 * @brief Represents a logical plan node of type Scan, which reads the rows of a
 * table. This node has no children.
 */
class LogicalScan : public LogicalPlan {
 public:
  /**
   * @brief Constructor.
   *
   * @param table Table to read
   * @param alias Name that the query uses for the table
   */
  LogicalScan(Table* table, std::string alias);

  // The table that is read.
  Table* const table;

  // The name that the query uses for the table.
  const std::string alias;

  std::string describe() const override;
};

/**
 * @brief Represents a logical plan node of type Selection, which keeps the rows
 * of its child that satisfy a predicate. This node has one child.
 */
class LogicalSelection : public LogicalPlan {
 public:
  /**
   * @brief Constructor.
   *
   * @param child Plan that produces the input rows
   * @param predicate Predicate that decides which rows are kept
   */
  LogicalSelection(LogicalPlanPtr child, ExprPtr predicate);

  // The predicate that decides which rows are kept.
  const ExprPtr predicate;

  const LogicalPlanPtr& child() const { return children()[0]; }
  std::string describe() const override;
};

/**
 * @brief Represents a logical plan node of type Projection, which computes
 * expressions on the rows of its child. This node has one child.
 */
class LogicalProjection : public LogicalPlan {
 public:
  /**
   * @brief Constructor.
   *
   * @param child Plan that produces the input rows
   * @param expressions Expressions to compute
   * @param names Names of the output columns, one for every expression
   */
  LogicalProjection(LogicalPlanPtr child, std::vector<ExprPtr> expressions,
                    std::vector<std::string> names);

  // The expressions to compute.
  const std::vector<ExprPtr> expressions;

  const LogicalPlanPtr& child() const { return children()[0]; }
  std::string describe() const override;
};

/**
 * @brief Represents a logical plan node of type Join (inner join). This node has
 * two children, which are the left and right inputs of the join.
 */
class LogicalJoin : public LogicalPlan {
 public:
  /**
   * @brief Constructor.
   *
   * @param left Plan that produces the left input rows
   * @param right Plan that produces the right input rows
   * @param condition Join condition, or nullptr for a cross product
   */
  LogicalJoin(LogicalPlanPtr left, LogicalPlanPtr right, ExprPtr condition);

  // The join condition. If it is null, the join is a cross product.
  const ExprPtr condition;

  // Getter functions.
  const LogicalPlanPtr& left() const { return children()[0]; }
  const LogicalPlanPtr& right() const { return children()[1]; }
  std::string describe() const override;
};

/**
 * @brief Represents a logical plan node of type Aggregation, which computes
 * aggregate functions over the rows of its child. This node has one child.
 */
class LogicalAggregation : public LogicalPlan {
 public:
  /**
   * @brief Constructor.
   *
   * @param child Plan that produces the input rows
   * @param aggregates Aggregate functions to compute
   */
  LogicalAggregation(LogicalPlanPtr child, std::vector<AggregateCall> aggregates);

  // The aggregate functions to compute.
  const std::vector<AggregateCall> aggregates;

  const LogicalPlanPtr& child() const { return children()[0]; }
  std::string describe() const override;
};

/**
 * @brief Returns the schema of the output of an aggregation, which has one column
 * for every aggregate function.
 *
 * @param aggregates Aggregate functions of the aggregation
 * @return The schema of the aggregation's output
 */
Schema aggregation_schema(const std::vector<AggregateCall>& aggregates);

}  // namespace minirel
