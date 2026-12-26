#include "esp_random.h"

static uint32_t find_partition_size_bytes_(const char *label,
                                           esp_partition_type_t type,
                                           esp_partition_subtype_t subtype) {
  if (label == nullptr) return 0;
  const esp_partition_t *part = esp_partition_find_first(type, subtype, label);
  return part ? (uint32_t) part->size : 0;
}

static constexpr uint32_t device_id_hash_(const char *id) {
  uint32_t hash = 0x811c9dc5u;
  if (id == nullptr) return hash;
  for (const char *p = id; *p != '\0'; p++) {
    hash ^= (uint8_t) *p;
    hash *= 0x01000193u;
  }
  return hash;
}

struct NvsKey { char s[16]; };

static constexpr NvsKey device_meta_key_(const char *device_id) {
  NvsKey key = {};
  if (device_id == nullptr || device_id[0] == '\0') return key;
  key.s[0] = 'd';
  key.s[1] = 'm';
  key.s[2] = '_';
  uint32_t hash = device_id_hash_(device_id);
  for (int i = 0; i < 8; i++) {
    key.s[3 + i] = "0123456789abcdef"[(hash >> (28 - 4 * i)) & 0xfu];
  }
  return key;
}

static constexpr NvsKey device_segment_key_(const char *device_id, int slot) {
  NvsKey key = {};
  if (device_id == nullptr || device_id[0] == '\0' ||
      slot < 0 || slot >= MAX_DEVICE_SLOTS) return key;
  key = device_meta_key_(device_id);
  key.s[1] = 's';
  key.s[11] = '_';
  for (int i = 0; i < 3; i++) {
    key.s[12 + i] = "0123456789abcdef"[(slot >> (8 - 4 * i)) & 0xf];
  }
  return key;
}

// ── Phase 7 compile-time test of the per-device keys (v7.7.1.2): a supplied test; do not change it ──
static constexpr bool p7_key_is_(const NvsKey &k, const char *want) {
  int i = 0;
  for (; i < 16 && want[i] != '\0'; i++) {
    if (k.s[i] != want[i]) return false;
  }
  return i < 16 && k.s[i] == '\0';
}
static_assert(sizeof(NvsKey) == 16, "an NVS key holds 15 characters and a NUL");
static_assert(device_id_hash_("") == 0x811c9dc5u, "FNV-1a of the empty string");
static_assert(device_id_hash_(nullptr) == 0x811c9dc5u, "nullptr hashes as the empty string");
static_assert(device_id_hash_("a") == 0xe40c292cu, "FNV-1a of a");
static_assert(device_id_hash_("foobar") == 0xbf9cf968u, "FNV-1a of foobar");
static_assert(device_id_hash_("office") == 0xaa8eba31u, "FNV-1a of office");
static_assert(device_id_hash_("first_floor") == 0x9ed41104u, "FNV-1a of first_floor");
static_assert(p7_key_is_(device_meta_key_("office"), "dm_aa8eba31"), "meta key of office");
static_assert(p7_key_is_(device_meta_key_("wan_ping"), "dm_7a81c392"), "meta key of wan_ping");
static_assert(p7_key_is_(device_segment_key_("office", 0), "ds_aa8eba31_000"), "segment key, slot 0");
static_assert(p7_key_is_(device_segment_key_("first_floor", 26), "ds_9ed41104_01a"), "segment key, slot 26");
static_assert(p7_key_is_(device_segment_key_("office", MAX_DEVICE_SLOTS - 1), "ds_aa8eba31_fff"), "segment key, last slot");
static_assert(p7_key_is_(device_segment_key_("office", MAX_DEVICE_SLOTS), ""), "a slot past the end has no key");
static_assert(p7_key_is_(device_segment_key_("office", -1), ""), "a negative slot has no key");
static_assert(p7_key_is_(device_meta_key_(""), ""), "an empty id has no key");
static_assert(p7_key_is_(device_meta_key_(nullptr), ""), "a null id has no key");
static_assert(p7_key_is_(device_segment_key_(nullptr, 0), ""), "a null id has no segment key");
static_assert(MAX_DEVICE_SLOTS == 4096, "three hex digits address 4096 slots");

static void clear_runtime_histories_() {
  for (int i = 0; i < NUM_DEVICES; i++) {
    for (uint8_t m = 0; m < devices[i].metric_count; m++) {
      if (devices[i].metric_states[m].history != nullptr) {
        devices[i].metric_states[m].history->clear();
      }
      devices[i].metric_states[m].accumulator = 0;
      devices[i].metric_states[m].sample_count = 0;
      devices[i].metric_states[m].valid = false;
    }
    devices[i].temp_valid = false;
    devices[i].hum_valid = false;
    snprintf(devices[i].temp_avg_str, sizeof(devices[i].temp_avg_str), "NA");
    snprintf(devices[i].hum_avg_str, sizeof(devices[i].hum_avg_str), "NA");
  }
}

static esp_err_t ensure_history_nvs_ready_() {
  esp_err_t err = nvs_flash_init_partition(HISTORY_PARTITION_LABEL);
  if (err == ESP_OK || err == ESP_ERR_NVS_INVALID_STATE) {
    return ESP_OK;
  }

  if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
    // v7.7.2.2: the history is never erased here (R11, PLAN-087; operator, 2026-12-12). It stays off until the operator
    // decides; POST /api/delete-data erases it on purpose.
    ESP_LOGE(TAG, "History partition '%s' cannot be initialised: %s; history stays off, nothing is erased",
             HISTORY_PARTITION_LABEL, esp_err_to_name(err));
    return err;
  }

  if (err == ESP_ERR_NOT_FOUND || err == ESP_ERR_NVS_PART_NOT_FOUND) {
    ESP_LOGE(TAG, "History NVS partition '%s' not found in partition table",
             HISTORY_PARTITION_LABEL);
  } else {
    ESP_LOGE(TAG, "nvs_flash_init_partition(%s) failed: %s",
             HISTORY_PARTITION_LABEL, esp_err_to_name(err));
  }
  return err;
}

static bool clear_persisted_history_(bool *erased = nullptr) {
  if (erased != nullptr) *erased = false;
  esp_err_t err = nvs_flash_erase_partition(HISTORY_PARTITION_LABEL);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "nvs_flash_erase_partition(%s) failed: %s",
             HISTORY_PARTITION_LABEL, esp_err_to_name(err));
    return false;
  }
  if (erased != nullptr) {
    *erased = true;
  } else {
    clear_runtime_histories_();
  }
  err = ensure_history_nvs_ready_();
  if (err != ESP_OK) return false;

  ESP_LOGW(TAG, "History partition '%s' cleared", HISTORY_PARTITION_LABEL);
  return true;
}

// BUG-043 firmware fix: long NVS scan loops can block the ESP32-C3 HTTP task
// for hundreds of milliseconds, starving BLE/WiFi/API/watchdog-sensitive work.
// Yield to the FreeRTOS scheduler every NVS_SCAN_YIELD_INTERVAL iterations so
// other tasks (BLE, WiFi, ESPHome API) get CPU time during history reads.
// BUG-043 rev2: increased from 4-iteration/1ms to 2-iteration/5ms after
// observing continued crashes — the ESP32-C3 single core needs more breathing
// room for BLE/WiFi/API between NVS flash reads.
static constexpr int NVS_SCAN_YIELD_INTERVAL = 2;
static void maybe_yield_nvs_scan_(int iteration) {
  if (iteration > 0 && (iteration % NVS_SCAN_YIELD_INTERVAL == 0)) {
    vTaskDelay(pdMS_TO_TICKS(5));
  }
}

// The hourly writer keeps two NVS pages free above the unusable page tails.
static constexpr uint32_t DEV_PERSIST_MIN_FREE_ENTRIES = 252;

static portMUX_TYPE g_dev_persist_status_mux = portMUX_INITIALIZER_UNLOCKED;

static int find_device_index_(const char *device_id) {
  if (device_id == nullptr) return -1;
  for (int i = 0; i < NUM_DEVICES; i++) {
    if (devices[i].id != nullptr && std::strcmp(devices[i].id, device_id) == 0) return i;
  }
  return -1;
}

static constexpr uint32_t DEV_NVS_PAGE_ENTRIES = 126;
static constexpr uint32_t DEV_NVS_ENTRY_BYTES = 32;
// The entries of one blob: its index entry, the header of its one data chunk, and the data.
static constexpr uint32_t dev_nvs_blob_entries_(uint32_t bytes) {
  return 2 + (bytes + DEV_NVS_ENTRY_BYTES - 1) / DEV_NVS_ENTRY_BYTES;
}

static HistoryBuffer *dev_row_buffer_(int device_index, int row) {
  if (device_index < 0 || device_index >= NUM_DEVICES || row < 0) return nullptr;
  int k = 0;
  for (int m = 0; m < devices[device_index].metric_count; m++) {
    HistoryBuffer *history = devices[device_index].metric_states[m].history;
    if (history == nullptr) continue;
    if (k == row) return history;
    k++;
  }
  return nullptr;
}

static constexpr uint32_t HISTORY_VALID_EPOCH_MIN = 1704067200UL;  // 2024-01-01
typedef bool (*DevHistorySink)(void *ctx, const HistEntry &entry);

// The clock of the v3 code: the system time when it is valid (not before 2024), otherwise 0. A function of its own, so that
// the host test supplies its own clock.
static uint32_t dev3_clock_() {
  const time_t now = ::time(nullptr);
  return now >= (time_t) HISTORY_VALID_EPOCH_MIN ? (uint32_t) now : 0;
}

// The hourly persist runs on the main loop, whose task watchdog (5 seconds, with a panic) ESPHome feeds between its
// components. The cycle feeds it before each device, so that each device's writes have the whole time. A function of its
// own, so that the host test supplies its own.
static void dev3_feed_watchdog_() { App.feed_wdt(); }

// ═══════════════════════════════════════════════════════════════════
// Phase 7 — the v3 store (v7.7.2.2, PLAN-067)
//   One blob for each persistent device and 6-hour window, addressed by its time. The hourly persist puts the points of
//   RAM into their windows and writes the windows that changed. When space runs short, the writer
//   erases the device's oldest window to make room.
//   Every read-modify-write of a v3 blob or meta runs under dev3_lock_().
// ═══════════════════════════════════════════════════════════════════

// A point more than this ahead of a valid clock is excluded from writes and reads (#248 B11).
static constexpr uint32_t DEV3_FUTURE_SECONDS = 86400;
// Windows that one persist cycle of a device erases for room, at most (PLAN-089 (c)).
static constexpr int DEV3_EVICT_PER_CYCLE = 2;
// Windows that one persist cycle of a device looks at, at most, when it passes windows without a blob on its way to the
// oldest blob: the cycle runs on the main loop, whose task watchdog is 5 seconds.
static constexpr int DEV3_EVICT_LOOKUPS_PER_CYCLE = 64;
// The room that a device's persist cycle wants above dev3_min_free_() before it writes: two windows and its meta. Below it,
// the cycle erases the device's oldest windows first.
static constexpr uint32_t DEV3_EVICT_ROOM = 2 * 15 + 4;
static constexpr uint32_t DEV3_IMPORT_ROOM = DEV3_EVICT_ROOM + (PERSIST_DEVICE_COUNT > 1 ? PERSIST_DEVICE_COUNT - 1 : 0) * (15 + 4);
static constexpr NvsKey device3_meta_key_(const char *device_id) {
  NvsKey key = device_meta_key_(device_id);
  if (key.s[0] != '\0') {
    key.s[0] = 'm';
    key.s[1] = '3';
  }
  return key;
}

static constexpr NvsKey device3_window_key_(const char *device_id, uint32_t window) {
  NvsKey key = device_segment_key_(device_id, (int) (window % DEV3_KEY_WINDOWS));
  if (key.s[0] != '\0') key.s[1] = '3';
  return key;
}

// Each NVS page leaves a tail that cannot fit a window blob. Keep two pages free above those tails.
// ESP-IDF starts a 412-byte window blob on a new page when the remaining space is below 400 bytes.
static constexpr uint32_t dev3_min_free_(uint32_t total_entries) {
  return total_entries / DEV_NVS_PAGE_ENTRIES * (DEV_NVS_PAGE_ENTRIES % dev_nvs_blob_entries_(sizeof(DeviceWindow))) +
         DEV_PERSIST_MIN_FREE_ENTRIES;
}

// A point that v3 takes: not before 2024, and, when the clock `now` is valid, not more than a day ahead of it.
static constexpr bool dev3_epoch_valid_(uint32_t epoch, uint32_t now) {
  return epoch >= HISTORY_VALID_EPOCH_MIN &&
         (now < HISTORY_VALID_EPOCH_MIN || epoch <= now || epoch - now <= DEV3_FUTURE_SECONDS);
}

// Puts a point into a row of at most `cap` points, which holds its points in ascending order of epoch, one for each epoch.
// A point of an epoch that the row holds takes the new value when `replace` is set, and stays otherwise. Returns 1 when the
// row changed, 0 when it did not, -1 when a new epoch finds the row full.
static int dev3_row_put_(HistEntry *row, uint16_t *count, int cap, uint32_t epoch, float value, bool replace) {
  const int n = *count;
  int i = n;
  while (i > 0 && row[i - 1].epoch > epoch) i--;
  if (i > 0 && row[i - 1].epoch == epoch) {
    if (!replace || std::memcmp(&row[i - 1].value, &value, sizeof(float)) == 0) return 0;
    row[i - 1].value = value;
    return 1;
  }
  if (n >= cap) return -1;
  for (int j = n; j > i; j--) row[j] = row[j - 1];
  row[i].epoch = epoch;
  row[i].value = value;
  *count = (uint16_t) (n + 1);
  return 1;
}

// The layout mark of a device in v3: FNV-1a over the keys of its metrics with a history buffer, in order, each key followed
// by a 0 byte; 32 bits (#248 B6), never 0. 0 for an index outside devices[].
static uint32_t dev3_layout_mark_(int device_index) {
  if (device_index < 0 || device_index >= NUM_DEVICES) return 0;
  const SensorEntity &device = devices[device_index];
  uint32_t hash = 0x811c9dc5u;
  for (int m = 0; m < device.metric_count; m++) {
    if (device.metric_states[m].history == nullptr) continue;
    const char *key = device.metric_defs[m].key;
    for (; key != nullptr && *key != '\0'; key++) {
      hash ^= (uint8_t) *key;
      hash *= 16777619u;
    }
    hash *= 16777619u;
  }
  return hash == 0 ? 1 : hash;
}

// The row of metric `metric_index` of a device: the number of its metrics with a history buffer before it; -1 when the
// metric has none or the indexes are out of range.
static int dev3_row_of_metric_(int device_index, int metric_index) {
  if (device_index < 0 || device_index >= NUM_DEVICES || metric_index < 0 ||
      metric_index >= devices[device_index].metric_count ||
      devices[device_index].metric_states[metric_index].history == nullptr) {
    return -1;
  }
  int row = 0;
  for (int m = 0; m < metric_index; m++) {
    if (devices[device_index].metric_states[m].history != nullptr) row++;
  }
  return row;
}

// The index of a device among the persistent devices, or -1.
static int dev3_persist_index_(int device_index) {
  if (device_index < 0 || device_index >= NUM_DEVICES || devices[device_index].id == nullptr) return -1;
  for (int p = 0; p < PERSIST_DEVICE_COUNT; p++) {
    if (std::strcmp(PERSIST_DEVICE_IDS[p], devices[device_index].id) == 0) return p;
  }
  return -1;
}

// A blob of window `window` of a device with metric_count rows and the layout mark `mark`: this format, counts in range,
// every point inside the window, each row in ascending order of epoch.
static bool dev3_window_valid_(const DeviceWindow &win, uint32_t window, uint8_t metric_count, uint32_t mark) {
  if (win.header.magic != DEV3_MAGIC || win.header.version != DEV3_VERSION || win.header.metric_count != metric_count ||
      win.header.layout_mark != mark || win.header.window_start / DEV3_WINDOW_SECONDS != window ||
      win.header.window_start % DEV3_WINDOW_SECONDS != 0) {
    return false;
  }
  for (int k = 0; k < DEV3_METRICS; k++) {
    const int n = win.header.counts[k];
    if (n > DEV3_POINTS || (k >= metric_count && n != 0)) return false;
    for (int p = 0; p < n; p++) {
      const uint32_t epoch = win.data[k][p].epoch;
      if (epoch / DEV3_WINDOW_SECONDS != window || (p > 0 && epoch <= win.data[k][p - 1].epoch)) return false;
    }
  }
  return true;
}

// Reads the blob of `window` of device `id` into *win. Returns 1 for a valid blob of that window; 0 when the key is absent or
// holds something else (another window, which shares the key every DEV3_KEY_WINDOWS windows, another size, layout or format):
// *win is then an empty window of this device; -1 for any other NVS error. *held, when given, is the other window when the
// key holds a valid blob of this device's layout for another window, and UINT32_MAX otherwise: a writer must not take the
// key while that window is kept (R11 external round, X1).
static int dev3_window_load_(nvs_handle_t handle, const char *id, uint32_t window, uint8_t metric_count, uint32_t mark,
                             DeviceWindow *win, uint32_t *held = nullptr) {
  const NvsKey key = device3_window_key_(id, window);
  if (held != nullptr) *held = UINT32_MAX;
  if (win == nullptr || key.s[0] == '\0') return -1;
  size_t size = sizeof(DeviceWindow);
  const esp_err_t err = nvs_get_blob(handle, key.s, win, &size);
  if (err == ESP_OK && size == sizeof(DeviceWindow) && dev3_window_valid_(*win, window, metric_count, mark)) return 1;
  if (held != nullptr && err == ESP_OK && size == sizeof(DeviceWindow) && win->header.window_start % DEV3_WINDOW_SECONDS == 0) {
    const uint32_t other = win->header.window_start / DEV3_WINDOW_SECONDS;
    if (other != window && other % DEV3_KEY_WINDOWS == window % DEV3_KEY_WINDOWS &&
        dev3_window_valid_(*win, other, metric_count, mark)) {
      *held = other;
    }
  }
  const bool absent = err == ESP_OK || err == ESP_ERR_NVS_NOT_FOUND || err == ESP_ERR_NVS_INVALID_LENGTH;
  *win = DeviceWindow();
  win->header.metric_count = metric_count;
  win->header.layout_mark = mark;
  win->header.window_start = window * DEV3_WINDOW_SECONDS;
  if (!absent) ESP_LOGE(TAG, "V3 nvs_get_blob(%s) failed: %s", key.s, esp_err_to_name(err));
  return absent ? 0 : -1;
}

// Whether the key of `window` of device `id` holds a blob of that window, of any layout: 1 yes; 0 no (the key is absent or
// holds another window, another size or another format); -1 for any other NVS error. *buf is the buffer of the read.
static int dev3_key_window_(nvs_handle_t handle, const char *id, uint32_t window, DeviceWindow *buf) {
  const NvsKey key = device3_window_key_(id, window);
  if (buf == nullptr || key.s[0] == '\0') return -1;
  size_t size = sizeof(DeviceWindow);
  const esp_err_t err = nvs_get_blob(handle, key.s, buf, &size);
  if (err == ESP_ERR_NVS_NOT_FOUND || err == ESP_ERR_NVS_INVALID_LENGTH) return 0;
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "V3 nvs_get_blob(%s) failed: %s", key.s, esp_err_to_name(err));
    return -1;
  }
  return size == sizeof(DeviceWindow) && buf->header.magic == DEV3_MAGIC &&
                 buf->header.window_start % DEV3_WINDOW_SECONDS == 0 &&
                 buf->header.window_start / DEV3_WINDOW_SECONDS == window
             ? 1
             : 0;
}

// Reads the v3 meta of device `id`. Returns 1 for its meta; 0 for none (absent, another size or format); -1 for another NVS
// error; -2 when the key holds the meta of another device id (a hash collision).
static int dev3_meta_load_(nvs_handle_t handle, const char *id, DeviceWindowMeta *meta) {
  const NvsKey key = device3_meta_key_(id);
  if (meta == nullptr || key.s[0] == '\0') return -1;
  DeviceWindowMeta loaded;
  size_t size = sizeof(loaded);
  const esp_err_t err = nvs_get_blob(handle, key.s, &loaded, &size);
  if (err == ESP_ERR_NVS_NOT_FOUND || err == ESP_ERR_NVS_INVALID_LENGTH) return 0;
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "V3 nvs_get_blob(%s) failed: %s", key.s, esp_err_to_name(err));
    return -1;
  }
  if (size != sizeof(loaded) || loaded.magic != DEV3_MAGIC || loaded.version != DEV3_VERSION) return 0;
  if (std::strncmp(loaded.device_id, id, sizeof(loaded.device_id)) != 0) return -2;
  *meta = loaded;
  return 1;
}

static esp_err_t dev3_meta_save_(nvs_handle_t handle, const char *id, const DeviceWindowMeta &meta) {
  const NvsKey key = device3_meta_key_(id);
  if (key.s[0] == '\0') return ESP_FAIL;
  esp_err_t err = nvs_set_blob(handle, key.s, &meta, sizeof(meta));
  if (err == ESP_OK) err = nvs_commit(handle);
  if (err != ESP_OK) ESP_LOGE(TAG, "V3 meta write (%s) failed: %s", key.s, esp_err_to_name(err));
  return err;
}

// The result of the last persist cycle of one device in v3.
enum Dev3Result : uint8_t {
  DEV3_PENDING = 0,    // no cycle since the boot
  DEV3_OK = 1,         // at least one window or the meta was written
  DEV3_UNCHANGED = 2,  // v3 holds every point of RAM already
  DEV3_EMPTY = 3,      // the device has no point that v3 takes
  DEV3_NVS_LOW = 4,    // fewer free entries than dev3_min_free_(), or NVS had no room for a write
  DEV3_BUSY = 5,       // the store lock was held: the next cycle catches up
  DEV3_MISSING = 6,    // the id is not in devices[]
  DEV3_COLLISION = 7,  // the meta blob of the key holds another device id
  DEV3_ERROR = 8,      // an allocation, an NVS call or the read-back compare failed
};

static constexpr const char *dev3_result_name_(uint8_t result) {
  return result == DEV3_PENDING ? "pending"
       : result == DEV3_OK ? "ok"
       : result == DEV3_UNCHANGED ? "unchanged"
       : result == DEV3_EMPTY ? "empty"
       : result == DEV3_NVS_LOW ? "nvs_low"
       : result == DEV3_BUSY ? "busy"
       : result == DEV3_MISSING ? "missing"
       : result == DEV3_COLLISION ? "collision"
       : result == DEV3_ERROR ? "error" : "unknown";
}

// RAM only: the persist path and the boot restore write it, /api/storage-stats reads it, on two tasks. Both take a copy of
// one device's status through the two functions below, under g_dev_persist_status_mux.
struct Dev3Status {
  uint32_t writes_ok = 0;       // results OK since the boot
  uint32_t writes_skipped = 0;  // results UNCHANGED, EMPTY, NVS_LOW and BUSY since the boot
  uint32_t writes_failed = 0;   // results MISSING, COLLISION and ERROR since the boot
  uint32_t rejected = 0;        // points that the persist path did not take since the boot: not valid, a full row, or a
                                // window whose key holds another window
  uint32_t evicted = 0;         // windows that the persist path erased for room since the boot (PLAN-089 (c))
  uint32_t span = 0;            // refusal events at the span limit since boot, not points: each hourly cycle counts every
                                // RAM point of a refused window again (#275 item 7)
  uint32_t oldest_window = 0;   // from the device's meta, at the boot restore and after each cycle
  uint32_t newest_window = 0;
  uint32_t last_ms = 0;         // the duration of the device's last persist cycle
  uint16_t restored = 0;        // points that the boot restore took from v3
  uint8_t last_result = DEV3_PENDING;
  bool has_meta = false;
};
static Dev3Status g_dev3_status[PERSIST_DEVICE_ARRAY_LEN] = {};

static Dev3Status dev3_status_get_(int persist_index) {
  Dev3Status status;
  if (persist_index < 0 || persist_index >= PERSIST_DEVICE_COUNT) return status;
  portENTER_CRITICAL(&g_dev_persist_status_mux);
  status = g_dev3_status[persist_index];
  portEXIT_CRITICAL(&g_dev_persist_status_mux);
  return status;
}

static void dev3_status_put_(int persist_index, const Dev3Status &status) {
  if (persist_index < 0 || persist_index >= PERSIST_DEVICE_COUNT) return;
  portENTER_CRITICAL(&g_dev_persist_status_mux);
  g_dev3_status[persist_index] = status;
  portEXIT_CRITICAL(&g_dev_persist_status_mux);
}

static void dev3_status_result_(int persist_index, uint8_t result) {
  portENTER_CRITICAL(&g_dev_persist_status_mux);
  Dev3Status &status = g_dev3_status[persist_index];
  status.last_result = result;
  if (result == DEV3_BUSY) status.writes_skipped++;
  else status.writes_failed++;
  portEXIT_CRITICAL(&g_dev_persist_status_mux);
}

static void dev3_status_range_(int persist_index, uint32_t oldest_window, uint32_t newest_window) {
  portENTER_CRITICAL(&g_dev_persist_status_mux);
  Dev3Status &status = g_dev3_status[persist_index];
  status.has_meta = true;
  status.oldest_window = oldest_window;
  status.newest_window = newest_window;
  portEXIT_CRITICAL(&g_dev_persist_status_mux);
}

// The lock of v3: the hourly persist, each batch of the migration and the erase of the partition hold it. Created once by
// restore_all_devices_v3() at boot. Without it nothing is written.
static SemaphoreHandle_t g_dev3_lock = nullptr;

static bool dev3_lock_(TickType_t wait) {
  return g_dev3_lock != nullptr && xSemaphoreTake(g_dev3_lock, wait) == pdTRUE;
}

static void dev3_unlock_() {
  if (g_dev3_lock != nullptr) xSemaphoreGive(g_dev3_lock);
}

// A reader aborts if the history store changes during its read.
static uint32_t g_dev3_store_changes = 0;

static void dev3_store_changed_() {
  portENTER_CRITICAL(&g_dev_persist_status_mux);
  g_dev3_store_changes++;
  portEXIT_CRITICAL(&g_dev_persist_status_mux);
}

static uint32_t dev3_store_changes_() {
  portENTER_CRITICAL(&g_dev_persist_status_mux);
  const uint32_t changes = g_dev3_store_changes;
  portEXIT_CRITICAL(&g_dev_persist_status_mux);
  return changes;
}

enum Dev3DeleteState : uint8_t {
  DEV3_DEL_NONE = 0, DEV3_DEL_SCHEDULED = 1, DEV3_DEL_RUNNING = 2, DEV3_DEL_DONE = 3, DEV3_DEL_FAILED = 4, DEV3_DEL_REFUSED = 5,
};
static constexpr int DEV3_DELETE_ALL = -1;
struct Dev3DeleteStatus {
  uint32_t finished_epoch = 0;
  uint32_t stack_free = 0;
  uint16_t erased = 0;
  uint16_t failed = 0;
  int16_t persist_index = DEV3_DELETE_ALL;
  uint8_t state = DEV3_DEL_NONE;
};
static Dev3DeleteStatus g_dev3_delete = {};
static bool g_dev3_delete_reserved = false;

static constexpr const char *dev3_delete_state_name_(uint8_t state) {
  switch (state) {
    case DEV3_DEL_SCHEDULED: return "scheduled";
    case DEV3_DEL_RUNNING: return "running";
    case DEV3_DEL_DONE: return "done";
    case DEV3_DEL_FAILED: return "failed";
    case DEV3_DEL_REFUSED: return "refused";
    default: return "none";
  }
}

static Dev3DeleteStatus dev3_delete_get_(bool *reserved) {
  portENTER_CRITICAL(&g_dev_persist_status_mux);
  const Dev3DeleteStatus status = g_dev3_delete;
  if (reserved != nullptr) *reserved = g_dev3_delete_reserved;
  portEXIT_CRITICAL(&g_dev_persist_status_mux);
  return status;
}

static void dev3_delete_put_(const Dev3DeleteStatus &status, bool reserved) {
  portENTER_CRITICAL(&g_dev_persist_status_mux);
  g_dev3_delete = status;
  g_dev3_delete_reserved = reserved;
  portEXIT_CRITICAL(&g_dev_persist_status_mux);
}

static bool dev3_delete_reserved_() {
  bool reserved;
  dev3_delete_get_(&reserved);
  return reserved;
}

enum Dev3Admit : uint8_t {
  DEV3_ADMIT_OK = 0, DEV3_ADMIT_UNKNOWN = 1, DEV3_ADMIT_LOCKED = 2, DEV3_ADMIT_RESERVED = 4,
  DEV3_ADMIT_IMPORTING = 5, DEV3_ADMIT_CLOCK = 6,
};

static constexpr uint32_t DEV3_CLEAR_PENDING_ALL = 0x80000000u;
static uint32_t g_dev3_clear_pending = 0;

static constexpr uint32_t dev3_clear_pending_bit_(int persist_index) {
  return persist_index == DEV3_DELETE_ALL ? DEV3_CLEAR_PENDING_ALL : 1u << persist_index;
}

static void dev3_clear_pending_mark_(int persist_index, bool pending) {
  const uint32_t bit = dev3_clear_pending_bit_(persist_index);
  portENTER_CRITICAL(&g_dev_persist_status_mux);
  if (pending) g_dev3_clear_pending |= bit;
  else if (persist_index == DEV3_DELETE_ALL) g_dev3_clear_pending = 0;
  else g_dev3_clear_pending &= ~bit;
  portEXIT_CRITICAL(&g_dev_persist_status_mux);
}

static uint32_t dev3_clear_pending_take_() {
  portENTER_CRITICAL(&g_dev_persist_status_mux);
  const uint32_t pending = g_dev3_clear_pending;
  g_dev3_clear_pending = 0;
  portEXIT_CRITICAL(&g_dev_persist_status_mux);
  return pending;
}

enum Dev3ImportState : uint8_t {
  DEV3_IMP_NONE = 0, DEV3_IMP_OPEN = 1, DEV3_IMP_FINISHING = 2, DEV3_IMP_DONE = 3, DEV3_IMP_EXPIRED = 4, DEV3_IMP_FAILED = 5,
};
struct Dev3ImportStatus {
  uint32_t written = 0, kept = 0, invalid = 0, span = 0, full = 0, room = 0, stack_free = 0;
  uint32_t session = 0;
  int16_t persist_index = -1;
  int8_t metric_index = -1;
  uint8_t row = 0;
  uint8_t state = DEV3_IMP_NONE;
};
static constexpr int DEV3_IMPORT_QUEUE = 256;
static constexpr int DEV3_IMPORT_BATCH = 64;
static constexpr uint32_t DEV3_IMPORT_IDLE_MS = 60000;
static Dev3ImportStatus g_dev3_import = {};
static bool g_dev3_import_reserved = false;
static bool g_dev3_import_finish = false;
static uint32_t g_dev3_import_last_ms = 0;
static HistEntry g_dev3_import_queue[DEV3_IMPORT_QUEUE];
static uint32_t g_dev3_import_head = 0;
static uint32_t g_dev3_import_tail = 0;
static uint8_t g_dev3_import_ended = DEV3_IMP_NONE;

static constexpr const char *dev3_import_state_name_(uint8_t state) {
  switch (state) {
    case DEV3_IMP_OPEN: return "open";
    case DEV3_IMP_FINISHING: return "finishing";
    case DEV3_IMP_DONE: return "done";
    case DEV3_IMP_EXPIRED: return "expired";
    case DEV3_IMP_FAILED: return "failed";
    default: return "none";
  }
}

static Dev3ImportStatus dev3_import_get_(bool *reserved, uint32_t *queued) {
  portENTER_CRITICAL(&g_dev_persist_status_mux);
  const Dev3ImportStatus status = g_dev3_import;
  if (reserved != nullptr) *reserved = g_dev3_import_reserved;
  if (queued != nullptr) *queued = g_dev3_import_tail - g_dev3_import_head;
  portEXIT_CRITICAL(&g_dev_persist_status_mux);
  return status;
}

static bool dev3_import_reserved_() {
  bool reserved;
  dev3_import_get_(&reserved, nullptr);
  return reserved;
}

static uint32_t dev3_session_seed_() {
  const uint32_t seed = esp_random();
  return seed == 0 ? 1 : seed;
}

static void dev3_import_open_(int persist_index, int metric_index, int row, uint32_t now_ms) {
  const uint32_t seed = dev3_import_get_(nullptr, nullptr).session == 0 ? dev3_session_seed_() : 1;
  portENTER_CRITICAL(&g_dev_persist_status_mux);
  const uint32_t next = g_dev3_import.session == 0 ? seed : g_dev3_import.session + 1;
  g_dev3_import = Dev3ImportStatus();
  g_dev3_import.session = next == 0 ? 1 : next;
  g_dev3_import.persist_index = (int16_t) persist_index;
  g_dev3_import.metric_index = (int8_t) metric_index;
  g_dev3_import.row = (uint8_t) row;
  g_dev3_import.state = DEV3_IMP_OPEN;
  g_dev3_import_reserved = true;
  g_dev3_import_finish = false;
  g_dev3_import_last_ms = now_ms;
  g_dev3_import_head = g_dev3_import_tail = 0;
  g_dev3_import_ended = DEV3_IMP_NONE;
  portEXIT_CRITICAL(&g_dev_persist_status_mux);
}

static void dev3_import_counts_put_(const Dev3ImportStatus &counts) {
  portENTER_CRITICAL(&g_dev_persist_status_mux);
  g_dev3_import.written = counts.written;
  g_dev3_import.kept = counts.kept;
  g_dev3_import.invalid = counts.invalid;
  g_dev3_import.span = counts.span;
  g_dev3_import.full = counts.full;
  g_dev3_import.room = counts.room;
  portEXIT_CRITICAL(&g_dev_persist_status_mux);
}

static void dev3_import_end_(bool failed, uint32_t stack_free) {
  portENTER_CRITICAL(&g_dev_persist_status_mux);
  g_dev3_import.state = failed ? (uint8_t) DEV3_IMP_FAILED : g_dev3_import_ended;
  g_dev3_import.stack_free = stack_free;
  g_dev3_import_head = g_dev3_import_tail = 0;
  g_dev3_import_finish = false;
  g_dev3_import_ended = DEV3_IMP_NONE;
  g_dev3_import_reserved = false;
  portEXIT_CRITICAL(&g_dev_persist_status_mux);
}

static const char *dev3_import_uint_(const char *s, uint32_t *result) {
  uint32_t value = 0;
  int digits = 0;
  while (*s >= '0' && *s <= '9') {
    const uint32_t digit = (uint32_t) (*s - '0');
    if (++digits > 10 || value > (UINT32_MAX - digit) / 10) return nullptr;
    value = 10 * value + digit;
    s++;
  }
  *result = value;
  return digits == 0 ? nullptr : s;
}

static uint32_t dev3_import_session_of_(const char *s, const char **rest) {
  *rest = nullptr;
  uint32_t number = 0;
  const char *end = dev3_import_uint_(s, &number);
  if (end == nullptr || number == 0 || (*end != '/' && *end != '\0')) return 0;
  if (*end == '/') *rest = end + 1;
  return number;
}

static const char *dev3_import_point_(const char *s, HistEntry *point) {
  uint32_t epoch;
  const char *end = dev3_import_uint_(s, &epoch);
  if (end == nullptr || *end != ',') return nullptr;
  const char *value = end + 1;
  float parsed = NAN;
  if (*value != ';' && *value != '\0') {
    if (std::isspace((unsigned char) *value)) return nullptr;
    char *after;
    parsed = std::strtof(value, &after);
    if (after == value || !std::isfinite(parsed) || (*after != ';' && *after != '\0')) return nullptr;
    value = after;
  }
  *point = {epoch, parsed};
  return *value == ';' ? value + 1 : value;
}

static int dev3_import_parse_(const char *data) {
  int count = 0;
  HistEntry point;
  while (*data != '\0') {
    data = dev3_import_point_(data, &point);
    if (data == nullptr || ++count > DEV3_IMPORT_QUEUE) return -1;
  }
  return count > 0 ? count : -1;
}

enum Dev3ImportPush : uint8_t { DEV3_PUSH_QUEUED = 0, DEV3_PUSH_BAD = 1, DEV3_PUSH_NONE = 2, DEV3_PUSH_FULL = 3 };

// Called only under the status mux.
static bool dev3_import_matches_(uint32_t session) {
  return session != 0 && session == g_dev3_import.session && g_dev3_import_ended == DEV3_IMP_NONE;
}

static uint8_t dev3_import_push_(uint32_t session, const char *data, uint32_t now_ms, int *queued) {
  *queued = 0;
  const int count = dev3_import_parse_(data);
  if (count < 0) return DEV3_PUSH_BAD;
  portENTER_CRITICAL(&g_dev_persist_status_mux);
  if (!dev3_import_matches_(session) || g_dev3_import.state != DEV3_IMP_OPEN) {
    portEXIT_CRITICAL(&g_dev_persist_status_mux);
    return DEV3_PUSH_NONE;
  }
  g_dev3_import_last_ms = now_ms;
  const uint32_t tail = g_dev3_import_tail;
  const uint32_t used = tail - g_dev3_import_head;
  portEXIT_CRITICAL(&g_dev_persist_status_mux);
  if (used + (uint32_t) count > DEV3_IMPORT_QUEUE) return DEV3_PUSH_FULL;

  // Only the HTTP task writes these unpublished slots. The worker reads up to the published tail.
  for (int i = 0; i < count; i++) {
    data = dev3_import_point_(data, &g_dev3_import_queue[(tail + i) % DEV3_IMPORT_QUEUE]);
  }
  portENTER_CRITICAL(&g_dev_persist_status_mux);
  const bool open = dev3_import_matches_(session) && g_dev3_import.state == DEV3_IMP_OPEN;
  if (open) g_dev3_import_tail = tail + count;
  portEXIT_CRITICAL(&g_dev_persist_status_mux);
  if (!open) return DEV3_PUSH_NONE;
  *queued = count;
  return DEV3_PUSH_QUEUED;
}

static bool dev3_import_finish_(uint32_t session) {
  portENTER_CRITICAL(&g_dev_persist_status_mux);
  const bool active = dev3_import_matches_(session) &&
                      (g_dev3_import.state == DEV3_IMP_OPEN || g_dev3_import.state == DEV3_IMP_FINISHING);
  if (active) {
    g_dev3_import.state = DEV3_IMP_FINISHING;
    g_dev3_import_finish = true;
  }
  portEXIT_CRITICAL(&g_dev_persist_status_mux);
  return active;
}

static int dev3_import_take_(HistEntry *out, int max, bool *ended) {
  portENTER_CRITICAL(&g_dev_persist_status_mux);
  const uint32_t now_ms = (uint32_t) (esp_timer_get_time() / 1000);
  const int queued = (int) (g_dev3_import_tail - g_dev3_import_head);
  const int count = queued < max ? queued : max;
  for (int i = 0; i < count; i++) {
    out[i] = g_dev3_import_queue[g_dev3_import_head++ % DEV3_IMPORT_QUEUE];
  }
  if (count == 0 && g_dev3_import_ended == DEV3_IMP_NONE) {
    if (g_dev3_import_finish) g_dev3_import_ended = DEV3_IMP_DONE;
    else if (now_ms - g_dev3_import_last_ms >= DEV3_IMPORT_IDLE_MS) g_dev3_import_ended = DEV3_IMP_EXPIRED;
  }
  *ended = g_dev3_import_ended != DEV3_IMP_NONE;
  portEXIT_CRITICAL(&g_dev_persist_status_mux);
  return count;
}

enum Dev3CountState : uint8_t { DEV3_CNT_NONE = 0, DEV3_CNT_SCHEDULED = 1, DEV3_CNT_RUNNING = 2, DEV3_CNT_DONE = 3, DEV3_CNT_FAILED = 4 };
struct Dev3KeyCount {
  uint32_t d3 = 0, ds = 0, dm = 0, m3 = 0, finished_epoch = 0, stack_free = 0;
  int16_t persist_index = -1;
  uint8_t state = DEV3_CNT_NONE;
};
static Dev3KeyCount g_dev3_keys = {};

static constexpr const char *dev3_count_state_name_(uint8_t state) {
  switch (state) {
    case DEV3_CNT_SCHEDULED: return "scheduled";
    case DEV3_CNT_RUNNING: return "running";
    case DEV3_CNT_DONE: return "done";
    case DEV3_CNT_FAILED: return "failed";
    default: return "none";
  }
}

static Dev3KeyCount dev3_keys_get_() {
  portENTER_CRITICAL(&g_dev_persist_status_mux);
  const Dev3KeyCount count = g_dev3_keys;
  portEXIT_CRITICAL(&g_dev_persist_status_mux);
  return count;
}

static void dev3_keys_put_(const Dev3KeyCount &count) {
  portENTER_CRITICAL(&g_dev_persist_status_mux);
  g_dev3_keys = count;
  portEXIT_CRITICAL(&g_dev_persist_status_mux);
}

static constexpr int DEV3_CENSUS_FOREIGN = 4;
static constexpr int DEV3_CENSUS_ROWS = PERSIST_DEVICE_COUNT + DEV3_CENSUS_FOREIGN;

struct Dev3CensusRow {
  uint32_t hash = 0;
  uint32_t d3 = 0, m3 = 0, ds = 0, dm = 0;
  uint8_t v3 = 0, ring = 0;
};

struct Dev3Census {
  uint32_t total = 0, old_meta = 0, old_seg = 0, m3_mig = 0;
  uint32_t other = 0, other_ns = 0, foreign_over = 0;
  uint32_t finished_epoch = 0, stack_free = 0;
  uint8_t state = DEV3_CNT_NONE;
  uint8_t foreign = 0;
};

static Dev3Census g_dev3_census;
static Dev3CensusRow g_dev3_census_rows[DEV3_CENSUS_ROWS];

static Dev3Census dev3_census_get_(Dev3CensusRow *rows = nullptr) {
  portENTER_CRITICAL(&g_dev_persist_status_mux);
  const Dev3Census census = g_dev3_census;
  if (rows != nullptr && census.state == DEV3_CNT_DONE) {
    std::memcpy(rows, g_dev3_census_rows, sizeof(g_dev3_census_rows));
  }
  portEXIT_CRITICAL(&g_dev_persist_status_mux);
  return census;
}

static void dev3_census_put_(const Dev3Census &census, const Dev3CensusRow *rows = nullptr) {
  portENTER_CRITICAL(&g_dev_persist_status_mux);
  if (rows != nullptr) std::memcpy(g_dev3_census_rows, rows, sizeof(g_dev3_census_rows));
  g_dev3_census = census;
  portEXIT_CRITICAL(&g_dev_persist_status_mux);
}

static const char *dev3_owner_name_(uint8_t owner) {
  return owner == 0 ? "none" : owner == 1 ? "own" : "refused";
}

static int dev3_persist_index_of_(const char *device_id) {
  if (device_id == nullptr || *device_id == '\0') return -1;
  for (int p = 0; p < PERSIST_DEVICE_COUNT; ++p) {
    if (std::strcmp(PERSIST_DEVICE_IDS[p], device_id) == 0) return p;
  }
  return -1;
}

static int dev3_delete_key_class_(const char *key, const char *meta3) {
  if (key == nullptr || meta3 == nullptr || std::strlen(meta3) != 11) return 0;
  const size_t length = std::strlen(key);
  if (length != 11 && length != 15) return 0;
  if (std::memcmp(key + 2, meta3 + 2, 9) != 0) return 0;
  if (length == 11) {
    if (std::memcmp(key, "dm", 2) == 0) return 3;
    return std::memcmp(key, "m3", 2) == 0 ? 4 : 0;
  }
  if (key[11] != '_') return 0;
  for (int i = 12; i < 15; ++i) {
    const char digit = key[i];
    if (!(digit >= '0' && digit <= '9') && !(digit >= 'a' && digit <= 'f')) return 0;
  }
  if (std::memcmp(key, "d3", 2) == 0) return 1;
  return std::memcmp(key, "ds", 2) == 0 ? 2 : 0;
}

static void dev3_census_key_(const nvs_entry_info_t &entry, Dev3Census &census, Dev3CensusRow *rows) {
  ++census.total;
  if (std::strcmp(entry.namespace_name, HISTORY_NAMESPACE) != 0) {
    ++census.other_ns;
    return;
  }
  const char *key = entry.key;
  if (std::strcmp(key, "hist_meta") == 0) {
    ++census.old_meta;
    return;
  }
  if (std::strcmp(key, "m3_mig") == 0) {
    ++census.m3_mig;
    return;
  }
  const size_t length = std::strlen(key);
  if (length == 7 && std::memcmp(key, "seg_", 4) == 0 && std::strspn(key + 4, "0123456789") == 3) {
    ++census.old_seg;
    return;
  }
  char meta_key[12] = {};
  if (length >= 11 && key[2] == '_') std::memcpy(meta_key, key, 11);
  const int kind = dev3_delete_key_class_(key, meta_key);
  if (kind == 0 || std::strspn(meta_key + 3, "0123456789abcdef") != 8) {
    ++census.other;
    return;
  }
  const uint32_t hash = (uint32_t) std::strtoul(meta_key + 3, nullptr, 16);
  const int used = PERSIST_DEVICE_COUNT + census.foreign;
  int i = 0;
  while (i < used && rows[i].hash != hash) ++i;
  if (i == used) {
    if (census.foreign == DEV3_CENSUS_FOREIGN) {
      ++census.foreign_over;
      return;
    }
    ++census.foreign;
    rows[i].hash = hash;
  }
  switch (kind) {
    case 1: ++rows[i].d3; break;
    case 2: ++rows[i].ds; break;
    case 3: ++rows[i].dm; break;
    case 4: ++rows[i].m3; break;
  }
}

template <typename Meta>
static uint8_t dev3_census_owner_(nvs_handle_t handle, const char *kind, uint32_t hash, uint32_t magic, uint16_t version) {
  char key[12];
  snprintf(key, sizeof(key), "%s_%08x", kind, (unsigned) hash);
  Meta meta;
  size_t size = sizeof(meta);
  const esp_err_t err = nvs_get_blob(handle, key, &meta, &size);
  if (err == ESP_ERR_NVS_NOT_FOUND) return 0;
  if (err != ESP_OK || size != sizeof(meta) || meta.magic != magic || meta.version != version) return 2;
  meta.device_id[sizeof(meta.device_id) - 1] = '\0';
  return device_id_hash_(meta.device_id) == hash ? 1 : 2;
}

template <typename Meta>
static int dev3_delete_owner_(nvs_handle_t handle, const char *key, uint32_t magic, uint16_t version, const char *id) {
  Meta meta;
  size_t size = sizeof(meta);
  const esp_err_t err = nvs_get_blob(handle, key, &meta, &size);
  if (err == ESP_ERR_NVS_NOT_FOUND) return 0;
  if (err != ESP_OK || size != sizeof(meta) || meta.magic != magic || meta.version != version) return -1;
  meta.device_id[sizeof(meta.device_id) - 1] = '\0';
  return std::strcmp(meta.device_id, id) == 0 ? 1 : -1;
}

static constexpr int DEV3_DELETE_BATCH = 128;
static bool dev3_delete_class_(nvs_handle_t handle, const char *meta3, int cls, uint16_t *erased, uint16_t *failed) {
  NvsKey *keys = new (std::nothrow) NvsKey[DEV3_DELETE_BATCH];
  if (keys == nullptr) {
    ++*failed;
    return false;
  }
  bool ok = true;
  size_t calls = 0;
  while (true) {
    int count = 0;
    nvs_iterator_t iterator = nullptr;
    esp_err_t err = nvs_entry_find_in_handle(handle, NVS_TYPE_ANY, &iterator);
    while (err == ESP_OK) {
      nvs_entry_info_t info;
      err = nvs_entry_info(iterator, &info);
      maybe_yield_nvs_scan_(++calls);
      if (err != ESP_OK) break;
      if (dev3_delete_key_class_(info.key, meta3) == cls) {
        std::memcpy(keys[count++].s, info.key, sizeof(NvsKey::s));
        if (count == DEV3_DELETE_BATCH) break;
      }
      err = nvs_entry_next(&iterator);
    }
    nvs_release_iterator(iterator);
    if (err != ESP_OK && err != ESP_ERR_NVS_NOT_FOUND) {
      ok = false;
      break;
    }
    if (count == 0) break;

    bool erase_failed = false;
    for (int i = 0; i < count; ++i) {
      maybe_yield_nvs_scan_(++calls);
      err = nvs_erase_key(handle, keys[i].s);
      if (err == ESP_OK) {
        ++*erased;
      } else if (err != ESP_ERR_NVS_NOT_FOUND) {
        ++*failed;
        erase_failed = true;
        break;
      }
    }
    const esp_err_t commit = nvs_commit(handle);
    if (erase_failed || commit != ESP_OK) {
      if (!erase_failed) ++*failed;
      ok = false;
      break;
    }
  }
  delete[] keys;
  return ok;
}

static uint8_t dev3_delete_device_(int persist_index, uint16_t *erased, uint16_t *failed) {
  const char *id = PERSIST_DEVICE_IDS[persist_index];
  nvs_handle_t handle;
  const esp_err_t err = nvs_open_from_partition(HISTORY_PARTITION_LABEL, HISTORY_NAMESPACE, NVS_READWRITE, &handle);
  if (err == ESP_ERR_NVS_NOT_FOUND) return DEV3_DEL_DONE;
  if (err != ESP_OK) return DEV3_DEL_FAILED;

  const NvsKey meta3 = device3_meta_key_(id);
  const int v3_owner = dev3_delete_owner_<DeviceWindowMeta>(handle, meta3.s, DEV3_MAGIC, DEV3_VERSION, id);
  const int ring_owner = dev3_delete_owner_<DeviceHistoryMeta>(handle, device_meta_key_(id).s, DEV_HIST_MAGIC, DEV_HIST_VERSION, id);
  if (v3_owner < 0 || ring_owner < 0) {
    nvs_close(handle);
    return DEV3_DEL_REFUSED;
  }
  const bool ok =
      (v3_owner == 0 || dev3_delete_class_(handle, meta3.s, 1, erased, failed)) &&
      (ring_owner == 0 || (dev3_delete_class_(handle, meta3.s, 2, erased, failed) &&
                           dev3_delete_class_(handle, meta3.s, 3, erased, failed))) &&
      (v3_owner == 0 || dev3_delete_class_(handle, meta3.s, 4, erased, failed));
  nvs_close(handle);
  return ok ? DEV3_DEL_DONE : DEV3_DEL_FAILED;
}

static void dev3_delete_clear_ram_(int persist_index) {
  if (persist_index == DEV3_DELETE_ALL) {
    clear_runtime_histories_();
    for (int i = 0; i < PERSIST_DEVICE_COUNT; ++i) {
      dev3_status_put_(i, Dev3Status());
    }
    return;
  }
  const int device_index = find_device_index_(PERSIST_DEVICE_IDS[persist_index]);
  for (int row = 0; row < 2; ++row) {
    HistoryBuffer *history = dev_row_buffer_(device_index, row);
    if (history != nullptr) history->clear();
  }
  dev3_status_put_(persist_index, Dev3Status());
}

// The window and metadata of one device while a persist cycle or import updates it.
struct Dev3Cache {
  DeviceWindow win;
  DeviceWindowMeta meta;
  uint32_t window = 0;
  uint32_t mark = 0;
  int device_index = -1;
  uint8_t metric_count = 0;
  bool loaded = false;        // win holds the blob of `window`, or an empty window
  bool dirty = false;         // win differs from the blob
  bool meta_fetched = false;  // the meta key was read
  bool has_meta = false;      // meta holds the device's meta, or the one that was written
  bool collision = false;
};

static constexpr bool dev3_span_ok_(uint32_t oldest, uint32_t newest, uint32_t window) {
  return (newest > window ? newest : window) - (oldest < window ? oldest : window) < DEV3_KEY_WINDOWS;
}
static_assert(dev3_span_ok_(1, 2, 4096), "a span of 4096 windows fits");
static_assert(!dev3_span_ok_(1, 2, 4097), "a span of 4097 windows does not fit");

static bool dev3_cache_span_ok_(const Dev3Cache &cache, uint32_t window) {
  return !cache.has_meta || dev3_span_ok_(cache.meta.oldest_window, cache.meta.newest_window, window);
}

// Work and counters for one hourly persist or import batch.
struct Dev3Work {
  nvs_handle_t handle = 0;
  uint32_t now = 0;               // the valid clock of the cycle or the run
  DeviceWindow *verify = nullptr; // the buffer of the read-back
  int ops = 0;                    // NVS calls, for the yield
  uint32_t points = 0;            // points put: new, or of another value
  uint32_t dropped = 0;           // points that a full row refused, or of a row that the device does not persist
  uint32_t invalid = 0;           // points that dev3_epoch_valid_() refuses
  uint32_t span = 0;              // points the span limit refused
  uint32_t blobs = 0;             // windows and metas written
  bool skip_occupied = false;     // the hourly writer: a window whose key holds another window is passed, not a failure
  bool import = false;            // keep room above the hourly writer's eviction reserve
  bool import_room_refused = false;
  bool low = false;               // too few free entries, or no room for a write: nothing more is written
  bool failed = false;            // an NVS error, a failed write or a failed compare: nothing more is written
  uint32_t occupied = 0;          // windows whose key holds another window: never overwritten (PLAN-089 (c)), not written
};

static void dev3_cache_init_(Dev3Cache *cache, int persist_index) {
  *cache = Dev3Cache();
  cache->device_index = find_device_index_(PERSIST_DEVICE_IDS[persist_index]);
  cache->metric_count = PERSIST_METRIC_COUNTS[persist_index];
  cache->mark = dev3_layout_mark_(cache->device_index);
}

// Marks the work failed after the error `err` of a write. A partition without room is "low", not an error.
static void dev3_write_failed_(Dev3Work &work, esp_err_t err) {
  if (err == ESP_ERR_NVS_NOT_ENOUGH_SPACE) work.low = true;
  work.failed = true;
}

// Checks the guard of free entries before each write: the write of `entries` must leave the guard free. false when nothing
// may be written (R11 external round, X7: a check once a cycle let a device write several windows below the guard).
static bool dev3_room_(Dev3Work &work, uint32_t entries) {
  if (work.failed) return false;
  nvs_stats_t stats{};
  if (nvs_get_stats(HISTORY_PARTITION_LABEL, &stats) != ESP_OK) {
    ESP_LOGE(TAG, "V3 nvs_get_stats(%s) failed", HISTORY_PARTITION_LABEL);
    work.failed = true;
    return false;
  }
  const uint32_t min_free = dev3_min_free_((uint32_t) stats.total_entries);
  const uint32_t reserve = work.import ? DEV3_IMPORT_ROOM : 0;
  if (stats.free_entries < min_free + reserve + entries) {
    work.import_room_refused = work.import;
    work.low = true;
    work.failed = true;
    return false;
  }
  return true;
}

// Reads the meta of persistent device p into the cache, once. false after an NVS error, or when the key holds the meta of
// another device id.
static bool dev3_meta_fetch_(Dev3Work &work, int p, Dev3Cache &cache) {
  if (work.failed) return false;
  if (cache.meta_fetched) return true;
  maybe_yield_nvs_scan_(++work.ops);
  const int loaded = dev3_meta_load_(work.handle, PERSIST_DEVICE_IDS[p], &cache.meta);
  if (loaded < 0) {
    cache.collision = loaded == -2;
    work.failed = true;
    return false;
  }
  cache.meta_fetched = true;
  cache.has_meta = loaded == 1;
  return true;
}

// Saves `meta` as the meta of persistent device p; the cache takes it only when the write succeeded, so that the status
// never shows a range that NVS does not hold. false after a failure.
static bool dev3_meta_write_(Dev3Work &work, int p, Dev3Cache &cache, const DeviceWindowMeta &meta) {
  maybe_yield_nvs_scan_(++work.ops);
  const esp_err_t err = dev3_meta_save_(work.handle, PERSIST_DEVICE_IDS[p], meta);
  if (err != ESP_OK) {
    dev3_write_failed_(work, err);
    return false;
  }
  cache.meta = meta;
  cache.has_meta = true;
  work.blobs++;
  return true;
}

// Makes the meta of persistent device p cover `window` before a blob of that window is written: a device without a meta gets
// one of just that window, and a meta of another layout takes this layout; a window below oldest_window lowers it, one above
// newest_window raises it, and nothing lowers newest_window, so that it is always the newest window written and the boot
// restore reads the newest blobs (R11 external round, X8; R11 re-audit, Astra M1 and Gemini F-09: not the clock's window).
// The meta is saved before the blob, so a restart between the two finds a range with a window that has no blob yet.
static bool dev3_meta_cover_(Dev3Work &work, int p, Dev3Cache &cache, uint32_t window) {
  if (!dev3_meta_fetch_(work, p, cache)) return false;
  DeviceWindowMeta meta = cache.meta;
  bool save = false;
  if (!cache.has_meta) {
    meta = DeviceWindowMeta();
    meta.metric_count = cache.metric_count;
    meta.layout_mark = cache.mark;
    meta.oldest_window = window;
    meta.newest_window = window;
    std::strncpy(meta.device_id, PERSIST_DEVICE_IDS[p], DEVICE_ID_MAX_LEN);
    meta.device_id[DEVICE_ID_MAX_LEN] = '\0';
    save = true;
  } else if (meta.metric_count != cache.metric_count || meta.layout_mark != cache.mark) {
    // A meta of another layout keeps its range: the windows of the old layout read as absent, and leave for room.
    meta.metric_count = cache.metric_count;
    meta.layout_mark = cache.mark;
    save = true;
  }
  if (window < meta.oldest_window) {
    meta.oldest_window = window;
    save = true;
  }
  if (window > meta.newest_window) {
    meta.newest_window = window;
    save = true;
  }
  if (!save) return true;
  if (!dev3_room_(work, dev_nvs_blob_entries_(sizeof(DeviceWindowMeta)))) return false;
  return dev3_meta_write_(work, p, cache, meta);
}

// Writes the cached window of persistent device p when it changed, reads it back and compares. false after a failure.
static bool dev3_cache_flush_(Dev3Work &work, int p, Dev3Cache &cache) {
  if (work.failed) return false;
  if (!cache.loaded || !cache.dirty) return true;
  // The room of the window and of a meta that its cover may write, before either is written.
  if (!dev3_room_(work, dev_nvs_blob_entries_(sizeof(DeviceWindow)) + dev_nvs_blob_entries_(sizeof(DeviceWindowMeta)))) {
    return false;
  }
  if (!dev3_meta_cover_(work, p, cache, cache.window)) return false;
  const NvsKey key = device3_window_key_(PERSIST_DEVICE_IDS[p], cache.window);
  cache.win.header.saved_at_epoch = work.now;
  maybe_yield_nvs_scan_(++work.ops);
  esp_err_t err = nvs_set_blob(work.handle, key.s, &cache.win, sizeof(DeviceWindow));
  if (err == ESP_OK) err = nvs_commit(work.handle);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "V3 window %s: the write failed (%s)", key.s, esp_err_to_name(err));
    dev3_write_failed_(work, err);
    return false;
  }
  size_t size = sizeof(DeviceWindow);
  maybe_yield_nvs_scan_(++work.ops);
  err = nvs_get_blob(work.handle, key.s, work.verify, &size);
  if (err != ESP_OK || size != sizeof(DeviceWindow) || std::memcmp(work.verify, &cache.win, sizeof(DeviceWindow)) != 0) {
    ESP_LOGE(TAG, "V3 window %s: the read-back failed or differs (%s)", key.s, esp_err_to_name(err));
    work.failed = true;
    return false;
  }
  cache.dirty = false;
  work.blobs++;
  return true;
}

// Makes `window` the cached window of persistent device p, after writing another one that changed. false after a failure.
// A key that holds a valid blob of another window of this device (a key serves one window every DEV3_KEY_WINDOWS windows)
// never takes `window`: the window is counted in `occupied`, so that no window is ever overwritten because of the clock (R11
// external round, X1; PLAN-089 (c)); the migration then stops, and the hourly writer passes the window (skip_occupied).
static bool dev3_cache_seek_(Dev3Work &work, int p, Dev3Cache &cache, uint32_t window) {
  if (work.failed) return false;
  if (cache.loaded && cache.window == window) return true;
  if (!dev3_cache_flush_(work, p, cache)) return false;
  cache.loaded = false;
  maybe_yield_nvs_scan_(++work.ops);
  uint32_t held = UINT32_MAX;
  if (dev3_window_load_(work.handle, PERSIST_DEVICE_IDS[p], window, cache.metric_count, cache.mark, &cache.win, &held) < 0) {
    work.failed = true;
    return false;
  }
  if (held != UINT32_MAX) {
    ESP_LOGE(TAG, "V3 window %u of %s: its key holds window %u; nothing is written",
             (unsigned) window, PERSIST_DEVICE_IDS[p], (unsigned) held);
    work.occupied++;
    if (!work.skip_occupied) work.failed = true;
    return false;
  }
  cache.window = window;
  cache.loaded = true;
  cache.dirty = false;
  return true;
}

// Puts one point into row `row` of the cached window and counts what it did.
static void dev3_cache_put_(Dev3Work &work, Dev3Cache &cache, int row, const HistEntry &point, bool replace) {
  const int put = dev3_row_put_(cache.win.data[row], &cache.win.header.counts[row], DEV3_POINTS, point.epoch, point.value,
                                replace);
  if (put < 0) {
    work.dropped++;
  } else if (put > 0) {
    cache.dirty = true;
    work.points++;
  }
}

static constexpr uint32_t DEV3_IMPORT_HEADROOM = 64;
static constexpr uint32_t dev3_import_horizon_(uint32_t now) {
  return now < HISTORY_VALID_EPOCH_MIN ? 0 :
      now / DEV3_WINDOW_SECONDS + DEV3_FUTURE_SECONDS / DEV3_WINDOW_SECONDS + DEV3_IMPORT_HEADROOM - (DEV3_KEY_WINDOWS - 1);
}
static_assert(dev3_import_horizon_(0) == 0, "an unset clock has no import horizon");
static_assert(dev3_import_horizon_(HISTORY_VALID_EPOCH_MIN) == HISTORY_VALID_EPOCH_MIN / DEV3_WINDOW_SECONDS + 4 + 64 - 4095,
              "the import horizon stays 64 windows inside the reader's range");

static constexpr uint32_t DEV3_IMPORT_FUTURE_SECONDS = 900;
static constexpr bool dev3_import_epoch_ok_(uint32_t epoch, uint32_t now) {
  return now >= HISTORY_VALID_EPOCH_MIN && dev3_epoch_valid_(epoch, now) &&
         (epoch <= now || epoch - now <= DEV3_IMPORT_FUTURE_SECONDS);
}

static bool dev3_import_batch_(Dev3Work &work, int p, Dev3Cache &cache, int row, const HistEntry *points, int count,
                               Dev3ImportStatus *counts) {
  work.import = true;
  work.skip_occupied = true;
  dev3_cache_init_(&cache, p);
  if (!dev3_meta_fetch_(work, p, cache)) return false;

  enum Outcome : uint8_t { Pending, Invalid, Span, Kept, Full, Written, Room };
  Outcome outcome[DEV3_IMPORT_BATCH] = {};
  for (int i = 0; i < count; i++) {
    if (!dev3_import_epoch_ok_(points[i].epoch, work.now)) {
      outcome[i] = Invalid;
      counts->invalid++;
    }
  }
  const uint32_t horizon = dev3_import_horizon_(work.now);
  while (true) {
    uint32_t window = UINT32_MAX;
    for (int i = 0; i < count; i++) {
      if (outcome[i] == Pending && points[i].epoch / DEV3_WINDOW_SECONDS < window) {
        window = points[i].epoch / DEV3_WINDOW_SECONDS;
      }
    }
    if (window == UINT32_MAX) return true;
    if (counts->room != 0) {
      for (int i = 0; i < count; i++) {
        if (outcome[i] == Pending) counts->room++;
      }
      return true;
    }
    const bool fits = window >= horizon && dev3_cache_span_ok_(cache, window) &&
                      dev3_cache_seek_(work, p, cache, window);
    if (work.failed) return false;
    for (int i = 0; i < count; i++) {
      if (outcome[i] != Pending || points[i].epoch / DEV3_WINDOW_SECONDS != window) continue;
      if (!fits) {
        outcome[i] = Span;
        continue;
      }
      int earlier = 0;
      while (earlier < i && points[earlier].epoch != points[i].epoch) earlier++;
      if (earlier < i) {
        outcome[i] = outcome[earlier];
        continue;
      }
      const HistEntry &point = points[i];
      const int put = dev3_row_put_(cache.win.data[row], &cache.win.header.counts[row], DEV3_POINTS, point.epoch,
                                   point.value, false);
      outcome[i] = put < 0 ? Full : put == 0 ? Kept : Written;
      if (put > 0) cache.dirty = true;
    }
    const bool flushed = !fits || dev3_cache_flush_(work, p, cache);
    if (!flushed && !work.import_room_refused) return false;
    for (int i = 0; i < count; i++) {
      if (points[i].epoch / DEV3_WINDOW_SECONDS != window || outcome[i] == Invalid) continue;
      if (!flushed) {
        int earlier = 0;
        while (earlier < i && points[earlier].epoch != points[i].epoch) earlier++;
        if (earlier < i) outcome[i] = outcome[earlier];
        else if (outcome[i] == Written || counts->room != 0) outcome[i] = Room;
      }
      switch (outcome[i]) {
        case Span: counts->span++; break;
        case Kept: counts->kept++; break;
        case Full: counts->full++; break;
        case Written: counts->written++; break;
        case Room: counts->room++; break;
        default: break;
      }
    }
  }
}

// The lowest window, not below `from`, of a point of the device's RAM rows that the persist path takes at the clock `now`;
// UINT32_MAX for none.
static uint32_t dev3_ram_next_window_(const Dev3Cache &cache, uint32_t now, uint32_t from) {
  uint32_t next = UINT32_MAX;
  for (int k = 0; k < cache.metric_count && k < DEV3_METRICS; k++) {
    const HistoryBuffer *row = dev_row_buffer_(cache.device_index, k);
    for (int i = 0; row != nullptr && i < row->count(); i++) {
      const uint32_t epoch = row->at_logical(i).epoch;
      const uint32_t window = epoch / DEV3_WINDOW_SECONDS;
      if (window >= from && window < next && dev3_epoch_valid_(epoch, now)) next = window;
    }
  }
  return next;
}

// Erases the oldest windows of persistent device p for room (PLAN-089 (c)): only while the partition holds fewer free
// entries than dev3_min_free_() and DEV3_EVICT_ROOM, at most DEV3_EVICT_PER_CYCLE windows, from oldest_window up, never
// `below` (the lowest window that the cycle writes) nor newest_window or above. A window without a blob is passed without
// being counted, up to DEV3_EVICT_LOOKUPS_PER_CYCLE windows. A key is erased only when it holds that window, of any layout.
// The erase comes before the meta's new oldest_window: a cut between the two leaves a range whose first windows have no blob,
// which the next cycle passes. The clock decides nothing here: a window goes because it is the device's oldest and the room
// is short, never because of its age. The change counter moves at both ends of each erase. false after a failure;
// *evicted counts the windows erased.
static bool dev3_evict_(Dev3Work &work, int p, Dev3Cache &cache, uint32_t below, uint32_t *evicted) {
  const char *id = PERSIST_DEVICE_IDS[p];
  DeviceWindowMeta meta = cache.meta;
  const uint32_t first = meta.oldest_window;
  int looked = 0;
  while (*evicted < (uint32_t) DEV3_EVICT_PER_CYCLE && looked < DEV3_EVICT_LOOKUPS_PER_CYCLE && meta.oldest_window < below &&
         meta.oldest_window < meta.newest_window) {
    nvs_stats_t stats{};
    maybe_yield_nvs_scan_(++work.ops);
    if (nvs_get_stats(HISTORY_PARTITION_LABEL, &stats) != ESP_OK) {
      ESP_LOGE(TAG, "V3 nvs_get_stats(%s) failed", HISTORY_PARTITION_LABEL);
      work.failed = true;
      return false;
    }
    if (stats.free_entries >= dev3_min_free_((uint32_t) stats.total_entries) + DEV3_EVICT_ROOM) break;
    const uint32_t old = meta.oldest_window;
    looked++;
    maybe_yield_nvs_scan_(++work.ops);
    const int held = dev3_key_window_(work.handle, id, old, work.verify);
    if (held < 0) {
      work.failed = true;
      return false;
    }
    if (held == 1) {
      dev3_store_changed_();
      maybe_yield_nvs_scan_(++work.ops);
      esp_err_t err = nvs_erase_key(work.handle, device3_window_key_(id, old).s);
      if (err == ESP_ERR_NVS_NOT_FOUND) err = ESP_OK;
      if (err == ESP_OK) err = nvs_commit(work.handle);
      dev3_store_changed_();
      if (err != ESP_OK) {
        ESP_LOGE(TAG, "V3 erase for room: window %u of %s: %s", (unsigned) old, id, esp_err_to_name(err));
        work.failed = true;
        return false;
      }
      (*evicted)++;
    }
    meta.oldest_window = old + 1;
  }
  if (meta.oldest_window == first) return true;
  maybe_yield_nvs_scan_(++work.ops);
  const esp_err_t err = dev3_meta_save_(work.handle, id, meta);
  if (err != ESP_OK) {
    dev3_write_failed_(work, err);   // the meta still names the erased windows: the next cycle passes them
    return false;
  }
  cache.meta = meta;
  work.blobs++;
  return true;
}

// Persist this device's RAM points under the lock. If space runs short, evict its oldest
// windows below the RAM range first. Existing points win at the same epoch. The next
// cycle catches up after a missed one, and a wrong clock cannot hold later writes (#248 B11).
static uint8_t persist_device_v3_(nvs_handle_t handle, int p, uint32_t now, Dev3Cache *cache,
                                  DeviceWindow *verify) {
  const int64_t started = esp_timer_get_time();
  Dev3Status status = dev3_status_get_(p);
  Dev3Work work;
  work.handle = handle;
  work.now = now;
  work.verify = verify;
  work.skip_occupied = true;
  const char *id = PERSIST_DEVICE_IDS[p];
  uint8_t result = DEV3_ERROR;
  uint32_t evicted = 0;
  do {
    dev3_cache_init_(cache, p);
    if (cache->device_index < 0) {
      result = DEV3_MISSING;
      break;
    }
    if (!dev3_meta_fetch_(work, p, *cache)) break;
    uint32_t taken = 0;
    for (int k = 0; k < cache->metric_count && k < DEV3_METRICS; k++) {
      const HistoryBuffer *row = dev_row_buffer_(cache->device_index, k);
      for (int i = 0; row != nullptr && i < row->count(); i++) {
        const uint32_t epoch = row->at_logical(i).epoch;
        if (epoch == 0) continue;
        if (!dev3_epoch_valid_(epoch, now)) work.invalid++;
        else taken++;
      }
    }
    uint32_t window = dev3_ram_next_window_(*cache, now, 0);
    if (taken == 0 || window == UINT32_MAX) {
      result = DEV3_EMPTY;
      break;
    }
    if (cache->has_meta && !dev3_evict_(work, p, *cache, window, &evicted)) break;
    // Each window that changes gets its meta first (dev3_cache_flush_()): a new device, a lower or a higher window. A window
    // whose key holds another window is passed and counted; the newer windows are still written.
    while (window != UINT32_MAX) {
      if (!dev3_cache_span_ok_(*cache, window)) {
        for (int k = 0; k < cache->metric_count && k < DEV3_METRICS; k++) {
          const HistoryBuffer *row = dev_row_buffer_(cache->device_index, k);
          for (int i = 0; row != nullptr && i < row->count(); i++) {
            const uint32_t epoch = row->at_logical(i).epoch;
            if (epoch / DEV3_WINDOW_SECONDS == window && dev3_epoch_valid_(epoch, now)) work.span++;
          }
        }
        window = dev3_ram_next_window_(*cache, now, window + 1);
        continue;
      }
      if (!dev3_cache_seek_(work, p, *cache, window)) {
        if (work.failed) break;
        window = dev3_ram_next_window_(*cache, now, window + 1);
        continue;
      }
      dev3_feed_watchdog_();   // before each window: a sparse RAM can touch many windows (R11 external round, X28)
      for (int k = 0; k < cache->metric_count && k < DEV3_METRICS; k++) {
        const HistoryBuffer *row = dev_row_buffer_(cache->device_index, k);
        for (int i = 0; row != nullptr && i < row->count(); i++) {
          const HistEntry point = row->at_logical(i);
          if (point.epoch / DEV3_WINDOW_SECONDS != window || !dev3_epoch_valid_(point.epoch, now)) continue;
          dev3_cache_put_(work, *cache, k, point, false);
        }
      }
      if (!dev3_cache_flush_(work, p, *cache)) break;
      window = dev3_ram_next_window_(*cache, now, window + 1);
    }
    if (work.failed) break;
    result = work.blobs > 0 ? DEV3_OK : DEV3_UNCHANGED;
  } while (false);
  if (work.failed) result = work.low ? DEV3_NVS_LOW : cache->collision ? DEV3_COLLISION : DEV3_ERROR;

  status.last_result = result;
  status.rejected += work.invalid + work.dropped + work.occupied;   // R11 re-audit, Gemini F-13: occupied counts too
  status.evicted += evicted;
  status.span += work.span;
  if (cache->has_meta && !cache->collision) {
    status.has_meta = true;
    status.oldest_window = cache->meta.oldest_window;
    status.newest_window = cache->meta.newest_window;
  }
  if (result == DEV3_OK) status.writes_ok++;
  else if (result == DEV3_UNCHANGED || result == DEV3_EMPTY || result == DEV3_NVS_LOW) status.writes_skipped++;
  else status.writes_failed++;
  status.last_ms = (uint32_t) ((esp_timer_get_time() - started) / 1000);
  dev3_status_put_(p, status);
  if (result != DEV3_OK && result != DEV3_UNCHANGED) {
    ESP_LOGW(TAG, "V3 persist %s: %s", id, dev3_result_name_(result));
  }
  return result;
}

// Persist all devices under the lock. If it is busy, the next cycle catches up.
static void dev3_persist_cycle_(uint32_t now) {
  if (PERSIST_DEVICE_COUNT == 0) return;
  auto all = [](uint8_t result) {
    for (int i = 0; i < PERSIST_DEVICE_COUNT; i++) {
      dev3_status_result_(i, result);
    }
  };
  if (!dev3_lock_(0)) {
    all(DEV3_BUSY);
    ESP_LOGW(TAG, "V3 persist: the lock is held; the next cycle catches up");
    return;
  }
  Dev3Cache *cache = new (std::nothrow) Dev3Cache();
  DeviceWindow *verify = cache == nullptr ? nullptr : new (std::nothrow) DeviceWindow();
  nvs_handle_t handle;
  esp_err_t err = ESP_FAIL;
  if (verify != nullptr) {
    err = nvs_open_from_partition(HISTORY_PARTITION_LABEL, HISTORY_NAMESPACE, NVS_READWRITE, &handle);
  }
  if (verify == nullptr || err != ESP_OK) {
    all(DEV3_ERROR);
    ESP_LOGE(TAG, "V3 persist allocation or open failed: %s", esp_err_to_name(err));
    delete verify;
    delete cache;
    dev3_unlock_();
    return;
  }
  const uint32_t pending = dev3_clear_pending_take_();
  const bool clear_all = (pending & DEV3_CLEAR_PENDING_ALL) != 0;
  if (clear_all) dev3_delete_clear_ram_(DEV3_DELETE_ALL);
  unsigned written = 0;
  unsigned skipped = 0;
  unsigned failed = 0;
  for (int i = 0; i < PERSIST_DEVICE_COUNT; i++) {
    maybe_yield_nvs_scan_(i);
    dev3_feed_watchdog_();
    if (clear_all || (pending & dev3_clear_pending_bit_(i))) {
      if (!clear_all) dev3_delete_clear_ram_(i);
      dev3_status_result_(i, DEV3_BUSY);
      DeviceWindowMeta meta;
      if (dev3_meta_load_(handle, PERSIST_DEVICE_IDS[i], &meta) == 1) {
        dev3_status_range_(i, meta.oldest_window, meta.newest_window);
      }
      skipped++;
      continue;
    }
    const uint8_t result = persist_device_v3_(handle, i, now, cache, verify);
    if (result == DEV3_OK) written++;
    else if (result == DEV3_UNCHANGED || result == DEV3_EMPTY || result == DEV3_NVS_LOW) skipped++;
    else failed++;
  }
  nvs_close(handle);
  delete verify;
  delete cache;
  dev3_unlock_();
  ESP_LOGI(TAG, "V3 persist: %u written, %u skipped, %u failed", written, skipped, failed);
}

// The hourly tick, called from the YAML at minute ${persist_minute}.
static void persist_all_devices_v3(uint32_t saved_at_epoch = 0) {
  if (saved_at_epoch < HISTORY_VALID_EPOCH_MIN) return;
  dev3_persist_cycle_(saved_at_epoch);
}

// ── The boot restore from v3 ──
// Merge each persistent device's five newest stored windows into its RAM history.
// The RAM value wins at the same epoch. Keep the newest points in ascending order.
// The restore opens the partition read-only and creates the store lock.
static constexpr int DEV3_RESTORE_WINDOWS = 5;
static constexpr int DEV3_RESTORE_POINTS = HistoryBuffer::CAP + DEV3_RESTORE_WINDOWS * DEV3_POINTS;

static void restore_all_devices_v3() {
  if (g_dev3_lock == nullptr) g_dev3_lock = xSemaphoreCreateMutex();
  if (g_dev3_lock == nullptr) ESP_LOGE(TAG, "V3: the lock could not be created; nothing will be written");
  if (PERSIST_DEVICE_COUNT == 0) return;
  DeviceWindow *win = new (std::nothrow) DeviceWindow();
  HistEntry *merged = win == nullptr ? nullptr : new (std::nothrow) HistEntry[DEV3_METRICS * DEV3_RESTORE_POINTS];
  nvs_handle_t handle;
  esp_err_t err = ESP_FAIL;
  if (merged != nullptr) err = nvs_open_from_partition(HISTORY_PARTITION_LABEL, HISTORY_NAMESPACE, NVS_READONLY, &handle);
  if (merged == nullptr || err != ESP_OK) {
    if (merged == nullptr || err != ESP_ERR_NVS_NOT_FOUND) {
      ESP_LOGW(TAG, "V3 restore: %s", merged == nullptr ? "allocation failed" : esp_err_to_name(err));
    }
    delete[] merged;
    delete win;
    return;
  }
  int reads = 0;
  for (int p = 0; p < PERSIST_DEVICE_COUNT; p++) {
    const char *id = PERSIST_DEVICE_IDS[p];
    const int device_index = find_device_index_(id);
    const uint8_t metric_count = PERSIST_METRIC_COUNTS[p];
    const uint32_t mark = dev3_layout_mark_(device_index);
    DeviceWindowMeta meta;
    maybe_yield_nvs_scan_(++reads);
    if (device_index < 0 || dev3_meta_load_(handle, id, &meta) != 1 || meta.metric_count != metric_count ||
        meta.layout_mark != mark) {
      continue;
    }
    Dev3Status status = dev3_status_get_(p);
    status.has_meta = true;
    status.oldest_window = meta.oldest_window;
    status.newest_window = meta.newest_window;
    uint16_t counts[DEV3_METRICS] = {};
    for (int k = 0; k < metric_count && k < DEV3_METRICS; k++) {
      const HistoryBuffer *row = dev_row_buffer_(device_index, k);
      for (int i = 0; row != nullptr && i < row->count(); i++) {
        const HistEntry point = row->at_logical(i);
        if (point.epoch != 0) {
          dev3_row_put_(merged + k * DEV3_RESTORE_POINTS, &counts[k], DEV3_RESTORE_POINTS, point.epoch, point.value, true);
        }
      }
    }
    uint32_t taken = 0;
    for (int j = DEV3_RESTORE_WINDOWS - 1; j >= 0; j--) {
      if (meta.newest_window < (uint32_t) j || meta.newest_window - j < meta.oldest_window) continue;
      maybe_yield_nvs_scan_(++reads);
      if (dev3_window_load_(handle, id, meta.newest_window - j, metric_count, mark, win) != 1) continue;
      for (int k = 0; k < metric_count && k < DEV3_METRICS; k++) {
        for (int n = 0; n < win->header.counts[k]; n++) {
          if (dev3_row_put_(merged + k * DEV3_RESTORE_POINTS, &counts[k], DEV3_RESTORE_POINTS, win->data[k][n].epoch,
                            win->data[k][n].value, false) > 0) {
            taken++;
          }
        }
      }
    }
    for (int k = 0; k < metric_count && k < DEV3_METRICS && taken != 0; k++) {
      HistoryBuffer *row = dev_row_buffer_(device_index, k);
      if (row == nullptr) continue;
      row->clear();
      const int first = counts[k] > HistoryBuffer::CAP ? counts[k] - HistoryBuffer::CAP : 0;
      for (int i = first; i < counts[k]; i++) {
        row->add(merged[k * DEV3_RESTORE_POINTS + i].epoch, merged[k * DEV3_RESTORE_POINTS + i].value);
      }
    }
    status.restored = (uint16_t) (taken > 0xFFFFu ? 0xFFFFu : taken);
    dev3_status_put_(p, status);
    ESP_LOGI(TAG, "V3 restore %s: %u points from windows %u to %u", id, (unsigned) taken,
             (unsigned) meta.oldest_window, (unsigned) meta.newest_window);
  }
  nvs_close(handle);
  delete[] merged;
  delete win;
}

// ── The v3 part of the history reader ──
// The points of one row of a device's windows, from `window` to `top`, in ascending order.
struct Dev3Cursor {
  nvs_handle_t handle = 0;
  const char *id = nullptr;
  DeviceWindow *win = nullptr;
  int *reads = nullptr;
  uint32_t mark = 0;
  uint32_t window = 0;   // the window that is loaded, or the next to load
  uint32_t top = 0;      // the last window
  int row = 0;
  int pos = 0;
  uint8_t metric_count = 0;
  bool active = false;   // false: no v3 part, or its end
  bool loaded = false;
  bool error = false;    // an NVS error ended it
};

// The current point of the cursor, or nullptr at its end or after an NVS error. An absent window is an empty one.
static const HistEntry *dev3_cursor_peek_(Dev3Cursor &cur) {
  while (cur.active) {
    if (cur.loaded && cur.pos < cur.win->header.counts[cur.row]) return &cur.win->data[cur.row][cur.pos];
    if (cur.loaded) {
      cur.loaded = false;
      if (cur.window >= cur.top) {
        cur.active = false;
        break;
      }
      cur.window++;
    }
    maybe_yield_nvs_scan_(++*cur.reads);
    if (dev3_window_load_(cur.handle, cur.id, cur.window, cur.metric_count, cur.mark, cur.win) < 0) {
      cur.error = true;
      cur.active = false;
      break;
    }
    cur.loaded = true;
    cur.pos = 0;
  }
  return nullptr;
}

static constexpr uint32_t dev3_read_top_(uint32_t newest_window, uint32_t now) {
  if (now < HISTORY_VALID_EPOCH_MIN) return newest_window;
  const uint32_t limit = now / DEV3_WINDOW_SECONDS + DEV3_FUTURE_SECONDS / DEV3_WINDOW_SECONDS;
  return newest_window < limit ? newest_window : limit;
}

// Read the device's v3 windows, followed by newer RAM points, in ascending epoch order.
// The stream uses its own read-only handle and yields between reads. A changed store or an
// NVS error aborts the stream so the client cannot mistake a partial export for a complete one.
// Returns the number of points sent, or -1 for bad arguments, a sink that refused a point, an NVS error, or a store that
// changed during the read.
static int dev_stream_history_(int device_index, int metric_index, uint32_t since_epoch, bool ram_only,
                               DevHistorySink sink, void *ctx) {
  if (sink == nullptr || device_index < 0 || device_index >= NUM_DEVICES) return -1;
  const SensorEntity &device = devices[device_index];
  if (metric_index < 0 || metric_index >= device.metric_count) return -1;
  const HistoryBuffer *history = device.metric_states[metric_index].history;
  if (history == nullptr) return -1;

  const uint32_t now = dev3_clock_();
  uint32_t newest = 0;
  int sent = 0;
  auto emit = [&](const HistEntry &point) {
    if (point.epoch < since_epoch || point.epoch <= newest || !dev3_epoch_valid_(point.epoch, now)) return true;
    if (!sink(ctx, point)) return false;
    newest = point.epoch;
    sent++;
    return true;
  };

  const uint32_t changes = dev3_store_changes_();
  nvs_handle_t handle;
  // Only a partition without the namespace has no stored point; any other error of the open ends the stream, so that a
  // client never takes RAM's points for the whole history (R11 external round, X5).
  const esp_err_t open_err =
      ram_only ? ESP_ERR_NVS_NOT_FOUND : nvs_open_from_partition(HISTORY_PARTITION_LABEL, HISTORY_NAMESPACE, NVS_READONLY, &handle);
  if (open_err != ESP_OK && open_err != ESP_ERR_NVS_NOT_FOUND) return -1;
  if (open_err == ESP_OK) {
    const bool complete = [&]() {
      int reads = 0;
      const int persist_index = dev3_persist_index_(device_index);
      const int row = dev3_row_of_metric_(device_index, metric_index);

      // The v3 part: the windows from the device's oldest, or the window of since_epoch, to the window of a day ahead.
      DeviceWindow window;
      Dev3Cursor cur;
      if (persist_index >= 0 && row >= 0 && row < PERSIST_METRIC_COUNTS[persist_index] && row < DEV3_METRICS) {
        DeviceWindowMeta meta3;
        maybe_yield_nvs_scan_(++reads);
        const int loaded = dev3_meta_load_(handle, device.id, &meta3);
        if (loaded < 0) return false;   // an NVS error, or the meta of another device id (a collision of the hash)
        const uint32_t mark = dev3_layout_mark_(device_index);
        if (loaded == 1 && meta3.metric_count == PERSIST_METRIC_COUNTS[persist_index] && meta3.layout_mark == mark) {
          const uint32_t top = dev3_read_top_(meta3.newest_window, now);
          uint32_t low = meta3.oldest_window;
          if (since_epoch / DEV3_WINDOW_SECONDS > low) low = since_epoch / DEV3_WINDOW_SECONDS;
          if (top >= DEV3_KEY_WINDOWS && low < top - DEV3_KEY_WINDOWS + 1) low = top - DEV3_KEY_WINDOWS + 1;
          if (low <= top) {
            cur.handle = handle;
            cur.id = device.id;
            cur.win = &window;
            cur.reads = &reads;
            cur.mark = mark;
            cur.window = low;
            cur.top = top;
            cur.row = row;
            cur.metric_count = PERSIST_METRIC_COUNTS[persist_index];
            cur.active = true;
          }
        }
      }

      for (const HistEntry *v3 = dev3_cursor_peek_(cur); v3 != nullptr; v3 = dev3_cursor_peek_(cur)) {
        if (!emit(*v3)) return false;
        cur.pos++;
      }
      return !cur.error;
    }();
    nvs_close(handle);
    if (!complete || changes != dev3_store_changes_()) return -1;
  }

  for (int i = 0; i < history->count(); i++) {
    if (!emit(history->at_logical(i))) return -1;
  }
  // v7.7.2.3 (H7): a delete admitted or run since the start: the answer ends without its last chunk, as on a changed store.
  if (changes != dev3_store_changes_() || dev3_delete_reserved_()) return -1;
  return sent;
}

// ── Phase 7 compile-time test of the v3 store (v7.7.2.2): a supplied test; do not change it ──
static_assert(p7_key_is_(device3_meta_key_("office"), "m3_aa8eba31"), "v3 meta key of office");
static_assert(p7_key_is_(device3_meta_key_("wan_ping"), "m3_7a81c392"), "v3 meta key of wan_ping");
static_assert(p7_key_is_(device3_window_key_("office", 0), "d3_aa8eba31_000"), "v3 window key, window 0");
static_assert(p7_key_is_(device3_window_key_("office", 4096), "d3_aa8eba31_000"), "a window 4,096 windows later shares the key");
static_assert(p7_key_is_(device3_window_key_("office", 83340), "d3_aa8eba31_58c"), "v3 window key of epoch 1,800,144,000");
static_assert(p7_key_is_(device3_window_key_("wan_ping", 4095), "d3_7a81c392_fff"), "v3 window key, the last key");
static_assert(p7_key_is_(device3_meta_key_(""), "") && p7_key_is_(device3_window_key_(nullptr, 0), ""), "no id, no v3 key");
static_assert(dev_nvs_blob_entries_(sizeof(DeviceWindow)) == 15, "a window blob uses 15 entries");
static_assert(dev_nvs_blob_entries_(sizeof(DeviceWindowMeta)) == 4, "a v3 meta uses 4 entries");
static_assert(sizeof(DeviceWindow) > 384 && sizeof(DeviceWindow) <= 416,
              "a window blob fills 13 data entries: the rest of a page takes it whole or is below 400 bytes");
static_assert(dev3_min_free_(16128) == 128 * 6 + DEV_PERSIST_MIN_FREE_ENTRIES &&
              dev3_min_free_(129024) == 1024 * 6 + DEV_PERSIST_MIN_FREE_ENTRIES,
              "the free entries that v3 leaves: the page tails and two pages");
static_assert(dev3_epoch_valid_(1704067200u, 0) && !dev3_epoch_valid_(1704067199u, 0) && !dev3_epoch_valid_(0, 0),
              "no point before 2024");
static_assert(dev3_epoch_valid_(1800086400u, 1800000000u) && !dev3_epoch_valid_(1800086401u, 1800000000u) &&
              dev3_epoch_valid_(1790000000u, 1800000000u), "at most a day ahead of a valid clock");
static_assert(dev3_epoch_valid_(2000000000u, 0) && dev3_epoch_valid_(2000000000u, 1000), "a clock that is not valid refuses nothing");
static_assert(dev3_result_name_(DEV3_OK)[0] == 'o' && dev3_result_name_(DEV3_BUSY)[0] == 'b' &&
              dev3_result_name_(200)[0] == 'u', "result names");
static constexpr bool dev3_metric_counts_ok_() {
  for (int i = 0; i < PERSIST_DEVICE_COUNT; i++) {
    if (PERSIST_METRIC_COUNTS[i] < 1 || PERSIST_METRIC_COUNTS[i] > DEV3_METRICS) return false;
  }
  return true;
}
static_assert(dev3_metric_counts_ok_(),
              "v3 holds 1 or 2 metrics of each persistent device: this manifest has a device with another count (PLAN-067)");
