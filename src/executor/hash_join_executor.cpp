#include "executor/hash_join_executor.h"

#include <utility>

namespace minirel {

HashJoinExecutor::HashJoinExecutor(ExecutorContext context,
                                   std::shared_ptr<const PhysicalHashJoin> plan,
                                   std::unique_ptr<Executor> left,
                                   std::unique_ptr<Executor> right)
    : Executor(std::move(context), plan->schema()),
      plan_(std::move(plan)),
      left_(std::move(left)),
      right_(std::move(right)) {}

Status HashJoinExecutor::init() {
  return Status::NotImplemented;
}

Status HashJoinExecutor::next(Batch& batch) {
  (void)batch;
  return Status::NotImplemented;
}

}  // namespace minirel
