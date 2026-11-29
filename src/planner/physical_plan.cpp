#include "planner/physical_plan.h"

#include "planner/logical_plan.h"

namespace minirel {

namespace {

void print_tree(const PhysicalPlan& plan, std::size_t depth, std::string& out) {
  out.append(2 * depth, ' ');
  out += plan.describe();
  out += '\n';
  for (const PhysicalPlanPtr& child : plan.children()) {
    print_tree(*child, depth + 1, out);
  }
}

std::string join(const std::vector<ExprPtr>& expressions) {
  std::string text;
  for (std::size_t i = 0; i < expressions.size(); ++i) {
    if (i > 0) text += ", ";
    text += expressions[i]->to_string();
  }
  return text;
}

}  // namespace

std::string PhysicalPlan::to_string() const {
  std::string out;
  print_tree(*this, 0, out);
  return out;
}

PhysicalSeqScan::PhysicalSeqScan(Table* table, Schema schema, ExprPtr predicate)
    : PhysicalPlan(PhysicalPlanKind::SeqScan, std::move(schema)),
      table(table),
      predicate(std::move(predicate)) {}

std::string PhysicalSeqScan::describe() const {
  std::string text =
      "SeqScan " + (table == nullptr ? std::string("(no table)") : table->name());
  if (predicate != nullptr) text += " filter " + predicate->to_string();
  return text;
}

PhysicalProjection::PhysicalProjection(PhysicalPlanPtr child,
                                       std::vector<ExprPtr> expressions,
                                       Schema schema, ExprPtr predicate)
    : PhysicalPlan(PhysicalPlanKind::Projection, std::move(schema),
                   {std::move(child)}),
      expressions(std::move(expressions)),
      predicate(std::move(predicate)) {}

std::string PhysicalProjection::describe() const {
  std::string text = "Projection " + join(expressions);
  if (predicate != nullptr) text += " filter " + predicate->to_string();
  return text;
}

PhysicalHashJoin::PhysicalHashJoin(PhysicalPlanPtr left, PhysicalPlanPtr right,
                                   std::vector<ExprPtr> left_keys,
                                   std::vector<ExprPtr> right_keys)
    : PhysicalPlan(PhysicalPlanKind::HashJoin,
                   Schema::concat(left->schema(), right->schema()), {left, right}),
      left_keys(std::move(left_keys)),
      right_keys(std::move(right_keys)) {}

std::string PhysicalHashJoin::describe() const {
  if (left_keys.empty()) return "HashJoin (cross product)";
  std::string text = "HashJoin ";
  for (std::size_t i = 0; i < left_keys.size(); ++i) {
    if (i > 0) text += " AND ";
    text += left_keys[i]->to_string() + " = " + right_keys[i]->to_string();
  }
  return text;
}

PhysicalAggregation::PhysicalAggregation(PhysicalPlanPtr child,
                                         std::vector<AggregateCall> aggregates)
    : PhysicalPlan(PhysicalPlanKind::Aggregation, aggregation_schema(aggregates),
                   {child}),
      aggregates(std::move(aggregates)) {}

std::string PhysicalAggregation::describe() const {
  std::string text = "Aggregation compute ";
  for (std::size_t i = 0; i < aggregates.size(); ++i) {
    if (i > 0) text += ", ";
    text += aggregates[i].to_string();
  }
  return text;
}

}  // namespace minirel
