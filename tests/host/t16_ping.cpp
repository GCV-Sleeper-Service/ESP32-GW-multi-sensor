// R16 (v7.7.3.2) host test t16_ping (supplied test; do not change it). #278 (a timed-out cycle still records no sample): the real PingAdapter class (cut from firmware/core/ping-adapter.h) and SensorEntity, against a
// model of ESP-IDF 5.5.4's ping session (ping_sock.c 153-200, 328-358): the session's thread calls on_ping_end once after
// it leaves its loop, also when esp_ping_stop() ended the loop early; stop clears START only, delete clears INIT only.
// One thread; the scheduler is modelled in the stubs: xSemaphoreTake() with a token returns at once (same priority, no
// yield); without one it lets the session run, unless the script starves it; vTaskDelay() lets every old thread finish.
// Cases d-f pause an old session's callback inside it: that session runs on a thread of its own, which stops at a pause
// point (a stub call or a comparison of handles, after the compared values are read) and goes on only when the scheduler
// resumes it; one thread runs at any time. Each case is run once for every pause point the callback reaches.
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>
#include <atomic>
#include <cstddef>
#include <semaphore>
#include <thread>
#define ESP_LOGI(tag, ...) do { } while (0)
#define ESP_LOGE(tag, ...) do { } while (0)
#define ESP_LOGW(tag, fmt, ...) do { printf("   W: " fmt "\n", ##__VA_ARGS__); } while (0)
static const char *const TAG = "t";
static constexpr int HISTORY_POINTS_PER_SERIES = 96;
#include "t16_ping_types.inc"
static HistoryBuffer hb_ms, hb_pct;
static const MetricDef defs[2] = {{"ping_ms", "Ping", "ms", 0, true}, {"success_pct", "Success", "%", 0, true}};
static SensorEntity devices[1] = {{.id = "wan_ping", .name = "WAN", .category_id = 2, .adapter = "icmp_ping", .metric_defs = defs,
  .metric_states = {{NAN, 0, 0, false, 0, &hb_ms}, {NAN, 0, 0, false, 0, &hb_pct}, {NAN, 0, 0, false, 0, nullptr}, {NAN, 0, 0, false, 0, nullptr}},
  .metric_count = 2, .mac = nullptr, .last_rssi = 0, .last_seen_epoch = 0}};
// ---- FreeRTOS, lwIP, Wi-Fi stubs ----
typedef int BaseType_t; typedef uint32_t TickType_t; typedef uint32_t StackType_t;
#define pdTRUE 1
#define pdFALSE 0
#define pdMS_TO_TICKS(ms) (ms)
#define tskIDLE_PRIORITY 0
struct Sem { int tokens = 0; }; typedef Sem *SemaphoreHandle_t;
static void pause_point();   // cases d-f: where an old session's callback can stop (defined with the scenario below)
static Sem *g_sem = nullptr;
static bool g_defer_give = false, g_pending_give = false;   // case c: a give that lands after the adapter timed out
static Sem g_sem_pool[8]; static int g_sem_n = 0;   // the firmware never deletes its semaphore: static storage, so LeakSanitizer stays quiet
static SemaphoreHandle_t xSemaphoreCreateBinary() { g_sem = &g_sem_pool[g_sem_n++ % 8]; *g_sem = Sem{}; return g_sem; }
static void xSemaphoreGive(SemaphoreHandle_t s) { pause_point(); if (g_defer_give) { g_pending_give = true; return; } s->tokens = 1; }   // binary: a second give is lost
static TickType_t g_ticks = 0;   // the tick count: a take that times out and vTaskDelay() add their ticks
static TickType_t xTaskGetTickCount() { return g_ticks; }
static void (*g_task)(void *); static void *g_task_arg;
static void xTaskCreate(void (*fn)(void *), const char *, int, void *arg, int, void *) { g_task = fn; g_task_arg = arg; }
static unsigned uxTaskGetStackHighWaterMark(void *) { return 500; }
struct wifi_ap_record_t {}; static int esp_wifi_sta_get_ap_info(wifi_ap_record_t *) { return 0; }
#define ESP_OK 0
#define AF_INET 2
struct ip_addr_t { uint32_t a; }; struct in_addr_ { uint32_t s_addr; };
struct sockaddr { int x; }; struct sockaddr_in { int f; in_addr_ sin_addr; };
struct addrinfo { int ai_family; sockaddr *ai_addr; };
static sockaddr_in g_sa;
static int lwip_getaddrinfo(const char *, const char *, const addrinfo *, addrinfo **res) { static addrinfo ai; ai.ai_addr = (sockaddr *) &g_sa; *res = &ai; return 0; }
static void lwip_freeaddrinfo(addrinfo *) {}
#define ip4_addr_set_u32(dst, v) ((dst)->a = (v))
// ---- the ping session model ----
struct Session;
struct esp_ping_handle_t {   // a pointer, as in ESP-IDF; its comparison is a pause point
  Session *s = nullptr;
  esp_ping_handle_t() = default;
  esp_ping_handle_t(std::nullptr_t) {}
  esp_ping_handle_t(Session *p) : s(p) {}
};
static bool operator==(esp_ping_handle_t a, esp_ping_handle_t b) { const bool r = a.s == b.s; pause_point(); return r; }
struct esp_ping_config_t { ip_addr_t target_addr; uint32_t count, interval_ms, timeout_ms, task_stack_size, task_prio; };
#define ESP_PING_DEFAULT_CONFIG() esp_ping_config_t{}
struct esp_ping_callbacks_t { void (*on_ping_success)(esp_ping_handle_t, void *); void (*on_ping_timeout)(esp_ping_handle_t, void *);
  void (*on_ping_end)(esp_ping_handle_t, void *); void *cb_args; };
enum { ESP_PING_PROF_TIMEGAP, ESP_PING_PROF_REQUEST, ESP_PING_PROF_REPLY };
struct Session { esp_ping_callbacks_t cb; uint32_t count; bool start = false, init = true, notified = false, ended = false;
  bool held = false;                       // cases d-f: the session runs on its own thread
  uint32_t transmitted = 0, received = 0, elapsed = 0, answers = 3, rtt = 20; };
static std::vector<Session *> g_sessions;   // the threads that still live
static Session *g_last = nullptr;
static int g_cycle = 0, g_cycles = 0, g_starve_cycle = -1, g_late_cycle = -1, g_race_cycle = -1, g_old_cycle = -1;
static int esp_ping_new_session(const esp_ping_config_t *cfg, const esp_ping_callbacks_t *cbs, esp_ping_handle_t *hdl) {
  auto *s = new Session; s->cb = *cbs; s->count = cfg->count; g_sessions.push_back(s); g_last = s; *hdl = s;
  if (g_cycle == g_old_cycle) { s->answers = 2; s->rtt = 500; }   // cases d-f: the old session's own results, 2 of 3 in 500 ms
  return ESP_OK; }
static void esp_ping_start(esp_ping_handle_t h) { auto *s = h.s; s->start = true; s->notified = true; }
static void esp_ping_stop(esp_ping_handle_t h) { h.s->start = false; }
static void esp_ping_delete_session(esp_ping_handle_t h) { h.s->init = false; }
static void esp_ping_get_profile(esp_ping_handle_t h, int what, void *out, size_t) { auto *s = h.s; pause_point();
  *(uint32_t *) out = what == ESP_PING_PROF_TIMEGAP ? s->elapsed : what == ESP_PING_PROF_REQUEST ? s->transmitted : s->received; }
// ---- cases d-f: the old session's thread, paused at its k-th pause point inside one kind of callback ----
enum In { IN_NONE, IN_SUCCESS, IN_END };
static thread_local bool t_old = false;     // this thread is the old session's
static In g_in = IN_NONE, g_pause_in = IN_NONE;
static int g_pause_at = 0, g_points = 0;
static bool g_paused = false;
static std::binary_semaphore g_to_main{0}, g_to_old{0};
static std::thread g_old;
static void pause_point() {
  if (!t_old || g_in != g_pause_in || ++g_points != g_pause_at) return;
  g_paused = true; g_to_main.release(); g_to_old.acquire();
}
// the session's thread runs: the loop of ping_sock.c 170-186 while START is set, then on_ping_end (191-193)
static void session_thread_run(Session *s) {
  if (!s->notified || s->ended || (s->held && !t_old)) return;
  while (s->start && s->transmitted < s->count) {
    s->transmitted++;
    if (s->transmitted <= s->answers) {
      s->received++; s->elapsed = s->rtt;
      if (t_old) g_in = IN_SUCCESS;
      s->cb.on_ping_success(s, s->cb.cb_args);
    } else { s->elapsed = 3000; s->cb.on_ping_timeout(s, s->cb.cb_args); }
    g_in = IN_NONE;
  }
  s->ended = true;
  if (t_old) g_in = IN_END;
  s->cb.on_ping_end(s, s->cb.cb_args);
  g_in = IN_NONE;
}
static void old_start(Session *s) {   // runs the old session until it pauses or ends
  s->held = true; g_paused = false;
  g_old = std::thread([s] { t_old = true; session_thread_run(s); g_to_main.release(); });
  g_to_main.acquire();
  if (!g_paused) g_old.join();
}
static void old_resume() {            // the paused session goes on to its end
  if (!g_old.joinable()) return;
  g_to_old.release(); g_to_main.acquire(); g_old.join();
}
enum Mode { OLD_NONE, OLD_AFTER_START, OLD_AFTER_NEW_END, OLD_BEFORE_NEW_END };
static Mode g_mode = OLD_NONE;
static bool g_resumed = false, g_overrun = false, g_old_flags = false;
static int g_wait_cycle = -1;
static TickType_t g_wait_start = 0;
static Session *g_starved = nullptr;
struct Done {};
static BaseType_t xSemaphoreTake(SemaphoreHandle_t s, TickType_t ticks) {
  if (ticks != 0) {                                          // a cycle waits 15 s in all, from its first wait on
    if (g_wait_cycle != g_cycle) { g_wait_cycle = g_cycle; g_wait_start = g_ticks; }
    if (g_ticks + ticks > g_wait_start + 15000) g_overrun = true;
  }
  if (s->tokens) { s->tokens = 0; return pdTRUE; }          // a token: returns at once, nothing else runs
  if (ticks == 0) return pdFALSE;
  if (g_cycle == g_starve_cycle) { g_starved = g_last; g_ticks += ticks; return pdFALSE; }   // the session's thread is starved for 15 s
  if (g_cycle == g_race_cycle) {   // case c: on_ping_end passes its tests in time, its give lands after the 15 s
    g_defer_give = true; session_thread_run(g_last); g_defer_give = false; g_ticks += ticks; return pdFALSE;
  }
  if (g_cycle == g_old_cycle) {    // cases d-f: the old session stops at its pause point; this cycle times out
    old_start(g_last);
    if (s->tokens) { s->tokens = 0; return pdTRUE; }
    g_ticks += ticks; return pdFALSE;
  }
  if (g_cycle == g_old_cycle + 1 && !g_resumed && g_paused) {   // the next cycle, after its reset, drain and start
    g_resumed = true;
    if (g_mode == OLD_AFTER_START) { g_ticks += 4000; old_resume(); }   // d: the old token lands 4 s into this wait
    else if (g_mode == OLD_AFTER_NEW_END) { session_thread_run(g_last); old_resume(); }   // e: new give, then old
    else if (g_mode == OLD_BEFORE_NEW_END) { old_resume(); session_thread_run(g_last); }  // e: old give, then new
    if (s->tokens) { s->tokens = 0; return pdTRUE; }
  }
  if (g_starved != nullptr && g_cycle == g_late_cycle) {    // case b: the old thread runs first, while this cycle waits
    session_thread_run(g_starved);
    if (s->tokens) { s->tokens = 0; return pdTRUE; }
  }
  session_thread_run(g_last);
  if (s->tokens) { s->tokens = 0; return pdTRUE; }
  g_ticks += ticks; return pdFALSE;
}
static void vTaskDelay(TickType_t ticks) {                  // 60 s: every runnable thread runs
  g_ticks += ticks;
  if (g_cycle == g_old_cycle) g_old_flags = !devices[0].metric_states[0].valid && !devices[0].metric_states[1].valid;
  if (g_pending_give) { g_pending_give = false; g_sem->tokens = 1; }
  for (auto *s : g_sessions) {
    if (s == g_starved && g_late_cycle >= 0 && !s->ended && g_cycle < g_late_cycle) continue;  // still starved (case b)
    session_thread_run(s);
  }
  if (++g_cycle >= g_cycles) throw Done{};
}
#define PING_DEVICE_INDEX 0
static volatile uint32_t g_ping_stack_watermark_bytes = 0;
#include "t16_ping_class.inc"                                // REAL: class PingAdapter
struct Result { int pct_samples; float pct_mean; int ms_samples; float ms_mean; };
static Result run(int cycles, int starve_cycle, int late_cycle, int race_cycle = -1) {
  g_race_cycle = race_cycle; g_pending_give = false; g_resumed = false; g_overrun = false; g_old_flags = false;
  g_wait_cycle = -1; g_ticks = 0; g_points = 0; g_paused = false;
  devices[0].metric_states[0] = {NAN, 0, 0, false, 0, &hb_ms}; devices[0].metric_states[1] = {NAN, 0, 0, false, 0, &hb_pct};
  for (Session *s : g_sessions) delete s;
  g_sessions.clear(); g_cycle = 0; g_cycles = cycles; g_starve_cycle = starve_cycle; g_late_cycle = late_cycle; g_starved = nullptr;
  PingAdapter pa; pa.start(0, "example.invalid");
  try { g_task(g_task_arg); } catch (Done &) {}
  old_resume();
  auto &ms = devices[0].metric_states[0]; auto &pct = devices[0].metric_states[1];
  return {pct.sample_count, pct.sample_count ? pct.accumulator / pct.sample_count : NAN, ms.sample_count,
          ms.sample_count ? ms.accumulator / ms.sample_count : NAN};
}
// cases d-f: cycle 1's session is the old one; it stops at its k-th pause point inside one kind of callback, cycle 1
// times out, and the old session goes on in cycle 2 as the mode says. Each pause point it reaches is one run. Every run
// must give what cycles without the old session give: 15 samples of 100 % and of 20 ms, both metrics invalid after
// cycle 1, and no wait of cycle 2 past its 15 s.
static bool run_paused(const char *name, const char *what, In in, Mode mode) {
  bool ok = true; int runs = 0;
  for (int k = 1; ; k++) {
    g_old_cycle = 1; g_pause_in = in; g_pause_at = k; g_mode = mode;
    Result r = run(16, -1, -1);
    const bool paused = g_paused;
    g_old_cycle = -1; g_pause_in = IN_NONE; g_pause_at = 0; g_mode = OLD_NONE;
    if (!paused) break;   // the callback has fewer pause points
    runs++;
    printf("case %s, pause point %d: success_pct samples %d, mean %.1f %%; ping_ms samples %d, mean %.1f ms%s%s\n", name, k,
           r.pct_samples, r.pct_mean, r.ms_samples, r.ms_mean, g_old_flags ? "" : "; cycle 1 left a metric valid",
           g_overrun ? "; cycle 2 waited past its 15 s" : "");
    if (!(r.pct_samples == 15 && r.pct_mean == 100.0f && r.ms_samples == 15 && r.ms_mean == 20.0f && g_old_flags && !g_overrun)) {
      printf("FAIL: case %s: %s (pause point %d)\n", name, what, k); ok = false;
    }
  }
  if (runs == 0) { printf("FAIL: case %s: the old callback reached no pause point\n", name); ok = false; }
  return ok;
}
int main() {
  int fails = 0;
  // a: 1 good cycle, 1 starved cycle (its thread ends during the 60 s sleep), 14 good cycles: every ping answered
  Result a = run(16, 1, -1);
  printf("case a: success_pct samples %d, mean %.1f %%; ping_ms samples %d\n", a.pct_samples, a.pct_mean, a.ms_samples);
  if (!(a.pct_samples == 15 && a.pct_mean == 100.0f && a.ms_samples == 15)) { printf("FAIL: case a: after one starved cycle the later cycles do not record their own pings (want 15 samples of 100 %%; the timed-out cycle records nothing)\n"); fails++; }
  // b: the starved thread runs again only while cycle 3 waits for its own session (starved longer than 60 s)
  Result b = run(16, 1, 3);
  printf("case b: success_pct samples %d, mean %.1f %%; ping_ms samples %d\n", b.pct_samples, b.pct_mean, b.ms_samples);
  if (!(b.pct_samples == 15 && b.pct_mean == 100.0f && b.ms_samples == 15)) { printf("FAIL: case b: a late on_ping_end of an old session changed a later cycle's result\n"); fails++; }
  // c: the session ends in time, but its on_ping_end gives the token only after the adapter timed out
  Result c = run(16, -1, -1, 1);
  printf("case c: success_pct samples %d, mean %.1f %%; ping_ms samples %d\n", c.pct_samples, c.pct_mean, c.ms_samples);
  if (!(c.pct_samples == 15 && c.pct_mean == 100.0f && c.ms_samples == 15)) { printf("FAIL: case c: a token given after the time-out changed a later cycle's result\n"); fails++; }
  // d: an old on_ping_end that passed its test in time goes on after the next cycle's drain and start
  if (!run_paused("d", "an old on_ping_end that went on after the next cycle's drain and start changed its result", IN_END, OLD_AFTER_START)) fails++;
  // e: the old and the new on_ping_end both give before the take: one token (binary), in both orders
  if (!run_paused("e", "an old give coalesced with the new one changed the new cycle's result", IN_END, OLD_AFTER_NEW_END)) fails++;
  if (!run_paused("e2", "an old give coalesced with the new one changed the new cycle's result", IN_END, OLD_BEFORE_NEW_END)) fails++;
  // f: an old on_ping_success that passed its test in time goes on after the next cycle's reset
  if (!run_paused("f", "an old on_ping_success that went on after the next cycle's reset changed its result", IN_SUCCESS, OLD_AFTER_START)) fails++;
  for (Session *s : g_sessions) delete s;
  g_sessions.clear();
  printf(fails ? "T16_PING FAIL (%d)\n" : "T16_PING PASS: every case\n", fails);
  return fails ? 1 : 0;
}
