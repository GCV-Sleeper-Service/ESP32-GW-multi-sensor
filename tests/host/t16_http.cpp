// R16 (v7.7.3.2), R17 (v7.7.3.3) host test t16_http (supplied test; do not change it): what the handlers put on the wire.
// #302: a chunked answer of which one send fails ends without its last chunk, and the connection closes once (a close
// that cannot be queued: shutdown() of the socket, also after a reader error), for all three senders (both history
// routes and storage-stats) and for every send; the census of R17: 202, 401 and both 409; both history
// routes while a delete is reserved; #279 (the Retry-After buffer lives until the send; the ASan build is the negative test;
// each delay gives its own value, no delay no header); #273 (the live timestamp is the integer epoch, and the rest of the
// live body does not change). The handlers are driven directly, not through handleRequest()'s routing. Real code
// (t16_http_cut.py): web_server_idf.h (whole, included); init_response_, addHeader, print(float), printf of
// web_server_idf.cpp; the login, the error answer and the handlers of web-handler.h; data-model.h, nvs-persistence.h and
// deferred-management.h, whole. Stubs: esp_http_server.h (IDF keeps the header pointers), four ESPHome core headers,
// t17_fw_host.h (NVS in RAM, FreeRTOS, the clock), the query and the headers of the request.
#include <cctype>
#include <map>
#include <sys/socket.h>
#include "web_server_idf.h"
#define HTTPD_409 "409 Conflict"
#define ESP_ERR_INVALID_ARG 0x102
#define ESP_ERR_INVALID_SIZE 0x104
#define ESP_ERR_HTTPD_RESP_SEND 0xb007
#include "t17_fw_host.h"
typedef std::map<std::string, std::string> Words;
static Words g_query, g_headers;
namespace esphome { namespace web_server_idf {
DefaultHeaders g_default_headers;
DefaultHeaders &DefaultHeaders::Instance() { return g_default_headers; }
#include "t16_http_server.inc"
bool AsyncWebServerRequest::hasArg(const char *name) { return g_query.count(name) != 0; }
std::string AsyncWebServerRequest::arg(const char *name) { return g_query[name]; }
AsyncWebParameter *AsyncWebServerRequest::getParam(const char *name) {
  if (g_query.count(name) == 0) return nullptr;
  this->params_.push_back(new AsyncWebParameter(name, g_query[name]));
  return this->params_.back();
}
optional<std::string> AsyncWebServerRequest::get_header(const char *name) const {
  if (g_headers.count(name) == 0) return {};
  return g_headers[name];
}
struct TestRequest : AsyncWebServerRequest { TestRequest(httpd_req_t *r) : AsyncWebServerRequest(r) {} };
}}
using namespace esphome::web_server_idf;
// The chunks and the closes of one request. Chunk number fail_at fails, once: nothing of it goes out, and the next one passes.
// The close answers close_rc. A shutdown of the request's socket in both directions counts 1, any other shutdown 100.
struct Conn { int fail_at = 0, chunks = 0, last = 0, closes = 0, shutdowns = 0; esp_err_t close_rc = ESP_OK; httpd_handle_t handle = nullptr; int fd = -1; };
static Conn g_conn;
static esp_err_t count_chunk(httpd_req_t *r, const char *buf, ssize_t len) {
  if (buf == nullptr || len == 0) g_conn.last++;
  if (++g_conn.chunks == g_conn.fail_at) return ESP_ERR_HTTPD_RESP_SEND;
  return httpd_resp_send_chunk(r, buf, len);
}
static esp_err_t count_close(httpd_handle_t handle, int fd) { g_conn.closes++; g_conn.handle = handle; g_conn.fd = fd; return g_conn.close_rc; }
static int count_shutdown(int fd, int how) { g_conn.shutdowns += fd == 54 && how == SHUT_RDWR ? 1 : 100; return 0; }
// The login of the test, made here, so that no name with its password stands in the file
static const std::string USER(8, 'u'), PASS(12, 'p');
struct Handler {
  std::string mgmt_username_ = USER, mgmt_password_ = PASS;
  mutable uint8_t failed_auth_count_ = 0;
  mutable int64_t lockout_until_ms_ = 0;
#define httpd_resp_send_chunk count_chunk
#define httpd_sess_trigger_close count_close
#define shutdown count_shutdown
#define time host_time
#include "t16_http_handler.inc"
#undef time
#undef httpd_resp_send_chunk
#undef httpd_sess_trigger_close
#undef shutdown
};
static int fails = 0;
__attribute__((format(printf, 2, 3))) static void check(bool good, const char *fmt, ...) {
  char text[240]; va_list ap; va_start(ap, fmt); vsnprintf(text, sizeof text, fmt, ap); va_end(ap);
  printf("%s %s\n", good ? "ok:  " : "FAIL:", text);
  if (!good) fails++;
}
static bool has(const std::string &w, const std::string &s) { return w.find(s) != std::string::npos; }
static bool retry_after_is(const std::string &w, const char *v) {   // exactly one Retry-After, delay-seconds (RFC 9110), value v
  const size_t a = w.find("\r\nRetry-After: ");
  if (a == std::string::npos || w.find("\r\nRetry-After: ", a + 1) != std::string::npos) return false;
  const size_t b = a + 15, e = w.find("\r\n", b);
  if (e == std::string::npos || e == b) return false;
  for (size_t i = b; i < e; i++) if (w[i] < '0' || w[i] > '9') return false;
  return w.compare(b, e - b, v) == 0;
}
static std::string basic(const std::string &text) {
  static const char D[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string out = "Basic "; uint32_t v = 0; int bits = 0;
  for (unsigned char c : text) { v = v << 8 | c; bits += 8; while (bits >= 6) { bits -= 6; out += D[v >> bits & 63]; } }
  if (bits > 0) out += D[v << (6 - bits) & 63];
  while ((out.size() - 6) % 4 != 0) out += '=';
  return out;
}
enum Route { V2, OLD, STATS };
static const char *const NAMES[] = {"/api/v2/history", "/history", "/api/storage-stats"};
static const char *const ID = PERSIST_DEVICE_IDS[0];   // office
static Handler h;
static int g_server;   // its address is the handle of the server
static const httpd_req_t *g_raw = nullptr;   // the request that is answered now
struct Answer {
  std::string wire, body; int sends; unsigned dropped; Conn conn;
  bool line(const char *status) const { return wire.rfind(std::string("HTTP/1.1 ") + status + "\r\n", 0) == 0; }
  bool json() const { return has(wire, "\r\nContent-Type: application/json\r\n") && sends == 1 && dropped == 0 && conn.chunks == 0; }
  bool error(const char *status, const char *message, const char *retry) const {   // retry nullptr: no Retry-After
    return line(status) && json() && (retry == nullptr ? !has(wire, "\r\nRetry-After:") : retry_after_is(wire, retry)) &&
           body == std::string("{\"ok\":false,\"message\":\"") + message + "\",\"status\":" + std::string(status, 3) + "}";
  }
  bool closed() const { return conn.closes == 1 && conn.shutdowns == 0 && conn.handle == &g_server && conn.fd == 54; }
  bool shut() const { return conn.closes == 1 && conn.shutdowns == 1 && conn.handle == &g_server && conn.fd == 54; }   // the close failed
};
template<typename F> static Answer answer(F &&run, int fail_at = 0, esp_err_t close_rc = ESP_OK) {
  httpd_req_t raw; raw.handle = &g_server; g_raw = &raw; g_conn = Conn(); g_conn.fail_at = fail_at; g_conn.close_rc = close_rc;
  { TestRequest req(&raw); run(&req); }
  const size_t head = raw.wire.find("\r\n\r\n");
  return {raw.wire, head == std::string::npos ? "" : raw.wire.substr(head + 4), raw.sends, raw.dropped_hdrs, g_conn};
}
static Answer ask(Route r, Words query = {}, const std::string &login = "", int fail_at = 0, esp_err_t close_rc = ESP_OK) {
  g_query = query; g_headers.clear(); if (!login.empty()) g_headers["Authorization"] = login;
  return answer([&](TestRequest *req) {
    if (r == V2) h.handle_api_v2_history_(req, (std::string(ID) + "/temp").c_str());
    else if (r == OLD) h.handle_history_(req, (std::string(ID) + "/temp").c_str());
    else h.handle_storage_stats_(req);
  }, fail_at, close_rc);
}
static std::string census_state() {   // as a client reads it: from the public answer
  const std::string w = ask(STATS).body, key = "\"census\":{\"state\":\"";
  const size_t a = w.find(key);
  return a == std::string::npos ? "missing" : w.substr(a + key.size(), w.find('"', a + key.size()) - a - key.size());
}
static constexpr uint32_t NOW = 1797459654, W = 21600, N0 = NOW / W;   // NOW: the epoch of R14's false stop (#273); a float rounds it to 1797459712
static std::string fill() {   // ten full windows of the first device, as the hourly save leaves them; returns the CSV of temp
  std::string csv; const int dev = find_device_index_(ID);
  DeviceWindowMeta m; strcpy(m.device_id, ID);
  m.metric_count = PERSIST_METRIC_COUNTS[0]; m.layout_mark = dev3_layout_mark_(dev); m.oldest_window = N0 - 9; m.newest_window = N0;
  host.keys[device3_meta_key_(ID).s].assign((const char *) &m, sizeof m);
  for (uint32_t w = N0 - 9; w <= N0; w++) {
    DeviceWindow win;
    win.header.metric_count = m.metric_count; win.header.layout_mark = m.layout_mark; win.header.window_start = w * W; win.header.saved_at_epoch = w * W + W;
    for (int k = 0; k < 2; k++) for (uint32_t i = 0; i < 24; i++) win.data[k][win.header.counts[k]++] = {w * W + 900 * i, 20.0f + i * 0.25f};
    host.keys[device3_window_key_(ID, w).s].assign((const char *) &win, sizeof win);
    for (uint32_t i = 0; i < 24; i++) { char line[40]; snprintf(line, sizeof line, "%u,%.2f\n", (unsigned) (w * W + 900 * i), 20.0 + i * 0.25); csv += line; }
  }
  return csv;
}

int main() {
  g_dev3_lock = xSemaphoreCreateMutex();
  host.now = NOW;
  const std::string csv = fill(), login = basic(USER + ":" + PASS);
  // 1. #302: every send of every sender fails once, and the sends after it would pass
  for (Route r : {V2, OLD, STATS}) {
    const Answer good = ask(r);
    const int data = good.conn.chunks - 1;
    check(good.line("200 OK") && good.conn.last == 1 && good.conn.closes == 0 && good.conn.shutdowns == 0 && data >= 2, "%s: 200, %d data chunks, one last chunk, no close", NAMES[r], data);
    check(r == STATS ? good.body.rfind("{\"ok\":true,", 0) == 0 && good.body.size() > 1000 && good.body.substr(good.body.size() - 4) == "}]}}" : good.body == csv,
          "%s: the whole body: %zu bytes", NAMES[r], good.body.size());
    int last = 0, open = 0, more = 0;
    for (int k = 1; k <= data; k++) {
      const Answer a = ask(r, {}, "", k);
      last += a.conn.last != 0; open += !a.closed(); more += a.conn.chunks - a.conn.last != k || good.wire.rfind(a.wire, 0) != 0;
    }
    check(last == 0, "%s, one failed send: no last chunk (%d of %d places send it)", NAMES[r], last, data);
    check(open == 0, "%s, one failed send: the connection of the request closes once (%d of %d places do not)", NAMES[r], open, data);
    check(more == 0, "%s, one failed send: nothing goes out after it (%d of %d places send more)", NAMES[r], more, data);
    const Answer f = ask(r, {}, "", 1, ESP_FAIL);
    check(f.conn.last == 0 && f.shut(), "%s, one failed send, and the close cannot be queued: no last chunk, one close asked, then one shutdown", NAMES[r]);
  }
  // 2. the reader stops on an NVS error: no last chunk and one close, as before
  host.fail_key = device3_window_key_(ID, N0 - 3).s;
  for (Route r : {V2, OLD}) {
    const Answer a = ask(r);
    check(a.conn.last == 0 && a.closed() && a.conn.chunks > 0 && csv.rfind(a.body, 0) == 0, "%s: the reader stops on an NVS error: no last chunk, one close", NAMES[r]);
    const Answer f = ask(r, {}, "", 0, ESP_FAIL);   // only finalize_chunked_response_() shuts the socket down
    check(f.conn.last == 0 && f.shut() && csv.rfind(f.body, 0) == 0, "%s: the reader stops on an NVS error, and the close cannot be queued: the close goes through finalize_chunked_response_(), one shutdown", NAMES[r]);
  }
  host.fail_key.clear();
  // 3. a census needs the login; without it nothing is admitted. The value of the parameter is empty all along
  const Words census = {{"census", ""}}, keys = {{"keys", ID}}, both = {{"census", ""}, {"keys", ID}};
  { const Answer a = ask(STATS, census), b = ask(STATS, census, basic(USER + ":" + USER));
    check(a.error("401 Unauthorized", "Management authentication required", nullptr) && has(a.wire, "\r\nWWW-Authenticate: Basic realm="), "census without a login: 401 with WWW-Authenticate");
    check(b.error("401 Unauthorized", "Authentication failed", nullptr) && has(b.wire, "\r\nWWW-Authenticate: Basic realm="), "census with a wrong password: 401 with WWW-Authenticate");
    check(host.tasks.empty() && census_state() == "none", "after both 401: no task, state %s", census_state().c_str()); }
  // 4. 202, then the task; a second count of either kind waits its turn, before and while the task runs
  auto busy = [&](const char *when) {
    for (const Words &q : {census, keys}) {
      const Answer a = ask(STATS, q, login);
      check(a.error("409 Conflict", "Count in progress", nullptr), "%s, a %s: 409 Count in progress, no Retry-After", when, q.count("keys") ? "key count" : "census");
    }
  };
  int seen = 0; std::string during;
  auto while_running = [&](const char *when) {
    seen = 0;
    host.on_wait = [&, when] { if (seen++ == 0) { during = census_state(); busy(when); } };
    const int ran = run_tasks(); host.on_wait = nullptr;
    check(ran == 1 && seen > 0, "%s: one task ran", when);
  };
  bool sent_first = false;
  host.on_task = [&] { sent_first = g_raw->sends == 1 && host.tasks.empty(); };
  { const Answer a = ask(STATS, census, login);
    check(a.line("202 Accepted") && a.json() && a.body == "{\"ok\":true,\"state\":\"scheduled\"}" && !has(a.wire, "\r\nRetry-After:"), "census: 202 Accepted, %s", a.body.c_str());
    check(sent_first && host.tasks.size() == 1 && host.tasks[0].name == "hist_census", "census: the task is created after the answer"); }
  check(census_state() == "scheduled", "census, before the task runs: state %s", census_state().c_str());
  busy("a census is scheduled");
  while_running("a census runs");
  check(during == "running" && census_state() == "done", "census, while and after the task runs: state %s, then %s", during.c_str(), census_state().c_str());
  { const Answer a = ask(STATS, both, login);
    check(a.line("202 Accepted") && a.json() && a.body == std::string("{\"ok\":true,\"device_id\":\"") + ID + "\",\"state\":\"scheduled\"}" &&
          host.tasks.size() == 1 && host.tasks[0].name == "hist_keys", "keys and census both given: the key count runs"); }
  busy("a key count is scheduled");
  while_running("a key count runs");
  // 5. the v3 lock is held; a task that cannot be created
  host.lock_held = true;
  { const Answer a = ask(STATS, census, login);
    check(a.error("409 Conflict", "History store busy", "30") && host.tasks.empty(), "census, the store is locked: 409 History store busy, one Retry-After: 30, no task"); }
  host.lock_held = false;
  check(census_state() == "done", "census, the store was locked: the last state stays, %s", census_state().c_str());
  host.task_fails = true;
  { const Answer a = ask(STATS, census, login);
    check(a.line("202 Accepted") && census_state() == "failed", "census, no task can be created: 202, then state %s", census_state().c_str()); }
  host.task_fails = false; host.on_task = nullptr;
  // 6. a reserved delete: both history routes answer 409 with Retry-After: 30 and read nothing; after it they answer again
  check(dev3_delete_admit_(0) == DEV3_ADMIT_OK, "a delete is reserved");
  for (Route r : {V2, OLD}) {
    host.zero(); const Answer a = ask(r);
    printf("--- %s wire:\n%s\n", NAMES[r], a.wire.c_str());
    check(a.error("409 Conflict", "Delete in progress", "30") && host.opens == 0, "%s: 409 Delete in progress, JSON, one Retry-After: 30, no header dropped, one send, no read", NAMES[r]);
  }
  schedule_delete_data_(0); run_tasks();
  for (Route r : {V2, OLD}) {
    const Answer a = ask(r);
    check(a.line("200 OK") && a.body.empty() && a.conn.chunks == 1 && a.conn.last == 1 && a.conn.closes == 0, "%s after the delete: 200, only the last chunk", NAMES[r]);
  }
  // 7. #273: the live timestamp is the integer epoch; the rest of the body is v7.7.3.1's for the same state
  { SensorEntity &d = devices[find_device_index_(ID)];
    d.metric_states[0].valid = true; d.metric_states[0].current_value = 21.5f; d.last_seen_epoch = 1797459600;
    std::string want = "{\"timestamp\":1797459654,\"devices\":{";
    for (int i = 0; i < NUM_DEVICES; i++) {
      want += std::string(i ? "," : "") + "\"" + devices[i].id + "\":{";
      for (int m = 0; m < devices[i].metric_count; m++) want += std::string(m ? "," : "") + "\"" + devices[i].metric_defs[m].key + "\":" + (&devices[i] == &d && m == 0 ? "21.5" : "null");
      want += std::string(",\"last_seen\":") + (&devices[i] == &d ? "1797459600}" : "0}");
    }
    const Answer a = answer([](TestRequest *req) { h.handle_api_v2_live_(req); });
    printf("--- live body: %s\n", a.body.c_str());
    check(a.line("200 OK") && a.body.rfind("{\"timestamp\":1797459654,\"devices\":{", 0) == 0, "/api/v2/live: 200, timestamp is the integer epoch 1797459654");
    check(a.body == want + "}}" && has(want, "{\"temp\":21.5,\"hum\":null,\"batt\":null,\"rssi\":null,\"last_seen\":1797459600}"),
          "/api/v2/live: the whole body, the device's values, null and last_seen as before"); }
  // 8. #279: each delay gives its own Retry-After; no delay gives none. The import's queue-full answer
  //    (handle_import_data_: send_json_error_(request, 409, "Import queue full", 1)) and a plain 404
  check(answer([](TestRequest *req) { h.send_json_error_(req, 409, "Import queue full", 1); }).error("409 Conflict", "Import queue full", "1"), "queue full: 409 Conflict, one Retry-After: 1");
  check(answer([](TestRequest *req) { h.send_json_error_(req, 404, "Unknown device"); }).error("404 Not Found", "Unknown device", nullptr), "no delay: 404, no Retry-After header");
  printf(fails ? "T16_HTTP FAIL (%d)\n" : "T16_HTTP PASS: every case\n", fails);
  return fails ? 1 : 0;
}
