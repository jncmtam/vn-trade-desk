#include "vtd/desk.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <set>
#include <stdexcept>

#include "vtd/report.hpp"
#include "vtd/risk.hpp"
#include "vtd/sizer.hpp"
#include "vtd/strategy.hpp"
#include "vtd/util.hpp"

namespace fs = std::filesystem;

namespace vtd {

// ---------- shared helpers ----------

Universe load_universe(const Config& cfg, bool refresh) {
  Universe u;
  std::string from = "2014-06-01";  // indicator warm-up before the backtest starts
  u.calendar = load_or_fetch(cfg.benchmark, true, cfg.data_dir, from, refresh);
  u.etf = load_or_fetch(cfg.etf, false, cfg.data_dir, from, refresh);
  for (const auto& st : cfg.watchlist)
    u.stocks.push_back(make_instrument(st, load_or_fetch(st.symbol, false, cfg.data_dir, from, refresh), cfg.strategy));
  return u;
}

BacktestResult backtest_and_report(const Config& cfg, const Universe& u, const std::string& html_path,
                                   const std::string& svg_dir, bool with_grid) {
  BacktestConfig bc = backtest_config(cfg);
  BacktestResult r = run_backtest(u.stocks, u.calendar, u.etf, bc);
  Grid g;
  if (with_grid) {
    g.breakouts = {10, 20, 40, 55};
    g.atr_mults = {1.5, 2.0, 2.5, 3.0};
    for (int bo : g.breakouts) {
      for (double am : g.atr_mults) {
        BacktestConfig c = bc;
        c.params.breakout = bo;
        c.params.atr_mult = am;
        std::vector<Instrument> stocks;
        for (const auto& in : u.stocks) stocks.push_back(make_instrument(in.info, in.s, c.params));
        g.cells.push_back({bo, am, run_backtest(stocks, u.calendar, u.etf, c).m});
      }
    }
  }
  write_report(r, g, cfg, html_path, svg_dir);
  return r;
}

double parse_price(const std::string& raw) {
  std::string s;
  for (char c : raw)
    if (c != ',' && c != '_') s += c;
  double v = std::stod(s);
  return v < 1000 ? std::round(v * 1000) : v;  // traders type prices in thousands: 47.5 = 47,500
}

static double parse_pct(const std::string& s) {
  std::string t = s;
  if (!t.empty() && t.back() == '%') t.pop_back();
  return std::stod(t);
}

static std::string pre(const std::string& s) { return "<pre>" + html_escape(s) + "</pre>"; }

// ---------- Desk ----------

Desk::Desk(Config cfg, std::string journal_path, std::string alerts_path)
    : cfg_(std::move(cfg)), journal_(std::move(journal_path)), alerts_path_(std::move(alerts_path)) {}

const Series& Desk::series(const std::string& symbol, bool fresh) {
  std::string today = today_vn();
  auto it = cache_.find(symbol);
  if (it != cache_.end() && it->second.day == today && !fresh) return it->second.s;
  bool is_index = symbol == cfg_.benchmark;
  Series s = load_or_fetch(symbol, is_index, cfg_.data_dir, "2014-06-01", true);
  auto& c = cache_[symbol];
  c.day = today;
  c.s = std::move(s);
  return c.s;
}

Exchange Desk::exchange_of(const std::string& symbol) const {
  const Stock* s = cfg_.find(symbol);
  return s ? s->ex : Exchange::HOSE;
}

Book Desk::book() const { return build_book(journal_.fills(), cfg_.capital); }

double Desk::equity(const Book& b) {
  double e = b.cash;
  for (const auto& [sym, h] : b.holdings) e += h.qty * series(sym).last().c;
  return e;
}

Desk::Reply Desk::handle(const std::string& text) {
  auto a = split_ws(text);
  if (a.empty()) return help();
  std::string cmd = lower(a[0]);
  if (auto at = cmd.find('@'); at != std::string::npos) cmd = cmd.substr(0, at);  // /size@MyBot
  for (size_t i = 1; i < a.size(); ++i) a[i] = trim(a[i]);
  try {
    if (cmd == "/start" || cmd == "/help") return help();
    if (cmd == "/quote" || cmd == "/q") return quote(a);
    if (cmd == "/size") return size(a);
    if (cmd == "/scan") return scan();
    if (cmd == "/buy") return trade(a, true);
    if (cmd == "/sell") return trade(a, false);
    if (cmd == "/pos") return positions();
    if (cmd == "/risk") return risk();
    if (cmd == "/alert" || cmd == "/alerts") return alert(a);
    if (cmd == "/bt" || cmd == "/backtest") return backtest();
    if (cmd == "/report") return {daily_report(), ""};
    return {"Unknown command. Send /help.", ""};
  } catch (const std::exception& e) {
    return {"Error: " + html_escape(e.what()), ""};
  }
}

Desk::Reply Desk::help() const {
  return {"<b>VN trade desk</b>\n"
          "/scan: today's breakout setups on your watchlist\n"
          "/size FPT 1% [stop]: shares to buy for 1% risk\n"
          "/quote FPT: last price, ceiling, floor, tick\n"
          "/buy FPT 500 47.5 [stop=45] [real]: log a buy\n"
          "/sell FPT 500 52: log a sell (checks T+2)\n"
          "/pos: holdings and P&amp;L after fees and tax\n"
          "/risk: exposure, sectors, open risk, VaR\n"
          "/alert FPT &gt; 50 · /alerts · /alert del 1\n"
          "/bt: run the backtest and send the report\n"
          "/report: end-of-day summary\n\n"
          "Prices can be typed in thousands: 47.5 = 47,500 VND.",
          ""};
}

Desk::Reply Desk::quote(const std::vector<std::string>& a) {
  if (a.size() < 2) return {"Usage: /quote FPT", ""};
  std::string sym = upper(a[1]);
  const Series& s = series(sym, true);
  Exchange ex = exchange_of(sym);
  const Bar& b = s.last();
  double prev = s.bars.size() > 1 ? s.bars[s.bars.size() - 2].c : b.c;
  std::string t = fmt("%s (%s) · %s\n", sym.c_str(), exchange_name(ex), b.date.c_str());
  t += fmt("Last      %10s  %s\n", vnd(b.c).c_str(), pct(b.c / prev - 1).c_str());
  t += fmt("Day range %10s – %s\n", vnd(b.l).c_str(), vnd(b.h).c_str());
  t += fmt("Volume    %10s shares\n", vnd(b.v).c_str());
  t += fmt("\nNext session (reference %s)\n", vnd(b.c).c_str());
  t += fmt("Ceiling   %10s\nFloor     %10s\nTick      %10s\n", vnd(ceiling_price(ex, b.c)).c_str(),
           vnd(floor_price(ex, b.c)).c_str(), vnd(tick_size(ex, b.c)).c_str());
  return {pre(t), ""};
}

Desk::Reply Desk::size(const std::vector<std::string>& a) {
  if (a.size() < 2) return {"Usage: /size FPT [1%] [stop]", ""};
  std::string sym = upper(a[1]);
  double risk_pct = a.size() > 2 ? parse_pct(a[2]) : cfg_.risk_pct;
  const Series& s = series(sym);
  Exchange ex = exchange_of(sym);
  auto ind = compute(s, cfg_.strategy);
  int i = static_cast<int>(s.bars.size()) - 1;
  double entry = s.last().c;
  double stop = a.size() > 3 ? round_down_tick(ex, parse_price(a[3])) : initial_stop(s, ind, i, cfg_.strategy, ex);
  Book b = book();
  double eq = equity(b);
  SizeInput in;
  in.equity = eq;
  in.cash = b.cash;
  in.risk_pct = risk_pct;
  in.max_position_pct = cfg_.max_position_pct;
  in.entry = entry;
  in.stop = stop;
  in.ex = ex;
  in.costs = cfg_.costs;
  SizeResult r = size_position(in);
  std::string t = fmt("%s (%s) · last close %s\n", sym.c_str(), exchange_name(ex), vnd(entry).c_str());
  t += fmt("Entry ~ %s · stop %s (%s%s)\n", vnd(entry).c_str(), vnd(stop).c_str(), pct(stop / entry - 1).c_str(),
           a.size() > 3 ? "" : fmt(", %.1fx ATR", cfg_.strategy.atr_mult).c_str());
  if (!r.error.empty()) return {pre(t + "\n" + r.error), ""};
  t += fmt("\nBuy %s shares = %ld lots\n", vnd(r.qty).c_str(), r.qty / kLot);
  t += fmt("Position %s VND (%s of equity)\n", vnd(r.value).c_str(), pct(r.position_pct).substr(1).c_str());
  t += fmt("Limited by: %s\n", r.limited_by.c_str());
  t += fmt("Loss if stopped: %s VND (%s of equity)\n", vnd(r.max_loss).c_str(), pct(r.max_loss_pct, 2).substr(1).c_str());
  t += "  fees and 0.1% sales tax included\n";
  t += fmt("\nEquity %s · cash %s\n", vnd(eq).c_str(), vnd(b.cash).c_str());
  t += fmt("Next session band %s – %s, tick %s\n", vnd(floor_price(ex, entry)).c_str(),
           vnd(ceiling_price(ex, entry)).c_str(), vnd(tick_size(ex, entry)).c_str());
  t += fmt("T+2: bought %s, sellable %s afternoon\n", today_vn().c_str(), add_trading_days(today_vn(), 2).c_str());
  return {pre(t), ""};
}

Desk::Reply Desk::scan() {
  Book b = book();
  double eq = equity(b);
  std::string hits, near, exits;
  int n_hits = 0;
  for (const auto& st : cfg_.watchlist) {
    const Series& s = series(st.symbol);
    if (s.bars.size() < 80) continue;
    auto ind = compute(s, cfg_.strategy);
    int i = static_cast<int>(s.bars.size()) - 1;
    const Bar& bar = s.bars[i];
    bool held = b.holdings.count(st.symbol) > 0;
    if (held && exit_signal(s, ind, i)) exits += fmt("%-4s closed %s below MA%d %s\n", st.symbol.c_str(),
                                                     vnd(bar.c).c_str(), cfg_.strategy.exit_ma, vnd(ind.exit[i]).c_str());
    if (held) continue;
    if (entry_signal(s, ind, i, cfg_.strategy, st.ex)) {
      ++n_hits;
      double stop = initial_stop(s, ind, i, cfg_.strategy, st.ex);
      SizeInput in;
      in.equity = eq;
      in.cash = b.cash;
      in.risk_pct = cfg_.risk_pct;
      in.max_position_pct = cfg_.max_position_pct;
      in.entry = bar.c;
      in.stop = stop;
      in.ex = st.ex;
      in.costs = cfg_.costs;
      SizeResult r = size_position(in);
      hits += fmt("%-4s %8s stop %8s  %s  mom60 %s\n", st.symbol.c_str(), vnd(bar.c).c_str(), vnd(stop).c_str(),
                  r.error.empty() ? fmt("%ld lots", r.qty / kLot).c_str() : "no size",
                  pct(momentum(s, i)).c_str());
    } else if (near_entry(s, ind, i)) {
      near += fmt("%-4s %8s  %s from %d-day high\n", st.symbol.c_str(), vnd(bar.c).c_str(),
                  pct(bar.c / ind.high_n[i] - 1).c_str(), cfg_.strategy.breakout);
    }
  }
  std::string date = series(cfg_.benchmark).last().date;
  std::string t = fmt("<b>Scan %s</b> · %zu stocks\n", date.c_str(), cfg_.watchlist.size());
  t += fmt("\n<b>Breakouts (%d)</b>", n_hits) + (hits.empty() ? std::string("\nnone today\n") : pre(hits));
  t += "\n<b>Close to a breakout</b>" + (near.empty() ? std::string("\nnone\n") : pre(near));
  if (!exits.empty()) t += "\n<b>Exit signals on your holdings</b>" + pre(exits);
  t += "\nSignals use today's close; orders go in at the next open.";
  return {t, ""};
}

Desk::Reply Desk::trade(const std::vector<std::string>& a, bool buy) {
  if (a.size() < 4) return {buy ? "Usage: /buy FPT 500 47.5 [stop=45] [real]" : "Usage: /sell FPT 500 52 [real]", ""};
  std::string sym = upper(a[1]);
  long qty = std::stol(a[2]);
  double price = parse_price(a[3]);
  Exchange ex = exchange_of(sym);
  Fill f;
  f.date = today_vn();
  f.side = buy ? "BUY" : "SELL";
  f.symbol = sym;
  f.qty = qty;
  f.price = price;
  for (size_t k = 4; k < a.size(); ++k) {
    std::string x = lower(a[k]);
    if (starts_with(x, "stop=")) f.stop = round_down_tick(ex, parse_price(x.substr(5)));
    else if (x == "real" || x == "paper") f.mode = x;
    else f.note += (f.note.empty() ? "" : " ") + a[k];
  }
  std::replace(f.note.begin(), f.note.end(), ',', ';');
  if (qty <= 0 || qty % kLot != 0) return {"Quantity must be a whole number of lots (100 shares).", ""};
  if (!on_tick(ex, price))
    return {fmt("%s is not on the %s tick for %s (tick %s VND).", vnd(price).c_str(), exchange_name(ex),
                sym.c_str(), vnd(tick_size(ex, price)).c_str()),
            ""};
  const Series& s = series(sym);
  double ref = s.bars.size() > 1 && s.last().date == today_vn() ? s.bars[s.bars.size() - 2].c : s.last().c;
  if (price > ceiling_price(ex, ref) || price < floor_price(ex, ref))
    return {fmt("%s is outside today's band %s – %s.", vnd(price).c_str(), vnd(floor_price(ex, ref)).c_str(),
                vnd(ceiling_price(ex, ref)).c_str()),
            ""};
  Book b = book();
  double gross = price * qty;
  if (buy) {
    f.fee = std::round(gross * cfg_.costs.buy_fee);
    if (gross + f.fee > b.cash + 1)
      return {fmt("Not enough cash: need %s, have %s VND.", vnd(gross + f.fee).c_str(), vnd(b.cash).c_str()), ""};
  } else {
    auto it = b.holdings.find(sym);
    long held = it == b.holdings.end() ? 0 : it->second.qty;
    long settled = it == b.holdings.end() ? 0 : it->second.settled(f.date);
    if (qty > held) return {fmt("You hold %ld %s.", held, sym.c_str()), ""};
    if (qty > settled)
      return {fmt("Only %ld of your %ld %s shares have settled (T+2). The rest can be sold later.", settled, held,
                  sym.c_str()),
              ""};
    f.fee = std::round(gross * cfg_.costs.sell_fee);
    f.tax = std::round(gross * cfg_.costs.sell_tax);
  }
  journal_.add(f);
  std::string t = fmt("Logged %s %s %s x %s (%s)\n", f.side.c_str(), vnd(qty).c_str(), sym.c_str(), vnd(price).c_str(),
                      f.mode.c_str());
  t += fmt("Fee %s VND%s\n", vnd(f.fee).c_str(), buy ? "" : fmt(" · tax %s VND", vnd(f.tax).c_str()).c_str());
  if (buy) {
    t += fmt("Sellable from %s afternoon (T+2)\n", add_trading_days(f.date, kSettleDays).c_str());
    if (f.stop > 0) t += fmt("Stop %s (%s)\n", vnd(f.stop).c_str(), pct(f.stop / price - 1).c_str());
    // Check the trade against your own rules. It is logged anyway: the journal records what you did.
    double eq = equity(b);
    std::string warn;
    if (f.stop <= 0) {
      warn += "No stop logged. Add stop=PRICE so /risk can measure it.\n";
    } else {
      double loss = gross + f.fee - sell_cash(f.stop, qty, cfg_.costs);
      if (loss / eq * 100 > cfg_.risk_pct * 1.05)
        warn += fmt("Risks %s VND = %s of equity, above your %.1f%% rule.\n", vnd(loss).c_str(),
                    pct(loss / eq, 2).substr(1).c_str(), cfg_.risk_pct);
    }
    double held = 0;
    if (auto it = b.holdings.find(sym); it != b.holdings.end()) held = it->second.qty * price;
    if ((held + gross) / eq * 100 > cfg_.max_position_pct)
      warn += fmt("%s is now %s of equity, above your %.0f%% cap.\n", sym.c_str(),
                  pct((held + gross) / eq).substr(1).c_str(), cfg_.max_position_pct);
    if (!warn.empty()) t += "\n⚠ " + warn;
  } else {
    Book after = book();
    t += fmt("Realized P&L to date: %s VND\n", vnd(after.realized).c_str());
  }
  return {pre(t), ""};
}

Desk::Reply Desk::positions() {
  Book b = book();
  double eq = equity(b);
  std::string t = fmt("%-4s %6s %9s %9s %8s %12s\n", "", "Qty", "Avg", "Last", "P&L", "Value");
  double unreal = 0;
  for (const auto& [sym, h] : b.holdings) {
    double last = series(sym).last().c;
    double value = h.qty * last;
    double exit_cash = sell_cash(last, h.qty, cfg_.costs);  // what you would get if you sold now
    double pnl = exit_cash - h.avg_cost * h.qty;
    unreal += pnl;
    t += fmt("%-4s %6ld %9s %9s %8s %12s\n", sym.c_str(), h.qty, vnd(h.avg_cost).c_str(), vnd(last).c_str(),
             pct(pnl / (h.avg_cost * h.qty)).c_str(), vnd(value).c_str());
  }
  if (b.holdings.empty()) t += "No open positions.\n";
  t += fmt("\nCash        %16s\nEquity      %16s  (%s since start)\n", vnd(b.cash).c_str(), vnd(eq).c_str(),
           pct(eq / cfg_.capital - 1).c_str());
  t += fmt("Unrealized  %16s  (after selling costs)\nRealized    %16s\n", vnd(unreal).c_str(), vnd(b.realized).c_str());
  t += fmt("Fees paid   %16s\nTax paid    %16s\n", vnd(b.fees).c_str(), vnd(b.taxes).c_str());
  if (b.closed_trades)
    t += fmt("Closed sells %d, winners %s\n", b.closed_trades,
             pct(double(b.winning_trades) / b.closed_trades).substr(1).c_str());
  return {pre(t), ""};
}

Desk::Reply Desk::risk() {
  Book b = book();
  if (b.holdings.empty()) return {"No open positions, no market risk. Cash: " + vnd(b.cash) + " VND.", ""};
  double eq = equity(b);
  std::map<std::string, double> value, by_sector;
  std::map<std::string, const Series*> ser;
  double invested = 0, open_risk = 0;
  std::string warn;
  for (const auto& [sym, h] : b.holdings) {
    const Series& s = series(sym);
    double v = h.qty * s.last().c;
    value[sym] = v;
    ser[sym] = &s;
    invested += v;
    const Stock* st = cfg_.find(sym);
    by_sector[st ? st->sector : "Other"] += v;
    if (h.stop > 0) open_risk += std::max(0.0, h.qty * s.last().c - sell_cash(h.stop, h.qty, cfg_.costs));
    else warn += fmt("%s has no stop logged.\n", sym.c_str());
    if (v / eq * 100 > cfg_.max_position_pct)
      warn += fmt("%s is %s of equity, above your %.0f%% cap.\n", sym.c_str(), pct(v / eq).substr(1).c_str(),
                  cfg_.max_position_pct);
  }
  std::string t = fmt("Equity %s · invested %s (%s)\n", vnd(eq).c_str(), vnd(invested).c_str(),
                      pct(invested / eq).substr(1).c_str());
  t += fmt("Open risk to stops: %s VND (%s of equity)\n", vnd(open_risk).c_str(), pct(open_risk / eq, 2).substr(1).c_str());
  double var = historical_var95(value, ser);
  t += fmt("1-day VaR 95%%: %s VND (%s)\n", vnd(var).c_str(), pct(var / eq, 2).substr(1).c_str());
  t += "  on 1 day in 20, expect to lose at least this\n";
  t += "\nBy sector\n";
  for (const auto& [sec, v] : by_sector) {
    t += fmt("%-14s %6s\n", sec.c_str(), pct(v / eq).substr(1).c_str());
    if (v / eq > 0.4) warn += fmt("%s is over 40%% of equity.\n", sec.c_str());
  }
  if (value.size() > 1) {
    t += "\nCorrelation of daily moves (60 days)\n";
    std::vector<std::string> syms;
    for (const auto& kv : value) syms.push_back(kv.first);
    for (size_t i = 0; i < syms.size(); ++i)
      for (size_t j = i + 1; j < syms.size(); ++j) {
        double c = return_correlation(*ser[syms[i]], *ser[syms[j]]);
        t += fmt("%s-%s %+.2f\n", syms[i].c_str(), syms[j].c_str(), c);
        if (c > 0.7) warn += fmt("%s and %s move together (%.2f): almost one bet.\n", syms[i].c_str(), syms[j].c_str(), c);
      }
  }
  if (!warn.empty()) t += "\nWarnings\n" + warn;
  return {pre(t), ""};
}

std::vector<Alert> Desk::load_alerts() const {
  std::vector<Alert> v;
  std::ifstream in(alerts_path_);
  std::string line;
  while (std::getline(in, line)) {
    auto f = split(trim(line), ',');
    if (f.size() < 3 || f[1].empty()) continue;
    v.push_back({f[0], f[1][0], std::stod(f[2])});
  }
  return v;
}

void Desk::save_alerts(const std::vector<Alert>& v) const {
  if (fs::path(alerts_path_).has_parent_path()) fs::create_directories(fs::path(alerts_path_).parent_path());
  std::ofstream out(alerts_path_);
  for (const auto& x : v) out << x.symbol << ',' << x.op << ',' << fmt("%.0f", x.price) << '\n';
}

Desk::Reply Desk::alert(const std::vector<std::string>& a) {
  auto v = load_alerts();
  if (a.size() >= 3 && lower(a[1]) == "del") {
    size_t k = std::stoul(a[2]);
    if (k == 0 || k > v.size()) return {"No such alert.", ""};
    v.erase(v.begin() + static_cast<long>(k - 1));
    save_alerts(v);
    return {"Alert removed.", ""};
  }
  if (a.size() >= 4) {
    Alert x{upper(a[1]), a[2].empty() ? '>' : a[2][0], parse_price(a[3])};
    if (x.op != '>' && x.op != '<') return {"Use &gt; or &lt;, e.g. /alert FPT &gt; 50", ""};
    series(x.symbol);  // fails early on an unknown symbol
    v.push_back(x);
    save_alerts(v);
    return {fmt("Alert set: %s %c %s. Checked every 5 minutes in trading hours.", x.symbol.c_str(), x.op,
                vnd(x.price).c_str()),
            ""};
  }
  if (v.empty()) return {"No alerts. Set one with /alert FPT &gt; 50", ""};
  std::string t;
  for (size_t i = 0; i < v.size(); ++i) t += fmt("%zu. %s %c %s\n", i + 1, v[i].symbol.c_str(), v[i].op, vnd(v[i].price).c_str());
  return {pre(t), ""};
}

std::vector<std::string> Desk::check_alerts() {
  auto v = load_alerts();
  std::vector<std::string> fired;
  std::vector<Alert> keep;
  std::set<std::string> refreshed;
  for (const auto& x : v) {
    bool fresh = refreshed.insert(x.symbol).second;
    double last = series(x.symbol, fresh).last().c;
    bool hit = x.op == '>' ? last >= x.price : last <= x.price;
    if (hit)
      fired.push_back(fmt("🔔 %s is %s (alert %c %s)", x.symbol.c_str(), vnd(last).c_str(), x.op, vnd(x.price).c_str()));
    else
      keep.push_back(x);
  }
  if (keep.size() != v.size()) save_alerts(keep);
  return fired;
}

Desk::Reply Desk::backtest() {
  Universe u = load_universe(cfg_, false);
  std::string html = "reports/backtest.html";
  BacktestResult r = backtest_and_report(cfg_, u, html, "", false);
  return {text_summary(r), html};
}

std::string Desk::daily_report() {
  cache_.clear();  // pick up today's closes
  const Series& idx = series(cfg_.benchmark);
  const Bar& b = idx.last();
  double prev = idx.bars.size() > 1 ? idx.bars[idx.bars.size() - 2].c : b.c;
  std::string t = fmt("<b>Close %s</b> · VN-Index %.2f (%s)\n\n", b.date.c_str(), b.c, pct(b.c / prev - 1, 2).c_str());
  t += positions().html + "\n";
  t += scan().html;
  return t;
}

}  // namespace vtd
