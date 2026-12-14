#pragma once
#include <string>
#include <utility>
#include <vector>

namespace vtd::http {

struct Response {
  long status = 0;
  std::string body;
  std::string error;  // non-empty when the transfer itself failed
  bool ok() const { return error.empty() && status >= 200 && status < 300; }
};

using Fields = std::vector<std::pair<std::string, std::string>>;

void global_init();
Response get(const std::string& url, long timeout_s = 30);
Response post_form(const std::string& url, const Fields& fields, long timeout_s = 30);
Response post_multipart(const std::string& url, const Fields& fields, const std::string& file_field,
                        const std::string& file_path, long timeout_s = 60);
std::string url_encode(const std::string& s);

}  // namespace vtd::http
