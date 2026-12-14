#include "vtd/market.hpp"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <stdexcept>

#include "vtd/http.hpp"
#include "vtd/json.hpp"
#include "vtd/util.hpp"

namespace fs = std::filesystem;

namespace vtd {

std::vector<double> Series::closes() const {
  std::vector<double> out;
  out.reserve(bars.size());
  for (const auto& b : bars) out.push_back(b.c);
  return out;
}

std::unordered_map<std::string, int> Series::index() const {
  std::unordered_map<std::string, int> m;
  m.reserve(bars.size());
  for (size_t i = 0; i < bars.size(); ++i) m[bars[i].date] = static_cast<int>(i);
  return m;
}

Series load_csv(const std::string& path, const std::string& symbol) {
  std::ifstream in(path);
  if (!in) throw std::runtime_error("cannot open " + path);
  Series s;
  s.symbol = symbol;
  std::string line;
  std::getline(in, line);  // header
  while (std::getline(in, line)) {
    auto f = split(trim(line), ',');
    if (f.size() < 6) continue;
    Bar b;
    b.date = f[0];
    b.o = std::stod(f[1]);
    b.h = std::stod(f[2]);
    b.l = std::stod(f[3]);
    b.c = std::stod(f[4]);
    b.v = std::stod(f[5]);
    s.bars.push_back(b);
  }
  return s;
}

void save_csv(const Series& s, const std::string& path) {
  fs::create_directories(fs::path(path).parent_path());
  std::ofstream out(path);
  out << "date,open,high,low,close,volume\n";
  for (const auto& b : s.bars)
    out << b.date << ',' << fmt("%.2f,%.2f,%.2f,%.2f,%.0f", b.o, b.h, b.l, b.c, b.v) << '\n';
}

Series fetch_daily(const std::string& symbol, bool is_index, const std::string& from_date,
                   const std::string& to_date) {
  std::string url = fmt(
      "https://services.entrade.com.vn/chart-api/v2/ohlcs/%s?from=%lld&to=%lld&symbol=%s&resolution=1D",
      is_index ? "index" : "stock", static_cast<long long>(epoch_from_date(from_date)),
      static_cast<long long>(epoch_from_date(to_date) + 86400), http::url_encode(symbol).c_str());
  auto r = http::get(url, 40);
  if (!r.ok()) throw std::runtime_error("fetch " + symbol + " failed: " + (r.error.empty() ? "HTTP " + std::to_string(r.status) : r.error));
  auto j = json::parse(r.body);
  const auto &t = j["t"], &o = j["o"], &h = j["h"], &l = j["l"], &c = j["c"], &v = j["v"];
  if (!t.is_array() || t.size() == 0) throw std::runtime_error("no data for " + symbol);
  double mult = is_index ? 1.0 : 1000.0;
  auto px = [&](const json::Value& x, size_t i) {
    double p = x[i].num() * mult;
    return is_index ? p : std::round(p);
  };
  Series s;
  s.symbol = symbol;
  for (size_t i = 0; i < t.size(); ++i) {
    Bar b;
    b.date = date_from_epoch(t[i].i64());
    b.o = px(o, i);
    b.h = px(h, i);
    b.l = px(l, i);
    b.c = px(c, i);
    b.v = v[i].num();
    if (!s.bars.empty() && s.bars.back().date == b.date)
      s.bars.back() = b;  // keep one bar per day
    else
      s.bars.push_back(b);
  }
  return s;
}

Series load_or_fetch(const std::string& symbol, bool is_index, const std::string& data_dir,
                     const std::string& from_date, bool refresh) {
  std::string path = data_dir + "/cache/" + symbol + ".csv";
  bool have = fs::exists(path);
  if (have && !refresh) return load_csv(path, symbol);
  try {
    Series s = fetch_daily(symbol, is_index, from_date, today_vn());
    save_csv(s, path);
    return s;
  } catch (const std::exception&) {
    if (have) return load_csv(path, symbol);
    throw;
  }
}

}  // namespace vtd
