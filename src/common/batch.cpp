#include "common/batch.h"

#include <stdexcept>

namespace minirel {

// ===== ColumnVector =====

ColumnVector::ColumnVector(TypeId type) {
  switch (type) {
    case TypeId::Integer: data_ = Ints{}; break;
    case TypeId::Double:  data_ = Doubles{}; break;
    case TypeId::Varchar: data_ = Strings{}; break;
  }
}

std::size_t ColumnVector::size() const {
  return std::visit([](const auto& values) { return values.size(); }, data_);
}

Value ColumnVector::get(std::size_t row) const {
  return std::visit([row](const auto& values) { return Value(values.at(row)); },
                    data_);
}

void ColumnVector::append(const Value& value) {
  if (value.type() != type()) {
    throw std::invalid_argument("cannot append a " +
                                std::string(to_string(value.type())) +
                                " value to a " + std::string(to_string(type())) +
                                " column");
  }
  switch (type()) {
    case TypeId::Integer: ints().push_back(value.as_int()); break;
    case TypeId::Double:  doubles().push_back(value.as_double()); break;
    case TypeId::Varchar: strings().push_back(value.as_string()); break;
  }
}

void ColumnVector::append_from(const ColumnVector& source, std::size_t row,
                               std::size_t count) {
  if (source.type() != type()) {
    throw std::invalid_argument("column types do not match");
  }
  std::visit(
      [&](auto& values) {
        const auto& from = std::get<std::decay_t<decltype(values)>>(source.data_);
        values.insert(values.end(), count, from.at(row));
      },
      data_);
}

void ColumnVector::append_all(const ColumnVector& source) {
  if (source.type() != type()) {
    throw std::invalid_argument("column types do not match");
  }
  std::visit(
      [&](auto& values) {
        const auto& from = std::get<std::decay_t<decltype(values)>>(source.data_);
        values.insert(values.end(), from.begin(), from.end());
      },
      data_);
}

void ColumnVector::clear() {
  std::visit([](auto& values) { values.clear(); }, data_);
}

// ===== Batch =====

Batch::Batch(const Schema& schema) {
  columns_.reserve(schema.num_columns());
  for (const Column& column : schema.columns()) {
    columns_.emplace_back(column.type);
  }
}

Batch::Batch(std::vector<ColumnVector> columns) : columns_(std::move(columns)) {
  for (const ColumnVector& column : columns_) {
    if (column.size() != columns_[0].size()) {
      throw std::invalid_argument(
          "every column of a batch must have the same number of values");
    }
  }
}

Row Batch::row(std::size_t row) const {
  Row values;
  values.reserve(columns_.size());
  for (const ColumnVector& column : columns_) values.push_back(column.get(row));
  return values;
}

void Batch::append_row(const Row& values) {
  if (values.size() != columns_.size()) {
    throw std::invalid_argument("row has " + std::to_string(values.size()) +
                                " values, but the batch has " +
                                std::to_string(columns_.size()) + " columns");
  }
  for (std::size_t i = 0; i < columns_.size(); ++i) {
    if (values[i].type() != columns_[i].type()) {
      throw std::invalid_argument("value " + std::to_string(i) +
                                  " of the row has the wrong type");
    }
  }
  for (std::size_t i = 0; i < columns_.size(); ++i) columns_[i].append(values[i]);
}

void Batch::append_row(const Batch& source, std::size_t row) {
  if (source.columns_.size() != columns_.size()) {
    throw std::invalid_argument("batches have different numbers of columns");
  }
  for (std::size_t i = 0; i < columns_.size(); ++i) {
    columns_[i].append_from(source.columns_[i], row);
  }
}

void Batch::append_joined_row(const Batch& left, std::size_t left_row,
                              const Batch& right, std::size_t right_row) {
  const std::size_t num_left = left.columns_.size();
  if (num_left + right.columns_.size() != columns_.size()) {
    throw std::invalid_argument(
        "the batch must have one column for every column of left and right");
  }
  for (std::size_t i = 0; i < num_left; ++i) {
    columns_[i].append_from(left.columns_[i], left_row);
  }
  for (std::size_t i = 0; i < right.columns_.size(); ++i) {
    columns_[num_left + i].append_from(right.columns_[i], right_row);
  }
}

void Batch::clear() {
  for (ColumnVector& column : columns_) column.clear();
}

bool Batch::matches(const Schema& schema) const {
  if (columns_.size() != schema.num_columns()) return false;
  for (std::size_t i = 0; i < columns_.size(); ++i) {
    if (columns_[i].type() != schema.column(i).type) return false;
  }
  return true;
}

}  // namespace minirel
