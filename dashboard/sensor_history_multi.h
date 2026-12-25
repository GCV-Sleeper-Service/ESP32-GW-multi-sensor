#pragma once
// ═══════════════════════════════════════════════════════════════════
// config-v7.7.3.3.h - hourly persistence with dedicated history NVS partition
// Source fragment: firmware/core/config.h. Assembled output: dashboard/sensor_history_multi.h.
//
// CSV import merges one device and metric into v3, using a session number in each data and finish path.
//
// PURPOSE:
//   Keeps 24 hours of 15-minute averages in RAM ring buffers for fast
//   reads and recent-history charting, writes to six-hour windows
//   once an hour in the dedicated history NVS partition, restores
//   recent points on boot, and serves flash history and newer RAM
//   points from the existing ESPHome
//   web server.
//
// Current behavior:
//   - 24h RAM retention (96 points per series)
//   - Hourly persistence to the dedicated history NVS partition
//   - Worst-case power-loss exposure of about one hour
//   - Dashboard endpoints: reboot + delete history (Basic-auth protected with lockout); dashboard UI keeps centralized bindEvents() wiring and App.State write chokepoints
//
// RETENTION MODEL:
//   RAM: 24h rolling window, written every 15 minutes
//   NVS: the hourly writer makes room by evicting the device's oldest windows
//
// ENDPOINTS:
//   GET  /history/{id}/temp   -> "epoch,value\n" lines
//   GET  /history/{id}/hum    -> "epoch,value\n" lines
//   GET  /sensors.json        -> JSON array [{id, name}, ...]
//   GET  /dashboard.html      -> embedded dashboard
//   GET  /dashboard-download  -> embedded dashboard as attachment
//   POST /api/reboot          -> reboot the ESP (requires Basic auth)
//   POST /api/delete-data     -> erase persisted history and clear RAM (requires Basic auth)
//   POST /api/import/begin/<device_id>/<metric_key> -> open a v3 import session (requires Basic auth)
//   POST /api/import/d/<n>/<data> -> queue points for the session (requires Basic auth)
//   POST /api/import/finish/<n> -> finish the session after its queue drains (requires Basic auth)
//   GET  /api/import/status -> status and point counts for the last session
//   GET  /api/storage-stats   -> partition sizes, live NVS usage, and v3 device status
//   GET  /api/status          -> version, uptime, sensor status, heap (no auth)
//
// FRAMEWORK: ESPHome ESP-IDF via AsyncWebHandler + partition-specific NVS APIs
// ═══════════════════════════════════════════════════════════════════

#include <cstdio>
#include <ctime>
#include <cmath>
#include <cstring>
#include <cstdint>
#include <cstdlib>
#include <new>
#include <string>
#include <cctype>
#include <sys/socket.h>


#include "esphome/core/log.h"
#include "esphome/components/web_server_base/web_server_base.h"

// ── Dashboard payload ────────────────────────────────────────────
// DASHBOARD_HTML_GZ[] (gzip-compressed) is defined in a separate
// dashboard header file (e.g. dashboard.h) which MUST be listed
// BEFORE this file in the YAML includes: block.  Keeping the
// dashboard as a separate include avoids duplicate-symbol errors
// when the dashboard version is bumped independently of the history
// backend.
//
// The dashboard is served with Content-Encoding: gzip — the browser
// decompresses transparently.  This reduces the HTTP transfer from
// ~190KB to ~45KB, cutting the transfer time from 2-4s to <1s and
// eliminating the primary BUG-043 crash trigger.
//
// If the build fails with "undefined reference to DASHBOARD_HTML_GZ",
// ensure the YAML includes the dashboard header before this file.

#include <esp_err.h>
#include <nvs.h>
#include <nvs_flash.h>
#include <esp_system.h>
#include <esp_partition.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/semphr.h>
#include <esp_wifi.h>
#include <lwip/ip_addr.h>
#include <lwip/netdb.h>
#include <ping/ping_sock.h>
#include "gateway_manifest.h"
#include "aggregator_config.h"
static const char *const TAG = "history";

// ── Compile-time configuration ──────────────────────────────────
#ifndef HISTORY_HOURS
#define HISTORY_HOURS 24
#endif

#ifndef HISTORY_INTERVAL_MINUTES
#define HISTORY_INTERVAL_MINUTES 15
#endif

static_assert(HISTORY_INTERVAL_MINUTES == 15,
              "This implementation assumes 15-minute buckets.");
static constexpr int HISTORY_POINTS_PER_SERIES =
    (HISTORY_HOURS * 60) / HISTORY_INTERVAL_MINUTES;
static constexpr uint32_t AUTH_FAILURE_DELAY_MS = 900;
static constexpr uint32_t AUTH_LOCKOUT_MS = 30000;
static constexpr uint8_t AUTH_MAX_FAILURES = 3;
static constexpr const char *AUTH_REALM = "ESP32 Gateway Management";


// ─── Ring buffer entry ──────────────────────────────────────────
struct HistEntry {
  uint32_t epoch;   // UTC seconds since 1970-01-01
  float    value;   // averaged reading, or NAN for gap
};


// ─── Ring buffer class ──────────────────────────────────────────
class HistoryBuffer {
 public:
  static constexpr int CAP = HISTORY_POINTS_PER_SERIES;

  void clear() {
    std::memset(buf_, 0, sizeof(buf_));
    head_ = 0;
    count_ = 0;
  }

  void add(uint32_t epoch, float value) {
    buf_[head_] = {epoch, value};
    head_ = (head_ + 1) % CAP;
    if (count_ < CAP) count_++;
  }

  void add_gap(uint32_t epoch) { add(epoch, NAN); }

  int count() const { return count_; }

  HistEntry at_logical(int logical_index) const {
    if (logical_index < 0 || logical_index >= count_) return {0, NAN};
    int start = (count_ < CAP) ? 0 : head_;
    int idx = (start + logical_index) % CAP;
    return buf_[idx];
  }

  uint32_t newest_epoch() const {
    if (count_ <= 0) return 0;
    return at_logical(count_ - 1).epoch;
  }

  int export_entries(HistEntry *out, int max_entries) const {
    if (out == nullptr || max_entries <= 0) return 0;
    int n = (count_ < max_entries) ? count_ : max_entries;
    for (int i = 0; i < n; i++) out[i] = at_logical(i);
    return n;
  }

  void load_from(const HistEntry *in, int n) {
    clear();
    if (in == nullptr || n <= 0) return;
    int limit = (n < CAP) ? n : CAP;
    for (int i = 0; i < limit; i++) {
      if (in[i].epoch > 0) add(in[i].epoch, in[i].value);
    }
  }


  // BUG-043 rev2: Append CSV to pre-reserved std::string instead of response stream.
  // This avoids the std::string reallocation cascade in beginResponseStream that
  // caused heap exhaustion when building large history responses (~24KB+ for 336 segments).
  void append_csv_to(std::string &csv,
                     uint32_t min_epoch_exclusive = 0) const {
    char line[48];

    for (int i = 0; i < count_; i++) {
      HistEntry entry = at_logical(i);
      if (entry.epoch == 0 || entry.epoch <= min_epoch_exclusive) continue;

      int len;
      if (std::isnan(entry.value)) {
        len = snprintf(line, sizeof(line), "%u,\n",
                       (unsigned) entry.epoch);
      } else {
        len = snprintf(line, sizeof(line), "%u,%.2f\n",
                       (unsigned) entry.epoch, entry.value);
      }
      if (len > 0 && len < (int) sizeof(line)) csv.append(line, len);
    }
  }

 private:
  HistEntry buf_[CAP] = {};
  int head_ = 0;
  int count_ = 0;
};


// ═══════════════════════════════════════════════════════════════════
// SensorSlot removed in v7.5.3.8 — all runtime state now in SensorEntity.
// ═══════════════════════════════════════════════════════════════════


// ── Phase 3: Generalized sensor model ──────────────────────────────────
// SensorEntity is the sole runtime model since v7.5.3.8.

#define MAX_METRICS_PER_DEVICE 4

struct MetricDef {
  const char* key;         // "temp_c", "humidity_pct", "ping_ms"
  const char* label;       // "Temperature", "Humidity"
  const char* unit;        // "°C", "%", "ms"
  uint8_t class_id;        // 0=analog, 1=binary, 2=counter, 3=metadata
  bool history_enabled;    // whether this metric has a HistoryBuffer
};

struct MetricState {
  float current_value;     // latest value or NAN
  float accumulator;       // for rolling average
  int sample_count;        // samples since last average
  bool valid;              // whether current_value is trustworthy
  uint32_t last_update_epoch;
  HistoryBuffer* history;  // nullptr if history_enabled == false
};

struct SensorEntity {
  // Identity (from manifest)
  const char* id;
  const char* name;
  uint8_t category_id;        // 0=environmental, 1=system, 2=network
  const char* adapter;         // "thermopro_ble", "icmp_ping"

  // Metrics (generated static arrays)
  const MetricDef* metric_defs;
  MetricState metric_states[MAX_METRICS_PER_DEVICE];
  uint8_t metric_count;       // actual metrics for this device (≤ MAX)

  // Adapter-specific fields
  const char* mac;             // non-null only for BLE devices
  int8_t last_rssi;
  uint32_t last_seen_epoch;

  // ── Formatted output (for text_sensor publish) ────────────────
  char temp_avg_str[32] = "";
  char hum_avg_str[16]  = "";
  char batt_str[16]     = "";
  bool temp_valid = false;
  bool hum_valid  = false;
  float batt_last = -1.0f;

  // Generic methods
  void add_sample(uint8_t metric_index, float value) {
    if (metric_index >= metric_count) return;
    auto& st = metric_states[metric_index];
    st.current_value = value;
    st.accumulator += value;
    st.sample_count++;
    st.valid = true;
    st.last_update_epoch = ::time(nullptr);
  }

  void compute_averages(uint32_t epoch) {
    for (uint8_t i = 0; i < metric_count; i++) {
      auto& st = metric_states[i];
      if (st.sample_count > 0 && st.history != nullptr) {
        float avg = st.accumulator / st.sample_count;
        st.history->add(epoch, avg);
      } else if (st.history != nullptr) {
        st.history->add_gap(epoch);
      }
      st.accumulator = 0;
      st.sample_count = 0;
    }
  }

  void compute_and_format(uint32_t epoch) {
    temp_valid = false;
    hum_valid  = false;

    // Temp is metric_states[0] for ThermoPro devices
    auto& ts = metric_states[0];
    if (ts.sample_count > 0 && ts.history != nullptr) {
      float avg = ts.accumulator / ts.sample_count;
      ts.history->add(epoch, avg);
      float avg_f = avg * 9.0f / 5.0f + 32.0f;
      snprintf(temp_avg_str, sizeof(temp_avg_str),
               "%.1f \xC2\xB0" "C / %.1f \xC2\xB0" "F", avg, avg_f);
      temp_valid = true;
      ESP_LOGI(TAG, "%s temp: %.1f\xC2\xB0" "C (%d samples, buf=%d)",
               name, avg, ts.sample_count, ts.history->count());
    } else {
      if (ts.history != nullptr) ts.history->add_gap(epoch);
      snprintf(temp_avg_str, sizeof(temp_avg_str), "NA");
      ESP_LOGW(TAG, "%s: no temp — gap inserted", name);
    }
    ts.accumulator = 0;
    ts.sample_count = 0;

    // Hum is metric_states[1] for ThermoPro devices
    auto& hs = metric_states[1];
    if (hs.sample_count > 0 && hs.history != nullptr) {
      float avg = hs.accumulator / hs.sample_count;
      hs.history->add(epoch, avg);
      snprintf(hum_avg_str, sizeof(hum_avg_str), "%.1f %%", avg);
      hum_valid = true;
      ESP_LOGI(TAG, "%s hum: %.1f%% (%d samples, buf=%d)",
               name, avg, hs.sample_count, hs.history->count());
    } else {
      if (hs.history != nullptr) hs.history->add_gap(epoch);
      snprintf(hum_avg_str, sizeof(hum_avg_str), "NA");
      ESP_LOGW(TAG, "%s: no hum — gap inserted", name);
    }
    hs.accumulator = 0;
    hs.sample_count = 0;

    // Reset remaining metric accumulators (batt, rssi)
    for (uint8_t i = 2; i < metric_count; i++) {
      metric_states[i].accumulator = 0;
      metric_states[i].sample_count = 0;
    }
  }

  void set_battery(float value) {
    if (!std::isnan(value) && value >= 0.0f && value <= 100.0f) {
      batt_last = value;
      snprintf(batt_str, sizeof(batt_str), "%.0f %%", value);
    }
  }

  void mark_seen(uint32_t epoch) {
    last_seen_epoch = epoch;
  }
};


// ═══════════════════════════════════════════════════════════════════
// Global sensor array — CONFIGURE SENSORS HERE
// ═══════════════════════════════════════════════════════════════════

// ── Phase 7: persist configuration types (v7.7.1.2, PLAN-044) ──────────
enum PersistPriority : uint8_t {
  PERSIST_PRIORITY_HIGH = 0,
  PERSIST_PRIORITY_NORMAL = 1,
  PERSIST_PRIORITY_LOW = 2,
};
// <<< SENSOR_MANIFEST:HEADER_BEGIN >>>
// SensorSlot removed in v7.5.3.8 — all runtime state in SensorEntity devices[].
// NUM_ENV_SENSORS / NUM_SENSORS = persisted environmental-sensor count only (backward-compat alias for SegmentSnapshot / HistoryMeta).
// NUM_DEVICES = total logical devices in manifest (environmental + network + system).
// <<< SENSOR_MANIFEST:HEADER_END >>>

// <<< SENSOR_MANIFEST:ENTITY_BEGIN >>>
// ── Generated SensorEntity arrays ──────────────────────────────────
// Generated by render_sensor_config.py from config/sensors.json
// Sole runtime model since v7.5.3.8 (SensorSlot removed)

static const MetricDef metrics_thermopro[] = {
  {"temp",  "Temperature", "\xC2\xB0""C", 0, true},
  {"hum",   "Humidity",    "%",            0, true},
  {"batt",  "Battery",     "%",            3, false},
  {"rssi",  "RSSI",        "dBm",          3, false}
};

static const MetricDef metrics_ping[] = {
  {"ping_ms",     "Latency", "ms", 0, true},
  {"success_pct", "Success", "%",  0, true}
};

static const MetricDef metrics_system[] = {
  {"cpu_pct",    "CPU Usage",  "%", 0, false},
  {"ram_pct",    "RAM Usage",  "%", 0, false},
  {"disk_pct",   "Disk Usage", "%", 0, false},
  {"uptime_hrs", "Uptime",     "h", 3, false}
};

static HistoryBuffer entity_hbuf_office_temp;
static HistoryBuffer entity_hbuf_office_hum;
static HistoryBuffer entity_hbuf_first_floor_temp;
static HistoryBuffer entity_hbuf_first_floor_hum;
static HistoryBuffer entity_hbuf_outside_temp;
static HistoryBuffer entity_hbuf_outside_hum;
static HistoryBuffer entity_hbuf_wan_ping_ping_ms;
static HistoryBuffer entity_hbuf_wan_ping_success_pct;

static constexpr int NUM_DEVICES = 5;
static constexpr int NUM_ENV_SENSORS = 3;
static constexpr int NUM_SENSORS = NUM_ENV_SENSORS;  // backward compat alias for persisted environmental history

#define PING_DEVICE_INDEX 3
#define PING_TARGET "8.8.8.8"

static SensorEntity devices[NUM_DEVICES] = {
  {
    .id = "office", .name = "Office",
    .category_id = 0, .adapter = "thermopro_ble",
    .metric_defs = metrics_thermopro,
    .metric_states = {
      {.current_value = NAN, .accumulator = 0, .sample_count = 0, .valid = false, .last_update_epoch = 0, .history = &entity_hbuf_office_temp},
      {.current_value = NAN, .accumulator = 0, .sample_count = 0, .valid = false, .last_update_epoch = 0, .history = &entity_hbuf_office_hum},
      {.current_value = NAN, .accumulator = 0, .sample_count = 0, .valid = false, .last_update_epoch = 0, .history = nullptr},
      {.current_value = NAN, .accumulator = 0, .sample_count = 0, .valid = false, .last_update_epoch = 0, .history = nullptr}
    },
    .metric_count = 4,
    .mac = "DB:06:2C:58:8A:59",
    .last_rssi = 0, .last_seen_epoch = 0
  },
  {
    .id = "first_floor", .name = "First Floor",
    .category_id = 0, .adapter = "thermopro_ble",
    .metric_defs = metrics_thermopro,
    .metric_states = {
      {.current_value = NAN, .accumulator = 0, .sample_count = 0, .valid = false, .last_update_epoch = 0, .history = &entity_hbuf_first_floor_temp},
      {.current_value = NAN, .accumulator = 0, .sample_count = 0, .valid = false, .last_update_epoch = 0, .history = &entity_hbuf_first_floor_hum},
      {.current_value = NAN, .accumulator = 0, .sample_count = 0, .valid = false, .last_update_epoch = 0, .history = nullptr},
      {.current_value = NAN, .accumulator = 0, .sample_count = 0, .valid = false, .last_update_epoch = 0, .history = nullptr}
    },
    .metric_count = 4,
    .mac = "D5:D8:4C:25:06:49",
    .last_rssi = 0, .last_seen_epoch = 0
  },
  {
    .id = "outside", .name = "Outside",
    .category_id = 0, .adapter = "thermopro_ble",
    .metric_defs = metrics_thermopro,
    .metric_states = {
      {.current_value = NAN, .accumulator = 0, .sample_count = 0, .valid = false, .last_update_epoch = 0, .history = &entity_hbuf_outside_temp},
      {.current_value = NAN, .accumulator = 0, .sample_count = 0, .valid = false, .last_update_epoch = 0, .history = &entity_hbuf_outside_hum},
      {.current_value = NAN, .accumulator = 0, .sample_count = 0, .valid = false, .last_update_epoch = 0, .history = nullptr},
      {.current_value = NAN, .accumulator = 0, .sample_count = 0, .valid = false, .last_update_epoch = 0, .history = nullptr}
    },
    .metric_count = 4,
    .mac = "FA:2B:65:2C:98:39",
    .last_rssi = 0, .last_seen_epoch = 0
  },
  {
    .id = "wan_ping", .name = "WAN Latency",
    .category_id = 2, .adapter = "icmp_ping",
    .metric_defs = metrics_ping,
    .metric_states = {
      {.current_value = NAN, .accumulator = 0, .sample_count = 0, .valid = false, .last_update_epoch = 0, .history = &entity_hbuf_wan_ping_ping_ms},
      {.current_value = NAN, .accumulator = 0, .sample_count = 0, .valid = false, .last_update_epoch = 0, .history = &entity_hbuf_wan_ping_success_pct},
      {.current_value = NAN, .accumulator = 0, .sample_count = 0, .valid = false, .last_update_epoch = 0, .history = nullptr},
      {.current_value = NAN, .accumulator = 0, .sample_count = 0, .valid = false, .last_update_epoch = 0, .history = nullptr}
    },
    .metric_count = 2,
    .mac = "",
    .last_rssi = 0, .last_seen_epoch = 0
  },
  {
    .id = "nas01", .name = "NAS Health",
    .category_id = 1, .adapter = "external_push",
    .metric_defs = metrics_system,
    .metric_states = {
      {.current_value = NAN, .accumulator = 0, .sample_count = 0, .valid = false, .last_update_epoch = 0, .history = nullptr},
      {.current_value = NAN, .accumulator = 0, .sample_count = 0, .valid = false, .last_update_epoch = 0, .history = nullptr},
      {.current_value = NAN, .accumulator = 0, .sample_count = 0, .valid = false, .last_update_epoch = 0, .history = nullptr},
      {.current_value = NAN, .accumulator = 0, .sample_count = 0, .valid = false, .last_update_epoch = 0, .history = nullptr}
    },
    .metric_count = 4,
    .mac = "",
    .last_rssi = 0, .last_seen_epoch = 0
  },
};

// ── Phase 7 persist configuration (generated, v7.7.1.2, PLAN-044) ─────
// Defaults by category: environmental flash/high, network flash/low, system RAM only.
static constexpr int PERSIST_DEVICE_COUNT = 4;
static constexpr int PERSIST_DEVICE_ARRAY_LEN = PERSIST_DEVICE_COUNT > 0 ? PERSIST_DEVICE_COUNT : 1;
static const char *const PERSIST_DEVICE_IDS[PERSIST_DEVICE_ARRAY_LEN] = {"office", "first_floor", "outside", "wan_ping"};
static constexpr uint8_t PERSIST_METRIC_COUNTS[PERSIST_DEVICE_ARRAY_LEN] = {2, 2, 2, 2};
static constexpr PersistPriority PERSIST_PRIORITIES[PERSIST_DEVICE_ARRAY_LEN] = {PERSIST_PRIORITY_HIGH, PERSIST_PRIORITY_HIGH, PERSIST_PRIORITY_HIGH, PERSIST_PRIORITY_LOW};
// <<< SENSOR_MANIFEST:ENTITY_END >>>

// ═══════════════════════════════════════════════════════════════════
// ── SENSOR COUNT CONFIGURATION GUIDE (v7.7.3.3) ──
//
// NUM_ENV_SENSORS = number of environmental (ThermoPro BLE) sensors.
// Supported environmental sensor counts: 1, 2, 3 (default), 4.
//
// NUM_DEVICES = total logical devices in manifest (environmental + network + system).
// NUM_DEVICES can exceed NUM_ENV_SENSORS when non-environmental devices
// (icmp_ping, external_push) are present. Currently: NUM_DEVICES = 5
// (3 environmental + 1 network + 1 system).
//
// NUM_SENSORS = NUM_ENV_SENSORS (backward-compat alias for persisted-history
// segment layout). NEVER set NUM_SENSORS to NUM_DEVICES (BUG-045).
//
// To change environmental sensor count (recommended workflow):
//   1. Edit config/sensors.json OR run: python3 scripts/change_sensor_number.py
//   2. Run: python3 scripts/render_sensor_config.py --write
//   3. Back up retained history before flashing:
//      python3 scripts/history_backup.py export --host http://<esp-ip> --output backup.csv
//   4. Run: bash ./scripts/preflight.sh
//   5. Compile + flash the new firmware.
//   6. DELETE RETAINED HISTORY (layout is count-dependent).
//   7. Re-import the backup through the dashboard or history_backup.py.
//
// See Docs/configuring-sensors.md for the full procedure and manual fallback.
// NUM_DEVICES is set in the ENTITY_BEGIN block above; NUM_SENSORS is aliased
// to NUM_ENV_SENSORS (environmental-only count) for persisted-history backward compatibility.
// ═══════════════════════════════════════════════════════════════════

// ═══════════════════════════════════════════════════════════════════
// Dedicated NVS partition for history.
// ═══════════════════════════════════════════════════════════════════

static const char *const HISTORY_NAMESPACE = "histv631";
// Namespace intentionally preserved from v6.3.1 so retained history survives
// an in-place v6.3.1 -> v6.4 / v6.5 upgrade. Storage schema is unchanged.
static const char *const HISTORY_PARTITION_LABEL = "history";

// ═══════════════════════════════════════════════════════════════════
// v2 ring metadata retained for ownership checks when deleting a device.
// ═══════════════════════════════════════════════════════════════════

static constexpr uint32_t DEV_HIST_MAGIC = 0x44485632UL;  // "DHV2"
static constexpr uint16_t DEV_HIST_VERSION = 1;
static constexpr int DEVICE_ID_MAX_LEN = 32;    // the manifest allows ids of up to 32 characters
static constexpr int MAX_DEVICE_SLOTS = 4096;   // three hex digits of the segment key

// One blob per persistent device: the state of its ring of segments.
struct DeviceHistoryMeta {
  uint32_t magic = DEV_HIST_MAGIC;
  uint16_t version = DEV_HIST_VERSION;
  uint16_t metric_count = 0;           // metrics this device persists
  uint16_t points_per_segment = 0;     // points per hourly segment
  uint16_t max_slots = 0;              // ring capacity, at most MAX_DEVICE_SLOTS
  uint16_t valid_segments = 0;         // slots that hold valid data
  uint16_t next_slot = 0;              // write cursor
  uint16_t last_written_slot = 0xFFFF; // most recent slot, 0xFFFF for none
  uint16_t reserved = 0;
  uint32_t last_persist_epoch = 0;     // epoch of the last persist
  char device_id[DEVICE_ID_MAX_LEN + 1] = {};  // NUL-terminated; detects hash collisions
  uint8_t reserved_tail[3] = {};
};

// ═══════════════════════════════════════════════════════════════════
// Phase 7 — the v3 store (v7.7.2.2, PLAN-067)
//   One blob per persistent device and 6-hour window: 2 rows of 24 points. The v2 rings stay (PLAN-089).
//   A window is addressed by its time, so the store has no ring and no cursor.
//   Every persisted struct is plain data with explicit reserved fields.
// ═══════════════════════════════════════════════════════════════════

static constexpr uint32_t DEV3_MAGIC = 0x44485633UL;    // "DHV3"
static constexpr uint16_t DEV3_VERSION = 1;
static constexpr uint32_t DEV3_WINDOW_SECONDS = 21600;  // 6 hours
static constexpr int DEV3_POINTS = 24;                  // 15-minute points of one window
static constexpr int DEV3_METRICS = 2;                  // rows of one blob
static constexpr uint32_t DEV3_KEY_WINDOWS = 4096;      // three hex digits of the window key

// The header of one window blob.
struct DeviceWindowHeader {
  uint32_t magic = DEV3_MAGIC;
  uint16_t version = DEV3_VERSION;
  uint16_t metric_count = 0;           // rows in use: 1 or 2
  uint32_t layout_mark = 0;            // dev3_layout_mark_() of the device
  uint32_t window_start = 0;           // epoch of the window's start, a multiple of DEV3_WINDOW_SECONDS
  uint32_t saved_at_epoch = 0;
  uint16_t counts[DEV3_METRICS] = {};  // points of each row
  uint32_t reserved = 0;
};

// One blob per device and window; row k is the device's k-th metric with a history buffer.
// A row holds its points in ascending order of epoch, one point for each epoch.
struct DeviceWindow {
  DeviceWindowHeader header;
  HistEntry data[DEV3_METRICS][DEV3_POINTS] = {};
};

// One blob per persistent device: its id and the range of windows that may hold a blob.
struct DeviceWindowMeta {
  uint32_t magic = DEV3_MAGIC;
  uint16_t version = DEV3_VERSION;
  uint16_t metric_count = 0;
  uint32_t layout_mark = 0;
  uint32_t oldest_window = 0;          // no blob of this device lies below this window
  uint32_t newest_window = 0;          // the newest window written (R11 re-audit, Astra M1)
  char device_id[DEVICE_ID_MAX_LEN + 1] = {};  // NUL-terminated; detects hash collisions
  uint8_t reserved_tail[3] = {};
};

static_assert(sizeof(HistEntry) == 8, "a point is an epoch and a value");
static_assert(sizeof(DeviceWindowHeader) == 28, "the header of a window blob");
static_assert(sizeof(DeviceWindow) == 412, "a window blob: 28 bytes and 2 rows of 24 points");
static_assert(sizeof(DeviceWindowMeta) == 56, "the meta of a device's windows");
static_assert(DEV3_POINTS * 900 == (int) DEV3_WINDOW_SECONDS, "24 points of 15 minutes fill a window");
static_assert(DEV3_KEY_WINDOWS == (uint32_t) MAX_DEVICE_SLOTS, "the window key has the three hex digits of the segment key");

// One state change of a binary metric (Rule 67).
struct EventEntry {
  uint32_t epoch = 0;
  uint8_t state = 0;
  uint8_t reserved[3] = {};
};

class EventLog {
 public:
  static constexpr int CAP = 20;

  constexpr void clear() {
    for (int i = 0; i < CAP; i++) events_[i] = {};
    head_ = 0;
    count_ = 0;
  }

  constexpr void add(uint32_t epoch, uint8_t state) {
    events_[head_] = {epoch, state, {}};
    head_ = (head_ + 1) % CAP;
    if (count_ < CAP) count_++;
  }

  constexpr int count() const { return count_; }

  constexpr EventEntry at_logical(int i) const {
    if (i < 0 || i >= count_) return {};
    int start = count_ < CAP ? 0 : head_;
    return events_[(start + i) % CAP];
  }

  constexpr uint32_t newest_epoch() const {
    return count_ == 0 ? 0 : at_logical(count_ - 1).epoch;
  }

  constexpr int export_entries(EventEntry *out, int max_entries) const {
    if (out == nullptr || max_entries <= 0) return 0;
    int n = count_ < max_entries ? count_ : max_entries;
    for (int i = 0; i < n; i++) out[i] = at_logical(i);
    return n;
  }

  constexpr void load_from(const EventEntry *in, int n) {
    clear();
    if (in == nullptr || n <= 0) return;
    for (int i = 0; i < n; i++) {
      if (in[i].epoch != 0) add(in[i].epoch, in[i].state);
    }
  }

 private:
  EventEntry events_[CAP] = {};
  int head_ = 0;
  int count_ = 0;
};

// ── Phase 7 compile-time test of EventLog (v7.7.1.2): a supplied test; do not change it ──
static constexpr bool p7_eventlog_selftest_() {
  EventLog log;
  if (log.count() != 0 || log.newest_epoch() != 0 || log.at_logical(0).epoch != 0) return false;
  log.add(100, 1);
  log.add(200, 0);
  if (log.count() != 2 || log.at_logical(0).epoch != 100 || log.at_logical(1).state != 0) return false;
  if (log.newest_epoch() != 200 || log.at_logical(2).epoch != 0 || log.at_logical(-1).epoch != 0) return false;
  for (uint32_t e = 301; e <= 325; e++) log.add(e, (uint8_t) (e & 1u));
  if (log.count() != EventLog::CAP) return false;
  if (log.at_logical(0).epoch != 306 || log.newest_epoch() != 325 || log.at_logical(0).state != 0 || log.at_logical(1).state != 1) return false;
  EventEntry out[EventLog::CAP + 2] = {};
  if (log.export_entries(out, EventLog::CAP + 2) != EventLog::CAP || out[19].epoch != 325) return false;
  if (log.export_entries(out, 3) != 3 || log.export_entries(nullptr, 3) != 0 || log.export_entries(out, 0) != 0) return false;
  EventEntry few[3] = {};
  if (log.export_entries(few, 3) != 3 || few[0].epoch != 306 || few[2].epoch != 308) return false;
  EventEntry in[3] = {};
  in[0].epoch = 10; in[0].state = 1;
  in[2].epoch = 30;
  log.load_from(in, 3);
  if (log.count() != 2 || log.at_logical(0).epoch != 10 || log.at_logical(0).state != 1 || log.at_logical(1).epoch != 30) return false;
  EventEntry many[EventLog::CAP + 2] = {};
  for (int i = 0; i < EventLog::CAP + 2; i++) many[i].epoch = (uint32_t) (i + 1);
  log.load_from(many, EventLog::CAP + 2);
  if (log.count() != EventLog::CAP || log.at_logical(0).epoch != 3 || log.newest_epoch() != (uint32_t) (EventLog::CAP + 2)) return false;
  log.load_from(nullptr, 3);
  if (log.count() != 0) return false;
  log.add(5, 1);
  log.clear();
  return log.count() == 0 && log.newest_epoch() == 0;
}
static_assert(p7_eventlog_selftest_(), "EventLog does not behave as v7.7.1.2 specifies");
static_assert(sizeof(DeviceHistoryMeta) == 60, "DeviceHistoryMeta layout changed; recompute the retention budget");
static_assert(sizeof(EventEntry) == 8, "EventEntry layout changed; recompute the retention budget");
static_assert(sizeof(EventLog) == 168, "EventLog layout changed; recompute the retention budget");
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
// ═══════════════════════════════════════════════════════════════════
// health-check.h — Periodic telemetry task (Phase 7 Step v7.7.1.0)
// Source fragment: firmware/core/health-check.h
// Assembled output: dashboard/sensor_history_multi.h
//
// Implements BUG-075/076 postmortem recommendation: periodic health
// logging of heap, stack watermarks, NVS stats, and uptime.
// Read-only telemetry — no NVS writes, no HTTP endpoints.
// ═══════════════════════════════════════════════════════════════════

#include <esp_heap_caps.h>

#ifndef HEALTH_CHECK_INTERVAL_S
#define HEALTH_CHECK_INTERVAL_S 60
#endif

static void health_check_task_(void *param) {
  (void) param;
  vTaskDelay(pdMS_TO_TICKS(30000));

  for (;;) {
    uint32_t free_internal = esp_get_free_internal_heap_size();
    uint32_t free_total = esp_get_free_heap_size();
    uint32_t min_free_internal =
        heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL);
    uint32_t min_free_total = esp_get_minimum_free_heap_size();

    UBaseType_t hc_stack_wm = uxTaskGetStackHighWaterMark(nullptr);
    TaskHandle_t httpd_task = xTaskGetHandle("httpd");
    UBaseType_t httpd_stack_wm = 0;
    if (httpd_task != nullptr) {
      httpd_stack_wm = uxTaskGetStackHighWaterMark(httpd_task);
    }

    nvs_stats_t nvs_stats{};
    esp_err_t nvs_err = nvs_get_stats(HISTORY_PARTITION_LABEL, &nvs_stats);

    uint32_t uptime_s = (uint32_t) (esp_timer_get_time() / 1000000ULL);
    uint32_t uptime_h = uptime_s / 3600;
    uint32_t uptime_m = (uptime_s % 3600) / 60;

    ESP_LOGI(TAG, "HEALTH: heap_free=%u heap_free_total=%u "
                  "min_free=%u min_free_total=%u "
                  "uptime=%uh%02um",
             (unsigned) free_internal, (unsigned) free_total,
             (unsigned) min_free_internal, (unsigned) min_free_total,
             (unsigned) uptime_h, (unsigned) uptime_m);

    ESP_LOGI(TAG, "HEALTH: httpd_stack_wm=%u hc_stack_wm=%u",
             (unsigned) httpd_stack_wm,
             (unsigned) hc_stack_wm);

    if (nvs_err == ESP_OK) {
      ESP_LOGI(TAG, "HEALTH: nvs_used=%u nvs_free=%u nvs_total=%u "
                    "nvs_ns_count=%u",
               (unsigned) nvs_stats.used_entries,
               (unsigned) nvs_stats.free_entries,
               (unsigned) nvs_stats.total_entries,
               (unsigned) nvs_stats.namespace_count);
    } else {
      ESP_LOGW(TAG, "HEALTH: nvs_get_stats failed: %s",
               esp_err_to_name(nvs_err));
    }

    vTaskDelay(pdMS_TO_TICKS(HEALTH_CHECK_INTERVAL_S * 1000));
  }
}

static void start_health_check_task_() {
  BaseType_t ret = xTaskCreate(health_check_task_, "health_chk", 4096, nullptr, 1, nullptr);
  if (ret != pdPASS) {
    ESP_LOGE(TAG, "start_health_check_task_: xTaskCreate failed (ret=%d)",
             (int) ret);
  } else {
    ESP_LOGI(TAG, "Health-check task started (interval=%ds, stack=4096B)",
             HEALTH_CHECK_INTERVAL_S);
  }
}
static void reboot_task_(void *param) {
  (void) param;
  vTaskDelay(pdMS_TO_TICKS(250));
  esp_restart();
  vTaskDelete(nullptr);
}

static void schedule_reboot_() {
  xTaskCreate(reboot_task_, "hist_reboot", 2048, nullptr, 1, nullptr);
}

// ── Deferred management tasks: the deletes (v7.7.2.3, #219) ──────────────
static std::atomic<uint32_t> s_delete_ram_claim{0};
static std::atomic<uint32_t> s_delete_ram_done{0};

static bool dev3_delete_ram_on_loop_(int persist_index) {
  static uint32_t sequence = 0;
  if (++sequence == 0) ++sequence;
  const uint32_t number = sequence;
  s_delete_ram_done.store(0);
  s_delete_ram_claim.store(number);
  App.scheduler.set_timeout(nullptr, "hist_delete_ram", 0, [persist_index, number]() {
    uint32_t claim = number;
    if (!s_delete_ram_claim.compare_exchange_strong(claim, 0)) return;
    dev3_delete_clear_ram_(persist_index);
    dev3_clear_pending_mark_(persist_index, false);
    s_delete_ram_done.store(number);
  });
  for (int i = 0; i < 300 && s_delete_ram_done.load() != number; ++i) {
    vTaskDelay(pdMS_TO_TICKS(100));
  }
  if (s_delete_ram_done.load() == number) return true;
  uint32_t claim = number;
  if (s_delete_ram_claim.compare_exchange_strong(claim, 0)) {
    dev3_clear_pending_mark_(persist_index, true);
    return false;
  }
  while (s_delete_ram_done.load() != number) vTaskDelay(pdMS_TO_TICKS(10));
  return true;
}

static void delete_data_task_(void *arg) {
  const int persist_index = (int) (intptr_t) arg;
  Dev3DeleteStatus status;
  status.persist_index = persist_index;
  if (!dev3_lock_(portMAX_DELAY)) {
    status.state = DEV3_DEL_FAILED;
    status.finished_epoch = dev3_clock_();
    status.stack_free = (uint32_t) (uxTaskGetStackHighWaterMark(nullptr) * sizeof(StackType_t));
    dev3_delete_put_(status, false);
    vTaskDelete(nullptr);
    return;
  }
  status.state = DEV3_DEL_RUNNING;
  dev3_delete_put_(status, true);
  dev3_store_changed_();
  bool clear_ram = false;
  if (persist_index == DEV3_DELETE_ALL) {
    status.state = clear_persisted_history_(&clear_ram) ? DEV3_DEL_DONE : DEV3_DEL_FAILED;
  } else {
    status.state = dev3_delete_device_(persist_index, &status.erased, &status.failed);
    clear_ram = status.state == DEV3_DEL_DONE;
  }
  if (clear_ram && !dev3_delete_ram_on_loop_(persist_index)) status.state = DEV3_DEL_FAILED;
  dev3_store_changed_();
  status.finished_epoch = dev3_clock_();
  status.stack_free = (uint32_t) (uxTaskGetStackHighWaterMark(nullptr) * sizeof(StackType_t));
  dev3_delete_put_(status, false);
  dev3_unlock_();
  vTaskDelete(nullptr);
}

static uint8_t dev3_admit_(int persist_index, int metric_index, int row) {
  const bool importing = metric_index >= 0;
  if ((importing || persist_index != DEV3_DELETE_ALL) && (persist_index < 0 || persist_index >= PERSIST_DEVICE_COUNT)) {
    return DEV3_ADMIT_UNKNOWN;
  }
  if (importing && dev3_clock_() == 0) return DEV3_ADMIT_CLOCK;
  if (dev3_delete_reserved_()) return DEV3_ADMIT_RESERVED;
  if (dev3_import_reserved_()) return DEV3_ADMIT_IMPORTING;
  if (!dev3_lock_(0)) return DEV3_ADMIT_LOCKED;
  uint8_t result = DEV3_ADMIT_OK;
  portENTER_CRITICAL(&g_dev_persist_status_mux);
  if (g_dev3_delete_reserved) {
    result = DEV3_ADMIT_RESERVED;
  } else if (g_dev3_import_reserved) {
    result = DEV3_ADMIT_IMPORTING;
  } else if (importing) {
    g_dev3_import_reserved = true;
  } else {
    g_dev3_delete = Dev3DeleteStatus();
    g_dev3_delete.persist_index = persist_index;
    g_dev3_delete.state = DEV3_DEL_SCHEDULED;
    g_dev3_delete_reserved = true;
  }
  portEXIT_CRITICAL(&g_dev_persist_status_mux);
  if (result == DEV3_ADMIT_OK && importing) {
    dev3_import_open_(persist_index, metric_index, row, (uint32_t) (esp_timer_get_time() / 1000));
  }
  dev3_unlock_();
  return result;
}

static uint8_t dev3_delete_admit_(int persist_index) {
  return dev3_admit_(persist_index, -1, 0);
}

static uint8_t dev3_import_admit_(int persist_index, int metric_index, int row) {
  if (metric_index < 0) return DEV3_ADMIT_UNKNOWN;
  return dev3_admit_(persist_index, metric_index, row);
}

static void schedule_delete_data_(int persist_index) {
  BaseType_t ret = xTaskCreate(delete_data_task_, "hist_delete", 8192, (void *) (intptr_t) persist_index, 1, nullptr);
  if (ret != pdPASS) {
    ESP_LOGE(TAG, "schedule_delete_data_: xTaskCreate failed (ret=%d)", (int)ret);
    Dev3DeleteStatus status;
    status.persist_index = persist_index;
    status.state = DEV3_DEL_FAILED;
    status.finished_epoch = dev3_clock_();
    dev3_delete_put_(status, false);
  }
}

static void dev3_import_task_(void *) {
  auto *cache = new (std::nothrow) Dev3Cache();
  auto *verify = new (std::nothrow) DeviceWindow();
  bool failed = cache == nullptr || verify == nullptr;
  Dev3ImportStatus status = dev3_import_get_(nullptr, nullptr);
  const int p = status.persist_index;
  bool ended = false;
  while (!failed && !ended) {
    HistEntry points[DEV3_IMPORT_BATCH];
    const int count = dev3_import_take_(points, DEV3_IMPORT_BATCH, &ended);
    if (count == 0) {
      if (!ended) vTaskDelay(pdMS_TO_TICKS(50));
      continue;
    }
    if (!dev3_lock_(portMAX_DELAY)) {
      failed = true;
      break;
    }
    dev3_store_changed_();
    Dev3Work work;
    const esp_err_t err = nvs_open_from_partition(HISTORY_PARTITION_LABEL, HISTORY_NAMESPACE, NVS_READWRITE, &work.handle);
    failed = err != ESP_OK;
    if (!failed) {
      work.now = dev3_clock_();
      work.verify = verify;
      failed = !dev3_import_batch_(work, p, *cache, status.row, points, count, &status);
      if (cache->has_meta) dev3_status_range_(p, cache->meta.oldest_window, cache->meta.newest_window);
      nvs_close(work.handle);
    }
    dev3_store_changed_();
    dev3_unlock_();
    dev3_import_counts_put_(status);
  }
  const uint32_t stack_free = (uint32_t) (uxTaskGetStackHighWaterMark(nullptr) * sizeof(StackType_t));
  dev3_import_end_(failed, stack_free);
  delete verify;
  delete cache;
  vTaskDelete(nullptr);
}

static void schedule_import_() {
  if (xTaskCreate(dev3_import_task_, "hist_import", 8192, nullptr, 1, nullptr) != pdPASS) {
    dev3_import_end_(true, 0);
  }
}

enum Dev3CountAdmit : uint8_t { DEV3_COUNT_OK = 0, DEV3_COUNT_LOCKED = 1, DEV3_COUNT_BUSY = 2 };

static bool dev3_count_active_(uint8_t state) {
  return state == DEV3_CNT_SCHEDULED || state == DEV3_CNT_RUNNING;
}

static bool dev3_count_busy_() {
  return dev3_count_active_(dev3_keys_get_().state) || dev3_count_active_(dev3_census_get_().state);
}

static uint8_t dev3_count_admit_(int persist_index) {
  if (dev3_count_busy_()) return DEV3_COUNT_BUSY;
  if (!dev3_lock_(0)) return DEV3_COUNT_LOCKED;
  uint8_t result = DEV3_COUNT_OK;
  if (dev3_import_reserved_() || dev3_delete_reserved_()) {
    result = DEV3_COUNT_LOCKED;
  } else if (dev3_count_busy_()) {
    result = DEV3_COUNT_BUSY;
  } else {
    Dev3KeyCount count;
    count.persist_index = persist_index;
    count.state = DEV3_CNT_SCHEDULED;
    dev3_keys_put_(count);
  }
  dev3_unlock_();
  return result;
}

static uint8_t dev3_census_admit_() {
  if (dev3_count_busy_()) return DEV3_COUNT_BUSY;
  if (!dev3_lock_(0)) return DEV3_COUNT_LOCKED;
  uint8_t result = DEV3_COUNT_OK;
  if (dev3_import_reserved_() || dev3_delete_reserved_()) {
    result = DEV3_COUNT_LOCKED;
  } else if (dev3_count_busy_()) {
    result = DEV3_COUNT_BUSY;
  } else {
    Dev3Census census;
    census.state = DEV3_CNT_SCHEDULED;
    dev3_census_put_(census);
  }
  dev3_unlock_();
  return result;
}

static void dev3_key_count_task_(void *arg) {
  const int p = (int) (intptr_t) arg;
  Dev3KeyCount count;
  count.persist_index = p;
  esp_err_t err = ESP_FAIL;
  if (dev3_lock_(portMAX_DELAY)) {
    count.state = DEV3_CNT_RUNNING;
    dev3_keys_put_(count);
    const NvsKey key = device3_meta_key_(PERSIST_DEVICE_IDS[p]);
    nvs_handle_t handle;
    err = nvs_open_from_partition(HISTORY_PARTITION_LABEL, HISTORY_NAMESPACE, NVS_READONLY, &handle);
    if (err == ESP_OK) {
      size_t reads = 0;
      nvs_iterator_t iterator = nullptr;
      err = nvs_entry_find_in_handle(handle, NVS_TYPE_ANY, &iterator);
      while (err == ESP_OK) {
        nvs_entry_info_t info;
        err = nvs_entry_info(iterator, &info);
        maybe_yield_nvs_scan_(++reads);
        if (err != ESP_OK) {
          if (err == ESP_ERR_NVS_NOT_FOUND) err = ESP_FAIL;
          break;
        }
        switch (dev3_delete_key_class_(info.key, key.s)) {
          case 1: count.d3++; break;
          case 2: count.ds++; break;
          case 3: count.dm++; break;
          case 4: count.m3++; break;
        }
        err = nvs_entry_next(&iterator);
      }
      nvs_release_iterator(iterator);
      nvs_close(handle);
    }
    dev3_unlock_();
  }
  count.state = err == ESP_ERR_NVS_NOT_FOUND || err == ESP_OK ? DEV3_CNT_DONE : DEV3_CNT_FAILED;
  count.finished_epoch = dev3_clock_();
  count.stack_free = (uint32_t) (uxTaskGetStackHighWaterMark(nullptr) * sizeof(StackType_t));
  dev3_keys_put_(count);
  vTaskDelete(nullptr);
}

static void schedule_key_count_(int persist_index) {
  if (xTaskCreate(dev3_key_count_task_, "hist_keys", 8192, (void *) (intptr_t) persist_index, 1, nullptr) != pdPASS) {
    Dev3KeyCount count;
    count.persist_index = persist_index;
    count.state = DEV3_CNT_FAILED;
    count.finished_epoch = dev3_clock_();
    dev3_keys_put_(count);
  }
}

static void dev3_census_task_(void *) {
  Dev3Census census;
  Dev3CensusRow rows[DEV3_CENSUS_ROWS];
  bool success = false;
  if (dev3_lock_(portMAX_DELAY)) {
    census.state = DEV3_CNT_RUNNING;
    dev3_census_put_(census);
    for (int i = 0; i < PERSIST_DEVICE_COUNT; ++i) rows[i].hash = device_id_hash_(PERSIST_DEVICE_IDS[i]);

    nvs_handle_t handle;
    const esp_err_t opened = nvs_open_from_partition(HISTORY_PARTITION_LABEL, HISTORY_NAMESPACE, NVS_READONLY, &handle);
    if (opened == ESP_OK || opened == ESP_ERR_NVS_NOT_FOUND) {
      int reads = 0;
      nvs_iterator_t iterator = nullptr;
      esp_err_t err = nvs_entry_find(HISTORY_PARTITION_LABEL, nullptr, NVS_TYPE_ANY, &iterator);
      while (err == ESP_OK) {
        nvs_entry_info_t entry;
        if (nvs_entry_info(iterator, &entry) != ESP_OK) {
          err = ESP_FAIL;
          break;
        }
        dev3_census_key_(entry, census, rows);
        maybe_yield_nvs_scan_(++reads);
        err = nvs_entry_next(&iterator);
      }
      nvs_release_iterator(iterator);
      success = err == ESP_ERR_NVS_NOT_FOUND;
      if (opened == ESP_OK) {
        if (success) {
          for (int i = 0; i < PERSIST_DEVICE_COUNT + census.foreign; ++i) {
            auto &row = rows[i];
            maybe_yield_nvs_scan_(++reads);
            row.v3 = dev3_census_owner_<DeviceWindowMeta>(handle, "m3", row.hash, DEV3_MAGIC, DEV3_VERSION);
            maybe_yield_nvs_scan_(++reads);
            row.ring = dev3_census_owner_<DeviceHistoryMeta>(handle, "dm", row.hash, DEV_HIST_MAGIC, DEV_HIST_VERSION);
          }
        }
        nvs_close(handle);
      }
    }
    dev3_unlock_();
  }
  if (!success) census = Dev3Census();
  census.state = success ? DEV3_CNT_DONE : DEV3_CNT_FAILED;
  census.finished_epoch = dev3_clock_();
  census.stack_free = (uint32_t) (uxTaskGetStackHighWaterMark(nullptr) * sizeof(StackType_t));
  dev3_census_put_(census, success ? rows : nullptr);
  vTaskDelete(nullptr);
}

static void schedule_census_() {
  if (xTaskCreate(dev3_census_task_, "hist_census", 8192, nullptr, 1, nullptr) != pdPASS) {
    Dev3Census census;
    census.state = DEV3_CNT_FAILED;
    census.finished_epoch = dev3_clock_();
    dev3_census_put_(census);
  }
}

// ═══════════════════════════════════════════════════════════════════
// PingAdapter — periodic ICMP ping probe as a low-priority RTOS task
//
// Pings the configured target every 60 seconds (3 probes, 200ms spacing).
// Computes average RTT (ms) and success rate (%) and feeds them into the
// corresponding SensorEntity via add_sample() / mark_seen().
//
// Single-core constraints (BUG-043 / LESSON-OPS-053):
//   - Task priority tskIDLE_PRIORITY+1 (lowest non-idle) — yields between pings
//   - Total ping cycle ≈ 600ms (3 × 200ms) — well within 60s interval
//   - No mutex held during vTaskDelay or ping waits
//   - WiFi-down check skips cycle gracefully (no crash, no stall)
// ═══════════════════════════════════════════════════════════════════

#include <atomic>

// Ping task stack watermark — updated every cycle, read by /api/status.
// Declared outside #ifdef so web-handler.h can always reference it
// (reads 0 when ping is not configured — no #ifdef needed in status handler).
static volatile uint32_t g_ping_stack_watermark_bytes = 0;
#ifdef PING_DEVICE_INDEX
class PingAdapter {
 public:
  // Call once from on_boot lambda. Spawns the background task.
  void start(int device_index, const char* target_host) {
    device_index_ = device_index;
    target_host_  = target_host;
    sem_ = xSemaphoreCreateBinary();
    if (!sem_) {
      ESP_LOGE(TAG, "PingAdapter: failed to create semaphore");
      return;
    }
    xTaskCreate(ping_task_, "ping_adapter", 4096, this,
                tskIDLE_PRIORITY + 1, nullptr);
  }

 private:
  int device_index_     = -1;
  const char* target_host_ = nullptr;
  SemaphoreHandle_t sem_ = nullptr;

  // Serialize the session check with the counter update. Keep profile reads and
  // semaphore operations outside this lock because they may yield.
  std::atomic<bool> cycle_locked_{false};
  std::atomic<esp_ping_handle_t> active_session_{nullptr};
  bool cycle_complete_ = false;
  uint32_t total_time_ms_ = 0;
  uint32_t recv_count_    = 0;
  uint32_t send_count_    = 0;

  void lock_cycle_() {
    while (cycle_locked_.exchange(true, std::memory_order_acquire)) vTaskDelay(1);
  }

  void unlock_cycle_() {
    cycle_locked_.store(false, std::memory_order_release);
  }

  bool active_session_is_(esp_ping_handle_t hdl) {
    return active_session_.compare_exchange_strong(hdl, hdl, std::memory_order_relaxed);
  }

  // ── ESP-IDF ping callbacks ──────────────────────────────────────

  static void on_ping_success_(esp_ping_handle_t hdl, void* args) {
    uint32_t elapsed_ms = 0;
    esp_ping_get_profile(hdl, ESP_PING_PROF_TIMEGAP, &elapsed_ms, sizeof(elapsed_ms));
    auto* self = static_cast<PingAdapter*>(args);
    self->lock_cycle_();
    if (self->active_session_is_(hdl)) self->total_time_ms_ += elapsed_ms;
    self->unlock_cycle_();
  }

  static void on_ping_timeout_(esp_ping_handle_t /*hdl*/, void* /*args*/) {
    // Counted in on_ping_end_ via send_count - recv_count
  }

  static void on_ping_end_(esp_ping_handle_t hdl, void* args) {
    auto* self = static_cast<PingAdapter*>(args);
    uint32_t sent = 0, received = 0;
    esp_ping_get_profile(hdl, ESP_PING_PROF_REQUEST, &sent, sizeof(sent));
    esp_ping_get_profile(hdl, ESP_PING_PROF_REPLY, &received, sizeof(received));
    self->lock_cycle_();
    const bool active = self->active_session_is_(hdl);
    if (active) {
      self->send_count_ = sent;
      self->recv_count_ = received;
      self->cycle_complete_ = true;
    }
    self->unlock_cycle_();
    if (active) xSemaphoreGive(self->sem_);
  }

  // ── Main task ──────────────────────────────────────────────────

  static void ping_task_(void* arg) {
    auto* self = static_cast<PingAdapter*>(arg);
    while (true) {
      // ── 1. WiFi-down check ──────────────────────────────────────
      wifi_ap_record_t ap_info;
      if (esp_wifi_sta_get_ap_info(&ap_info) != ESP_OK) {
        ESP_LOGW(TAG, "PingAdapter: WiFi not connected, skipping cycle");
        vTaskDelay(pdMS_TO_TICKS(60000));
        continue;
      }

      // ── 2. DNS resolution ───────────────────────────────────────
      ip_addr_t target_addr;
      memset(&target_addr, 0, sizeof(target_addr));
      struct addrinfo hints = {};
      hints.ai_family = AF_INET;
      struct addrinfo* res = nullptr;
      int err = lwip_getaddrinfo(self->target_host_, nullptr, &hints, &res);
      if (err != 0 || res == nullptr) {
        ESP_LOGW(TAG, "PingAdapter: DNS resolution failed for %s, err=%d", self->target_host_, err);
        devices[self->device_index_].metric_states[0].valid = false;
        devices[self->device_index_].metric_states[1].valid = false;
        if (res) lwip_freeaddrinfo(res);
        vTaskDelay(pdMS_TO_TICKS(60000));
        continue;
      }
      auto* sa = reinterpret_cast<struct sockaddr_in*>(res->ai_addr);
      ip4_addr_set_u32(&target_addr, sa->sin_addr.s_addr);
      lwip_freeaddrinfo(res);

      // ── 3. Configure and run ping session ───────────────────────
      esp_ping_config_t cfg     = ESP_PING_DEFAULT_CONFIG();
      cfg.target_addr            = target_addr;
      cfg.count                  = 3;
      cfg.interval_ms            = 200;
      cfg.timeout_ms             = 3000;
      cfg.task_stack_size        = 2048;
      cfg.task_prio              = tskIDLE_PRIORITY + 1;

      esp_ping_callbacks_t cbs  = {};
      cbs.on_ping_success        = on_ping_success_;
      cbs.on_ping_timeout        = on_ping_timeout_;
      cbs.on_ping_end            = on_ping_end_;
      cbs.cb_args                = self;

      esp_ping_handle_t hdl;
      if (esp_ping_new_session(&cfg, &cbs, &hdl) != ESP_OK) {
        ESP_LOGE(TAG, "PingAdapter: failed to create ping session");
        vTaskDelay(pdMS_TO_TICKS(60000));
        continue;
      }

      self->lock_cycle_();
      self->total_time_ms_ = 0;
      self->recv_count_ = 0;
      self->send_count_ = 0;
      self->cycle_complete_ = false;
      self->active_session_.store(hdl, std::memory_order_relaxed);
      self->unlock_cycle_();
      xSemaphoreTake(self->sem_, 0);
      esp_ping_start(hdl);

      // A late give can wake the task. Accept completion only from this
      // session, and keep the original 15 s deadline across wakeups.
      const TickType_t start = xTaskGetTickCount();
      const TickType_t timeout = pdMS_TO_TICKS(15000);
      TickType_t elapsed = 0;
      bool completed = false;
      while (elapsed < timeout && xSemaphoreTake(self->sem_, timeout - elapsed) == pdTRUE) {
        self->lock_cycle_();
        completed = self->cycle_complete_;
        self->unlock_cycle_();
        if (completed) break;
        elapsed = xTaskGetTickCount() - start;
      }
      self->lock_cycle_();
      self->active_session_.store(nullptr, std::memory_order_relaxed);
      self->unlock_cycle_();
      esp_ping_stop(hdl);
      esp_ping_delete_session(hdl);

      if (!completed) {
        // Semaphore timed out — ping session did not report results; mark metrics invalid
        ESP_LOGW(TAG, "PingAdapter: ping session timed out, marking metrics invalid");
        devices[self->device_index_].metric_states[0].current_value  = NAN;
        devices[self->device_index_].metric_states[0].valid          = false;
        devices[self->device_index_].metric_states[0].last_update_epoch = ::time(nullptr);
        devices[self->device_index_].metric_states[1].current_value  = 0.0f;
        devices[self->device_index_].metric_states[1].valid          = false;
        devices[self->device_index_].metric_states[1].last_update_epoch = ::time(nullptr);
        vTaskDelay(pdMS_TO_TICKS(60000));
        continue;
      }

      // ── 4. Compute results and feed SensorEntity ────────────────
      float success_pct = (self->send_count_ > 0)
          ? static_cast<float>(self->recv_count_) / self->send_count_ * 100.0f
          : 0.0f;

      if (self->recv_count_ > 0) {
        float avg_rtt = static_cast<float>(self->total_time_ms_) / self->recv_count_;
        devices[self->device_index_].add_sample(0, avg_rtt);   // ping_ms
        ESP_LOGI(TAG, "PingAdapter: rtt=%.0fms success=%.0f%% (%u/%u)",
                 avg_rtt, success_pct, self->recv_count_, self->send_count_);
      } else {
        // All 3 pings timed out — mark ping_ms invalid, don't update accumulator
        devices[self->device_index_].metric_states[0].current_value  = NAN;
        devices[self->device_index_].metric_states[0].valid          = false;
        devices[self->device_index_].metric_states[0].last_update_epoch = ::time(nullptr);
        ESP_LOGW(TAG, "PingAdapter: all pings failed (0/%u), marking ping_ms invalid",
                 self->send_count_);
      }
      devices[self->device_index_].add_sample(1, success_pct); // success_pct
      devices[self->device_index_].mark_seen(::time(nullptr));

      // ── 5. Sleep 60s before next cycle ─────────────────────────
      // ── Stack watermark telemetry (v7.6.7.3) ──────────────────
      g_ping_stack_watermark_bytes =
          (uint32_t)(uxTaskGetStackHighWaterMark(nullptr) * sizeof(StackType_t));
      vTaskDelay(pdMS_TO_TICKS(60000));
    }
  }
};
#endif  // PING_DEVICE_INDEX


// ═══════════════════════════════════════════════════════════════════
// Aggregator — satellite polling task and shared cache
// ═══════════════════════════════════════════════════════════════════
//
// Polls configured satellites on a schedule, caches their manifest,
// live, and status responses in RAM. Results are served by the
// aggregator API endpoints (v7.5.5.2).
//
// Thread safety: SatelliteCache structs are written by the polling
// task (RTOS context) and read by web handlers (ESPHome loop context).
// s_cache_mutex guards all reads and writes to the cache buffers.
// Torn-read prevention: fetch_to_buffer() writes into s_fetch_tmp
// (no mutex held during slow network I/O), then the completed result
// is copied into the cache under the mutex.
// ═══════════════════════════════════════════════════════════════════

#if AGGREGATOR_ENABLED
// Use lwIP BSD sockets for HTTP fetches — esp_http_client.h is not in
// ESPHome's IDF PRIV_REQUIRES; lwip/sockets.h is already available.
#include <lwip/sockets.h>

static const char* TAG_AGG = "aggregator";
#ifndef AGG_MANIFEST_BUF_SIZE
// Maximum buffer size for cached satellite manifest JSON.
// Must accommodate the largest manifest a satellite can produce.
// A satellite with 5+ sensors and system devices generates ~5–6KB manifests.
// Truncation detection: if manifest_len >= AGG_MANIFEST_BUF_SIZE - 1,
// the manifest was likely truncated by fetch_to_buffer().
static constexpr uint16_t AGG_MANIFEST_BUF_SIZE = 8192;
#endif
static constexpr const char AGGREGATOR_TEST_SATELLITE_ROUTE[] =
    "/api/aggregator/test-satellite";
static constexpr size_t AGGREGATOR_TEST_SATELLITE_ROUTE_LEN =
    sizeof(AGGREGATOR_TEST_SATELLITE_ROUTE) - 1;
static constexpr size_t AGGREGATOR_SATELLITE_ROUTE_PREFIX_LEN =
    sizeof("/api/aggregator/satellite/") - 1;

struct SatelliteCache {
  const char* id;
  const char* name;
  const char* base_url;
  int poll_interval_seconds;

  // ── Owned string storage for NVS-loaded satellites (v7.6.0.0) ──
  // When loaded from NVS, id/name/base_url point to these buffers.
  // When loaded from compile-time arrays, they point to static literals.
  char id_buf[32];       // max satellite ID length (NVS s{i}_id max 31 chars)
  char name_buf[64];     // max friendly name (NVS s{i}_name max 63 chars)
  char url_buf[128];     // max base URL (NVS s{i}_url max 127 chars)

  // Cached responses (statically allocated — no malloc)
  char manifest_json[AGG_MANIFEST_BUF_SIZE];  // cached /api/manifest response
  char live_json[2048];         // cached /api/v2/live response
  char status_json[2048];       // cached /api/status/full response
  uint16_t manifest_len;
  uint16_t live_len;
  uint16_t status_len;

  // State
  uint32_t last_manifest_fetch;
  uint32_t last_live_fetch;
  uint32_t last_status_fetch;
  bool reachable;
  uint32_t last_seen_epoch;
  uint8_t consecutive_failures;

  void clear_cache() {
    manifest_json[0] = '\0'; manifest_len = 0;
    live_json[0] = '\0'; live_len = 0;
    status_json[0] = '\0'; status_len = 0;
    reachable = false;
    consecutive_failures = 0;
    last_manifest_fetch = 0;
    last_live_fetch = 0;
    last_status_fetch = 0;
    last_seen_epoch = 0;
  }

  void set_identity(const char* new_id, const char* new_name, const char* new_url, int poll_s) {
    strncpy(id_buf, new_id, sizeof(id_buf) - 1);
    id_buf[sizeof(id_buf) - 1] = '\0';
    strncpy(name_buf, new_name, sizeof(name_buf) - 1);
    name_buf[sizeof(name_buf) - 1] = '\0';
    strncpy(url_buf, new_url, sizeof(url_buf) - 1);
    url_buf[sizeof(url_buf) - 1] = '\0';
    id = id_buf;
    name = name_buf;
    base_url = url_buf;
    poll_interval_seconds = poll_s;
  }
};

static SatelliteCache satellite_caches[MAX_SATELLITES];
static int runtime_satellite_count = 0;   // actual count at runtime (≤ MAX_SATELLITES)
static uint32_t satellite_config_generation = 0;  // Incremented on add/delete/reset to detect config changes

// Snapshot structure for safe NVS writes from deferred task
struct SatelliteNVSSnapshot {
  int count;
  struct {
    char id[32];
    char name[64];
    char url[128];
    uint16_t poll_interval_seconds;
  } satellites[MAX_SATELLITES];
};

static SemaphoreHandle_t s_cache_mutex = nullptr;

// MUST be called once before starting the polling task:
static void init_aggregator_mutex() {
  s_cache_mutex = xSemaphoreCreateMutex();
}

// Polling task: take mutex before updating cache, give after
#define AGG_LOCK()   xSemaphoreTake(s_cache_mutex, pdMS_TO_TICKS(200))
#define AGG_UNLOCK() xSemaphoreGive(s_cache_mutex)

// Web handlers (v7.5.5.2): take mutex before reading cache, give after
// Use timeout of 100ms — if lock unavailable, serve stale data rather than blocking

// Single static temp buffer, reused across all fetches.
// Safe because aggregator_poll_task is the only writer and fetches are sequential.
static char s_fetch_tmp[AGG_MANIFEST_BUF_SIZE];

// Separate from s_fetch_tmp — the proxy runs in web handler context
// while the polling task runs in RTOS context. They must not share buffers.
// Only accessed by the web handler (ESPHome main loop, single-threaded).
static char s_proxy_tmp[32768];
static uint16_t s_proxy_len = 0;

static char s_status_basic_auth_b64[192] = {0};

static void set_aggregator_poll_basic_auth_(const char *username,
                                            const char *password) {
  s_status_basic_auth_b64[0] = '\0';
  if (username == nullptr || password == nullptr) return;
  if (username[0] == '\0' || password[0] == '\0') return;
  // Build user:pass in stack storage to avoid heap allocation in polling paths.
  constexpr size_t kMaxUserInfoLen = 128;
  char user_info[kMaxUserInfoLen];
  size_t user_len = strlen(username);
  size_t pass_len = strlen(password);
  size_t user_info_len = user_len + 1 + pass_len;
  if (user_info_len >= kMaxUserInfoLen) {
    s_status_basic_auth_b64[0] = '\0';
    return;
  }

  memcpy(user_info, username, user_len);
  user_info[user_len] = ':';
  memcpy(user_info + user_len + 1, password, pass_len);

  static constexpr char kBase64Table[] =
      "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

  size_t out = 0;
  for (size_t i = 0; i < user_info_len; i += 3) {
    if (out + 4 >= sizeof(s_status_basic_auth_b64)) {
      s_status_basic_auth_b64[0] = '\0';
      return;
    }
    uint32_t octet_a = static_cast<uint8_t>(user_info[i]);
    uint32_t octet_b = (i + 1 < user_info_len) ? static_cast<uint8_t>(user_info[i + 1]) : 0;
    uint32_t octet_c = (i + 2 < user_info_len) ? static_cast<uint8_t>(user_info[i + 2]) : 0;
    uint32_t triple = (octet_a << 16) | (octet_b << 8) | octet_c;

    size_t remain = user_info_len - i;
    s_status_basic_auth_b64[out++] = kBase64Table[(triple >> 18) & 0x3F];
    s_status_basic_auth_b64[out++] = kBase64Table[(triple >> 12) & 0x3F];
    s_status_basic_auth_b64[out++] = (remain > 1) ? kBase64Table[(triple >> 6) & 0x3F] : '=';
    s_status_basic_auth_b64[out++] = (remain > 2) ? kBase64Table[triple & 0x3F] : '=';
  }

  s_status_basic_auth_b64[out] = '\0';
}

// All socket operations use lwip_*() prefixed functions (not the BSD-compat
// aliases socket()/connect()/send()/recv()/close()) to avoid namespace
// collision with esphome::socket — see CI failure in PR #64.
//
// Minimal HTTP/1.0 GET using lwIP BSD sockets.
// Avoids esp_http_client.h, which is not in ESPHome's IDF PRIV_REQUIRES.
// Uses lwip/sockets.h and lwip/netdb.h (both already available).
// Returns true and sets *out_len on HTTP 200; false otherwise.
static bool recv_exact_(int sock, char *dst, int len) {
  int total = 0;
  while (total < len) {
    int n = lwip_recv(sock, dst + total, len - total, 0);
    if (n <= 0) return false;
    total += n;
  }
  return true;
}

static bool discard_exact_(int sock, int len) {
  char scratch[128];
  int remaining = len;
  while (remaining > 0) {
    int want = remaining < static_cast<int>(sizeof(scratch))
                   ? remaining
                   : static_cast<int>(sizeof(scratch));
    int n = lwip_recv(sock, scratch, want, 0);
    if (n <= 0) return false;
    remaining -= n;
  }
  return true;
}

static bool recv_crlf_line_(int sock, char *dst, size_t dst_size, int *out_len) {
  if (dst == nullptr || dst_size < 3 || out_len == nullptr) return false;

  int total = 0;
  while (total < static_cast<int>(dst_size - 1)) {
    int n = lwip_recv(sock, dst + total, 1, 0);
    if (n <= 0) return false;
    total += n;
    if (total >= 2 && dst[total - 2] == '\r' && dst[total - 1] == '\n') {
      dst[total] = '\0';
      *out_len = total;
      return true;
    }
  }
  return false;
}

static char ascii_tolower_(char c) {
  return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
}

static bool ascii_ieq_n_(const char *a, const char *b, size_t len) {
  if (a == nullptr || b == nullptr) return false;
  for (size_t i = 0; i < len; ++i) {
    if (ascii_tolower_(a[i]) != ascii_tolower_(b[i])) return false;
  }
  return true;
}

static bool header_has_transfer_encoding_chunked_(const char *hdr) {
  if (hdr == nullptr) return false;

  const char *line = hdr;
  while (*line != '\0') {
    const char *line_end = strstr(line, "\r\n");
    if (line_end == nullptr) break;
    if (line_end == line) break;

    const char *colon = static_cast<const char *>(memchr(line, ':', line_end - line));
    if (colon != nullptr &&
        static_cast<size_t>(colon - line) == strlen("Transfer-Encoding") &&
        ascii_ieq_n_(line, "Transfer-Encoding", strlen("Transfer-Encoding"))) {
      const char *value = colon + 1;
      while (value < line_end && (*value == ' ' || *value == '\t')) value++;

      while (value < line_end) {
        while (value < line_end && (*value == ' ' || *value == '\t' || *value == ',')) value++;
        const char *token_end = value;
        while (token_end < line_end && *token_end != ',') token_end++;
        while (token_end > value &&
               (token_end[-1] == ' ' || token_end[-1] == '\t')) token_end--;

        if (static_cast<size_t>(token_end - value) == strlen("chunked") &&
            ascii_ieq_n_(value, "chunked", strlen("chunked"))) {
          return true;
        }
        value = token_end;
      }
    }

    line = line_end + 2;
  }
  return false;
}

static bool read_chunked_body_(int sock, char *buf, uint16_t buf_size, uint16_t *out_len) {
  if (buf == nullptr || out_len == nullptr || buf_size == 0) return false;

  int total = 0;
  char line[64];
  for (;;) {
    int line_len = 0;
    if (!recv_crlf_line_(sock, line, sizeof(line), &line_len)) return false;

    char *end = nullptr;
    long chunk_size = strtol(line, &end, 16);
    if (end == line || chunk_size < 0) return false;

    if (chunk_size == 0) {
      do {
        if (!recv_crlf_line_(sock, line, sizeof(line), &line_len)) return false;
      } while (!(line_len == 2 && line[0] == '\r' && line[1] == '\n'));
      break;
    }

    int remaining = static_cast<int>(buf_size - 1) - total;
    int to_copy = remaining > 0
                      ? (static_cast<int>(chunk_size) < remaining
                             ? static_cast<int>(chunk_size)
                             : remaining)
                      : 0;

    if (to_copy > 0) {
      if (!recv_exact_(sock, buf + total, to_copy)) return false;
      total += to_copy;
    }
    if (chunk_size > to_copy) {
      if (!discard_exact_(sock, static_cast<int>(chunk_size) - to_copy)) return false;
    }

    char crlf[2];
    if (!recv_exact_(sock, crlf, sizeof(crlf))) return false;
    if (crlf[0] != '\r' || crlf[1] != '\n') return false;
  }

  buf[total] = '\0';
  *out_len = static_cast<uint16_t>(total);
  return true;
}

static bool fetch_to_buffer(const char* url, char* buf, uint16_t buf_size, uint16_t* out_len,
                            int timeout_s = 5, int* out_http_status = nullptr,
                            const char* basic_auth = nullptr) {
  *out_len = 0;
  if (out_http_status != nullptr) *out_http_status = 0;

  // ── Parse "http://host[:port]/path" ────────────────────────────
  if (strncmp(url, "http://", 7) != 0) return false;
  const char* host_start = url + 7;

  char host[128];
  char port_str[8];
  const char* path = "/";

  const char* slash = strchr(host_start, '/');
  const char* colon = strchr(host_start, ':');

  if (colon && (!slash || colon < slash)) {
    // host:port[/path]
    size_t host_len = (size_t)(colon - host_start);
    if (host_len == 0 || host_len >= sizeof(host)) return false;
    memcpy(host, host_start, host_len);
    host[host_len] = '\0';
    const char* port_end = slash ? slash : colon + strlen(colon);
    size_t port_len = (size_t)(port_end - colon - 1);
    if (port_len == 0 || port_len >= sizeof(port_str)) return false;
    memcpy(port_str, colon + 1, port_len);
    port_str[port_len] = '\0';
  } else {
    // host[/path]
    const char* host_end = slash ? slash : host_start + strlen(host_start);
    size_t host_len = (size_t)(host_end - host_start);
    if (host_len == 0 || host_len >= sizeof(host)) return false;
    memcpy(host, host_start, host_len);
    host[host_len] = '\0';
    strcpy(port_str, "80");
  }
  if (slash) path = slash;

  // ── DNS resolution ─────────────────────────────────────────────
  struct addrinfo hints = {};
  hints.ai_family   = AF_INET;
  hints.ai_socktype = SOCK_STREAM;
  struct addrinfo* res = nullptr;
  if (lwip_getaddrinfo(host, port_str, &hints, &res) != 0 || !res) return false;

  // ── Socket, timeout, connect ───────────────────────────────────
  int sock = lwip_socket(res->ai_family, res->ai_socktype, res->ai_protocol);
  if (sock < 0) { lwip_freeaddrinfo(res); return false; }

  struct timeval tv = {};
  tv.tv_sec = timeout_s;
  tv.tv_usec = 0;
  lwip_setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
  lwip_setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

  if (lwip_connect(sock, res->ai_addr, res->ai_addrlen) != 0) {
    lwip_close(sock); lwip_freeaddrinfo(res); return false;
  }
  lwip_freeaddrinfo(res);

  // ── Send HTTP/1.0 GET (no chunked encoding) ────────────────────
  char auth_header[320];
  auth_header[0] = '\0';
  if (basic_auth != nullptr && basic_auth[0] != '\0') {
    int auth_len = snprintf(auth_header, sizeof(auth_header),
                            "Authorization: Basic %s\r\n", basic_auth);
    if (auth_len < 0 || (size_t)auth_len >= sizeof(auth_header)) {
      lwip_close(sock);
      return false;
    }
  }

  char req[768];
  int req_len = snprintf(req, sizeof(req),
      "GET %s HTTP/1.0\r\nHost: %s\r\nConnection: close\r\n%s\r\n",
      path, host, auth_header);
  if (req_len < 0 || (size_t)req_len >= sizeof(req)) { lwip_close(sock); return false; }
  if (lwip_send(sock, req, (size_t)req_len, 0) < 0) { lwip_close(sock); return false; }

  // ── Read response headers into small stack buffer ──────────────
  // Read one byte at a time until \r\n\r\n to find the header/body split.
  // Typical embedded server headers are <500 bytes, so this is bounded.
  char hdr[512];
  int  hdr_len = 0;
  bool hdr_done = false;
  while (!hdr_done && hdr_len < (int)(sizeof(hdr) - 1)) {
    int n = lwip_recv(sock, hdr + hdr_len, 1, 0);
    if (n <= 0) break;
    hdr_len++;
    if (hdr_len >= 4 &&
        hdr[hdr_len - 4] == '\r' && hdr[hdr_len - 3] == '\n' &&
        hdr[hdr_len - 2] == '\r' && hdr[hdr_len - 1] == '\n') {
      hdr_done = true;
    }
  }
  if (!hdr_done) { lwip_close(sock); return false; }
  hdr[hdr_len] = '\0';

  // Parse and check HTTP status (bounded; no reliance on NUL terminator).
  if (strncmp(hdr, "HTTP/", 5) != 0) { lwip_close(sock); return false; }
  const char* hdr_end = hdr + hdr_len;
  const char* sp = (const char*)memchr(hdr, ' ', hdr_len);
  if (!sp) { lwip_close(sock); return false; }
  const char* status = sp + 1;
  while (status < hdr_end && *status == ' ') status++;
  if ((hdr_end - status) < 3) { lwip_close(sock); return false; }
  if (status[0] < '0' || status[0] > '9' ||
      status[1] < '0' || status[1] > '9' ||
      status[2] < '0' || status[2] > '9') {
    lwip_close(sock); return false;
  }
  int http_status_code = (status[0] - '0') * 100 +
                         (status[1] - '0') * 10 +
                         (status[2] - '0');
  if (out_http_status != nullptr) *out_http_status = http_status_code;
  if (http_status_code != 200) { lwip_close(sock); return false; }

  bool is_chunked = header_has_transfer_encoding_chunked_(hdr);
  if (is_chunked) {
    bool ok = read_chunked_body_(sock, buf, buf_size, out_len);
    lwip_close(sock);
    return ok;
  }

  // ── Read body directly into caller's buffer ────────────────────
  int total = 0;
  while (total < (int)(buf_size - 1)) {
    int n = lwip_recv(sock, buf + total, buf_size - 1 - total, 0);
    if (n <= 0) break;
    total += n;
  }
  lwip_close(sock);

  buf[total] = '\0';
  *out_len = (uint16_t)total;
  return true;
}

// ── Satellite manifest probe helper (v7.6.0.1) ─────────────────────────────
// Probe a satellite URL by fetching /api/manifest.
// On success, extracts gateway.id and gateway.name into provided buffers.
// Returns true on success, false on failure (unreachable, non-200, or unparseable manifest).
//
// MUST be called from web handler context only (uses s_proxy_tmp).
// NOT safe to call from the polling task.
static bool probe_satellite_manifest_(
    const char* base_url,
    char* out_id,   size_t id_size,
    char* out_name, size_t name_size)
{
  char url_buf[256];
  int url_len = snprintf(url_buf, sizeof(url_buf), "%s/api/manifest", base_url);
  if (url_len < 0 || (size_t)url_len >= sizeof(url_buf)) return false;

  uint16_t resp_len = 0;
  // Use s_proxy_tmp (web handler context only — single-threaded ESPHome loop)
  if (!fetch_to_buffer(url_buf, s_proxy_tmp, (uint16_t)(sizeof(s_proxy_tmp) - 1), &resp_len)
      || resp_len == 0) {
    ESP_LOGW(TAG_AGG, "probe_satellite_manifest_: unreachable or non-200 at %s", url_buf);
    return false;
  }
  s_proxy_tmp[resp_len] = '\0';

  // Extract gateway.id and gateway.name from the gateway object.
  // Simple strstr parsing (no JSON library on ESP32)
  out_id[0] = '\0';
  out_name[0] = '\0';

  const char* gw = strstr(s_proxy_tmp, "\"gateway\"");
  if (!gw) return false;

  // Find the closing brace of the gateway object to bound searches.
  // We look for the next '}' after the "gateway" key — simple but sufficient
  // for this project's manifest structure (gateway object is shallow).
  const char* gw_end = strchr(gw + 9, '}');  // 9 = strlen("\"gateway\"")
  if (!gw_end) gw_end = s_proxy_tmp + resp_len;  // fallback: end of buffer

  // --- Extract "id" ---
  const char* id_key = strstr(gw, "\"id\"");
  if (id_key && id_key < gw_end) {
    const char* p = id_key + 4;  // skip past "id"
    while (p < gw_end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) ++p;
    if (p < gw_end && *p == ':') {
      ++p;
      while (p < gw_end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) ++p;
      if (p < gw_end && *p == '"') {
        const char* id_val = p + 1;
        const char* id_end = strchr(id_val, '"');
        if (id_end && id_end < gw_end + 32) {  // allow small overshoot for closing quote
          size_t len = (size_t)(id_end - id_val);
          if (len >= id_size) len = id_size - 1;
          memcpy(out_id, id_val, len);
          out_id[len] = '\0';
        }
      }
    }
  }

  // --- Extract "name" ---
  const char* name_key = strstr(gw, "\"name\"");
  if (name_key && name_key < gw_end) {
    const char* p = name_key + 6;  // skip past "name"
    while (p < gw_end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) ++p;
    if (p < gw_end && *p == ':') {
      ++p;
      while (p < gw_end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) ++p;
      if (p < gw_end && *p == '"') {
        const char* name_val = p + 1;
        const char* name_end = strchr(name_val, '"');
        if (name_end && name_end < gw_end + 32) {
          size_t len = (size_t)(name_end - name_val);
          if (len >= name_size) len = name_size - 1;
          memcpy(out_name, name_val, len);
          out_name[len] = '\0';
        }
      }
    }
  }

  // Must have at least an ID to be a valid manifest
  if (out_id[0] == '\0') {
    ESP_LOGW(TAG_AGG, "probe_satellite_manifest_: no gateway.id found in manifest at %s", base_url);
  }
  return out_id[0] != '\0';
}

// ── NVS satellite persistence (v7.6.0.0) ───────────────────────────────────
// Namespace: "agg_sats" (9 chars — under the 15-char NVS key limit)
// Key scheme: count (u8), s{i}_id (str), s{i}_name (str), s{i}_url (str), s{i}_poll (u16)

// Returns the number of satellites loaded, or 0 if NVS is empty/corrupt.
static int load_satellites_from_nvs_() {
  nvs_handle_t nvs;
  esp_err_t err = nvs_open("agg_sats", NVS_READONLY, &nvs);
  if (err != ESP_OK) {
    ESP_LOGW(TAG_AGG, "NVS agg_sats: open failed (%s) — will use compile-time defaults",
             esp_err_to_name(err));
    return 0;
  }

  uint8_t count = 0;
  err = nvs_get_u8(nvs, "count", &count);
  if (err != ESP_OK || count == 0 || count > MAX_SATELLITES) {
    if (err == ESP_ERR_NVS_NOT_FOUND) {
      ESP_LOGI(TAG_AGG, "NVS agg_sats: no 'count' key — first boot, using compile-time defaults");
    } else if (count > MAX_SATELLITES) {
      ESP_LOGW(TAG_AGG, "NVS agg_sats: count=%u exceeds MAX_SATELLITES=%d — using compile-time defaults",
               (unsigned)count, MAX_SATELLITES);
    }
    nvs_close(nvs);
    return 0;
  }

  int loaded = 0;
  for (int i = 0; i < (int)count; i++) {
    char key_id[16], key_name[16], key_url[16], key_poll[16];
    snprintf(key_id,   sizeof(key_id),   "s%d_id",   i);
    snprintf(key_name, sizeof(key_name), "s%d_name", i);
    snprintf(key_url,  sizeof(key_url),  "s%d_url",  i);
    snprintf(key_poll, sizeof(key_poll), "s%d_poll", i);

    char id_tmp[32] = {0};
    char name_tmp[64] = {0};
    char url_tmp[128] = {0};
    size_t id_len = sizeof(id_tmp);
    size_t name_len = sizeof(name_tmp);
    size_t url_len = sizeof(url_tmp);

    if (nvs_get_str(nvs, key_id, id_tmp, &id_len) != ESP_OK ||
        nvs_get_str(nvs, key_name, name_tmp, &name_len) != ESP_OK ||
        nvs_get_str(nvs, key_url, url_tmp, &url_len) != ESP_OK) {
      ESP_LOGE(TAG_AGG, "NVS agg_sats: corrupt entry at index %d — falling back to compile-time defaults", i);
      nvs_close(nvs);
      return 0;
    }

    uint16_t poll_s = 30;
    nvs_get_u16(nvs, key_poll, &poll_s);  // optional — default 30 if missing

    satellite_caches[i].set_identity(id_tmp, name_tmp, url_tmp, (int)poll_s);
    loaded++;
    ESP_LOGI(TAG_AGG, "NVS satellite[%d]: id=%s url=%s poll=%us",
             i, satellite_caches[i].id, satellite_caches[i].base_url, (unsigned)poll_s);
  }

  nvs_close(nvs);
  return loaded;
}

// Rewrites ALL satellite keys from scratch. Called after add, delete, or factory reset reload.
static bool save_satellites_to_nvs_() {
  nvs_handle_t nvs;
  esp_err_t err = nvs_open("agg_sats", NVS_READWRITE, &nvs);
  if (err != ESP_OK) {
    ESP_LOGE(TAG_AGG, "NVS agg_sats: open for write failed (%s)", esp_err_to_name(err));
    return false;
  }

  // Erase all keys first to avoid stale entries after delete+compact
  nvs_erase_all(nvs);

  err = nvs_set_u8(nvs, "count", (uint8_t)runtime_satellite_count);
  if (err != ESP_OK) {
    ESP_LOGE(TAG_AGG, "NVS agg_sats: failed to write count (%s)", esp_err_to_name(err));
    nvs_close(nvs);
    return false;
  }

  bool all_ok = true;
  for (int i = 0; i < runtime_satellite_count; i++) {
    char key_id[16], key_name[16], key_url[16], key_poll[16];
    snprintf(key_id,   sizeof(key_id),   "s%d_id",   i);
    snprintf(key_name, sizeof(key_name), "s%d_name", i);
    snprintf(key_url,  sizeof(key_url),  "s%d_url",  i);
    snprintf(key_poll, sizeof(key_poll), "s%d_poll", i);

    const SatelliteCache& sat = satellite_caches[i];
    if (nvs_set_str(nvs, key_id, sat.id) != ESP_OK ||
        nvs_set_str(nvs, key_name, sat.name) != ESP_OK ||
        nvs_set_str(nvs, key_url, sat.base_url) != ESP_OK ||
        nvs_set_u16(nvs, key_poll, (uint16_t)sat.poll_interval_seconds) != ESP_OK) {
      ESP_LOGE(TAG_AGG, "NVS agg_sats: write failed for satellite %d", i);
      all_ok = false;
      // Continue writing remaining satellites — partial save is better than none
    }
  }

  err = nvs_commit(nvs);
  if (err != ESP_OK) {
    ESP_LOGE(TAG_AGG, "NVS agg_sats: commit failed (%s)", esp_err_to_name(err));
    all_ok = false;
  }
  nvs_close(nvs);

  if (all_ok) {
    ESP_LOGI(TAG_AGG, "NVS agg_sats: saved %d satellites", runtime_satellite_count);
  }
  return all_ok;
}

// Write satellite config snapshot to NVS — used by deferred task
static bool save_satellites_snapshot_to_nvs_(const SatelliteNVSSnapshot* snapshot) {
  if (!snapshot) return false;

  nvs_handle_t nvs;
  esp_err_t err = nvs_open("agg_sats", NVS_READWRITE, &nvs);
  if (err != ESP_OK) {
    ESP_LOGE(TAG_AGG, "NVS agg_sats: open for write failed (%s)", esp_err_to_name(err));
    return false;
  }

  // Erase all keys first to avoid stale entries after delete+compact
  nvs_erase_all(nvs);

  err = nvs_set_u8(nvs, "count", (uint8_t)snapshot->count);
  if (err != ESP_OK) {
    ESP_LOGE(TAG_AGG, "NVS agg_sats: failed to write count (%s)", esp_err_to_name(err));
    nvs_close(nvs);
    return false;
  }

  bool all_ok = true;
  for (int i = 0; i < snapshot->count; i++) {
    char key_id[16], key_name[16], key_url[16], key_poll[16];
    snprintf(key_id,   sizeof(key_id),   "s%d_id",   i);
    snprintf(key_name, sizeof(key_name), "s%d_name", i);
    snprintf(key_url,  sizeof(key_url),  "s%d_url",  i);
    snprintf(key_poll, sizeof(key_poll), "s%d_poll", i);

    const auto& sat = snapshot->satellites[i];
    if (nvs_set_str(nvs, key_id, sat.id) != ESP_OK ||
        nvs_set_str(nvs, key_name, sat.name) != ESP_OK ||
        nvs_set_str(nvs, key_url, sat.url) != ESP_OK ||
        nvs_set_u16(nvs, key_poll, sat.poll_interval_seconds) != ESP_OK) {
      ESP_LOGE(TAG_AGG, "NVS agg_sats: write failed for satellite %d", i);
      all_ok = false;
      // Continue writing remaining satellites — partial save is better than none
    }
  }

  err = nvs_commit(nvs);
  if (err != ESP_OK) {
    ESP_LOGE(TAG_AGG, "NVS agg_sats: commit failed (%s)", esp_err_to_name(err));
    all_ok = false;
  }
  nvs_close(nvs);

  if (all_ok) {
    ESP_LOGI(TAG_AGG, "NVS agg_sats: saved %d satellites from snapshot", snapshot->count);
  }
  return all_ok;
}

// Optimization for add — writes one satellite entry + count without erasing all
static bool save_single_satellite_to_nvs_(int index) {
  if (index < 0 || index >= runtime_satellite_count) return false;

  nvs_handle_t nvs;
  if (nvs_open("agg_sats", NVS_READWRITE, &nvs) != ESP_OK) return false;

  char key_id[16], key_name[16], key_url[16], key_poll[16];
  snprintf(key_id,   sizeof(key_id),   "s%d_id",   index);
  snprintf(key_name, sizeof(key_name), "s%d_name", index);
  snprintf(key_url,  sizeof(key_url),  "s%d_url",  index);
  snprintf(key_poll, sizeof(key_poll), "s%d_poll", index);

  const SatelliteCache& sat = satellite_caches[index];
  bool ok = (nvs_set_u8(nvs, "count", (uint8_t)runtime_satellite_count) == ESP_OK &&
             nvs_set_str(nvs, key_id, sat.id) == ESP_OK &&
             nvs_set_str(nvs, key_name, sat.name) == ESP_OK &&
             nvs_set_str(nvs, key_url, sat.base_url) == ESP_OK &&
             nvs_set_u16(nvs, key_poll, (uint16_t)sat.poll_interval_seconds) == ESP_OK &&
             nvs_commit(nvs) == ESP_OK);

  nvs_close(nvs);
  if (!ok) ESP_LOGE(TAG_AGG, "NVS agg_sats: single save failed for satellite %d", index);
  return ok;
}

// Initialise satellite_caches[] — try NVS first, fall back to compile-time arrays.
// Called at the start of aggregator_poll_task().
static void init_satellite_caches_() {
  int nvs_count = load_satellites_from_nvs_();
  if (nvs_count > 0) {
    runtime_satellite_count = nvs_count;
    ESP_LOGI(TAG_AGG, "Loaded %d satellites from NVS", nvs_count);
  } else {
    // Compile-time fallback
    for (int i = 0; i < MAX_SATELLITES; i++) {
      satellite_caches[i].set_identity(
          SATELLITE_IDS[i], SATELLITE_NAMES[i],
          SATELLITE_URLS[i], SATELLITE_POLL_INTERVALS[i]);
    }
    runtime_satellite_count = MAX_SATELLITES;
    ESP_LOGI(TAG_AGG, "Using %d compile-time satellites (NVS empty)", MAX_SATELLITES);
    if (!save_satellites_to_nvs_()) {
      ESP_LOGW(TAG_AGG, "NVS agg_sats: failed to persist compile-time defaults (non-fatal)");
    }
  }

  // Clear cached response buffers for all active satellites
  for (int i = 0; i < runtime_satellite_count; i++) {
    satellite_caches[i].clear_cache();
  }
}

static void aggregator_poll_task(void* arg) {
  init_satellite_caches_();   // replaces the old inline init loop

  // Initial delay — wait for WiFi and local boot to settle
  vTaskDelay(pdMS_TO_TICKS(10000));

  while (true) {
    // Monotonic uptime for interval tracking — no SNTP dependency.
    // ::time(nullptr) returns 0 before SNTP sync, which breaks interval
    // math and backoff seeding (BUG-058). esp_timer_get_time() counts
    // from boot and is always nonzero after the 10s initial delay.
    uint32_t uptime_s = (uint32_t)(esp_timer_get_time() / 1000000ULL);
    // Wall-clock epoch — only for last_seen_epoch (API display).
    // May be 0 before SNTP sync; that's fine for display purposes.
    uint32_t epoch_now = (uint32_t)::time(nullptr);

    for (int i = 0; i < runtime_satellite_count; i++) {
      // Capture satellite info and generation under lock
      char sat_id[32];
      char sat_base_url[128];
      int sat_poll_interval;
      bool sat_reachable;
      uint32_t sat_last_live;
      uint32_t sat_last_status;
      uint32_t sat_last_manifest;
      uint32_t config_gen;

      if (AGG_LOCK() == pdTRUE) {
        if (i >= runtime_satellite_count) {
          AGG_UNLOCK();
          break;  // Config changed, index no longer valid
        }
        SatelliteCache& sat = satellite_caches[i];
        strncpy(sat_id, sat.id, sizeof(sat_id) - 1);
        sat_id[sizeof(sat_id) - 1] = '\0';
        strncpy(sat_base_url, sat.base_url, sizeof(sat_base_url) - 1);
        sat_base_url[sizeof(sat_base_url) - 1] = '\0';
        sat_poll_interval = sat.poll_interval_seconds;
        sat_reachable = sat.reachable;
        sat_last_live = sat.last_live_fetch;
        sat_last_status = sat.last_status_fetch;
        sat_last_manifest = sat.last_manifest_fetch;
        config_gen = satellite_config_generation;
        AGG_UNLOCK();
      } else {
        continue;  // Couldn't get lock, skip this satellite
      }

      // Back off unreachable satellites to 5-minute polling (saves CPU on C3)
      uint32_t effective_interval = sat_reachable
          ? (uint32_t)sat_poll_interval
          : 300;  // 5 min for unreachable
      bool any_failed = false;

      char url_buf[256];
      uint16_t tmp_len;

      // ── Fetch /api/v2/live (every poll_interval_seconds) ──
      bool live_due = (sat_last_live == 0) ||
                      (uptime_s - sat_last_live >= effective_interval);
      if (live_due) {
        snprintf(url_buf, sizeof(url_buf), "%s/api/v2/live", sat_base_url);
        tmp_len = 0;
        if (fetch_to_buffer(url_buf, s_fetch_tmp, 2048, &tmp_len)
            && tmp_len > 0) {
          if (AGG_LOCK() == pdTRUE) {
            // Verify config unchanged and find satellite by ID
            if (config_gen == satellite_config_generation) {
              int idx = -1;
              for (int j = 0; j < runtime_satellite_count; j++) {
                if (strcmp(satellite_caches[j].id, sat_id) == 0) {
                  idx = j;
                  break;
                }
              }
              if (idx >= 0) {
                SatelliteCache& sat = satellite_caches[idx];
                bool was_unreachable = !sat.reachable;
                memcpy(sat.live_json, s_fetch_tmp, tmp_len + 1);
                sat.live_len = tmp_len;
                sat.last_live_fetch = uptime_s;
                sat.reachable = true;
                sat.consecutive_failures = 0;
                sat.last_seen_epoch = epoch_now;
                if (was_unreachable) {
                  ESP_LOGI(TAG_AGG, "[%s] recovered (was unreachable)", sat_id);
                }
                ESP_LOGI(TAG_AGG, "[%s] live: %u bytes", sat_id, (unsigned)tmp_len);
              } else {
                ESP_LOGW(TAG_AGG, "[%s] satellite removed during fetch, discarding live data", sat_id);
              }
            } else {
              ESP_LOGW(TAG_AGG, "[%s] config changed during fetch (gen %u->%u), discarding live data",
                       sat_id, config_gen, satellite_config_generation);
            }
            AGG_UNLOCK();
          }
        } else {
          any_failed = true;
          ESP_LOGW(TAG_AGG, "[%s] live fetch failed", sat_id);
        }
        vTaskDelay(pdMS_TO_TICKS(500));
      }

      // ── Fetch /api/status (every poll_interval_seconds) ──
      bool status_due = (sat_last_status == 0) ||
                        (uptime_s - sat_last_status >= effective_interval);
      if (status_due) {
        const char *status_basic_auth =
            (s_status_basic_auth_b64[0] != '\0') ? s_status_basic_auth_b64 : nullptr;
        snprintf(url_buf, sizeof(url_buf), "%s/api/status/full", sat_base_url);
        tmp_len = 0;
        if (fetch_to_buffer(url_buf, s_fetch_tmp, static_cast<uint16_t>(sizeof(satellite_caches[0].status_json)), &tmp_len,
                            5, nullptr, status_basic_auth)
            && tmp_len > 0) {
          if (AGG_LOCK() == pdTRUE) {
            // Verify config unchanged and find satellite by ID
            if (config_gen == satellite_config_generation) {
              int idx = -1;
              for (int j = 0; j < runtime_satellite_count; j++) {
                if (strcmp(satellite_caches[j].id, sat_id) == 0) {
                  idx = j;
                  break;
                }
              }
              if (idx >= 0) {
                SatelliteCache& sat = satellite_caches[idx];
                memcpy(sat.status_json, s_fetch_tmp, tmp_len + 1);
                sat.status_len = tmp_len;
                sat.last_status_fetch = uptime_s;
                ESP_LOGI(TAG_AGG, "[%s] status: %u bytes", sat_id, (unsigned)tmp_len);
              } else {
                ESP_LOGW(TAG_AGG, "[%s] satellite removed during fetch, discarding status data", sat_id);
              }
            } else {
              ESP_LOGW(TAG_AGG, "[%s] config changed during fetch, discarding status data", sat_id);
            }
            AGG_UNLOCK();
          }
        } else {
          any_failed = true;
          ESP_LOGW(TAG_AGG, "[%s] status fetch failed", sat_id);
        }
        vTaskDelay(pdMS_TO_TICKS(500));
      }

      // ── Fetch /api/manifest (every 5 minutes) ──
      bool manifest_due = (sat_last_manifest == 0) ||
                          (uptime_s - sat_last_manifest >= 300);
      if (manifest_due) {
        snprintf(url_buf, sizeof(url_buf), "%s/api/manifest", sat_base_url);
        tmp_len = 0;
        if (fetch_to_buffer(url_buf, s_fetch_tmp, (uint16_t)AGG_MANIFEST_BUF_SIZE, &tmp_len)
            && tmp_len > 0) {
          if (AGG_LOCK() == pdTRUE) {
            // Verify config unchanged and find satellite by ID
            if (config_gen == satellite_config_generation) {
              int idx = -1;
              for (int j = 0; j < runtime_satellite_count; j++) {
                if (strcmp(satellite_caches[j].id, sat_id) == 0) {
                  idx = j;
                  break;
                }
              }
              if (idx >= 0) {
                SatelliteCache& sat = satellite_caches[idx];
                memcpy(sat.manifest_json, s_fetch_tmp, tmp_len + 1);
                sat.manifest_len = tmp_len;
                sat.last_manifest_fetch = uptime_s;
                ESP_LOGI(TAG_AGG, "[%s] manifest: %u bytes", sat_id, (unsigned)tmp_len);
              } else {
                ESP_LOGW(TAG_AGG, "[%s] satellite removed during fetch, discarding manifest data", sat_id);
              }
            } else {
              ESP_LOGW(TAG_AGG, "[%s] config changed during fetch, discarding manifest data", sat_id);
            }
            AGG_UNLOCK();
          }
        } else {
          any_failed = true;
          ESP_LOGW(TAG_AGG, "[%s] manifest fetch failed", sat_id);
        }
        vTaskDelay(pdMS_TO_TICKS(500));
      }

      // ── Update reachability after fetch failures ──
      if (any_failed) {
        uint8_t failures = 0;
        if (AGG_LOCK() == pdTRUE) {
          // Verify config unchanged and find satellite by ID
          if (config_gen == satellite_config_generation) {
            int idx = -1;
            for (int j = 0; j < runtime_satellite_count; j++) {
              if (strcmp(satellite_caches[j].id, sat_id) == 0) {
                idx = j;
                break;
              }
            }
            if (idx >= 0) {
              SatelliteCache& sat = satellite_caches[idx];
              sat.consecutive_failures++;
              failures = sat.consecutive_failures;
              if (failures >= 3) {
                sat.reachable = false;
                // BUG-058: Seed timestamps for never-fetched endpoints so the
                // 300s backoff interval starts counting. Only after 3 failures
                // (satellite declared unreachable) — not on transient failures
                // which should retry at normal frequency to handle boot-order
                // races where the satellite comes up seconds after the aggregator.
                if (sat.last_live_fetch == 0)     sat.last_live_fetch = uptime_s;
                if (sat.last_status_fetch == 0)   sat.last_status_fetch = uptime_s;
                if (sat.last_manifest_fetch == 0) sat.last_manifest_fetch = uptime_s;
              }
              if (failures >= 3) {
                ESP_LOGW(TAG_AGG, "[%s] unreachable (failures=%u)",
                         sat_id, (unsigned)failures);
              }
            }
          }
          AGG_UNLOCK();
        }
      }

      // Stagger between satellites to avoid simultaneous connections
      if (i + 1 < runtime_satellite_count) {
        vTaskDelay(pdMS_TO_TICKS(2000));
      }
    }

    // Sleep until next poll cycle
    vTaskDelay(pdMS_TO_TICKS(5000));
  }
}

// ── Deferred management task: reset-satellites ────────────────────────────
// Runs NVS-heavy satellite reset on its own 8 KB stack so the httpd task
// (hardcoded 4 KB by ESPHome/ESP-IDF) is never exposed to NVS frames.

static volatile bool s_reset_satellites_in_progress = false;
static volatile bool s_nvs_save_in_progress = false;

static void reset_satellites_task_(void *) {
  // Erase the NVS satellite namespace
  nvs_handle_t nvs;
  esp_err_t err = nvs_open("agg_sats", NVS_READWRITE, &nvs);
  if (err == ESP_OK) {
    err = nvs_erase_all(nvs);
    if (err == ESP_OK) nvs_commit(nvs);
    nvs_close(nvs);
    if (err != ESP_OK) {
      ESP_LOGE(TAG_AGG, "reset_sats task: NVS erase/commit failed (%s)",
               esp_err_to_name(err));
    }
  } else {
    ESP_LOGE(TAG_AGG, "reset_sats task: NVS open failed (%s)",
             esp_err_to_name(err));
  }

  // Reload compile-time defaults under mutex
  if (AGG_LOCK() == pdTRUE) {
    for (int i = 0; i < MAX_SATELLITES; i++) {
      satellite_caches[i].set_identity(
          SATELLITE_IDS[i], SATELLITE_NAMES[i],
          SATELLITE_URLS[i], SATELLITE_POLL_INTERVALS[i]);
      satellite_caches[i].clear_cache();
    }
    runtime_satellite_count = MAX_SATELLITES;
    satellite_config_generation++;  // Config changed — invalidate in-flight poll operations
    if (!save_satellites_to_nvs_()) {
      ESP_LOGW(TAG_AGG, "reset_sats task: failed to persist defaults (non-fatal)");
    }
    AGG_UNLOCK();
  } else {
    ESP_LOGE(TAG_AGG, "reset_sats task: failed to acquire AGG_LOCK");
  }

  ESP_LOGI(TAG_AGG, "Factory reset complete: %d compile-time satellites restored",
           MAX_SATELLITES);
  s_reset_satellites_in_progress = false;
  vTaskDelete(nullptr);
}

static void schedule_reset_satellites_() {
  BaseType_t ret = xTaskCreate(reset_satellites_task_, "agg_reset_sats", 8192, nullptr, 1, nullptr);
  if (ret != pdPASS) {
    ESP_LOGE(TAG_AGG, "schedule_reset_satellites_: xTaskCreate failed (ret=%d)", (int)ret);
    s_reset_satellites_in_progress = false;
  }
}

static void save_satellites_nvs_task_(void *param) {
  SatelliteNVSSnapshot* snapshot = static_cast<SatelliteNVSSnapshot*>(param);
  if (snapshot) {
    save_satellites_snapshot_to_nvs_(snapshot);
    delete snapshot;
  }
  s_nvs_save_in_progress = false;
  vTaskDelete(nullptr);
}

static void schedule_save_satellites_nvs_() {
  if (s_nvs_save_in_progress) {
    ESP_LOGW(TAG_AGG, "schedule_save_satellites_nvs_: save already in progress, skipping");
    return;
  }
  s_nvs_save_in_progress = true;

  // Capture snapshot under lock
  SatelliteNVSSnapshot* snapshot = new SatelliteNVSSnapshot();
  if (!snapshot) {
    ESP_LOGE(TAG_AGG, "schedule_save_satellites_nvs_: failed to allocate snapshot");
    s_nvs_save_in_progress = false;
    return;
  }

  if (AGG_LOCK() == pdTRUE) {
    snapshot->count = runtime_satellite_count;
    for (int i = 0; i < runtime_satellite_count; i++) {
      strncpy(snapshot->satellites[i].id, satellite_caches[i].id, sizeof(snapshot->satellites[i].id) - 1);
      snapshot->satellites[i].id[sizeof(snapshot->satellites[i].id) - 1] = '\0';
      strncpy(snapshot->satellites[i].name, satellite_caches[i].name, sizeof(snapshot->satellites[i].name) - 1);
      snapshot->satellites[i].name[sizeof(snapshot->satellites[i].name) - 1] = '\0';
      strncpy(snapshot->satellites[i].url, satellite_caches[i].base_url, sizeof(snapshot->satellites[i].url) - 1);
      snapshot->satellites[i].url[sizeof(snapshot->satellites[i].url) - 1] = '\0';
      snapshot->satellites[i].poll_interval_seconds = satellite_caches[i].poll_interval_seconds;
    }
    AGG_UNLOCK();
  } else {
    ESP_LOGE(TAG_AGG, "schedule_save_satellites_nvs_: failed to acquire lock");
    delete snapshot;
    s_nvs_save_in_progress = false;
    return;
  }

  BaseType_t ret = xTaskCreate(save_satellites_nvs_task_, "agg_nvs_save", 8192, snapshot, 1, nullptr);
  if (ret != pdPASS) {
    ESP_LOGE(TAG_AGG, "schedule_save_satellites_nvs_: xTaskCreate failed (ret=%d)", (int)ret);
    delete snapshot;
    s_nvs_save_in_progress = false;
  }
}

static void start_aggregator_task() {
  init_aggregator_mutex();
  if (!s_cache_mutex) {
    ESP_LOGE(TAG_AGG, "Failed to create aggregator mutex");
    return;
  }
  xTaskCreate(aggregator_poll_task, "agg_poll", 10240, nullptr,
              tskIDLE_PRIORITY + 2, nullptr);
  ESP_LOGI(TAG_AGG, "Aggregator polling task started (init pending)");
}

#endif  // AGGREGATOR_ENABLED


// ═══════════════════════════════════════════════════════════════════
// HistoryWebHandler — custom endpoints on ESPHome web server
// ═══════════════════════════════════════════════════════════════════
#if AGGREGATOR_ENABLED
static constexpr int MAX_PROBE_COOLDOWN = MAX_SATELLITES;
static uint32_t s_last_probe_fail_epoch[MAX_PROBE_COOLDOWN] = {};
static char s_last_probe_fail_url[MAX_PROBE_COOLDOWN][128] = {};
#endif

class HistoryWebHandler : public AsyncWebHandler {
 public:
  HistoryWebHandler(std::string username, std::string password, std::string version)
      : mgmt_username_(std::move(username)),
        mgmt_password_(std::move(password)),
        firmware_version_(std::move(version)) {}

  bool is_management_post_route_(const char *p) const {
    if (strcmp(p, "/api/reboot") == 0) return true;
    if (strcmp(p, "/api/delete-data") == 0) return true;
#if AGGREGATOR_ENABLED
    if (strcmp(p, "/api/system/reset-satellites") == 0) return true;
    if (strncmp(p, "/api/aggregator/add-satellite", sizeof("/api/aggregator/add-satellite") - 1) == 0) return true;
    if (strncmp(p, "/api/aggregator/test-satellite", sizeof("/api/aggregator/test-satellite") - 1) == 0) return true;
#endif
    return false;
  }

  bool is_post_or_options_route_(const char *p) const {
    if (is_management_post_route_(p)) return true;
    if (strncmp(p, "/api/import/begin/", 18) == 0) return strncmp(p + 18, "single/", 7) != 0;
    if (strncmp(p, "/api/import/d/", sizeof("/api/import/d/") - 1) == 0) return true;
    if (strncmp(p, "/api/import/finish/", sizeof("/api/import/finish/") - 1) == 0) return true;
#if AGGREGATOR_ENABLED
    // DELETE routes also need OPTIONS for CORS preflight
    if (strncmp(p, "/api/aggregator/satellite/", sizeof("/api/aggregator/satellite/") - 1) == 0) return true;
#endif
    return false;
  }

  bool canHandle(AsyncWebServerRequest *request) const override {
    char url_buf[AsyncWebServerRequest::URL_BUF_SIZE];
    auto url = request->url_to(url_buf);
    const char *p = url.c_str();
    size_t len = url.size();
    if (len > 12 && strncmp(p, "/api/ingest/", 12) == 0) return true;

    if (request->method() == HTTP_GET) {
      if (len >= 11 && strncmp(p, "/history/", 9) == 0) return true;
      if (len == 13 && memcmp(p, "/sensors.json", 13) == 0) return true; if (strcmp(p, "/api/manifest") == 0) return true;
      if (strcmp(p, "/dashboard") == 0) return true;
      if (strcmp(p, "/dashboard.html") == 0) return true;
      if (strcmp(p, "/dashboard-download") == 0) return true;
      if (strcmp(p, "/api/storage-stats") == 0) return true;
      if (strcmp(p, "/api/status/full") == 0) return true;
      if (strcmp(p, "/api/status") == 0) return true;
      if (strcmp(p, "/api/import/status") == 0) return true;
      if (strcmp(p, "/api/v2/live") == 0) return true;
      if (len >= 20 && strncmp(p, "/api/v2/history/", 16) == 0) return true;
      if (strcmp(p, "/favicon.ico") == 0) return true;
#if AGGREGATOR_ENABLED
      if (strcmp(p, "/api/aggregator/gateways") == 0) return true;
      if (strcmp(p, "/api/aggregator/live") == 0) return true;
      if (len > 22 && strncmp(p, "/api/aggregator/proxy/", 22) == 0) return true;
      // Accept GET so handler can return 405 Method Not Allowed (BUG-078 T4 fix)
      if (strncmp(p, "/api/aggregator/add-satellite", sizeof("/api/aggregator/add-satellite") - 1) == 0) return true;
      if (strncmp(p, AGGREGATOR_TEST_SATELLITE_ROUTE, AGGREGATOR_TEST_SATELLITE_ROUTE_LEN) == 0) return true;
      if (strncmp(p, "/api/aggregator/satellite/",
                  AGGREGATOR_SATELLITE_ROUTE_PREFIX_LEN) == 0) return true;
#endif
      return false;
    }

    if (request->method() == HTTP_OPTIONS) {
      return is_post_or_options_route_(p) || is_device_delete_route_(p);
    }

    if (request->method() == HTTP_POST) {
#if AGGREGATOR_ENABLED
      // Accept POST on DELETE-only route so handler can return 405
      if (strncmp(p, "/api/aggregator/satellite/",
                  AGGREGATOR_SATELLITE_ROUTE_PREFIX_LEN) == 0) return true;
#endif
      return is_post_or_options_route_(p);
    }

    if (request->method() == HTTP_DELETE) {
      if (is_device_delete_route_(p)) return true;
#if AGGREGATOR_ENABLED
      if (strncmp(p, "/api/aggregator/satellite/",
                  AGGREGATOR_SATELLITE_ROUTE_PREFIX_LEN) == 0) return true;
#endif
    }

    return false;
  }

  void handleRequest(AsyncWebServerRequest *request) override {
    char url_buf[AsyncWebServerRequest::URL_BUF_SIZE];
    auto url = request->url_to(url_buf);
    const char *p = url.c_str();

    if (request->method() == HTTP_OPTIONS) {
      handle_options_(request);
      return;
    }

    if (strncmp(p, "/api/ingest/", 12) == 0) {
      handle_api_ingest_(request);
      return;
    }

    if (request->method() == HTTP_POST) {
      if (is_management_post_route_(p) && request->contentLength() == 0) {
        send_json_error_(request, 400, "Non-empty body required for management POST");
        return;
      }
      if (strcmp(p, "/api/reboot") == 0) {
        handle_reboot_(request);
        return;
      }
      if (strcmp(p, "/api/delete-data") == 0) {
        handle_delete_data_(request);
        return;
      }
      if (strncmp(p, "/api/import/begin/", 18) == 0) {
        handle_import_begin_(request, p + 18);
        return;
      }
      if (strncmp(p, "/api/import/d/", 14) == 0) {
        handle_import_data_(request, p + 14);
        return;
      }
      if (strncmp(p, "/api/import/finish/", 19) == 0) {
        handle_import_finish_(request, p + 19);
        return;
      }
#if AGGREGATOR_ENABLED
      if (strcmp(p, "/api/system/reset-satellites") == 0) {
        handle_reset_satellites_(request);
        return;
      }
      if (strncmp(p, "/api/aggregator/add-satellite", 29) == 0) {
        handle_add_satellite_(request);
        return;
      }
      if (strncmp(p, AGGREGATOR_TEST_SATELLITE_ROUTE,
                  AGGREGATOR_TEST_SATELLITE_ROUTE_LEN) == 0) {
        handle_test_satellite_(request);
        return;
      }
      if (strncmp(p, "/api/aggregator/satellite/",
                  AGGREGATOR_SATELLITE_ROUTE_PREFIX_LEN) == 0) {
        handle_delete_satellite_(request);
        return;
      }
#endif
      request->send(404);
      return;
    }

    if (request->method() == HTTP_DELETE) {
      if (is_device_delete_route_(p)) {
        handle_delete_device_history_(request, p + DEVICE_DELETE_PREFIX_LEN);
        return;
      }
#if AGGREGATOR_ENABLED
      if (strncmp(p, "/api/aggregator/satellite/",
                  AGGREGATOR_SATELLITE_ROUTE_PREFIX_LEN) == 0) {
        handle_delete_satellite_(request);
        return;
      }
#endif
      request->send(404);
      return;
    }
    // Route GET to POST-only aggregator endpoints — handlers return 405 (BUG-078 T4)
#if AGGREGATOR_ENABLED
      if (strncmp(p, "/api/aggregator/add-satellite", 29) == 0) {
        handle_add_satellite_(request);
        return;
      }
      if (strncmp(p, AGGREGATOR_TEST_SATELLITE_ROUTE,
                  AGGREGATOR_TEST_SATELLITE_ROUTE_LEN) == 0) {
        handle_test_satellite_(request);
        return;
      }
      if (strncmp(p, "/api/aggregator/satellite/",
                  AGGREGATOR_SATELLITE_ROUTE_PREFIX_LEN) == 0) {
      handle_delete_satellite_(request);
      return;
    }
#endif
    if (strcmp(p, "/favicon.ico") == 0) {
      request->send(204);
      return;
    }
    if (strcmp(p, "/dashboard") == 0 || strcmp(p, "/dashboard.html") == 0) {
      handle_dashboard_(request, false);
      return;
    }
    if (strcmp(p, "/dashboard-download") == 0) {
      handle_dashboard_(request, true);
      return;
    }
    if (strcmp(p, "/api/storage-stats") == 0) {
      handle_storage_stats_(request);
      return;
    }
    if (strcmp(p, "/api/status/full") == 0) {
      handle_status_full_(request);
      return;
    }
    if (strcmp(p, "/api/status") == 0) {
      handle_status_(request);
      return;
    }
    if (strcmp(p, "/api/import/status") == 0) {
      handle_import_status_(request);
      return;
    }
    if (strcmp(p, "/api/manifest") == 0) {
      handle_api_manifest_(request);
      return;
    }
    if (strcmp(p, "/api/v2/live") == 0) {
      handle_api_v2_live_(request);
      return;
    }
    if (strncmp(p, "/api/v2/history/", 16) == 0) {
      handle_api_v2_history_(request, p + 16);
      return;
    }
#if AGGREGATOR_ENABLED
    if (strcmp(p, "/api/aggregator/gateways") == 0) {
      handle_aggregator_gateways_(request);
      return;
    }
    if (strcmp(p, "/api/aggregator/live") == 0) {
      handle_aggregator_live_(request);
      return;
    }
    if (strncmp(p, "/api/aggregator/proxy/", 22) == 0) {
      handle_aggregator_proxy_(request, p + 22);
      return;
    }
#endif
    if (strcmp(p, "/sensors.json") == 0) {
      handle_manifest_(request);
      return;
    }
    if (strncmp(p, "/history/", 9) == 0) {
      handle_history_(request, p + 9);
      return;
    }

    request->send(404);
  }

 private:
  std::string mgmt_username_;
  std::string mgmt_password_;
  std::string firmware_version_;
  mutable uint8_t failed_auth_count_{0};
  mutable int64_t lockout_until_ms_{0};

  static int64_t now_ms_() {
    return esp_timer_get_time() / 1000;
  }

  static constexpr size_t DEVICE_DELETE_PREFIX_LEN = sizeof("/api/v2/history/") - 1;

  bool is_device_delete_route_(const char *p) const {
    if (p == nullptr || strncmp(p, "/api/v2/history/", DEVICE_DELETE_PREFIX_LEN) != 0) return false;
    const char *id = p + DEVICE_DELETE_PREFIX_LEN;
    return *id != '\0' && strchr(id, '/') == nullptr;
  }

  static std::string trim_copy_(const std::string &input) {
    size_t start = 0;
    while (start < input.size() && std::isspace(static_cast<unsigned char>(input[start]))) start++;
    size_t end = input.size();
    while (end > start && std::isspace(static_cast<unsigned char>(input[end - 1]))) end--;
    return input.substr(start, end - start);
  }

  static int base64_value_(unsigned char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
  }

  static bool base64_decode_(const std::string &input, std::string *output) {
    if (output == nullptr) return false;
    output->clear();
    int value = 0;
    int bits = -8;
    for (unsigned char c : input) {
      if (std::isspace(c)) continue;
      if (c == '=') break;
      int decoded = base64_value_(c);
      if (decoded < 0) return false;
      value = (value << 6) | decoded;
      bits += 6;
      if (bits >= 0) {
        output->push_back(static_cast<char>((value >> bits) & 0xFF));
        bits -= 8;
      }
    }
    return true;
  }

  static bool secure_equals_(const std::string &a, const std::string &b) {
    size_t max_len = a.size() > b.size() ? a.size() : b.size();
    unsigned char diff = static_cast<unsigned char>(a.size() ^ b.size());
    for (size_t i = 0; i < max_len; i++) {
      unsigned char ac = i < a.size() ? static_cast<unsigned char>(a[i]) : 0;
      unsigned char bc = i < b.size() ? static_cast<unsigned char>(b[i]) : 0;
      diff |= static_cast<unsigned char>(ac ^ bc);
    }
    return diff == 0;
  }

  void add_common_headers_(AsyncWebServerResponse *resp) const {
    resp->addHeader("Cache-Control", "no-store");
    resp->addHeader("Access-Control-Allow-Methods", "GET, POST, OPTIONS, DELETE");
    resp->addHeader("Access-Control-Allow-Headers", "Authorization, Content-Type");
  }

  static std::string json_escape_(const char *value) {
    std::string escaped;
    if (value == nullptr) return escaped;
    for (const char *p = value; *p != '\0'; ++p) {
      switch (*p) {
        case '"': escaped += "\\\""; break;
        case '\\': escaped += "\\\\"; break;
        case '\b': escaped += "\\b"; break;
        case '\f': escaped += "\\f"; break;
        case '\n': escaped += "\\n"; break;
        case '\r': escaped += "\\r"; break;
        case '\t': escaped += "\\t"; break;
        default: escaped += *p; break;
      }
    }
    return escaped;
  }

  void send_json_error_(AsyncWebServerRequest *request, int status_code,
                        const char *message,
                        uint32_t retry_after_sec = 0) const {
    char body[192];
    snprintf(body, sizeof(body),
             "{\"ok\":false,\"message\":\"%s\",\"status\":%d}",
             message, status_code);
    auto *resp = request->beginResponse(status_code, "application/json", std::string(body));
    add_common_headers_(resp);
    if (status_code == 401) {
      resp->addHeader("WWW-Authenticate", "Basic realm=\"ESP32 Gateway Management\"");
    }
    char retry_after_buf[16];
    if (retry_after_sec > 0) {
      snprintf(retry_after_buf, sizeof(retry_after_buf), "%u", static_cast<unsigned>(retry_after_sec));
      resp->addHeader("Retry-After", retry_after_buf);
    }
    request->send(resp);
  }

  bool extract_basic_auth_(const std::string &auth_header,
                           std::string *username,
                           std::string *password) const {
    std::string auth = trim_copy_(auth_header);
    if (auth.size() < 6) return false;
    if (!(auth.rfind("Basic ", 0) == 0 || auth.rfind("basic ", 0) == 0)) return false;
    std::string encoded = trim_copy_(auth.substr(6));
    std::string decoded;
    if (!base64_decode_(encoded, &decoded)) return false;
    size_t sep = decoded.find(':');
    if (sep == std::string::npos) return false;
    if (username != nullptr) *username = decoded.substr(0, sep);
    if (password != nullptr) *password = decoded.substr(sep + 1);
    return true;
  }

  bool authenticate_management_(AsyncWebServerRequest *request) const {
    // Fast-path: reject requests with no Authorization header before
    // any string allocation or lockout checks to minimize httpd stack usage.
    auto auth_header = request->get_header("Authorization");
    if (!auth_header.has_value()) {
      send_json_error_(request, 401, "Management authentication required");
      return false;
    }

    int64_t now = now_ms_();
    if (lockout_until_ms_ > now) {
      uint32_t retry_after = static_cast<uint32_t>((lockout_until_ms_ - now + 999) / 1000);
      send_json_error_(request, 429, "Too many failed authentication attempts", retry_after);
      return false;
    }

    std::string username;
    std::string password;
    if (!extract_basic_auth_(auth_header.value(), &username, &password)) {
      send_json_error_(request, 401, "Management authentication required");
      return false;
    }

    bool ok = secure_equals_(username, mgmt_username_) && secure_equals_(password, mgmt_password_);
    if (!ok) {
      vTaskDelay(pdMS_TO_TICKS(AUTH_FAILURE_DELAY_MS));
      failed_auth_count_++;
      if (failed_auth_count_ >= AUTH_MAX_FAILURES) {
        failed_auth_count_ = 0;
        lockout_until_ms_ = now_ms_() + AUTH_LOCKOUT_MS;
        send_json_error_(request, 429, "Too many failed authentication attempts", AUTH_LOCKOUT_MS / 1000);
      } else {
        send_json_error_(request, 401, "Authentication failed");
      }
      return false;
    }

    failed_auth_count_ = 0;
    lockout_until_ms_ = 0;
    return true;
  }

  void handle_options_(AsyncWebServerRequest *request) const {
    auto *resp = request->beginResponse(204, "text/plain");
    add_common_headers_(resp);
    request->send(resp);
  }

  void handle_dashboard_(AsyncWebServerRequest *request,
                         bool as_attachment) const {
    // BUG-043 fix: serve gzip-compressed dashboard (~45KB vs ~190KB raw).
    // Reduces HTTP task blocking from 2-4s to <1s, eliminating the primary
    // crash trigger on ESP32-C3.  Content-Encoding: gzip tells the browser
    // to decompress transparently — both viewing and "Save As" work correctly.
    auto *resp = request->beginResponse(
        200, "text/html; charset=utf-8", DASHBOARD_HTML_GZ, DASHBOARD_HTML_GZ_LEN);

    resp->addHeader("Cache-Control", "no-store");
    resp->addHeader("Content-Encoding", "gzip");
    if (as_attachment) {
      resp->addHeader("Content-Disposition",
                      "attachment; filename=\"dashboard.html\"");
    }
    request->send(resp);
  }

  void handle_manifest_(AsyncWebServerRequest *request) const {
    auto *resp = request->beginResponseStream("application/json");
    resp->addHeader("Cache-Control", "no-store");
    resp->print("[");
    bool first = true;
    for (int i = 0; i < NUM_DEVICES; i++) {
      if (devices[i].category_id != 0) continue;  // v1 projection: environmental only
      if (!first) resp->print(",");
      first = false;
      char entry[96];
      snprintf(entry, sizeof(entry),
               "{\"id\":\"%s\",\"name\":\"%s\"}",
               devices[i].id, devices[i].name);
      resp->print(entry);
    }
    resp->print("]");
    request->send(resp);
  } void handle_api_manifest_(AsyncWebServerRequest *request) const { auto *resp = request->beginResponseStream("application/json"); add_common_headers_(resp); resp->print(GATEWAY_MANIFEST_JSON); request->send(resp); }

  void handle_api_v2_live_(AsyncWebServerRequest *request) const {
    auto *resp = request->beginResponseStream("application/json");
    add_common_headers_(resp);
    resp->printf("{\"timestamp\":%lu", static_cast<unsigned long>(::time(nullptr)));
    resp->print(",\"devices\":{");
    for (int d = 0; d < NUM_DEVICES; d++) {
      if (d > 0) resp->print(",");
      resp->printf("\"%s\":{", devices[d].id);
      for (int m = 0; m < devices[d].metric_count; m++) {
        if (m > 0) resp->print(",");
        resp->printf("\"%s\":", devices[d].metric_defs[m].key);
        if (devices[d].metric_states[m].valid) {
          resp->printf("%.1f", devices[d].metric_states[m].current_value);
        } else {
          resp->print("null");
        }
      }
      resp->printf(",\"last_seen\":%lu", (unsigned long)devices[d].last_seen_epoch);
      resp->print("}");
    }
    resp->print("}}");
    request->send(resp);
  }

  static esp_err_t flush_chunk_buffer_(httpd_req_t *req, char *buf, int *buf_pos) {
    if (buf_pos == nullptr || *buf_pos <= 0) return ESP_OK;
    esp_err_t err = httpd_resp_send_chunk(req, buf, *buf_pos);
    if (err == ESP_OK) *buf_pos = 0;
    return err;
  }

  static esp_err_t append_csv_line_chunk_(httpd_req_t *req, char *buf,
                                          size_t buf_size, int *buf_pos,
                                          const HistEntry &entry) {
    if (buf == nullptr || buf_pos == nullptr) return ESP_ERR_INVALID_ARG;

    // CSV history lines are short ("epoch,%.2f\n" or "epoch,\n"); 96 bytes is
    // deliberate headroom, and exceeding it indicates unexpected input.
    char line[96];
    int len;
    if (std::isnan(entry.value)) {
      len = snprintf(line, sizeof(line), "%u,\n", (unsigned) entry.epoch);
    } else {
      len = snprintf(line, sizeof(line), "%u,%.2f\n",
                     (unsigned) entry.epoch, entry.value);
    }

    if (len <= 0) return ESP_OK;
    if (len >= (int) sizeof(line) || len > (int) buf_size) {
      return ESP_ERR_INVALID_SIZE;
    }

    if (*buf_pos + len > (int) buf_size) {
      esp_err_t err = flush_chunk_buffer_(req, buf, buf_pos);
      if (err != ESP_OK) return err;
    }

    memcpy(buf + *buf_pos, line, len);
    *buf_pos += len;
    return ESP_OK;
  }

  static void finalize_chunked_response_(httpd_req_t *req, const char *context,
                                         esp_err_t prior_err = ESP_OK) {
    if (prior_err != ESP_OK) {
      ESP_LOGW(TAG, "%s stream stopped: %s", context, esp_err_to_name(prior_err));
      const int fd = httpd_req_to_sockfd(req);
      const esp_err_t closed = httpd_sess_trigger_close(req->handle, fd);
      if (closed != ESP_OK) {
        ESP_LOGW(TAG, "%s connection close failed: %s", context, esp_err_to_name(closed));
        shutdown(fd, SHUT_RDWR);
      }
      return;
    }
    const esp_err_t err = httpd_resp_send_chunk(req, nullptr, 0);
    if (err != ESP_OK) {
      ESP_LOGW(TAG, "%s final chunk failed: %s", context, esp_err_to_name(err));
    }
  }

  void handle_api_v2_history_(AsyncWebServerRequest *request, const char *rest) const {
    const char *slash = strchr(rest, '/');
    if (slash == nullptr) {
      request->send(404);
      return;
    }

    size_t id_len = slash - rest;
    const char *metric_key = slash + 1;

    // Look up device by id
    int dev_idx = -1;
    for (int d = 0; d < NUM_DEVICES; d++) {
      if (strlen(devices[d].id) == id_len &&
          strncmp(devices[d].id, rest, id_len) == 0) {
        dev_idx = d;
        break;
      }
    }
    if (dev_idx < 0) {
      request->send(404);
      return;
    }

    int metric_idx = -1;
    for (int m = 0; m < devices[dev_idx].metric_count; m++) {
      if (strcmp(devices[dev_idx].metric_defs[m].key, metric_key) == 0) {
        metric_idx = m;
        break;
      }
    }
    if (metric_idx < 0) {
      request->send(404);
      return;
    }

    if (!devices[dev_idx].metric_defs[metric_idx].history_enabled ||
        devices[dev_idx].metric_states[metric_idx].history == nullptr) {
      request->send(404);
      return;
    }

    uint32_t since_epoch = 0;
    bool ram_only = false;
    if (request->hasArg("hours")) {
      const std::string value = request->arg("hours");
      uint32_t hours = 0;
      for (const char digit : value) {
        if (digit < '0' || digit > '9') {
          request->send(400);
          return;
        }
        hours = hours * 10 + (digit - '0');
        if (hours > 8760) {
          request->send(400);
          return;
        }
      }
      if (hours == 0) {
        request->send(400);
        return;
      }
      const time_t now = ::time(nullptr);
      ram_only = now < static_cast<time_t>(HISTORY_VALID_EPOCH_MIN);
      if (!ram_only) since_epoch = static_cast<uint32_t>(now - hours * 3600);
    }

    if (dev3_delete_reserved_()) {
      send_json_error_(request, 409, "Delete in progress", 30);
      return;
    }

    httpd_req_t *raw_req = static_cast<httpd_req_t *>(*request);
    httpd_resp_set_type(raw_req, "text/plain");
    httpd_resp_set_hdr(raw_req, "Cache-Control", "no-store");

    struct Stream {
      httpd_req_t *request;
      char buffer[512];
      int pos = 0;
      esp_err_t error = ESP_OK;
    } stream{raw_req, {}};
    auto sink = [](void *ctx, const HistEntry &entry) {
      auto &out = *static_cast<Stream *>(ctx);
      out.error = append_csv_line_chunk_(out.request, out.buffer, sizeof(out.buffer), &out.pos, entry);
      return out.error == ESP_OK;
    };
    const int sent = dev_stream_history_(dev_idx, metric_idx, since_epoch, ram_only, sink, &stream);
    esp_err_t err = stream.error;
    if (sent >= 0) err = flush_chunk_buffer_(raw_req, stream.buffer, &stream.pos);
    else if (err == ESP_OK) err = ESP_FAIL;
    finalize_chunked_response_(raw_req, "V2 history", err);
  }

  void handle_api_ingest_(AsyncWebServerRequest *request) const {
    // Auth: REQUIRED - write endpoint, prevents unauthenticated data injection (SEC-01)
    if (!authenticate_management_(request)) return;
    if (request->method() != HTTP_POST) {
      send_json_error_(request, 405, "Method not allowed");
      return;
    }

    char url_buf[AsyncWebServerRequest::URL_BUF_SIZE];
    auto url = request->url_to(url_buf);
    const char *p = url.c_str();
    const char *rest = p + 12;  // "/api/ingest/"
    const char *slash = strchr(rest, '/');
    if (!slash) {
      send_json_error_(request, 400, "Missing metric key");
      return;
    }

    size_t id_len = static_cast<size_t>(slash - rest);
    const char *metric_key = slash + 1;

    if (id_len == 0) {
      send_json_error_(request, 400, "Empty device ID");
      return;
    }
    if (metric_key[0] == '\0') {
      send_json_error_(request, 400, "Empty metric key");
      return;
    }

    int dev_idx = -1;
    for (int d = 0; d < NUM_DEVICES; d++) {
      if (strlen(devices[d].id) == id_len &&
          strncmp(devices[d].id, rest, id_len) == 0) {
        dev_idx = d;
        break;
      }
    }
    if (dev_idx < 0) {
      send_json_error_(request, 404, "Unknown device");
      return;
    }

    int metric_idx = -1;
    for (int m = 0; m < devices[dev_idx].metric_count; m++) {
      if (strcmp(devices[dev_idx].metric_defs[m].key, metric_key) == 0) {
        metric_idx = m;
        break;
      }
    }
    if (metric_idx < 0) {
      send_json_error_(request, 404, "Unknown metric");
      return;
    }

    if (!request->hasParam("val")) {
      send_json_error_(request, 400, "Missing val parameter");
      return;
    }
    std::string val_str = request->getParam("val")->value();
    char *endptr = nullptr;
    float value = strtof(val_str.c_str(), &endptr);
    if (endptr == val_str.c_str() || *endptr != '\0' || !std::isfinite(value)) {
      send_json_error_(request, 400, "Invalid value");
      return;
    }

    devices[dev_idx].add_sample(metric_idx, value);
    devices[dev_idx].mark_seen(::time(nullptr));

    auto *resp = request->beginResponse(200, "application/json", "{\"ok\":true}");
    add_common_headers_(resp);
    request->send(resp);
  }

  void handle_reboot_(AsyncWebServerRequest *request) const {
    if (!authenticate_management_(request)) return;
    auto *resp = request->beginResponseStream("application/json");
    add_common_headers_(resp);
    resp->print("{\"ok\":true,\"message\":\"Reboot scheduled\"}");
    request->send(resp);
    schedule_reboot_();
  }

  bool send_delete_refusal_(AsyncWebServerRequest *request, uint8_t admit) const {
    switch (admit) {
      case DEV3_ADMIT_OK: return false;
      case DEV3_ADMIT_UNKNOWN: send_json_error_(request, 404, "Unknown device"); break;
      case DEV3_ADMIT_LOCKED: send_json_error_(request, 409, "History store busy", 30); break;
      case DEV3_ADMIT_RESERVED: send_json_error_(request, 409, "Delete already in progress"); break;
      case DEV3_ADMIT_IMPORTING: send_json_error_(request, 409, "Import in progress"); break;
      default: send_json_error_(request, 500, "Delete not admitted"); break;
    }
    return true;
  }

  void send_delete_accepted_(AsyncWebServerRequest *request, const char *device_id, int persist_index) const {
    char body[144];
    snprintf(body, sizeof(body), "{\"ok\":true,\"device_id\":\"%s\",\"state\":\"scheduled\",\"message\":\"Delete scheduled\"}",
             device_id);
    auto *resp = request->beginResponse(202, "application/json", std::string(body));
    add_common_headers_(resp);
    request->send(resp);
    schedule_delete_data_(persist_index);
  }

  void handle_delete_data_(AsyncWebServerRequest *request) const {
    if (!authenticate_management_(request)) return;
    if (send_delete_refusal_(request, dev3_delete_admit_(DEV3_DELETE_ALL))) return;
    send_delete_accepted_(request, "*", DEV3_DELETE_ALL);
  }

  void handle_delete_device_history_(AsyncWebServerRequest *request, const char *device_id) const {
    if (!authenticate_management_(request)) return;
    const int persist_index = dev3_persist_index_of_(device_id);
    if (persist_index < 0) {
      send_json_error_(request, 404, "Unknown device");
      return;
    }
    if (send_delete_refusal_(request, dev3_delete_admit_(persist_index))) return;
    send_delete_accepted_(request, PERSIST_DEVICE_IDS[persist_index], persist_index);
  }


  void handle_import_begin_(AsyncWebServerRequest *request, const char *path) const {
    if (!authenticate_management_(request)) return;
    const char *slash = strchr(path, '/');
    const size_t size = slash != nullptr ? (size_t) (slash - path) : strlen(path);
    if (size > DEVICE_ID_MAX_LEN) {
      send_json_error_(request, 404, "Unknown device");
      return;
    }
    char id[DEVICE_ID_MAX_LEN + 1];
    memcpy(id, path, size);
    id[size] = '\0';
    const int p = dev3_persist_index_of_(id);
    if (p < 0) {
      send_json_error_(request, 404, "Unknown device");
      return;
    }
    const int device_index = find_device_index_(PERSIST_DEVICE_IDS[p]);
    const char *key = slash != nullptr ? slash + 1 : "";
    int metric_index = -1;
    if (device_index >= 0) {
      for (int m = 0; m < devices[device_index].metric_count; m++) {
        if (strcmp(key, devices[device_index].metric_defs[m].key) == 0) {
          metric_index = m;
          break;
        }
      }
    }
    const int row = dev3_row_of_metric_(device_index, metric_index);
    if (row < 0 || row >= PERSIST_METRIC_COUNTS[p]) {
      send_json_error_(request, 404, "Unknown metric");
      return;
    }
    switch (dev3_import_admit_(p, metric_index, row)) {
      case DEV3_ADMIT_OK: break;
      case DEV3_ADMIT_CLOCK: send_json_error_(request, 409, "Clock not set"); return;
      case DEV3_ADMIT_RESERVED: send_json_error_(request, 409, "Delete in progress"); return;
      case DEV3_ADMIT_IMPORTING: send_json_error_(request, 409, "Import in progress"); return;
      case DEV3_ADMIT_LOCKED: send_json_error_(request, 409, "History store busy", 30); return;
      default: send_json_error_(request, 404, "Unknown device"); return;
    }
    const Dev3ImportStatus status = dev3_import_get_(nullptr, nullptr);
    char body[160];
    snprintf(body, sizeof(body), "{\"ok\":true,\"device_id\":\"%s\",\"metric\":\"%s\",\"state\":\"open\",\"session\":%u}",
             id, key, (unsigned) status.session);
    auto *resp = request->beginResponse(202, "application/json", std::string(body));
    add_common_headers_(resp);
    request->send(resp);
    schedule_import_();
  }

  void handle_import_data_(AsyncWebServerRequest *request, const char *path) const {
    if (!authenticate_management_(request)) return;
    const char *data = nullptr;
    const uint32_t session = dev3_import_session_of_(path, &data);
    if (data == nullptr) {
      // A malformed session number still has a data component to validate.
      const char *slash = strchr(path, '/');
      data = slash != nullptr ? slash + 1 : "";
    }
    int queued = 0;
    switch (dev3_import_push_(session, data, (uint32_t) now_ms_(), &queued)) {
      case DEV3_PUSH_BAD: send_json_error_(request, 400, "Bad data"); return;
      case DEV3_PUSH_NONE: send_json_error_(request, 409, "No import"); return;
      case DEV3_PUSH_FULL: send_json_error_(request, 409, "Import queue full", 1); return;
      default: break;
    }
    char body[64];
    snprintf(body, sizeof(body), "{\"ok\":true,\"queued\":%d}", queued);
    auto *resp = request->beginResponse(200, "application/json", std::string(body));
    add_common_headers_(resp);
    request->send(resp);
  }

  void handle_import_finish_(AsyncWebServerRequest *request, const char *path) const {
    if (!authenticate_management_(request)) return;
    const char *rest = nullptr;
    const uint32_t session = dev3_import_session_of_(path, &rest);
    if (rest != nullptr || !dev3_import_finish_(session)) {
      send_json_error_(request, 409, "No import");
      return;
    }
    auto *resp = request->beginResponse(202, "application/json", "{\"ok\":true,\"state\":\"finishing\"}");
    add_common_headers_(resp);
    request->send(resp);
  }

  void handle_import_status_(AsyncWebServerRequest *request) const {
    uint32_t queued;
    const Dev3ImportStatus status = dev3_import_get_(nullptr, &queued);
    const char *id = "";
    const char *key = "";
    if (status.persist_index >= 0 && status.persist_index < PERSIST_DEVICE_COUNT) {
      id = PERSIST_DEVICE_IDS[status.persist_index];
      const int device_index = find_device_index_(id);
      if (device_index >= 0 && status.metric_index >= 0 && status.metric_index < devices[device_index].metric_count) {
        key = devices[device_index].metric_defs[status.metric_index].key;
      }
    }
    char body[384];
    snprintf(body, sizeof(body), "{\"state\":\"%s\",\"device\":\"%s\",\"metric\":\"%s\",\"session\":%u,\"queued\":%u,"
             "\"written\":%u,\"kept\":%u,\"invalid\":%u,\"span\":%u,\"full\":%u,\"room\":%u,\"stack_free\":%u}",
             dev3_import_state_name_(status.state), id, key, (unsigned) status.session, (unsigned) queued,
             (unsigned) status.written, (unsigned) status.kept, (unsigned) status.invalid, (unsigned) status.span,
             (unsigned) status.full, (unsigned) status.room, (unsigned) status.stack_free);
    auto *resp = request->beginResponse(200, "application/json", std::string(body));
    resp->addHeader("Cache-Control", "no-store");
    add_common_headers_(resp);
    request->send(resp);
  }

  void handle_device_key_count_(AsyncWebServerRequest *request, const std::string &device_id) const {
    if (!authenticate_management_(request)) return;
    const int p = dev3_persist_index_of_(device_id.c_str());
    if (p < 0) {
      send_json_error_(request, 404, "Unknown device");
      return;
    }
    switch (dev3_count_admit_(p)) {
      case DEV3_COUNT_LOCKED: send_json_error_(request, 409, "History store busy", 30); return;
      case DEV3_COUNT_BUSY: send_json_error_(request, 409, "Count in progress"); return;
      default: break;
    }
    char body[128];
    snprintf(body, sizeof(body), "{\"ok\":true,\"device_id\":\"%s\",\"state\":\"scheduled\"}", PERSIST_DEVICE_IDS[p]);
    auto *resp = request->beginResponse(202, "application/json", std::string(body));
    add_common_headers_(resp);
    request->send(resp);
    schedule_key_count_(p);
  }

  void handle_census_(AsyncWebServerRequest *request) const {
    if (!authenticate_management_(request)) return;
    switch (dev3_census_admit_()) {
      case DEV3_COUNT_LOCKED: send_json_error_(request, 409, "History store busy", 30); return;
      case DEV3_COUNT_BUSY: send_json_error_(request, 409, "Count in progress"); return;
      default: break;
    }
    auto *resp = request->beginResponse(202, "application/json", std::string("{\"ok\":true,\"state\":\"scheduled\"}"));
    add_common_headers_(resp);
    request->send(resp);
    schedule_census_();
  }

  void handle_storage_stats_(AsyncWebServerRequest *request) const {
    if (request->hasParam("keys")) {
      handle_device_key_count_(request, request->getParam("keys")->value());
      return;
    }
    if (request->hasParam("census")) {
      handle_census_(request);
      return;
    }
    uint32_t nvs_size = find_partition_size_bytes_(
        "nvs", ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_NVS);
    uint32_t otadata_size = find_partition_size_bytes_(
        "otadata", ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_OTA);
    uint32_t phy_size = find_partition_size_bytes_(
        "phy_init", ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_PHY);
    uint32_t ota0_size = find_partition_size_bytes_(
        "ota_0", ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_0);
    uint32_t ota1_size = find_partition_size_bytes_(
        "ota_1", ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_1);
    uint32_t history_size = find_partition_size_bytes_(
        HISTORY_PARTITION_LABEL, ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_NVS);
    uint32_t coredump_size = find_partition_size_bytes_(
        "coredump", ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_COREDUMP);

    bool namespace_initialized = false;
    nvs_handle_t handle;
    if (nvs_open_from_partition(HISTORY_PARTITION_LABEL, HISTORY_NAMESPACE, NVS_READONLY, &handle) == ESP_OK) {
      namespace_initialized = true;
      maybe_yield_nvs_scan_(0);
      nvs_close(handle);
    }

    nvs_stats_t nvs_stats{};
    maybe_yield_nvs_scan_(1);
    esp_err_t nvs_stats_err = nvs_get_stats(HISTORY_PARTITION_LABEL, &nvs_stats);
    bool nvs_stats_ok = (nvs_stats_err == ESP_OK);

    httpd_req_t *raw_req = static_cast<httpd_req_t *>(*request);
    httpd_resp_set_type(raw_req, "application/json");
    httpd_resp_set_hdr(raw_req, "Cache-Control", "no-store");

    char num[160];
    char chunk[512];
    int chunk_pos = 0;
    esp_err_t err = ESP_OK;
    auto append = [&](const char *part) {
      if (err != ESP_OK) return;
      const int len = strlen(part);
      if (chunk_pos + len > (int) sizeof(chunk)) err = flush_chunk_buffer_(raw_req, chunk, &chunk_pos);
      if (err != ESP_OK) return;
      memcpy(chunk + chunk_pos, part, len);
      chunk_pos += len;
    };
    append("{\"ok\":true,\"layout\":{");

    snprintf(num, sizeof(num),
             "\"nvs_bytes\":%u,\"otadata_bytes\":%u,\"phy_init_bytes\":%u,",
             (unsigned) nvs_size,
             (unsigned) otadata_size,
             (unsigned) phy_size);
    append(num);

    snprintf(num, sizeof(num),
             "\"ota_0_bytes\":%u,\"ota_1_bytes\":%u,\"history_bytes\":%u,\"coredump_bytes\":%u},",
             (unsigned) ota0_size,
             (unsigned) ota1_size,
             (unsigned) history_size,
             (unsigned) coredump_size);
    append(num);

    append("\"nvs_stats\":{");
    if (nvs_stats_ok) {
      snprintf(num, sizeof(num),
               "\"available\":true,\"used_entries\":%u,\"free_entries\":%u,\"total_entries\":%u,\"namespace_count\":%u},",
               (unsigned) nvs_stats.used_entries,
               (unsigned) nvs_stats.free_entries,
               (unsigned) nvs_stats.total_entries,
               (unsigned) nvs_stats.namespace_count);
    } else {
      snprintf(num, sizeof(num),
               "\"available\":false,\"used_entries\":0,\"free_entries\":0,\"total_entries\":0,\"namespace_count\":0},");
    }
    append(num);

    append("\"history\":{");

    snprintf(num, sizeof(num),
             "\"partition_label\":\"%s\",\"namespace\":\"%s\",",
             HISTORY_PARTITION_LABEL,
             HISTORY_NAMESPACE);
    append(num);

    snprintf(num, sizeof(num),
             "\"partition_size_bytes\":%u,\"namespace_initialized\":%s},",
             (unsigned) history_size, namespace_initialized ? "true" : "false");
    append(num);
    snprintf(num, sizeof(num),
             "\"persist_v3\":{\"window_hours\":%u,\"points_per_window\":%u,",
             (unsigned) (DEV3_WINDOW_SECONDS / 3600), (unsigned) DEV3_POINTS);
    append(num);
    const Dev3DeleteStatus deletion = dev3_delete_get_(nullptr);
    const int p = deletion.persist_index;
    snprintf(num, sizeof(num), "\"delete\":{\"state\":\"%s\",\"device\":\"%s\",\"erased\":%u,\"failed\":%u,\"finished\":%u,\"stack_free\":%u},",
             dev3_delete_state_name_(deletion.state), p >= 0 && p < PERSIST_DEVICE_COUNT ? PERSIST_DEVICE_IDS[p] : "*",
             (unsigned) deletion.erased, (unsigned) deletion.failed, (unsigned) deletion.finished_epoch,
             (unsigned) deletion.stack_free);
    append(num);
    const Dev3KeyCount keys = dev3_keys_get_();
    const int counted = keys.persist_index;
    snprintf(num, sizeof(num), "\"keys\":{\"state\":\"%s\",\"device\":\"%s\",\"d3\":%u,\"ds\":%u,\"dm\":%u,\"m3\":%u,",
             dev3_count_state_name_(keys.state), counted >= 0 && counted < PERSIST_DEVICE_COUNT ? PERSIST_DEVICE_IDS[counted] : "",
             (unsigned) keys.d3, (unsigned) keys.ds, (unsigned) keys.dm, (unsigned) keys.m3);
    append(num);
    snprintf(num, sizeof(num), "\"total\":%u,\"finished\":%u,\"stack_free\":%u},",
             (unsigned) (keys.d3 + keys.ds + keys.dm + keys.m3), (unsigned) keys.finished_epoch, (unsigned) keys.stack_free);
    append(num);
    Dev3CensusRow rows[DEV3_CENSUS_ROWS];
    const Dev3Census census = dev3_census_get_(rows);
    snprintf(num, sizeof(num), "\"census\":{\"state\":\"%s\",\"total\":%u,\"old_meta\":%u,\"old_seg\":%u,\"m3_mig\":%u,",
             dev3_count_state_name_(census.state), (unsigned) census.total, (unsigned) census.old_meta,
             (unsigned) census.old_seg, (unsigned) census.m3_mig);
    append(num);
    snprintf(num, sizeof(num), "\"other\":%u,\"other_ns\":%u,\"foreign_over\":%u,\"finished\":%u,\"stack_free\":%u,\"devices\":[",
             (unsigned) census.other, (unsigned) census.other_ns, (unsigned) census.foreign_over,
             (unsigned) census.finished_epoch, (unsigned) census.stack_free);
    append(num);
    const auto append_census_row = [&](int i, int first) {
      const auto &row = rows[i];
      if (i < PERSIST_DEVICE_COUNT) {
        snprintf(num, sizeof(num), "%s{\"id\":\"%s\"", i == first ? "" : ",", PERSIST_DEVICE_IDS[i]);
      } else {
        snprintf(num, sizeof(num), "%s{\"hash\":\"%08x\"", i == first ? "" : ",", (unsigned) row.hash);
      }
      append(num);
      snprintf(num, sizeof(num), ",\"d3\":%u,\"m3\":%u,\"ds\":%u,\"dm\":%u,\"v3\":\"%s\",\"ring\":\"%s\"}",
               (unsigned) row.d3, (unsigned) row.m3, (unsigned) row.ds, (unsigned) row.dm,
               dev3_owner_name_(row.v3), dev3_owner_name_(row.ring));
      append(num);
    };
    if (census.state == DEV3_CNT_DONE) {
      for (int i = 0; i < PERSIST_DEVICE_COUNT; ++i) append_census_row(i, 0);
    }
    append("],\"foreign\":[");
    if (census.state == DEV3_CNT_DONE) {
      for (int i = PERSIST_DEVICE_COUNT; i < PERSIST_DEVICE_COUNT + census.foreign; ++i) append_census_row(i, PERSIST_DEVICE_COUNT);
    }
    append("]},\"devices\":[");
    for (int i = 0; i < PERSIST_DEVICE_COUNT; i++) {
      const Dev3Status st = dev3_status_get_(i);
      snprintf(num, sizeof(num),
               "%s{\"id\":\"%s\",\"meta_key\":\"%s\",\"result\":\"%s\",\"evicted\":%u,",
               i == 0 ? "" : ",", PERSIST_DEVICE_IDS[i],
               device3_meta_key_(PERSIST_DEVICE_IDS[i]).s,
               dev3_result_name_(st.last_result), (unsigned) st.evicted);
      append(num);
      snprintf(num, sizeof(num),
               "\"oldest\":%u,\"newest\":%u,\"restored\":%u,",
               (unsigned) (st.has_meta ? st.oldest_window * DEV3_WINDOW_SECONDS : 0),
               (unsigned) (st.has_meta ? st.newest_window * DEV3_WINDOW_SECONDS : 0), (unsigned) st.restored);
      append(num);
      snprintf(num, sizeof(num),
               "\"writes_ok\":%u,\"writes_skipped\":%u,\"writes_failed\":%u,\"rejected\":%u,\"span\":%u,\"last_ms\":%u}",
               (unsigned) st.writes_ok, (unsigned) st.writes_skipped, (unsigned) st.writes_failed,
               (unsigned) st.rejected, (unsigned) st.span, (unsigned) st.last_ms);
      append(num);
    }
    append("]}}");
    if (err == ESP_OK) err = flush_chunk_buffer_(raw_req, chunk, &chunk_pos);
    finalize_chunked_response_(raw_req, "Storage stats", err);
  }

  void handle_status_(AsyncWebServerRequest *request) const {
    // Auth: NOT REQUIRED - public health check; sensitive fields moved to /api/status/full
    const char *role = "satellite";
#if AGGREGATOR_ENABLED
    role = "aggregator";
#endif

    std::string body;
    body.reserve(128);
    body += R"({"ok":true,"role":")";
    body += role;
    body += R"(","id":")";
    body += App.get_name().c_str();
    body += R"("})";

    auto *resp = request->beginResponse(200, "application/json", body);
    resp->addHeader("Cache-Control", "no-store");
    add_common_headers_(resp);
    request->send(resp);
  }

  void handle_status_full_(AsyncWebServerRequest *request) const {
    // Auth: REQUIRED - full status with heap, version, uptime, telemetry (SEC-04)
    if (!authenticate_management_(request)) return;

    const char *role = "satellite";
#if AGGREGATOR_ENABLED
    role = "aggregator";
#endif

    uint32_t uptime_s = (uint32_t) (esp_timer_get_time() / 1000000LL);
    uint32_t free_heap_internal = esp_get_free_internal_heap_size();
    uint32_t free_heap_total = esp_get_free_heap_size();
    uint32_t min_heap_bytes = esp_get_minimum_free_heap_size();
    UBaseType_t httpd_wm = uxTaskGetStackHighWaterMark(nullptr);
    uint32_t httpd_wm_bytes = (uint32_t) (httpd_wm * sizeof(StackType_t));

    std::string json;
    json.reserve(1024);
    char num[96];

    json += R"({"ok":true,"role":")";
    json += role;
    json += R"(","id":")";
    json += App.get_name().c_str();
    json += R"(","version":")";
    json += firmware_version_;
    json += R"(",)";

    snprintf(num, sizeof(num), R"("uptime_seconds":%u,"sensor_count":%d,)",
             (unsigned) uptime_s, NUM_DEVICES);
    json += num;

    json += R"("sensors":[)";
    for (int i = 0; i < NUM_DEVICES; i++) {
      if (i > 0) json += ",";
      json += R"({"id":")";
      json += devices[i].id;
      json += R"(","name":")";
      json += devices[i].name;
      const char *cat = "unknown";
      if (devices[i].category_id == 0) cat = "environmental";
      else if (devices[i].category_id == 1) cat = "system";
      else if (devices[i].category_id == 2) cat = "network";
      json += R"(","category":")";
      json += cat;
      snprintf(num, sizeof(num), R"(","last_seen":%u)",
               (unsigned) devices[i].last_seen_epoch);
      json += num;
      if (devices[i].category_id == 0) {
        snprintf(num, sizeof(num), R"(,"temp_valid":%s,"hum_valid":%s)",
                 devices[i].temp_valid ? "true" : "false",
                 devices[i].hum_valid ? "true" : "false");
        json += num;
      }
      json += "}";
    }
    json += "],";

    snprintf(num, sizeof(num), R"("ram_history_points_per_series":%d,)",
             HISTORY_POINTS_PER_SERIES);
    json += num;
    snprintf(num, sizeof(num), R"("free_heap":%u,)", (unsigned) free_heap_internal);
    json += num;
    snprintf(num, sizeof(num), R"("free_heap_internal":%u,)", (unsigned) free_heap_internal);
    json += num;
    snprintf(num, sizeof(num), R"("free_heap_total":%u,)", (unsigned) free_heap_total);
    json += num;
    snprintf(num, sizeof(num), R"("min_free_heap":%u,)", (unsigned) min_heap_bytes);
    json += num;
    snprintf(num, sizeof(num), R"("httpd_stack_watermark_bytes":%u,)", (unsigned) httpd_wm_bytes);
    json += num;
    snprintf(num, sizeof(num), R"("ping_stack_watermark_bytes":%u})",
             (unsigned) g_ping_stack_watermark_bytes);
    json += num;

    auto *resp = request->beginResponse(200, "application/json", json);
    resp->addHeader("Cache-Control", "no-store");
    add_common_headers_(resp);
    request->send(resp);
  }

  void handle_history_(AsyncWebServerRequest *request, const char *rest) const {
    // Public history endpoint used by the embedded dashboard and by scripts/history_backup.py export.
    // v7.7.2.2: it streams through dev_stream_history_(), as /api/v2/history does: the v3 windows, what the migration
    // has not converted yet, then RAM. The CSV lines and the chunked transfer are those of v7.7.1.1 (BUG-082).

    const char *slash = strchr(rest, '/');
    if (slash == nullptr) {
      request->send(404);
      return;
    }

    size_t id_len = slash - rest;
    const char *type = slash + 1;

    int sensor_idx = -1;
    for (int i = 0; i < NUM_DEVICES; i++) {
      if (strlen(devices[i].id) == id_len &&
          strncmp(devices[i].id, rest, id_len) == 0) {
        sensor_idx = i;
        break;
      }
    }
    if (sensor_idx < 0) {
      request->send(404);
      return;
    }

    if (devices[sensor_idx].category_id != 0) {
      request->send(404);
      return;
    }

    int metric_idx = -1;
    if (strcmp(type, "temp") == 0) {
      metric_idx = 0;
    } else if (strcmp(type, "hum") == 0) {
      metric_idx = 1;
    }
    if (metric_idx < 0 || metric_idx >= devices[sensor_idx].metric_count ||
        devices[sensor_idx].metric_states[metric_idx].history == nullptr) {
      request->send(404);
      return;
    }

    if (dev3_delete_reserved_()) {
      send_json_error_(request, 409, "Delete in progress", 30);
      return;
    }

    httpd_req_t *raw_req = static_cast<httpd_req_t *>(*request);
    httpd_resp_set_type(raw_req, "text/plain");
    httpd_resp_set_hdr(raw_req, "Cache-Control", "no-store");

    struct Stream {
      httpd_req_t *request;
      char buffer[512];
      int pos = 0;
      esp_err_t error = ESP_OK;
    } stream{raw_req, {}};
    auto sink = [](void *ctx, const HistEntry &entry) {
      auto &out = *static_cast<Stream *>(ctx);
      out.error = append_csv_line_chunk_(out.request, out.buffer, sizeof(out.buffer), &out.pos, entry);
      return out.error == ESP_OK;
    };
    const int sent = dev_stream_history_(sensor_idx, metric_idx, 0, false, sink, &stream);
    esp_err_t err = stream.error;
    if (sent >= 0) err = flush_chunk_buffer_(raw_req, stream.buffer, &stream.pos);
    else if (err == ESP_OK) err = ESP_FAIL;
    finalize_chunked_response_(raw_req, "History stream", err);
  }

#if AGGREGATOR_ENABLED
  // ── Aggregator API endpoints (v7.5.5.2) ──────────────────────────
  //
  // GET /api/aggregator/gateways — satellite list with cached status
  // GET /api/aggregator/live     — unified live values from all satellites
  // GET /api/aggregator/proxy/{gw_id}/history/{device}/{metric} — on-demand proxy
  //
  // All endpoints read from satellite_caches[] under AGG_LOCK()/AGG_UNLOCK().
  // The proxy endpoint fetches from the satellite on-demand using fetch_to_buffer()
  // into s_proxy_tmp (separate from s_fetch_tmp used by the polling task).
  // ─────────────────────────────────────────────────────────────────

  void handle_aggregator_gateways_(AsyncWebServerRequest *request) const {
    // Auth: REQUIRED - topology disclosure prevention (SEC-03)
    if (!authenticate_management_(request)) return;
    if (xSemaphoreTake(s_cache_mutex, pdMS_TO_TICKS(100)) != pdTRUE) {
      request->send(503);
      return;
    }
    // LESSON-OPS-056: pre-reserve string to avoid reallocation
    // Manifest JSON can be up to AGG_MANIFEST_BUF_SIZE bytes per satellite.
    std::string out;
    size_t reserve_size = 32;
    for (int ri = 0; ri < runtime_satellite_count; ri++) {
      reserve_size += 512 + satellite_caches[ri].manifest_len;
    }
    out.reserve(reserve_size);
    out += "{\"gateways\":[";
    for (int i = 0; i < runtime_satellite_count; i++) {
      if (i > 0) out += ",";
      const SatelliteCache& sat = satellite_caches[i];
      char tmp[128];
      char hostname[64] = "";
      char ip[48] = "";
      const char* gw_obj = strstr(sat.manifest_json, "\"gateway\"");
      if (gw_obj) {
        const char* gw_end = strchr(gw_obj + 9, '}');
        if (!gw_end) gw_end = sat.manifest_json + sat.manifest_len;

        const char* id_key = strstr(gw_obj, "\"id\"");
        if (id_key && id_key < gw_end) {
          const char* p = id_key + 4;
          while (p < gw_end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) ++p;
          if (p < gw_end && *p == ':') {
            ++p;
            while (p < gw_end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) ++p;
            if (p < gw_end && *p == '"') {
              const char* id_val = p + 1;
              const char* id_end = strchr(id_val, '"');
              if (id_end && id_end <= gw_end &&
                  (id_end - id_val) < static_cast<ptrdiff_t>(sizeof(hostname))) {
                memcpy(hostname, id_val, static_cast<size_t>(id_end - id_val));
                hostname[id_end - id_val] = '\0';
              }
            }
          }
        }
      }
      if (strncmp(sat.base_url, "http://", 7) == 0) {
        const char* host_start = sat.base_url + 7;
        const char* host_end = strpbrk(host_start, ":/");
        size_t ip_len = host_end ? static_cast<size_t>(host_end - host_start) : strlen(host_start);
        if (ip_len < sizeof(ip)) {
          memcpy(ip, host_start, ip_len);
          ip[ip_len] = '\0';
        }
      }
      out += "{\"id\":\"";   out += sat.id;
      out += "\",\"name\":\""; out += sat.name;
      out += "\",\"hostname\":\""; out += json_escape_(hostname);
      out += "\",\"ip\":\""; out += json_escape_(ip);
      out += "\",\"reachable\":";
      out += sat.reachable ? "true" : "false";
      snprintf(tmp, sizeof(tmp), ",\"last_seen\":%u,\"consecutive_failures\":%u",
               (unsigned)sat.last_seen_epoch, (unsigned)sat.consecutive_failures);
      out += tmp;
      out += ",\"manifest_cached\":";
      out += (sat.manifest_len > 0) ? "true" : "false";
      out += ",\"live_cached\":";
      out += (sat.live_len > 0) ? "true" : "false";
      // Extract firmware_version from cached status_json using strstr (no JSON lib)
      const char* ver_ptr = strstr(sat.status_json, "\"version\":\"");
      if (ver_ptr) {
        ver_ptr += 11;  // skip past "\"version\":\""
        const char* ver_end = strchr(ver_ptr, '"');
        if (ver_end && (ver_end - ver_ptr) < 32) {
          out += ",\"firmware_version\":\"";
          out.append(ver_ptr, (size_t)(ver_end - ver_ptr));
          out += "\"";
        }
      }
      // Extract sensor_count from cached status_json
      const char* sc_ptr = strstr(sat.status_json, "\"sensor_count\":");
      if (sc_ptr) {
        sc_ptr += 15;  // skip past "\"sensor_count\":"
        char* sc_end = nullptr;
        long sc_val = strtol(sc_ptr, &sc_end, 10);
        if (sc_end != sc_ptr && sc_val >= 0 && sc_val <= 1000) {
          snprintf(tmp, sizeof(tmp), ",\"sensor_count\":%ld", sc_val);
          out += tmp;
        }
      }
      // Extract free_heap from cached status_json
      const char* fh_ptr = strstr(sat.status_json, "\"free_heap\":");
      if (fh_ptr) {
        fh_ptr += 12;  // skip past "\"free_heap\":"
        snprintf(tmp, sizeof(tmp), ",\"free_heap\":%lu",
                 (unsigned long)strtoul(fh_ptr, nullptr, 10));
        out += tmp;
      }
      // Include base_url for settings panel display.
      // JSON-escape backslash and double-quote. Control chars (0x00-0x1F) are not escaped
      // because base_url is validated at config load time to start with "http://" and is
      // a plain ASCII URL — control characters cannot appear in valid HTTP URLs.
      out += ",\"base_url\":\"";
      for (const char* bp = sat.base_url; *bp != '\0'; ++bp) {
        if (*bp == '\\') { out += "\\\\"; }
        else if (*bp == '"') { out += "\\\""; }
        else { out += *bp; }
      }
      out += "\"";
      // Include cached manifest JSON for per-gateway device rendering.
      // BUG-074: detect truncated manifests — if manifest_len >= AGG_MANIFEST_BUF_SIZE - 1,
      // the JSON was likely cut off by fetch_to_buffer() and is not valid JSON.
      if (sat.manifest_len > 0) {
        if (sat.manifest_len >= AGG_MANIFEST_BUF_SIZE - 1) {
          ESP_LOGW(TAG_AGG, "Satellite %s manifest truncated (%u bytes >= %u limit), omitting",
                   sat.id, (unsigned)sat.manifest_len, (unsigned)AGG_MANIFEST_BUF_SIZE);
          out += ",\"manifest\":null";
        } else {
          out += ",\"manifest\":";
          out.append(sat.manifest_json, sat.manifest_len);
        }
      }
      out += "}";
    }
    out += "]}";
    xSemaphoreGive(s_cache_mutex);
    auto *resp = request->beginResponse(200, "application/json", out);
    add_common_headers_(resp);
    request->send(resp);
  }

  void handle_aggregator_live_(AsyncWebServerRequest *request) const {
    // Auth: REQUIRED - aggregator live sensor data protection (SEC-03)
    if (!authenticate_management_(request)) return;
    if (xSemaphoreTake(s_cache_mutex, pdMS_TO_TICKS(100)) != pdTRUE) {
      request->send(503);
      return;
    }
    // LESSON-OPS-056: pre-reserve string (runtime_satellite_count * live_json max ~2048)
    std::string out;
    out.reserve(runtime_satellite_count * 2304 + 64);
    char tmp[64];
    snprintf(tmp, sizeof(tmp), "{\"timestamp\":%u,\"gateways\":{",
             (unsigned)::time(nullptr));
    out += tmp;
    for (int i = 0; i < runtime_satellite_count; i++) {
      if (i > 0) out += ",";
      const SatelliteCache& sat = satellite_caches[i];
      out += "\""; out += sat.id; out += "\":{";
      out += "\"reachable\":";
      out += sat.reachable ? "true" : "false";
      out += ",\"live\":";
      if (sat.live_len > 0) {
        out.append(sat.live_json, sat.live_len);
      } else {
        out += "null";
      }
      out += "}";
    }
    out += "}}";
    xSemaphoreGive(s_cache_mutex);
    auto *resp = request->beginResponse(200, "application/json", out);
    add_common_headers_(resp);
    request->send(resp);
  }

  void handle_aggregator_proxy_(AsyncWebServerRequest *request,
                                const char *rest) const {
    // Auth: REQUIRED - proxy history data protection (SEC-03)
    if (!authenticate_management_(request)) return;
    // rest = "{gw_id}/history/{device}/{metric}"
    // Extract gw_id (up to first '/')
    const char* slash1 = strchr(rest, '/');
    if (!slash1) { request->send(404); return; }
    char gw_id[64];
    size_t gw_id_len = (size_t)(slash1 - rest);
    if (gw_id_len == 0 || gw_id_len >= sizeof(gw_id)) {
      request->send(404);
      return;
    }
    memcpy(gw_id, rest, gw_id_len);
    gw_id[gw_id_len] = '\0';

    // Verify sub-path starts with "history/"
    const char* after_gw = slash1 + 1;
    if (strncmp(after_gw, "history/", 8) != 0) { request->send(404); return; }
    const char* device_start = after_gw + 8;
    const char* slash2 = strchr(device_start, '/');
    if (!slash2) { request->send(404); return; }
    char device[64];
    size_t device_len = (size_t)(slash2 - device_start);
    if (device_len == 0 || device_len >= sizeof(device)) {
      request->send(404);
      return;
    }
    memcpy(device, device_start, device_len);
    device[device_len] = '\0';

    const char* metric = slash2 + 1;
    if (*metric == '\0') { request->send(404); return; }

    // Find the satellite by gw_id — take mutex briefly to read base_url
    char base_url[128];
    bool found = false;
    if (xSemaphoreTake(s_cache_mutex, pdMS_TO_TICKS(100)) != pdTRUE) {
      request->send(503);
      return;
    }
    bool url_too_long = false;
    for (int i = 0; i < runtime_satellite_count; i++) {
      if (strcmp(satellite_caches[i].id, gw_id) == 0) {
        size_t blen = strlen(satellite_caches[i].base_url);
        if (blen < sizeof(base_url)) {
          memcpy(base_url, satellite_caches[i].base_url, blen + 1);
          found = true;
        } else {
          url_too_long = true;
        }
        break;
      }
    }
    xSemaphoreGive(s_cache_mutex);

    if (url_too_long) { request->send(500); return; }
    if (!found) { request->send(404); return; }

    // Build satellite URL and fetch on-demand into s_proxy_tmp.
    // Use /api/v2/history/ which handles all device categories (env, ping, RSSI, etc.)
    char url[256];
    int url_fmt_len = snprintf(url, sizeof(url), "%s/api/v2/history/%s/%s?hours=24", base_url, device, metric);
    if (url_fmt_len < 0 || static_cast<size_t>(url_fmt_len) >= sizeof(url)) {
      request->send(414);
      return;
    }

    // s_proxy_tmp is only used in web handler context (single-threaded ESPHome loop)
    // The polling task never touches s_proxy_tmp — no mutex needed here.
    s_proxy_len = 0;
    int satellite_http_status = 0;
    static_assert(sizeof(s_proxy_tmp) <= 65535,
                  "s_proxy_tmp size must fit into uint16_t for fetch_to_buffer");
    const char *proxy_basic_auth =
        (s_status_basic_auth_b64[0] != '\0') ? s_status_basic_auth_b64 : nullptr;
    if (!fetch_to_buffer(url, s_proxy_tmp,
                         static_cast<uint16_t>(sizeof(s_proxy_tmp)),
                         &s_proxy_len,
                         15,
                         &satellite_http_status,
                         proxy_basic_auth)) {
      ESP_LOGW(TAG, "Proxy fetch failed for %s (HTTP %d)", url, satellite_http_status);
      std::string err_body = std::string("{\"error\":\"upstream_fetch_failed\",\"url\":\"") +
                             json_escape_(url) + "\",\"http_status\":" +
                             std::to_string(satellite_http_status) + "}";
      auto *resp = request->beginResponse(502, "application/json", err_body);
      add_common_headers_(resp);
      request->send(resp);
      return;
    }

    // Satellite returned 200 but has no history data.
    if (s_proxy_len == 0) {
      auto *resp = request->beginResponse(200, "text/plain", "");
      add_common_headers_(resp);
      request->send(resp);
      return;
    }

    // Detect truncation: if the buffer is completely full, the upstream response was
    // likely larger than 32KB and was silently cut off by fetch_to_buffer().
    // Return 502 rather than serving corrupted/incomplete data to the dashboard.
    if (s_proxy_len >= sizeof(s_proxy_tmp) - 1) {
      auto *resp = request->beginResponse(
          502, "application/json",
          "{\"error\":\"upstream_response_too_large\",\"max_bytes\":32768}");
      add_common_headers_(resp);
      request->send(resp);
      return;
    }

    // LESSON-OPS-056: zero-copy from static buffer — NEVER beginResponseStream
    auto *resp = request->beginResponse(
        200, "text/plain",
        reinterpret_cast<const uint8_t*>(s_proxy_tmp), s_proxy_len);
    add_common_headers_(resp);
    request->send(resp);
  }

  // POST /api/aggregator/add-satellite (v7.6.0.1)
  void handle_add_satellite_(AsyncWebServerRequest *request) const {
    // Auth: REQUIRED - topology-modifying write endpoint (SEC-02)
    if (!authenticate_management_(request)) return;
    if (request->method() != HTTP_POST) {
      send_json_error_(request, 405, "Method not allowed");
      return;
    }

    // 1. Parse query params
    if (!request->hasParam("url")) {
      send_json_error_(request, 400, "Missing url parameter");
      return;
    }
    std::string url_param = request->getParam("url")->value();
    const char* url_str = url_param.c_str();

    // 2. Validate URL format
    if (strncmp(url_str, "http://", 7) != 0) {
      send_json_error_(request, 400, "URL must start with http://");
      return;
    }

    // Validate URL length fits the destination buffer (url_buf[128])
    if (strlen(url_str) >= 128) {
      send_json_error_(request, 400, "URL too long (max 127 characters)");
      return;
    }

    // Per-URL probe cooldown: repeated failures for the same URL must wait 60s.
    uint32_t now = (uint32_t)::time(nullptr);
    for (int i = 0; i < MAX_PROBE_COOLDOWN; i++) {
      if (s_last_probe_fail_url[i][0] == '\0') continue;
      if (strcmp(s_last_probe_fail_url[i], url_str) != 0) continue;
      uint32_t elapsed = now - s_last_probe_fail_epoch[i];
      if (elapsed < 60) {
        send_json_error_(request, 429,
                         "Too many requests for this URL",
                         static_cast<uint32_t>(60 - elapsed));
        return;
      }
    }

    // 3. Probe the candidate
    char probe_id[32] = {0};
    char probe_name[64] = {0};
    if (!probe_satellite_manifest_(url_str, probe_id, sizeof(probe_id),
                                    probe_name, sizeof(probe_name))) {
      int slot = -1;
      int empty_slot = -1;
      int oldest_slot = -1;
      uint32_t oldest_epoch = 0xFFFFFFFFu;
      for (int i = 0; i < MAX_PROBE_COOLDOWN; i++) {
        if (s_last_probe_fail_url[i][0] != '\0' &&
            strcmp(s_last_probe_fail_url[i], url_str) == 0) {
          slot = i;
          break;
        }
        if (s_last_probe_fail_url[i][0] == '\0') {
          if (empty_slot < 0) empty_slot = i;
          continue;
        }
        if (s_last_probe_fail_epoch[i] < oldest_epoch) {
          oldest_epoch = s_last_probe_fail_epoch[i];
          oldest_slot = i;
        }
      }
      if (slot < 0) {
        slot = (empty_slot >= 0) ? empty_slot : oldest_slot;
      }
      if (slot >= 0) {
        s_last_probe_fail_epoch[slot] = now;
        strncpy(s_last_probe_fail_url[slot], url_str, sizeof(s_last_probe_fail_url[slot]) - 1);
        s_last_probe_fail_url[slot][sizeof(s_last_probe_fail_url[slot]) - 1] = '\0';
      }
      send_json_error_(request, 400, "Satellite unreachable or invalid manifest");
      return;
    }

    // 4. Determine name: request param > manifest > derived from URL host[:port]
    char final_name[64];
    if (request->hasParam("name") && request->getParam("name")->value().length() > 0) {
      strncpy(final_name, request->getParam("name")->value().c_str(), sizeof(final_name) - 1);
      final_name[sizeof(final_name) - 1] = '\0';
    } else if (probe_name[0] != '\0') {
      strncpy(final_name, probe_name, sizeof(final_name) - 1);
      final_name[sizeof(final_name) - 1] = '\0';
    } else {
      // URL-derived fallback: extract host[:port] from "http://host[:port][/path][?query][#fragment]"
      constexpr size_t kHttpPrefixLen = sizeof("http://") - 1;
      const char* host_start = url_str + kHttpPrefixLen;  // URL format validated above
      const char* host_end = host_start + strlen(host_start);
      const char* slash = strchr(host_start, '/');
      const char* qmark = strchr(host_start, '?');
      const char* hash  = strchr(host_start, '#');
      if (slash && slash < host_end) host_end = slash;
      if (qmark && qmark < host_end) host_end = qmark;
      if (hash  && hash  < host_end) host_end = hash;
      size_t host_len = (size_t)(host_end - host_start);
      if (host_len == 0) {
        strncpy(final_name, "Satellite", sizeof(final_name) - 1);
        final_name[sizeof(final_name) - 1] = '\0';
      } else {
        if (host_len >= sizeof(final_name)) host_len = sizeof(final_name) - 1;
        memcpy(final_name, host_start, host_len);
        final_name[host_len] = '\0';
      }
    }

    // 5. Parse poll interval
    int poll_s = 30;
    if (request->hasParam("poll")) {
      long p = strtol(request->getParam("poll")->value().c_str(), nullptr, 10);
      if (p >= 10 && p <= 3600) poll_s = (int)p;
    }

    // 6. Add under mutex
    int new_idx = -1;
    if (AGG_LOCK() == pdTRUE) {
      // Re-validate capacity and duplicate under lock (TOCTOU protection)
      if (runtime_satellite_count >= MAX_SATELLITES) {
        AGG_UNLOCK();
        send_json_error_(request, 409, "Satellite list full");
        return;
      }
      for (int i = 0; i < runtime_satellite_count; i++) {
        if (strcmp(satellite_caches[i].base_url, url_str) == 0) {
          AGG_UNLOCK();
          send_json_error_(request, 409, "URL already configured");
          return;
        }
      }
      // Safe to proceed
      new_idx = runtime_satellite_count;
      satellite_caches[new_idx].set_identity(probe_id, final_name, url_str, poll_s);
      satellite_caches[new_idx].clear_cache();
      runtime_satellite_count++;
      satellite_config_generation++;  // Config changed — invalidate in-flight poll operations
      AGG_UNLOCK();
    } else {
      send_json_error_(request, 503, "Mutex timeout");
      return;
    }

    // 7. Persist to NVS (outside mutex — NVS operations can be slow)
    if (!save_single_satellite_to_nvs_(new_idx)) {
      ESP_LOGE(TAG_AGG, "Failed to persist satellite[%d] to NVS — rolling back", new_idx);
      // Roll back the runtime state: clear the slot and decrement count
      if (AGG_LOCK() == pdTRUE) {
        satellite_caches[new_idx].clear_cache();
        satellite_caches[new_idx].set_identity("", "", "", 30);
        runtime_satellite_count--;
        satellite_config_generation++;  // Config changed — invalidate in-flight poll operations
        AGG_UNLOCK();
      }
      send_json_error_(request, 500, "Failed to persist satellite to NVS");
      return;
    }

    ESP_LOGI(TAG_AGG, "Added satellite[%d]: id=%s name=%s url=%s poll=%ds",
             new_idx, probe_id, final_name, url_str, poll_s);

    // 8. Success response
    // Buffer sized for worst-case: framing(50) + id(31) + name(63) + url(127) + poll(4) + margin
    char body[512];
    snprintf(body, sizeof(body),
             "{\"ok\":true,\"satellite\":{\"id\":\"%s\",\"name\":\"%s\",\"url\":\"%s\",\"poll\":%d}}",
             satellite_caches[new_idx].id,
             satellite_caches[new_idx].name,
             satellite_caches[new_idx].base_url,
             poll_s);
    auto *resp = request->beginResponse(200, "application/json", body);
    add_common_headers_(resp);
    request->send(resp);
  }

  void handle_delete_satellite_(AsyncWebServerRequest *request) {
    if (request->method() != HTTP_DELETE) {
      send_json_error_(request, 405, "Method not allowed");
      return;
    }

    if (!authenticate_management_(request)) return;

    char url_buf[AsyncWebServerRequest::URL_BUF_SIZE];
    auto url = request->url_to(url_buf);
    const char* p = url.c_str();
    const char* id_start = p + AGGREGATOR_SATELLITE_ROUTE_PREFIX_LEN;
    if (*id_start == '\0') {
      send_json_error_(request, 400, "Missing satellite ID");
      return;
    }

    int del_idx = -1;
    if (AGG_LOCK() == pdTRUE) {
      for (int i = 0; i < runtime_satellite_count; i++) {
        if (strcmp(satellite_caches[i].id, id_start) == 0) {
          del_idx = i;
          break;
        }
      }

      if (del_idx < 0) {
        AGG_UNLOCK();
        send_json_error_(request, 404, "Unknown satellite ID");
        return;
      }

      ESP_LOGI(TAG_AGG, "Deleting satellite[%d]: id=%s", del_idx, satellite_caches[del_idx].id);

      for (int j = del_idx; j < runtime_satellite_count - 1; j++) {
        satellite_caches[j].set_identity(
            satellite_caches[j + 1].id,
            satellite_caches[j + 1].name,
            satellite_caches[j + 1].base_url,
            satellite_caches[j + 1].poll_interval_seconds);
        memcpy(satellite_caches[j].manifest_json, satellite_caches[j + 1].manifest_json,
               satellite_caches[j + 1].manifest_len + 1);
        satellite_caches[j].manifest_len = satellite_caches[j + 1].manifest_len;
        memcpy(satellite_caches[j].live_json, satellite_caches[j + 1].live_json,
               satellite_caches[j + 1].live_len + 1);
        satellite_caches[j].live_len = satellite_caches[j + 1].live_len;
        memcpy(satellite_caches[j].status_json, satellite_caches[j + 1].status_json,
               satellite_caches[j + 1].status_len + 1);
        satellite_caches[j].status_len = satellite_caches[j + 1].status_len;
        satellite_caches[j].last_manifest_fetch = satellite_caches[j + 1].last_manifest_fetch;
        satellite_caches[j].last_live_fetch = satellite_caches[j + 1].last_live_fetch;
        satellite_caches[j].last_status_fetch = satellite_caches[j + 1].last_status_fetch;
        satellite_caches[j].reachable = satellite_caches[j + 1].reachable;
        satellite_caches[j].last_seen_epoch = satellite_caches[j + 1].last_seen_epoch;
        satellite_caches[j].consecutive_failures = satellite_caches[j + 1].consecutive_failures;
      }

      int last = runtime_satellite_count - 1;
      satellite_caches[last].id_buf[0] = '\0';
      satellite_caches[last].name_buf[0] = '\0';
      satellite_caches[last].url_buf[0] = '\0';
      satellite_caches[last].id = satellite_caches[last].id_buf;
      satellite_caches[last].name = satellite_caches[last].name_buf;
      satellite_caches[last].base_url = satellite_caches[last].url_buf;
      satellite_caches[last].poll_interval_seconds = 0;
      satellite_caches[last].clear_cache();

      runtime_satellite_count--;
      satellite_config_generation++;  // Config changed — invalidate in-flight poll operations
      AGG_UNLOCK();
    } else {
      send_json_error_(request, 503, "Mutex timeout");
      return;
    }

    auto *resp = request->beginResponse(200, "application/json", "{\"ok\":true}");
    add_common_headers_(resp);
    request->send(resp);

    schedule_save_satellites_nvs_();
  }

  // POST /api/aggregator/test-satellite (v7.6.0.3)
  // Probe a candidate URL without adding it — no side effects, no NVS writes.
  void handle_test_satellite_(AsyncWebServerRequest *request) const {
    if (request->method() != HTTP_POST) {
      send_json_error_(request, 405, "Method not allowed");
      return;
    }
    if (!authenticate_management_(request)) return;

    if (!request->hasParam("url")) {
      send_json_error_(request, 400, "Missing url parameter");
      return;
    }
    std::string url_param(request->getParam("url")->value().c_str());
    const char* url_str = url_param.c_str();

    if (strncmp(url_str, "http://", 7) != 0) {
      send_json_error_(request, 400, "URL must start with http://");
      return;
    }
    if (strlen(url_str) > 200) {  // 200 + strlen(\"/api/manifest\") < sizeof(url_buf) in probe
      send_json_error_(request, 400, "URL too long");
      return;
    }

    // Probe — no side effects
    char probe_id[32] = {0};
    char probe_name[64] = {0};
    if (!probe_satellite_manifest_(url_str, probe_id, sizeof(probe_id),
                                    probe_name, sizeof(probe_name))) {
      send_json_error_(request, 400, "Satellite unreachable or invalid manifest");
      return;
    }

    // s_proxy_tmp still contains the manifest — extract additional fields
    /*
     * s_proxy_tmp is safe to read here without a mutex — ESP-IDF's httpd task
     * processes requests sequentially (single-threaded). The buffer was populated
     * by probe_satellite_manifest_() above and will not be modified until the
     * next request is dispatched.
     */
    char hw_str[32] = "unknown";
    const char* manifest_end = s_proxy_tmp + strlen(s_proxy_tmp);
    const char* hw_key = strstr(s_proxy_tmp, "\"hardware\"");
    if (hw_key) {
      const char* p = hw_key + 10;  // skip past "hardware"
      while (p < manifest_end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) ++p;
      if (p < manifest_end && *p == ':') {
        ++p;
        while (p < manifest_end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) ++p;
        if (p < manifest_end && *p == '"') {
          const char* hw_val = p + 1;
          const char* hw_end = strchr(hw_val, '"');
          if (hw_end) {
            size_t len = (size_t)(hw_end - hw_val);
            if (len >= sizeof(hw_str)) len = sizeof(hw_str) - 1;
            memcpy(hw_str, hw_val, len);
            hw_str[len] = '\0';
          }
        }
      }
    }

    // --- sensor_count (whitespace-tolerant) ---
    int sensor_count = 0;
    const char *sc_key = strstr(s_proxy_tmp, "\"sensor_count\"");
    if (sc_key) {
      sc_key += 14;  // skip past "sensor_count"
      while (*sc_key == ' ' || *sc_key == '\t' || *sc_key == '\n' || *sc_key == '\r') sc_key++;
      if (*sc_key == ':') {
        sc_key++;
        while (*sc_key == ' ' || *sc_key == '\t' || *sc_key == '\n' || *sc_key == '\r') sc_key++;
        sensor_count = (int)strtol(sc_key, nullptr, 10);
      }
    }

    // Build response — no mutation, no NVS
    /*
     * NOTE: probe_id, probe_name, and hw_str are not JSON-escaped.
     * Satellite names follow the project naming convention (alphanumeric +
     * hyphens only), so special characters are not expected. If the naming
     * convention changes, add json_escape() here.
     */
    char body[256];
    int body_len = snprintf(body, sizeof(body),
                            "{\"ok\":true,\"gateway\":{\"id\":\"%s\",\"name\":\"%s\","
                            "\"hardware\":\"%s\",\"sensor_count\":%d}}",
                            probe_id, probe_name, hw_str, sensor_count);
    if (body_len < 0 || static_cast<size_t>(body_len) >= sizeof(body)) {
      send_json_error_(request, 500, "Response too large");
      return;
    }

    auto *resp = request->beginResponse(200, "application/json", body);
    add_common_headers_(resp);
    request->send(resp);
  }

  // POST /api/system/reset-satellites — erase NVS satellite namespace and reload compile-time defaults
  void handle_reset_satellites_(AsyncWebServerRequest *request) const {
    if (request->method() != HTTP_POST) {
      send_json_error_(request, 405, "Method not allowed");
      return;
    }
    if (!authenticate_management_(request)) return;

    if (s_reset_satellites_in_progress) {
      send_json_error_(request, 409, "Satellite reset already in progress");
      return;
    }
    s_reset_satellites_in_progress = true;

    // Respond immediately — NVS work is deferred to reset_satellites_task_
    // which runs on its own 8 KB stack (httpd task stack is hardcoded 4 KB
    // by ESPHome and cannot be increased via sdkconfig).
    char body[128];
    snprintf(body, sizeof(body),
             "{\"ok\":true,\"message\":\"Satellite reset scheduled\","
             "\"satellite_count\":%d}",
             MAX_SATELLITES);
    auto *resp = request->beginResponse(200, "application/json", body);
    add_common_headers_(resp);
    request->send(resp);

    schedule_reset_satellites_();
  }
#endif  // AGGREGATOR_ENABLED
};

// ═══════════════════════════════════════════════════════════════════
// Handler Registration — called from YAML on_boot lambda
// ═══════════════════════════════════════════════════════════════════

static void register_history_handler(
    esphome::web_server_base::WebServerBase *base,
    const char *mgmt_username,
    const char *mgmt_password,
    const char *firmware_version = "unknown") {

  if (base == nullptr) {
    ESP_LOGE(TAG, "WebServerBase is null — cannot register endpoints");
    return;
  }

  ensure_history_nvs_ready_();
  restore_all_devices_v3();

  static auto *handler = new HistoryWebHandler(
      mgmt_username == nullptr ? std::string() : std::string(mgmt_username),
      mgmt_password == nullptr ? std::string() : std::string(mgmt_password),
      firmware_version == nullptr ? std::string("unknown") : std::string(firmware_version));
  base->add_handler(handler);

#if AGGREGATOR_ENABLED
  set_aggregator_poll_basic_auth_(mgmt_username, mgmt_password);
#endif

  ESP_LOGI(TAG,
           "handler registered (%d devices, %dh RAM, v3 history partition '%s')",
           NUM_DEVICES, HISTORY_HOURS, HISTORY_PARTITION_LABEL);
  for (int i = 0; i < NUM_DEVICES; i++) {
    ESP_LOGI(TAG, "  [%d] %s -> /history/%s/{temp,hum}",
             i, devices[i].name, devices[i].id);
  }
  ESP_LOGI(TAG, "  management -> POST /api/reboot, POST /api/delete-data (Basic auth)");
  ESP_LOGI(TAG, "  import     -> POST /api/import/{begin/<id>/<metric>,d/<n>/<data>,finish/<n>} (Basic auth); GET /api/import/status");
  ESP_LOGI(TAG, "  storage    -> GET /api/storage-stats");
  ESP_LOGI(TAG, "  status     -> GET /api/status");
  ESP_LOGI(TAG, "  manifest -> GET /api/manifest (v2)");
  ESP_LOGI(TAG, "  storage -> dedicated NVS partition: %s / namespace: %s",
           HISTORY_PARTITION_LABEL, HISTORY_NAMESPACE);
}
