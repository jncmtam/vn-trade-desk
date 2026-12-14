// Unit tests: no network, no framework. Run with `make test`.
#include <cmath>
#include <cstdio>
#include <string>

#include "vtd/backtest.hpp"
#include "vtd/journal.hpp"
#include "vtd/json.hpp"
#include "vtd/rules.hpp"
#include "vtd/sizer.hpp"
#include "vtd/strategy.hpp"
#include "vtd/util.hpp"

using namespace vtd;

static int g_fail = 0, g_pass = 0;

#define CHECK(cond)                                                    \
  do {                                                                 \
    if (cond) {                                                        \
      ++g_pass;                                                        \
    } else {                                                           \
      ++g_fail;                                                        \
      std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);      \
    }                                                                  \
  } while (0)
#define NEAR(a, b) CHECK(std::fabs((a) - (b)) < 1e-6)

static void test_json() {
  auto v = json::parse(R"({"ok":true,"result":[{"update_id":987654321012,"message":{"chat":{"id":-100123},
                       "text":"Chào Tâm 🚀"}}]})");
  CHECK(v["ok"].boolean());
  const auto& m = v["result"][0];
  CHECK(m["update_id"].i64() == 987654321012LL);
  CHECK(m["message"]["chat"]["id"].i64() == -100123);
  CHECK(m["message"]["text"].str() == "Chào Tâm 🚀");
  CHECK(v["missing"]["deep"].is_null());
  CHECK(json::dump(json::Object{{"a", 1}, {"b", "x\"y"}}) == R"({"a":1,"b":"x\"y"})");
  bool threw = false;
  try {
    json::parse("{bad}");
  } catch (const std::exception&) {
    threw = true;
  }
  CHECK(threw);
}

static void test_rules() {
  CHECK(tick_size(Exchange::HOSE, 9990) == 10);
  CHECK(tick_size(Exchange::HOSE, 10000) == 50);
  CHECK(tick_size(Exchange::HOSE, 49950) == 50);
  CHECK(tick_size(Exchange::HOSE, 50000) == 100);
  CHECK(tick_size(Exchange::HNX, 9990) == 100);
  NEAR(round_down_tick(Exchange::HOSE, 50020), 50000);
  NEAR(round_down_tick(Exchange::HOSE, 47730), 47700);
  NEAR(round_up_tick(Exchange::HOSE, 44361), 44400);
  NEAR(ceiling_price(Exchange::HOSE, 47700), 51000);  // 47,700 * 1.07 = 51,039
  NEAR(floor_price(Exchange::HOSE, 47700), 44400);    // 47,700 * 0.93 = 44,361
  NEAR(ceiling_price(Exchange::HNX, 20000), 22000);
  CHECK(on_tick(Exchange::HOSE, 47750));
  CHECK(!on_tick(Exchange::HOSE, 47720));
  CHECK(round_lot(279.9) == 200);
  CHECK(round_lot(-5) == 0);
  Costs c;
  NEAR(buy_cash(10000, 100, c), 1'001'500);
  NEAR(sell_cash(10000, 100, c), 997'500);  // 0.15% fee + 0.1% tax
}

static void test_sizer() {
  SizeInput in;
  in.equity = 100'000'000;
  in.cash = 100'000'000;
  in.risk_pct = 1;
  in.entry = 47700;
  in.stop = 44300;
  SizeResult r = size_position(in);
  CHECK(r.error.empty());
  CHECK(r.qty == 200);  // 1M VND / ~3,581 VND risk per share = 279 -> 2 lots
  CHECK(r.limited_by == "risk");
  CHECK(r.max_loss <= 1'000'000);

  in.risk_pct = 10;  // risk allows much more, the 25% cap binds
  r = size_position(in);
  CHECK(r.qty == 500 && r.limited_by == "position cap");

  in.cash = 5'000'000;  // cash binds
  r = size_position(in);
  CHECK(r.qty == 100 && r.limited_by == "cash");

  in.stop = 48000;
  CHECK(!size_position(in).error.empty());
}

static void test_dates() {
  CHECK(weekday("2026-12-11") == 5);                            // Friday
  CHECK(add_trading_days("2026-12-11", 2) == "2026-12-15");     // Fri + 2 trading days = Tue
  CHECK(trading_days_between("2026-12-11", "2026-12-14") == 1);  // Fri -> Mon
  CHECK(date_from_epoch(epoch_from_date("2026-01-31")) == "2026-01-31");
}

static void test_book() {
  std::vector<Fill> f;
  f.push_back({"2026-12-11", "BUY", "AAA", 1000, 10000, 15000, 0, 9000, "paper", ""});
  f.push_back({"2026-12-15", "SELL", "AAA", 400, 11000, 6600, 4400, 0, "paper", ""});
  Book b = build_book({f[0]}, 20'000'000);
  const Holding& h = b.holdings.at("AAA");
  NEAR(h.avg_cost, 10015);
  CHECK(h.settled("2026-12-14") == 0);     // Monday: only 1 trading day
  CHECK(h.settled("2026-12-15") == 1000);  // Tuesday: T+2
  b = build_book(f, 20'000'000);
  NEAR(b.realized, 4'400'000 - 6'600 - 4'400 - 400 * 10015.0);
  CHECK(b.holdings.at("AAA").qty == 600);
  NEAR(b.cash, 20'000'000 - 10'015'000 + 4'389'000);
}

// Synthetic market: a rising stock with pullbacks, then a crash.
static Series synthetic(const std::string& sym, int n, double drift, double phase) {
  Series s;
  s.symbol = sym;
  double p = 20000;
  for (int i = 0; i < n; ++i) {
    double move = drift + 0.025 * std::sin(i / 6.0 + phase);
    if (i > n * 3 / 4) move = -0.02;
    double o = p;
    p = std::round(p * (1 + move));
    Bar b;
    b.date = add_trading_days("2020-01-01", i);
    b.o = o;
    b.c = p;
    b.h = std::max(o, p) * 1.01;
    b.l = std::min(o, p) * 0.99;
    b.v = 2'000'000;
    s.bars.push_back(b);
  }
  return s;
}

static void test_backtest_accounting() {
  BacktestConfig cfg;
  cfg.params.min_value_bn = 1;
  std::vector<Instrument> u;
  u.push_back(make_instrument({"AAA", Exchange::HOSE, "X"}, synthetic("AAA", 400, 0.004, 0), cfg.params));
  u.push_back(make_instrument({"BBB", Exchange::HOSE, "Y"}, synthetic("BBB", 400, 0.003, 2), cfg.params));
  Series cal = synthetic("IDX", 400, 0.002, 1);
  BacktestResult r = run_backtest(u, cal, Series{}, cfg);
  CHECK(r.m.trades > 0);
  double pnl = 0;
  bool settled_ok = true;
  for (const auto& t : r.trades) {
    pnl += t.pnl;
    if (t.days < kSettleDays) settled_ok = false;  // never sold before T+2
    if (t.qty % kLot != 0) settled_ok = false;     // always whole lots
  }
  CHECK(settled_ok);
  // Every VND is accounted for: final equity = capital + sum of trade P&L.
  CHECK(std::fabs(r.equity.back() - (cfg.capital + pnl)) < 1.0);
  CHECK(r.m.costs_paid > 0);
}

static void test_no_entry_at_locked_ceiling() {
  StrategyParams p;
  p.min_value_bn = 0;
  Series s = synthetic("AAA", 120, 0.004, 0);
  Bar& last = s.bars.back();
  double ref = s.bars[s.bars.size() - 2].c;
  last.c = last.h = ceiling_price(Exchange::HOSE, ref);
  auto ind = compute(s, p);
  CHECK(!entry_signal(s, ind, static_cast<int>(s.bars.size()) - 1, p, Exchange::HOSE));
}

int main() {
  test_json();
  test_rules();
  test_sizer();
  test_dates();
  test_book();
  test_backtest_accounting();
  test_no_entry_at_locked_ceiling();
  std::printf("%d passed, %d failed\n", g_pass, g_fail);
  return g_fail ? 1 : 0;
}
