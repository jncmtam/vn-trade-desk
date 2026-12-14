#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace vtd {

// ---- strings ----
std::vector<std::string> split(const std::string& s, char delim);
std::vector<std::string> split_ws(const std::string& s);
std::string trim(const std::string& s);
std::string upper(std::string s);
std::string lower(std::string s);
bool starts_with(const std::string& s, const std::string& prefix);
std::string fmt(const char* f, ...) __attribute__((format(printf, 1, 2)));
std::string vnd(double v);                 // 47500 -> "47,500"
std::string pct(double frac, int dp = 1);  // 0.123 -> "+12.3%"
std::string html_escape(const std::string& s);

// ---- dates, always Vietnam time (UTC+7), "YYYY-MM-DD" ----
std::string date_from_epoch(int64_t t);
int64_t epoch_from_date(const std::string& d);  // 00:00 Vietnam time
std::string today_vn();
int weekday(const std::string& d);  // 0 = Sunday
// Weekends are skipped; Vietnamese public holidays (Tet etc.) are not known here.
std::string add_trading_days(const std::string& d, int n);
int trading_days_between(const std::string& from, const std::string& to);
void now_vn(int& hour, int& minute, int& wday);

}  // namespace vtd
