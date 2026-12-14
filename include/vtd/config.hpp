#pragma once
#include <string>
#include <vector>

#include "vtd/rules.hpp"

namespace vtd {

struct Stock {
  std::string symbol;
  Exchange ex = Exchange::HOSE;
  std::string sector;
};

struct StrategyParams {
  int breakout = 20;      // buy when the close beats the highest high of the last N days
  int trend_ma = 50;      // ...and is above a rising N-day average
  int exit_ma = 20;       // sell when the close falls below this average
  int atr_n = 14;
  double atr_mult = 2.0;  // initial stop = entry - atr_mult * ATR
  double min_value_bn = 10;  // skip stocks trading less than this many billion VND a day
};

struct Config {
  double capital = 100'000'000;  // starting cash in VND
  double risk_pct = 1.0;         // max loss per trade, % of equity
  int max_positions = 5;
  double max_position_pct = 25;  // max size of one position, % of equity
  Costs costs;
  StrategyParams strategy;
  std::string backtest_from = "2016-01-01";
  std::string data_dir = "data";
  std::string watchlist_path = "config/watchlist.csv";
  std::string benchmark = "VNINDEX";
  std::string etf = "E1VFVN30";
  std::vector<Stock> watchlist;

  const Stock* find(const std::string& symbol) const;
};

Config load_config(const std::string& path);  // key = value lines, # comments
std::vector<Stock> load_watchlist(const std::string& path);

}  // namespace vtd
