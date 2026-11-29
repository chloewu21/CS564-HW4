#pragma once

#include "planner/logical_plan.h"
#include "planner/physical_plan.h"

namespace minirel {

/**
 * @brief Optimizer class. This optimizer contains very little optimization logic,
 * and simply turns a logical plan into a physical plan with the same structure
 * (with the exception of predicate pushdown).
 */
class Optimizer {
 public:
  /**
   * @brief Returns the physical plan that computes `plan`.
   *
   * @param plan Logical plan produced by the binder
   * @return The physical plan to be executed
   */
  PhysicalPlanPtr optimize(const LogicalPlanPtr& plan) const;
};

}  // namespace minirel
