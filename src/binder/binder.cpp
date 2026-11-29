#include "binder/binder.h"

#include <optional>

#include "SQLParser.h"
#include "common/status.h"

namespace minirel {

namespace {

[[noreturn]] void not_supported(const std::string& what) {
  throw QueryError(Status::NotSupported, what + " is not supported");
}

[[noreturn]] void bind_error(const std::string& message) {
  throw QueryError(Status::BindError, message);
}

std::optional<AggregateFunction> aggregate_function(const hsql::Expr* expr) {
  if (expr->type != hsql::kExprFunctionRef) return std::nullopt;
  const std::string_view name = expr->name;
  if (names_equal(name, "count")) return AggregateFunction::Count;
  if (names_equal(name, "sum")) return AggregateFunction::Sum;
  if (names_equal(name, "min")) return AggregateFunction::Min;
  if (names_equal(name, "max")) return AggregateFunction::Max;
  if (names_equal(name, "avg")) return AggregateFunction::Avg;
  return std::nullopt;
}

// Returns true if an aggregate function is called inside `expr`.
bool contains_aggregate(const hsql::Expr* expr) {
  if (expr == nullptr) return false;
  if (aggregate_function(expr)) return true;
  if (contains_aggregate(expr->expr) || contains_aggregate(expr->expr2)) return true;
  if (expr->exprList != nullptr) {
    for (const hsql::Expr* child : *expr->exprList) {
      if (contains_aggregate(child)) return true;
    }
  }
  return false;
}

// Returns the value of a literal, if `expr` is a literal expression.
std::optional<Value> literal_value(const hsql::Expr* expr) {
  switch (expr->type) {
    case hsql::kExprLiteralInt:    return Value(expr->ival);
    case hsql::kExprLiteralFloat:  return Value(expr->fval);
    case hsql::kExprLiteralString: return Value(std::string(expr->name));
    case hsql::kExprOperator:
      if (expr->opType == hsql::kOpUnaryMinus) {
        if (std::optional<Value> value = literal_value(expr->expr)) {
          if (value->type() == TypeId::Integer) return Value(-value->as_int());
          if (value->type() == TypeId::Double) return Value(-value->as_double());
        }
      }
      return std::nullopt;
    default:
      return std::nullopt;
  }
}

// Returns the name of an output column.
std::string output_name(const hsql::Expr* item, const ExprPtr& bound) {
  if (item->alias != nullptr) return item->alias;
  if (item->type == hsql::kExprColumnRef) return item->name;
  return bound->to_string();
}

std::string qualified_name(const Column& column) {
  return column.table.empty() ? column.name : column.table + "." + column.name;
}

}  // namespace

// State used while binding the SELECT list of a query with aggregation.
struct Binder::AggregationContext {
  std::vector<AggregateCall> aggregates;

  ExprPtr aggregate_ref(const AggregateCall& call) {
    const std::string text = call.to_string();
    std::size_t i = 0;
    while (i < aggregates.size() && aggregates[i].to_string() != text) ++i;
    if (i == aggregates.size()) aggregates.push_back(call);
    return make_column_ref(i, call.result_type(), text);
  }
};

// ===== SELECT =====

LogicalPlanPtr Binder::bind_select(const hsql::SelectStatement& statement) const {
  if (statement.fromTable == nullptr) not_supported("SELECT without FROM");
  if (statement.selectDistinct) not_supported("DISTINCT");
  if (statement.order != nullptr) not_supported("ORDER BY");
  if (statement.limit != nullptr) not_supported("LIMIT");
  if (statement.setOperations != nullptr) not_supported("UNION/INTERSECT/EXCEPT");
  if (statement.withDescriptions != nullptr) not_supported("WITH");
  if (statement.groupBy != nullptr) {
    not_supported(statement.groupBy->having != nullptr ? "HAVING" : "GROUP BY");
  }

  // FROM
  LogicalPlanPtr plan = bind_table_ref(statement.fromTable);

  // WHERE
  if (statement.whereClause != nullptr) {
    if (contains_aggregate(statement.whereClause)) {
      bind_error("aggregate functions are not allowed in WHERE");
    }
    ExprPtr predicate = bind_expression(statement.whereClause, plan->schema(), nullptr);
    if (predicate->type() != TypeId::Integer) {
      bind_error("the WHERE clause must be a condition");
    }
    plan = std::make_shared<LogicalSelection>(plan, std::move(predicate));
  }

  bool has_aggregation = false;
  for (const hsql::Expr* item : *statement.selectList) {
    has_aggregation = has_aggregation || contains_aggregate(item);
  }

  // SELECT list
  std::vector<ExprPtr> expressions;
  std::vector<std::string> names;
  if (!has_aggregation) {
    const Schema& scope = plan->schema();
    for (const hsql::Expr* item : *statement.selectList) {
      if (item->type == hsql::kExprStar) {
        // `*` or `table.*`
        bool found = false;
        for (std::size_t i = 0; i < scope.num_columns(); ++i) {
          const Column& column = scope.column(i);
          if (item->table != nullptr && !names_equal(item->table, column.table)) {
            continue;
          }
          expressions.push_back(
              make_column_ref(i, column.type, qualified_name(column)));
          names.push_back(column.name);
          found = true;
        }
        if (!found) bind_error("no table called " + std::string(item->table));
      } else {
        ExprPtr bound = bind_expression(item, scope, nullptr);
        names.push_back(output_name(item, bound));
        expressions.push_back(std::move(bound));
      }
    }
  } else {
    const Schema scope = plan->schema();
    AggregationContext aggregation;
    for (const hsql::Expr* item : *statement.selectList) {
      if (item->type == hsql::kExprStar) {
        bind_error("SELECT * cannot be used with aggregate functions");
      }
      ExprPtr bound = bind_expression(item, scope, &aggregation);
      names.push_back(output_name(item, bound));
      expressions.push_back(std::move(bound));
    }
    plan = std::make_shared<LogicalAggregation>(plan, aggregation.aggregates);
  }

  const Schema& input = plan->schema();
  bool is_identity = expressions.size() == input.num_columns();
  for (std::size_t i = 0; is_identity && i < expressions.size(); ++i) {
    is_identity =
        expressions[i]->kind() == ExprKind::ColumnRef &&
        static_cast<const ColumnRefExpression&>(*expressions[i]).index() == i &&
        names[i] == input.column(i).name;
  }
  if (!is_identity) {
    plan = std::make_shared<LogicalProjection>(plan, std::move(expressions),
                                               std::move(names));
  }
  return plan;
}

LogicalPlanPtr Binder::bind_table_ref(const hsql::TableRef* ref) const {
  switch (ref->type) {
    case hsql::kTableName: {
      Table* table = catalog_.get_table(ref->name);
      if (table == nullptr) {
        throw QueryError(Status::TableNotFound,
                         "no table called " + std::string(ref->name));
      }
      if (ref->alias != nullptr && ref->alias->columns != nullptr) {
        not_supported("renaming columns in FROM");
      }
      return std::make_shared<LogicalScan>(table, ref->getName());
    }
    case hsql::kTableCrossProduct: {
      // FROM a, b, c
      LogicalPlanPtr plan;
      for (const hsql::TableRef* item : *ref->list) {
        LogicalPlanPtr next = bind_table_ref(item);
        plan = plan == nullptr
                   ? next
                   : std::make_shared<LogicalJoin>(plan, next, nullptr);
      }
      return plan;
    }
    case hsql::kTableJoin: {
      const hsql::JoinDefinition* join = ref->join;
      if (join->type != hsql::kJoinInner && join->type != hsql::kJoinCross) {
        not_supported("this kind of join (only inner joins are supported)");
      }
      if (join->namedColumns != nullptr) not_supported("JOIN ... USING");
      LogicalPlanPtr left = bind_table_ref(join->left);
      LogicalPlanPtr right = bind_table_ref(join->right);
      ExprPtr condition;
      if (join->condition != nullptr) {
        if (contains_aggregate(join->condition)) {
          bind_error("aggregate functions are not allowed in ON");
        }
        condition = bind_expression(
            join->condition, Schema::concat(left->schema(), right->schema()),
            nullptr);
        if (condition->type() != TypeId::Integer) {
          bind_error("the ON clause must be a condition");
        }
      }
      return std::make_shared<LogicalJoin>(left, right, std::move(condition));
    }
    case hsql::kTableSelect:
      not_supported("a subquery in FROM");
  }
  not_supported("this FROM clause");
}

// ===== Expressions =====

// Binds `expr`, whose column names are looked up in `scope`.
ExprPtr Binder::bind_expression(const hsql::Expr* expr, const Schema& scope,
                                AggregationContext* aggregation) const {
  if (aggregation != nullptr) {
    if (aggregate_function(expr)) return bind_aggregate(expr, scope, *aggregation);
    if (!contains_aggregate(expr)) {
      // The output of an aggregation only has the aggregates, so a column
      // can only be used inside of an aggregate function.
      ExprPtr bound = bind_expression(expr, scope, nullptr);
      if (referenced_columns(bound).empty()) return bound;  // e.g., a constant
      bind_error("column " + bound->to_string() +
                 " must be used in an aggregate function");
    }
  }

  switch (expr->type) {
    case hsql::kExprLiteralInt:
    case hsql::kExprLiteralFloat:
    case hsql::kExprLiteralString:
      return make_constant(*literal_value(expr));
    case hsql::kExprColumnRef:
      return bind_column_ref(expr, scope);
    case hsql::kExprOperator:
      return bind_operator(expr, scope, aggregation);
    case hsql::kExprFunctionRef:
      if (aggregate_function(expr)) {
        bind_error("aggregate functions cannot be nested");
      }
      not_supported("the function " + std::string(expr->name));
    case hsql::kExprStar:
      bind_error("* can only be used on its own in SELECT, or in COUNT(*)");
    case hsql::kExprLiteralNull:
      not_supported("NULL");
    case hsql::kExprSelect:
      not_supported("a subquery");
    default:
      not_supported("this kind of expression");
  }
}

ExprPtr Binder::bind_column_ref(const hsql::Expr* expr, const Schema& scope) const {
  std::optional<std::size_t> match;
  for (std::size_t i = 0; i < scope.num_columns(); ++i) {
    const Column& column = scope.column(i);
    if (!names_equal(column.name, expr->name)) continue;
    if (expr->table != nullptr && !names_equal(column.table, expr->table)) continue;
    if (match) bind_error("column name " + std::string(expr->name) + " is ambiguous");
    match = i;
  }
  if (!match) {
    bind_error("no column called " +
               (expr->table != nullptr ? std::string(expr->table) + "." : "") +
               expr->name);
  }
  const Column& column = scope.column(*match);
  return make_column_ref(*match, column.type, qualified_name(column));
}

ExprPtr Binder::bind_operator(const hsql::Expr* expr, const Schema& scope,
                              AggregationContext* aggregation) const {
  auto bind = [&](const hsql::Expr* child) {
    return bind_expression(child, scope, aggregation);
  };
  auto comparison = [&](ComparisonOp op) {
    return make_comparison(op, bind(expr->expr), bind(expr->expr2));
  };
  auto arithmetic = [&](ArithmeticOp op) {
    return make_arithmetic(op, bind(expr->expr), bind(expr->expr2));
  };

  switch (expr->opType) {
    case hsql::kOpEquals:      return comparison(ComparisonOp::Equal);
    case hsql::kOpNotEquals:   return comparison(ComparisonOp::NotEqual);
    case hsql::kOpLess:        return comparison(ComparisonOp::Less);
    case hsql::kOpLessEq:      return comparison(ComparisonOp::LessEqual);
    case hsql::kOpGreater:     return comparison(ComparisonOp::Greater);
    case hsql::kOpGreaterEq:   return comparison(ComparisonOp::GreaterEqual);
    case hsql::kOpPlus:        return arithmetic(ArithmeticOp::Add);
    case hsql::kOpMinus:       return arithmetic(ArithmeticOp::Subtract);
    case hsql::kOpAsterisk:    return arithmetic(ArithmeticOp::Multiply);
    case hsql::kOpSlash:       return arithmetic(ArithmeticOp::Divide);
    case hsql::kOpPercentage:  return arithmetic(ArithmeticOp::Modulo);
    case hsql::kOpAnd:         return make_and(bind(expr->expr), bind(expr->expr2));
    case hsql::kOpOr:          return make_or(bind(expr->expr), bind(expr->expr2));
    case hsql::kOpNot:         return make_not(bind(expr->expr));
    case hsql::kOpUnaryMinus: {
      if (std::optional<Value> value = literal_value(expr)) {
        return make_constant(*value);
      }
      return make_arithmetic(ArithmeticOp::Subtract, make_constant(Value(0)),
                             bind(expr->expr));
    }
    case hsql::kOpBetween: {
      // x BETWEEN low AND high  is  x >= low AND x <= high
      ExprPtr value = bind(expr->expr);
      return make_and(
          make_comparison(ComparisonOp::GreaterEqual, value, bind(expr->exprList->at(0))),
          make_comparison(ComparisonOp::LessEqual, value, bind(expr->exprList->at(1))));
    }
    default:
      not_supported("this operator");
  }
}

ExprPtr Binder::bind_aggregate(const hsql::Expr* expr, const Schema& scope,
                               AggregationContext& aggregation) const {
  AggregateCall call;
  call.function = *aggregate_function(expr);
  if (expr->distinct) not_supported("DISTINCT in an aggregate function");
  if (expr->windowDescription != nullptr) not_supported("a window function");
  if (expr->exprList == nullptr || expr->exprList->size() != 1) {
    bind_error("aggregate functions take exactly one argument");
  }

  const hsql::Expr* argument = expr->exprList->at(0);
  if (argument->type == hsql::kExprStar) {
    if (call.function != AggregateFunction::Count) {
      bind_error("* can only be used in COUNT(*)");
    }
    call.function = AggregateFunction::CountStar;
  } else {
    if (contains_aggregate(argument)) {
      bind_error("aggregate functions cannot be nested");
    }
    call.argument = bind_expression(argument, scope, nullptr);
    const bool needs_number = call.function == AggregateFunction::Sum ||
                              call.function == AggregateFunction::Avg;
    if (needs_number && call.argument->type() == TypeId::Varchar) {
      bind_error("SUM and AVG need a number, but " + call.argument->to_string() +
                 " is a string");
    }
  }
  return aggregation.aggregate_ref(call);
}

// ===== CREATE TABLE =====

Schema Binder::bind_create(const hsql::CreateStatement& statement) const {
  if (statement.type != hsql::kCreateTable || statement.columns == nullptr ||
      statement.select != nullptr) {
    not_supported("this kind of CREATE statement");
  }

  std::vector<Column> columns;
  for (const hsql::ColumnDefinition* definition : *statement.columns) {
    for (const Column& column : columns) {
      if (names_equal(column.name, definition->name)) {
        bind_error("duplicate column name " + std::string(definition->name));
      }
    }
    switch (definition->type.data_type) {
      case hsql::DataType::INT:
      case hsql::DataType::LONG:
      case hsql::DataType::BIGINT:
      case hsql::DataType::SMALLINT:
        columns.emplace_back(definition->name, TypeId::Integer);
        break;
      case hsql::DataType::DOUBLE:
      case hsql::DataType::FLOAT:
      case hsql::DataType::REAL:
        columns.emplace_back(definition->name, TypeId::Double);
        break;
      case hsql::DataType::VARCHAR:
      case hsql::DataType::CHAR: {
        const std::int64_t length = definition->type.length;
        if (length < 1 || length > static_cast<std::int64_t>(MAX_VARCHAR_LENGTH)) {
          bind_error("the length of a VARCHAR column must be between 1 and " +
                     std::to_string(MAX_VARCHAR_LENGTH));
        }
        columns.emplace_back(definition->name, TypeId::Varchar,
                             static_cast<std::size_t>(length));
        break;
      }
      default:
        not_supported("the type of column " + std::string(definition->name) +
                      " (use INTEGER, DOUBLE or VARCHAR(n))");
    }
  }
  if (static_cast<int>(columns.size()) > File::MAX_COLUMNS) {
    bind_error("a table can have at most " + std::to_string(File::MAX_COLUMNS) +
               " columns");
  }
  return Schema(std::move(columns));
}

// ===== INSERT =====

Row Binder::bind_insert(const hsql::InsertStatement& statement,
                        const Table& table) const {
  if (statement.type != hsql::kInsertValues) not_supported("INSERT ... SELECT");
  if (statement.columns != nullptr) not_supported("a column list in INSERT");

  const Schema& schema = table.schema();
  if (statement.values->size() != schema.num_columns()) {
    bind_error("table " + table.name() + " has " +
               std::to_string(schema.num_columns()) + " columns, but " +
               std::to_string(statement.values->size()) + " values were given");
  }

  Row row;
  for (std::size_t i = 0; i < schema.num_columns(); ++i) {
    const Column& column = schema.column(i);
    std::optional<Value> value = literal_value(statement.values->at(i));
    if (!value) bind_error("INSERT values must be constants");
    // An integer can be stored in a DOUBLE column.
    if (column.type == TypeId::Double && value->type() == TypeId::Integer) {
      value = Value(value->to_double());
    }
    if (value->type() != column.type) {
      bind_error("the value for column " + column.name + " must be a " +
                 std::string(to_string(column.type)));
    }
    if (column.type == TypeId::Varchar && value->as_string().size() > column.length) {
      bind_error("the value for column " + column.name + " is longer than " +
                 std::to_string(column.length) + " characters");
    }
    row.push_back(std::move(*value));
  }
  return row;
}

}  // namespace minirel
