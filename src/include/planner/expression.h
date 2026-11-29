#pragma once

#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "common/batch.h"
#include "common/types.h"

namespace minirel {

class Expression;

// Expression shared pointer type.
using ExprPtr = std::shared_ptr<const Expression>;

/**
 * @brief Enum of the different kinds of expressions.
 */
enum class ExprKind { ColumnRef, Constant, Comparison, Arithmetic, Logic };

/**
 * @brief Represents an expression in a query. Expressions are used in predicates,
 * projections, and aggregations. They can be constants, column references, or
 * combinations of other expressions using comparison, arithmetic, or logical
 * operators.
 * 
 * Expressions are stored in a tree structure, where each expression can have zero
 * or more children. For example, the expression `(class_year > 2) AND (gpa >= 3.5)`
 * has a root node of type Logic and two children of type Comparison. In the child
 * expressions, the left child of the first comparison expression is a ColumnRef 
 * representing `class_year`, and the right child is a Constant representing `2`.
 */
class Expression {
 public:
  virtual ~Expression() = default;

  /**
   * @brief Returns the kind of the expression.
   */
  ExprKind kind() const { return kind_; }

  /**
   * @brief Returns the type of the values the expression produces.
   */
  TypeId type() const { return type_; }

  /**
   * @brief Returns the children of the expression.
   */
  const std::vector<ExprPtr>& children() const { return children_; }

  /**
   * @brief Evaluates the expression on every row of `batch`. The engine
   * iterates over the rows of the batch and evaluates the expression for each row.
   * The returned ColumnVector has one row for each row of the batch.
   *
   * This function throws QueryError with the status DivisionByZero if an
   * Integer is divided by zero. Otherwise, it returns the ColumnVector containing
   * the values of the expression evaluated for each row of the batch.
   *
   * @param batch Batch to evaluate the expression on
   * @return The values of the expression, one per row of the batch
   */
  virtual ColumnVector evaluate(const Batch& batch) const = 0;

  /**
   * @brief Returns the expression formatted as text, e.g., `(class_year > 2)`.
   * You can use this function for debugging.
   */
  virtual std::string to_string() const = 0;

  /**
   * @brief Returns a copy of this expression that has `children` as its
   * children instead of the current children.
   *
   * @param children Children of the new expression
   * @return The new expression
   */
  virtual ExprPtr with_children(std::vector<ExprPtr> children) const = 0;

 protected:
  /**
   * @brief Constructor for the derived classes.
   *
   * @param kind Kind of the expression
   * @param type Type of the values the expression produces
   * @param children Children of the expression
   */
  Expression(ExprKind kind, TypeId type, std::vector<ExprPtr> children = {})
      : kind_(kind), type_(type), children_(std::move(children)) {}

 private:
  ExprKind kind_;
  TypeId type_;
  std::vector<ExprPtr> children_;
};

/**
 * @brief Represents a expression of type ColumnRef, which is used to 
 * reference a column in a table or the output of an executor. 
 */
class ColumnRefExpression : public Expression {
 public:
  /**
   * @brief Constructor.
   *
   * @param index Index of the column in the input batch, starting from 0
   * @param type Type of the column
   * @param name Name of the column, which is only used to print the expression
   */
  ColumnRefExpression(std::size_t index, TypeId type, std::string name)
      : Expression(ExprKind::ColumnRef, type), index_(index), name_(std::move(name)) {}

  // Getter functions for the index and the name of the column.
  std::size_t index() const { return index_; }
  const std::string& name() const { return name_; }

  ColumnVector evaluate(const Batch& batch) const override;
  std::string to_string() const override { return name_; }
  ExprPtr with_children(std::vector<ExprPtr> children) const override;

 private:
  std::size_t index_;
  std::string name_;
};

/**
 * @brief Represents an expression of type Constant.
 */
class ConstantExpression : public Expression {
 public:
  /**
   * @brief Constructor.
   */
  explicit ConstantExpression(Value value)
      : Expression(ExprKind::Constant, value.type()), value_(std::move(value)) {}

  const Value& value() const { return value_; }

  ColumnVector evaluate(const Batch& batch) const override;
  std::string to_string() const override;
  ExprPtr with_children(std::vector<ExprPtr> children) const override;

 private:
  Value value_;
};

// Enum for comparison operators (=, <>, <, <=, > and >=).
enum class ComparisonOp { Equal, NotEqual, Less, LessEqual, Greater, GreaterEqual };

/**
 * @brief Represents an expression of type Comparison. This expression has two children, 
 * which are the left and right operands of the comparison.
 */
class ComparisonExpression : public Expression {
 public:
  /**
   * @brief Constructs the comparison `left op right`.
   *
   * @param op Comparison operator
   * @param left Expression on the left of the operator
   * @param right Expression on the right of the operator
   */
  ComparisonExpression(ComparisonOp op, ExprPtr left, ExprPtr right);

  // Getter functions.
  ComparisonOp op() const { return op_; }
  const ExprPtr& left() const { return children()[0]; }
  const ExprPtr& right() const { return children()[1]; }

  ColumnVector evaluate(const Batch& batch) const override;
  std::string to_string() const override;
  ExprPtr with_children(std::vector<ExprPtr> children) const override;

 private:
  ComparisonOp op_;
};

// Enum for arithmetic operators (+, -, *, / and %).
enum class ArithmeticOp { Add, Subtract, Multiply, Divide, Modulo };

/**
 * @brief Represents an expression of type Arithmetic. This expression has two children,
 * which are the left and right operands of the arithmetic operation.
 */
class ArithmeticExpression : public Expression {
 public:
  /**
   * @brief Constructs the arithmetic operation `left op right`.
   *
   * @param op Arithmetic operator
   * @param left Expression on the left of the operator
   * @param right Expression on the right of the operator
   */
  ArithmeticExpression(ArithmeticOp op, ExprPtr left, ExprPtr right);

  // Getter functions.
  ArithmeticOp op() const { return op_; }
  const ExprPtr& left() const { return children()[0]; }
  const ExprPtr& right() const { return children()[1]; }

  ColumnVector evaluate(const Batch& batch) const override;
  std::string to_string() const override;
  ExprPtr with_children(std::vector<ExprPtr> children) const override;

 private:
  ArithmeticOp op_;
};

// Enum for logic operators (AND, OR and NOT).
enum class LogicOp { And, Or, Not };

/**
 * @brief Represents an expression of type Logic. This expression has multiple children
 * for AND and OR operators and one child for the NOT operator. The children are 
 * expressions that evaluate to 1/0 integer values (representing true/false).
 */
class LogicExpression : public Expression {
 public:
  /**
   * @brief Constructs the logic operation that applies `op` to `children`.
   *
   * This constructor throws QueryError with the status BindError if a child
   * is not of type Integer, or if the number of children is wrong for the
   * operator.
   *
   * @param op Logic operator
   * @param children Expressions that the operator combines
   */
  LogicExpression(LogicOp op, std::vector<ExprPtr> children);

  LogicOp op() const { return op_; }

  ColumnVector evaluate(const Batch& batch) const override;
  std::string to_string() const override;
  ExprPtr with_children(std::vector<ExprPtr> children) const override;

 private:
  LogicOp op_;
};

// Helpers for building expressions.
ExprPtr make_column_ref(std::size_t index, TypeId type, std::string name);
ExprPtr make_constant(Value value);
ExprPtr make_comparison(ComparisonOp op, ExprPtr left, ExprPtr right);
ExprPtr make_arithmetic(ArithmeticOp op, ExprPtr left, ExprPtr right);
ExprPtr make_and(ExprPtr left, ExprPtr right);
ExprPtr make_or(ExprPtr left, ExprPtr right);
ExprPtr make_not(ExprPtr child);

// Helpers for analyzing and transforming expressions.

/**
 * @brief Splits 'AND' logical expressions into their individual component expressions.
 *
 * @param predicate Predicate to split
 * @return The parts of the predicate
 */
std::vector<ExprPtr> split_conjunction(const ExprPtr& predicate);

/**
 * @brief Joins predicates with 'AND' logical operator.
 *
 * @param predicates Predicates to join
 * @return The joined predicate, or nullptr if `predicates` is empty
 */
ExprPtr make_conjunction(const std::vector<ExprPtr>& predicates);

/**
 * @brief Returns the indexes of the columns that an expression references.
 *
 * @param expr Expression to analyze
 * @return The indexes of the columns
 */
std::vector<std::size_t> referenced_columns(const ExprPtr& expr);

/**
 * @brief Returns a copy of `expr` in which every reference to column `i` is
 * replaced by a reference to column `mapping(i)`. This is needed when an
 * expression is moved to a place in the plan where the columns of its input
 * have different indexes.
 *
 * @param expr Expression to copy
 * @param mapping Function that maps the old index of a column to its new index
 * @return The new expression
 */
ExprPtr remap_columns(const ExprPtr& expr,
                      const std::function<std::size_t(std::size_t)>& mapping);

// Aggregate helper functions.

// Enum for aggregate function types (COUNT(*), COUNT(x), SUM(x), MIN(x), MAX(x) and
// AVG(x)).
enum class AggregateFunction { CountStar, Count, Sum, Min, Max, Avg };

/**
 * @brief Represents an aggregate function call in a query.
 */
struct AggregateCall {
  // The aggregate function type.
  AggregateFunction function = AggregateFunction::CountStar;

  // The expression whose values are aggregated. 
  ExprPtr argument;

  /**
   * @brief Returns the type of the aggregate's result. The result of
   * COUNT(*) and COUNT(x) is an Integer, and the result of AVG(x) is a
   * Double. The result of SUM(x), MIN(x) and MAX(x) has the same type as x.
   */
  TypeId result_type() const;

  /**
   * @brief Returns the aggregate function formatted as text.
   */
  std::string to_string() const;
};

}  // namespace minirel
