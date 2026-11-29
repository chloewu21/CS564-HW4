#include "executor/projection_executor.h"

#include <utility>

namespace minirel {

ProjectionExecutor::ProjectionExecutor(ExecutorContext context,
                                       std::shared_ptr<const PhysicalProjection> plan,
                                       std::unique_ptr<Executor> child)
    : Executor(std::move(context), plan->schema()),
      plan_(std::move(plan)),
      child_(std::move(child)) {}

Status ProjectionExecutor::init() {
  return Status::NotImplemented;
}

Status ProjectionExecutor::next(Batch& batch) {
  (void)batch;
  return Status::NotImplemented;
}

}  // namespace minirel
