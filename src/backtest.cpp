#include "vtd/backtest.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>

#include "vtd/sizer.hpp"

namespace vtd {

Instrument make_instrument(const Stock& info, Series s, const StrategyParams& p) {
  Instrument in;
  in.info = info;
  in.s = std::move(s);
  in.ind = compute(in.s, p);
  in.at = in.s.index();
  return in;
}

BacktestConfig backtest_config(const Config& c) {
  BacktestConfig b;
  b.capital = c.capital;
  b.risk_pct = c.risk_pct;
  b.max_positions = c.max_positions;
  b.max_position_pct = c.max_position_pct;
  b.costs = c.costs;
  b.params = c.strategy;
  b.from = c.backtest_from;
  return b;
}

namespace {

struct Position {
  int k = 0;  // instrument index
  long qty = 0;
  double entry = 0, stop = 0, cash_out = 0, risk_per_share = 0;
  int day_in = 0;  // calendar index of the buy
  std::string date_in;
  bool exit_pending = false;
  bool counted_block = false;
};

struct Order {
  int k = 0;
  double stop = 0;
};

}  // namespace

BacktestResult run_backtest(const std::vector<Instrument>& u, const Series& cal, const Series& etf,
                            const BacktestConfig& cfg) {
  BacktestResult r;
  const auto& days = cal.bars;
  int start = 0, end = static_cast<int>(days.size()) - 1;
  while (start <= end && !cfg.from.empty() && days[start].date < cfg.from) ++start;
  while (end >= start && !cfg.to.empty() && days[end].date > cfg.to) --end;
  if (start > end) return r;

  double cash = cfg.capital;
  std::vector<Position> pos;
  std::vector<Order> pending;
  std::vector<double> last_close(u.size(), std::numeric_limits<double>::quiet_NaN());

  auto close_position = [&](const Position& p, double px, const std::string& date, int day,
                            const std::string& why) {
    const Instrument& in = u[p.k];
    px = round_down_tick(in.info.ex, px);
    double in_cash = sell_cash(px, p.qty, cfg.costs);
    cash += in_cash;
    Trade t;
    t.symbol = in.info.symbol;
    t.entry_date = p.date_in;
    t.exit_date = date;
    t.reason = why;
    t.qty = p.qty;
    t.entry = p.entry;
    t.exit = px;
    t.stop = p.stop;
    t.pnl = in_cash - p.cash_out;
    t.costs = (p.cash_out - p.entry * p.qty) + (px * p.qty - in_cash);
    t.r = t.pnl / (p.risk_per_share * p.qty);
    t.days = day - p.day_in;
    r.trades.push_back(t);
  };

  // Investable benchmark: buy the ETF with all cash on the first day, fees included.
  long etf_qty = 0;
  double etf_cash = cfg.capital;
  auto etf_at = etf.index();

  for (int d = start; d <= end; ++d) {
    const std::string& date = days[d].date;

    // 1) Exits at today's prices.
    for (auto it = pos.begin(); it != pos.end();) {
      Position& p = *it;
      const Instrument& in = u[p.k];
      auto f = in.at.find(date);
      if (f == in.at.end()) {  // suspended or no trade today
        ++it;
        continue;
      }
      int i = f->second;
      const Bar& b = in.s.bars[i];
      double ref = i > 0 ? in.s.bars[i - 1].c : b.o;
      int age = d - p.day_in;
      double px = -1;
      std::string why;
      if (age >= 3) {
        if (p.exit_pending) {
          px = b.o, why = "trend exit";
        } else if (b.l <= p.stop) {
          px = std::min(b.o, p.stop), why = "stop";
        }
      } else if (age == kSettleDays) {  // shares arrive in the afternoon: sell at the close
        if (p.exit_pending) {
          px = b.c, why = "trend exit";
        } else if (b.l <= p.stop) {
          px = b.c, why = "stop (T+2 afternoon)";
        }
      } else if (b.l <= p.stop && !p.counted_block) {
        p.counted_block = true;
        ++r.t2_blocked_stops;  // the stop was hit but the shares cannot be sold yet
      }
      bool locked_floor = b.h == b.l && b.l <= floor_price(in.info.ex, ref);
      if (px > 0 && locked_floor) {
        ++r.limit_down_stuck;
        p.exit_pending = true;
        px = -1;
      }
      if (px > 0) {
        close_position(p, px, date, d, why);
        it = pos.erase(it);
      } else {
        ++it;
      }
    }

    // 2) Entries from yesterday's signals, at today's open.
    double equity_prev = r.equity.empty() ? cfg.capital : r.equity.back();
    for (const Order& o : pending) {
      const Instrument& in = u[o.k];
      auto f = in.at.find(date);
      if (f == in.at.end() || f->second == 0) continue;
      const Bar& b = in.s.bars[f->second];
      double ref = in.s.bars[f->second - 1].c;
      if (b.h == b.l && b.o >= ceiling_price(in.info.ex, ref)) {
        ++r.limit_up_unfilled;
        continue;
      }
      double entry = b.o;
      if (entry <= o.stop) continue;  // gapped below the stop: no trade
      SizeInput si;
      si.equity = equity_prev;
      si.cash = cash;
      si.risk_pct = cfg.risk_pct;
      si.max_position_pct = cfg.max_position_pct;
      si.entry = entry;
      si.stop = o.stop;
      si.ex = in.info.ex;
      si.costs = cfg.costs;
      SizeResult sz = size_position(si);
      if (!sz.error.empty()) continue;
      Position p;
      p.k = o.k;
      p.qty = sz.qty;
      p.entry = entry;
      p.stop = o.stop;
      p.cash_out = buy_cash(entry, sz.qty, cfg.costs);
      p.risk_per_share = sz.risk_per_share;
      p.day_in = d;
      p.date_in = date;
      cash -= p.cash_out;
      pos.push_back(p);
    }
    pending.clear();

    // 3) Mark to market at the close.
    for (size_t k = 0; k < u.size(); ++k) {
      auto f = u[k].at.find(date);
      if (f != u[k].at.end()) last_close[k] = u[k].s.bars[f->second].c;
    }
    double held = 0;
    for (const auto& p : pos) held += p.qty * last_close[p.k];
    r.dates.push_back(date);
    r.equity.push_back(cash + held);
    r.invested.push_back(held);
    r.index_bh.push_back(cfg.capital * days[d].c / days[start].c);
    auto fe = etf_at.find(date);
    if (fe != etf_at.end()) {
      const Bar& eb = etf.bars[fe->second];
      if (etf_qty == 0) {
        etf_qty = round_lot(etf_cash / (eb.o * (1 + cfg.costs.buy_fee)));
        etf_cash -= buy_cash(eb.o, etf_qty, cfg.costs);
      }
      r.etf_bh.push_back(etf_cash + etf_qty * eb.c);
    } else {
      r.etf_bh.push_back(r.etf_bh.empty() ? cfg.capital : r.etf_bh.back());
    }

    // 4) Signals at the close for tomorrow.
    for (auto& p : pos) {
      auto f = u[p.k].at.find(date);
      if (f != u[p.k].at.end() && exit_signal(u[p.k].s, u[p.k].ind, f->second)) p.exit_pending = true;
    }
    int free = cfg.max_positions - static_cast<int>(pos.size());
    if (free > 0 && d < end) {
      std::vector<std::pair<double, Order>> cands;
      for (size_t k = 0; k < u.size(); ++k) {
        bool held_k = std::any_of(pos.begin(), pos.end(), [&](const Position& p) { return p.k == static_cast<int>(k); });
        if (held_k) continue;
        auto f = u[k].at.find(date);
        if (f == u[k].at.end()) continue;
        int i = f->second;
        if (!entry_signal(u[k].s, u[k].ind, i, cfg.params, u[k].info.ex)) continue;
        Order o{static_cast<int>(k), initial_stop(u[k].s, u[k].ind, i, cfg.params, u[k].info.ex)};
        cands.push_back({momentum(u[k].s, i), o});
      }
      std::sort(cands.begin(), cands.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
      for (int j = 0; j < free && j < static_cast<int>(cands.size()); ++j) pending.push_back(cands[j].second);
    }
  }

  // Close what is still open at the last close so every trade is counted.
  for (const auto& p : pos) close_position(p, last_close[p.k], r.dates.back(), end, "open at end");
  if (!pos.empty()) r.equity.back() = cash;

  r.m = equity_metrics(r.equity);
  trade_metrics(r.m, r.trades);
  int invested_days = 0;
  for (double v : r.invested) invested_days += v > 0;
  r.m.exposure = static_cast<double>(invested_days) / r.invested.size();
  r.m_index = equity_metrics(r.index_bh);
  r.m_index.exposure = 1;
  r.m_etf = equity_metrics(r.etf_bh);
  r.m_etf.exposure = 1;
  return r;
}

Metrics equity_metrics(const std::vector<double>& eq) {
  Metrics m;
  if (eq.size() < 2) return m;
  m.total_return = eq.back() / eq.front() - 1;
  double years = (eq.size() - 1) / 250.0;
  m.cagr = std::pow(eq.back() / eq.front(), 1.0 / years) - 1;
  double peak = eq.front(), sum = 0, sum2 = 0;
  for (size_t i = 1; i < eq.size(); ++i) {
    peak = std::max(peak, eq[i]);
    m.max_drawdown = std::min(m.max_drawdown, eq[i] / peak - 1);
    double ret = eq[i] / eq[i - 1] - 1;
    sum += ret;
    sum2 += ret * ret;
  }
  double n = static_cast<double>(eq.size() - 1);
  double mean = sum / n, var = sum2 / n - mean * mean;
  m.volatility = std::sqrt(std::max(var, 0.0) * 250);
  m.sharpe = m.volatility > 0 ? mean * 250 / m.volatility : 0;
  return m;
}

void trade_metrics(Metrics& m, const std::vector<Trade>& trades) {
  m.trades = static_cast<int>(trades.size());
  if (trades.empty()) return;
  double wins = 0, losses = 0, sum_r = 0, days = 0;
  int nw = 0, nl = 0;
  for (const auto& t : trades) {
    m.costs_paid += t.costs;
    sum_r += t.r;
    days += t.days;
    if (t.pnl > 0) wins += t.pnl, ++nw;
    else losses -= t.pnl, ++nl;
  }
  m.win_rate = static_cast<double>(nw) / trades.size();
  m.avg_win = nw ? wins / nw : 0;
  m.avg_loss = nl ? losses / nl : 0;
  m.profit_factor = losses > 0 ? wins / losses : 0;
  m.expectancy_r = sum_r / trades.size();
  m.avg_days = days / trades.size();
}

std::vector<YearRow> yearly_returns(const BacktestResult& r) {
  std::vector<YearRow> out;
  if (r.dates.empty()) return out;
  std::map<int, std::pair<size_t, size_t>> span;  // year -> first, last index
  for (size_t i = 0; i < r.dates.size(); ++i) {
    int y = std::stoi(r.dates[i].substr(0, 4));
    auto it = span.find(y);
    if (it == span.end()) span[y] = {i, i};
    else it->second.second = i;
  }
  for (const auto& [y, s] : span) {
    size_t a = s.first == 0 ? 0 : s.first - 1;  // previous year's close
    auto ret = [&](const std::vector<double>& v) { return v[s.second] / v[a] - 1; };
    out.push_back({y, ret(r.equity), ret(r.index_bh), ret(r.etf_bh)});
  }
  return out;
}

}  // namespace vtd
