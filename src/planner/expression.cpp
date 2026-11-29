#include "planner/expression.h"

#include <algorithm>
#include <cmath>
#include <set>

#include "common/status.h"

namespace minirel {

namespace {

bool is_numeric(TypeId type) { return type != TypeId::Varchar; }

// Returns the values of a numeric column as doubles.
std::vector<double> to_doubles(const ColumnVector& column) {
  if (column.type() == TypeId::Double) return column.doubles();
  return std::vector<double>(column.ints().begin(), column.ints().end());
}

template <typename T>
bool compare(ComparisonOp op, const T& a, const T& b) {
  switch (op) {
    case ComparisonOp::Equal:        return a == b;
    case ComparisonOp::NotEqual:     return a != b;
    case ComparisonOp::Less:         return a < b;
    case ComparisonOp::LessEqual:    return a <= b;
    case ComparisonOp::Greater:      return a > b;
    case ComparisonOp::GreaterEqual: return a >= b;
  }
  return false;
}

template <typename T>
ColumnVector::Ints compare_all(ComparisonOp op, const std::vector<T>& left,
                               const std::vector<T>& right) {
  ColumnVector::Ints result(left.size());
  for (std::size_t i = 0; i < left.size(); ++i) {
    result[i] = compare(op, left[i], right[i]) ? 1 : 0;
  }
  return result;
}

std::string_view symbol(ComparisonOp op) {
  switch (op) {
    case ComparisonOp::Equal:        return "=";
    case ComparisonOp::NotEqual:     return "<>";
    case ComparisonOp::Less:         return "<";
    case ComparisonOp::LessEqual:    return "<=";
    case ComparisonOp::Greater:      return ">";
    case ComparisonOp::GreaterEqual: return ">=";
  }
  return "?";
}

std::string_view symbol(ArithmeticOp op) {
  switch (op) {
    case ArithmeticOp::Add:      return "+";
    case ArithmeticOp::Subtract: return "-";
    case ArithmeticOp::Multiply: return "*";
    case ArithmeticOp::Divide:   return "/";
    case ArithmeticOp::Modulo:   return "%";
  }
  return "?";
}

std::int64_t apply(ArithmeticOp op, std::int64_t a, std::int64_t b) {
  switch (op) {
    case ArithmeticOp::Add:      return a + b;
    case ArithmeticOp::Subtract: return a - b;
    case ArithmeticOp::Multiply: return a * b;
    case ArithmeticOp::Divide:
      if (b == 0) throw QueryError(Status::DivisionByZero, "division by zero");
      return a / b;
    case ArithmeticOp::Modulo:
      if (b == 0) throw QueryError(Status::DivisionByZero, "modulo by zero");
      return a % b;
  }
  return 0;
}

double apply(ArithmeticOp op, double a, double b) {
  switch (op) {
    case ArithmeticOp::Add:      return a + b;
    case ArithmeticOp::Subtract: return a - b;
    case ArithmeticOp::Multiply: return a * b;
    case ArithmeticOp::Divide:   return a / b;
    case ArithmeticOp::Modulo:   return std::fmod(a, b);
  }
  return 0;
}

void collect_columns(const ExprPtr& expr, std::set<std::size_t>& columns) {
  if (expr->kind() == ExprKind::ColumnRef) {
    columns.insert(static_cast<const ColumnRefExpression&>(*expr).index());
  }
  for (const ExprPtr& child : expr->children()) collect_columns(child, columns);
}

}  // namespace

// ColumnRefExpression implementation.

ColumnVector ColumnRefExpression::evaluate(const Batch& batch) const {
  return batch.column(index_);
}

ExprPtr ColumnRefExpression::with_children(std::vector<ExprPtr>) const {
  return std::make_shared<ColumnRefExpression>(index_, type(), name_);
}

// ConstantExpression implementation.

ColumnVector ConstantExpression::evaluate(const Batch& batch) const {
  const std::size_t n = batch.num_rows();
  switch (value_.type()) {
    case TypeId::Integer: return ColumnVector::Ints(n, value_.as_int());
    case TypeId::Double:  return ColumnVector::Doubles(n, value_.as_double());
    case TypeId::Varchar: return ColumnVector::Strings(n, value_.as_string());
  }
  return ColumnVector();
}

std::string ConstantExpression::to_string() const {
  if (value_.type() == TypeId::Varchar) return "'" + value_.as_string() + "'";
  return value_.to_string();
}

ExprPtr ConstantExpression::with_children(std::vector<ExprPtr>) const {
  return std::make_shared<ConstantExpression>(value_);
}

// ComparisonExpression implementation.

ComparisonExpression::ComparisonExpression(ComparisonOp op, ExprPtr left,
                                           ExprPtr right)
    : Expression(ExprKind::Comparison, TypeId::Integer,
                 {std::move(left), std::move(right)}),
      op_(op) {
  if (is_numeric(this->left()->type()) != is_numeric(this->right()->type())) {
    throw QueryError(Status::BindError,
                     "cannot compare a string with a number in " + to_string());
  }
}

ColumnVector ComparisonExpression::evaluate(const Batch& batch) const {
  const ColumnVector lhs = left()->evaluate(batch);
  const ColumnVector rhs = right()->evaluate(batch);
  if (lhs.type() == TypeId::Varchar) {
    return compare_all(op_, lhs.strings(), rhs.strings());
  }
  if (lhs.type() == TypeId::Integer && rhs.type() == TypeId::Integer) {
    return compare_all(op_, lhs.ints(), rhs.ints());
  }
  return compare_all(op_, to_doubles(lhs), to_doubles(rhs));
}

std::string ComparisonExpression::to_string() const {
  return "(" + left()->to_string() + " " + std::string(symbol(op_)) + " " +
         right()->to_string() + ")";
}

ExprPtr ComparisonExpression::with_children(std::vector<ExprPtr> children) const {
  return std::make_shared<ComparisonExpression>(op_, children.at(0), children.at(1));
}

// ArithmeticExpression implementation.

ArithmeticExpression::ArithmeticExpression(ArithmeticOp op, ExprPtr left,
                                           ExprPtr right)
    : Expression(ExprKind::Arithmetic,
                 left->type() == TypeId::Integer && right->type() == TypeId::Integer
                     ? TypeId::Integer
                     : TypeId::Double,
                 {left, right}),
      op_(op) {
  if (!is_numeric(left->type()) || !is_numeric(right->type())) {
    throw QueryError(Status::BindError,
                     "cannot do arithmetic on a string in " + to_string());
  }
  if (op == ArithmeticOp::Modulo && type() != TypeId::Integer) {
    throw QueryError(Status::BindError,
                     "% needs two integers in " + to_string());
  }
}

ColumnVector ArithmeticExpression::evaluate(const Batch& batch) const {
  const ColumnVector lhs = left()->evaluate(batch);
  const ColumnVector rhs = right()->evaluate(batch);
  if (type() == TypeId::Integer) {
    const ColumnVector::Ints& a = lhs.ints();
    const ColumnVector::Ints& b = rhs.ints();
    ColumnVector::Ints result(a.size());
    for (std::size_t i = 0; i < a.size(); ++i) result[i] = apply(op_, a[i], b[i]);
    return result;
  }
  const std::vector<double> a = to_doubles(lhs);
  const std::vector<double> b = to_doubles(rhs);
  ColumnVector::Doubles result(a.size());
  for (std::size_t i = 0; i < a.size(); ++i) result[i] = apply(op_, a[i], b[i]);
  return result;
}

std::string ArithmeticExpression::to_string() const {
  return "(" + left()->to_string() + " " + std::string(symbol(op_)) + " " +
         right()->to_string() + ")";
}

ExprPtr ArithmeticExpression::with_children(std::vector<ExprPtr> children) const {
  return std::make_shared<ArithmeticExpression>(op_, children.at(0), children.at(1));
}

// LogicExpression implementation.

LogicExpression::LogicExpression(LogicOp op, std::vector<ExprPtr> children)
    : Expression(ExprKind::Logic, TypeId::Integer, std::move(children)), op_(op) {
  const std::size_t n = this->children().size();
  if (op == LogicOp::Not ? n != 1 : n < 2) {
    throw QueryError(Status::BindError, "wrong number of operands for AND/OR/NOT");
  }
  for (const ExprPtr& child : this->children()) {
    if (child->type() != TypeId::Integer) {
      throw QueryError(Status::BindError,
                       "AND, OR and NOT need conditions, but " +
                           child->to_string() + " is not a condition");
    }
  }
}

ColumnVector LogicExpression::evaluate(const Batch& batch) const {
  const ColumnVector first = children()[0]->evaluate(batch);
  ColumnVector::Ints result(first.size());
  for (std::size_t i = 0; i < result.size(); ++i) {
    const bool value = first.ints()[i] != 0;
    result[i] = (op_ == LogicOp::Not ? !value : value) ? 1 : 0;
  }
  for (std::size_t c = 1; c < children().size(); ++c) {
    const ColumnVector next = children()[c]->evaluate(batch);
    for (std::size_t i = 0; i < result.size(); ++i) {
      const bool value = next.ints()[i] != 0;
      result[i] = (op_ == LogicOp::And ? (result[i] != 0 && value)
                                       : (result[i] != 0 || value))
                      ? 1
                      : 0;
    }
  }
  return result;
}

std::string LogicExpression::to_string() const {
  if (op_ == LogicOp::Not) return "(NOT " + children()[0]->to_string() + ")";
  std::string text = "(";
  for (std::size_t i = 0; i < children().size(); ++i) {
    if (i > 0) text += op_ == LogicOp::And ? " AND " : " OR ";
    text += children()[i]->to_string();
  }
  return text + ")";
}

ExprPtr LogicExpression::with_children(std::vector<ExprPtr> children) const {
  return std::make_shared<LogicExpression>(op_, std::move(children));
}

// ===== Helpers for building expressions =====

ExprPtr make_column_ref(std::size_t index, TypeId type, std::string name) {
  return std::make_shared<ColumnRefExpression>(index, type, std::move(name));
}

ExprPtr make_constant(Value value) {
  return std::make_shared<ConstantExpression>(std::move(value));
}

ExprPtr make_comparison(ComparisonOp op, ExprPtr left, ExprPtr right) {
  return std::make_shared<ComparisonExpression>(op, std::move(left), std::move(right));
}

ExprPtr make_arithmetic(ArithmeticOp op, ExprPtr left, ExprPtr right) {
  return std::make_shared<ArithmeticExpression>(op, std::move(left), std::move(right));
}

ExprPtr make_and(ExprPtr left, ExprPtr right) {
  return std::make_shared<LogicExpression>(
      LogicOp::And, std::vector<ExprPtr>{std::move(left), std::move(right)});
}

ExprPtr make_or(ExprPtr left, ExprPtr right) {
  return std::make_shared<LogicExpression>(
      LogicOp::Or, std::vector<ExprPtr>{std::move(left), std::move(right)});
}

ExprPtr make_not(ExprPtr child) {
  return std::make_shared<LogicExpression>(LogicOp::Not,
                                           std::vector<ExprPtr>{std::move(child)});
}

// Helpers for analyzing and transforming expressions.

std::vector<ExprPtr> split_conjunction(const ExprPtr& predicate) {
  std::vector<ExprPtr> parts;
  if (predicate == nullptr) return parts;
  if (predicate->kind() == ExprKind::Logic &&
      static_cast<const LogicExpression&>(*predicate).op() == LogicOp::And) {
    for (const ExprPtr& child : predicate->children()) {
      std::vector<ExprPtr> child_parts = split_conjunction(child);
      parts.insert(parts.end(), child_parts.begin(), child_parts.end());
    }
  } else {
    parts.push_back(predicate);
  }
  return parts;
}

ExprPtr make_conjunction(const std::vector<ExprPtr>& predicates) {
  if (predicates.empty()) return nullptr;
  if (predicates.size() == 1) return predicates[0];
  return std::make_shared<LogicExpression>(LogicOp::And, predicates);
}

std::vector<std::size_t> referenced_columns(const ExprPtr& expr) {
  std::set<std::size_t> columns;
  if (expr != nullptr) collect_columns(expr, columns);
  return std::vector<std::size_t>(columns.begin(), columns.end());
}

ExprPtr remap_columns(const ExprPtr& expr,
                      const std::function<std::size_t(std::size_t)>& mapping) {
  if (expr == nullptr) return nullptr;
  if (expr->kind() == ExprKind::ColumnRef) {
    const auto& ref = static_cast<const ColumnRefExpression&>(*expr);
    return make_column_ref(mapping(ref.index()), ref.type(), ref.name());
  }
  std::vector<ExprPtr> children;
  children.reserve(expr->children().size());
  for (const ExprPtr& child : expr->children()) {
    children.push_back(remap_columns(child, mapping));
  }
  return expr->with_children(std::move(children));
}

// Aggregate helper functions.

TypeId AggregateCall::result_type() const {
  switch (function) {
    case AggregateFunction::CountStar:
    case AggregateFunction::Count:
      return TypeId::Integer;
    case AggregateFunction::Avg:
      return TypeId::Double;
    case AggregateFunction::Sum:
    case AggregateFunction::Min:
    case AggregateFunction::Max:
      return argument->type();
  }
  return TypeId::Integer;
}

std::string AggregateCall::to_string() const {
  switch (function) {
    case AggregateFunction::CountStar: return "COUNT(*)";
    case AggregateFunction::Count:     return "COUNT(" + argument->to_string() + ")";
    case AggregateFunction::Sum:       return "SUM(" + argument->to_string() + ")";
    case AggregateFunction::Min:       return "MIN(" + argument->to_string() + ")";
    case AggregateFunction::Max:       return "MAX(" + argument->to_string() + ")";
    case AggregateFunction::Avg:       return "AVG(" + argument->to_string() + ")";
  }
  return "?";
}

}  // namespace minirel
