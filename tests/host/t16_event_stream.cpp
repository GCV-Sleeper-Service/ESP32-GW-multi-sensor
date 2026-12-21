// Supplied file; do not change it. Host test t16_event_stream: the lifetime of an event stream's session object (#276: the stuck stream, and sessions_ written from the
// httpd task). Real code, cut by t16_event_stream_cut.py from web_server_idf.{cpp,h}: the classes DeferredEvent, AsyncEventSourceResponse
// and AsyncEventSource; handleRequest, Patch 4's block, AsyncEventSource::loop/try_send_nodefer/deferrable_send_state,
// destroy, process_buffer_, AsyncEventSourceResponse::loop; the registration lines of the constructor.
// The httpd model follows ESP-IDF 5.5.4: the request's sess_ctx/free_ctx become the session's when the request ends
// (httpd_parse.c 739-740); httpd_sess_delete() closes the socket, then calls free_ctx(ctx) (httpd_sess.c 355-380); at the
// cap a new connection purges the least recently used session; a socket that was shut down reads as ended and httpd
// deletes its session; a new socket takes the lowest free descriptor (lwIP).
#include <atomic>
#include <cinttypes>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <string>
#include <vector>
typedef int esp_err_t;
#define ESP_OK 0
#define ESP_FAIL -1
#define ESP_ERR_NOT_FOUND 0x105
#define HTTPD_SOCK_ERR_FAIL -1
#define HTTPD_SOCK_ERR_INVALID -2
#define HTTPD_SOCK_ERR_TIMEOUT -3
#define HTTP_GET 1
#define SHUT_RDWR 2
typedef void *httpd_handle_t;
typedef void (*httpd_free_ctx_fn_t)(void *);
typedef void (*httpd_work_fn_t)(void *);
struct httpd_req_t { httpd_handle_t handle; void *sess_ctx; httpd_free_ctx_fn_t free_ctx; int fd; };
static const int MAX_OPEN_SOCKETS = 4;   // Patch 3
static const int FD0 = 54;               // the first descriptor that httpd's clients get in this model
struct Sess { int fd = -1; void *ctx = nullptr; httpd_free_ctx_fn_t free_ctx = nullptr; uint64_t lru = 0; bool eof = false; };
static Sess g_sess[MAX_OPEN_SOCKETS];
static uint64_t g_lru = 0;
static int g_wrong_shutdown = 0;         // a shutdown of a descriptor that no session holds
static Sess *sess_by_fd(int fd) { for (auto &s : g_sess) if (s.fd == fd) return &s; return nullptr; }
static void sess_delete(Sess *s) {       // httpd_sess_delete(): close, then free_ctx
  int fd = s->fd; void *ctx = s->ctx; httpd_free_ctx_fn_t fn = s->free_ctx;
  s->fd = -1; s->ctx = nullptr; s->free_ctx = nullptr; s->eof = false;
  (void) fd;
  if (ctx && fn) fn(ctx);
}
static int lowest_free_fd() { for (int fd = FD0;; fd++) if (!sess_by_fd(fd)) return fd; }
static int httpd_accept() {              // a new connection; at the cap the least recently used session goes first
  Sess *slot = sess_by_fd(-1);
  if (!slot) {
    slot = &g_sess[0];
    for (auto &s : g_sess) if (s.lru < slot->lru) slot = &s;
    sess_delete(slot);
  }
  slot->fd = -2;                         // taken, so that lowest_free_fd() sees the others
  int fd = lowest_free_fd(); slot->fd = fd; slot->lru = ++g_lru;
  return fd;
}
static void httpd_request_end(httpd_req_t *req) { Sess *s = sess_by_fd(req->fd); s->ctx = req->sess_ctx; s->free_ctx = req->free_ctx; s->lru = ++g_lru; }
int httpd_req_to_sockfd(httpd_req_t *r) { return r->fd; }
void *httpd_sess_get_ctx(httpd_handle_t, int fd) { Sess *s = sess_by_fd(fd); return s ? s->ctx : nullptr; }
static int g_prom = 0;
esp_err_t httpd_sess_update_lru_counter(httpd_handle_t, int fd) { g_prom++; Sess *s = sess_by_fd(fd); if (!s) return ESP_ERR_NOT_FOUND; s->lru = ++g_lru; return ESP_OK; }
static int shutdown(int fd, int) { Sess *s = sess_by_fd(fd); if (!s) { g_wrong_shutdown++; return -1; } s->eof = true; return 0; }
struct Work { httpd_work_fn_t fn; void *arg; };
static std::vector<Work> g_work;
static bool g_queue_full = false, g_queue_lose = false;
esp_err_t httpd_queue_work(httpd_handle_t, httpd_work_fn_t fn, void *arg) {
  if (g_queue_full) return ESP_FAIL;
  if (!g_queue_lose) g_work.push_back({fn, arg});
  return ESP_OK;
}
static void sess_close_work(void *arg) { Sess *s = (Sess *) arg; if (s->fd >= 0 && s->lru) sess_delete(s); }
esp_err_t httpd_sess_trigger_close(httpd_handle_t hd, int fd) { Sess *s = sess_by_fd(fd); if (!s) return ESP_ERR_NOT_FOUND; return httpd_queue_work(hd, sess_close_work, s); }
static void httpd_run_work() { auto w = g_work; g_work.clear(); for (auto &x : w) x.fn(x.arg); }
static void httpd_run_sessions() { for (auto &s : g_sess) if (s.fd >= 0 && s.eof) sess_delete(&s); }
static void httpd_pass() { httpd_run_work(); httpd_run_sessions(); }   // one pass of httpd's loop: control socket, then sessions
static int g_stuck_fd = -1;
static int g_sends = 0;
int httpd_socket_send(httpd_handle_t, int fd, const char *, size_t len, int) { g_sends++; if (fd == g_stuck_fd) return HTTPD_SOCK_ERR_TIMEOUT; return (int) len; }
// ---- ESPHome stubs ----
static uint32_t g_ms = 1000;
static uint32_t millis() { return g_ms; }
static int g_warnings = 0;
#define ESP_LOGD(tag, ...) do { } while (0)
#define ESP_LOGV(tag, ...) do { } while (0)
#define ESP_LOGW(tag, ...) do { g_warnings++; } while (0)
static const char *const TAG = "web_server_idf";
namespace esphome {
struct Mutex { int held = 0; void lock() { if (held) { printf("FAIL: the mutex is taken twice\n"); exit(3); } held = 1; } void unlock() { held = 0; } };
struct LockGuard { LockGuard(Mutex &m) : m_(m) { m_.lock(); } ~LockGuard() { m_.unlock(); } Mutex &m_; };
namespace web_server {
struct WebServer { int wakes = 0; void enable_loop_soon_any_context() { wakes++; } };
struct ListEntitiesIterator { ListEntitiesIterator(WebServer *, void *) {} bool completed() { return true; } void advance() {} };
}
namespace web_server_idf {
using message_generator_t = std::string(esphome::web_server::WebServer *, void *);
struct StringRefLike { bool operator==(const std::string &) const { return true; } };
struct AsyncWebServerRequest {
  static constexpr size_t URL_BUF_SIZE = 8;
  httpd_req_t *req_;
  operator httpd_req_t *() const { return req_; }
  int method() const { return HTTP_GET; }
  StringRefLike url_to(char *) const { return {}; }
};
struct AsyncWebHandler { virtual ~AsyncWebHandler() {} virtual bool canHandle(AsyncWebServerRequest *) const { return false; } virtual void handleRequest(AsyncWebServerRequest *) {} };
class AsyncEventSource; class AsyncEventSourceResponse;
static std::function<void()> g_in_send;  // runs inside a stream's send: "the httpd task preempts the main loop here"
static int g_state_calls = 0;
#define protected public
#include "t16_es_classes.inc"                // REAL: DeferredEvent, AsyncEventSourceResponse, AsyncEventSource
#undef protected
#include "t16_es_funcs.inc"                  // REAL: see the head of this file
AsyncEventSourceResponse::AsyncEventSourceResponse(const AsyncWebServerRequest *request, AsyncEventSource *server, esphome::web_server::WebServer *ws)
    : server_(server), web_server_(ws), entities_iterator_(ws, server), event_bytes_sent_(0) {
  httpd_req_t *req = *request;
#include "t16_es_ctor.inc"                   // REAL: the registration with httpd
}
// not under test: what a stream sends
void AsyncEventSourceResponse::process_deferred_queue_() {}
bool AsyncEventSourceResponse::try_send_nodefer(const char *, const char *, uint32_t, uint32_t) { return true; }
void AsyncEventSourceResponse::deferrable_send_state(void *, const char *, message_generator_t *) {
  g_state_calls++;
  if (g_in_send) { auto f = g_in_send; g_in_send = nullptr; f(); }
}
}}
using namespace esphome::web_server_idf;
static esphome::web_server::WebServer g_ws;
static int g_hd;
// GET /events on the httpd task: accept, the REAL handleRequest(), the end of the request
static AsyncEventSourceResponse *open_events(AsyncEventSource &es, int *fd_out = nullptr) {
  int fd = httpd_accept();
  httpd_req_t req{&g_hd, nullptr, nullptr, fd};
  AsyncWebServerRequest r{&req};
  es.handleRequest(&r);
  httpd_request_end(&req);
  if (fd_out) *fd_out = fd;
  return static_cast<AsyncEventSourceResponse *>(req.sess_ctx);
}
static int plain_request() { int fd = httpd_accept(); sess_by_fd(fd)->lru = ++g_lru; return fd; }   // a client without a session context
static void peer_closes(int fd) { Sess *s = sess_by_fd(fd); if (s) s->eof = true; }
static void main_pass(AsyncEventSource &es, int n = 1, bool httpd = true) { for (int i = 0; i < n; i++) { g_ms += 8; es.loop(); if (httpd) httpd_pass(); } }
static int fails = 0;
static void teardown(AsyncEventSource &es) { g_stuck_fd = -1; for (auto &s : g_sess) if (s.fd >= 0) s.eof = true; main_pass(es, 300); if (es.count() != 0) { printf("FAIL: %zu objects left after every session ended\n", es.count()); fails++; } }
#define CHECK(c, msg) do { if (!(c)) { printf("FAIL: %s\n", msg); fails++; } else printf("ok:   %s\n", msg); } while (0)
static void reset() { for (auto &s : g_sess) s = Sess{}; g_work.clear(); g_stuck_fd = -1; g_queue_full = g_queue_lose = false; g_wrong_shutdown = 0; }
static void stall(AsyncEventSource &es, AsyncEventSourceResponse *a, int fd, bool httpd) {   // the peer stops reading until the stuck branch fires
  a->event_buffer_ = "data: pending event\r\n\r\n"; g_stuck_fd = fd;
  int w = g_warnings;
  for (int i = 0; i < 6000 && g_warnings == w; i++) main_pass(es, 1, httpd);
}

static int g_rewrite = 0;   // the lists of Patch 4 rewritten while an accepted item was still queued
static void watched_pass(AsyncEventSource &es) {   // one main-loop pass, httpd runs nothing
  int fd[STREAM_LRU_MAX]; void *ctx[STREAM_LRU_MAX]; const int n = s_stream_lru_n; const bool outstanding = !g_work.empty();
  for (int i = 0; i < STREAM_LRU_MAX; i++) { fd[i] = s_stream_lru_fd[i]; ctx[i] = s_stream_lru_ctx[i]; }
  g_ms += 8; es.loop();
  bool ch = n != s_stream_lru_n;
  for (int i = 0; i < STREAM_LRU_MAX; i++) ch = ch || fd[i] != s_stream_lru_fd[i] || ctx[i] != s_stream_lru_ctx[i];
  if (ch && outstanding) g_rewrite++;
}
int main(int argc, char **argv) {
  const int only = argc > 1 ? atoi(argv[1]) : 0;
  if (!only || only == 1) {
    printf("case 1: a stuck stream is closed by httpd before its object is deleted\n");
    reset(); AsyncEventSource es("/events", &g_ws);
    int fd; AsyncEventSourceResponse *a = open_events(es, &fd); main_pass(es, 3);
    CHECK(es.count() == 1, "the main loop took the new stream");
    stall(es, a, fd, true);
    main_pass(es, 400);                                   // 3.2 s: ticks of Patch 4, httpd passes
    CHECK(sess_by_fd(fd) == nullptr, "httpd no longer holds the stuck stream's socket");
    CHECK(es.count() == 0, "the object is deleted after httpd dropped it");
    CHECK(g_wrong_shutdown == 0, "no shutdown of a descriptor without a session");
    // the chain of the report: a second stream, then the cap's purge
    g_stuck_fd = -1;
    AsyncEventSourceResponse *b = open_events(es, &fd); main_pass(es, 100);
    CHECK(es.count() == 1 && b->fd_.load() == fd && sess_by_fd(fd) != nullptr && sess_by_fd(fd)->ctx == b, "a second stream lives: httpd holds its session and its fd_ is its socket");
    plain_request(); plain_request(); plain_request(); plain_request();   // the cap: the purge closes the least recently used
    main_pass(es, 10);
    CHECK(es.count() == 0, "the purged stream's object is deleted after destroy(), with no access to freed memory (ASan)");
    teardown(es);
  }
  if (!only || only == 2) {
    printf("case 2: the peer goes away and its descriptor is reused before the close item runs\n");
    reset(); AsyncEventSource es("/events", &g_ws);
    int fd; AsyncEventSourceResponse *a = open_events(es, &fd); main_pass(es, 3);
    stall(es, a, fd, true);                                // httpd ran every item queued before the stream was stuck
    CHECK(g_work.empty(), "no item is queued when the stream becomes stuck");
    for (int i = 0; i < 40 && g_work.empty(); i++) main_pass(es, 1, false);   // the tick queues the item that names the stuck stream
    CHECK(!g_work.empty(), "an item is queued after the stream became stuck; httpd runs nothing from here");
    peer_closes(fd); httpd_run_sessions();                 // httpd deletes A's session first: destroy(), the descriptor is free
    g_stuck_fd = -1;
    main_pass(es, 1, false);                               // the main loop sees fd_ == 0 while the item is still queued
    CHECK(es.count() == 1, "the dead object is not deleted while a queued item names it");
    int fd2; AsyncEventSourceResponse *c = open_events(es, &fd2);   // a new stream takes the same descriptor
    CHECK(fd2 == fd, "the new stream has the old descriptor");
    main_pass(es, 1, false);                               // the main loop runs before the item does
    CHECK(c != a, "the new object does not have the old object's address while the item is queued");
    httpd_run_work(); httpd_run_sessions();                // now the late item runs
    CHECK(sess_by_fd(fd2) != nullptr && !sess_by_fd(fd2)->eof, "the late item does not shut the new stream down");
    main_pass(es, 300);
    CHECK(es.count() == 1 && sess_by_fd(fd2) != nullptr, "the new stream lives on; the old object is gone");
    teardown(es);
    // the same with a plain client on the reused descriptor
    reset(); AsyncEventSource es2("/events", &g_ws);
    a = open_events(es2, &fd); main_pass(es2, 3); stall(es2, a, fd, true);
    for (int i = 0; i < 40 && g_work.empty(); i++) main_pass(es2, 1, false);
    peer_closes(fd); httpd_run_sessions(); g_stuck_fd = -1;
    int fd3 = plain_request();
    httpd_run_work(); httpd_run_sessions();
    CHECK(fd3 == fd && sess_by_fd(fd3) != nullptr && !sess_by_fd(fd3)->eof, "the late item does not shut a plain client on the reused descriptor down");
    teardown(es2);
  }
  if (!only || only == 3) {
    printf("case 3: the close item is lost, then refused\n");
    reset(); AsyncEventSource es("/events", &g_ws);
    int fd; AsyncEventSourceResponse *a = open_events(es, &fd); main_pass(es, 3);
    g_queue_lose = true; stall(es, a, fd, true); main_pass(es, 60);
    g_queue_lose = false; g_queue_full = true; main_pass(es, 200); g_queue_full = false;
    CHECK(sess_by_fd(fd) != nullptr && es.count() == 1, "while no item runs, the object stays and httpd holds the socket");
    main_pass(es, 400);
    CHECK(sess_by_fd(fd) == nullptr && es.count() == 0, "after a lost and a refused item the stream is still closed and deleted");
    teardown(es);
  }
  if (!only || only == 4) {
    printf("case 4: a GET /events on the httpd task while the main loop walks sessions_\n");
    reset(); AsyncEventSource es("/events", &g_ws);
    open_events(es); main_pass(es, 2); open_events(es); main_pass(es, 2);
    CHECK(es.count() == 2, "two streams");
    const auto *data_before = es.sessions_.data(); const size_t size_before = es.sessions_.size();
    bool changed_inside = false;
    g_in_send = [&] { open_events(es); changed_inside = es.sessions_.data() != data_before || es.sessions_.size() != size_before; };
    g_state_calls = 0;
    es.deferrable_send_state(nullptr, "state", nullptr);   // on main: the range-for goes on over freed storage (ASan)
    CHECK(!changed_inside, "the httpd task did not write sessions_");
    CHECK(g_state_calls == 2, "the walk visited the two streams it started with");
    main_pass(es, 2);
    CHECK(es.count() == 3, "the main loop took the third stream on its next pass");
    teardown(es);
  }

  if (!only || only == 5) {
    printf("case 5: Patch 4's refresh with Patch 7 (R14's host test of Patch 4): a delayed item, a refused retry, changed streams, a lost item\n");
    reset(); AsyncEventSource es("/events", &g_ws);
    int fa; open_events(es, &fa); main_pass(es, 3);
    g_rewrite = 0;
    // 5.1 a delayed item, then an accepted retry: the original runs late, the retry clears the mark
    for (int i = 0; i < 100 && g_work.empty(); i++) watched_pass(es);
    for (int i = 0; i < 140; i++) watched_pass(es);                        // 1.12 s: the retry is queued
    CHECK(g_work.size() == 2, "a delayed item is queued again after STREAM_LRU_LOST_MS");
    httpd_run_work();
    CHECK(s_stream_lru_pending.load() == 0, "the mark clears after both items ran");
    // 5.2 a delayed item, a retry that the queue refuses, then the streams change; the original runs last
    for (int i = 0; i < 100 && g_work.empty(); i++) watched_pass(es);
    for (int i = 0; i < 120; i++) watched_pass(es);                        // 0.96 s: just before the retry
    g_queue_full = true; for (int i = 0; i < 10; i++) watched_pass(es); g_queue_full = false;
    CHECK(g_work.size() == 1 && s_stream_lru_pending.load() != 0, "a refused retry leaves the original item queued and its mark set");
    peer_closes(fa); httpd_run_sessions();                                 // stream A ends: destroy(), its descriptor is free
    int fb; AsyncEventSourceResponse *b = open_events(es, &fb);            // stream B
    for (int i = 0; i < 60; i++) watched_pass(es);                         // 0.48 s, the original still queued
    httpd_run_work();
    CHECK(s_stream_lru_pending.load() == 0, "the mark clears after the original ran");
    // 5.3 the refresh goes on, with the new stream
    const int before = g_prom;
    for (int i = 0; i < 40; i++) { watched_pass(es); httpd_pass(); }
    CHECK(g_prom > before && s_stream_lru_n == 1 && s_stream_lru_fd[0] == fb && s_stream_lru_ctx[0] == b, "the refresh goes on with the new stream only");
    CHECK(es.count() == 1, "the ended stream's object is deleted once no item is queued");
    // 5.4 a lost item: queued again STREAM_LRU_LOST_MS later, then the mark clears
    for (int i = 0; i < 100 && !g_work.empty(); i++) { watched_pass(es); httpd_pass(); }
    g_queue_lose = true; for (int i = 0; i < 40 && s_stream_lru_pending.load() == 0; i++) watched_pass(es); g_queue_lose = false;
    CHECK(s_stream_lru_pending.load() != 0 && g_work.empty(), "an item is lost: its mark is set and nothing is queued");
    const int before_lost = g_prom;
    for (int i = 0; i < 160; i++) { watched_pass(es); httpd_pass(); }      // 1.28 s
    CHECK(g_prom > before_lost && s_stream_lru_pending.load() == 0, "a lost item is queued again and the mark clears");
    CHECK(g_rewrite == 0, "the lists are never rewritten while an accepted item can still read them");
    teardown(es);
  }
  printf(fails ? "T16_EVENT_STREAM FAIL (%d)\n" : "T16_EVENT_STREAM PASS: every case\n", fails);
  return fails ? 1 : 0;
}
