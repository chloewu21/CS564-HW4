#include "planner/logical_plan.h"

namespace minirel {

namespace {

void print_tree(const LogicalPlan& plan, std::size_t depth, std::string& out) {
  out.append(2 * depth, ' ');
  out += plan.describe();
  out += '\n';
  for (const LogicalPlanPtr& child : plan.children()) {
    print_tree(*child, depth + 1, out);
  }
}

Schema scan_schema(const Table& table, const std::string& alias) {
  std::vector<Column> columns = table.schema().columns();
  for (Column& column : columns) column.table = alias;
  return Schema(std::move(columns));
}

Schema projection_schema(const std::vector<ExprPtr>& expressions,
                         const std::vector<std::string>& names) {
  std::vector<Column> columns;
  for (std::size_t i = 0; i < expressions.size(); ++i) {
    columns.emplace_back(names.at(i), expressions[i]->type());
  }
  return Schema(std::move(columns));
}

}  // namespace

std::string LogicalPlan::to_string() const {
  std::string out;
  print_tree(*this, 0, out);
  return out;
}

LogicalScan::LogicalScan(Table* table, std::string alias)
    : LogicalPlan(LogicalPlanKind::Scan, scan_schema(*table, alias)),
      table(table),
      alias(std::move(alias)) {}

std::string LogicalScan::describe() const {
  std::string text = "Scan " + table->name();
  if (!names_equal(alias, table->name())) text += " AS " + alias;
  return text;
}

LogicalSelection::LogicalSelection(LogicalPlanPtr child, ExprPtr predicate)
    : LogicalPlan(LogicalPlanKind::Selection, child->schema(), {child}),
      predicate(std::move(predicate)) {}

std::string LogicalSelection::describe() const {
  return "Selection " + predicate->to_string();
}

LogicalProjection::LogicalProjection(LogicalPlanPtr child,
                                     std::vector<ExprPtr> expressions,
                                     std::vector<std::string> names)
    : LogicalPlan(LogicalPlanKind::Projection,
                  projection_schema(expressions, names), {std::move(child)}),
      expressions(std::move(expressions)) {}

std::string LogicalProjection::describe() const {
  std::string text = "Projection ";
  for (std::size_t i = 0; i < expressions.size(); ++i) {
    if (i > 0) text += ", ";
    text += expressions[i]->to_string();
  }
  return text;
}

LogicalJoin::LogicalJoin(LogicalPlanPtr left, LogicalPlanPtr right, ExprPtr condition)
    : LogicalPlan(LogicalPlanKind::Join,
                  Schema::concat(left->schema(), right->schema()), {left, right}),
      condition(std::move(condition)) {}

std::string LogicalJoin::describe() const {
  return condition == nullptr ? "Join (cross product)"
                              : "Join " + condition->to_string();
}

LogicalAggregation::LogicalAggregation(LogicalPlanPtr child,
                                       std::vector<AggregateCall> aggregates)
    : LogicalPlan(LogicalPlanKind::Aggregation, aggregation_schema(aggregates),
                  {child}),
      aggregates(std::move(aggregates)) {}

std::string LogicalAggregation::describe() const {
  std::string text = "Aggregation compute ";
  for (std::size_t i = 0; i < aggregates.size(); ++i) {
    if (i > 0) text += ", ";
    text += aggregates[i].to_string();
  }
  return text;
}

Schema aggregation_schema(const std::vector<AggregateCall>& aggregates) {
  std::vector<Column> columns;
  for (const AggregateCall& aggregate : aggregates) {
    columns.emplace_back(aggregate.to_string(), aggregate.result_type());
  }
  return Schema(std::move(columns));
}

}  // namespace minirel
