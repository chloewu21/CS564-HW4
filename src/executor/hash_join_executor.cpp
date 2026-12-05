#include "executor/hash_join_executor.h"

#include <utility>
using namespace std;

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
  hash_table_.clear();
  left_batch_ = Batch{}; // empty batch
  left_join_columns_.clear();
  left_index_ = 0;
  right_index_ = 0;
  Status status = left_->init();
  if (status != Status::Ok) {
    return status;
  }
  status = right_->init();
  if (status != Status::Ok) {
    return status;
  }

  // Build hash table from right child
  Batch right_batch;
  while (true) {
    status = right_->next(right_batch);
    if (status != Status::Ok) {
      return status;
    }
    if (right_batch.empty()) {
      break;
    }

    // Evaluate join keys
    vector<ColumnVector> join_columns; // only the columns we're joining on
    for (auto& expression : plan_->right_keys) { // evaluate each join key expression
      join_columns.push_back(expression->evaluate(right_batch));
    }

    // Add rows to hash table
    for (size_t i = 0; i < right_batch.num_rows(); i++) {
      Row key; // join key for each row
      for (auto& column : join_columns) {
        key.push_back(column.get(i)); // get each column value for row i
      }
      Row right_row; // ith right row
      for (size_t j = 0; j < right_batch.num_columns(); j++) {
        right_row.push_back(right_batch.column(j).get(i)); // get ith value for each col
      }
      hash_table_[key].push_back(move(right_row)); // add row to hash table
    }
  }
  return Status::Ok;
}

Status HashJoinExecutor::next(Batch& batch) {
  batch = Batch(output_schema());
  while (!batch.full()) {
    if (left_index_ == left_batch_.num_rows()) {
      Status status = left_->next(left_batch_);
      if (status != Status::Ok) {
        return status;
      }
      left_index_ = 0;
      right_index_ = 0;
      if (left_batch_.empty()) {
        break;
      }
      left_join_columns_.clear();
      // Evaluate left keys for batch
      for (auto& expression : plan_->left_keys) { // evaluate each join key expression
        left_join_columns_.push_back(expression->evaluate(left_batch_));
      }
    }
    // Look up key for current left row
    Row key;
    for (auto& column : left_join_columns_) {
      key.push_back(column.get(left_index_)); // construct key
    }
    auto match = hash_table_.find(key); // look up key in hash table
    if (match == hash_table_.end()) {
      left_index_++;
      continue;
    }
    // Join with matching right rows and add to batch
    auto& right_rows = match->second; // matching right rows from hash table
    Row joined_row; // empty vector to construct row
    size_t left_columns = left_batch_.num_columns(); // # of columns in left batch
    joined_row.reserve(left_columns + right_rows.front().size());
    for (size_t col = 0; col < left_columns; ++col) { // add all left columns
      joined_row.push_back(left_batch_.column(col).get(left_index_));
    }
    while (right_index_ < right_rows.size() && !batch.full()) { // iterate through all right rows
      Row& right_row = right_rows[right_index_]; // current right row to add
      joined_row.insert(joined_row.end(), right_row.begin(), right_row.end()); // copy right row values to end of joined_row
      batch.append_row(joined_row);
      joined_row.resize(left_columns); // remove right rows that were just added to repeat with next right row
      right_index_++;
    }

    if (right_index_ == right_rows.size()) {
      left_index_++; // go to next left row
      right_index_ = 0;
    }
  }
  return Status::Ok;
}

}  // namespace minirel
