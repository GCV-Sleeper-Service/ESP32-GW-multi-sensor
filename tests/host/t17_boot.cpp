// Host test t17_boot (R17, v7.7.3.3): the real register_history_handler() on ESP-IDF's own NVS, for a history partition that
// holds: v3 only; v3 with v2 rings; keys of the engine before v7.7.2.2; nothing; a newer NVS version. After the boot it
// checks the restored RAM, that nothing in flash changed, both the export and the first hourly save, a delete of one device
// (with its ring keys and the key count of ?keys=<device>), an import and the delete of everything.
// Every boot runs in a process of its own (fork), so the firmware's RAM is fresh each time and only the flash stays.
// Real code: data-model.h, nvs-persistence.h, deferred-management.h and registration.h, included whole; the storage-stats
// handler of web-handler.h (t17_boot_cut.py); ESP-IDF's components/nvs_flash. Stubs: FreeRTOS, the clock, the web server,
// and a flash in RAM (nvs/flash.cpp). Run it with run-boot-test.sh.
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <functional>
#include <map>
#include <memory>
#include <new>
#include <string>
#include <sys/socket.h>   // shutdown() of finalize_chunked_response_()
#include <sys/wait.h>
#include <unistd.h>
#include <vector>
#include "esp_err.h"
#include "esp_http_server.h"
#include "esp_partition.h"
#include "esp_rom_crc.h"
#include "flash.h"
#include "nvs.h"
#include "nvs_flash.h"

// ── What the test expects of a ring's points: the history reader does not serve them ──
static constexpr bool RING_POINTS_SERVED = false;

// ── Stubs ──
#undef ESP_LOGE
#undef ESP_LOGW
#undef ESP_LOGI
#undef ESP_LOGD
static bool g_verbose = getenv("T17_VERBOSE") != nullptr;
__attribute__((format(printf, 2, 3))) static void log_line(char level, const char *fmt, ...) {
  if (!g_verbose) return;
  va_list ap; va_start(ap, fmt); std::printf("    %c ", level); std::vprintf(fmt, ap); std::printf("\n"); va_end(ap);
}
#define ESP_LOGE(tag, ...) log_line('E', __VA_ARGS__)
#define ESP_LOGW(tag, ...) log_line('W', __VA_ARGS__)
#define ESP_LOGI(tag, ...) log_line('I', __VA_ARGS__)
#define ESP_LOGD(tag, ...) log_line('D', __VA_ARGS__)
#define ESP_ERR_HTTPD_RESP_SEND 0xb007
#define pdMS_TO_TICKS(ms) (ms)
#define pdTRUE 1
#define pdPASS 1
#define portMAX_DELAY 0xffffffffu
#define portMUX_INITIALIZER_UNLOCKED 0
#define portENTER_CRITICAL(mux) do { (void) (mux); } while (0)
#define portEXIT_CRITICAL(mux) do { (void) (mux); } while (0)
typedef int portMUX_TYPE;
typedef int BaseType_t;
typedef uint8_t StackType_t;
typedef uint32_t TickType_t;
typedef void *SemaphoreHandle_t;
typedef void (*TaskFunction_t)(void *);
static uint32_t g_now = 0;   // the wall clock; 0: not set yet
static time_t t17_time(time_t *) { return (time_t) g_now; }
static int64_t esp_timer_get_time() { static int64_t us = 0; return us += 1500; }
static bool g_lock_held = false;
static SemaphoreHandle_t xSemaphoreCreateMutex() { return (SemaphoreHandle_t) &g_lock_held; }
static int xSemaphoreTake(SemaphoreHandle_t, TickType_t wait) {
  if (!g_lock_held) { g_lock_held = true; return pdTRUE; }
  if (wait != 0) { std::printf("FAIL: a task waits for ever for the v3 lock\n"); std::exit(1); }
  return 0;
}
static int xSemaphoreGive(SemaphoreHandle_t) { g_lock_held = false; return pdTRUE; }
struct Task { TaskFunction_t fn; void *arg; std::string name; };
static std::vector<Task> g_tasks;
static BaseType_t xTaskCreate(TaskFunction_t fn, const char *name, uint32_t, void *arg, int, void *) { g_tasks.push_back({fn, arg, name}); return pdPASS; }
static void vTaskDelete(void *) {}
static uint32_t uxTaskGetStackHighWaterMark(void *) { return 4096; }
static void esp_restart() {}
struct AppStub {
  struct Scheduler {
    std::vector<std::function<void()>> due;
    void set_timeout(void *, const char *, uint32_t, std::function<void()> f) { due.push_back(std::move(f)); }
  } scheduler;
  void feed_wdt() {}
};
static AppStub App;
static void vTaskDelay(TickType_t) {   // while a task waits, the main loop runs what was scheduled on it
  auto due = std::move(App.scheduler.due);
  App.scheduler.due.clear();
  for (auto &f : due) f();
}
static int run_tasks() {
  int n = 0;
  while (!g_tasks.empty()) { const Task t = g_tasks.front(); g_tasks.erase(g_tasks.begin()); t.fn(t.arg); n++; }
  return n;
}
struct AsyncWebParameter { std::string v; const std::string &value() const { return v; } };
struct AsyncWebServerResponse { int code; std::string body; };
struct AsyncWebServerRequest {
  httpd_req_t raw;
  std::string keys;
  AsyncWebParameter param;
  std::unique_ptr<AsyncWebServerResponse> resp;
  int status = 0;
  bool hasParam(const char *name) const { return !keys.empty() && std::strcmp(name, "keys") == 0; }
  AsyncWebParameter *getParam(const char *) { param.v = keys; return &param; }
  operator httpd_req_t *() { return &raw; }
  AsyncWebServerResponse *beginResponse(int code, const char *, const std::string &body) { resp.reset(new AsyncWebServerResponse{code, body}); return resp.get(); }
  void send(AsyncWebServerResponse *r) { status = r->code; }
};

#define time t17_time
#include "firmware/core/data-model.h"
#include "firmware/core/nvs-persistence.h"
#include "firmware/core/deferred-management.h"
class HistoryWebHandler {
 public:
  HistoryWebHandler(std::string, std::string, std::string) {}
  bool authenticate_management_(AsyncWebServerRequest *) const { return true; }
  void add_common_headers_(AsyncWebServerResponse *) const {}
  void send_json_error_(AsyncWebServerRequest *request, int code, const char *, int = 0) const { request->status = code; }
#include "t17_boot_handler.inc"
};
namespace esphome { namespace web_server_base {
struct WebServerBase { HistoryWebHandler *handler = nullptr; int added = 0; void add_handler(HistoryWebHandler *h) { handler = h; added++; } };
} }
#include "firmware/core/registration.h"
#undef time

// ── The checks ──
static int g_wrong = 0;
static std::string g_case;
__attribute__((format(printf, 2, 3))) static void check(bool good, const char *fmt, ...) {
  char text[240]; va_list ap; va_start(ap, fmt); std::vsnprintf(text, sizeof(text), fmt, ap); va_end(ap);
  if (good && !g_verbose) return;
  std::printf("%s [%s] %s\n", good ? "ok:  " : "FAIL:", g_case.c_str(), text);
  if (!good) g_wrong++;
}
// Runs `body` in a process of its own: a boot, or a tool that prepares or reads the flash.
static void in_process(const std::string &name, const std::function<void()> &body) {
  g_case = name;
  std::fflush(stdout);
  const pid_t pid = fork();
  if (pid == 0) {
    g_wrong = 0;
    nvs_flash_init_partition("nvs");   // ESPHome's preferences start the default partition before any handler
    body();
    std::fflush(stdout);
    std::exit(g_wrong != 0);
  }
  int status = 0;
  waitpid(pid, &status, 0);
  if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) g_wrong++;
  if (!WIFEXITED(status)) std::printf("FAIL: [%s] the process ended with signal %d\n", name.c_str(), WTERMSIG(status));
}

// ── The model: what the store must hold ──
typedef std::map<uint32_t, float> Series;
typedef std::map<std::string, std::string> Keys;   // every key of the history namespace with its bytes
static constexpr uint32_t W = 21600;
static constexpr uint32_t START = 1797465600u / W * W;   // 2026-12-17, a window's start
static constexpr int HOURS = 9 * 24 + 4;                 // 36 full windows and a partial one
static constexpr uint32_t LAST = START + 3600u * HOURS - 900;
static constexpr int RING_SLOTS = 24;
static float value_of(int p, int row, uint32_t epoch) { return (float) ((epoch / 900) % 97) * 0.25f + 100.0f * p + 1000.0f * row; }
static Series series(int p, int row, uint32_t from, uint32_t to) {
  Series s;
  for (uint32_t t = from; t <= to; t += 900) s[t] = value_of(p, row, t);
  return s;
}
// The hourly points of a ring: the hours before v3 begins, and for wan_ping (as on .184) the first windows of v3 itself, with
// another value, so that the export shows which store won.
static uint32_t ring_from(int p) { return p == 3 ? START - 8 * 3600u : START - 40 * 3600u; }
static int ring_first_slot(int p) { return p == 1 ? 10 : 0; }   // first_floor: a delete that was cut has erased ten slots
static float ring_value(int p, int row, uint32_t epoch) { return value_of(p, row, epoch) + 0.5f; }
static Series with_ring(Series v3, int p, int row) {
  for (uint32_t t = ring_from(p) + ring_first_slot(p) * 3600u; t < ring_from(p) + RING_SLOTS * 3600u; t += 900) v3.emplace(t, ring_value(p, row, t));   // v3 wins
  return v3;
}

// The formats of the stores that v7.7.3.3 no longer knows, written out here (v7.7.3.2, data-model.h and nvs-persistence.h).
struct RingMeta { uint32_t magic = 0x44485632UL; uint16_t version = 1, metric_count = 2, points = 4, max_slots = RING_SLOTS, valid = RING_SLOTS, next = 0, last_slot = RING_SLOTS - 1, reserved = 0; uint32_t last_epoch = 0; char id[33] = {}; uint8_t tail[3] = {}; };
struct RingSegment { uint32_t magic = 0x44485632UL; uint16_t version = 1, metric_count = 2, points = 4, reserved = 0; uint32_t saved = 0, first = 0, last = 0; uint16_t counts[6] = {4, 4, 0, 0, 0, 0}; HistEntry data[6][4] = {}; };
static_assert(sizeof(RingMeta) == 60 && sizeof(RingSegment) == 228, "the blobs of a v2 ring");
static uint32_t id_hash(const char *id) { uint32_t h = 0x811c9dc5u; for (; *id; id++) { h ^= (uint8_t) *id; h *= 16777619u; } return h; }

// `start`: a tool of the test starts the partition itself. After a boot the test never does: only the firmware may.
static nvs_handle_t open_store(nvs_open_mode_t mode, bool start) {
  if (start && nvs_flash_init_partition("history") != ESP_OK) { std::printf("FAIL: the test cannot start the partition\n"); std::exit(1); }
  nvs_handle_t h = 0;
  const esp_err_t err = nvs_open_from_partition("history", HISTORY_NAMESPACE, mode, &h);
  check(err == ESP_OK || err == ESP_ERR_NVS_NOT_FOUND, "the test opens the store: 0x%x", err);
  return err == ESP_OK ? h : 0;
}
static Keys read_keys(bool start = false) {
  Keys keys;
  const nvs_handle_t h = open_store(NVS_READONLY, start);
  if (h == 0) return keys;
  nvs_iterator_t it = nullptr;
  std::vector<std::string> names;
  for (esp_err_t err = nvs_entry_find("history", HISTORY_NAMESPACE, NVS_TYPE_ANY, &it); err == ESP_OK; err = nvs_entry_next(&it)) {
    nvs_entry_info_t info; nvs_entry_info(it, &info); names.push_back(info.key);
  }
  nvs_release_iterator(it);
  for (const auto &name : names) {
    size_t size = 0; nvs_get_blob(h, name.c_str(), nullptr, &size);
    std::string bytes(size, '\0'); nvs_get_blob(h, name.c_str(), bytes.data(), &size);
    keys[name] = bytes;
  }
  nvs_close(h);
  return keys;
}
static int count_keys(const Keys &keys, const char *prefix, const char *id = nullptr) {
  char want[24]; std::snprintf(want, sizeof(want), id == nullptr ? "%s" : "%s_%08x", prefix, id == nullptr ? 0u : (unsigned) id_hash(id));
  int n = 0;
  for (const auto &kv : keys) n += kv.first.rfind(want, 0) == 0;
  return n;
}
static Keys without_device(Keys keys, const char *id) {
  char hash[16]; std::snprintf(hash, sizeof(hash), "_%08x", (unsigned) id_hash(id));
  for (auto it = keys.begin(); it != keys.end();) it = it->first.find(hash) == 2 ? keys.erase(it) : std::next(it);
  return keys;
}
// A map in shared memory cannot cross the fork: the keys before the boot go through a file.
static std::string g_keys_file;
static void save_keys(const Keys &keys) {
  FILE *f = std::fopen(g_keys_file.c_str(), "wb");
  for (const auto &kv : keys) { const uint32_t n[2] = {(uint32_t) kv.first.size(), (uint32_t) kv.second.size()}; std::fwrite(n, 4, 2, f); std::fwrite(kv.first.data(), 1, n[0], f); std::fwrite(kv.second.data(), 1, n[1], f); }
  std::fclose(f);
}
static Keys saved_keys() {
  Keys keys; uint32_t n[2];
  FILE *f = std::fopen(g_keys_file.c_str(), "rb");
  while (std::fread(n, 4, 2, f) == 2) {
    std::string k(n[0], '\0'), v(n[1], '\0');
    if (std::fread(k.data(), 1, n[0], f) != n[0] || std::fread(v.data(), 1, n[1], f) != n[1]) std::exit(1);
    keys[k] = v;
  }
  std::fclose(f);
  return keys;
}

// ── The stores ──
static void add_hour(uint32_t first) {
  for (int p = 0; p < PERSIST_DEVICE_COUNT; p++) for (int k = 0; k < 2; k++) for (uint32_t t = first; t < first + 3600; t += 900)
    dev_row_buffer_(find_device_index_(PERSIST_DEVICE_IDS[p]), k)->add(t, value_of(p, k, t));
  g_now = first + 3600 + 600;   // the hourly save runs at minute 10
}
static void build_v3() {   // by the firmware's own hourly save, with a start of the partition that the boot under test does not see
  flash_setup();
  in_process("build v3", [] {
    nvs_flash_init_partition("history");
    restore_all_devices_v3();
    for (int h = 0; h < HOURS; h++) { add_hour(START + 3600u * h); persist_all_devices_v3(g_now); }
    for (int p = 0; p < PERSIST_DEVICE_COUNT; p++) check(dev3_status_get_(p).writes_ok == (uint32_t) HOURS, "%s: %u hourly saves written", PERSIST_DEVICE_IDS[p], (unsigned) dev3_status_get_(p).writes_ok);
  });
}
static void put(nvs_handle_t h, const char *key, const void *data, size_t size) { if (nvs_set_blob(h, key, data, size) != ESP_OK) { std::printf("FAIL: the test cannot write %s\n", key); std::exit(1); } }
static void add_rings() {
  in_process("build rings", [] {
    const nvs_handle_t h = open_store(NVS_READWRITE, true);
    for (int p = 0; p < PERSIST_DEVICE_COUNT; p++) {
      char key[16];
      for (int s = ring_first_slot(p); s < RING_SLOTS; s++) {
        RingSegment seg;
        const uint32_t first = ring_from(p) + 3600u * s;
        for (int k = 0; k < 2; k++) for (int i = 0; i < 4; i++) seg.data[k][i] = {first + 900u * i, ring_value(p, k, first + 900u * i)};
        seg.first = first; seg.last = first + 2700; seg.saved = first + 4200;
        std::snprintf(key, sizeof(key), "ds_%08x_%03x", (unsigned) id_hash(PERSIST_DEVICE_IDS[p]), s);
        put(h, key, &seg, sizeof(seg));
      }
      RingMeta meta;
      meta.last_epoch = ring_from(p) + 3600u * RING_SLOTS - 900;
      std::strcpy(meta.id, PERSIST_DEVICE_IDS[p]);
      std::snprintf(key, sizeof(key), "dm_%08x", (unsigned) id_hash(PERSIST_DEVICE_IDS[p]));
      put(h, key, &meta, sizeof(meta));
    }
    const uint32_t done[12] = {0x44485633UL, 0x00020001UL, START, START + 60, 1080};   // m3_mig, state done
    put(h, "m3_mig", done, sizeof(done));
    nvs_commit(h); nvs_close(h);
  });
}
static void add_old_keys() {   // hist_meta and 40 segments of the engine before v7.7.2.2; a migration that was cut
  in_process("build old keys", [] {
    const nvs_handle_t h = open_store(NVS_READWRITE, true);
    uint8_t blob[240];
    for (int s = 0; s < 40; s++) {
      std::memset(blob, s + 1, sizeof(blob));
      char key[16]; std::snprintf(key, sizeof(key), "seg_%03d", s);
      put(h, key, blob, sizeof(blob));
    }
    const uint32_t meta[6] = {0x48535636UL, 0x00030001UL, 1080, 40, 40, START - 3600};
    put(h, "hist_meta", meta, sizeof(meta));
    const uint32_t running[12] = {0x44485633UL, 0x00010001UL, START};   // m3_mig, state running
    put(h, "m3_mig", running, sizeof(running));
    nvs_commit(h); nvs_close(h);
  });
}
static void newer_version() {   // every page header of the history partition gets the next version number and a right CRC
  int pages = 0;
  for (uint32_t off = 0; off < HISTORY_BYTES; off += 4096) {
    uint8_t *page = g_flash->bytes + off;
    uint32_t state; std::memcpy(&state, page, 4);
    if (state == 0xFFFFFFFFu) continue;
    page[8] = 0xFD;
    const uint32_t crc = esp_rom_crc32_le(0xffffffff, page + 4, 24);
    std::memcpy(page + 28, &crc, 4);
    pages++;
  }
  g_case = "newer NVS version"; check(pages > 10, "%d pages carry a newer version", pages);
}
static void remember_keys() { in_process("read the keys", [] { save_keys(read_keys(true)); }); }

// ── The boot and what follows ──
static esphome::web_server_base::WebServerBase g_web;
static void boot(uint32_t now) {
  g_now = now;
  g_flash->writes = g_flash->erases = 0;
  register_history_handler(&g_web, std::string(8, 'u').c_str(), std::string(12, 'p').c_str(), "v7.7.3.3");
  check(g_web.added == 1, "the handler is registered once");
  check(g_flash->writes == 0 && g_flash->erases == 0, "the boot writes nothing: %ld writes, %ld erases", g_flash->writes, g_flash->erases);
  check(g_tasks.empty(), "the boot starts no task");
}
static Series history(int p, int row, int *sent) {
  Series s;
  const int di = find_device_index_(PERSIST_DEVICE_IDS[p]);
  *sent = dev_stream_history_(di, row, 0, false, [](void *ctx, const HistEntry &e) { ((Series *) ctx)->emplace(e.epoch, e.value); return true; }, &s);
  return s;
}
static void check_history(const char *when, bool rings, uint32_t to, bool after_delete = false) {
  for (int p = 0; p < PERSIST_DEVICE_COUNT; p++) for (int k = 0; k < 2 && !(after_delete && (p == 1 || p == 3)); k++) {
    Series want = series(p, k, START, to);
    if (rings && RING_POINTS_SERVED) want = with_ring(want, p, k);
    int sent = 0;
    const Series have = history(p, k, &sent);
    check(sent == (int) have.size() && have == want, "%s: the export of %s/%d has %d points (%zu wanted), each with its value", when, PERSIST_DEVICE_IDS[p], k, sent, want.size());
  }
}
static void check_ram(const char *when, uint32_t last) {
  for (int p = 0; p < PERSIST_DEVICE_COUNT; p++) for (int k = 0; k < 2; k++) {
    const HistoryBuffer *b = dev_row_buffer_(find_device_index_(PERSIST_DEVICE_IDS[p]), k);
    bool good = b->count() == HistoryBuffer::CAP;
    for (int i = 0; good && i < b->count(); i++) { const uint32_t t = last - 900u * (b->count() - 1 - i); good = b->at_logical(i).epoch == t && b->at_logical(i).value == value_of(p, k, t); }
    check(good, "%s: RAM of %s/%d holds the newest %d points (%d there)", when, PERSIST_DEVICE_IDS[p], k, HistoryBuffer::CAP, b->count());
  }
}
static std::string storage_stats(const char *when) {
  AsyncWebServerRequest request;
  g_web.handler->handle_storage_stats_(&request);
  const size_t at = request.raw.wire.find("\r\n\r\n");
  const std::string body = at == std::string::npos ? "" : request.raw.wire.substr(at + 4);
  std::printf("JSON [%s, %s] %s\n", g_case.c_str(), when, body.c_str());
  return body;
}
static Dev3KeyCount count_route(int p) {   // GET /api/storage-stats?keys=<device>
  AsyncWebServerRequest request;
  request.keys = PERSIST_DEVICE_IDS[p];
  g_web.handler->handle_storage_stats_(&request);
  check(request.status == 202, "?keys=%s is accepted: %d", PERSIST_DEVICE_IDS[p], request.status);
  run_tasks();
  return dev3_keys_get_();
}
static void check_delete(int p, bool rings) {
  const char *id = PERSIST_DEVICE_IDS[p];
  Keys before;
  {
    const Dev3KeyCount c = count_route(p);
    check(c.state == DEV3_CNT_DONE && c.d3 == 37 && c.m3 == 1 && c.ds == (rings ? RING_SLOTS - ring_first_slot(p) : 0) && c.dm == (rings ? 1 : 0),
          "the key count of %s before the delete: d3 %u, ds %u, dm %u, m3 %u", id, (unsigned) c.d3, (unsigned) c.ds, (unsigned) c.dm, (unsigned) c.m3);
    before = read_keys();
  }
  const uint8_t admit = dev3_delete_admit_(p);
  check(admit == DEV3_ADMIT_OK, "a delete of %s is admitted: %u", id, (unsigned) admit);
  if (admit != DEV3_ADMIT_OK) return;
  schedule_delete_data_(p);
  run_tasks();
  const Dev3DeleteStatus del = dev3_delete_get_(nullptr);
  const Keys after = read_keys();
  check(del.state == DEV3_DEL_DONE && del.failed == 0, "the delete of %s ends '%s', %u keys erased", id, dev3_delete_state_name_(del.state), (unsigned) del.erased);
  check(count_keys(after, "d3", id) == 0 && count_keys(after, "m3", id) == 0, "no v3 key of %s is left", id);
  check(count_keys(after, "ds", id) == 0 && count_keys(after, "dm", id) == 0, "no ring key of %s is left", id);
  check(after == without_device(before, id), "every other key is as it was: %zu keys", after.size());
  const Dev3KeyCount c = count_route(p);
  check(c.state == DEV3_CNT_DONE && c.d3 + c.ds + c.dm + c.m3 == 0, "the key count of %s after the delete is 0", id);
  int sent = 0;
  history(p, 0, &sent);
  check(sent == 0, "the export of %s is empty: %d points", id, sent);
  storage_stats("after a delete");
}
static void check_import(int p) {   // the way back after a delete: an import of the first metric's points
  const char *id = PERSIST_DEVICE_IDS[p];
  int sent = 0;
  const int di = find_device_index_(id), row = dev3_row_of_metric_(di, 0);
  const uint8_t import = dev3_import_admit_(p, 0, row);
  check(import == DEV3_ADMIT_OK, "an import of %s is admitted: %u", id, (unsigned) import);
  if (import != DEV3_ADMIT_OK) return;
  const uint32_t session = dev3_import_get_(nullptr, nullptr).session;
  std::string data;
  for (const auto &kv : series(p, 0, START, START + 47 * 900)) { char point[40]; std::snprintf(point, sizeof(point), "%s%u,%.2f", data.empty() ? "" : ";", (unsigned) kv.first, kv.second); data += point; }
  int queued = 0;
  const uint8_t push = dev3_import_push_(session, data.c_str(), 0, &queued);
  check(push == DEV3_PUSH_QUEUED && queued == 48 && dev3_import_finish_(session), "the import takes 48 points: result %u, %d queued", (unsigned) push, queued);
  schedule_import_();
  run_tasks();
  check(history(p, 0, &sent) == series(p, 0, START, START + 47 * 900), "the export gives the 48 imported points: %d", sent);
}
static void check_store(const char *name, bool rings) {
  const std::string n(name);
  remember_keys();
  in_process(n + ", boot", [rings] {
    const Keys before = saved_keys();
    boot(LAST + 1500);
    check_ram("after the boot", LAST);
    for (int p = 0; p < PERSIST_DEVICE_COUNT; p++) check(dev3_status_get_(p).restored == 2 * (4 * 24 + 16), "%s: %u points restored", PERSIST_DEVICE_IDS[p], (unsigned) dev3_status_get_(p).restored);
    check_history("after the boot", rings, LAST);
    const std::string body = storage_stats("after the boot");
    check(body.find("\"namespace_initialized\":true") != std::string::npos, "storage-stats shows the namespace");
    check(read_keys() == before, "every key is as it was before the boot: %zu keys", before.size());
    // the first hourly save after the boot
    add_hour(LAST + 900);
    persist_all_devices_v3(g_now);
    for (int p = 0; p < PERSIST_DEVICE_COUNT; p++) check(dev3_status_get_(p).last_result == DEV3_OK, "%s: the first hourly save is '%s'", PERSIST_DEVICE_IDS[p], dev3_result_name_(dev3_status_get_(p).last_result));
    Keys old = read_keys();
    for (auto it = old.begin(); it != old.end();) it = it->first[1] == '3' && it->first != "m3_mig" ? old.erase(it) : std::next(it);
    Keys kept = before;
    for (auto it = kept.begin(); it != kept.end();) it = it->first[1] == '3' && it->first != "m3_mig" ? kept.erase(it) : std::next(it);
    check(old == kept, "the save touches no key outside v3: %zu such keys", kept.size());
  });
  in_process(n + ", second boot", [rings] {
    boot(LAST + 3600 + 1500);
    check_ram("after the second boot", LAST + 3600);
    check_history("after the second boot", rings, LAST + 3600);
    check_delete(3, rings);
    check_import(3);
    check_delete(1, rings);
    check_history("after the deletes of wan_ping and first_floor", rings, LAST + 3600, true);
  });
  in_process(n + ", delete all", [] {
    boot(LAST + 3600 + 1500);
    const uint8_t admit = dev3_delete_admit_(DEV3_DELETE_ALL);
    check(admit == DEV3_ADMIT_OK, "the delete of everything is admitted: %u", (unsigned) admit);
    if (admit != DEV3_ADMIT_OK) return;
    schedule_delete_data_(DEV3_DELETE_ALL);
    run_tasks();
    check(dev3_delete_get_(nullptr).state == DEV3_DEL_DONE && read_keys().empty(), "the delete of everything ends 'done' and leaves no key");
  });
}

int main() {
  char file[] = "/tmp/t17_boot_keys_XXXXXX";
  close(mkstemp(file));
  g_keys_file = file;

  build_v3();
  check_store("v3 only", false);

  build_v3(); add_rings();
  check_store("v3 with rings", true);

  build_v3(); add_old_keys();
  check_store("old keys left", false);

  flash_setup();
  in_process("empty, boot", [] {
    boot(START + 600);
    for (int p = 0; p < PERSIST_DEVICE_COUNT; p++) check(dev3_status_get_(p).restored == 0 && dev_row_buffer_(find_device_index_(PERSIST_DEVICE_IDS[p]), 0)->count() == 0, "%s: nothing is restored", PERSIST_DEVICE_IDS[p]);
    storage_stats("after the boot");
    check(dev3_delete_admit_(0) == DEV3_ADMIT_OK, "a delete is admitted");
    schedule_delete_data_(0);
    run_tasks();
    check(dev3_delete_get_(nullptr).state == DEV3_DEL_DONE, "the delete of nothing ends 'done'");
    add_hour(START);
    persist_all_devices_v3(g_now);
    for (int p = 0; p < PERSIST_DEVICE_COUNT; p++) check(dev3_status_get_(p).last_result == DEV3_OK, "%s: the first hourly save is '%s'", PERSIST_DEVICE_IDS[p], dev3_result_name_(dev3_status_get_(p).last_result));
  });
  in_process("empty, second boot", [] {
    boot(START + 3600 + 1500);
    check_history("after the second boot", false, START + 2700);
    for (int p = 0; p < PERSIST_DEVICE_COUNT; p++) check(dev3_status_get_(p).restored == 8, "%s: the hour of the first save is restored: %u points", PERSIST_DEVICE_IDS[p], (unsigned) dev3_status_get_(p).restored);
  });

  build_v3(); newer_version();
  static std::vector<uint8_t> image;
  image.assign(g_flash->bytes, g_flash->bytes + HISTORY_BYTES);
  in_process("newer NVS version, boot", [] {
    boot(LAST + 1500);
    for (int p = 0; p < PERSIST_DEVICE_COUNT; p++) check(dev3_status_get_(p).restored == 0, "%s: nothing is restored", PERSIST_DEVICE_IDS[p]);
    int sent = 0;
    history(0, 0, &sent);
    check(sent == -1, "the export is not taken for a whole one: %d", sent);
    const std::string body = storage_stats("after the boot");
    check(body.find("\"namespace_initialized\":false") != std::string::npos, "storage-stats shows no namespace");
    add_hour(LAST + 900);
    persist_all_devices_v3(g_now);
    check(dev3_delete_admit_(0) == DEV3_ADMIT_OK, "a delete of one device is admitted");
    schedule_delete_data_(0);
    run_tasks();
    check(dev3_delete_get_(nullptr).state == DEV3_DEL_FAILED, "the delete of one device ends '%s'", dev3_delete_state_name_(dev3_delete_get_(nullptr).state));
    check(std::memcmp(image.data(), g_flash->bytes, HISTORY_BYTES) == 0, "the boot, the save and that delete leave every byte of the partition");
    check(dev3_delete_admit_(DEV3_DELETE_ALL) == DEV3_ADMIT_OK, "the delete of everything is admitted");
    schedule_delete_data_(DEV3_DELETE_ALL);
    run_tasks();
    check(dev3_delete_get_(nullptr).state == DEV3_DEL_DONE, "the delete of everything ends 'done'");
    add_hour(LAST + 4500);
    persist_all_devices_v3(g_now);
    check(dev3_status_get_(0).last_result == DEV3_OK, "after it an hourly save is '%s'", dev3_result_name_(dev3_status_get_(0).last_result));
  });
  unlink(file);
  if (g_wrong == 0) std::printf("T17_BOOT PASS: every case\n");
  else std::printf("T17_BOOT FAIL\n");
  return g_wrong != 0;
}
