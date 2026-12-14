#include "vtd/config.hpp"

#include <fstream>
#include <stdexcept>

#include "vtd/util.hpp"

namespace vtd {

const Stock* Config::find(const std::string& symbol) const {
  for (const auto& s : watchlist)
    if (s.symbol == symbol) return &s;
  return nullptr;
}

std::vector<Stock> load_watchlist(const std::string& path) {
  std::ifstream in(path);
  if (!in) throw std::runtime_error("cannot open watchlist " + path);
  std::vector<Stock> out;
  std::string line;
  while (std::getline(in, line)) {
    line = trim(line);
    if (line.empty() || line[0] == '#' || starts_with(lower(line), "symbol")) continue;
    auto f = split(line, ',');
    if (f.size() < 3) continue;
    out.push_back({upper(trim(f[0])), parse_exchange(f[1]), trim(f[2])});
  }
  return out;
}

Config load_config(const std::string& path) {
  std::ifstream in(path);
  if (!in) throw std::runtime_error("cannot open config " + path);
  Config c;
  std::string line;
  while (std::getline(in, line)) {
    auto hash = line.find('#');
    if (hash != std::string::npos) line = line.substr(0, hash);
    auto eq = line.find('=');
    if (eq == std::string::npos) continue;
    std::string k = trim(line.substr(0, eq)), v = trim(line.substr(eq + 1));
    auto d = [&] { return std::stod(v); };
    if (k == "capital") c.capital = d();
    else if (k == "risk_pct") c.risk_pct = d();
    else if (k == "max_positions") c.max_positions = std::stoi(v);
    else if (k == "max_position_pct") c.max_position_pct = d();
    else if (k == "buy_fee") c.costs.buy_fee = d();
    else if (k == "sell_fee") c.costs.sell_fee = d();
    else if (k == "sell_tax") c.costs.sell_tax = d();
    else if (k == "breakout") c.strategy.breakout = std::stoi(v);
    else if (k == "trend_ma") c.strategy.trend_ma = std::stoi(v);
    else if (k == "exit_ma") c.strategy.exit_ma = std::stoi(v);
    else if (k == "atr_mult") c.strategy.atr_mult = d();
    else if (k == "min_value_bn") c.strategy.min_value_bn = d();
    else if (k == "backtest_from") c.backtest_from = v;
    else if (k == "data_dir") c.data_dir = v;
    else if (k == "watchlist") c.watchlist_path = v;
    else if (k == "benchmark") c.benchmark = v;
    else if (k == "etf") c.etf = v;
    else throw std::runtime_error("unknown config key: " + k);
  }
  c.watchlist = load_watchlist(c.watchlist_path);
  return c;
}

}  // namespace vtd
