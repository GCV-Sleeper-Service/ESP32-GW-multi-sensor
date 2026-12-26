// Host test t17_xver (R17, v7.7.3.3): the way back, shown by the code of both versions on one flash. The same source is built
// twice: once with firmware/core of the tag v7.7.3.2 and once with the tree's. run-xver-test.sh runs the two programs in turn
// on one flash image file: v7.7.3.2 writes, v7.7.3.3 reads every point and writes more, v7.7.3.2 reads every point of both;
// then each version's hourly save is cut at every flash write and the other version reads what is left and saves on.
// No key, layout mark or blob is made by the test: every one comes from the firmware's own save, and every check reads the
// firmware's own export (dev_stream_history_) after a boot in a fresh process. The values come from the test's model.
// Real code: data-model.h, nvs-persistence.h, deferred-management.h and registration.h of each version, whole;
// ESP-IDF's components/nvs_flash. Stubs: FreeRTOS, the clock, the web server, the flash in RAM of nvs/flash.cpp.
// Usage (by run-xver-test.sh): t17_xver w <image> <h0> <h1> [<cut>] | c <image> <h> [<g0> <g1>] | new <image>
// c: every point of the hours before h, each with its value; points of the hours g0 .. g1-1 (the window of a cut save) may be
// missing, never wrong. Its last line is a digest of every point served, so that the runner can compare the two versions.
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

class HistoryWebHandler {
 public:
  HistoryWebHandler(std::string, std::string, std::string) {}
};
namespace esphome { namespace web_server_base {
struct WebServerBase { HistoryWebHandler *handler = nullptr; int added = 0; void add_handler(HistoryWebHandler *h) { handler = h; added++; } };
} }
#define time t17_time
#include "firmware/core/data-model.h"
#include "firmware/core/nvs-persistence.h"
#include "firmware/core/deferred-management.h"
#include "firmware/core/registration.h"
#undef time

// ── A power cut: the flash write or erase number g_cut_at of the history partition does not happen, the process ends ──
extern "C" esp_err_t __real_esp_partition_write(const esp_partition_t *, size_t, const void *, size_t);
extern "C" esp_err_t __real_esp_partition_write_raw(const esp_partition_t *, size_t, const void *, size_t);
extern "C" esp_err_t __real_esp_partition_erase_range(const esp_partition_t *, size_t, size_t);
static long g_cut_at = 0, g_ops = 0;
static void cut_point(const esp_partition_t *p) {
  if (std::strcmp(p->label, "history") != 0) return;
  g_ops++;
  if (g_cut_at > 0 && g_ops == g_cut_at) { std::fflush(stdout); _exit(3); }
}
extern "C" esp_err_t __wrap_esp_partition_write(const esp_partition_t *p, size_t o, const void *s, size_t n) { cut_point(p); return __real_esp_partition_write(p, o, s, n); }
extern "C" esp_err_t __wrap_esp_partition_write_raw(const esp_partition_t *p, size_t o, const void *s, size_t n) { cut_point(p); return __real_esp_partition_write_raw(p, o, s, n); }
extern "C" esp_err_t __wrap_esp_partition_erase_range(const esp_partition_t *p, size_t o, size_t n) { cut_point(p); return __real_esp_partition_erase_range(p, o, n); }

// ── The model: hour h holds the points START + 3600 h + {0, 900, 1800, 2700} of every row of every persistent device ──
static constexpr uint32_t W = 21600;
static constexpr uint32_t START = (20u * 4096u - 2u) * W;   // window 81918: its key is 4094; the key wraps two windows on
static float value_of(int p, int row, uint32_t t) { return (float) ((t / 900) % 97) * 0.25f + 100.0f * p + 1000.0f * row; }
static uint32_t hour_at(long h) { return START + 3600u * (uint32_t) h; }

static int g_wrong = 0;
__attribute__((format(printf, 2, 3))) static void check(bool good, const char *fmt, ...) {
  char text[300]; va_list ap; va_start(ap, fmt); std::vsnprintf(text, sizeof(text), fmt, ap); va_end(ap);
  if (good && !g_verbose) return;
  std::printf("%s %s\n", good ? "ok:  " : "FAIL:", text);
  if (!good) g_wrong++;
}
static esphome::web_server_base::WebServerBase g_web;
static void boot(uint32_t now) {   // the version's own boot: start, restore, and the tasks that it starts
  g_now = now;
  register_history_handler(&g_web, std::string(8, 'u').c_str(), std::string(12, 'p').c_str(), "xver");
  run_tasks();
}
static void add_hour(long h) {
  for (int p = 0; p < PERSIST_DEVICE_COUNT; p++) for (int k = 0; k < 2; k++) for (uint32_t t = hour_at(h); t < hour_at(h + 1); t += 900)
    dev_row_buffer_(find_device_index_(PERSIST_DEVICE_IDS[p]), k)->add(t, value_of(p, k, t));
  g_now = hour_at(h + 1) + 600;   // the hourly save runs at minute 10
}
static std::string g_image;
static void load() {
  FILE *f = std::fopen(g_image.c_str(), "rb");
  if (f == nullptr || std::fread(g_flash->bytes, 1, sizeof(g_flash->bytes), f) != sizeof(g_flash->bytes)) { std::printf("FAIL: cannot read %s\n", g_image.c_str()); std::exit(2); }
  std::fclose(f);
}
static void save() {
  FILE *f = std::fopen(g_image.c_str(), "wb");
  if (f == nullptr || std::fwrite(g_flash->bytes, 1, sizeof(g_flash->bytes), f) != sizeof(g_flash->bytes)) { std::printf("FAIL: cannot write %s\n", g_image.c_str()); std::exit(2); }
  std::fclose(f);
}
// Runs body in a process of its own, so that its RAM is fresh; the flash is shared. Returns its exit code.
static int in_process(const std::function<void()> &body) {
  std::fflush(stdout);
  const pid_t pid = fork();
  if (pid == 0) { g_wrong = 0; nvs_flash_init_partition("nvs"); body(); std::fflush(stdout); _exit(g_wrong != 0); }
  int status = 0;
  waitpid(pid, &status, 0);
  if (!WIFEXITED(status)) { std::printf("FAIL: the process ended with signal %d\n", WTERMSIG(status)); return 99; }
  return WEXITSTATUS(status);
}

int main(int argc, char **argv) {
  if (argc < 3) { std::printf("usage: t17_xver w|c|new <image> ...\n"); return 2; }
  const std::string cmd = argv[1];
  g_image = argv[2];
  flash_setup();
  if (cmd == "new") { save(); std::printf("XVER new: an empty flash\n"); return 0; }
  load();
  int rc = 0;
  if (cmd == "w" && argc >= 5) {   // a boot at the start of hour h0, then the hourly saves of the hours h0 .. h1-1
    const long h0 = std::atol(argv[3]), h1 = std::atol(argv[4]), cut = argc > 5 ? std::atol(argv[5]) : 0;
    rc = in_process([&] {
      boot(hour_at(h0) + 300);
      g_ops = 0; g_cut_at = cut;
      for (long h = h0; h < h1; h++) {
        add_hour(h);
        persist_all_devices_v3(g_now);
        for (int p = 0; p < PERSIST_DEVICE_COUNT; p++) check(cut > 0 || dev3_status_get_(p).last_result == DEV3_OK, "hour %ld: the save of %s is '%s'", h, PERSIST_DEVICE_IDS[p], dev3_result_name_(dev3_status_get_(p).last_result));
      }
      std::printf("XVER writes: %ld flash writes and erases of the history partition\n", g_ops);
    });
    save();
    if (rc == 3) { std::printf("XVER w: cut at write %ld\n", cut); return 3; }
  } else if (cmd == "c" && argc >= 4) {   // a boot at the start of hour h: the export holds every point before it, each with its value;
    const long h = std::atol(argv[3]);    // the points of the hours g0 .. g1-1 may be missing, but never wrong
    const long g0 = argc > 5 ? std::atol(argv[4]) : -1, g1 = argc > 5 ? std::atol(argv[5]) : -1;
    rc = in_process([&] {
      boot(hour_at(h) + 300);
      long n = 0, lost = 0, cut = 0;
      uint64_t digest = 0xcbf29ce484222325ull;   // FNV-1a over device, row, epoch and value of every point served, in order
      const auto mix = [&digest](uint32_t x) { for (int b = 0; b < 4; b++) { digest ^= (x >> (8 * b)) & 0xFFu; digest *= 0x100000001b3ull; } };
      for (int p = 0; p < PERSIST_DEVICE_COUNT; p++) for (int k = 0; k < 2; k++) {
        std::map<uint32_t, float> have;
        const int di = find_device_index_(PERSIST_DEVICE_IDS[p]);
        const int sent = dev_stream_history_(di, k, 0, false, [](void *ctx, const HistEntry &e) { ((std::map<uint32_t, float> *) ctx)->emplace(e.epoch, e.value); return true; }, &have);
        long miss = 0, bad = 0, extra = 0;
        for (uint32_t t = START; t < hour_at(h); t += 900) {
          const bool in_gap = g1 > g0 && t >= hour_at(g0) && t < hour_at(g1);
          const auto it = have.find(t);
          if (it == have.end()) { if (!in_gap) miss++; else if (t < hour_at(g1 - 1)) lost++; else cut++; continue; }
          const float want = value_of(p, k, t);
          if (std::memcmp(&it->second, &want, 4) != 0) bad++;
        }
        for (const auto &kv : have) {
          extra += kv.first < START || kv.first >= hour_at(h);
          uint32_t bits; std::memcpy(&bits, &kv.second, 4);
          mix((uint32_t) p); mix((uint32_t) k); mix(kv.first); mix(bits);
        }
        n += (long) have.size();
        check(sent == (int) have.size() && miss == 0 && bad == 0 && extra == 0, "the export of %s/%d at hour %ld: %zu points, %ld missing, %ld with another value, %ld outside", PERSIST_DEVICE_IDS[p], k, h, have.size(), miss, bad, extra);
      }
      std::printf("XVER check: %ld points served, each with its value", n);
      if (g1 > g0) std::printf("; %ld points of hours %ld..%ld lost, %ld points of the cut hour %ld missing", lost, g0, g1 - 2, cut, g1 - 1);
      std::printf("\n");
      std::printf("XVER digest: %016llx %ld\n", (unsigned long long) digest, n);
    });
  } else {
    std::printf("usage: t17_xver w|c|new <image> ...\n"); return 2;
  }
  if (rc != 0) std::printf("XVER FAIL: %s\n", cmd.c_str());
  else std::printf("XVER PASS: %s\n", cmd.c_str());
  return rc == 0 ? 0 : 1;
}
