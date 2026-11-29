#include "catalog/schema.h"

#include <algorithm>
#include <cctype>

namespace minirel {

std::optional<std::size_t> Schema::find(std::string_view name) const {
  for (std::size_t i = 0; i < columns_.size(); ++i) {
    if (names_equal(columns_[i].name, name)) return i;
  }
  return std::nullopt;
}

Schema Schema::concat(const Schema& left, const Schema& right) {
  std::vector<Column> columns = left.columns_;
  columns.insert(columns.end(), right.columns_.begin(), right.columns_.end());
  return Schema(std::move(columns));
}

std::string Schema::to_string() const {
  std::string text = "(";
  for (std::size_t i = 0; i < columns_.size(); ++i) {
    if (i > 0) text += ", ";
    text += columns_[i].name;
    text += ' ';
    text += minirel::to_string(columns_[i].type);
  }
  return text + ")";
}

bool names_equal(std::string_view a, std::string_view b) {
  return std::equal(a.begin(), a.end(), b.begin(), b.end(), [](char x, char y) {
    return std::tolower(static_cast<unsigned char>(x)) ==
           std::tolower(static_cast<unsigned char>(y));
  });
}

}  // namespace minirel
