#include "executor/aggregation_executor.h"

#include <utility>

namespace minirel {

AggregationExecutor::AggregationExecutor(
    ExecutorContext context, std::shared_ptr<const PhysicalAggregation> plan,
    std::unique_ptr<Executor> child)
    : Executor(std::move(context), plan->schema()),
      plan_(std::move(plan)),
      child_(std::move(child)) {}

Status AggregationExecutor::init() {
  return Status::NotImplemented;
}

Status AggregationExecutor::next(Batch& batch) {
  (void)batch;
  return Status::NotImplemented;
}

}  // namespace minirel
