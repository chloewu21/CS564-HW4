#pragma once

#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "catalog/schema.h"
#include "planner/expression.h"
#include "storage/table.h"

namespace minirel {

class PhysicalPlan;

// Physical plan shared pointer type.
using PhysicalPlanPtr = std::shared_ptr<const PhysicalPlan>;

/**
 * @brief Enum of the different kinds of physical plan nodes.
 */
enum class PhysicalPlanKind {
  SeqScan,
  Projection,
  HashJoin,
  Aggregation,
};

/**
 * @brief Represents a node of a physical plan. A physical plan describes how a
 * query is computed. The optimizer produces the physical plan of a query from its
 * logical plan. Each node is executed by an executor, and contains the information
 * that the executor needs to compute its output.
 *
 * Physical plans are stored in a tree structure, where each node can have zero or
 * more children. For example, the physical plan of the query
 * `SELECT name FROM Students WHERE class_year > 2` has a root node of type
 * Projection representing `name`. Its child is a node of type SeqScan, which
 * computes both the scan of the `Students` table and the filter `class_year > 2`.
 */
class PhysicalPlan {
 public:
  virtual ~PhysicalPlan() = default;

  /**
   * @brief Returns the kind of the node.
   */
  PhysicalPlanKind kind() const { return kind_; }

  /**
   * @brief Returns the schema of the node's output. This is also the schema of
   * the batches that the node's executor produces.
   */
  const Schema& schema() const { return schema_; }

  /**
   * @brief Returns the children of the node.
   */
  const std::vector<PhysicalPlanPtr>& children() const { return children_; }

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
  PhysicalPlan(PhysicalPlanKind kind, Schema schema,
               std::vector<PhysicalPlanPtr> children = {})
      : kind_(kind), schema_(std::move(schema)), children_(std::move(children)) {}

 private:
  PhysicalPlanKind kind_;
  Schema schema_;
  std::vector<PhysicalPlanPtr> children_;
};

/**
 * @brief Represents a physical plan node of type SeqScan, which reads the rows of
 * a table and applies an optional filter. This node has no children. It is
 * executed by SeqScanExecutor.
 */
class PhysicalSeqScan : public PhysicalPlan {
 public:
  /**
   * @brief Constructor.
   *
   * @param table Table to read
   * @param schema Schema of the scan's output
   * @param predicate Filter of the scan, or nullptr if it has none
   */
  PhysicalSeqScan(Table* table, Schema schema, ExprPtr predicate = nullptr);

  // The table that is read.
  Table* const table;

  // The filter of the scan. If it is null, the scan keeps every row of the table.
  const ExprPtr predicate;

  std::string describe() const override;
};

/**
 * @brief Represents a physical plan node of type Projection, which computes
 * expressions on the rows of its child and applies an optional filter. This node
 * has one child. It is executed by ProjectionExecutor.
 */
class PhysicalProjection : public PhysicalPlan {
 public:
  /**
   * @brief Constructor.
   *
   * @param child Plan that produces the input rows
   * @param expressions Expressions to compute
   * @param schema Schema of the projection's output
   * @param predicate Filter of the projection, or nullptr if it has none
   */
  PhysicalProjection(PhysicalPlanPtr child, std::vector<ExprPtr> expressions,
                     Schema schema, ExprPtr predicate = nullptr);

  // The expressions to compute. Each expression produces one column of the output.
  const std::vector<ExprPtr> expressions;

  // The filter of the projection. If it is null, the projection keeps every row
  // of its child.
  const ExprPtr predicate;

  const PhysicalPlanPtr& child() const { return children()[0]; }
  std::string describe() const override;
};

/**
 * @brief Represents a physical plan node of type HashJoin, which is an inner join
 * that uses the hash join algorithm. This node has two children, which are the
 * left and right inputs of the join. It is executed by HashJoinExecutor.
 */
class PhysicalHashJoin : public PhysicalPlan {
 public:
  /**
   * @brief Constructor.
   *
   * @param left Plan that produces the left input rows
   * @param right Plan that produces the right input rows
   * @param left_keys Join key expressions of the left child
   * @param right_keys Join key expressions of the right child
   */
  PhysicalHashJoin(PhysicalPlanPtr left, PhysicalPlanPtr right,
                   std::vector<ExprPtr> left_keys, std::vector<ExprPtr> right_keys);

  // The join key. The expressions in `left_keys` are evaluated on the rows of the
  // left child, and the expressions in `right_keys` are evaluated on the rows of
  // the right child. If there are no keys, the join is a cross product.
  const std::vector<ExprPtr> left_keys;
  const std::vector<ExprPtr> right_keys;

  // Getter functions.
  const PhysicalPlanPtr& left() const { return children()[0]; }
  const PhysicalPlanPtr& right() const { return children()[1]; }
  std::string describe() const override;
};

/**
 * @brief Represents a physical plan node of type Aggregation, which computes
 * aggregate functions over the rows of its child. This node has one child. It is
 * executed by AggregationExecutor.
 */
class PhysicalAggregation : public PhysicalPlan {
 public:
  /**
   * @brief Constructor.
   *
   * @param child Plan that produces the input rows
   * @param aggregates Aggregate functions to compute
   */
  PhysicalAggregation(PhysicalPlanPtr child, std::vector<AggregateCall> aggregates);

  // The aggregate functions to compute.
  const std::vector<AggregateCall> aggregates;

  const PhysicalPlanPtr& child() const { return children()[0]; }
  std::string describe() const override;
};

}  // namespace minirel
