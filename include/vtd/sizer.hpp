#pragma once
// Position sizing: how many shares to buy so a stop-out loses at most risk_pct of equity,
// counting fees and the sales tax. Used by /size and by the backtest.
#include <string>

#include "vtd/rules.hpp"

namespace vtd {

struct SizeInput {
  double equity = 0;
  double cash = 0;
  double risk_pct = 1.0;
  double max_position_pct = 25;
  double entry = 0;
  double stop = 0;
  Exchange ex = Exchange::HOSE;
  Costs costs;
};

struct SizeResult {
  long qty = 0;
  double value = 0;           // qty * entry
  double position_pct = 0;    // of equity
  double risk_per_share = 0;  // entry - stop plus costs on both sides
  double max_loss = 0;        // VND lost if the stop fills
  double max_loss_pct = 0;    // of equity
  std::string limited_by;     // "risk", "position cap" or "cash"
  std::string error;
};

SizeResult size_position(const SizeInput& in);

}  // namespace vtd
