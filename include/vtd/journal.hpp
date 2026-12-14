#pragma once
// Trade journal: every buy and sell you log, paper or real, with fees and tax.
// Holdings use average cost (how Vietnamese brokers report it) and track which shares
// have settled (T+2) and can be sold.
#include <map>
#include <string>
#include <vector>

#include "vtd/rules.hpp"

namespace vtd {

struct Fill {
  std::string date, side, symbol;  // side: BUY or SELL
  long qty = 0;
  double price = 0, fee = 0, tax = 0, stop = 0;
  std::string mode = "paper";  // paper or real
  std::string note;
};

struct Holding {
  std::string symbol;
  long qty = 0;
  double avg_cost = 0;  // per share, buy fee included
  double stop = 0;
  std::vector<std::pair<std::string, long>> lots;  // buy date, shares still held (oldest first)
  long settled(const std::string& today) const;
};

struct Book {
  std::map<std::string, Holding> holdings;
  double cash = 0, realized = 0, fees = 0, taxes = 0;
  int closed_trades = 0, winning_trades = 0;
};

class Journal {
 public:
  explicit Journal(std::string path);
  const std::vector<Fill>& fills() const { return fills_; }
  void add(const Fill& f);  // appends and saves
 private:
  std::string path_;
  std::vector<Fill> fills_;
};

Book build_book(const std::vector<Fill>& fills, double starting_cash);

}  // namespace vtd
