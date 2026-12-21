// Host stub of ESP-IDF 5.5.4 esp_http_server: what httpd_txrx.c does with a response.
// httpd_resp_set_status/_set_type/_set_hdr keep ONLY the pointers (httpd_txrx.c 189-192); httpd_resp_send formats
// "HTTP/1.1 %s\r\nContent-Type: %s\r\nContent-Length: %d\r\n" and then each header from the kept pointers (240-292).
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <sys/types.h>
typedef int esp_err_t;
#define ESP_OK 0
#define ESP_FAIL -1
#define ESP_ERR_HTTPD_RESP_HDR 0xb005
typedef void *httpd_handle_t;
enum http_method { HTTP_DELETE = 0, HTTP_GET = 1, HTTP_HEAD = 2, HTTP_POST = 3, HTTP_PUT = 4, HTTP_OPTIONS = 6 };
#define HTTPD_200 "200 OK"
#define HTTPD_400 "400 Bad Request"
#define HTTPD_404 "404 Not Found"
#define HTTPD_500 "500 Internal Server Error"
#define HTTPD_RESP_USE_STRLEN -1
#define HTTPD_MAX_RESP_HEADERS 8
struct httpd_req_t {
  httpd_handle_t handle = nullptr;
  int method = HTTP_GET;
  char uri[513] = "";
  size_t content_len = 0;
  void *sess_ctx = nullptr;
  const char *status = HTTPD_200;
  const char *content_type = "text/html";
  struct { const char *field, *value; } hdrs[HTTPD_MAX_RESP_HEADERS];
  unsigned n_hdrs = 0;
  unsigned dropped_hdrs = 0;
  std::string wire;
  int sends = 0;
};
inline esp_err_t httpd_resp_set_status(httpd_req_t *r, const char *status) { r->status = status; return ESP_OK; }
inline esp_err_t httpd_resp_set_type(httpd_req_t *r, const char *type) { r->content_type = type; return ESP_OK; }
__attribute__((noinline)) inline esp_err_t httpd_resp_set_hdr(httpd_req_t *r, const char *field, const char *value) {
  if (r->n_hdrs >= HTTPD_MAX_RESP_HEADERS) { r->dropped_hdrs++; return ESP_ERR_HTTPD_RESP_HDR; }
  r->hdrs[r->n_hdrs].field = field; r->hdrs[r->n_hdrs].value = value; r->n_hdrs++;
  return ESP_OK;
}
__attribute__((noinline)) inline esp_err_t httpd_resp_send(httpd_req_t *r, const char *buf, ssize_t len) {
  if (len == HTTPD_RESP_USE_STRLEN) len = buf ? (ssize_t) strlen(buf) : 0;
  r->wire = std::string("HTTP/1.1 ") + r->status + "\r\nContent-Type: " + r->content_type + "\r\nContent-Length: " +
            std::to_string(len) + "\r\n";
  for (unsigned i = 0; i < r->n_hdrs; i++) {
    r->wire += r->hdrs[i].field; r->wire += ": "; r->wire += r->hdrs[i].value; r->wire += "\r\n";
  }
  r->wire += "\r\n";
  if (buf != nullptr && len > 0) r->wire.append(buf, (size_t) len);
  r->sends++;
  return ESP_OK;
}
inline esp_err_t httpd_resp_send_chunk(httpd_req_t *r, const char *buf, ssize_t len) {
  if (r->sends == 0) httpd_resp_send(r, nullptr, 0);
  if (buf != nullptr && len > 0) r->wire.append(buf, (size_t) len);
  r->sends++;
  return ESP_OK;
}
inline int httpd_req_to_sockfd(httpd_req_t *) { return 54; }
inline esp_err_t httpd_sess_trigger_close(httpd_handle_t, int) { return ESP_OK; }
inline const char *esp_err_to_name(esp_err_t) { return "ERR"; }
