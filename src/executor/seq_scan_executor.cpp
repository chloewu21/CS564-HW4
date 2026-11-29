#include "executor/seq_scan_executor.h"

#include <utility>

namespace minirel {

SeqScanExecutor::SeqScanExecutor(ExecutorContext context,
                                 std::shared_ptr<const PhysicalSeqScan> plan)
    : Executor(std::move(context), plan->schema()), plan_(std::move(plan)) {}

Status SeqScanExecutor::init() {
  return Status::NotImplemented;
}

Status SeqScanExecutor::next(Batch& batch) {
  (void)batch;
  return Status::NotImplemented;
}

}  // namespace minirel
