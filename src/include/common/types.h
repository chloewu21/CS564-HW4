#pragma once

#include <cstddef>
#include <cstdint>
#include <ostream>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace minirel {

/**
 * @brief The data types supported by the engine.
 */
enum class TypeId {
  Integer,  // 64-bit signed integer (int64_t)
  Double,   // 64-bit floating point number (double)
  Varchar,  // string (std::string)
};

// Utility functions for TypeId.
std::string_view to_string(TypeId type);
std::ostream& operator<<(std::ostream& os, TypeId type);

/**
 * @brief A single value of one of the supported types.
 */
class Value {
 public:
  /**
   * @brief Constructs the Integer value 0.
   */
  Value() = default;

  // Constructs an Integer value from any integer type (int, std::size_t, etc.).
  template <typename T,
            std::enable_if_t<std::is_integral_v<T> && !std::is_same_v<T, bool>,
                             int> = 0>
  Value(T value) : data_(static_cast<std::int64_t>(value)) {}

  // Constructs a Double value.
  Value(double value) : data_(value) {}

  // Constructs a Varchar value.
  Value(std::string value) : data_(std::move(value)) {}
  Value(const char* value) : data_(std::string(value)) {}

  /**
   * @brief Returns the zero value of `type` (0, 0.0 or the empty string).
   */
  static Value zero(TypeId type);

  /**
   * @brief Returns the type of the value.
   */
  TypeId type() const { return static_cast<TypeId>(data_.index()); }

  // Accessors for the underlying value. They throw std::bad_variant_access
  // if the value does not have the requested type.
  std::int64_t as_int() const { return std::get<std::int64_t>(data_); }
  double as_double() const { return std::get<double>(data_); }
  const std::string& as_string() const { return std::get<std::string>(data_); }

  /**
   * @brief Returns an Integer or Double value as a double. Throws
   * std::bad_variant_access if the value has the type Varchar.
   */
  double to_double() const;

  /**
   * @brief Returns the value formatted as text, e.g., `42`, `2.5` or `abc`.
   */
  std::string to_string() const;

  /**
   * @brief Returns a hash of the value. Values that are equal have the same
   * hash.
   */
  std::size_t hash() const;

  // Values are equal only if they have the same type and the same value, so
  // Value(1) != Value(1.0). Values of the same type are ordered by value;
  // values of different types are ordered by type.
  friend bool operator==(const Value& a, const Value& b) { return a.data_ == b.data_; }
  friend bool operator!=(const Value& a, const Value& b) { return a.data_ != b.data_; }
  friend bool operator<(const Value& a, const Value& b) { return a.data_ < b.data_; }

 private:
  // The order of the alternatives must match the order of TypeId.
  std::variant<std::int64_t, double, std::string> data_;
};

std::ostream& operator<<(std::ostream& os, const Value& value);

/**
 * @brief One row of values. Rows can be compared with == and <, so they can
 * be used as keys of a std::map. To use them as keys of a std::unordered_map, 
 * pass RowHash as the hash function to an std::unordered_map instance, e.g.,
 *
 *     std::unordered_map<Row, int, RowHash> counts;
 *
 * This hash function can be used in the hash join executor implementation.
 */
using Row = std::vector<Value>;

struct RowHash {
  std::size_t operator()(const Row& row) const;
};

std::string to_string(const Row& row);

}  // namespace minirel

template <>
struct std::hash<minirel::Value> {
  std::size_t operator()(const minirel::Value& value) const { return value.hash(); }
};
