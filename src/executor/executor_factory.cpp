#include <stdexcept>

#include "executor/aggregation_executor.h"
#include "executor/executor.h"
#include "executor/hash_join_executor.h"
#include "executor/projection_executor.h"
#include "executor/seq_scan_executor.h"

namespace minirel {

std::unique_ptr<Executor> create_executor(const ExecutorContext& context,
                                          const PhysicalPlanPtr& plan) {
  // Builds the executors recursively.
  std::vector<std::unique_ptr<Executor>> children;
  for (const PhysicalPlanPtr& child : plan->children()) {
    children.push_back(create_executor(context, child));
  }

  switch (plan->kind()) {
    case PhysicalPlanKind::SeqScan:
      return std::make_unique<SeqScanExecutor>(
          context, std::static_pointer_cast<const PhysicalSeqScan>(plan));
    case PhysicalPlanKind::Projection:
      return std::make_unique<ProjectionExecutor>(
          context, std::static_pointer_cast<const PhysicalProjection>(plan),
          std::move(children[0]));
    case PhysicalPlanKind::HashJoin:
      return std::make_unique<HashJoinExecutor>(
          context, std::static_pointer_cast<const PhysicalHashJoin>(plan),
          std::move(children[0]), std::move(children[1]));
    case PhysicalPlanKind::Aggregation:
      return std::make_unique<AggregationExecutor>(
          context, std::static_pointer_cast<const PhysicalAggregation>(plan),
          std::move(children[0]));
  }
  throw std::logic_error("unknown physical plan node");
}

}  // namespace minirel
