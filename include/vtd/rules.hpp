#pragma once
// Vietnamese stock market rules that change how much money a trade really makes.
#include <string>

namespace vtd {

enum class Exchange { HOSE, HNX, UPCOM };

Exchange parse_exchange(const std::string& s);
const char* exchange_name(Exchange ex);

struct Costs {
  double buy_fee = 0.0015;   // broker fee on buys (online brokers: about 0.1%-0.35%)
  double sell_fee = 0.0015;  // broker fee on sells
  double sell_tax = 0.001;   // 0.1% personal income tax on every sale, profit or loss
};

constexpr long kLot = 100;       // HOSE/HNX board lot
constexpr int kSettleDays = 2;   // bought on T, shares arrive in the afternoon of T+2

double daily_band(Exchange ex);                  // HOSE 7%, HNX 10%, UPCoM 15%
double tick_size(Exchange ex, double price);     // HOSE: 10 / 50 / 100 VND by price
double round_down_tick(Exchange ex, double price);
double round_up_tick(Exchange ex, double price);
double ceiling_price(Exchange ex, double reference);  // highest allowed price today
double floor_price(Exchange ex, double reference);    // lowest allowed price today
bool on_tick(Exchange ex, double price);
long round_lot(double shares);                        // round down to whole lots

double buy_cash(double price, long qty, const Costs& c);   // cash paid, fee included
double sell_cash(double price, long qty, const Costs& c);  // cash received, fee and tax taken
double round_trip_cost(const Costs& c);                    // fraction lost on buy + sell

}  // namespace vtd
