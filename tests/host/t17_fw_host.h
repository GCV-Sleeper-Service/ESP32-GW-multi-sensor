// The firmware's history store on the host, for t17_reader and t16_http: the whole data-model.h, nvs-persistence.h and
// deferred-management.h (t17_fw.inc, written by the test's cut without the #include lines) on a small NVS in RAM that counts
// its reads. Stubs: NVS, FreeRTOS, the clock. The including test includes "esp_http_server.h" or its own esp_err_t first.
#pragma once
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <atomic>
#include <functional>
#include <map>
#include <new>
#include <string>
#include <vector>
#define ESP_ERR_NOT_FOUND 0x105
#define ESP_ERR_NVS_NOT_FOUND 0x1102
#define ESP_ERR_NVS_NOT_ENOUGH_SPACE 0x1105
#define ESP_ERR_NVS_INVALID_STATE 0x110b
#define ESP_ERR_NVS_INVALID_LENGTH 0x110c
#define ESP_ERR_NVS_NO_FREE_PAGES 0x110d
#define ESP_ERR_NVS_PART_NOT_FOUND 0x110f
#define ESP_ERR_NVS_NEW_VERSION_FOUND 0x1110
#define ESP_LOGE(tag, ...) do { } while (0)
#ifndef ESP_LOGW
#define ESP_LOGW(tag, ...) do { } while (0)
#define ESP_LOGI(tag, ...) do { } while (0)
#define ESP_LOGD(tag, ...) do { } while (0)
#endif
#define pdMS_TO_TICKS(ms) (ms)
#define pdTRUE 1
#define pdPASS 1
#define portMAX_DELAY 0xffffffffu
#define portMUX_INITIALIZER_UNLOCKED 0
#define portENTER_CRITICAL(mux) do { (void) (mux); } while (0)
#define portEXIT_CRITICAL(mux) do { (void) (mux); } while (0)
typedef int portMUX_TYPE;
typedef int BaseType_t;
typedef uint32_t TickType_t;
typedef uint8_t StackType_t;
typedef void *SemaphoreHandle_t;
typedef void (*TaskFunction_t)(void *);
struct Host {   // the state of the stubs, and what they counted
  uint32_t now = 0;                         // the wall clock; 0: not set yet
  std::map<std::string, std::string> keys;  // the history namespace
  long window_reads = 0, meta_reads = 0, opens = 0, writes = 0, waits = 0, waited_ms = 0;
  std::string fail_key;                     // a read of this key fails with an NVS error
  bool started = true, lock_held = false, task_fails = false;
  std::function<void()> on_wait, on_task;   // while a task waits; when a task is created
  struct Task { TaskFunction_t fn; void *arg; std::string name; };
  std::vector<Task> tasks;
  void zero() { window_reads = meta_reads = opens = writes = waits = waited_ms = 0; }
};
static Host host;
static time_t host_time(time_t *) { return (time_t) host.now; }
static int64_t esp_timer_get_time() { static int64_t us = 0; return us += 1500; }
static uint32_t esp_random() { return 0x5eed5eedu; }
static SemaphoreHandle_t xSemaphoreCreateMutex() { return (SemaphoreHandle_t) &host; }
static int xSemaphoreTake(SemaphoreHandle_t, TickType_t wait) {
  if (!host.lock_held) { host.lock_held = true; return pdTRUE; }
  if (wait != 0) { std::printf("FAIL: a task waits for ever for the v3 lock\n"); std::exit(1); }
  return 0;
}
static int xSemaphoreGive(SemaphoreHandle_t) { host.lock_held = false; return pdTRUE; }
static BaseType_t xTaskCreate(TaskFunction_t fn, const char *name, uint32_t, void *arg, int, void *) {
  if (host.on_task) host.on_task();
  if (host.task_fails) return 0;
  host.tasks.push_back({fn, arg, name}); return pdPASS;
}
static void vTaskDelete(void *) {}
static uint32_t uxTaskGetStackHighWaterMark(void *) { return 4096; }
static void esp_restart() {}
struct AppStub {
  struct Scheduler { std::vector<std::function<void()>> due; void set_timeout(void *, const char *, uint32_t, std::function<void()> f) { due.push_back(std::move(f)); } } scheduler;
  void feed_wdt() {}
};
static AppStub App;
static void vTaskDelay(TickType_t ms) {
  host.waits++; host.waited_ms += ms;
  auto due = std::move(App.scheduler.due); App.scheduler.due.clear();
  for (auto &f : due) f();
  if (host.on_wait) host.on_wait();
}
static int run_tasks() { int n = 0; while (!host.tasks.empty()) { auto t = host.tasks.front(); host.tasks.erase(host.tasks.begin()); t.fn(t.arg); n++; } return n; }
typedef uint32_t nvs_handle_t;
enum nvs_open_mode_t { NVS_READONLY, NVS_READWRITE };
enum nvs_type_t { NVS_TYPE_BLOB = 0x42, NVS_TYPE_ANY = 0xff };
struct nvs_entry_info_t { char namespace_name[16]; char key[16]; nvs_type_t type; };
struct HostIter { std::vector<std::string> names; size_t at = 0; };
typedef HostIter *nvs_iterator_t;
struct nvs_stats_t { size_t used_entries, free_entries, available_entries, total_entries, namespace_count; };
static esp_err_t nvs_open_from_partition(const char *, const char *, nvs_open_mode_t mode, nvs_handle_t *h) {
  host.opens++;
  if (!host.started) return ESP_ERR_NVS_PART_NOT_FOUND;
  if (mode == NVS_READONLY && host.keys.empty()) return ESP_ERR_NVS_NOT_FOUND;
  *h = 1; return ESP_OK;
}
static void nvs_close(nvs_handle_t) {}
static esp_err_t nvs_commit(nvs_handle_t) { return ESP_OK; }
static esp_err_t nvs_get_blob(nvs_handle_t, const char *key, void *out, size_t *size) {
  if (strncmp(key, "d3_", 3) == 0) host.window_reads++;
  if (strncmp(key, "m3_", 3) == 0) host.meta_reads++;
  if (host.fail_key == key) return ESP_FAIL;
  const auto it = host.keys.find(key);
  if (it == host.keys.end()) return ESP_ERR_NVS_NOT_FOUND;
  if (out != nullptr) { if (*size < it->second.size()) return ESP_ERR_NVS_INVALID_LENGTH; memcpy(out, it->second.data(), it->second.size()); }
  *size = it->second.size(); return ESP_OK;
}
static esp_err_t nvs_set_blob(nvs_handle_t, const char *key, const void *data, size_t size) { host.writes++; host.keys[key].assign((const char *) data, size); return ESP_OK; }
static esp_err_t nvs_erase_key(nvs_handle_t, const char *key) { host.writes++; return host.keys.erase(key) ? ESP_OK : ESP_ERR_NVS_NOT_FOUND; }
static esp_err_t nvs_get_stats(const char *, nvs_stats_t *s) { *s = {host.keys.size() * 15, 16128 - host.keys.size() * 15, 0, 16128, 1}; return host.started ? ESP_OK : ESP_FAIL; }
static esp_err_t host_find(nvs_iterator_t *it) { if (!host.started) return ESP_ERR_NVS_PART_NOT_FOUND; if (host.keys.empty()) { *it = nullptr; return ESP_ERR_NVS_NOT_FOUND; } *it = new HostIter; for (auto &kv : host.keys) (*it)->names.push_back(kv.first); return ESP_OK; }
static esp_err_t nvs_entry_find(const char *, const char *, nvs_type_t, nvs_iterator_t *it) { return host_find(it); }
static esp_err_t nvs_entry_find_in_handle(nvs_handle_t, nvs_type_t, nvs_iterator_t *it) { return host_find(it); }
static esp_err_t nvs_entry_next(nvs_iterator_t *it) { if (++(*it)->at < (*it)->names.size()) return ESP_OK; delete *it; *it = nullptr; return ESP_ERR_NVS_NOT_FOUND; }
static esp_err_t nvs_entry_info(nvs_iterator_t it, nvs_entry_info_t *i) { strcpy(i->namespace_name, "history"); snprintf(i->key, 16, "%s", it->names[it->at].c_str()); i->type = NVS_TYPE_BLOB; return ESP_OK; }
static void nvs_release_iterator(nvs_iterator_t it) { delete it; }
static esp_err_t nvs_flash_init_partition(const char *) { host.started = true; return ESP_OK; }
static esp_err_t nvs_flash_erase_partition(const char *) { host.keys.clear(); return ESP_OK; }
enum esp_partition_type_t { ESP_PARTITION_TYPE_APP, ESP_PARTITION_TYPE_DATA };
enum esp_partition_subtype_t { ESP_PARTITION_SUBTYPE_DATA_OTA = 0, ESP_PARTITION_SUBTYPE_DATA_PHY, ESP_PARTITION_SUBTYPE_DATA_NVS, ESP_PARTITION_SUBTYPE_DATA_COREDUMP, ESP_PARTITION_SUBTYPE_APP_OTA_0 = 16, ESP_PARTITION_SUBTYPE_APP_OTA_1 };
struct esp_partition_t { uint32_t size; };
static const esp_partition_t *esp_partition_find_first(esp_partition_type_t, esp_partition_subtype_t, const char *) { static esp_partition_t p{524288}; return &p; }
#define time host_time
#include "t17_fw.inc"
#undef time
