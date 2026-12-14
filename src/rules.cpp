#include "vtd/rules.hpp"

#include <cmath>
#include <stdexcept>

#include "vtd/util.hpp"

namespace vtd {

Exchange parse_exchange(const std::string& s) {
  std::string u = upper(trim(s));
  if (u == "HOSE" || u == "HSX") return Exchange::HOSE;
  if (u == "HNX") return Exchange::HNX;
  if (u == "UPCOM") return Exchange::UPCOM;
  throw std::runtime_error("unknown exchange: " + s);
}

const char* exchange_name(Exchange ex) {
  switch (ex) {
    case Exchange::HOSE: return "HOSE";
    case Exchange::HNX: return "HNX";
    case Exchange::UPCOM: return "UPCoM";
  }
  return "?";
}

double daily_band(Exchange ex) {
  switch (ex) {
    case Exchange::HOSE: return 0.07;
    case Exchange::HNX: return 0.10;
    case Exchange::UPCOM: return 0.15;
  }
  return 0.07;
}

double tick_size(Exchange ex, double price) {
  if (ex != Exchange::HOSE) return 100;
  if (price < 10000) return 10;
  if (price < 50000) return 50;
  return 100;
}

// Prices are whole VND; small epsilon absorbs floating-point noise.
double round_down_tick(Exchange ex, double price) {
  double t = tick_size(ex, price);
  double r = std::floor(price / t + 1e-9) * t;
  // Crossing a tick boundary downwards can change the tick size (e.g. 50,020 -> 50,000).
  double t2 = tick_size(ex, r);
  if (t2 != t) r = std::floor(price / t2 + 1e-9) * t2;
  return r;
}

double round_up_tick(Exchange ex, double price) {
  double t = tick_size(ex, price);
  double r = std::ceil(price / t - 1e-9) * t;
  double t2 = tick_size(ex, r);
  if (t2 != t) r = std::ceil(price / t2 - 1e-9) * t2;
  return r;
}

double ceiling_price(Exchange ex, double reference) {
  return round_down_tick(ex, reference * (1.0 + daily_band(ex)));
}

double floor_price(Exchange ex, double reference) {
  return round_up_tick(ex, reference * (1.0 - daily_band(ex)));
}

bool on_tick(Exchange ex, double price) {
  double t = tick_size(ex, price);
  double q = price / t;
  return std::fabs(q - std::round(q)) < 1e-6;
}

long round_lot(double shares) {
  if (shares <= 0 || !std::isfinite(shares)) return 0;
  return static_cast<long>(std::floor(shares / kLot + 1e-9)) * kLot;
}

double buy_cash(double price, long qty, const Costs& c) {
  return price * static_cast<double>(qty) * (1.0 + c.buy_fee);
}

double sell_cash(double price, long qty, const Costs& c) {
  return price * static_cast<double>(qty) * (1.0 - c.sell_fee - c.sell_tax);
}

double round_trip_cost(const Costs& c) { return c.buy_fee + c.sell_fee + c.sell_tax; }

}  // namespace vtd
