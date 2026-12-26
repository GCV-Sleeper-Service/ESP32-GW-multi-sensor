// Shared stubs of tests/host/t17_census.cpp and t17_import.cpp: FreeRTOS, log, clock and an NVS partition in RAM with the
// answers of ESP-IDF 5.5.4 (nvs_api.cpp): nvs_entry_find() says ESP_ERR_NVS_NOT_FOUND for an empty partition AND for one
// that did not start; opening a namespace that is not there read only says the same; a finished iterator is freed and null.
#pragma once
#include <atomic>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <functional>
#include <memory>
#include <new>
#include <string>
#include <vector>
#include "esp_http_server.h"
#include "esp_random.h"
#define ESP_LOGE(tag, ...) do { } while (0)
#define ESP_LOGW(tag, ...) do { } while (0)
#define ESP_LOGI(tag, ...) do { } while (0)
#define ESP_LOGD(tag, ...) do { } while (0)
#define ESP_ERR_NO_MEM 0x101
#define ESP_ERR_INVALID_ARG 0x102
#define ESP_ERR_INVALID_SIZE 0x104
#define ESP_ERR_NOT_FOUND 0x105
#define ESP_ERR_HTTPD_RESP_SEND 0xb007
#define ESP_ERR_NVS_NOT_INITIALIZED 0x1101
#define ESP_ERR_NVS_NOT_FOUND 0x1102
#define ESP_ERR_NVS_READ_ONLY 0x1104
#define ESP_ERR_NVS_NOT_ENOUGH_SPACE 0x1105
#define ESP_ERR_NVS_INVALID_STATE 0x110b
#define ESP_ERR_NVS_INVALID_LENGTH 0x110c
#define ESP_ERR_NVS_NO_FREE_PAGES 0x110d
#define ESP_ERR_NVS_PART_NOT_FOUND 0x110f
#define ESP_ERR_NVS_NEW_VERSION_FOUND 0x1110

// ── FreeRTOS ──
#define pdMS_TO_TICKS(ms) (ms)
#define pdTRUE 1
#define pdPASS 1
#define portMAX_DELAY 0xffffffffu
#define portMUX_INITIALIZER_UNLOCKED 0
typedef int portMUX_TYPE, BaseType_t;
typedef uint8_t StackType_t;
typedef uint32_t TickType_t;
typedef void *SemaphoreHandle_t;
typedef void (*TaskFunction_t)(void *);
static int g_critical = 0;
static bool g_esp_random_outside = false;            // the last esp_random() call ran outside every critical section
static uint32_t t17_random_() { g_esp_random_outside = g_critical == 0; return esp_random(); }
#define esp_random t17_random_
#define portENTER_CRITICAL(mux) do { (void) (mux); g_critical++; } while (0)
#define portEXIT_CRITICAL(mux) do { (void) (mux); g_critical--; } while (0)
static bool g_lock_held = false, g_task_ok = true;
static int g_delays = 0;
static SemaphoreHandle_t xSemaphoreCreateMutex() { return (SemaphoreHandle_t) &g_lock_held; }
static int xSemaphoreTake(SemaphoreHandle_t, TickType_t wait) {
  if (!g_lock_held) { g_lock_held = true; return pdTRUE; }
  if (wait != 0) { std::printf("FAIL: a task waits for ever for the v3 lock\n"); std::exit(1); }
  return 0;
}
static int xSemaphoreGive(SemaphoreHandle_t) { g_lock_held = false; return pdTRUE; }
struct Task { TaskFunction_t fn; void *arg; std::string name; uint32_t stack; };
static std::vector<Task> g_tasks;
static BaseType_t xTaskCreate(TaskFunction_t fn, const char *name, uint32_t stack, void *arg, int, void *) {
  if (!g_task_ok) return 0;
  g_tasks.push_back({fn, arg, name, stack});
  return pdPASS;
}
static void vTaskDelete(void *) {}
static void vTaskDelay(TickType_t) { g_delays++; }
static uint32_t uxTaskGetStackHighWaterMark(void *) { return 4096; }
static void run_tasks() {
  while (!g_tasks.empty()) { const Task t = g_tasks.front(); g_tasks.erase(g_tasks.begin()); t.fn(t.arg); }
}
static void esp_restart() {}
static uint32_t g_now = 0;   // the wall clock; 0: not set yet
static time_t t17_time(time_t *) { return (time_t) g_now; }
static int64_t esp_timer_get_time() { static int64_t us = 0; return us += 1500; }
struct AppStub {
  struct Scheduler { void set_timeout(void *, const char *, uint32_t, std::function<void()> f) { f(); } } scheduler;
  void feed_wdt() {}
};
static AppStub App;

// ── A partition in RAM. The order of the keys is the order in which they were put ──
struct FakeEntry { std::string ns, key, blob; bool operator==(const FakeEntry &o) const { return ns == o.ns && key == o.key && blob == o.blob; } };
static std::vector<FakeEntry> g_flash;
static bool g_started = true;                        // the partition was started at the boot
static int g_writes = 0, g_rw_opens = 0, g_open_handles = 0, g_iterators = 0, g_unlocked_reads = 0, g_blob_reads = 0;
static int g_fail_next_at = -1, g_nexts = 0;         // the nvs_entry_next() call that gives ESP_FAIL
static int g_fail_info_at = -1, g_infos = 0;
static std::function<void()> g_during;               // called at each key that a scan reads
typedef uint32_t nvs_handle_t;
enum nvs_open_mode_t { NVS_READONLY, NVS_READWRITE };
enum nvs_type_t { NVS_TYPE_BLOB = 0x42, NVS_TYPE_ANY = 0xff };
struct nvs_entry_info_t { char namespace_name[16]; char key[16]; nvs_type_t type; };
struct FakeIterator { std::string ns; bool any; size_t at; };
typedef FakeIterator *nvs_iterator_t;
struct nvs_stats_t { size_t used_entries, free_entries, available_entries, total_entries, namespace_count; };
static std::vector<std::string> g_handles(1);
static void t17_read_() { if (!g_lock_held) g_unlocked_reads++; }
static bool t17_seek_(nvs_iterator_t it) {
  while (it->at < g_flash.size() && !it->any && g_flash[it->at].ns != it->ns) it->at++;
  return it->at < g_flash.size();
}
static esp_err_t nvs_flash_init_partition(const char *) { return g_started ? ESP_OK : ESP_ERR_NVS_NEW_VERSION_FOUND; }
static esp_err_t nvs_flash_erase_partition(const char *) { g_writes++; g_flash.clear(); return ESP_OK; }
static esp_err_t nvs_get_stats(const char *, nvs_stats_t *s) {
  *s = {};
  if (!g_started) return ESP_ERR_NVS_NOT_INITIALIZED;
  s->used_entries = g_flash.size(); s->total_entries = 16128; s->free_entries = 16128 - g_flash.size(); s->namespace_count = 1;
  return ESP_OK;
}
static esp_err_t nvs_open_from_partition(const char *, const char *ns, nvs_open_mode_t mode, nvs_handle_t *handle) {
  if (mode == NVS_READWRITE) g_rw_opens++;
  if (!g_started) return ESP_ERR_NVS_PART_NOT_FOUND;
  bool there = mode == NVS_READWRITE;
  for (const FakeEntry &e : g_flash) there = there || e.ns == ns;
  if (!there) return ESP_ERR_NVS_NOT_FOUND;
  g_handles.push_back(ns); *handle = (nvs_handle_t) g_handles.size() - 1; g_open_handles++;
  return ESP_OK;
}
static void nvs_close(nvs_handle_t) { g_open_handles--; }
static esp_err_t nvs_get_blob(nvs_handle_t handle, const char *key, void *out, size_t *size) {
  t17_read_(); g_blob_reads++;
  for (const FakeEntry &e : g_flash) if (e.ns == g_handles.at(handle) && e.key == key) {
    if (out != nullptr && *size < e.blob.size()) { *size = e.blob.size(); return ESP_ERR_NVS_INVALID_LENGTH; }
    if (out != nullptr) std::memcpy(out, e.blob.data(), e.blob.size());
    *size = e.blob.size();
    return ESP_OK;
  }
  return ESP_ERR_NVS_NOT_FOUND;
}
static esp_err_t nvs_set_blob(nvs_handle_t, const char *, const void *, size_t) { g_writes++; return ESP_FAIL; }
static esp_err_t nvs_erase_key(nvs_handle_t, const char *) { g_writes++; return ESP_FAIL; }
static esp_err_t nvs_commit(nvs_handle_t) { g_writes++; return ESP_OK; }
static esp_err_t t17_find_(FakeIterator from, nvs_iterator_t *it) {
  t17_read_(); *it = nullptr;
  if (!g_started || !t17_seek_(&from)) return ESP_ERR_NVS_NOT_FOUND;
  *it = new FakeIterator(from); g_iterators++;
  return ESP_OK;
}
static esp_err_t nvs_entry_find(const char *, const char *ns, nvs_type_t, nvs_iterator_t *it) {
  return t17_find_({ns == nullptr ? "" : ns, ns == nullptr, 0}, it);
}
static esp_err_t nvs_entry_find_in_handle(nvs_handle_t handle, nvs_type_t, nvs_iterator_t *it) {
  return t17_find_({g_handles.at(handle), false, 0}, it);
}
static void nvs_release_iterator(nvs_iterator_t it) { if (it != nullptr) { g_iterators--; delete it; } }
static esp_err_t nvs_entry_next(nvs_iterator_t *it) {
  t17_read_();
  const bool broken = g_nexts++ == g_fail_next_at;
  if (!broken) { (*it)->at++; if (t17_seek_(*it)) return ESP_OK; }
  nvs_release_iterator(*it); *it = nullptr;
  return broken ? ESP_FAIL : ESP_ERR_NVS_NOT_FOUND;
}
static esp_err_t nvs_entry_info(const nvs_iterator_t it, nvs_entry_info_t *info) {
  if (it == nullptr) return ESP_ERR_INVALID_ARG;
  if (g_infos++ == g_fail_info_at) return ESP_FAIL;
  const FakeEntry &e = g_flash[it->at];
  *info = {}; info->type = NVS_TYPE_BLOB;
  std::snprintf(info->namespace_name, sizeof info->namespace_name, "%s", e.ns.c_str());
  std::snprintf(info->key, sizeof info->key, "%s", e.key.c_str());
  if (g_during) g_during();
  return ESP_OK;
}
enum esp_partition_type_t { ESP_PARTITION_TYPE_APP, ESP_PARTITION_TYPE_DATA };
enum esp_partition_subtype_t { ESP_PARTITION_SUBTYPE_APP_OTA_0, ESP_PARTITION_SUBTYPE_APP_OTA_1, ESP_PARTITION_SUBTYPE_DATA_OTA,
  ESP_PARTITION_SUBTYPE_DATA_PHY, ESP_PARTITION_SUBTYPE_DATA_NVS, ESP_PARTITION_SUBTYPE_DATA_COREDUMP };
struct esp_partition_t { uint32_t size; };
static const esp_partition_t *esp_partition_find_first(esp_partition_type_t, esp_partition_subtype_t, const char *) {
  static const esp_partition_t part = {524288};
  return &part;
}
static int fails = 0;
// The condition is evaluated once: with twice, a condition that opens or ends an import acts twice.
#define CHECK(c, ...) do { const bool t17_ok = (c); std::printf(t17_ok ? "ok:   " : "FAIL: "); std::printf(__VA_ARGS__); std::printf("\n"); if (!t17_ok) fails++; } while (0)
