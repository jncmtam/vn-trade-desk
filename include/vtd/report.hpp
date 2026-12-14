#pragma once
// Backtest report: self-contained HTML with inline SVG charts, plus the charts as
// separate .svg files for the README. No plotting library needed.
#include <string>
#include <vector>

#include "vtd/backtest.hpp"

namespace vtd {

struct GridCell {
  int breakout = 0;
  double atr_mult = 0;
  Metrics m;
};

struct Grid {
  std::vector<int> breakouts;
  std::vector<double> atr_mults;
  std::vector<GridCell> cells;  // row-major: breakout x atr_mult
};

std::string svg_equity(const BacktestResult& r);
std::string svg_drawdown(const BacktestResult& r);
std::string svg_yearly(const std::vector<YearRow>& rows);
std::string svg_r_histogram(const std::vector<Trade>& trades);
std::string svg_grid(const Grid& g, bool cagr);  // cagr=false shows max drawdown

void write_report(const BacktestResult& r, const Grid& grid, const Config& cfg,
                  const std::string& html_path, const std::string& svg_dir);

std::string text_summary(const BacktestResult& r);  // short version for Telegram

}  // namespace vtd
