#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "catalog/schema.h"
#include "common/types.h"

namespace minirel {

/**
 * @brief The maximum number of rows in a batch passed from one executor to another.
 */
inline constexpr std::size_t BATCH_SIZE = 1024;

/**
 * @brief The values of a column as a typed std::vector.
 */
class ColumnVector {
 public:
  using Ints = std::vector<std::int64_t>; // Integer column
  using Doubles = std::vector<double>; // Double floating point column
  using Strings = std::vector<std::string>; // Varchar column

  /**
   * @brief Constructs an empty column of the given type.
   */
  explicit ColumnVector(TypeId type = TypeId::Integer);

  // Constructs a column from a vector of values.
  ColumnVector(Ints values) : data_(std::move(values)) {}
  ColumnVector(Doubles values) : data_(std::move(values)) {}
  ColumnVector(Strings values) : data_(std::move(values)) {}

  TypeId type() const { return static_cast<TypeId>(data_.index()); }
  std::size_t size() const;
  bool empty() const { return size() == 0; }

  // Direct access to the typed vector.
  // These functions throw std::bad_variant_access if the column
  // does not have the requested type.
  Ints& ints() { return std::get<Ints>(data_); }
  const Ints& ints() const { return std::get<Ints>(data_); }
  Doubles& doubles() { return std::get<Doubles>(data_); }
  const Doubles& doubles() const { return std::get<Doubles>(data_); }
  Strings& strings() { return std::get<Strings>(data_); }
  const Strings& strings() const { return std::get<Strings>(data_); }

  /**
   * @brief Returns the value at position `row` as a Value. Throws
   * std::out_of_range if `row` is not a valid position.
   */
  Value get(std::size_t row) const;

  /**
   * @brief Appends `value` to the end of the column. Throws
   * std::invalid_argument if the value does not have the column's type.
   */
  void append(const Value& value);

  /**
   * @brief Appends `count` copies of the value at position `row` of `source`
   * to the end of the column. Throws std::invalid_argument if `source` does
   * not have the column's type, and std::out_of_range if `row` is not a
   * valid position.
   */
  void append_from(const ColumnVector& source, std::size_t row,
                   std::size_t count = 1);

  /**
   * @brief Appends every value of `source` to the end of the column. Throws
   * std::invalid_argument if `source` does not have the column's type.
   */
  void append_all(const ColumnVector& source);

  /**
   * @brief Removes every value from the column. The type does not change.
   */
  void clear();

 private:
  // The order of the alternatives must match the order of TypeId.
  std::variant<Ints, Doubles, Strings> data_;
};

/**
 * @brief A batch of rows. Batches are how executors pass data to each other.
 * During each call, an executor hands over up to BATCH_SIZE rows.
 *
 * Every column of a batch has the same number of values. Row `i` of the
 * batch is made up of the i-th value of every column.
 */
class Batch {
 public:
  /**
   * @brief Constructs a batch with no columns and no rows.
   */
  Batch() = default;

  /**
   * @brief Constructs an empty batch with one column for every column of
   * `schema`.
   */
  explicit Batch(const Schema& schema);

  /**
   * @brief Constructs a batch from columns. Throws std::invalid_argument if
   * the columns do not all have the same number of values.
   */
  explicit Batch(std::vector<ColumnVector> columns);

  // Getter functions for the number of columns, rows, and whether the batch is empty.
  std::size_t num_columns() const { return columns_.size(); }
  std::size_t num_rows() const { return columns_.empty() ? 0 : columns_[0].size(); }
  bool empty() const { return num_rows() == 0; }

  /**
   * @brief Returns true if the batch has BATCH_SIZE rows or more.
   */
  bool full() const { return num_rows() >= BATCH_SIZE; }

  ColumnVector& column(std::size_t index) { return columns_.at(index); }
  const ColumnVector& column(std::size_t index) const { return columns_.at(index); }

  /**
   * @brief Returns row `row` as a Row of values.
   */
  Row row(std::size_t row) const;

  /**
   * @brief Appends a row of values to this batch. Throws std::invalid_argument
   * if the row does not have one value of the right type for every column.
   */
  void append_row(const Row& values);

  /**
   * @brief Appends row `row` of `source` to this batch. Throws std::invalid_argument
   * if `source` does not have the same column types as this batch.
   */
  void append_row(const Batch& source, std::size_t row);

  /**
   * @brief Appends the row formed by row `left_row` of `left` followed by
   * row `right_row` of `right`. Throws std::invalid_argument if the column
   * types of `left` followed by those of `right` are not the column types of
   * this batch.
   */
  void append_joined_row(const Batch& left, std::size_t left_row,
                         const Batch& right, std::size_t right_row);

  /**
   * @brief Removes every row from the batch. The columns and their types do
   * not change.
   */
  void clear();

  /**
   * @brief Returns true if the batch has one column of the right type for
   * every column of `schema`.
   */
  bool matches(const Schema& schema) const;

 private:
  std::vector<ColumnVector> columns_;
};

}  // namespace minirel
