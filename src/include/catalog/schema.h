#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "common/types.h"

namespace minirel {

/**
 * @brief Describes one column of a table/executor output.
 */
struct Column {
  Column() = default;
  Column(std::string name, TypeId type, std::size_t length = 0,
         std::string table = "")
      : name(std::move(name)), type(type), length(length), table(std::move(table)) {}

  std::string name;
  TypeId type = TypeId::Integer;

  // Maximum number of characters of a Varchar column. 
  // For other types, this is always 0.
  std::size_t length = 0;

  // Name of the table that this column is from.
  std::string table;
};

/**
 * @brief An ordered list of columns. Schemas apply to both the tables stored
 * on disk and the batches passed between executors.
 */
class Schema {
 public:
  Schema() = default;
  explicit Schema(std::vector<Column> columns) : columns_(std::move(columns)) {}

  std::size_t num_columns() const { return columns_.size(); }
  const Column& column(std::size_t index) const { return columns_.at(index); }
  const std::vector<Column>& columns() const { return columns_; }

  /**
   * @brief Returns the index of the first column called `name` (not case-sensitive),
   * or std::nullopt if there is no such column.
   */
  std::optional<std::size_t> find(std::string_view name) const;

  /**
   * @brief Returns the schema that contains every column of `left` followed
   * by every column of `right`. This is the schema of the output of a join.
   */
  static Schema concat(const Schema& left, const Schema& right);

  /**
   * @brief Returns the schema formatted as text. You can use this function for debugging.
   */
  std::string to_string() const;

 private:
  std::vector<Column> columns_;
};

/**
 * @brief Compares two names (not case sensitive).
 */
bool names_equal(std::string_view a, std::string_view b);

}  // namespace minirel
