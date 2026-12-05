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
  done = false;
  return child_->init();
}

Status AggregationExecutor::next(Batch& batch) {
  batch = Batch(output_schema());
  if (done) {
    return Status::Ok; // return if already finished
  }
  Batch child_batch;
  Status status = child_->next(child_batch); // get next child batch
  if (status != Status::Ok) {
    return status;
  }

  Row results; // store results of aggregate calculations
  for (auto& aggregate : plan_->aggregates) {
    results.push_back(Value::zero(aggregate.result_type())); // initialize all aggregate values
  }

  size_t num_rows_seen = 0; // use for min, max, and avg
  while (!child_batch.empty()) {
    for (size_t i = 0; i < plan_->aggregates.size(); i++) { // update aggregate calculations
      auto& aggregate_type = plan_->aggregates[i];
      if (aggregate_type.function == AggregateFunction::CountStar || aggregate_type.function == AggregateFunction::Count) {
        results[i] = Value(results[i].as_int() + child_batch.num_rows());
      }
      else if (aggregate_type.function == AggregateFunction::Sum) {
        auto values = aggregate_type.argument->evaluate(child_batch); // values to sum
        for (size_t j = 0; j < values.size(); j++) { // iterate through and sume all values
          Value value = values.get(j);
          if (values.type() == TypeId::Integer) {
            results[i] = Value(results[i].as_int() + value.as_int());
          }
          else {
            results[i] = Value(results[i].as_double() + value.as_double());
          }
        }
      }
      else if (aggregate_type.function == AggregateFunction::Min) {
        auto values = aggregate_type.argument->evaluate(child_batch); // values to find min of
        for (size_t j = 0; j < values.size(); j++) {
          Value value = values.get(j);
          if ((num_rows_seen == 0 && j == 0) || value < results[i]) {
            results[i] = value; // update value if it's the first one or if it's less than min so far
          }
        }
      }
      else if (aggregate_type.function == AggregateFunction::Max) {
        auto values = aggregate_type.argument->evaluate(child_batch); // values to find max of
        for (size_t j = 0; j < values.size(); j++) {
          Value value = values.get(j);
          if ((num_rows_seen == 0 && j == 0) || results[i] < value) {
            results[i] = value; // update value if it's the first one or if it's greater than max so far
          }
        }
      }
      else if (aggregate_type.function == AggregateFunction::Avg) { // keep total and divide at end
        auto values = aggregate_type.argument->evaluate(child_batch);
        for (size_t j = 0; j < values.size(); j++) {
          Value value = values.get(j);
          if (value.type() == TypeId::Integer) {
            results[i] = Value(results[i].as_double() + (double) value.as_int());
          }
          else {
            results[i] = Value(results[i].as_double() + value.as_double());
          }
        }
      }
    }
    num_rows_seen += child_batch.num_rows(); // update how many rows have been seen

    status = child_->next(child_batch); // get next child batch
    if (status != Status::Ok) {
      return status;
    }
  }

  for (size_t i = 0; i < plan_->aggregates.size(); i++) { // compute all averages
    if (plan_->aggregates[i].function == AggregateFunction::Avg && num_rows_seen > 0) {
      results[i] = Value(results[i].as_double() / num_rows_seen);
    }
  }

  batch.append_row(results); // add results to output batch
  done = true;
  return Status::Ok;
}

}  // namespace minirel
