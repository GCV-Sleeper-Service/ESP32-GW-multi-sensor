// R16 (v7.7.3.2) host test t16_http (supplied test; do not change it): the 503 while a migration runs, through the real
// response path (PLAN-113, PLAN-101, rule 9.3 of prompts/producer-contract.md); #279 (the Retry-After buffer lives until the send; the ASan build
// is the negative test; each delay gives its own value, no delay no header); #273 (the live timestamp is the integer epoch,
// and the rest of the live body does not change). The handlers are driven directly, not through
// handleRequest()'s routing. Real code (t16_http_cut.py): web_server_idf.h (whole, included); init_response_, addHeader,
// print(float), printf of web_server_idf.cpp; add_common_headers_, send_json_error_, handle_api_v2_live_, the three chunk
// helpers, handle_api_v2_history_, handle_history_ of web-handler.h; the migration's RAM view of nvs-persistence.h; the
// model types of data-model.h. Stubs: esp_http_server.h (IDF keeps the header pointers), four ESPHome core headers, the
// history reader, the query of the request.
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <string>
#include "web_server_idf.h"
#define ESP_LOGW(tag, ...) do { } while (0)
#define ESP_LOGD(tag, ...) do { } while (0)
#define ESP_LOGI(tag, ...) do { } while (0)
#define HTTPD_409 "409 Conflict"
#define ESP_ERR_INVALID_ARG 0x102
#define ESP_ERR_INVALID_SIZE 0x104
#define ESP_ERR_HTTPD_RESP_SEND 0xb007
static const char *const TAG = "t16_http";
namespace esphome { namespace web_server_idf {
DefaultHeaders g_default_headers;
DefaultHeaders &DefaultHeaders::Instance() { return g_default_headers; }
#include "t16_http_server.inc"
static std::string g_hours;
bool AsyncWebServerRequest::hasArg(const char *name) { return !g_hours.empty() && strcmp(name, "hours") == 0; }
std::string AsyncWebServerRequest::arg(const char *) { return g_hours; }
struct TestRequest : AsyncWebServerRequest { TestRequest(httpd_req_t *r) : AsyncWebServerRequest(r) {} };
}}
static constexpr int HISTORY_POINTS_PER_SERIES = 96;
static constexpr uint32_t HISTORY_VALID_EPOCH_MIN = 1704067200UL;
#include "t16_http_types.inc"
struct FakeMux {};
static FakeMux g_dev_persist_status_mux;
#define portENTER_CRITICAL(m) do { } while (0)
#define portEXIT_CRITICAL(m) do { } while (0)
#include "t16_http_mig.inc"
static bool g_delete_reserved = false;
static bool dev3_delete_reserved_() { return g_delete_reserved; }
static int g_reader_calls = 0;
static int dev_stream_history_(int, int, uint32_t, bool, bool (*)(void *, const HistEntry &), void *) { g_reader_calls++; return 0; }
static HistoryBuffer hb_t, hb_h;
static const MetricDef defs[2] = {{"temp_c", "Temperature", "C", 0, true}, {"humidity_pct", "Humidity", "%", 0, true}};
static constexpr int NUM_DEVICES = 1;
static SensorEntity devices[NUM_DEVICES] = {{.id = "office", .name = "Office", .category_id = 0, .adapter = "thermopro_ble",
  .metric_defs = defs,
  .metric_states = {{NAN, 0, 0, false, 0, &hb_t}, {NAN, 0, 0, false, 0, &hb_h}, {NAN, 0, 0, false, 0, nullptr}, {NAN, 0, 0, false, 0, nullptr}},
  .metric_count = 2, .mac = "00", .last_rssi = 0, .last_seen_epoch = 0}};
static time_t g_now = 1797459654;      // the epoch of R14's false stop (#273): a float rounds it to 1797459712
namespace fake { static time_t time(time_t *) { return g_now; } }
struct Handler {
#define time fake::time
#include "t16_http_handler.inc"
#undef time
};
static int fails = 0;
#define CHECK(c, msg) do { if (!(c)) { printf("FAIL: %s\n", msg); fails++; } else printf("ok:   %s\n", msg); } while (0)
static bool has(const std::string &w, const char *s) { return w.find(s) != std::string::npos; }
static bool retry_after_is(const std::string &w, const char *v) {   // exactly one Retry-After, delay-seconds (RFC 9110), value v
  const size_t a = w.find("\r\nRetry-After: ");
  if (a == std::string::npos || w.find("\r\nRetry-After: ", a + 1) != std::string::npos) return false;
  const size_t b = a + 15, e = w.find("\r\n", b);
  if (e == std::string::npos || e == b) return false;
  for (size_t i = b; i < e; i++) if (w[i] < '0' || w[i] > '9') return false;
  return w.compare(b, e - b, v) == 0;
}
static void route(Handler &h, int r, httpd_req_t &raw) {
  esphome::web_server_idf::TestRequest req(&raw);
  if (r == 0) h.handle_api_v2_history_(&req, "office/temp_c"); else h.handle_history_(&req, "office/temp");
}
int main() {
  Handler h;
  MigrationState st;
  const char *names[2] = {"/api/v2/history", "/history"};
  char msg[160];
  // 1. a migration runs: both history routes answer 503 with Retry-After: 30 and read nothing
  st.state = DEV3_MIG_RUNNING; dev3_mig_publish_(st, DEV3_VIEW_RUNNING);
  for (int r = 0; r < 2; r++) {
    httpd_req_t raw; g_reader_calls = 0; route(h, r, raw);
    printf("--- %s wire:\n%s\n", names[r], raw.wire.c_str());
    snprintf(msg, sizeof msg, "%s: status line 503 Service Unavailable from the real status table", names[r]);
    CHECK(raw.wire.rfind("HTTP/1.1 503 Service Unavailable\r\n", 0) == 0, msg);
    snprintf(msg, sizeof msg, "%s: one Retry-After: 30, digits only", names[r]); CHECK(retry_after_is(raw.wire, "30"), msg);
    snprintf(msg, sizeof msg, "%s: Content-Type application/json", names[r]);
    CHECK(has(raw.wire, "\r\nContent-Type: application/json\r\n"), msg);
    snprintf(msg, sizeof msg, "%s: body names the migration and 503", names[r]);
    CHECK(has(raw.wire, "\r\n\r\n{\"ok\":false,\"message\":\"Migration in progress\",\"status\":503}"), msg);
    snprintf(msg, sizeof msg, "%s: no header dropped at httpd's limit of 8", names[r]); CHECK(raw.dropped_hdrs == 0, msg);
    snprintf(msg, sizeof msg, "%s: one send, the history reader not called", names[r]);
    CHECK(g_reader_calls == 0 && raw.sends == 1, msg);
  }
  // 2. the other views do not answer 503
  const uint8_t others[] = {DEV3_VIEW_NONE, DEV3_VIEW_WAITING, DEV3_VIEW_DONE, DEV3_VIEW_FAILED};
  for (uint8_t v : others) for (int r = 0; r < 2; r++) {
    dev3_mig_publish_(st, v);
    httpd_req_t raw; route(h, r, raw);
    snprintf(msg, sizeof msg, "%s: view %u answers 200, not 503", names[r], (unsigned) v);
    CHECK(raw.wire.rfind("HTTP/1.1 200 OK\r\n", 0) == 0, msg);
  }
  // 3. a reserved delete: 409 Delete in progress with Retry-After: 30, on both routes
  g_delete_reserved = true;
  for (int r = 0; r < 2; r++) {
    httpd_req_t raw; route(h, r, raw);
    snprintf(msg, sizeof msg, "%s: 409 Conflict, Delete in progress, one Retry-After: 30", names[r]);
    CHECK(raw.wire.rfind("HTTP/1.1 409 Conflict\r\n", 0) == 0 && retry_after_is(raw.wire, "30") &&
          has(raw.wire, "{\"ok\":false,\"message\":\"Delete in progress\",\"status\":409}") && raw.dropped_hdrs == 0, msg);
  }
  g_delete_reserved = false;
  // 4. #273: the live timestamp is the integer epoch; the rest of the body is v7.7.3.1's for the same state
  { httpd_req_t raw; esphome::web_server_idf::TestRequest req(&raw);
    devices[0].metric_states[0].valid = true; devices[0].metric_states[0].current_value = 21.5f;
    devices[0].last_seen_epoch = 1797459600;
    h.handle_api_v2_live_(&req);
    const std::string body = raw.wire.substr(raw.wire.find("\r\n\r\n") + 4);
    printf("--- live body: %s\n", body.c_str());
    CHECK(raw.wire.rfind("HTTP/1.1 200 OK\r\n", 0) == 0 && has(raw.wire, "\r\n\r\n{\"timestamp\":1797459654,\"devices\":{"),
          "/api/v2/live: 200, timestamp is the integer epoch 1797459654");
    CHECK(body == "{\"timestamp\":1797459654,\"devices\":{\"office\":{\"temp_c\":21.5,\"humidity_pct\":null,\"last_seen\":1797459600}}}",
          "/api/v2/live: the whole body, the device's values, null and last_seen as before"); }
  // 5. #279: each delay gives its own Retry-After; no delay gives none. The import's queue-full answer
  //    (handle_import_data_: send_json_error_(request, 409, "Import queue full", 1)) and a plain 404
  { httpd_req_t raw; esphome::web_server_idf::TestRequest req(&raw);
    h.send_json_error_(&req, 409, "Import queue full", 1);
    CHECK(raw.wire.rfind("HTTP/1.1 409 Conflict\r\n", 0) == 0 && retry_after_is(raw.wire, "1") &&
          has(raw.wire, "{\"ok\":false,\"message\":\"Import queue full\",\"status\":409}") && raw.dropped_hdrs == 0,
          "queue full: 409 Conflict, one Retry-After: 1"); }
  { httpd_req_t raw; esphome::web_server_idf::TestRequest req(&raw);
    h.send_json_error_(&req, 404, "Unknown device");
    CHECK(raw.wire.rfind("HTTP/1.1 404 Not Found\r\n", 0) == 0 && !has(raw.wire, "\r\nRetry-After:") &&
          has(raw.wire, "{\"ok\":false,\"message\":\"Unknown device\",\"status\":404}"), "no delay: 404, no Retry-After header"); }
  printf(fails ? "T16_HTTP FAIL (%d)\n" : "T16_HTTP PASS: every case\n", fails);
  return fails ? 1 : 0;
}
