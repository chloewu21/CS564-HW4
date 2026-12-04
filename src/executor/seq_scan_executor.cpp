#include "executor/seq_scan_executor.h"

#include <utility>
#include <algorithm>
using namespace std;

namespace minirel {

SeqScanExecutor::SeqScanExecutor(ExecutorContext context,
                                 std::shared_ptr<const PhysicalSeqScan> plan)
    : Executor(std::move(context), plan->schema()), plan_(std::move(plan)) {}

Status SeqScanExecutor::init() {
  next_row_ = 0;
  col_page_numbers_.resize(plan_->table->schema().num_columns()); // resize based on number of columns
  for (size_t i = 0; i < col_page_numbers_.size(); i++) { // get first page number for each column
    Status status = plan_->table->file()->get_first_page(i, col_page_numbers_[i]);
    if (status != Status::Ok) {
      return status;
    }
  }
  return Status::Ok;
}

Status SeqScanExecutor::next(Batch& batch) {
  batch = Batch(output_schema()); // create empty batch with columns based on output schema
  File* file = plan_->table->file();
  while (!batch.full() && next_row_ < plan_->table->num_rows()) {
    Batch temp_batch = Batch(output_schema()); // temporary batch 
    size_t num_rows = min(BATCH_SIZE - batch.num_rows(), plan_->table->num_rows() - next_row_); // # rows to read in this temp batch

    for (size_t col = 0; col < batch.num_columns(); col++) { // read values for each column
      size_t offset = next_row_ % plan_->table->values_per_page(col); // value index to start at within the page
      int& page_number = col_page_numbers_[col]; // page number to start reading from
      size_t to_read = num_rows;
      while (to_read > 0) { // keep reading from column until batch is full
        Page* page = nullptr;
        Status status = context_.buffer_manager->read_page(file, page_number, page);
        if (status != Status::Ok) {
          return status;
        }
        auto header = Table::read_page_header(*page);
        size_t values_in_page = header.num_values - offset; // number of values remaining in page
        size_t count = min(to_read, values_in_page); // number of values to read from page
        status = plan_->table->read_page_values(col, *page, offset, count, temp_batch.column(col)); // copy into batch
        Status status2 = context_.buffer_manager->unpin_page(file, page_number, false); // unpin page after reading
        if (status != Status::Ok) {
          return status;
        }
        if (status2 != Status::Ok) {
          return status2;
        }

        to_read -= count;
        if (count == values_in_page) { // only update page number if we've read all values in this page
          page_number = header.next_page;
          offset = 0;
        }
      }
    }
    next_row_ += num_rows; // update after reading rows for batch

    if (!plan_->predicate) { // copy over temp batch to actual batch if no predicate
      batch = move(temp_batch);
      return Status::Ok;
    }

    // Evaluate predicate if it exists
    auto matches = plan_->predicate->evaluate(temp_batch);
    for (size_t row = 0; row < temp_batch.num_rows(); row++) {
      if (matches.get(row).as_int() != 0) {
        batch.append_row(temp_batch, row);
      }
    }
  }
  
  return Status::Ok;
}

}  // namespace minirel
