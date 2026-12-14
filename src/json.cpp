#include "vtd/json.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>

namespace vtd::json {

static const Value kNull;
static const Array kEmptyArray;
static const Object kEmptyObject;

const Array& Value::arr() const { return is_array() ? std::get<Array>(v) : kEmptyArray; }
const Object& Value::obj() const { return is_object() ? std::get<Object>(v) : kEmptyObject; }

bool Value::has(const std::string& key) const {
  for (const auto& kv : obj())
    if (kv.first == key) return true;
  return false;
}

const Value& Value::operator[](const std::string& key) const {
  for (const auto& kv : obj())
    if (kv.first == key) return kv.second;
  return kNull;
}

const Value& Value::operator[](size_t i) const {
  const auto& a = arr();
  return i < a.size() ? a[i] : kNull;
}

size_t Value::size() const {
  if (is_array()) return arr().size();
  if (is_object()) return obj().size();
  return 0;
}

namespace {

struct Parser {
  const std::string& s;
  size_t i = 0;

  [[noreturn]] void fail(const char* what) const {
    throw std::runtime_error(std::string("json: ") + what + " at offset " + std::to_string(i));
  }
  void ws() {
    while (i < s.size() && (s[i] == ' ' || s[i] == '\n' || s[i] == '\r' || s[i] == '\t')) ++i;
  }
  bool lit(const char* w) {
    size_t n = std::char_traits<char>::length(w);
    if (s.compare(i, n, w) == 0) {
      i += n;
      return true;
    }
    return false;
  }

  static void utf8(std::string& out, uint32_t cp) {
    if (cp < 0x80) {
      out += static_cast<char>(cp);
    } else if (cp < 0x800) {
      out += static_cast<char>(0xC0 | (cp >> 6));
      out += static_cast<char>(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
      out += static_cast<char>(0xE0 | (cp >> 12));
      out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
      out += static_cast<char>(0x80 | (cp & 0x3F));
    } else {
      out += static_cast<char>(0xF0 | (cp >> 18));
      out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
      out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
      out += static_cast<char>(0x80 | (cp & 0x3F));
    }
  }

  uint32_t hex4() {
    if (i + 4 > s.size()) fail("short \\u escape");
    uint32_t cp = 0;
    for (int k = 0; k < 4; ++k) {
      char c = s[i++];
      cp <<= 4;
      if (c >= '0' && c <= '9') cp |= static_cast<uint32_t>(c - '0');
      else if (c >= 'a' && c <= 'f') cp |= static_cast<uint32_t>(c - 'a' + 10);
      else if (c >= 'A' && c <= 'F') cp |= static_cast<uint32_t>(c - 'A' + 10);
      else fail("bad hex digit");
    }
    return cp;
  }

  std::string string() {
    if (s[i] != '"') fail("expected string");
    ++i;
    std::string out;
    while (true) {
      if (i >= s.size()) fail("unterminated string");
      char c = s[i++];
      if (c == '"') break;
      if (c != '\\') {
        out += c;
        continue;
      }
      if (i >= s.size()) fail("bad escape");
      char e = s[i++];
      switch (e) {
        case '"': out += '"'; break;
        case '\\': out += '\\'; break;
        case '/': out += '/'; break;
        case 'b': out += '\b'; break;
        case 'f': out += '\f'; break;
        case 'n': out += '\n'; break;
        case 'r': out += '\r'; break;
        case 't': out += '\t'; break;
        case 'u': {
          uint32_t cp = hex4();
          if (cp >= 0xD800 && cp <= 0xDBFF && s.compare(i, 2, "\\u") == 0) {
            i += 2;
            uint32_t lo = hex4();
            cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
          }
          utf8(out, cp);
          break;
        }
        default: fail("bad escape");
      }
    }
    return out;
  }

  Value value() {
    ws();
    if (i >= s.size()) fail("unexpected end");
    char c = s[i];
    if (c == '{') {
      ++i;
      Object o;
      ws();
      if (s[i] == '}') {
        ++i;
        return o;
      }
      while (true) {
        ws();
        std::string k = string();
        ws();
        if (s[i] != ':') fail("expected ':'");
        ++i;
        o.emplace_back(std::move(k), value());
        ws();
        if (s[i] == ',') { ++i; continue; }
        if (s[i] == '}') { ++i; break; }
        fail("expected ',' or '}'");
      }
      return o;
    }
    if (c == '[') {
      ++i;
      Array a;
      ws();
      if (s[i] == ']') {
        ++i;
        return a;
      }
      while (true) {
        a.push_back(value());
        ws();
        if (s[i] == ',') { ++i; continue; }
        if (s[i] == ']') { ++i; break; }
        fail("expected ',' or ']'");
      }
      return a;
    }
    if (c == '"') return string();
    if (lit("true")) return true;
    if (lit("false")) return false;
    if (lit("null")) return nullptr;
    const char* start = s.c_str() + i;
    char* end = nullptr;
    double d = std::strtod(start, &end);
    if (end == start) fail("unexpected character");
    i += static_cast<size_t>(end - start);
    return d;
  }
};

void write(std::string& out, const Value& v) {
  if (v.is_null()) {
    out += "null";
  } else if (v.is_bool()) {
    out += v.boolean() ? "true" : "false";
  } else if (v.is_number()) {
    double d = v.num();
    char buf[40];
    if (std::isfinite(d) && std::fabs(d) < 1e15 && d == std::floor(d))
      std::snprintf(buf, sizeof buf, "%.0f", d);
    else
      std::snprintf(buf, sizeof buf, "%.10g", d);
    out += buf;
  } else if (v.is_string()) {
    out += '"';
    for (unsigned char c : v.str()) {
      switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
          if (c < 0x20) {
            char buf[8];
            std::snprintf(buf, sizeof buf, "\\u%04x", c);
            out += buf;
          } else {
            out += static_cast<char>(c);
          }
      }
    }
    out += '"';
  } else if (v.is_array()) {
    out += '[';
    bool first = true;
    for (const auto& x : v.arr()) {
      if (!first) out += ',';
      first = false;
      write(out, x);
    }
    out += ']';
  } else {
    out += '{';
    bool first = true;
    for (const auto& kv : v.obj()) {
      if (!first) out += ',';
      first = false;
      write(out, Value(kv.first));
      out += ':';
      write(out, kv.second);
    }
    out += '}';
  }
}

}  // namespace

Value parse(const std::string& text) {
  Parser p{text};
  Value v = p.value();
  p.ws();
  if (p.i != text.size()) p.fail("trailing characters");
  return v;
}

std::string dump(const Value& v) {
  std::string out;
  write(out, v);
  return out;
}

}  // namespace vtd::json
