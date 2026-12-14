#include "vtd/journal.hpp"

#include <filesystem>
#include <fstream>
#include <stdexcept>

#include "vtd/util.hpp"

namespace fs = std::filesystem;

namespace vtd {

static const char* kHeader = "date,side,symbol,qty,price,fee,tax,stop,mode,note";

long Holding::settled(const std::string& today) const {
  long n = 0;
  for (const auto& [date, q] : lots)
    if (trading_days_between(date, today) >= kSettleDays) n += q;
  return n;
}

Journal::Journal(std::string path) : path_(std::move(path)) {
  std::ifstream in(path_);
  if (!in) return;  // no journal yet
  std::string line;
  std::getline(in, line);
  while (std::getline(in, line)) {
    if (trim(line).empty()) continue;
    auto f = split(line, ',');
    if (f.size() < 9) throw std::runtime_error("bad journal line: " + line);
    Fill x;
    x.date = f[0];
    x.side = f[1];
    x.symbol = f[2];
    x.qty = std::stol(f[3]);
    x.price = std::stod(f[4]);
    x.fee = std::stod(f[5]);
    x.tax = std::stod(f[6]);
    x.stop = std::stod(f[7]);
    x.mode = f[8];
    for (size_t k = 9; k < f.size(); ++k) x.note += (k > 9 ? "," : "") + f[k];
    fills_.push_back(x);
  }
}

void Journal::add(const Fill& f) {
  bool fresh = !fs::exists(path_);
  if (fresh && fs::path(path_).has_parent_path()) fs::create_directories(fs::path(path_).parent_path());
  std::ofstream out(path_, std::ios::app);
  if (!out) throw std::runtime_error("cannot write journal " + path_);
  if (fresh) out << kHeader << '\n';
  out << f.date << ',' << f.side << ',' << f.symbol << ',' << f.qty << ','
      << fmt("%.0f,%.0f,%.0f,%.0f", f.price, f.fee, f.tax, f.stop) << ',' << f.mode << ',' << f.note << '\n';
  fills_.push_back(f);
}

Book build_book(const std::vector<Fill>& fills, double starting_cash) {
  Book b;
  b.cash = starting_cash;
  for (const auto& f : fills) {
    Holding& h = b.holdings[f.symbol];
    h.symbol = f.symbol;
    double gross = f.price * f.qty;
    b.fees += f.fee;
    b.taxes += f.tax;
    if (f.side == "BUY") {
      double cost = gross + f.fee;
      h.avg_cost = (h.avg_cost * h.qty + cost) / (h.qty + f.qty);
      h.qty += f.qty;
      if (f.stop > 0) h.stop = f.stop;
      h.lots.push_back({f.date, f.qty});
      b.cash -= cost;
    } else {
      double proceeds = gross - f.fee - f.tax;
      double pnl = proceeds - h.avg_cost * f.qty;
      b.realized += pnl;
      b.cash += proceeds;
      ++b.closed_trades;
      if (pnl > 0) ++b.winning_trades;
      h.qty -= f.qty;
      long left = f.qty;  // settled shares leave first (oldest lots)
      for (auto& lot : h.lots) {
        long take = std::min(left, lot.second);
        lot.second -= take;
        left -= take;
      }
      std::erase_if(h.lots, [](const auto& lot) { return lot.second == 0; });
      if (h.qty == 0) h.avg_cost = 0, h.stop = 0;
    }
  }
  std::erase_if(b.holdings, [](const auto& kv) { return kv.second.qty == 0; });
  return b;
}

}  // namespace vtd
