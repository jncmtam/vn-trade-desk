#pragma once
#include <string>
#include <unordered_map>
#include <vector>

namespace vtd {

struct Bar {
  std::string date;  // YYYY-MM-DD, Vietnam time
  double o = 0, h = 0, l = 0, c = 0, v = 0;  // stock prices in VND, volume in shares
};

struct Series {
  std::string symbol;
  std::vector<Bar> bars;

  bool empty() const { return bars.empty(); }
  const Bar& last() const { return bars.back(); }
  std::vector<double> closes() const;
  std::unordered_map<std::string, int> index() const;  // date -> bar index
};

Series load_csv(const std::string& path, const std::string& symbol);
void save_csv(const Series& s, const std::string& path);

// Daily bars from DNSE's public chart service (prices adjusted for dividends and splits).
// Stock prices come in thousands of VND and are converted to VND; index points are kept.
Series fetch_daily(const std::string& symbol, bool is_index, const std::string& from_date,
                   const std::string& to_date);

// Reads data_dir/cache/SYMBOL.csv, downloading it first when missing or when refresh is set.
// If a refresh fails but a cached copy exists, the cached copy is used.
Series load_or_fetch(const std::string& symbol, bool is_index, const std::string& data_dir,
                     const std::string& from_date, bool refresh);

}  // namespace vtd
