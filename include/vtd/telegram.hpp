#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "vtd/desk.hpp"

namespace vtd {

struct Message {
  int64_t update_id = 0;
  int64_t chat_id = 0;
  std::string text;
};

class Telegram {
 public:
  explicit Telegram(std::string token);
  std::vector<Message> poll(int64_t offset, int timeout_s);  // long polling
  bool send(int64_t chat_id, const std::string& html);
  bool send_document(int64_t chat_id, const std::string& path, const std::string& caption);

 private:
  std::string base_;
};

// Runs until SIGINT/SIGTERM. Only answers allowed_chat; when it is 0 the bot only tells
// each sender their chat id, so a stranger who finds the bot cannot read your book.
int run_bot(Desk& desk, const std::string& token, int64_t allowed_chat);

}  // namespace vtd
