#include "optimizer/optimizer.h"

#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace minirel {

namespace {

// Predicate pushdown implementation.
LogicalPlanPtr push_down(const LogicalPlanPtr& plan, std::vector<ExprPtr> predicates) {
  switch (plan->kind()) {
    case LogicalPlanKind::Scan: {
      if (predicates.empty()) return plan;
      return std::make_shared<LogicalSelection>(plan, make_conjunction(predicates));
    }

    case LogicalPlanKind::Selection: {
      const auto& selection = static_cast<const LogicalSelection&>(*plan);
      std::vector<ExprPtr> all = split_conjunction(selection.predicate);
      all.insert(all.end(), predicates.begin(), predicates.end());
      return push_down(selection.child(), std::move(all));
    }

    case LogicalPlanKind::Join: {
      const auto& join = static_cast<const LogicalJoin&>(*plan);
      const std::size_t num_left = join.left()->schema().num_columns();

      std::vector<ExprPtr> all = split_conjunction(join.condition);
      all.insert(all.end(), predicates.begin(), predicates.end());

      std::vector<ExprPtr> left_only;
      std::vector<ExprPtr> right_only;
      std::vector<ExprPtr> both;
      for (const ExprPtr& predicate : all) {
        const std::vector<std::size_t> columns = referenced_columns(predicate);
        if (columns.empty()) {
          both.push_back(predicate);
        } else if (columns.back() < num_left) {
          left_only.push_back(predicate);
        } else if (columns.front() >= num_left) {
          right_only.push_back(remap_columns(
              predicate, [&](std::size_t i) { return i - num_left; }));
        } else {
          both.push_back(predicate);
        }
      }

      return std::make_shared<LogicalJoin>(push_down(join.left(), std::move(left_only)),
                                           push_down(join.right(), std::move(right_only)),
                                           make_conjunction(both));
    }

    case LogicalPlanKind::Projection: {
      const auto& projection = static_cast<const LogicalProjection&>(*plan);
      std::vector<std::string> names;
      for (const Column& column : projection.schema().columns()) {
        names.push_back(column.name);
      }
      LogicalPlanPtr result = std::make_shared<LogicalProjection>(
          push_down(projection.child(), {}), projection.expressions, std::move(names));
      if (predicates.empty()) return result;
      return std::make_shared<LogicalSelection>(result, make_conjunction(predicates));
    }

    case LogicalPlanKind::Aggregation: {
      const auto& aggregation = static_cast<const LogicalAggregation&>(*plan);
      LogicalPlanPtr result = std::make_shared<LogicalAggregation>(
          push_down(aggregation.child(), {}), aggregation.aggregates);
      if (predicates.empty()) return result;
      return std::make_shared<LogicalSelection>(result, make_conjunction(predicates));
    }
  }
  return plan;
}

// Physical plan translation implementation.
struct Translation {
  PhysicalPlanPtr plan;
  ExprPtr filter;
};

Translation translate(const LogicalPlanPtr& plan);

// Returns a plan that applies predicate to the plan in the argument.
PhysicalPlanPtr with_filter(const PhysicalPlanPtr& plan, const ExprPtr& predicate) {
  if (predicate == nullptr) return plan;
  std::vector<ExprPtr> columns;
  for (std::size_t i = 0; i < plan->schema().num_columns(); ++i) {
    const Column& column = plan->schema().column(i);
    // Printed like the columns of a SELECT list, e.g. `students.name`.
    const std::string name =
        column.table.empty() ? column.name : column.table + "." + column.name;
    columns.push_back(make_column_ref(i, column.type, name));
  }
  return std::make_shared<PhysicalProjection>(plan, std::move(columns), plan->schema(),
                                              predicate);
}

// Returns the physical plan corresponding to the logical plan in the argument.
PhysicalPlanPtr to_physical(const LogicalPlanPtr& plan) {
  const Translation translation = translate(plan);
  return with_filter(translation.plan, translation.filter);
}

// Returns the physical plan corresponding to the logical join in the argument.
Translation translate_join(const LogicalJoin& join) {
  PhysicalPlanPtr left = to_physical(join.left());
  PhysicalPlanPtr right = to_physical(join.right());

  const std::size_t num_left = join.left()->schema().num_columns();
  auto only_left = [&](const ExprPtr& expr) {
    const std::vector<std::size_t> columns = referenced_columns(expr);
    return !columns.empty() && columns.back() < num_left;
  };
  auto only_right = [&](const ExprPtr& expr) {
    const std::vector<std::size_t> columns = referenced_columns(expr);
    return !columns.empty() && columns.front() >= num_left;
  };

  auto to_right = [&](const ExprPtr& expr) {
    return remap_columns(expr, [&](std::size_t i) { return i - num_left; });
  };

  std::vector<ExprPtr> left_keys;
  std::vector<ExprPtr> right_keys;
  std::vector<ExprPtr> rest;
  for (const ExprPtr& part : split_conjunction(join.condition)) {
    if (part->kind() == ExprKind::Comparison) {
      const auto& comparison = static_cast<const ComparisonExpression&>(*part);
      const ExprPtr& a = comparison.left();
      const ExprPtr& b = comparison.right();

      // Validity checking that the types are the same and the operation is equality.
      if (comparison.op() == ComparisonOp::Equal && a->type() == b->type()) {
        if (only_left(a) && only_right(b)) {
          left_keys.push_back(a);
          right_keys.push_back(to_right(b));
          continue;
        }
        if (only_right(a) && only_left(b)) {
          left_keys.push_back(b);
          right_keys.push_back(to_right(a));
          continue;
        }
      }
    }
    rest.push_back(part);
  }

  return {std::make_shared<PhysicalHashJoin>(left, right, std::move(left_keys),
                                             std::move(right_keys)),
          make_conjunction(rest)};
}

Translation translate(const LogicalPlanPtr& plan) {
  switch (plan->kind()) {
    case LogicalPlanKind::Scan: {
      const auto& scan = static_cast<const LogicalScan&>(*plan);
      return {std::make_shared<PhysicalSeqScan>(scan.table, scan.schema()), nullptr};
    }
    case LogicalPlanKind::Selection: {
      const auto& selection = static_cast<const LogicalSelection&>(*plan);
      if (selection.child()->kind() == LogicalPlanKind::Scan) {
        // The scan evaluates the predicate itself.
        const auto& scan = static_cast<const LogicalScan&>(*selection.child());
        return {std::make_shared<PhysicalSeqScan>(scan.table, scan.schema(),
                                                  selection.predicate),
                nullptr};
      }

      Translation child = translate(selection.child());
      std::vector<ExprPtr> parts = split_conjunction(child.filter);
      for (const ExprPtr& part : split_conjunction(selection.predicate)) {
        parts.push_back(part);
      }
      return {child.plan, make_conjunction(parts)};
    }
    case LogicalPlanKind::Projection: {
      const auto& projection = static_cast<const LogicalProjection&>(*plan);
      const Translation child = translate(projection.child());
      return {std::make_shared<PhysicalProjection>(child.plan, projection.expressions,
                                                   projection.schema(), child.filter),
              nullptr};
    }
    case LogicalPlanKind::Join:
      return translate_join(static_cast<const LogicalJoin&>(*plan));
    case LogicalPlanKind::Aggregation: {
      const auto& aggregation = static_cast<const LogicalAggregation&>(*plan);
      return {std::make_shared<PhysicalAggregation>(to_physical(aggregation.child()),
                                                    aggregation.aggregates),
              nullptr};
    }
  }
  throw std::logic_error("unknown logical plan node");
}

}  // namespace

PhysicalPlanPtr Optimizer::optimize(const LogicalPlanPtr& plan) const {
  return to_physical(push_down(plan, {}));
}

}  // namespace minirel
