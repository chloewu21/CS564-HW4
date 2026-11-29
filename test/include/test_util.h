#pragma once

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "database/database.h"
#include "executor/executor.h"
#include "planner/expression.h"
#include "storage/clock_buffer_manager.h"
#include "storage/lru_buffer_manager.h"

namespace minirel {

// Method for printing rows in failure messages, used by GTest.
inline void PrintTo(const Value& value, std::ostream* os) { *os << value.to_string(); }

namespace test {

// Buffer manager replacement policies (for tests).
enum class Policy { LRU, Clock };

inline std::shared_ptr<BufferManager> make_buffer_manager(Policy policy,
                                                          std::size_t num_frames) {
  if (policy == Policy::LRU) return std::make_shared<LRUBufferManager>(num_frames);
  return std::make_shared<ClockBufferManager>(num_frames);
}

// Creates a table called `name` in `db` and fills it with `rows`. Throws
// std::runtime_error if that fails.
inline Table* create_table(Database& db, const std::string& name,
                           const Schema& schema, const std::vector<Row>& rows) {
  Table* table = nullptr;
  if (db.catalog().create_table(name, schema, table) != Status::Ok) {
    throw std::runtime_error("failed to create table " + name);
  }
  Batch batch(schema);
  for (const Row& row : rows) batch.append_row(row);
  if (table->append(db.buffer_manager(), batch) != Status::Ok) {
    throw std::runtime_error("failed to fill table " + name);
  }
  return table;
}

// An executor that produces a fixed list of rows, `batch_size` rows at a
// time. Tests use it as the child of the executor they are testing, which
// gives them full control over the input of the executor being tested.
class ValuesExecutor : public Executor {
 public:
  ValuesExecutor(ExecutorContext context, Schema schema, std::vector<Row> rows,
                 std::size_t batch_size = BATCH_SIZE)
      : Executor(std::move(context), std::move(schema)),
        rows_(std::move(rows)),
        batch_size_(batch_size) {}

  [[nodiscard]] Status init() override {
    ++num_inits_;
    next_row_ = 0;
    num_batches_ = 0;
    return init_status_;
  }

  [[nodiscard]] Status next(Batch& batch) override {
    if (num_inits_ == 0) {
      ADD_FAILURE() << "next() was called on a child before init()";
    }
    if (num_batches_ >= fail_after_) return fail_status_;
    batch = Batch(output_schema());
    while (next_row_ < rows_.size() && batch.num_rows() < batch_size_) {
      batch.append_row(rows_[next_row_++]);
    }
    ++num_batches_;
    return Status::Ok;
  }

  // Makes init() return `status`.
  void fail_init(Status status) { init_status_ = status; }

  // Makes next() return `status` instead of a batch, once it has produced
  // `num_batches` batches (since the last call to init()).
  void fail_next(std::size_t num_batches, Status status) {
    fail_after_ = num_batches;
    fail_status_ = status;
  }

  // Returns the number of times init() has been called.
  int num_inits() const { return num_inits_; }

 private:
  std::vector<Row> rows_;
  std::size_t batch_size_;
  std::size_t next_row_ = 0;
  std::size_t num_batches_ = 0;
  int num_inits_ = 0;
  Status init_status_ = Status::Ok;
  std::size_t fail_after_ = static_cast<std::size_t>(-1);
  Status fail_status_ = Status::Ok;
};

// Calls next() on `executor` until it returns an empty batch, and returns
// the rows it produced, in order. Reports a test failure if the executor
// breaks several validation rules. Does not call init().
inline std::vector<Row> drain(Executor& executor) {
  std::vector<Row> rows;
  // Start with a batch that has the wrong contents, since next() must
  // replace whatever is in the batch it is given.
  Batch batch(Schema({Column("leftover", TypeId::Varchar)}));
  batch.append_row({Value("leftover")});
  bool last_batch = false;  // true once a batch that is not full was returned
  while (true) {
    const Status status = executor.next(batch);
    if (status != Status::Ok) {
      ADD_FAILURE() << "next() returned " << status;
      return rows;
    }
    if (!batch.matches(executor.output_schema())) {
      ADD_FAILURE() << "next() returned a batch that does not have the columns "
                    << executor.output_schema().to_string();
      return rows;
    }
    if (batch.num_rows() > BATCH_SIZE) {
      ADD_FAILURE() << "next() returned a batch with " << batch.num_rows()
                    << " rows, which is more than BATCH_SIZE";
    }
    if (batch.empty()) break;
    if (last_batch) {
      ADD_FAILURE() << "next() returned a batch with fewer than BATCH_SIZE rows "
                       "that is not the last batch of the output";
      last_batch = false;  // report this only once
    }
    if (!batch.full()) last_batch = true;
    for (std::size_t i = 0; i < batch.num_rows(); ++i) rows.push_back(batch.row(i));
  }

  // Once an executor is out of rows, it stays out of rows.
  const Status status = executor.next(batch);
  if (status != Status::Ok || !batch.empty()) {
    ADD_FAILURE() << "next() must keep returning empty batches once it has "
                     "returned one";
  }
  return rows;
}

// Calls init() on `executor` and then returns all of the rows it produces
// (see drain).
inline std::vector<Row> run(Executor& executor) {
  const Status status = executor.init();
  if (status != Status::Ok) {
    ADD_FAILURE() << "init() returned " << status;
    return {};
  }
  return drain(executor);
}

// Returns `rows` in sorted order. The sorted order is ascending by the first 
// column, with ties broken by the second column, then the third, and so on.
// The implementation uses std::sort internally.
inline std::vector<Row> sorted(std::vector<Row> rows) {
  std::sort(rows.begin(), rows.end());
  return rows;
}

// Runs a SQL statement and returns the rows of its result in sorted order.
// Reports a test failure if the statement fails.
inline std::vector<Row> query(Database& db, const std::string& sql) {
  QueryResult result;
  const Status status = db.execute(sql, result);
  if (status != Status::Ok) {
    ADD_FAILURE() << "\"" << sql << "\" failed with " << status << ": "
                  << result.message;
    return {};
  }
  return sorted(result.rows());
}

// Returns a plan node with the given schema to use as the child of the plan
// node of the executor that is being tested, when the child executor is a
// ValuesExecutor. Only its schema matters; it is never executed.
inline PhysicalPlanPtr values_plan(const Schema& schema) {
  return std::make_shared<PhysicalSeqScan>(nullptr, schema);
}

// Helper methods for building expressions.

// A reference to the column of `schema` called `name`.
inline ExprPtr col(const Schema& schema, std::string_view name) {
  const std::optional<std::size_t> index = schema.find(name);
  if (!index) throw std::invalid_argument("no column called " + std::string(name));
  return make_column_ref(*index, schema.column(*index).type, std::string(name));
}

// A reference to column number `index` of `schema`.
inline ExprPtr col(const Schema& schema, std::size_t index) {
  return make_column_ref(index, schema.column(index).type, schema.column(index).name);
}

// Constant value expression.
inline ExprPtr lit(Value value) { return make_constant(std::move(value)); }

inline ExprPtr eq(ExprPtr a, ExprPtr b) {
  return make_comparison(ComparisonOp::Equal, std::move(a), std::move(b));
}
inline ExprPtr lt(ExprPtr a, ExprPtr b) {
  return make_comparison(ComparisonOp::Less, std::move(a), std::move(b));
}
inline ExprPtr gt(ExprPtr a, ExprPtr b) {
  return make_comparison(ComparisonOp::Greater, std::move(a), std::move(b));
}
inline ExprPtr add(ExprPtr a, ExprPtr b) {
  return make_arithmetic(ArithmeticOp::Add, std::move(a), std::move(b));
}
inline ExprPtr mul(ExprPtr a, ExprPtr b) {
  return make_arithmetic(ArithmeticOp::Multiply, std::move(a), std::move(b));
}
inline ExprPtr mod(ExprPtr a, ExprPtr b) {
  return make_arithmetic(ArithmeticOp::Modulo, std::move(a), std::move(b));
}

}  // namespace test
}  // namespace minirel
