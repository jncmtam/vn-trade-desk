#include "vtd/telegram.hpp"

#include <csignal>
#include <ctime>
#include <iostream>
#include <thread>

#include "vtd/http.hpp"
#include "vtd/json.hpp"
#include "vtd/util.hpp"

namespace vtd {

static volatile std::sig_atomic_t g_stop = 0;
static void on_signal(int) { g_stop = 1; }

Telegram::Telegram(std::string token) : base_("https://api.telegram.org/bot" + std::move(token) + "/") {}

std::vector<Message> Telegram::poll(int64_t offset, int timeout_s) {
  std::vector<Message> out;
  auto r = http::post_form(base_ + "getUpdates",
                           {{"offset", std::to_string(offset)}, {"timeout", std::to_string(timeout_s)},
                            {"allowed_updates", "[\"message\"]"}},
                           timeout_s + 10);
  if (!r.ok()) {
    std::cerr << "getUpdates failed: " << (r.error.empty() ? "HTTP " + std::to_string(r.status) : r.error) << "\n";
    std::this_thread::sleep_for(std::chrono::seconds(5));  // back off instead of spinning
    return out;
  }
  auto j = json::parse(r.body);
  for (const auto& u : j["result"].arr()) {
    Message m;
    m.update_id = u["update_id"].i64();
    m.chat_id = u["message"]["chat"]["id"].i64();
    m.text = u["message"]["text"].str();
    out.push_back(m);
  }
  return out;
}

bool Telegram::send(int64_t chat_id, const std::string& html) {
  std::string body = html;
  if (body.size() > 4000) body = body.substr(0, 3990) + "\n…";  // Telegram limit is 4096
  auto r = http::post_form(base_ + "sendMessage", {{"chat_id", std::to_string(chat_id)},
                                                   {"text", body},
                                                   {"parse_mode", "HTML"},
                                                   {"disable_web_page_preview", "true"}});
  if (!r.ok()) std::cerr << "sendMessage failed: " << r.status << " " << r.body << "\n";
  return r.ok();
}

bool Telegram::send_document(int64_t chat_id, const std::string& path, const std::string& caption) {
  auto r = http::post_multipart(base_ + "sendDocument",
                                {{"chat_id", std::to_string(chat_id)}, {"caption", caption}}, "document", path);
  if (!r.ok()) std::cerr << "sendDocument failed: " << r.status << " " << r.body << "\n";
  return r.ok();
}

int run_bot(Desk& desk, const std::string& token, int64_t allowed_chat) {
  std::signal(SIGINT, on_signal);
  std::signal(SIGTERM, on_signal);
  Telegram tg(token);
  int64_t offset = 0;
  std::time_t last_alert_check = 0;
  std::string last_report_day;
  std::cerr << "vn-trade-desk bot running" << (allowed_chat ? "" : " (no allowed chat set: replying with chat ids only)")
            << "\n";

  while (!g_stop) {
    for (const auto& m : tg.poll(offset, 25)) {
      offset = m.update_id + 1;
      if (m.text.empty()) continue;
      if (allowed_chat == 0) {
        tg.send(m.chat_id, fmt("Your chat id is <code>%lld</code>. Set TELEGRAM_ALLOWED_CHAT_ID to it and restart.",
                               static_cast<long long>(m.chat_id)));
        continue;
      }
      if (m.chat_id != allowed_chat) {
        std::cerr << "ignored message from chat " << m.chat_id << "\n";
        continue;
      }
      std::cerr << "> " << m.text << "\n";
      auto reply = desk.handle(m.text);
      tg.send(m.chat_id, reply.html);
      if (!reply.document.empty()) tg.send_document(m.chat_id, reply.document, "Full backtest report");
    }
    if (allowed_chat == 0) continue;

    int hour, minute, wday;
    now_vn(hour, minute, wday);
    bool weekday = wday >= 1 && wday <= 5;
    int hm = hour * 100 + minute;
    std::time_t now = std::time(nullptr);
    try {
      // HOSE trades 9:00-11:30 and 13:00-14:45 (ATC); check alerts every 5 minutes.
      if (weekday && hm >= 900 && hm <= 1500 && now - last_alert_check >= 300) {
        last_alert_check = now;
        for (const auto& msg : desk.check_alerts()) tg.send(allowed_chat, msg);
      }
      std::string today = today_vn();
      if (weekday && hm >= 1510 && last_report_day != today) {
        last_report_day = today;
        tg.send(allowed_chat, desk.daily_report());
      }
    } catch (const std::exception& e) {
      std::cerr << "scheduled task failed: " << e.what() << "\n";
    }
  }
  std::cerr << "stopped\n";
  return 0;
}

}  // namespace vtd
