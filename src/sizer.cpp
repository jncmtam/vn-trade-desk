#include "vtd/sizer.hpp"

#include <algorithm>

namespace vtd {

SizeResult size_position(const SizeInput& in) {
  SizeResult r;
  if (in.entry <= 0) {
    r.error = "entry price must be positive";
    return r;
  }
  if (in.stop <= 0 || in.stop >= in.entry) {
    r.error = "stop must be below the entry price";
    return r;
  }
  r.risk_per_share = (in.entry - in.stop) + in.entry * in.costs.buy_fee +
                     in.stop * (in.costs.sell_fee + in.costs.sell_tax);
  long by_risk = round_lot(in.equity * in.risk_pct / 100.0 / r.risk_per_share);
  long by_cap = round_lot(in.equity * in.max_position_pct / 100.0 / in.entry);
  long by_cash = round_lot(in.cash / (in.entry * (1.0 + in.costs.buy_fee)));
  r.qty = std::min({by_risk, by_cap, by_cash});
  r.limited_by = r.qty == by_risk ? "risk" : r.qty == by_cap ? "position cap" : "cash";
  r.value = in.entry * static_cast<double>(r.qty);
  r.position_pct = in.equity > 0 ? r.value / in.equity : 0;
  r.max_loss = r.risk_per_share * static_cast<double>(r.qty);
  r.max_loss_pct = in.equity > 0 ? r.max_loss / in.equity : 0;
  if (r.qty < kLot) r.error = "not enough equity or cash for one lot (100 shares)";
  return r;
}

}  // namespace vtd
