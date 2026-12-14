#include "vtd/http.hpp"

#include <curl/curl.h>

#include <memory>

namespace vtd::http {

namespace {

size_t on_data(char* p, size_t size, size_t n, void* user) {
  static_cast<std::string*>(user)->append(p, size * n);
  return size * n;
}

using Handle = std::unique_ptr<CURL, decltype(&curl_easy_cleanup)>;

Handle make(const std::string& url, long timeout_s, std::string* body) {
  Handle h(curl_easy_init(), &curl_easy_cleanup);
  curl_easy_setopt(h.get(), CURLOPT_URL, url.c_str());
  curl_easy_setopt(h.get(), CURLOPT_WRITEFUNCTION, on_data);
  curl_easy_setopt(h.get(), CURLOPT_WRITEDATA, body);
  curl_easy_setopt(h.get(), CURLOPT_TIMEOUT, timeout_s);
  curl_easy_setopt(h.get(), CURLOPT_CONNECTTIMEOUT, 10L);
  curl_easy_setopt(h.get(), CURLOPT_FOLLOWLOCATION, 1L);
  curl_easy_setopt(h.get(), CURLOPT_USERAGENT, "vn-trade-desk/1.0");
  curl_easy_setopt(h.get(), CURLOPT_NOSIGNAL, 1L);
  return h;
}

Response run(CURL* h, Response& r) {
  CURLcode rc = curl_easy_perform(h);
  if (rc != CURLE_OK) r.error = curl_easy_strerror(rc);
  curl_easy_getinfo(h, CURLINFO_RESPONSE_CODE, &r.status);
  return r;
}

}  // namespace

void global_init() { curl_global_init(CURL_GLOBAL_DEFAULT); }

std::string url_encode(const std::string& s) {
  Handle h(curl_easy_init(), &curl_easy_cleanup);
  char* e = curl_easy_escape(h.get(), s.c_str(), static_cast<int>(s.size()));
  std::string out = e ? e : "";
  curl_free(e);
  return out;
}

Response get(const std::string& url, long timeout_s) {
  Response r;
  auto h = make(url, timeout_s, &r.body);
  return run(h.get(), r);
}

Response post_form(const std::string& url, const Fields& fields, long timeout_s) {
  Response r;
  std::string data;
  for (const auto& [k, v] : fields) {
    if (!data.empty()) data += '&';
    data += url_encode(k) + "=" + url_encode(v);
  }
  auto h = make(url, timeout_s, &r.body);
  curl_easy_setopt(h.get(), CURLOPT_POSTFIELDS, data.c_str());
  curl_easy_setopt(h.get(), CURLOPT_POSTFIELDSIZE, static_cast<long>(data.size()));
  return run(h.get(), r);
}

Response post_multipart(const std::string& url, const Fields& fields, const std::string& file_field,
                        const std::string& file_path, long timeout_s) {
  Response r;
  auto h = make(url, timeout_s, &r.body);
  curl_mime* mime = curl_mime_init(h.get());
  for (const auto& [k, v] : fields) {
    curl_mimepart* part = curl_mime_addpart(mime);
    curl_mime_name(part, k.c_str());
    curl_mime_data(part, v.c_str(), CURL_ZERO_TERMINATED);
  }
  curl_mimepart* file = curl_mime_addpart(mime);
  curl_mime_name(file, file_field.c_str());
  curl_mime_filedata(file, file_path.c_str());
  curl_easy_setopt(h.get(), CURLOPT_MIMEPOST, mime);
  run(h.get(), r);
  curl_mime_free(mime);
  return r;
}

}  // namespace vtd::http
