#include "vtd/strategy.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace vtd {

static const double kNaN = std::numeric_limits<double>::quiet_NaN();

std::vector<double> sma(const std::vector<double>& x, int n) {
  std::vector<double> out(x.size(), kNaN);
  double sum = 0;
  for (size_t i = 0; i < x.size(); ++i) {
    sum += x[i];
    if (i >= static_cast<size_t>(n)) sum -= x[i - n];
    if (i + 1 >= static_cast<size_t>(n)) out[i] = sum / n;
  }
  return out;
}

std::vector<double> atr(const std::vector<Bar>& b, int n) {
  std::vector<double> out(b.size(), kNaN);
  if (b.size() <= static_cast<size_t>(n)) return out;
  auto tr = [&](size_t i) {
    double pc = b[i - 1].c;
    return std::max({b[i].h - b[i].l, std::fabs(b[i].h - pc), std::fabs(b[i].l - pc)});
  };
  double a = 0;
  for (int i = 1; i <= n; ++i) a += tr(i);
  a /= n;
  out[n] = a;
  for (size_t i = n + 1; i < b.size(); ++i) {
    a = (a * (n - 1) + tr(i)) / n;
    out[i] = a;
  }
  return out;
}

std::vector<double> prior_high(const std::vector<Bar>& b, int n) {
  std::vector<double> out(b.size(), kNaN);
  for (size_t i = n; i < b.size(); ++i) {
    double m = 0;
    for (size_t k = i - n; k < i; ++k) m = std::max(m, b[k].h);
    out[i] = m;
  }
  return out;
}

std::vector<double> traded_value(const std::vector<Bar>& b, int n) {
  std::vector<double> v(b.size());
  for (size_t i = 0; i < b.size(); ++i) v[i] = b[i].c * b[i].v;
  return sma(v, n);
}

Indicators compute(const Series& s, const StrategyParams& p) {
  Indicators ind;
  auto c = s.closes();
  ind.high_n = prior_high(s.bars, p.breakout);
  ind.trend = sma(c, p.trend_ma);
  ind.exit = sma(c, p.exit_ma);
  ind.atr = atr(s.bars, p.atr_n);
  ind.value = traded_value(s.bars, 20);
  return ind;
}

static bool ok(double x) { return std::isfinite(x); }

bool entry_signal(const Series& s, const Indicators& ind, int i, const StrategyParams& p, Exchange ex) {
  if (i < 11 || i >= static_cast<int>(s.bars.size())) return false;
  const Bar& b = s.bars[i];
  if (!ok(ind.high_n[i]) || !ok(ind.trend[i]) || !ok(ind.trend[i - 10]) || !ok(ind.atr[i])) return false;
  bool breakout = b.c > ind.high_n[i];
  bool uptrend = b.c > ind.trend[i] && ind.trend[i] > ind.trend[i - 10];
  bool liquid = ind.value[i] >= p.min_value_bn * 1e9;
  // A close locked at the ceiling usually cannot be bought next morning: skip it.
  bool not_locked = b.c < ceiling_price(ex, s.bars[i - 1].c);
  return breakout && uptrend && liquid && not_locked;
}

bool near_entry(const Series& s, const Indicators& ind, int i, double within) {
  if (i < 11 || !ok(ind.high_n[i]) || !ok(ind.trend[i])) return false;
  const Bar& b = s.bars[i];
  return b.c <= ind.high_n[i] && b.c >= ind.high_n[i] * (1 - within) && b.c > ind.trend[i];
}

bool exit_signal(const Series& s, const Indicators& ind, int i) {
  return ok(ind.exit[i]) && s.bars[i].c < ind.exit[i];
}

double initial_stop(const Series& s, const Indicators& ind, int i, const StrategyParams& p, Exchange ex) {
  return round_down_tick(ex, s.bars[i].c - p.atr_mult * ind.atr[i]);
}

double momentum(const Series& s, int i, int n) {
  if (i < n) return 0;
  return s.bars[i].c / s.bars[i - n].c - 1.0;
}

}  // namespace vtd
