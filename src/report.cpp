#include "vtd/report.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "vtd/util.hpp"

namespace fs = std::filesystem;

namespace vtd {

namespace {

const char* kBlue = "#2346d8";   // strategy
const char* kGrey = "#8a8f98";   // VN-Index
const char* kAmber = "#e08a00";  // ETF
const char* kRed = "#d4343f";
const char* kGreen = "#1f9d55";
const char* kInk = "#1b1d22";
const char* kFont = "font-family=\"Inter,Segoe UI,Helvetica,Arial,sans-serif\"";

double nice_step(double range, int ticks) {
  double raw = range / ticks;
  double mag = std::pow(10, std::floor(std::log10(raw)));
  double f = raw / mag;
  double nice = f < 1.5 ? 1 : f < 3 ? 2 : f < 7 ? 5 : 10;
  return nice * mag;
}

struct Frame {
  int w = 900, h = 360, l = 72, r = 24, t = 64, b = 36;
  double y0 = 0, y1 = 1;
  size_t n = 1;
  double x(size_t i) const { return l + (w - l - r) * (n > 1 ? double(i) / (n - 1) : 0.0); }
  double y(double v) const { return t + (h - t - b) * (1 - (v - y0) / (y1 - y0)); }
};

std::string open_svg(const Frame& f, const std::string& title) {
  return fmt("<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 %d %d\" width=\"%d\" height=\"%d\" %s>"
             "<rect width=\"100%%\" height=\"100%%\" fill=\"#ffffff\"/>"
             "<text x=\"%d\" y=\"26\" font-size=\"17\" font-weight=\"600\" fill=\"%s\">%s</text>",
             f.w, f.h, f.w, f.h, kFont, f.l, kInk, html_escape(title).c_str());
}

std::string y_axis(const Frame& f, double step, const std::string& unit, bool percent) {
  std::string s;
  for (double v = std::ceil(f.y0 / step) * step; v <= f.y1 + 1e-9; v += step) {
    double y = f.y(v);
    std::string label = percent ? fmt("%.0f%%", v * 100) : fmt("%.0f%s", v, unit.c_str());
    s += fmt("<line x1=\"%d\" x2=\"%d\" y1=\"%.1f\" y2=\"%.1f\" stroke=\"#e6e8ec\"/>", f.l, f.w - f.r, y, y);
    s += fmt("<text x=\"%d\" y=\"%.1f\" font-size=\"12\" fill=\"#5d6470\" text-anchor=\"end\">%s</text>", f.l - 8,
             y + 4, label.c_str());
  }
  return s;
}

std::string year_axis(const Frame& f, const std::vector<std::string>& dates) {
  std::string s, last;
  for (size_t i = 0; i < dates.size(); ++i) {
    std::string y = dates[i].substr(0, 4);
    if (y == last) continue;
    last = y;
    double x = f.x(i);
    s += fmt("<line x1=\"%.1f\" x2=\"%.1f\" y1=\"%d\" y2=\"%d\" stroke=\"#f0f1f4\"/>", x, x, f.t, f.h - f.b);
    s += fmt("<text x=\"%.1f\" y=\"%d\" font-size=\"12\" fill=\"#5d6470\" text-anchor=\"middle\">%s</text>", x,
             f.h - f.b + 18, y.c_str());
  }
  return s;
}

std::string polyline(const Frame& f, const std::vector<double>& v, double scale, const char* color, double width) {
  std::string pts;
  size_t stride = std::max<size_t>(1, v.size() / 1200);
  for (size_t i = 0; i < v.size(); i += stride) pts += fmt("%.1f,%.1f ", f.x(i), f.y(v[i] * scale));
  pts += fmt("%.1f,%.1f", f.x(v.size() - 1), f.y(v.back() * scale));
  return fmt("<polyline fill=\"none\" stroke=\"%s\" stroke-width=\"%.1f\" stroke-linejoin=\"round\" points=\"%s\"/>",
             color, width, pts.c_str());
}

std::string legend(int x, int y, const std::vector<std::pair<std::string, const char*>>& items) {
  std::string s;
  for (const auto& [name, color] : items) {
    s += fmt("<rect x=\"%d\" y=\"%d\" width=\"14\" height=\"4\" rx=\"2\" fill=\"%s\"/>", x, y - 4, color);
    s += fmt("<text x=\"%d\" y=\"%d\" font-size=\"13\" fill=\"%s\">%s</text>", x + 20, y + 1, kInk,
             html_escape(name).c_str());
    x += 34 + static_cast<int>(name.size()) * 7;
  }
  return s;
}

std::vector<double> drawdown(const std::vector<double>& eq) {
  std::vector<double> dd(eq.size());
  double peak = eq.empty() ? 0 : eq[0];
  for (size_t i = 0; i < eq.size(); ++i) {
    peak = std::max(peak, eq[i]);
    dd[i] = eq[i] / peak - 1;
  }
  return dd;
}

}  // namespace

std::string svg_equity(const BacktestResult& r) {
  Frame f;
  f.n = r.equity.size();
  double hi = 0, lo = 1e18;
  for (const auto* v : {&r.equity, &r.index_bh, &r.etf_bh})
    for (double x : *v) hi = std::max(hi, x / 1e6), lo = std::min(lo, x / 1e6);
  double step = nice_step(hi - lo, 5);
  f.y0 = std::floor(lo / step) * step;
  f.y1 = std::ceil(hi / step) * step;
  std::string s = open_svg(f, "Growth of 100M VND: strategy vs VN-Index vs VN30 ETF (after fees and tax)");
  s += y_axis(f, step, "M", false) + year_axis(f, r.dates);
  s += polyline(f, r.index_bh, 1e-6, kGrey, 1.6);
  s += polyline(f, r.etf_bh, 1e-6, kAmber, 1.6);
  s += polyline(f, r.equity, 1e-6, kBlue, 2.4);
  s += legend(f.l, 48, {{"Strategy", kBlue}, {"VN-Index", kGrey}, {"E1VFVN30 ETF", kAmber}});
  return s + "</svg>";
}

std::string svg_drawdown(const BacktestResult& r) {
  Frame f;
  f.h = 240;
  f.n = r.equity.size();
  auto dd = drawdown(r.equity), ddi = drawdown(r.index_bh);
  double lo = std::min(*std::min_element(dd.begin(), dd.end()), *std::min_element(ddi.begin(), ddi.end()));
  double step = nice_step(-lo, 4);
  f.y0 = std::floor(lo / step) * step;
  f.y1 = 0;
  std::string s = open_svg(f, "Drawdown: how far below its last peak each one fell");
  s += y_axis(f, step, "", true) + year_axis(f, r.dates);
  std::string pts = fmt("%.1f,%.1f ", f.x(0), f.y(0));
  size_t stride = std::max<size_t>(1, dd.size() / 1200);
  for (size_t i = 0; i < dd.size(); i += stride) pts += fmt("%.1f,%.1f ", f.x(i), f.y(dd[i]));
  pts += fmt("%.1f,%.1f %.1f,%.1f", f.x(dd.size() - 1), f.y(dd.back()), f.x(dd.size() - 1), f.y(0));
  s += fmt("<polygon fill=\"%s\" fill-opacity=\"0.18\" stroke=\"none\" points=\"%s\"/>", kBlue, pts.c_str());
  s += polyline(f, ddi, 1, kGrey, 1.4);
  s += polyline(f, dd, 1, kBlue, 1.8);
  s += legend(f.l, 48, {{"Strategy", kBlue}, {"VN-Index", kGrey}});
  return s + "</svg>";
}

std::string svg_yearly(const std::vector<YearRow>& rows) {
  Frame f;
  f.h = 300;
  double hi = 0, lo = 0;
  for (const auto& y : rows) {
    hi = std::max({hi, y.strategy, y.index, y.etf});
    lo = std::min({lo, y.strategy, y.index, y.etf});
  }
  double step = nice_step(hi - lo, 5);
  f.y0 = std::floor(lo / step) * step;
  f.y1 = std::ceil(hi / step) * step;
  std::string s = open_svg(f, "Return by calendar year");
  s += y_axis(f, step, "", true);
  double slot = double(f.w - f.l - f.r) / std::max<size_t>(1, rows.size());
  double bw = std::min(18.0, slot / 4);
  for (size_t i = 0; i < rows.size(); ++i) {
    double cx = f.l + slot * (i + 0.5);
    const double vals[3] = {rows[i].strategy, rows[i].index, rows[i].etf};
    const char* cols[3] = {kBlue, kGrey, kAmber};
    for (int k = 0; k < 3; ++k) {
      double x = cx + (k - 1.5) * bw, y = f.y(std::max(0.0, vals[k])), h = std::fabs(f.y(vals[k]) - f.y(0));
      s += fmt("<rect x=\"%.1f\" y=\"%.1f\" width=\"%.1f\" height=\"%.1f\" fill=\"%s\"/>", x, y, bw - 2, h, cols[k]);
    }
    s += fmt("<text x=\"%.1f\" y=\"%d\" font-size=\"12\" fill=\"#5d6470\" text-anchor=\"middle\">%d</text>", cx,
             f.h - f.b + 18, rows[i].year);
  }
  s += fmt("<line x1=\"%d\" x2=\"%d\" y1=\"%.1f\" y2=\"%.1f\" stroke=\"%s\"/>", f.l, f.w - f.r, f.y(0), f.y(0), kInk);
  s += legend(f.l, 48, {{"Strategy", kBlue}, {"VN-Index", kGrey}, {"E1VFVN30 ETF", kAmber}});
  return s + "</svg>";
}

std::string svg_r_histogram(const std::vector<Trade>& trades) {
  Frame f;
  f.h = 280;
  const double lo = -3, hi = 8, w = 0.5;
  int nb = static_cast<int>((hi - lo) / w);
  std::vector<int> bins(nb, 0);
  for (const auto& t : trades) {
    int k = static_cast<int>(std::floor((std::clamp(t.r, lo, hi - 1e-9) - lo) / w));
    ++bins[k];
  }
  int top = std::max(1, *std::max_element(bins.begin(), bins.end()));
  double step = nice_step(top, 4);
  f.y0 = 0;
  f.y1 = std::ceil(top / step) * step;
  std::string s = open_svg(f, "Each trade's result in R (1R = the loss planned at entry)");
  s += y_axis(f, step, "", false);
  double bw = double(f.w - f.l - f.r) / nb;
  for (int k = 0; k < nb; ++k) {
    double x = f.l + k * bw, y = f.y(bins[k]);
    const char* c = lo + k * w < 0 ? kRed : kGreen;
    s += fmt("<rect x=\"%.1f\" y=\"%.1f\" width=\"%.1f\" height=\"%.1f\" fill=\"%s\" fill-opacity=\"0.85\"/>", x + 1, y,
             bw - 2, f.y(0) - y, c);
    if (std::fmod(lo + k * w, 1.0) == 0)
      s += fmt("<text x=\"%.1f\" y=\"%d\" font-size=\"12\" fill=\"#5d6470\" text-anchor=\"middle\">%+.0fR</text>", x,
               f.h - f.b + 18, lo + k * w);
  }
  return s + "</svg>";
}

std::string svg_grid(const Grid& g, bool cagr) {
  int cw = 120, ch = 44, l = 150, t = 90;
  int w = l + cw * static_cast<int>(g.atr_mults.size()) + 24;
  int h = t + ch * static_cast<int>(g.breakouts.size()) + 24;
  std::string s = fmt("<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 %d %d\" width=\"%d\" height=\"%d\" %s>"
                      "<rect width=\"100%%\" height=\"100%%\" fill=\"#ffffff\"/>"
                      "<text x=\"16\" y=\"26\" font-size=\"17\" font-weight=\"600\" fill=\"%s\">%s</text>",
                      w, h, w, h, kFont, kInk,
                      cagr ? "Robustness: yearly return (CAGR) for other settings"
                           : "Robustness: worst drawdown for other settings");
  s += fmt("<text x=\"%d\" y=\"56\" font-size=\"12\" fill=\"#5d6470\">Stop distance (x ATR)</text>", l);
  for (size_t j = 0; j < g.atr_mults.size(); ++j)
    s += fmt("<text x=\"%d\" y=\"%d\" font-size=\"13\" fill=\"%s\" text-anchor=\"middle\">%.1f</text>",
             l + cw * static_cast<int>(j) + cw / 2, t - 6, kInk, g.atr_mults[j]);
  for (size_t i = 0; i < g.breakouts.size(); ++i) {
    int y = t + ch * static_cast<int>(i);
    s += fmt("<text x=\"%d\" y=\"%d\" font-size=\"13\" fill=\"%s\" text-anchor=\"end\">%d-day breakout</text>", l - 10,
             y + ch / 2 + 5, kInk, g.breakouts[i]);
    for (size_t j = 0; j < g.atr_mults.size(); ++j) {
      const Metrics& m = g.cells[i * g.atr_mults.size() + j].m;
      double v = cagr ? m.cagr : m.max_drawdown;
      // green = good, red = bad; scale: CAGR +-20%, drawdown 0..-50%
      double score = cagr ? std::clamp(v / 0.20, -1.0, 1.0) : std::clamp(1 + v / 0.25, -1.0, 1.0);
      int rr = score < 0 ? 214 : static_cast<int>(214 - score * (214 - 31));
      int gg = score < 0 ? static_cast<int>(240 + score * (240 - 52)) : static_cast<int>(240 - score * (240 - 157));
      int bb = score < 0 ? static_cast<int>(235 + score * (235 - 63)) : static_cast<int>(235 - score * (235 - 85));
      int x = l + cw * static_cast<int>(j);
      s += fmt("<rect x=\"%d\" y=\"%d\" width=\"%d\" height=\"%d\" fill=\"rgb(%d,%d,%d)\" stroke=\"#ffffff\" stroke-width=\"2\"/>",
               x, y, cw, ch, rr, gg, bb);
      s += fmt("<text x=\"%d\" y=\"%d\" font-size=\"14\" font-weight=\"600\" fill=\"%s\" text-anchor=\"middle\">%s</text>",
               x + cw / 2, y + ch / 2 + 5, std::fabs(score) > 0.6 ? "#ffffff" : kInk, pct(v, 1).c_str());
    }
  }
  return s + "</svg>";
}

static std::string metric_rows(const BacktestResult& r) {
  struct Row {
    const char* name;
    std::string a, b, c;
  };
  const Metrics &s = r.m, &i = r.m_index, &e = r.m_etf;
  auto P = [](double v) { return pct(v, 1); };
  auto F = [](double v) { return fmt("%.2f", v); };
  std::vector<Row> rows = {
      {"Total return", P(s.total_return), P(i.total_return), P(e.total_return)},
      {"Yearly return (CAGR)", P(s.cagr), P(i.cagr), P(e.cagr)},
      {"Worst drawdown", P(s.max_drawdown), P(i.max_drawdown), P(e.max_drawdown)},
      {"Volatility (yearly)", P(s.volatility).substr(1), P(i.volatility).substr(1), P(e.volatility).substr(1)},
      {"Sharpe ratio (no risk-free rate)", F(s.sharpe), F(i.sharpe), F(e.sharpe)},
      {"Time in the market", P(s.exposure).substr(1), "100%", "100%"},
      {"Trades", std::to_string(s.trades), "", "1"},
      {"Winning trades", P(s.win_rate).substr(1), "", ""},
      {"Average win / average loss", fmt("%.2f", s.avg_loss > 0 ? s.avg_win / s.avg_loss : 0), "", ""},
      {"Profit factor", F(s.profit_factor), "", ""},
      {"Average result per trade", fmt("%+.2fR", s.expectancy_r), "", ""},
      {"Average holding (trading days)", fmt("%.1f", s.avg_days), "", ""},
      {"Fees and tax paid", vnd(s.costs_paid) + " VND", "none (index)", ""},
  };
  std::string h;
  for (const auto& row : rows)
    h += fmt("<tr><td>%s</td><td><b>%s</b></td><td>%s</td><td>%s</td></tr>\n", row.name, row.a.c_str(),
             row.b.c_str(), row.c.c_str());
  return h;
}

void write_report(const BacktestResult& r, const Grid& grid, const Config& cfg, const std::string& html_path,
                  const std::string& svg_dir) {
  auto years = yearly_returns(r);
  std::string eq = svg_equity(r), dd = svg_drawdown(r), yr = svg_yearly(years), rh = svg_r_histogram(r.trades);
  std::string g1 = grid.cells.empty() ? "" : svg_grid(grid, true);
  std::string g2 = grid.cells.empty() ? "" : svg_grid(grid, false);

  if (!svg_dir.empty()) {
    fs::create_directories(svg_dir);
    auto put = [&](const std::string& name, const std::string& body) {
      if (body.empty()) return;
      std::ofstream(svg_dir + "/" + name) << body;
    };
    put("equity.svg", eq);
    put("drawdown.svg", dd);
    put("yearly.svg", yr);
    put("r_multiples.svg", rh);
    put("grid_cagr.svg", g1);
    put("grid_drawdown.svg", g2);
  }

  std::string trades;
  size_t from = r.trades.size() > 30 ? r.trades.size() - 30 : 0;
  for (size_t k = r.trades.size(); k-- > from;) {
    const Trade& t = r.trades[k];
    trades += fmt("<tr><td>%s</td><td>%s</td><td>%s</td><td>%s</td><td>%s</td><td>%s</td>"
                  "<td class=\"%s\">%s</td><td>%+.2f</td><td>%s</td></tr>\n",
                  t.symbol.c_str(), t.entry_date.c_str(), t.exit_date.c_str(), vnd(t.qty).c_str(),
                  vnd(t.entry).c_str(), vnd(t.exit).c_str(), t.pnl >= 0 ? "up" : "down", vnd(t.pnl).c_str(), t.r,
                  html_escape(t.reason).c_str());
  }

  std::ostringstream h;
  h << "<!DOCTYPE html><html lang=\"en\"><head><meta charset=\"utf-8\">"
       "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\"><title>VN trade desk backtest</title>"
       "<style>body{margin:0;background:#fff;color:#1b1d22;font:16px/1.55 Inter,Segoe UI,Helvetica,Arial,sans-serif}"
       "main{max-width:960px;margin:0 auto;padding:32px 16px}h1{font-size:34px;line-height:1.1;margin:0 0 8px}"
       "h2{font-size:22px;margin:36px 0 10px}p{max-width:72ch}.mut{color:#5d6470}svg{max-width:100%;height:auto;display:block;margin:12px 0}"
       ".scroll{overflow-x:auto}table{border-collapse:collapse;width:100%;font-size:14px}"
       "td,th{padding:7px 10px;border-bottom:1px solid #e6e8ec;text-align:left;white-space:nowrap}"
       "th{color:#5d6470;font-weight:600}.up{color:#1f9d55}.down{color:#d4343f}"
       ".kpi{display:grid;grid-template-columns:repeat(auto-fit,minmax(170px,1fr));gap:12px;margin:20px 0}"
       ".kpi div{border:1px solid #e6e8ec;border-radius:8px;padding:12px}.kpi b{display:block;font-size:24px}</style></head><body><main>";
  h << "<h1>Trend-breakout on " << cfg.watchlist.size() << " liquid HOSE stocks, " << r.dates.front() << " to "
    << r.dates.back() << "</h1>";
  h << "<p class=\"mut\">Starting capital " << vnd(cfg.capital) << " VND, " << fmt("%.1f", cfg.risk_pct)
    << "% risk per trade, at most " << cfg.max_positions << " positions. Buy fee " << pct(cfg.costs.buy_fee, 2).substr(1)
    << ", sell fee " << pct(cfg.costs.sell_fee, 2).substr(1) << ", sales tax " << pct(cfg.costs.sell_tax, 2).substr(1)
    << ". Orders fill at the next open in 100-share lots inside the daily price band; shares can only be sold from "
       "the afternoon of T+2.</p>";
  h << "<div class=\"kpi\"><div>Yearly return<b>" << pct(r.m.cagr) << "</b><span class=\"mut\">VN-Index "
    << pct(r.m_index.cagr) << "</span></div><div>Worst drawdown<b>" << pct(r.m.max_drawdown)
    << "</b><span class=\"mut\">VN-Index " << pct(r.m_index.max_drawdown) << "</span></div><div>Trades<b>"
    << r.m.trades << "</b><span class=\"mut\">" << pct(r.m.win_rate).substr(1) << " winners</span></div><div>Fees and tax<b>"
    << fmt("%.1fM", r.m.costs_paid / 1e6) << "</b><span class=\"mut\">VND paid</span></div></div>";
  h << eq << dd;
  h << "<h2>Strategy against simply holding the market</h2><div class=\"scroll\"><table><tr><th></th><th>Strategy</th>"
       "<th>VN-Index</th><th>E1VFVN30 ETF</th></tr>"
    << metric_rows(r) << "</table></div>";
  h << "<p class=\"mut\">The VN-Index cannot be bought directly and pays no fees, so it flatters the benchmark. "
       "The E1VFVN30 ETF is what a passive investor could really have bought.</p>";
  h << yr << rh;
  h << "<h2>What Vietnamese market rules cost this strategy</h2><div class=\"scroll\"><table>"
    << "<tr><td>Stops hit while shares were still unsettled (T+2), so the loss ran on</td><td><b>"
    << r.t2_blocked_stops << "</b></td></tr><tr><td>Buy orders lost because the stock opened locked at the ceiling</td><td><b>"
    << r.limit_up_unfilled << "</b></td></tr><tr><td>Sells delayed because the stock was locked at the floor</td><td><b>"
    << r.limit_down_stuck << "</b></td></tr></table></div>";
  if (!g1.empty())
    h << "<h2>Is the result luck? Nearby settings</h2><p>The default (20-day breakout, 2x ATR stop) was picked before "
         "testing. If only that one cell worked, the result would be curve-fitting.</p>"
      << g1 << g2;
  h << "<h2>Last 30 trades</h2><div class=\"scroll\"><table><tr><th>Stock</th><th>Bought</th><th>Sold</th><th>Shares</th>"
       "<th>Entry</th><th>Exit</th><th>P&amp;L (VND)</th><th>R</th><th>Why sold</th></tr>"
    << trades << "</table></div>";
  h << "<h2>Limitations</h2><ul>"
       "<li>Survivorship bias: the watchlist is today's large caps. Stocks that collapsed or were delisted since 2016 are "
       "missing, which makes any long-only test look better.</li>"
       "<li>Prices are adjusted for dividends and splits, so historical tick sizes and price bands are approximate.</li>"
       "<li>Fills assume you get the open price; in thin or panicky sessions you may not.</li>"
       "<li>Vietnamese public holidays come from the index calendar; the live bot only skips weekends when counting T+2.</li>"
       "<li>Past results do not predict future returns. This is a research tool, not investment advice.</li></ul>";
  h << "<p class=\"mut\">Generated by vn-trade-desk on " << today_vn() << ".</p></main></body></html>";

  if (fs::path(html_path).has_parent_path()) fs::create_directories(fs::path(html_path).parent_path());
  std::ofstream(html_path) << h.str();
}

std::string text_summary(const BacktestResult& r) {
  const Metrics &s = r.m, &i = r.m_index, &e = r.m_etf;
  std::string t;
  t += fmt("<b>Backtest %s → %s</b>\n", r.dates.front().c_str(), r.dates.back().c_str());
  t += "<pre>";
  t += fmt("%-14s %9s %9s %9s\n", "", "Strategy", "VNINDEX", "ETF");
  t += fmt("%-14s %9s %9s %9s\n", "CAGR", pct(s.cagr).c_str(), pct(i.cagr).c_str(), pct(e.cagr).c_str());
  t += fmt("%-14s %9s %9s %9s\n", "Max drawdown", pct(s.max_drawdown).c_str(), pct(i.max_drawdown).c_str(),
           pct(e.max_drawdown).c_str());
  t += fmt("%-14s %9.2f %9.2f %9.2f\n", "Sharpe", s.sharpe, i.sharpe, e.sharpe);
  t += "</pre>";
  t += fmt("%d trades, %s winners, profit factor %.2f, %+.2fR per trade.\n", s.trades, pct(s.win_rate).substr(1).c_str(),
           s.profit_factor, s.expectancy_r);
  t += fmt("Fees and tax paid: %s VND. T+2 blocked %d stops.", vnd(s.costs_paid).c_str(), r.t2_blocked_stops);
  return t;
}

}  // namespace vtd
