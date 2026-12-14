#include "vtd/util.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <ctime>
#include <sstream>

namespace vtd {

std::vector<std::string> split(const std::string& s, char delim) {
  std::vector<std::string> out;
  std::string cur;
  for (char c : s) {
    if (c == delim) {
      out.push_back(cur);
      cur.clear();
    } else {
      cur += c;
    }
  }
  out.push_back(cur);
  return out;
}

std::vector<std::string> split_ws(const std::string& s) {
  std::istringstream in(s);
  std::vector<std::string> out;
  std::string w;
  while (in >> w) out.push_back(w);
  return out;
}

std::string trim(const std::string& s) {
  size_t a = 0, b = s.size();
  while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
  while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
  return s.substr(a, b - a);
}

std::string upper(std::string s) {
  for (auto& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
  return s;
}

std::string lower(std::string s) {
  for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

bool starts_with(const std::string& s, const std::string& p) {
  return s.size() >= p.size() && s.compare(0, p.size(), p) == 0;
}

std::string fmt(const char* f, ...) {
  va_list ap;
  va_start(ap, f);
  char buf[1024];
  int n = std::vsnprintf(buf, sizeof buf, f, ap);
  va_end(ap);
  if (n < static_cast<int>(sizeof buf)) return std::string(buf, n < 0 ? 0 : n);
  std::string big(static_cast<size_t>(n) + 1, '\0');
  va_start(ap, f);
  std::vsnprintf(big.data(), big.size(), f, ap);
  va_end(ap);
  big.resize(static_cast<size_t>(n));
  return big;
}

std::string vnd(double v) {
  long long x = std::llround(v);
  bool neg = x < 0;
  std::string digits = std::to_string(neg ? -x : x);
  std::string out;
  int count = 0;
  for (auto it = digits.rbegin(); it != digits.rend(); ++it) {
    if (count && count % 3 == 0) out += ',';
    out += *it;
    ++count;
  }
  if (neg) out += '-';
  std::reverse(out.begin(), out.end());
  return out;
}

std::string pct(double frac, int dp) {
  return fmt("%+.*f%%", dp, frac * 100.0);
}

std::string html_escape(const std::string& s) {
  std::string o;
  o.reserve(s.size());
  for (char c : s) {
    switch (c) {
      case '&': o += "&amp;"; break;
      case '<': o += "&lt;"; break;
      case '>': o += "&gt;"; break;
      case '"': o += "&quot;"; break;
      default: o += c;
    }
  }
  return o;
}

static constexpr int64_t kVnOffset = 7 * 3600;

std::string date_from_epoch(int64_t t) {
  time_t x = static_cast<time_t>(t + kVnOffset);
  std::tm tm{};
  gmtime_r(&x, &tm);
  char buf[16];
  std::strftime(buf, sizeof buf, "%Y-%m-%d", &tm);
  return buf;
}

int64_t epoch_from_date(const std::string& d) {
  std::tm tm{};
  if (std::sscanf(d.c_str(), "%d-%d-%d", &tm.tm_year, &tm.tm_mon, &tm.tm_mday) != 3) return 0;
  tm.tm_year -= 1900;
  tm.tm_mon -= 1;
  return static_cast<int64_t>(timegm(&tm)) - kVnOffset;
}

std::string today_vn() { return date_from_epoch(static_cast<int64_t>(std::time(nullptr))); }

int weekday(const std::string& d) {
  time_t x = static_cast<time_t>(epoch_from_date(d) + kVnOffset);
  std::tm tm{};
  gmtime_r(&x, &tm);
  return tm.tm_wday;
}

std::string add_trading_days(const std::string& d, int n) {
  int64_t t = epoch_from_date(d);
  std::string cur = d;
  while (n > 0) {
    t += 86400;
    cur = date_from_epoch(t);
    int w = weekday(cur);
    if (w != 0 && w != 6) --n;
  }
  return cur;
}

int trading_days_between(const std::string& from, const std::string& to) {
  if (to <= from) return 0;
  int n = 0;
  int64_t t = epoch_from_date(from);
  int64_t end = epoch_from_date(to);
  while (t < end) {
    t += 86400;
    int w = weekday(date_from_epoch(t));
    if (w != 0 && w != 6) ++n;
  }
  return n;
}

void now_vn(int& hour, int& minute, int& wday) {
  time_t x = std::time(nullptr) + kVnOffset;
  std::tm tm{};
  gmtime_r(&x, &tm);
  hour = tm.tm_hour;
  minute = tm.tm_min;
  wday = tm.tm_wday;
}

}  // namespace vtd
