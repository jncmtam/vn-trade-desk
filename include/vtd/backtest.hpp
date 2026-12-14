#pragma once
// Portfolio backtest that trades like a Vietnamese retail account:
//  - signals at the close, orders at the next open
//  - 100-share lots, tick sizes, +/-7% price band
//  - a stock locked at the ceiling cannot be bought; locked at the floor cannot be sold
//  - T+2: shares bought on T cannot be sold before the afternoon of T+2, even if the stop is hit
//  - broker fees on both sides and the 0.1% sales tax
#include <string>
#include <unordered_map>
#include <vector>

#include "vtd/config.hpp"
#include "vtd/market.hpp"
#include "vtd/strategy.hpp"

namespace vtd {

struct Instrument {
  Stock info;
  Series s;
  Indicators ind;
  std::unordered_map<std::string, int> at;  // date -> bar index
};

Instrument make_instrument(const Stock& info, Series s, const StrategyParams& p);

struct Trade {
  std::string symbol, entry_date, exit_date, reason;
  long qty = 0;
  double entry = 0, exit = 0, stop = 0;
  double pnl = 0;     // VND, after fees and tax
  double costs = 0;   // fees + tax paid on this trade
  double r = 0;       // pnl in units of the risk taken
  int days = 0;       // trading days held
};

struct Metrics {
  double total_return = 0, cagr = 0, max_drawdown = 0, sharpe = 0, volatility = 0;
  double win_rate = 0, avg_win = 0, avg_loss = 0, profit_factor = 0, expectancy_r = 0;
  double exposure = 0;  // share of days with money in the market
  double costs_paid = 0;
  int trades = 0;
  double avg_days = 0;
};

struct BacktestConfig {
  double capital = 100'000'000;
  double risk_pct = 1.0;
  int max_positions = 5;
  double max_position_pct = 25;
  Costs costs;
  StrategyParams params;
  std::string from, to;  // empty = whole calendar
};

BacktestConfig backtest_config(const Config& c);

struct BacktestResult {
  std::vector<std::string> dates;
  std::vector<double> equity, index_bh, etf_bh;  // VND
  std::vector<double> invested;                  // market value held each day
  std::vector<Trade> trades;
  Metrics m, m_index, m_etf;
  int t2_blocked_stops = 0;     // stop hit while shares were still unsettled
  int limit_up_unfilled = 0;    // buy orders lost to a locked ceiling
  int limit_down_stuck = 0;     // sells delayed by a locked floor
};

// calendar: the benchmark index, whose dates define trading days.
// etf: an investable buy-and-hold alternative (may be empty).
BacktestResult run_backtest(const std::vector<Instrument>& universe, const Series& calendar,
                            const Series& etf, const BacktestConfig& cfg);

Metrics equity_metrics(const std::vector<double>& equity);
void trade_metrics(Metrics& m, const std::vector<Trade>& trades);

struct YearRow {
  int year;
  double strategy, index, etf;
};
std::vector<YearRow> yearly_returns(const BacktestResult& r);

}  // namespace vtd
