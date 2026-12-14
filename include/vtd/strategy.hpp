#pragma once
// Trend-breakout rules. The same functions drive the live /scan command and the backtest,
// so what the bot suggests today is exactly what was tested on history.
#include <vector>

#include "vtd/config.hpp"
#include "vtd/market.hpp"

namespace vtd {

std::vector<double> sma(const std::vector<double>& x, int n);
std::vector<double> atr(const std::vector<Bar>& b, int n);         // Wilder's average true range
std::vector<double> prior_high(const std::vector<Bar>& b, int n);  // highest high of the n days before i
std::vector<double> traded_value(const std::vector<Bar>& b, int n);  // average close*volume, VND

struct Indicators {
  std::vector<double> high_n, trend, exit, atr, value;
};

Indicators compute(const Series& s, const StrategyParams& p);

// Signals are judged at the close of bar i and acted on at the next open.
bool entry_signal(const Series& s, const Indicators& ind, int i, const StrategyParams& p, Exchange ex);
bool near_entry(const Series& s, const Indicators& ind, int i, double within = 0.02);
bool exit_signal(const Series& s, const Indicators& ind, int i);
double initial_stop(const Series& s, const Indicators& ind, int i, const StrategyParams& p, Exchange ex);
double momentum(const Series& s, int i, int n = 60);  // ranks competing signals

}  // namespace vtd
