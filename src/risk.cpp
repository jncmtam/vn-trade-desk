#include "vtd/risk.hpp"

#include <algorithm>
#include <cmath>
#include <set>

namespace vtd {

double return_correlation(const Series& a, const Series& b, int days) {
  auto ia = a.index();
  std::vector<double> ra, rb;
  for (int j = static_cast<int>(b.bars.size()) - 1; j > 0 && static_cast<int>(ra.size()) < days; --j) {
    auto f = ia.find(b.bars[j].date);
    auto g = ia.find(b.bars[j - 1].date);
    if (f == ia.end() || g == ia.end()) continue;
    ra.push_back(a.bars[f->second].c / a.bars[g->second].c - 1);
    rb.push_back(b.bars[j].c / b.bars[j - 1].c - 1);
  }
  size_t n = ra.size();
  if (n < 10) return std::nan("");
  double ma = 0, mb = 0;
  for (size_t i = 0; i < n; ++i) ma += ra[i], mb += rb[i];
  ma /= n, mb /= n;
  double cov = 0, va = 0, vb = 0;
  for (size_t i = 0; i < n; ++i) {
    cov += (ra[i] - ma) * (rb[i] - mb);
    va += (ra[i] - ma) * (ra[i] - ma);
    vb += (rb[i] - mb) * (rb[i] - mb);
  }
  return (va > 0 && vb > 0) ? cov / std::sqrt(va * vb) : std::nan("");
}

double historical_var95(const std::map<std::string, double>& value, const std::map<std::string, const Series*>& series,
                        int days) {
  if (value.empty()) return 0;
  // Dates on which every held stock traded.
  std::set<std::string> common;
  bool first = true;
  for (const auto& [sym, v] : value) {
    auto it = series.find(sym);
    if (it == series.end() || !it->second) return 0;
    std::set<std::string> ds;
    for (const auto& b : it->second->bars) ds.insert(b.date);
    if (first) {
      common = ds;
      first = false;
    } else {
      std::set<std::string> keep;
      std::set_intersection(common.begin(), common.end(), ds.begin(), ds.end(), std::inserter(keep, keep.end()));
      common.swap(keep);
    }
  }
  std::vector<std::string> dates(common.begin(), common.end());
  if (dates.size() < 30) return 0;
  size_t from = dates.size() > static_cast<size_t>(days) + 1 ? dates.size() - days - 1 : 0;
  std::map<std::string, std::unordered_map<std::string, int>> idx;
  for (const auto& kv : value) idx[kv.first] = series.at(kv.first)->index();
  std::vector<double> pnl;
  for (size_t d = from + 1; d < dates.size(); ++d) {
    double day = 0;
    for (const auto& [sym, v] : value) {
      const Series* s = series.at(sym);
      auto& ix = idx[sym];
      double c1 = s->bars[ix[dates[d]]].c, c0 = s->bars[ix[dates[d - 1]]].c;
      day += v * (c1 / c0 - 1);
    }
    pnl.push_back(day);
  }
  std::sort(pnl.begin(), pnl.end());
  size_t k = static_cast<size_t>(std::floor(0.05 * pnl.size()));
  return -pnl[k];
}

}  // namespace vtd
