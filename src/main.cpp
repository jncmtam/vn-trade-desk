#include <cstdlib>
#include <iostream>
#include <string>

#include "vtd/desk.hpp"
#include "vtd/http.hpp"
#include "vtd/report.hpp"
#include "vtd/telegram.hpp"
#include "vtd/util.hpp"

using namespace vtd;

static int usage() {
  std::cerr << "usage:\n"
               "  vtd fetch                       download daily prices for the watchlist\n"
               "  vtd backtest [--grid] [--out reports/backtest.html] [--svg docs]\n"
               "  vtd cli \"/size FPT 1%\"          run one bot command locally\n"
               "  vtd bot                         run the Telegram bot\n"
               "env: VTD_CONFIG (default config/desk.conf), VTD_JOURNAL (data/journal.csv),\n"
               "     TELEGRAM_BOT_TOKEN, TELEGRAM_ALLOWED_CHAT_ID\n";
  return 2;
}

static std::string env(const char* k, const std::string& fallback) {
  const char* v = std::getenv(k);
  return v && *v ? v : fallback;
}

int main(int argc, char** argv) {
  if (argc < 2) return usage();
  std::string cmd = argv[1];
  http::global_init();
  try {
    Config cfg = load_config(env("VTD_CONFIG", "config/desk.conf"));
    std::string journal = env("VTD_JOURNAL", cfg.data_dir + "/journal.csv");
    std::string alerts = env("VTD_ALERTS", cfg.data_dir + "/alerts.csv");

    if (cmd == "fetch") {
      Universe u = load_universe(cfg, true);
      std::cout << "fetched " << u.stocks.size() << " stocks + " << cfg.benchmark << " + " << cfg.etf << ", last day "
                << u.calendar.last().date << "\n";
      return 0;
    }
    if (cmd == "backtest") {
      bool grid = false;
      std::string out = "reports/backtest.html", svg;
      for (int i = 2; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--grid") grid = true;
        else if (a == "--out" && i + 1 < argc) out = argv[++i];
        else if (a == "--svg" && i + 1 < argc) svg = argv[++i];
        else if (a == "--from" && i + 1 < argc) cfg.backtest_from = argv[++i];
        else return usage();
      }
      Universe u = load_universe(cfg, false);
      BacktestResult r = backtest_and_report(cfg, u, out, svg, grid);
      std::string s = text_summary(r);
      for (const char* tag : {"<b>", "</b>", "<pre>", "</pre>"})
        for (size_t p; (p = s.find(tag)) != std::string::npos;) s.erase(p, std::char_traits<char>::length(tag));
      std::cout << s << "\nreport: " << out << "\n";
      return 0;
    }
    if (cmd == "cli") {
      if (argc < 3) return usage();
      Desk desk(cfg, journal, alerts);
      auto reply = desk.handle(argv[2]);
      std::cout << reply.html << "\n";
      if (!reply.document.empty()) std::cout << "[document: " << reply.document << "]\n";
      return 0;
    }
    if (cmd == "bot") {
      std::string token = env("TELEGRAM_BOT_TOKEN", "");
      if (token.empty()) {
        std::cerr << "TELEGRAM_BOT_TOKEN is not set. Create a bot with @BotFather first.\n";
        return 1;
      }
      long long chat = std::stoll(env("TELEGRAM_ALLOWED_CHAT_ID", "0"));
      Desk desk(cfg, journal, alerts);
      return run_bot(desk, token, chat);
    }
    return usage();
  } catch (const std::exception& e) {
    std::cerr << "error: " << e.what() << "\n";
    return 1;
  }
}
