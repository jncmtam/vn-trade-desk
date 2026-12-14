#pragma once
// Minimal JSON reader/writer: enough for the Telegram Bot API and market data,
// so the project needs no third-party libraries besides libcurl.
#include <cstdint>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace vtd::json {

struct Value;
using Array = std::vector<Value>;
using Object = std::vector<std::pair<std::string, Value>>;  // keeps key order

struct Value {
  std::variant<std::nullptr_t, bool, double, std::string, Array, Object> v;

  Value() : v(nullptr) {}
  Value(std::nullptr_t) : v(nullptr) {}
  Value(bool b) : v(b) {}
  Value(double d) : v(d) {}
  Value(int i) : v(static_cast<double>(i)) {}
  Value(long i) : v(static_cast<double>(i)) {}
  Value(long long i) : v(static_cast<double>(i)) {}
  Value(const char* s) : v(std::string(s)) {}
  Value(std::string s) : v(std::move(s)) {}
  Value(Array a) : v(std::move(a)) {}
  Value(Object o) : v(std::move(o)) {}

  bool is_null() const { return std::holds_alternative<std::nullptr_t>(v); }
  bool is_bool() const { return std::holds_alternative<bool>(v); }
  bool is_number() const { return std::holds_alternative<double>(v); }
  bool is_string() const { return std::holds_alternative<std::string>(v); }
  bool is_array() const { return std::holds_alternative<Array>(v); }
  bool is_object() const { return std::holds_alternative<Object>(v); }

  bool boolean() const { return is_bool() && std::get<bool>(v); }
  double num(double fallback = 0) const { return is_number() ? std::get<double>(v) : fallback; }
  int64_t i64(int64_t fallback = 0) const {
    return is_number() ? static_cast<int64_t>(std::get<double>(v)) : fallback;
  }
  std::string str(const std::string& fallback = "") const {
    return is_string() ? std::get<std::string>(v) : fallback;
  }
  const Array& arr() const;
  const Object& obj() const;

  bool has(const std::string& key) const;
  const Value& operator[](const std::string& key) const;  // null if missing
  const Value& operator[](size_t i) const;                // null if out of range
  size_t size() const;
};

Value parse(const std::string& text);  // throws std::runtime_error
std::string dump(const Value& v);

}  // namespace vtd::json
