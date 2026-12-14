#pragma once
#include <map>
#include <string>
#include <vector>

#include "vtd/market.hpp"

namespace vtd {

// Pearson correlation of daily returns over the last `days` dates both series traded.
double return_correlation(const Series& a, const Series& b, int days = 60);

// One-day historical Value at Risk (95%) of a set of positions, in VND:
// the 5th-worst daily P&L over the last `days` trading days if today's
// positions had been held then. Returned as a positive loss.
double historical_var95(const std::map<std::string, double>& value_by_symbol,
                        const std::map<std::string, const Series*>& series, int days = 250);

}  // namespace vtd
