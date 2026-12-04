#include "executor/projection_executor.h"

#include <utility>
using namespace std;

namespace minirel {

ProjectionExecutor::ProjectionExecutor(ExecutorContext context,
                                       std::shared_ptr<const PhysicalProjection> plan,
                                       std::unique_ptr<Executor> child)
    : Executor(std::move(context), plan->schema()),
      plan_(std::move(plan)),
      child_(std::move(child)) {}

Status ProjectionExecutor::init() {
  curr_child_batch_ = Batch{};
  next_row_ = 0;
  return child_->init();
}

Status ProjectionExecutor::next(Batch& batch) {
  batch = Batch(output_schema());
  Batch child_rows = Batch(child_->output_schema()); // batch containing child rows to be projected
  while (!child_rows.full()) {
    if (next_row_ == curr_child_batch_.num_rows()) { // we've processed the entire current child batch
      Status status = child_->next(curr_child_batch_); // get next batch from child
      next_row_ = 0;
      if (status != Status::Ok) {
        return status;
      }
      if (curr_child_batch_.empty()) {
        break;
      }
      if (plan_->predicate) { // evaluate predicate if it exists
        auto matches = plan_->predicate->evaluate(curr_child_batch_); // get rows that match predicate
        Batch filtered = Batch(child_->output_schema()); // filtered batch after applying predicate
        for (size_t row = 0; row < curr_child_batch_.num_rows(); row++) {
          if (matches.get(row) != 0) {
            filtered.append_row(curr_child_batch_, row); // add matching rows to filtered batch
          }
        }
        curr_child_batch_ = move(filtered);
        if (curr_child_batch_.empty()) {
          continue; // skip adding rows if empty
        }
      }
    }
    child_rows.append_row(curr_child_batch_, next_row_); // add rows to child rows batch
    next_row_++;
  }
  if (child_rows.empty()) {
    return Status::Ok;
  }

  for (size_t col = 0; col < plan_->expressions.size(); col++) {
    batch.column(col) = plan_->expressions[col]->evaluate(child_rows); // evaluate expression for column across all rows
  }
  return Status::Ok;
}

}  // namespace minirel
