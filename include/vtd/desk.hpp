#pragma once
// The trade desk: turns chat commands into answers. Telegram and the local CLI both
// call Desk::handle, so everything can be tested without a bot token.
#include <map>
#include <string>
#include <vector>

#include "vtd/backtest.hpp"
#include "vtd/config.hpp"
#include "vtd/journal.hpp"
#include "vtd/market.hpp"

namespace vtd {

struct Universe {
  std::vector<Instrument> stocks;
  Series calendar;  // benchmark index
  Series etf;
};

Universe load_universe(const Config& cfg, bool refresh);

// Runs the full backtest plus the robustness grid and writes the HTML report and SVGs.
BacktestResult backtest_and_report(const Config& cfg, const Universe& u, const std::string& html_path,
                                   const std::string& svg_dir, bool with_grid);

double parse_price(const std::string& s);  // "47.5" and "47,500" both mean 47,500 VND

struct Alert {
  std::string symbol;
  char op = '>';
  double price = 0;
};

class Desk {
 public:
  Desk(Config cfg, std::string journal_path, std::string alerts_path);

  struct Reply {
    std::string html;      // Telegram HTML
    std::string document;  // optional file to attach
  };

  Reply handle(const std::string& text);
  std::vector<std::string> check_alerts();  // messages for alerts that fired
  std::string daily_report();

 private:
  const Series& series(const std::string& symbol, bool fresh = false);
  Exchange exchange_of(const std::string& symbol) const;
  Book book() const;
  double equity(const Book& b);

  Reply help() const;
  Reply quote(const std::vector<std::string>& a);
  Reply size(const std::vector<std::string>& a);
  Reply scan();
  Reply trade(const std::vector<std::string>& a, bool buy);
  Reply positions();
  Reply risk();
  Reply alert(const std::vector<std::string>& a);
  Reply backtest();

  std::vector<Alert> load_alerts() const;
  void save_alerts(const std::vector<Alert>& v) const;

  Config cfg_;
  Journal journal_;
  std::string alerts_path_;
  struct Cached {
    std::string day;
    Series s;
  };
  std::map<std::string, Cached> cache_;
};

}  // namespace vtd
