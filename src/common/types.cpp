#include "common/types.h"

#include <functional>
#include <sstream>

namespace minirel {

std::string_view to_string(TypeId type) {
  switch (type) {
    case TypeId::Integer: return "INTEGER";
    case TypeId::Double:  return "DOUBLE";
    case TypeId::Varchar: return "VARCHAR";
  }
  return "UNKNOWN";
}

std::ostream& operator<<(std::ostream& os, TypeId type) {
  return os << to_string(type);
}

Value Value::zero(TypeId type) {
  switch (type) {
    case TypeId::Integer: return Value(0);
    case TypeId::Double:  return Value(0.0);
    case TypeId::Varchar: return Value(std::string());
  }
  return Value();
}

double Value::to_double() const {
  if (type() == TypeId::Integer) return static_cast<double>(as_int());
  return as_double();
}

std::string Value::to_string() const {
  switch (type()) {
    case TypeId::Integer:
      return std::to_string(as_int());
    case TypeId::Double: {
      std::ostringstream os;
      os.precision(15);
      os << as_double();
      std::string text = os.str();
      // Make it clear that this is a Double: print 3.0 rather than 3.
      if (text.find_first_not_of("-0123456789") == std::string::npos) {
        text += ".0";
      }
      return text;
    }
    case TypeId::Varchar:
      return as_string();
  }
  return "";
}

std::size_t Value::hash() const {
  std::size_t h = std::visit(
      [](const auto& v) { return std::hash<std::decay_t<decltype(v)>>{}(v); },
      data_);
  return h ^ (data_.index() + 0x9e3779b9 + (h << 6) + (h >> 2));
}

std::ostream& operator<<(std::ostream& os, const Value& value) {
  return os << value.to_string();
}

std::size_t RowHash::operator()(const Row& row) const {
  std::size_t h = row.size();
  for (const Value& value : row) {
    h ^= value.hash() + 0x9e3779b9 + (h << 6) + (h >> 2);
  }
  return h;
}

std::string to_string(const Row& row) {
  std::string text = "(";
  for (std::size_t i = 0; i < row.size(); ++i) {
    if (i > 0) text += ", ";
    text += row[i].to_string();
  }
  return text + ")";
}

}  // namespace minirel
