#pragma once
// ═══════════════════════════════════════════════════════════════════
// config-v7.7.2.3.h - hourly persistence with dedicated history NVS partition
// Source fragment: firmware/core/config.h. Assembled output: dashboard/sensor_history_multi.h.
//
// v7.4.0.2: single-sensor import merges into existing segments without erasing
//   other sensors' data. Multi-sensor import still replaces all history.
// v7.4.0: adds CSV import via POST /api/import/{begin,d/,w/,finish}.
// Data is passed in the URL path for proxy compatibility (Cloudflare).
// Multi-sensor import is replacement-first: existing history is cleared before import.
// Single-sensor import is merge-first: existing segments are preserved and overlaid.
//
// PURPOSE:
//   Keeps 24 hours of 15-minute averages in RAM ring buffers for fast
//   reads and recent-history charting, persists one 1-hour segment
//   per hour into a dedicated history NVS partition, restores the
//   newest 24h worth of segments on boot, and serves merged history
//   (flash segments + newer RAM points) from the existing ESPHome
//   web server.
//
// Current behavior:
//   - 24h RAM retention (96 points per series)
//   - Hourly persistence to the dedicated history NVS partition
//   - Worst-case power-loss exposure of about one hour
//   - Dashboard endpoints: reboot + delete history (Basic-auth protected with lockout); dashboard UI keeps centralized bindEvents() wiring and App.State write chokepoints; v7.4.0 adds CSV import; v7.4.0.2 adds single-sensor merge import
//
// RETENTION MODEL:
//   RAM: 24h rolling window, written every 15 minutes
//   NVS: 45 days of circular hourly segments in a dedicated history partition
//   Effective user-visible history: about 45 days (flash + newest RAM overlap filtered)
//
// ENDPOINTS:
//   GET  /history/{id}/temp   -> "epoch,value\n" lines
//   GET  /history/{id}/hum    -> "epoch,value\n" lines
//   GET  /sensors.json        -> JSON array [{id, name}, ...]
//   GET  /dashboard.html      -> embedded dashboard
//   GET  /dashboard-download  -> embedded dashboard as attachment
//   POST /api/reboot          -> reboot the ESP (requires Basic auth)
//   POST /api/delete-data     -> erase persisted history and clear RAM (requires Basic auth)
//   POST /api/import/begin    -> clear history and prepare for multi-sensor CSV import (requires Basic auth)
//   POST /api/import/begin/single/<sensor_id> -> prepare for single-sensor merge import (requires Basic auth)
//   POST /api/import/d/<data> -> add data points to current segment (requires Basic auth)
//   POST /api/import/w/<data> -> add data points and write segment to NVS (requires Basic auth)
//   POST /api/import/finish   -> finalize import metadata and restore RAM (requires Basic auth)
//   GET  /api/storage-stats   -> partition sizes + live NVS usage + retained-history estimates (including retention_days from PERSIST_DAYS)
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

#ifndef PERSIST_DAYS
#define PERSIST_DAYS 45
#endif

static_assert(HISTORY_INTERVAL_MINUTES == 15,
              "This implementation assumes 15-minute buckets.");
static constexpr int HISTORY_POINTS_PER_SERIES =
    (HISTORY_HOURS * 60) / HISTORY_INTERVAL_MINUTES;
static constexpr uint32_t HISTORY_META_MAGIC = 0x48535636UL;      // "HSV6"
static constexpr uint16_t HISTORY_META_VERSION = 1;
static constexpr int HISTORY_SERIES_TEMP = 0;
static constexpr int HISTORY_SERIES_HUM = 1;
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
// ── SENSOR COUNT CONFIGURATION GUIDE (v7.7.2.3) ──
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
// Hourly NVS segment model
//   24h RAM ring buffers remain the live working set.
//   Flash persistence stores 1-hour segments (4 averaged points)
//   once per hour at :10 in a dedicated 'history' NVS partition.
//   This supports long retention without crowding the shared default NVS.
// ═══════════════════════════════════════════════════════════════════

#ifndef PERSIST_SEGMENT_HOURS
#define PERSIST_SEGMENT_HOURS 1
#endif

static_assert((PERSIST_SEGMENT_HOURS * 60) % HISTORY_INTERVAL_MINUTES == 0,
              "Persist segment must align to averaging interval");
static_assert(24 % PERSIST_SEGMENT_HOURS == 0,
              "Persist segment must divide 24 hours evenly");

static constexpr int PERSIST_POINTS_PER_SEGMENT =
    (PERSIST_SEGMENT_HOURS * 60) / HISTORY_INTERVAL_MINUTES;
static constexpr int RAM_SEGMENTS =
    HISTORY_POINTS_PER_SERIES / PERSIST_POINTS_PER_SEGMENT;
static constexpr int PERSIST_SLOTS =
    PERSIST_DAYS * (24 / PERSIST_SEGMENT_HOURS);

static const char *const HISTORY_NAMESPACE = "histv631";
// Namespace intentionally preserved from v6.3.1 so retained history survives
// an in-place v6.3.1 -> v6.4 / v6.5 upgrade. Storage schema is unchanged.
static const char *const HISTORY_PARTITION_LABEL = "history";

// ═══════════════════════════════════════════════════════════════════
// Phase 7 — per-device persistence model (v7.7.1.2, PLAN-044)
//   Defined here; no runtime code uses it until a later Phase 7 step.
//   Every persisted struct is plain data with explicit reserved fields,
//   so that its layout has no implicit padding.
// ═══════════════════════════════════════════════════════════════════

static constexpr uint32_t DEV_HIST_MAGIC = 0x44485632UL;  // "DHV2"
static constexpr uint16_t DEV_HIST_VERSION = 1;
static constexpr int MAX_PERSIST_METRICS = 6;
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

// The header of one segment blob.
struct DeviceSegmentHeader {
  uint32_t magic = DEV_HIST_MAGIC;
  uint16_t version = DEV_HIST_VERSION;
  uint16_t metric_count = 0;           // populated metrics in this blob
  uint16_t points_per_segment = 0;
  uint16_t reserved = 0;
  uint32_t saved_at_epoch = 0;
  uint32_t first_epoch = 0;
  uint32_t last_epoch = 0;
};

// One blob per device per hour; metric positions follow the manifest order.
struct DeviceSegment {
  DeviceSegmentHeader header;
  uint16_t counts[MAX_PERSIST_METRICS] = {};
  HistEntry data[MAX_PERSIST_METRICS][PERSIST_POINTS_PER_SEGMENT] = {};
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

// One blob, m3_mig: the state and the counters of the migration to v3.
struct MigrationState {
  uint32_t magic = DEV3_MAGIC;
  uint16_t version = DEV3_VERSION;
  uint16_t state = 0;                  // DEV3_MIG_RUNNING or DEV3_MIG_DONE
  uint32_t started_epoch = 0;
  uint32_t finished_epoch = 0;
  uint32_t old_segments = 0;           // old segments converted
  uint32_t old_unreadable = 0;         // old segments that the old engine could not load: erased, not converted
  uint32_t no_room = 0;                // batches that stopped the run because not even one old segment had room
  uint32_t occupied = 0;               // what stopped the last run: windows whose key holds another window
  uint32_t points = 0;                 // points written to v3: new, or of another value
  uint32_t dropped = 0;                // what stopped the last run: points that a full row refused or without a row in v3
  uint32_t invalid = 0;                // what stopped the last run: points before 2024 or more than a day ahead of the clock
  uint32_t span = 0;                   // points that the span limit refused in the last run
};

static_assert(sizeof(HistEntry) == 8, "a point is an epoch and a value");
static_assert(sizeof(DeviceWindowHeader) == 28, "the header of a window blob");
static_assert(sizeof(DeviceWindow) == 412, "a window blob: 28 bytes and 2 rows of 24 points");
static_assert(sizeof(DeviceWindowMeta) == 56, "the meta of a device's windows");
static_assert(sizeof(MigrationState) == 48, "the state of the migration");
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
static_assert(sizeof(DeviceSegmentHeader) == 24, "DeviceSegmentHeader layout changed; recompute the retention budget");
static_assert(sizeof(DeviceSegment) == 228, "DeviceSegment layout changed; recompute the retention budget");
static_assert(sizeof(EventEntry) == 8, "EventEntry layout changed; recompute the retention budget");
static_assert(sizeof(EventLog) == 168, "EventLog layout changed; recompute the retention budget");
struct HistoryMeta {
  uint32_t magic = HISTORY_META_MAGIC;
  uint16_t version = HISTORY_META_VERSION;
  uint16_t num_sensors = NUM_SENSORS;
  uint16_t points_per_series = HISTORY_POINTS_PER_SERIES;
  uint16_t points_per_segment = PERSIST_POINTS_PER_SEGMENT;
  uint16_t valid_segments = 0;
  uint16_t next_slot = 0;
  uint16_t last_written_slot = 0xFFFF;
  uint32_t last_persist_epoch = 0;
};

struct SegmentSnapshotHeader {
  uint32_t magic = HISTORY_META_MAGIC;
  uint16_t version = HISTORY_META_VERSION;
  uint16_t num_sensors = NUM_SENSORS;
  uint16_t points_per_series = HISTORY_POINTS_PER_SERIES;
  uint16_t points_per_segment = PERSIST_POINTS_PER_SEGMENT;
  uint16_t reserved = 0;
  uint32_t saved_at_epoch = 0;
  uint32_t first_epoch = 0;
  uint32_t last_epoch = 0;
};

struct SegmentSnapshot {
  SegmentSnapshotHeader header;
  uint16_t temp_counts[NUM_SENSORS] = {};
  uint16_t hum_counts[NUM_SENSORS] = {};
  HistEntry temp[NUM_SENSORS][PERSIST_POINTS_PER_SEGMENT] = {};
  HistEntry hum[NUM_SENSORS][PERSIST_POINTS_PER_SEGMENT] = {};
};

static SegmentSnapshot *allocate_snapshot_() {
  auto *snapshot = new (std::nothrow) SegmentSnapshot();
  if (snapshot == nullptr) {
    ESP_LOGE(TAG, "Failed to allocate SegmentSnapshot (%u bytes)",
             (unsigned) sizeof(SegmentSnapshot));
  }
  return snapshot;
}

static bool g_history_restored_from_nvs = false;

static uint32_t find_partition_size_bytes_(const char *label,
                                           esp_partition_type_t type,
                                           esp_partition_subtype_t subtype) {
  if (label == nullptr) return 0;
  const esp_partition_t *part = esp_partition_find_first(type, subtype, label);
  return part ? (uint32_t) part->size : 0;
}


static void make_segment_key_(int slot, char *key, size_t key_len) {
  if (key == nullptr || key_len == 0) return;
  snprintf(key, key_len, "seg_%03d", slot % PERSIST_SLOTS);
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
  g_history_restored_from_nvs = false;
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

static bool open_history_nvs_(nvs_handle_t *handle, nvs_open_mode mode) {
  if (handle == nullptr) return false;
  esp_err_t err = ensure_history_nvs_ready_();
  if (err != ESP_OK) return false;

  err = nvs_open_from_partition(HISTORY_PARTITION_LABEL,
                                HISTORY_NAMESPACE,
                                mode,
                                handle);
  if (err == ESP_ERR_NVS_NOT_FOUND && mode == NVS_READONLY) {
    // Fresh boot before the first persist cycle. Treat as "no history yet"
    // instead of logging noisy errors on every dashboard request.
    return false;
  }
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "nvs_open_from_partition(%s,%s) failed: %s",
             HISTORY_PARTITION_LABEL, HISTORY_NAMESPACE, esp_err_to_name(err));
    return false;
  }
  return true;
}

static HistoryMeta default_history_meta_() {

  HistoryMeta meta;
  meta.magic = HISTORY_META_MAGIC;
  meta.version = HISTORY_META_VERSION;
  meta.num_sensors = NUM_SENSORS;
  meta.points_per_series = HISTORY_POINTS_PER_SERIES;
  meta.points_per_segment = PERSIST_POINTS_PER_SEGMENT;
  meta.valid_segments = 0;
  meta.next_slot = 0;
  meta.last_written_slot = 0xFFFF;
  meta.last_persist_epoch = 0;
  return meta;
}

static bool load_history_meta_(nvs_handle_t handle, HistoryMeta *meta,
                               bool *needs_nvs_persist = nullptr) {
  if (meta == nullptr) return false;
  if (needs_nvs_persist) *needs_nvs_persist = false;

  size_t sz = sizeof(HistoryMeta);
  esp_err_t err = nvs_get_blob(handle, "hist_meta", meta, &sz);
  if (err != ESP_OK) {
    *meta = default_history_meta_();
    return false;
  }

  // Full schema match — meta is valid as-is.
  bool valid = meta->magic == HISTORY_META_MAGIC &&
               meta->version == HISTORY_META_VERSION &&
               meta->num_sensors == NUM_SENSORS &&
               meta->points_per_series == HISTORY_POINTS_PER_SERIES &&
               meta->points_per_segment == PERSIST_POINTS_PER_SEGMENT &&
               meta->valid_segments <= PERSIST_SLOTS &&
               meta->next_slot < PERSIST_SLOTS;
  if (valid) return true;

  // BUG-046: Check for recoverable stale num_sensors from the temporary
  // NUM_SENSORS=4 build. All other schema fields must still match current
  // expectations — only num_sensors is allowed to differ.
  bool schema_ok = meta->magic == HISTORY_META_MAGIC &&
                   meta->version == HISTORY_META_VERSION &&
                   meta->points_per_series == HISTORY_POINTS_PER_SERIES &&
                   meta->points_per_segment == PERSIST_POINTS_PER_SEGMENT;
  if (schema_ok && meta->num_sensors != NUM_SENSORS) {
    ESP_LOGW(TAG, "BUG-046 migration: stale hist_meta num_sensors=%u, expected %u — correcting",
             (unsigned)meta->num_sensors, (unsigned)NUM_SENSORS);
    meta->num_sensors = NUM_SENSORS;
    // Preserve segment bookkeeping only if within valid bounds.
    if (meta->valid_segments > PERSIST_SLOTS) {
      ESP_LOGW(TAG, "  valid_segments %u out of range — resetting to 0",
               (unsigned)meta->valid_segments);
      meta->valid_segments = 0;
    }
    if (meta->next_slot >= PERSIST_SLOTS) {
      ESP_LOGW(TAG, "  next_slot %u out of range — resetting to 0",
               (unsigned)meta->next_slot);
      meta->next_slot = 0;
    }
    if (meta->last_written_slot != 0xFFFF && meta->last_written_slot >= PERSIST_SLOTS) {
      ESP_LOGW(TAG, "  last_written_slot %u out of range — resetting to 0xFFFF",
               (unsigned)meta->last_written_slot);
      meta->last_written_slot = 0xFFFF;
    }
    // last_persist_epoch preserved as-is.
    if (needs_nvs_persist) *needs_nvs_persist = true;
    return true;
  }

  // True corruption or incompatible schema — unrecoverable, reset to default.
  ESP_LOGW(TAG, "history meta corrupt or incompatible — resetting to default "
           "(magic=0x%08X version=%u sensors=%u pts_series=%u pts_seg=%u)",
           (unsigned)meta->magic, (unsigned)meta->version,
           (unsigned)meta->num_sensors, (unsigned)meta->points_per_series,
           (unsigned)meta->points_per_segment);
  *meta = default_history_meta_();
  if (needs_nvs_persist) *needs_nvs_persist = true;
  return false;
}

static bool save_history_meta_(nvs_handle_t handle, const HistoryMeta &meta) {
  esp_err_t err = nvs_set_blob(handle, "hist_meta", &meta, sizeof(meta));
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "nvs_set_blob(hist_meta) failed: %s", esp_err_to_name(err));
    return false;
  }
  err = nvs_commit(handle);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "nvs_commit(hist_meta) failed: %s", esp_err_to_name(err));
    return false;
  }
  return true;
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

static bool load_snapshot_from_handle_(nvs_handle_t handle, int slot,
                                       SegmentSnapshot *snapshot) {
  if (snapshot == nullptr) return false;

  char key[12];
  make_segment_key_(slot, key, sizeof(key));

  size_t sz = sizeof(SegmentSnapshot);
  esp_err_t err = nvs_get_blob(handle, key, snapshot, &sz);
  if (err != ESP_OK) {
    // BUG-048: Segments written with a different NUM_SENSORS compile-time
    // constant have a physically different blob size (e.g. NUM_SENSORS=4 →
    // 298 bytes vs NUM_SENSORS=3 → 230 bytes).  nvs_get_blob returns
    // ESP_ERR_NVS_INVALID_LENGTH when the stored blob doesn't match the
    // provided buffer size.  This is unrecoverable without a complex cross-
    // schema deserializer, so we log it clearly and skip.
    if (err == ESP_ERR_NVS_INVALID_LENGTH) {
      ESP_LOGW(TAG, "snapshot %s size mismatch: stored=%u expected=%u — "
               "likely written with different NUM_SENSORS (BUG-048)",
               key, (unsigned)sz, (unsigned)sizeof(SegmentSnapshot));
    }
    return false;
  }

  bool valid = snapshot->header.magic == HISTORY_META_MAGIC &&
               snapshot->header.version == HISTORY_META_VERSION &&
               snapshot->header.num_sensors == NUM_SENSORS &&
               snapshot->header.points_per_series == HISTORY_POINTS_PER_SERIES &&
               snapshot->header.points_per_segment == PERSIST_POINTS_PER_SEGMENT;
  if (!valid) {
    ESP_LOGW(TAG, "snapshot %s schema mismatch — ignored", key);
    return false;
  }

  for (int i = 0; i < NUM_SENSORS; i++) {
    if (snapshot->temp_counts[i] > PERSIST_POINTS_PER_SEGMENT ||
        snapshot->hum_counts[i] > PERSIST_POINTS_PER_SEGMENT) {
      ESP_LOGW(TAG, "snapshot %s count overflow — ignored", key);
      return false;
    }
  }
  return true;
}

static int export_latest_entries_(const HistoryBuffer &buf,
                                  HistEntry *out,
                                  int max_entries) {
  if (out == nullptr || max_entries <= 0) return 0;
  int available = buf.count();
  if (available <= 0) return 0;
  int take = available < max_entries ? available : max_entries;
  int start = available - take;
  for (int i = 0; i < take; i++) {
    out[i] = buf.at_logical(start + i);
  }
  return take;
}

static bool build_segment_snapshot_(SegmentSnapshot *snapshot,
                                    uint32_t saved_at_epoch) {
  if (snapshot == nullptr) return false;

  std::memset(snapshot, 0, sizeof(SegmentSnapshot));
  snapshot->header.magic = HISTORY_META_MAGIC;
  snapshot->header.version = HISTORY_META_VERSION;
  snapshot->header.num_sensors = NUM_SENSORS;
  snapshot->header.points_per_series = HISTORY_POINTS_PER_SERIES;
  snapshot->header.points_per_segment = PERSIST_POINTS_PER_SEGMENT;
  snapshot->header.saved_at_epoch = saved_at_epoch;

  bool any = false;
  uint32_t first_epoch = 0;
  uint32_t last_epoch = 0;

  for (int i = 0; i < NUM_SENSORS; i++) {
    // Persistence shim: SensorEntity → SegmentSnapshot
    // metric_states[0] = temp, metric_states[1] = hum (ThermoPro devices)
    HistoryBuffer *temp_buf = devices[i].metric_states[0].history;
    HistoryBuffer *hum_buf  = devices[i].metric_states[1].history;
    snapshot->temp_counts[i] = temp_buf ? export_latest_entries_(
        *temp_buf, snapshot->temp[i], PERSIST_POINTS_PER_SEGMENT) : 0;
    snapshot->hum_counts[i] = hum_buf ? export_latest_entries_(
        *hum_buf, snapshot->hum[i], PERSIST_POINTS_PER_SEGMENT) : 0;

    if (snapshot->temp_counts[i] > 0) {
      uint32_t local_first = snapshot->temp[i][0].epoch;
      uint32_t local_last =
          snapshot->temp[i][snapshot->temp_counts[i] - 1].epoch;
      if (local_first > 0 && (first_epoch == 0 || local_first < first_epoch))
        first_epoch = local_first;
      if (local_last > last_epoch) last_epoch = local_last;
      any = true;
    }
    if (snapshot->hum_counts[i] > 0) {
      uint32_t local_first = snapshot->hum[i][0].epoch;
      uint32_t local_last =
          snapshot->hum[i][snapshot->hum_counts[i] - 1].epoch;
      if (local_first > 0 && (first_epoch == 0 || local_first < first_epoch))
        first_epoch = local_first;
      if (local_last > last_epoch) last_epoch = local_last;
      any = true;
    }
  }

  snapshot->header.first_epoch = first_epoch;
  snapshot->header.last_epoch = last_epoch;
  return any && last_epoch > 0;
}

static void append_snapshot_to_ram_(const SegmentSnapshot &snapshot) {
  for (int i = 0; i < NUM_SENSORS; i++) {
    // Persistence shim: SegmentSnapshot → SensorEntity
    HistoryBuffer *temp_buf = devices[i].metric_states[0].history;
    HistoryBuffer *hum_buf  = devices[i].metric_states[1].history;
    if (temp_buf) {
      for (int n = 0; n < snapshot.temp_counts[i]; n++) {
        const HistEntry &entry = snapshot.temp[i][n];
        if (entry.epoch > 0) temp_buf->add(entry.epoch, entry.value);
      }
    }
    if (hum_buf) {
      for (int n = 0; n < snapshot.hum_counts[i]; n++) {
        const HistEntry &entry = snapshot.hum[i][n];
        if (entry.epoch > 0) hum_buf->add(entry.epoch, entry.value);
      }
    }
  }
}

// BUG-043 rev2: Append snapshot series CSV to pre-reserved std::string.
// Writes to a string buffer
// instead of an AsyncResponseStream — avoids the heap-killing reallocation
// cascade of beginResponseStream for large history responses.
static void append_snapshot_series_csv_(std::string &csv,
                                        const SegmentSnapshot &snapshot,
                                        int sensor_idx,
                                        int series_kind) {
  if (sensor_idx < 0 || sensor_idx >= NUM_SENSORS) return;

  const HistEntry *entries = nullptr;
  int count = 0;
  if (series_kind == HISTORY_SERIES_TEMP) {
    entries = snapshot.temp[sensor_idx];
    count = snapshot.temp_counts[sensor_idx];
  } else {
    entries = snapshot.hum[sensor_idx];
    count = snapshot.hum_counts[sensor_idx];
  }

  char line[48];
  for (int i = 0; i < count; i++) {
    const HistEntry &entry = entries[i];
    if (entry.epoch == 0) continue;

    int len;
    if (std::isnan(entry.value)) {
      len = snprintf(line, sizeof(line), "%u,\n", (unsigned) entry.epoch);
    } else {
      len = snprintf(line, sizeof(line), "%u,%.2f\n",
                     (unsigned) entry.epoch, entry.value);
    }
    if (len > 0 && len < (int) sizeof(line)) csv.append(line, len);
  }
}

static bool restore_from_nvs() {
  nvs_handle_t handle;
  if (!open_history_nvs_(&handle, NVS_READONLY)) return false;

  HistoryMeta meta;
  bool needs_nvs_persist = false;
  bool have_meta = load_history_meta_(handle, &meta, &needs_nvs_persist);
  nvs_close(handle);

  // BUG-046: persist corrected/default meta back to NVS to break the
  // stale-meta loop where an old num_sensors=4 blob was never overwritten.
  if (needs_nvs_persist) {
    nvs_handle_t wh;
    if (open_history_nvs_(&wh, NVS_READWRITE)) {
      if (save_history_meta_(wh, meta)) {
        ESP_LOGI(TAG, "Persisted %s history meta to NVS",
                 have_meta ? "migrated" : "default");
      } else {
        ESP_LOGE(TAG, "Failed to persist corrected history meta to NVS");
      }
      nvs_close(wh);
    }
  }

  if (!have_meta || meta.valid_segments == 0) {
    ESP_LOGI(TAG, "No persisted history segments to restore");
    return false;
  }

  // Re-open read-only for snapshot restore loop.
  if (!open_history_nvs_(&handle, NVS_READONLY)) return false;

  SegmentSnapshot *snapshot = allocate_snapshot_();
  if (snapshot == nullptr) {
    nvs_close(handle);
    return false;
  }

  clear_runtime_histories_();

  int restore_segments = meta.valid_segments < RAM_SEGMENTS
                             ? meta.valid_segments
                             : RAM_SEGMENTS;
  int oldest_valid_slot = (meta.next_slot + PERSIST_SLOTS - meta.valid_segments) % PERSIST_SLOTS;
  int start_offset = meta.valid_segments > restore_segments
                         ? (meta.valid_segments - restore_segments)
                         : 0;
  int first_restore_slot = (oldest_valid_slot + start_offset) % PERSIST_SLOTS;

  int restored = 0;
  int skipped_size_mismatch = 0;
  for (int n = 0; n < restore_segments; n++) {
    maybe_yield_nvs_scan_(n);  // BUG-043: yield every 4 blobs to avoid HTTP task starvation
    int slot = (first_restore_slot + n) % PERSIST_SLOTS;
    if (!load_snapshot_from_handle_(handle, slot, snapshot)) {
      skipped_size_mismatch++;
      continue;
    }
    append_snapshot_to_ram_(*snapshot);
    restored++;
  }
  nvs_close(handle);
  delete snapshot;

  // BUG-048: If some segments in the restore window were unloadable (e.g.
  // written with a different NUM_SENSORS compile-time constant and thus a
  // different SegmentSnapshot byte size), the meta's valid_segments count is
  // inflated — it includes ghost references to incompatible blobs.  Recalibrate
  // valid_segments to match only the actually-restorable segments so that:
  //   (a) subsequent boots don't waste time retrying unloadable slots
  //   (b) the restore window calculation targets only readable segments
  //   (c) future persist_hourly_segment() calls correctly grow valid_segments
  //       from the recalibrated baseline as new compatible segments are written
  if (skipped_size_mismatch > 0 && restored < restore_segments) {
    ESP_LOGW(TAG, "BUG-048: %d of %d segments unloadable (size/schema mismatch) "
             "— recalibrating meta from valid_segments=%u to %d",
             skipped_size_mismatch, restore_segments,
             (unsigned)meta.valid_segments, restored);
    meta.valid_segments = restored;
    // next_slot remains correct — it points to where the next write goes.
    // The recalibrated valid_segments means the "valid window" now covers
    // only the most recent `restored` slots behind next_slot.
    nvs_handle_t wh;
    if (open_history_nvs_(&wh, NVS_READWRITE)) {
      if (save_history_meta_(wh, meta)) {
        ESP_LOGI(TAG, "BUG-048: persisted recalibrated meta "
                 "(valid_segments=%u, next_slot=%u)",
                 (unsigned)meta.valid_segments, (unsigned)meta.next_slot);
      } else {
        ESP_LOGE(TAG, "BUG-048: failed to persist recalibrated meta");
      }
      nvs_close(wh);
    }
  }

  if (restored <= 0) {
    ESP_LOGW(TAG, "Persisted history exists but nothing was restorable");
    return false;
  }

  g_history_restored_from_nvs = true;
  ESP_LOGI(TAG, "Restored %d persisted hourly segment(s) into RAM", restored);
  return true;
}

static void persist_hourly_segment(uint32_t saved_at_epoch = 0) {
  SegmentSnapshot *snapshot = allocate_snapshot_();
  if (snapshot == nullptr) return;

  if (!build_segment_snapshot_(snapshot, saved_at_epoch)) {
    delete snapshot;
    ESP_LOGW(TAG, "Persist skipped — not enough buffered history yet");
    return;
  }

  nvs_handle_t handle;
  if (!open_history_nvs_(&handle, NVS_READWRITE)) {
    delete snapshot;
    return;
  }

  HistoryMeta meta;
  load_history_meta_(handle, &meta);

  if (meta.last_persist_epoch == snapshot->header.last_epoch) {
    ESP_LOGI(TAG, "Persist skipped — latest epoch %u already saved",
             (unsigned) snapshot->header.last_epoch);
    nvs_close(handle);
    delete snapshot;
    return;
  }

  int slot = meta.next_slot % PERSIST_SLOTS;
  char key[12];
  make_segment_key_(slot, key, sizeof(key));

  esp_err_t err = nvs_set_blob(handle, key, snapshot, sizeof(*snapshot));
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "nvs_set_blob(%s) failed: %s", key, esp_err_to_name(err));
    nvs_close(handle);
    delete snapshot;
    return;
  }

  meta.last_written_slot = slot;
  meta.next_slot = (slot + 1) % PERSIST_SLOTS;
  if (meta.valid_segments < PERSIST_SLOTS) meta.valid_segments++;
  meta.last_persist_epoch = snapshot->header.last_epoch;

  if (!save_history_meta_(handle, meta)) {
    nvs_close(handle);
    delete snapshot;
    return;
  }

  nvs_close(handle);
  ESP_LOGI(TAG,
           "Persisted segment slot %03d (%u .. %u), segments=%u, size=%u bytes",
           slot,
           (unsigned) snapshot->header.first_epoch,
           (unsigned) snapshot->header.last_epoch,
           (unsigned) meta.valid_segments,
           (unsigned) sizeof(*snapshot));
  delete snapshot;
}

// ═══════════════════════════════════════════════════════════════════
// Phase 7 — per-device persist write path (v7.7.1.3, PLAN-046)
//   Each hourly persist also writes one DeviceSegment per persistent
//   device (dual-write). The boot restore of v7.7.1.4 reads them.
// ═══════════════════════════════════════════════════════════════════

// The ring of a board without PSRAM, and of a ring without a budget: one day of hourly
// segments (PLAN-046). v7.7.1.4 sizes the rings by the retention budget (PLAN-049).
static constexpr uint16_t DEV_PERSIST_PROVISIONAL_SLOTS = 24;
// A v2 write needs this many free NVS entries in the history partition, so that the
// old engine keeps room for its hourly overwrite: two pages of 126 entries.
static constexpr uint32_t DEV_PERSIST_MIN_FREE_ENTRIES = 252;

// The result of the last persist cycle of one device.
enum DevPersistResult : uint8_t {
  DEV_PERSIST_PENDING = 0,    // no cycle since the boot
  DEV_PERSIST_OK = 1,         // the segment and the meta are written
  DEV_PERSIST_DEDUP = 2,      // the newest point is already persisted
  DEV_PERSIST_EMPTY = 3,      // the device has no point to persist
  DEV_PERSIST_NVS_LOW = 4,    // fewer free entries than DEV_PERSIST_MIN_FREE_ENTRIES
  DEV_PERSIST_MISSING = 5,    // the id is not in devices[]
  DEV_PERSIST_COLLISION = 6,  // the meta blob of the key holds another device id
  DEV_PERSIST_ERROR = 7,      // an allocation, a metric mismatch or an NVS call failed
};

static constexpr const char *dev_persist_result_name_(uint8_t result) {
  return result == DEV_PERSIST_PENDING ? "pending"
       : result == DEV_PERSIST_OK ? "ok"
       : result == DEV_PERSIST_DEDUP ? "dedup"
       : result == DEV_PERSIST_EMPTY ? "empty"
       : result == DEV_PERSIST_NVS_LOW ? "nvs_low"
       : result == DEV_PERSIST_MISSING ? "missing"
       : result == DEV_PERSIST_COLLISION ? "collision"
       : result == DEV_PERSIST_ERROR ? "error" : "unknown";
}

// RAM only: the persist path writes it, /api/storage-stats reads it, on two tasks. Both take a copy of
// one device's status through the two functions below, never the array itself (PLAN-047).
struct DevicePersistStatus {
  uint32_t last_persist_epoch = 0;  // from the device's meta after the cycle
  uint32_t writes_ok = 0;           // results OK since the boot
  uint32_t writes_skipped = 0;      // results DEDUP, EMPTY and NVS_LOW since the boot
  uint32_t writes_failed = 0;       // results MISSING, COLLISION and ERROR since the boot
  uint16_t valid_segments = 0;      // from the device's meta after the cycle
  uint16_t next_slot = 0;           // from the device's meta after the cycle
  uint8_t last_result = DEV_PERSIST_PENDING;
};
static DevicePersistStatus g_dev_persist_status[PERSIST_DEVICE_ARRAY_LEN] = {};
static portMUX_TYPE g_dev_persist_status_mux = portMUX_INITIALIZER_UNLOCKED;

// A copy of the status of one persistent device, taken under a short critical section.
static DevicePersistStatus dev_persist_status_get_(int persist_index) {
  DevicePersistStatus status;
  if (persist_index < 0 || persist_index >= PERSIST_DEVICE_COUNT) return status;
  portENTER_CRITICAL(&g_dev_persist_status_mux);
  status = g_dev_persist_status[persist_index];
  portEXIT_CRITICAL(&g_dev_persist_status_mux);
  return status;
}

// Publishes the status of one persistent device, under the same critical section.
static void dev_persist_status_put_(int persist_index, const DevicePersistStatus &status) {
  if (persist_index < 0 || persist_index >= PERSIST_DEVICE_COUNT) return;
  portENTER_CRITICAL(&g_dev_persist_status_mux);
  g_dev_persist_status[persist_index] = status;
  portEXIT_CRITICAL(&g_dev_persist_status_mux);
}

static constexpr uint16_t dev_ring_next_(uint16_t slot, uint16_t max_slots) {
  return slot + 1 < max_slots ? slot + 1 : 0;
}

static constexpr uint16_t dev_ring_valid_(uint16_t valid, uint16_t max_slots) {
  return valid < max_slots ? valid + 1 : max_slots;
}

static int find_device_index_(const char *device_id) {
  if (device_id == nullptr) return -1;
  for (int i = 0; i < NUM_DEVICES; i++) {
    if (devices[i].id != nullptr && std::strcmp(devices[i].id, device_id) == 0) return i;
  }
  return -1;
}

static int build_device_segment_(int device_index, uint8_t metric_count, uint32_t saved_at_epoch, DeviceSegment *seg) {
  if (seg == nullptr) return -1;
  *seg = DeviceSegment();
  if (device_index < 0 || device_index >= NUM_DEVICES ||
      metric_count == 0 || metric_count > MAX_PERSIST_METRICS) return -1;
  seg->header.metric_count = metric_count;
  seg->header.points_per_segment = PERSIST_POINTS_PER_SEGMENT;
  seg->header.saved_at_epoch = saved_at_epoch;
  const SensorEntity &device = devices[device_index];
  int row = 0;
  int points = 0;
  for (int m = 0; m < device.metric_count && row < metric_count; m++) {
    const HistoryBuffer *history = device.metric_states[m].history;
    if (history == nullptr) continue;
    int count = export_latest_entries_(*history, seg->data[row], PERSIST_POINTS_PER_SEGMENT);
    seg->counts[row] = count;
    points += count;
    if (count > 0) {
      uint32_t first = seg->data[row][0].epoch;
      uint32_t last = seg->data[row][count - 1].epoch;
      if (first != 0 && (seg->header.first_epoch == 0 || first < seg->header.first_epoch)) {
        seg->header.first_epoch = first;
      }
      if (last > seg->header.last_epoch) seg->header.last_epoch = last;
    }
    row++;
  }
  return row == metric_count ? points : -1;
}

static int load_device_meta_(nvs_handle_t handle, const char *device_id, DeviceHistoryMeta *meta) {
  const NvsKey key = device_meta_key_(device_id);
  if (meta == nullptr || key.s[0] == '\0') {
    ESP_LOGE(TAG, "V2 meta read: invalid destination or id");
    return -1;
  }
  DeviceHistoryMeta loaded;
  size_t size = sizeof(loaded);
  esp_err_t err = nvs_get_blob(handle, key.s, &loaded, &size);
  if (err == ESP_ERR_NVS_NOT_FOUND || err == ESP_ERR_NVS_INVALID_LENGTH) return 0;
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "V2 nvs_get_blob(%s) failed: %s", key.s, esp_err_to_name(err));
    return -1;
  }
  if (size != sizeof(loaded) || loaded.magic != DEV_HIST_MAGIC ||
      loaded.version != DEV_HIST_VERSION) return 0;
  *meta = loaded;
  return 1;
}

static bool save_device_meta_(nvs_handle_t handle, const char *device_id, const DeviceHistoryMeta &meta) {
  const NvsKey key = device_meta_key_(device_id);
  if (key.s[0] == '\0') {
    ESP_LOGE(TAG, "V2 meta write: invalid id");
    return false;
  }
  esp_err_t err = nvs_set_blob(handle, key.s, &meta, sizeof(meta));
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "V2 nvs_set_blob(%s) failed: %s", key.s, esp_err_to_name(err));
    return false;
  }
  err = nvs_commit(handle);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "V2 nvs_commit(%s) failed: %s", key.s, esp_err_to_name(err));
    return false;
  }
  return true;
}

// ═══════════════════════════════════════════════════════════════════
// Phase 7 — retention budget and ring size (v7.7.1.4, PLAN-049)
//   At boot the budget gives each persistent device its ring size from the
//   history partition, the room of the old engine and the priority tiers.
//   A board without PSRAM keeps the ring of 24 slots. NVS keeps the index of every
//   key in internal RAM on every board (both S3 builds leave CONFIG_SPIRAM_USE_MALLOC
//   and CONFIG_NVS_ALLOCATE_CACHE_IN_SPIRAM off); PSRAM only marks the S3 boards.
// ═══════════════════════════════════════════════════════════════════

#if defined(CONFIG_SPIRAM)
static constexpr bool DEV_BUDGET_HAS_PSRAM = true;
#else
static constexpr bool DEV_BUDGET_HAS_PSRAM = false;
#endif
// The ring of a board without PSRAM: R6's ring, whose key RAM .170 kept above its floor (PLAN-049).
static constexpr uint16_t DEV_BUDGET_NO_PSRAM_SLOTS = DEV_PERSIST_PROVISIONAL_SLOTS;
// The largest ring of a board with PSRAM: 15 days of hourly segments (PLAN-049).
static constexpr uint16_t DEV_BUDGET_PSRAM_MAX_SLOTS = 360;
// One NVS page holds 126 entries of 32 bytes (ESP-IDF 5.5: 32-byte entries; the page bitmap of 2 bits for each of 126 entries).
static constexpr uint32_t DEV_NVS_PAGE_ENTRIES = 126;
static constexpr uint32_t DEV_NVS_ENTRY_BYTES = 32;
// Pages that the budget leaves free: the page that NVS keeps for its garbage collection and the page of the guard of 252 free entries.
static constexpr uint32_t DEV_BUDGET_RESERVED_PAGES = 2;
// Shares of the priority tiers in percent: high, normal, low (architecture doc §7.2).
static constexpr uint32_t DEV_TIER_SHARE[3] = {70, 20, 10};

// The entries of one blob: its index entry, the header of its one data chunk, and the data.
static constexpr uint32_t dev_nvs_blob_entries_(uint32_t bytes) {
  return 2 + (bytes + DEV_NVS_ENTRY_BYTES - 1) / DEV_NVS_ENTRY_BYTES;
}

// The pages that n blobs of `entries` entries each need, counted in whole blobs per page. ESP-IDF 5.5 starts a blob of up
// to 400 bytes on a new page when it does not fit in the rest of a page, so such a blob is never split; T4 checks that every
// blob of the budget fits one page. 0 for blobs of 0 entries or of more than one page.
static constexpr uint32_t dev_nvs_pages_for_(uint32_t n, uint32_t entries) {
  return entries == 0 || entries > DEV_NVS_PAGE_ENTRIES ? 0
       : (n + DEV_NVS_PAGE_ENTRIES / entries - 1) / (DEV_NVS_PAGE_ENTRIES / entries);
}

// The segment slots that a history partition of total_entries gives all persistent devices together: its pages less the
// reserved pages, the pages of the old engine's full ring (old_slots blobs of old_blob_bytes, and one page for its meta and
// the namespace), and the pages of the device metas; 0 when nothing is left.
static constexpr uint32_t dev_budget_total_slots_(uint32_t total_entries, uint32_t old_slots, uint32_t old_blob_bytes,
                                                  uint32_t device_count) {
  const uint32_t pages = total_entries / DEV_NVS_PAGE_ENTRIES;
  const uint32_t used = DEV_BUDGET_RESERVED_PAGES + dev_nvs_pages_for_(old_slots, dev_nvs_blob_entries_(old_blob_bytes)) + 1 +
                        dev_nvs_pages_for_(device_count, dev_nvs_blob_entries_(sizeof(DeviceHistoryMeta)));
  return pages > used ? (pages - used) * (DEV_NVS_PAGE_ENTRIES / dev_nvs_blob_entries_(sizeof(DeviceSegment))) : 0;
}

// A priority outside the three tiers counts as low.
static constexpr int dev_tier_of_(uint8_t priority) {
  return priority <= PERSIST_PRIORITY_LOW ? (int) priority : (int) PERSIST_PRIORITY_LOW;
}

// The ring size of persistent device `index` of `count`: its tier's share of total_slots, divided among the devices of that tier;
// the shares of the tiers without a device go to the others in proportion. Capped at DEV_BUDGET_NO_PSRAM_SLOTS without PSRAM,
// at DEV_BUDGET_PSRAM_MAX_SLOTS with it, and at MAX_DEVICE_SLOTS; at least 1. 0 for an index outside 0 .. count - 1.
static constexpr uint16_t dev_budget_slots_(uint32_t total_slots, const PersistPriority *priorities, int count, int index,
                                            bool has_psram) {
  if (priorities == nullptr || index < 0 || index >= count) return 0;
  uint32_t in_tier[3] = {0, 0, 0};
  for (int i = 0; i < count; i++) in_tier[dev_tier_of_(priorities[i])]++;
  uint32_t share_sum = 0;
  for (int t = 0; t < 3; t++) {
    if (in_tier[t] > 0) share_sum += DEV_TIER_SHARE[t];
  }
  const int tier = dev_tier_of_(priorities[index]);
  uint32_t slots = total_slots * DEV_TIER_SHARE[tier] / share_sum / in_tier[tier];
  const uint32_t cap = has_psram ? DEV_BUDGET_PSRAM_MAX_SLOTS : DEV_BUDGET_NO_PSRAM_SLOTS;
  if (slots > cap) slots = cap;
  if (slots > (uint32_t) MAX_DEVICE_SLOTS) slots = MAX_DEVICE_SLOTS;
  return (uint16_t) (slots < 1 ? 1 : slots);
}

// The ring of a meta under a new size `target` (0: no budget, the ring stays). The newest segment stays the one behind
// next_slot, so that the restore reads the newest segments in order. A ring that never wrapped (valid_segments < max_slots
// and next_slot == valid_segments) grows at once, and shrinks at once while its segments fit (when they fill the new ring,
// its cursor wraps to slot 0); a full ring whose cursor is
// at slot 0 grows with its new slots after the newest; a full ring with its cursor elsewhere grows when the cursor comes
// back to slot 0; any other shrink starts a fresh ring of the new size.
struct DevRingPlan {
  uint16_t max_slots;
  uint16_t next_slot;
  uint16_t valid_segments;
  bool fresh;
};

static constexpr DevRingPlan dev_ring_plan_(uint16_t max_slots, uint16_t next_slot, uint16_t valid, uint16_t target) {
  if (target > MAX_DEVICE_SLOTS) target = MAX_DEVICE_SLOTS;
  if (target == 0 || target == max_slots) return {max_slots, next_slot, valid, false};
  const bool never_wrapped = valid < max_slots && next_slot == valid;
  if (target > max_slots) {
    if (never_wrapped) return {target, next_slot, valid, false};
    if (valid == max_slots && next_slot == 0) return {target, max_slots, valid, false};
    return {max_slots, next_slot, valid, false};
  }
  if (never_wrapped && valid <= target) return {target, (uint16_t) (next_slot % target), valid, false};
  return {target, 0, 0, true};
}

// Ring sizes of this boot: 0 until calculate_retention_budget_() ran, and 0 when it could not read the partition, so that each
// ring keeps its size. Written once by restore_all_devices_v2() in register_history_handler(), before the HTTP handler exists;
// read only after that, by the persist path and through dev_budget_get_() by the handler.
static uint16_t g_dev_budget_slots[PERSIST_DEVICE_ARRAY_LEN] = {};
static uint32_t g_dev_budget_total = 0;

static uint16_t dev_budget_get_(int persist_index) {
  return persist_index >= 0 && persist_index < PERSIST_DEVICE_COUNT ? g_dev_budget_slots[persist_index] : 0;
}

static uint32_t dev_budget_total_get_() {
  return g_dev_budget_total;
}

static constexpr const char *dev_tier_name_(uint8_t priority) {
  return priority == PERSIST_PRIORITY_HIGH ? "high" : priority == PERSIST_PRIORITY_NORMAL ? "normal" : "low";
}

// The budget of this boot, from the size of the history partition; one line in the log for each device (plan of record, R8).
static void calculate_retention_budget_() {
  nvs_stats_t stats{};
  esp_err_t err = nvs_get_stats(HISTORY_PARTITION_LABEL, &stats);
  if (err != ESP_OK || stats.total_entries == 0) {
    ESP_LOGE(TAG, "V2 budget: nvs_get_stats(%s) failed: %s; every ring keeps its size", HISTORY_PARTITION_LABEL,
             esp_err_to_name(err));
    return;
  }
  g_dev_budget_total = dev_budget_total_slots_((uint32_t) stats.total_entries, PERSIST_SLOTS, sizeof(SegmentSnapshot),
                                               PERSIST_DEVICE_COUNT);
  for (int i = 0; i < PERSIST_DEVICE_COUNT; i++) {
    g_dev_budget_slots[i] = dev_budget_slots_(g_dev_budget_total, PERSIST_PRIORITIES, PERSIST_DEVICE_COUNT, i,
                                              DEV_BUDGET_HAS_PSRAM);
    ESP_LOGI(TAG, "V2 budget %s: tier %s, %u slots (%u for all devices, psram %s)", PERSIST_DEVICE_IDS[i],
             dev_tier_name_(PERSIST_PRIORITIES[i]), (unsigned) g_dev_budget_slots[i], (unsigned) g_dev_budget_total,
             DEV_BUDGET_HAS_PSRAM ? "yes" : "no");
  }
}

// The layout mark of a device: FNV-1a over the keys of its metrics with a history buffer, in order, each key followed by a
// 0 byte, folded to 16 bits; never 0. It rides in the meta's field `reserved`, where 0 marks a meta of v7.7.1.3, written with
// the layout of this firmware (PLAN-049). 0 for an index outside devices[].
static uint16_t dev_layout_mark_(int device_index) {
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
  const uint16_t mark = (uint16_t) ((hash >> 16) ^ (hash & 0xFFFFu));
  return mark == 0 ? 1 : mark;
}

// A ring that this writer can leave behind: full (valid_segments == max_slots, any cursor), or partial with its cursor at
// valid_segments (it starts at slot 0 and has not wrapped). Every ring that dev_ring_plan_() returns is one of them.
static constexpr bool dev_ring_consistent_(uint16_t max_slots, uint16_t next_slot, uint16_t valid) {
  return max_slots >= 1 && max_slots <= MAX_DEVICE_SLOTS && next_slot < max_slots && valid <= max_slots &&
         (valid == max_slots || next_slot == valid);
}

// A meta whose ring v7.7.1.4 started fresh carries this bit in reserved_tail[0]: every segment of its ring carries the
// meta's layout mark in its header's field `reserved`, so the restore refuses a segment of mark 0, which v7.7.1.3 wrote.
// A ring that v7.7.1.3 started keeps the bit 0 and the segments of mark 0 that its old writer left (PLAN-049).
static constexpr uint8_t DEV_META_MARKED_RING = 0x01;

// What the boot restore saw of the ring of a device, for its write path: the newest point of the segments that it took
// (0: none), and whether it took the segment at the meta's cursor whose newest point is newer than the meta's
// last_persist_epoch: a write whose meta write did not happen (in a ring of v7.7.1.3 after a clock that went back, another
// slot may be newer still; in a full ring of v7.7.1.3 after a clock that ran ahead, it may be the ring's oldest write, which
// is then kept, and the next write replaces the slot after it, whatever its epoch). Written by restore_all_devices_v2() at
// boot and, when a meta write after its segment fails, by the persist path, which clears it after its next committed meta
// and when the device has no meta (a partition erased without a restart); read only by the persist path, which runs on one
// task after the boot restore.
struct DevRingSeen {
  uint32_t newest_epoch = 0;
  uint16_t cursor_slot = 0;
  bool cursor_newest = false;
};
static DevRingSeen g_dev_ring_seen[PERSIST_DEVICE_ARRAY_LEN] = {};

static void dev_ring_seen_put_(int persist_index, uint16_t cursor_slot, uint32_t newest_epoch, bool cursor_newest) {
  if (persist_index < 0 || persist_index >= PERSIST_DEVICE_COUNT) return;
  g_dev_ring_seen[persist_index].newest_epoch = newest_epoch;
  g_dev_ring_seen[persist_index].cursor_slot = cursor_slot;
  g_dev_ring_seen[persist_index].cursor_newest = cursor_newest;
}

// A device whose boot restore could not read its ring holds its writes until a successful recheck or removal of its meta: a failed meta read, a first
// read that failed for another reason than a missing key or a blob of another size, of the cursor slot or of any slot of a
// ring of v7.7.1.3, or a failed allocation or open. The write path then knows neither a segment whose meta write did not
// happen nor the ring's newest point, so a write could replace that segment or go behind that point (third re-audit, H5).
// Written at boot and by the persist path, which runs on one task after boot.
static bool g_dev_ring_held[PERSIST_DEVICE_ARRAY_LEN] = {};

static void dev_ring_hold_put_(int persist_index, bool held) {
  if (persist_index < 0 || persist_index >= PERSIST_DEVICE_COUNT) return;
  g_dev_ring_held[persist_index] = held;
}

static bool dev_ring_held_(int persist_index) {
  return persist_index >= 0 && persist_index < PERSIST_DEVICE_COUNT && g_dev_ring_held[persist_index];
}

// The newest point of a segment, at any position of its rows: a clock that went back leaves a row out of order, so its
// last point, and the header's last_epoch, need not be its newest. The last persisted epoch of a device is the newest
// point of its newest write (PLAN-049, decision 12). 0 for a segment without a point.
static uint32_t dev_segment_newest_(const DeviceSegment &seg) {
  uint32_t newest = 0;
  for (int k = 0; k < MAX_PERSIST_METRICS; k++) {
    const int n = seg.counts[k] < PERSIST_POINTS_PER_SEGMENT ? seg.counts[k] : PERSIST_POINTS_PER_SEGMENT;
    for (int p = 0; p < n; p++) {
      if (seg.data[k][p].epoch > newest) newest = seg.data[k][p].epoch;
    }
  }
  return newest;
}

// The meta that the next write of a device uses. `loaded` is true for a meta of this device that load_device_meta_() read.
// The ring of such a meta with this device's metric count, points and layout, and a consistent ring, first takes in a
// segment at its cursor that is newer than the meta and that the restore used (dev_ring_seen_put_()): the cursor moves past
// it and the count grows by one, as the meta write that did not happen would have left them, so that the next write neither
// overwrites that segment nor leaves it behind a moved cursor. Its last_persist_epoch rises to the newest point that the
// restore saw, also for a ring of v7.7.1.3, whose writer let that epoch go back after a clock that went back. Then the ring
// follows dev_ring_plan_() for the budget of this boot. Otherwise, and when the plan says fresh, a fresh ring of the budget
// (24 slots without a budget) starts at slot 0, with DEV_META_MARKED_RING; it keeps the old meta's last_persist_epoch
// (raised as above when the restore used the old ring), and the write path never lowers that epoch (a segment whose newest
// point is not newer is a dedup), so the restore never takes a segment of the old ring for a new one. Both carry the layout mark.
// Returns true when the ring differs from the loaded meta's (a segment taken in, another size, cursor or count, or a fresh
// ring): the write path saves such a meta before the segment of its first slot. Without a meta (`loaded` false: none yet,
// or a partition that clear_persisted_history_() erased without a restart), what the restore saw belongs to no ring now and
// is cleared, so that a later write neither raises the epoch to it nor takes in a slot that is gone.
static bool dev_prepare_meta_(int persist_index, int device_index, uint8_t metric_count, bool loaded, DeviceHistoryMeta *meta) {
  if (meta == nullptr || persist_index < 0 || persist_index >= PERSIST_DEVICE_COUNT) return false;
  if (!loaded) dev_ring_seen_put_(persist_index, 0, 0, false);
  const uint16_t mark = dev_layout_mark_(device_index);
  const uint16_t target = dev_budget_get_(persist_index);
  const DevRingSeen seen = g_dev_ring_seen[persist_index];
  if (loaded && meta->metric_count == metric_count && meta->points_per_segment == PERSIST_POINTS_PER_SEGMENT &&
      (meta->reserved == 0 || meta->reserved == mark) &&
      dev_ring_consistent_(meta->max_slots, meta->next_slot, meta->valid_segments)) {
    const bool taken_in = seen.cursor_newest && seen.cursor_slot == meta->next_slot &&
                          seen.newest_epoch > meta->last_persist_epoch;
    if (taken_in) {
      meta->last_written_slot = meta->next_slot;
      meta->next_slot = dev_ring_next_(meta->next_slot, meta->max_slots);
      meta->valid_segments = dev_ring_valid_(meta->valid_segments, meta->max_slots);
    }
    if (seen.newest_epoch > meta->last_persist_epoch) meta->last_persist_epoch = seen.newest_epoch;
    const DevRingPlan plan = dev_ring_plan_(meta->max_slots, meta->next_slot, meta->valid_segments, target);
    if (!plan.fresh) {
      const bool reshaped = taken_in || plan.max_slots != meta->max_slots || plan.next_slot != meta->next_slot ||
                            plan.valid_segments != meta->valid_segments;
      meta->max_slots = plan.max_slots;
      meta->next_slot = plan.next_slot;
      meta->valid_segments = plan.valid_segments;
      meta->reserved = mark;
      return reshaped;
    }
  }
  const uint32_t kept_epoch = loaded ? meta->last_persist_epoch : 0;
  *meta = DeviceHistoryMeta();
  meta->metric_count = metric_count;
  meta->points_per_segment = PERSIST_POINTS_PER_SEGMENT;
  meta->max_slots = target != 0 ? target : DEV_PERSIST_PROVISIONAL_SLOTS;
  meta->reserved = mark;
  meta->reserved_tail[0] = DEV_META_MARKED_RING;
  meta->last_persist_epoch = kept_epoch;
  std::strncpy(meta->device_id, PERSIST_DEVICE_IDS[persist_index], DEVICE_ID_MAX_LEN);
  meta->device_id[DEVICE_ID_MAX_LEN] = '\0';
  return true;
}

static bool dev_ring_recheck_(nvs_handle_t handle, int persist_index, DeviceSegment *seg);

static uint8_t persist_device_segment_(nvs_handle_t handle, int persist_index, uint32_t saved_at_epoch, DeviceSegment *seg) {
  if (persist_index < 0 || persist_index >= PERSIST_DEVICE_COUNT) return DEV_PERSIST_ERROR;
  const char *id = PERSIST_DEVICE_IDS[persist_index];
  const uint8_t metric_count = PERSIST_METRIC_COUNTS[persist_index];
  DevicePersistStatus status = dev_persist_status_get_(persist_index);
  DeviceHistoryMeta meta;
  auto publish_meta = [&status](const DeviceHistoryMeta &committed) {
    status.valid_segments = committed.valid_segments;
    status.next_slot = committed.next_slot;
    status.last_persist_epoch = committed.last_persist_epoch;
  };
  uint8_t result = DEV_PERSIST_ERROR;
  do {
    int device_index = find_device_index_(id);
    if (device_index < 0) {
      result = DEV_PERSIST_MISSING;
      break;
    }
    int points = build_device_segment_(device_index, metric_count, saved_at_epoch, seg);
    if (points < 0) break;
    const bool held = dev_ring_held_(persist_index);
    if (!held && (points == 0 || seg->header.last_epoch == 0)) {
      result = DEV_PERSIST_EMPTY;
      break;
    }
    int loaded = load_device_meta_(handle, id, &meta);
    if (loaded < 0) break;
    if (loaded == 1 && std::strncmp(meta.device_id, id, sizeof(meta.device_id)) != 0) {
      result = DEV_PERSIST_COLLISION;
      break;
    }
    if (loaded == 1) publish_meta(meta);
    else publish_meta(DeviceHistoryMeta());
    if (held) {
      size_t size = 0;
      if (loaded == 0 && nvs_get_blob(handle, device_meta_key_(id).s, nullptr, &size) == ESP_ERR_NVS_NOT_FOUND) {
        dev_ring_hold_put_(persist_index, false);
        dev_ring_seen_put_(persist_index, 0, 0, false);
      } else if (!dev_ring_recheck_(handle, persist_index, seg)) {
        break;
      }
      ESP_LOGI(TAG, "V2 persist %s: write hold ended", id);
      points = build_device_segment_(device_index, metric_count, saved_at_epoch, seg);
      if (points < 0) break;
      if (points == 0 || seg->header.last_epoch == 0) {
        result = DEV_PERSIST_EMPTY;
        break;
      }
    }
    const bool reshaped = dev_prepare_meta_(persist_index, device_index, metric_count, loaded == 1, &meta);
    seg->header.reserved = meta.reserved;  // the layout mark, which the restore checks (PLAN-049)
    // The newest point, at any position of a row, is persisted already, or is older (a clock that went back):
    // last_persist_epoch never goes back, which the boot restore relies on (PLAN-049, decision 12).
    if (dev_segment_newest_(*seg) <= meta.last_persist_epoch) {
      result = DEV_PERSIST_DEDUP;
      break;
    }
    nvs_stats_t stats{};
    if (nvs_get_stats(HISTORY_PARTITION_LABEL, &stats) != ESP_OK) {
      ESP_LOGE(TAG, "V2 nvs_get_stats(%s) failed", HISTORY_PARTITION_LABEL);
      break;
    }
    if (stats.free_entries < DEV_PERSIST_MIN_FREE_ENTRIES) {
      result = DEV_PERSIST_NVS_LOW;
      break;
    }
    // A ring of a new size, cursor or count, or a fresh ring, is saved before the segment of its first slot: a restart
    // between the two writes then finds that segment at the saved cursor (PLAN-049).
    if (reshaped) {
      if (!save_device_meta_(handle, id, meta)) break;
      publish_meta(meta);
    }
    uint16_t slot = meta.next_slot < meta.max_slots ? meta.next_slot : 0;
    const NvsKey key = device_segment_key_(id, slot);
    esp_err_t err = nvs_set_blob(handle, key.s, seg, sizeof(*seg));
    if (err != ESP_OK) {
      ESP_LOGE(TAG, "V2 nvs_set_blob(%s) failed: %s", key.s, esp_err_to_name(err));
      break;
    }
    DeviceHistoryMeta written = meta;
    written.last_written_slot = slot;
    written.next_slot = dev_ring_next_(slot, meta.max_slots);
    written.valid_segments = dev_ring_valid_(meta.valid_segments, meta.max_slots);
    written.last_persist_epoch = dev_segment_newest_(*seg);  // its newest point, not its last (PLAN-049, decision 12)
    if (!save_device_meta_(handle, id, written)) {
      // The segment is in its slot and its meta write failed: the next write takes it into the ring (PLAN-049).
      dev_ring_seen_put_(persist_index, slot, written.last_persist_epoch, true);
      break;
    }
    dev_ring_seen_put_(persist_index, 0, 0, false);  // the meta holds the ring now: nothing is left to take in
    publish_meta(written);
    result = DEV_PERSIST_OK;
  } while (false);

  status.last_result = result;
  if (result == DEV_PERSIST_OK) status.writes_ok++;
  else if (result == DEV_PERSIST_DEDUP || result == DEV_PERSIST_EMPTY || result == DEV_PERSIST_NVS_LOW) status.writes_skipped++;
  else status.writes_failed++;
  dev_persist_status_put_(persist_index, status);
  if (result != DEV_PERSIST_OK && result != DEV_PERSIST_DEDUP) {
    ESP_LOGW(TAG, "V2 persist %s: %s", id, dev_persist_result_name_(result));
  }
  return result;
}

static void persist_all_devices_v2(uint32_t saved_at_epoch = 0) {
  if (PERSIST_DEVICE_COUNT == 0) return;
  DeviceSegment *seg = new (std::nothrow) DeviceSegment();
  nvs_handle_t handle;
  esp_err_t err = ESP_FAIL;
  if (seg != nullptr) {
    err = nvs_open_from_partition(HISTORY_PARTITION_LABEL, HISTORY_NAMESPACE, NVS_READWRITE, &handle);
  }
  if (seg == nullptr || err != ESP_OK) {
    for (int i = 0; i < PERSIST_DEVICE_COUNT; i++) {
      DevicePersistStatus status = dev_persist_status_get_(i);
      status.last_result = DEV_PERSIST_ERROR;
      status.writes_failed++;
      dev_persist_status_put_(i, status);
    }
    ESP_LOGE(TAG, "V2 persist allocation or open failed: %s", esp_err_to_name(err));
    delete seg;
    return;
  }
  unsigned written = 0;
  unsigned skipped = 0;
  unsigned failed = 0;
  for (int i = 0; i < PERSIST_DEVICE_COUNT; i++) {
    maybe_yield_nvs_scan_(i);
    uint8_t result = persist_device_segment_(handle, i, saved_at_epoch, seg);
    if (result == DEV_PERSIST_OK) written++;
    else if (result == DEV_PERSIST_DEDUP || result == DEV_PERSIST_EMPTY || result == DEV_PERSIST_NVS_LOW) skipped++;
    else failed++;
  }
  nvs_close(handle);
  delete seg;
  ESP_LOGI(TAG, "V2 persist: %u written, %u skipped, %u failed", written, skipped, failed);
}

// ── Phase 7 compile-time test of the write path (v7.7.1.3): a supplied test; do not change it ──
static_assert(dev_ring_next_(0, 24) == 1, "the cursor moves to the next slot");
static_assert(dev_ring_next_(22, 24) == 23, "the cursor moves to the last slot");
static_assert(dev_ring_next_(23, 24) == 0, "the cursor wraps after the last slot");
static_assert(dev_ring_next_(30, 24) == 0, "a cursor outside the ring restarts at 0");
static_assert(dev_ring_next_(0, 1) == 0, "a ring of one slot stays at 0");
static_assert(dev_ring_next_(5, 0) == 0, "a ring of no slot stays at 0");
static_assert(dev_ring_valid_(0, 24) == 1, "one more valid segment");
static_assert(dev_ring_valid_(23, 24) == 24, "the ring becomes full");
static_assert(dev_ring_valid_(24, 24) == 24, "valid_segments stops at max_slots");
static_assert(dev_ring_valid_(30, 24) == 24, "valid_segments never passes max_slots");
static_assert(dev_ring_valid_(0, 0) == 0, "a ring of no slot has no valid segment");
static_assert(DEV_PERSIST_PROVISIONAL_SLOTS >= 1 && DEV_PERSIST_PROVISIONAL_SLOTS <= MAX_DEVICE_SLOTS, "the ring fits the 3-hex-digit slot suffix");
static_assert(dev_persist_result_name_(DEV_PERSIST_OK)[0] == 'o' && dev_persist_result_name_(DEV_PERSIST_NVS_LOW)[0] == 'n', "result names");
static_assert(dev_persist_result_name_(200)[0] == 'u', "an unknown result has a name");

// ═══════════════════════════════════════════════════════════════════
// Phase 7 — per-device boot restore (v7.7.2.1, PLAN-068)
//   Compare the ring with the old engine's RAM before replacing the device's rows.
//   When the ring is empty or held, keep the rows already in RAM. This never writes NVS.
// ═══════════════════════════════════════════════════════════════════

// The result of the boot restore of one device.
enum DevRestoreResult : uint8_t {
  DEV_RESTORE_PENDING = 0,    // no restore since the boot
  DEV_RESTORE_FILLED = 1,     // the ring supplied this device's RAM
  DEV_RESTORE_COMPARED = 2,   // result used by v7.7.1.4
  DEV_RESTORE_EMPTY = 3,      // no meta, or no valid segment
  DEV_RESTORE_MISSING = 4,    // the id is not in devices[]
  DEV_RESTORE_COLLISION = 5,  // the meta blob of the key holds another device id
  DEV_RESTORE_LAYOUT = 6,     // the meta's metric count, points or layout mark differ from this firmware: nothing read
  DEV_RESTORE_INVALID = 7,    // the meta's ring fields are out of range: nothing read
  DEV_RESTORE_ERROR = 8,      // an allocation, the open or the read of the meta failed
};

static constexpr const char *dev_restore_result_name_(uint8_t result) {
  return result == DEV_RESTORE_PENDING ? "pending"
       : result == DEV_RESTORE_FILLED ? "filled"
       : result == DEV_RESTORE_COMPARED ? "compared"
       : result == DEV_RESTORE_EMPTY ? "empty"
       : result == DEV_RESTORE_MISSING ? "missing"
       : result == DEV_RESTORE_COLLISION ? "collision"
       : result == DEV_RESTORE_LAYOUT ? "layout"
       : result == DEV_RESTORE_INVALID ? "invalid"
       : result == DEV_RESTORE_ERROR ? "error" : "unknown";
}

enum DevRamSource : uint8_t { DEV_RAM_NONE = 0, DEV_RAM_V2 = 1, DEV_RAM_OLD = 2 };

static constexpr const char *dev_ram_source_name_(uint8_t source) {
  return source == DEV_RAM_V2 ? "v2" : source == DEV_RAM_OLD ? "old" : "none";
}

// What the boot restore found for one device. Written once by restore_all_devices_v2() in register_history_handler(), before
// the HTTP handler exists; read only after that, through dev_restore_get_().
struct DeviceRestoreReport {
  uint32_t newest_epoch = 0;      // the newest point taken from the ring
  uint32_t old_newest_epoch = 0;  // the newest point that the old engine restored, at any position
  uint16_t points = 0;            // points kept from the ring
  uint16_t old_points = 0;        // the points that the old engine restored for the device
  uint16_t common = 0;            // compared positions across the rows, including unmatched points
  uint16_t matched = 0;           // positions with the same epoch and value
  uint16_t segments_used = 0;     // valid segments taken, at most RAM_SEGMENTS
  uint16_t segments_rejected = 0; // segments read and refused: format, counts or epochs, or a read that failed
  uint16_t meta_max_slots = 0;    // the ring size in the meta at boot
  uint8_t result = DEV_RESTORE_PENDING;
  uint8_t ram_source = DEV_RAM_NONE;
};
static DeviceRestoreReport g_dev_restore[PERSIST_DEVICE_ARRAY_LEN] = {};

static DeviceRestoreReport dev_restore_get_(int persist_index) {
  return persist_index >= 0 && persist_index < PERSIST_DEVICE_COUNT ? g_dev_restore[persist_index] : DeviceRestoreReport();
}

// A segment of the ring of a device with metric_count metrics: this format, metric_count rows of at most
// PERSIST_POINTS_PER_SEGMENT points and no other row, at least one point, no point of epoch 0; first_epoch the oldest of the
// rows' first points and last_epoch the newest of the rows' last points, as build_device_segment_() sets them. The writer
// copies a row in the order of its points, which a clock that went back leaves out of order, at any position of the row:
// so a point may lie outside first_epoch and last_epoch, and first_epoch may be after last_epoch. The layout mark `mark`
// in the header, or 0 (a segment of v7.7.1.3) when `unmarked_ok`.
static bool dev_segment_valid_(const DeviceSegment &seg, uint8_t metric_count, uint16_t mark, bool unmarked_ok) {
  if (seg.header.magic != DEV_HIST_MAGIC || seg.header.version != DEV_HIST_VERSION ||
      seg.header.metric_count != metric_count || seg.header.points_per_segment != PERSIST_POINTS_PER_SEGMENT ||
      (seg.header.reserved != mark && !(unmarked_ok && seg.header.reserved == 0))) {
    return false;
  }
  int total = 0;
  uint32_t first = 0;
  uint32_t last = 0;
  for (int k = 0; k < MAX_PERSIST_METRICS; k++) {
    const int n = seg.counts[k];
    if (n > PERSIST_POINTS_PER_SEGMENT || (k >= metric_count && n != 0)) return false;
    for (int p = 0; p < n; p++) {
      if (seg.data[k][p].epoch == 0) return false;
    }
    if (n > 0) {
      if (first == 0 || seg.data[k][0].epoch < first) first = seg.data[k][0].epoch;
      if (seg.data[k][n - 1].epoch > last) last = seg.data[k][n - 1].epoch;
    }
    total += n;
  }
  return total > 0 && seg.header.first_epoch == first && seg.header.last_epoch == last;
}

// The history buffer of row k of a device: its k-th metric with a history buffer (as the write path), or nullptr.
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

static uint32_t dev_buffer_newest_(const HistoryBuffer *history) {
  if (history == nullptr) return 0;
  uint32_t newest = 0;
  for (int i = 0; i < history->count(); i++) {
    const uint32_t epoch = history->at_logical(i).epoch;
    if (epoch > newest) newest = epoch;
  }
  return newest;
}

static HistEntry dev_next_kept_point_(const HistoryBuffer &row, int &index, uint32_t &newest, uint32_t since) {
  while (index < row.count()) {
    const HistEntry point = row.at_logical(index++);
    if (point.epoch <= newest) continue;
    newest = point.epoch;
    if (point.epoch >= since) return point;
  }
  return {0, NAN};
}

static void dev_compare_rows_(const HistoryBuffer &old, const HistoryBuffer &ring, DeviceRestoreReport &report) {
  int old_index = 0;
  uint32_t old_newest = 0;
  HistEntry old_point = dev_next_kept_point_(old, old_index, old_newest, 0);
  if (old_point.epoch == 0) return;
  int ring_index = 0;
  uint32_t ring_newest = 0;
  HistEntry ring_point = dev_next_kept_point_(ring, ring_index, ring_newest, 0);
  const uint32_t since = old_point.epoch > ring_point.epoch ? old_point.epoch : ring_point.epoch;
  if (old_point.epoch < since) old_point = dev_next_kept_point_(old, old_index, old_newest, since);
  if (ring_point.epoch != 0 && ring_point.epoch < since) {
    ring_point = dev_next_kept_point_(ring, ring_index, ring_newest, since);
  }
  while (old_point.epoch != 0 || ring_point.epoch != 0) {
    report.common++;
    if (old_point.epoch != 0 && old_point.epoch == ring_point.epoch &&
        (old_point.value == ring_point.value || (std::isnan(old_point.value) && std::isnan(ring_point.value)))) {
      report.matched++;
    }
    old_point = dev_next_kept_point_(old, old_index, old_newest, since);
    ring_point = dev_next_kept_point_(ring, ring_index, ring_newest, since);
  }
}

static uint8_t dev_fallback_ram_source_(int persist_index) {
  const int device_index = find_device_index_(PERSIST_DEVICE_IDS[persist_index]);
  for (int k = 0; k < PERSIST_METRIC_COUNTS[persist_index]; k++) {
    const HistoryBuffer *row = dev_row_buffer_(device_index, k);
    if (row != nullptr && row->count() > 0) return DEV_RAM_OLD;
  }
  return DEV_RAM_NONE;
}

// One slot of the ring that the restore takes: its slot, its place in the order of the ring's writes (0 the oldest), and its
// segment's first_epoch and last_epoch as the header holds them.
struct DevRestoreSlot {
  uint32_t first_epoch;
  uint32_t last_epoch;
  uint16_t slot;
  uint16_t order;
};

// Restores one persistent device, as the comment of this section says, with the one segment buffer seg; fills *report.
// The segments read: the min(valid_segments, RAM_SEGMENTS) slots behind next_slot, newest first, and next_slot itself when
// it is not one of them. "Newer" compares a segment's newest point, at any position of its rows (dev_segment_newest_()),
// with the meta's last_persist_epoch, which the write path sets to that newest point. A segment at next_slot that is newer
// is the segment of a write whose meta write did not happen (or, in a full ring of v7.7.1.3 after a clock that ran ahead,
// the ring's oldest write), and is taken; whether the restore took it is decided here, before any segment is trimmed, and
// goes to the write path, which takes it into the ring. Any other blob at next_slot outside the window, valid or not,
// lies outside the ring and is skipped. Any other slot of a ring that v7.7.1.4 wrote must not be newer; a meta of v7.7.1.3
// (mark 0) owns every slot of its window, because its writer let last_persist_epoch go back after a clock that went back.
// Every segment carries the meta's layout mark, or 0 in a ring that v7.7.1.3 started (DEV_META_MARKED_RING). The meta's ring
// must be one that the write path leaves behind (dev_ring_consistent_()); the write path saves a meta of a new size before
// the segment of its first slot. The taken segments are ordered as the ring's writes were, oldest first: by their place
// behind the cursor, the segment at the cursor first when it is the ring's oldest and last when it is the newer one; not by
// their epochs, because a clock that went back leaves a segment whose newest point is new and whose last point is old, and
// ordered by that last point it would hide the points of the writes before it. None is dropped for its epochs: after a clock
// that went back, the sampling times repeat, and v7.7.1.3 writes a segment of the same first and last epoch with other
// values; the newest RAM_SEGMENTS writes remain. Row k of a segment
// goes to the k-th scratch row; a point goes in only when its epoch is newer than that row's newest point.
// With scratch rows, compare the resulting series with the old engine's RAM and replace RAM when the ring was read
// without a hold. A recheck passes no scratch rows and reads the same window without changing RAM.
// The newest point of the taken segments,
// and whether the newer segment at the cursor was taken, go to the write path (dev_ring_seen_put_()). A failed meta read,
// or a first read that fails for another reason than a missing key or a blob of another size, of the cursor slot or of any
// slot of a ring of v7.7.1.3, holds the device's writes (dev_ring_hold_put_()) and is counted as
// refused: that slot may hold a segment whose meta write did not happen, or the ring's newest point; another slot of a
// ring of v7.7.1.4 cannot raise the last persisted epoch, since a newer one is refused. Reads: at most 2 × (RAM_SEGMENTS + 1).
static void restore_device_v2_(nvs_handle_t handle, int persist_index, DeviceSegment *seg, DeviceRestoreReport *report,
                               int *reads, HistoryBuffer *scratch) {
  if (report == nullptr || reads == nullptr) return;
  *report = DeviceRestoreReport();
  dev_ring_hold_put_(persist_index, seg == nullptr);
  if (seg == nullptr || persist_index < 0 || persist_index >= PERSIST_DEVICE_COUNT) {
    report->result = DEV_RESTORE_ERROR;
    return;
  }
  dev_ring_seen_put_(persist_index, 0, 0, false);
  const char *id = PERSIST_DEVICE_IDS[persist_index];
  const uint8_t metric_count = PERSIST_METRIC_COUNTS[persist_index];
  const int device_index = find_device_index_(id);
  if (device_index < 0) {
    report->result = DEV_RESTORE_MISSING;
    return;
  }
  DeviceHistoryMeta meta;
  const int loaded = load_device_meta_(handle, id, &meta);
  if (loaded < 0) {
    dev_ring_hold_put_(persist_index, true);
    report->result = DEV_RESTORE_ERROR;
    return;
  }
  if (loaded == 0) {
    report->result = DEV_RESTORE_EMPTY;
    return;
  }
  if (std::strncmp(meta.device_id, id, sizeof(meta.device_id)) != 0) {
    report->result = DEV_RESTORE_COLLISION;
    return;
  }
  report->meta_max_slots = meta.max_slots;
  if (meta.metric_count != metric_count || meta.points_per_segment != PERSIST_POINTS_PER_SEGMENT ||
      (meta.reserved != 0 && meta.reserved != dev_layout_mark_(device_index)) ||
      dev_row_buffer_(device_index, metric_count - 1) == nullptr) {
    report->result = DEV_RESTORE_LAYOUT;
    return;
  }
  if (!dev_ring_consistent_(meta.max_slots, meta.next_slot, meta.valid_segments)) {
    report->result = DEV_RESTORE_INVALID;
    return;
  }
  const uint16_t mark = dev_layout_mark_(device_index);
  const bool unmarked_ok = (meta.reserved_tail[0] & DEV_META_MARKED_RING) == 0;

  DevRestoreSlot taken[RAM_SEGMENTS + 1] = {};
  int count = 0;
  uint32_t seen_newest = 0;
  bool cursor_newest = false;
  const int window = meta.valid_segments < RAM_SEGMENTS ? meta.valid_segments : RAM_SEGMENTS;
  const bool cursor_in_window = window == meta.max_slots;
  for (int j = cursor_in_window ? 1 : 0; j <= window; j++) {
    const uint16_t slot = (uint16_t) ((meta.next_slot + meta.max_slots - j) % meta.max_slots);
    const NvsKey key = device_segment_key_(id, slot);
    maybe_yield_nvs_scan_(++*reads);
    size_t size = sizeof(DeviceSegment);
    esp_err_t err = nvs_get_blob(handle, key.s, seg, &size);
    if (err != ESP_OK && err != ESP_ERR_NVS_NOT_FOUND && err != ESP_ERR_NVS_INVALID_LENGTH &&
        (slot == meta.next_slot || meta.reserved == 0)) {
      ESP_LOGW(TAG, "V2 restore %s: reading %s failed (%s): writes held", id, key.s, esp_err_to_name(err));
      dev_ring_hold_put_(persist_index, true);
      if (j == 0) report->segments_rejected++;   // the window's own slots are counted below
    }
    const bool valid = err == ESP_OK && size == sizeof(DeviceSegment) && dev_segment_valid_(*seg, metric_count, mark, unmarked_ok);
    if (!valid && j == 0) continue;
    if (!valid) {
      report->segments_rejected++;
      continue;
    }
    const uint32_t newest = dev_segment_newest_(*seg);
    const bool newer = newest > meta.last_persist_epoch;
    if (j == 0 && !newer) continue;
    if (newer && slot != meta.next_slot && meta.reserved != 0) {
      report->segments_rejected++;
      continue;
    }
    if (newer && slot == meta.next_slot) cursor_newest = true;
    if (newest > seen_newest) seen_newest = newest;
    taken[count].first_epoch = seg->header.first_epoch;
    taken[count].last_epoch = seg->header.last_epoch;
    taken[count].slot = slot;
    // The order of the writes: slot next_slot - j is the j-th newest (0 the oldest of the window); the newer segment at the
    // cursor is the last write.
    taken[count].order = (uint16_t) (newer && slot == meta.next_slot ? window + 1 : window - j);
    count++;
  }
  for (int a = 1; a < count; a++) {
    const DevRestoreSlot item = taken[a];
    int b = a - 1;
    while (b >= 0 && taken[b].order > item.order) {
      taken[b + 1] = taken[b];
      b--;
    }
    taken[b + 1] = item;
  }
  const int first = count > RAM_SEGMENTS ? count - RAM_SEGMENTS : 0;
  dev_ring_seen_put_(persist_index, meta.next_slot, seen_newest, cursor_newest);

  uint32_t row_newest[MAX_PERSIST_METRICS] = {};
  if (scratch != nullptr) {
    for (int k = 0; k < metric_count; k++) scratch[k].clear();
  }
  for (int a = first; a < count; a++) {
    const NvsKey key = device_segment_key_(id, taken[a].slot);
    maybe_yield_nvs_scan_(++*reads);
    size_t size = sizeof(DeviceSegment);
    if (nvs_get_blob(handle, key.s, seg, &size) != ESP_OK || size != sizeof(DeviceSegment) ||
        !dev_segment_valid_(*seg, metric_count, mark, unmarked_ok) || seg->header.first_epoch != taken[a].first_epoch ||
        seg->header.last_epoch != taken[a].last_epoch) {
      report->segments_rejected++;
      continue;
    }
    report->segments_used++;
    if (scratch == nullptr) continue;
    for (int k = 0; k < metric_count; k++) {
      for (int p = 0; p < seg->counts[k]; p++) {
        const HistEntry &entry = seg->data[k][p];
        if (entry.epoch <= row_newest[k]) continue;
        scratch[k].add(entry.epoch, entry.value);
        row_newest[k] = entry.epoch;
        report->points++;
        if (entry.epoch > report->newest_epoch) report->newest_epoch = entry.epoch;
      }
    }
  }
  if (scratch != nullptr && device_index < NUM_SENSORS) {
    for (int k = 0; k < metric_count; k++) {
      const HistoryBuffer &old = *dev_row_buffer_(device_index, k);
      report->old_points += (uint16_t) old.count();
      const uint32_t newest = dev_buffer_newest_(&old);
      if (newest > report->old_newest_epoch) report->old_newest_epoch = newest;
      if (report->segments_used != 0) dev_compare_rows_(old, scratch[k], *report);
    }
  }
  if (report->segments_used == 0) {
    report->result = DEV_RESTORE_EMPTY;
    return;
  }
  if (dev_ring_held_(persist_index)) {
    report->result = DEV_RESTORE_ERROR;
    return;
  }
  if (scratch != nullptr) {
    for (int k = 0; k < metric_count; k++) {
      HistoryBuffer *history = dev_row_buffer_(device_index, k);
      history->clear();
      for (int i = 0; i < scratch[k].count(); i++) {
        const HistEntry entry = scratch[k].at_logical(i);
        history->add(entry.epoch, entry.value);
      }
    }
    report->ram_source = DEV_RAM_V2;
  }
  report->result = DEV_RESTORE_FILLED;
}

static bool dev_ring_recheck_(nvs_handle_t handle, int persist_index, DeviceSegment *seg) {
  DeviceRestoreReport report;
  int reads = 0;
  restore_device_v2_(handle, persist_index, seg, &report, &reads, nullptr);
  const bool valid = report.result == DEV_RESTORE_FILLED ||
                     (report.result == DEV_RESTORE_EMPTY && report.meta_max_slots != 0);
  if (!valid) dev_ring_hold_put_(persist_index, true);
  return !dev_ring_held_(persist_index);
}

// The boot restore of the per-device engine: the budget of this boot, then every persistent device in order. It opens the
// history partition read-only with nvs_open_from_partition() and never initializes, erases or writes it: the old engine's
// restore, which runs first, owns that. Called once, from register_history_handler(), after restore_from_nvs().
static void restore_all_devices_v2() {
  calculate_retention_budget_();
  if (PERSIST_DEVICE_COUNT == 0) return;
  DeviceSegment *seg = new (std::nothrow) DeviceSegment();
  HistoryBuffer *scratch = seg == nullptr ? nullptr : new (std::nothrow) HistoryBuffer[MAX_PERSIST_METRICS];
  nvs_handle_t handle;
  esp_err_t err = ESP_FAIL;
  if (scratch != nullptr) {
    err = nvs_open_from_partition(HISTORY_PARTITION_LABEL, HISTORY_NAMESPACE, NVS_READONLY, &handle);
  }
  if (scratch == nullptr || err != ESP_OK) {
    // A partition without the namespace has had no write yet: every ring is empty. A failed allocation or open is an error,
    // which holds every device's writes until a later check clears the hold.
    const uint8_t result = scratch != nullptr && err == ESP_ERR_NVS_NOT_FOUND ? DEV_RESTORE_EMPTY : DEV_RESTORE_ERROR;
    for (int i = 0; i < PERSIST_DEVICE_COUNT; i++) {
      g_dev_restore[i] = DeviceRestoreReport();
      g_dev_restore[i].result = result;
      g_dev_restore[i].ram_source = dev_fallback_ram_source_(i);
      dev_ring_hold_put_(i, result == DEV_RESTORE_ERROR);
    }
    ESP_LOGW(TAG, "V2 restore: %s", scratch == nullptr ? "allocation failed" : esp_err_to_name(err));
    delete[] scratch;
    delete seg;
    return;
  }
  int reads = 0;
  for (int i = 0; i < PERSIST_DEVICE_COUNT; i++) {
    restore_device_v2_(handle, i, seg, &g_dev_restore[i], &reads, scratch);
    if (g_dev_restore[i].ram_source != DEV_RAM_V2) g_dev_restore[i].ram_source = dev_fallback_ram_source_(i);
    const DeviceRestoreReport &r = g_dev_restore[i];
    ESP_LOGI(TAG, "V2 restore %s: %s, %u segments, %u rejected, %u points, newest %u, old %u points, newest %u, %u of %u match",
             PERSIST_DEVICE_IDS[i], dev_restore_result_name_(r.result), (unsigned) r.segments_used,
             (unsigned) r.segments_rejected, (unsigned) r.points, (unsigned) r.newest_epoch, (unsigned) r.old_points,
             (unsigned) r.old_newest_epoch, (unsigned) r.matched, (unsigned) r.common);
  }
  nvs_close(handle);
  delete[] scratch;
  delete seg;
}

// The optional restore members of one device's entry of /api/storage-stats, from RAM only: part 0 the result and the
// restore's counts, part 1 its epochs, the comparison and the closing brace. Writes at most len - 1 characters and a NUL; returns snprintf's
// result, or -1 for a null buffer or another part.
static int dev_restore_json_(int persist_index, char *buf, size_t len, int part) {
  if (buf == nullptr || len == 0) return -1;
  const DeviceRestoreReport r = dev_restore_get_(persist_index);
  if (part == 0) {
    return snprintf(buf, len, "\"restore\":\"%s\",\"restore_meta_slots\":%u,\"restore_segments\":%u,"
                    "\"restore_rejected\":%u,", dev_restore_result_name_(r.result),
                    (unsigned) r.meta_max_slots, (unsigned) r.segments_used, (unsigned) r.segments_rejected);
  }
  if (part == 1) {
    return snprintf(buf, len, "\"restore_points\":%u,\"restore_newest\":%u,\"old_points\":%u,\"old_newest\":%u,"
                    "\"restore_common\":%u,\"restore_matched\":%u}", (unsigned) r.points, (unsigned) r.newest_epoch,
                    (unsigned) r.old_points, (unsigned) r.old_newest_epoch, (unsigned) r.common, (unsigned) r.matched);
  }
  buf[0] = '\0';
  return -1;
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
//   RAM into their windows and writes the windows that changed. A one-time migration converts the old engine's segments
//   and erases them; the v2 rings stay as they are (R11 narrowed, PLAN-089). Nothing is erased or overwritten because of
//   the clock: v3 gets room only when a device's write finds too little of it, by erasing that device's oldest window.
//   Every read-modify-write of a v3 blob or meta runs under dev3_lock_().
// ═══════════════════════════════════════════════════════════════════

// A point more than this ahead of a valid clock is not written, not migrated and not served (#248 B11).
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
// Old segments that the migration converts under one hold of the lock, at most; fewer when the room is short.
static constexpr int DEV3_BATCH_SEGMENTS = 6;
// Windows of a device that the migration's first pass checks again after a point came out of time order, at most; a run with
// more stops before it writes anything.
static constexpr int DEV3_CHECK_BACK_WINDOWS = 16;
// Pages that the hourly writer leaves to a migration that has not ended, on top of the entries that the pages cannot give
// a window blob: the spare page of NVS, and three pages for the writes of a batch.
static constexpr uint32_t DEV3_MIGRATION_PAGES = 4;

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

// The free entries below which nothing more is written to v3. free_entries of nvs_get_stats() counts every entry that holds
// no live item, and a window blob of 15 entries cannot use the last 6 entries of a page of 126: those are taken off for every
// page (R11 re-audit, Gemini F-13). On top: DEV_PERSIST_MIN_FREE_ENTRIES, two pages; while a migration has not ended, the
// DEV3_MIGRATION_PAGES pages that it needs instead. (A blob of 412 bytes is never split: ESP-IDF 5.5 starts it on a new page
// when the rest of a page is below 400 bytes, and the rest of a page is a multiple of 32 bytes, so it is 384 at most or 416
// at least.)
static constexpr uint32_t dev3_min_free_(uint32_t total_entries, bool migration_open) {
  return total_entries / DEV_NVS_PAGE_ENTRIES * (DEV_NVS_PAGE_ENTRIES % dev_nvs_blob_entries_(sizeof(DeviceWindow))) +
         (migration_open ? DEV3_MIGRATION_PAGES * DEV_NVS_PAGE_ENTRIES : (uint32_t) DEV_PERSIST_MIN_FREE_ENTRIES);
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
  DEV3_BUSY = 5,       // the migration held the lock: the next cycle catches up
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
  uint32_t span = 0;            // points the persist path refused at the span limit since boot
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

// ── The state of the migration to v3, in RAM ──
static constexpr uint16_t DEV3_MIG_RUNNING = 1;
static constexpr uint16_t DEV3_MIG_DONE = 2;

enum Dev3MigView : uint8_t {
  DEV3_VIEW_NONE = 0,     // nothing to migrate
  DEV3_VIEW_WAITING = 1,  // the task waits for a valid clock
  DEV3_VIEW_RUNNING = 2,
  DEV3_VIEW_DONE = 3,
  DEV3_VIEW_FAILED = 4,   // the last run stopped: the hourly tick starts the next one
};

static constexpr const char *dev3_view_name_(uint8_t view) {
  return view == DEV3_VIEW_WAITING ? "waiting"
       : view == DEV3_VIEW_RUNNING ? "running"
       : view == DEV3_VIEW_DONE ? "done"
       : view == DEV3_VIEW_FAILED ? "failed" : "none";
}

// RAM only: the migration task writes them, the hourly persist, /api/storage-stats and the handlers read them, under
// g_dev_persist_status_mux. g_dev3_store_changes counts every erase of a key that a reader may read (a batch of the
// migration, the end of its phase 1, an erase for room) and the erases of the partition, at both ends: a history reader that
// finds another count at its end has read a store that changed under it.
static MigrationState g_dev3_mig = {};
static uint8_t g_dev3_mig_view = DEV3_VIEW_NONE;
static uint32_t g_dev3_store_changes = 0;

static void dev3_mig_publish_(const MigrationState &state, uint8_t view) {
  portENTER_CRITICAL(&g_dev_persist_status_mux);
  g_dev3_mig = state;
  g_dev3_mig_view = view;
  portEXIT_CRITICAL(&g_dev_persist_status_mux);
}

static MigrationState dev3_mig_get_(uint8_t *view) {
  MigrationState state;
  portENTER_CRITICAL(&g_dev_persist_status_mux);
  state = g_dev3_mig;
  if (view != nullptr) *view = g_dev3_mig_view;
  portEXIT_CRITICAL(&g_dev_persist_status_mux);
  return state;
}

static bool dev3_migration_running_() {
  uint8_t view = DEV3_VIEW_NONE;
  dev3_mig_get_(&view);
  return view == DEV3_VIEW_RUNNING;
}

// Whether a task of the migration exists: it waits for the clock or runs. A delete of the history is refused then
// (R11 external round, X9), and the hourly writer writes nothing (PLAN-089 (b)).
static bool dev3_migration_active_() {
  uint8_t view = DEV3_VIEW_NONE;
  dev3_mig_get_(&view);
  return view == DEV3_VIEW_WAITING || view == DEV3_VIEW_RUNNING;
}

// Whether a migration has not ended: old keys may be left. The hourly writer then erases nothing and leaves it room.
static bool dev3_migration_open_() {
  uint8_t view = DEV3_VIEW_NONE;
  dev3_mig_get_(&view);
  return view == DEV3_VIEW_WAITING || view == DEV3_VIEW_RUNNING || view == DEV3_VIEW_FAILED;
}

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
static bool g_dev3_mig_known = false;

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
  DEV3_ADMIT_OK = 0, DEV3_ADMIT_UNKNOWN = 1, DEV3_ADMIT_LOCKED = 2, DEV3_ADMIT_MIGRATION = 3, DEV3_ADMIT_RESERVED = 4,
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

static void dev3_import_open_(int persist_index, int metric_index, int row, uint32_t now_ms) {
  portENTER_CRITICAL(&g_dev_persist_status_mux);
  const uint32_t next = g_dev3_import.session + 1;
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

static constexpr bool dev3_delete_view_ok_(int persist_index, uint8_t view) {
  if (persist_index == DEV3_DELETE_ALL) return view != DEV3_VIEW_WAITING && view != DEV3_VIEW_RUNNING;
  return view == DEV3_VIEW_NONE || view == DEV3_VIEW_DONE;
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
      dev_persist_status_put_(i, DevicePersistStatus());
    }
    dev3_mig_publish_(MigrationState(), DEV3_VIEW_NONE);
    return;
  }
  const int device_index = find_device_index_(PERSIST_DEVICE_IDS[persist_index]);
  for (int row = 0; row < 2; ++row) {
    HistoryBuffer *history = dev_row_buffer_(device_index, row);
    if (history != nullptr) history->clear();
  }
  dev3_status_put_(persist_index, Dev3Status());
  dev_persist_status_put_(persist_index, DevicePersistStatus());
}

// One device's window in RAM while the persist path or the migration changes it, with the device's meta.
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

// What one persist cycle of a device, or one batch of the migration, does and counts.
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
  bool reserve = false;           // the hourly writer while a migration has not ended: dev3_min_free_() leaves it room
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
  const uint32_t min_free = dev3_min_free_((uint32_t) stats.total_entries, work.reserve);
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

static bool dev3_import_batch_(Dev3Work &work, int p, Dev3Cache &cache, int row, const HistEntry *points, int count,
                               Dev3ImportStatus *counts) {
  work.import = true;
  work.skip_occupied = true;
  dev3_cache_init_(&cache, p);
  if (!dev3_meta_fetch_(work, p, cache)) return false;

  enum Outcome : uint8_t { Pending, Invalid, Span, Kept, Full, Written, Room };
  Outcome outcome[DEV3_IMPORT_BATCH] = {};
  for (int i = 0; i < count; i++) {
    if (!dev3_epoch_valid_(points[i].epoch, work.now)) {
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
    if (stats.free_entries >= dev3_min_free_((uint32_t) stats.total_entries, false) + DEV3_EVICT_ROOM) break;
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

// One persist cycle of persistent device p at the valid clock `now`, under the lock; never while a task of the migration
// waits or runs (dev3_persist_cycle_() answers `busy` then, PLAN-089 (b)).
//   1. Room: when no migration is open and the partition is short of free entries, dev3_evict_() erases the device's
//      oldest windows below the lowest window of its RAM points, before anything is written.
//   2. Every point of the device's RAM rows goes into its window. A point of an epoch that v3 holds changes nothing: what is
//      persisted stays as it is, and the precedence of the migration with it. The windows that changed are written, the
//      meta first. No mark of the last persisted epoch is kept: a cycle that was missed is caught up by the next one, and a
//      wrong clock cannot hold later writes (#248 B11).
// `migration_open`: a migration has not ended (it stopped and waits for its next run): nothing is erased, and
// dev3_min_free_() leaves it room.
static uint8_t persist_device_v3_(nvs_handle_t handle, int p, uint32_t now, bool migration_open, Dev3Cache *cache,
                                  DeviceWindow *verify) {
  const int64_t started = esp_timer_get_time();
  Dev3Status status = dev3_status_get_(p);
  Dev3Work work;
  work.handle = handle;
  work.now = now;
  work.verify = verify;
  work.reserve = migration_open;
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
    if (!migration_open && cache->has_meta && !dev3_evict_(work, p, *cache, window, &evicted)) break;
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

// One persist cycle of every persistent device: v3 only. While a task of the migration waits or runs, nothing is written:
// every device's result is `busy`, its points stay in RAM, and the next cycle catches up (PLAN-089 (b)). The check comes under
// the lock, which the start of a migration also holds.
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
  if (dev3_migration_active_()) {
    dev3_unlock_();
    all(DEV3_BUSY);
    ESP_LOGW(TAG, "V3 persist: a migration waits or runs; the points stay in RAM and the next cycle catches up");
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
  const bool migration_open = dev3_migration_open_();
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
    const uint8_t result = persist_device_v3_(handle, i, now, migration_open, cache, verify);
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

// Defined in deferred-management.h: starts the migration task when something is left for it. `retry`: the hourly tick,
// which acts only after a run that stopped and does not wait for the lock.
static void schedule_history_migration_(bool retry);

// The hourly tick of v7.7.2.2, called from the YAML at minute ${persist_minute} with the clock: the persist cycle of v3,
// then a new start of a migration that stopped, so that it is tried once an hour and not only at a boot.
static void persist_all_devices_v3(uint32_t saved_at_epoch = 0) {
  if (saved_at_epoch < HISTORY_VALID_EPOCH_MIN) return;
  dev3_persist_cycle_(saved_at_epoch);
  schedule_history_migration_(true);
}

// ── The boot restore from v3 ──
// After the two restores of v7.7.2.1, each row of a persistent device becomes the union of what it holds and the points of
// the DEV3_RESTORE_WINDOWS newest windows of the device's meta; at the same epoch the point in RAM stays. The newest points
// stay, in ascending order. It opens the partition read-only and writes nothing. It also creates the lock.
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

// ── The migration to v3 (one time, resumable) ──
// It converts the old engine only; the v2 rings stay as they are, and the reader and the boot restore read them as v7.7.2.1
// does (R11 narrowed, PLAN-089). A run first reads the whole old store and the v3 windows that it maps to, and writes
// nothing: a point that a batch would refuse ends the run there, before its first write or erase (PLAN-089 (a)). Then
// phase 1: the old engine's segments, oldest first, in batches of up to DEV3_BATCH_SEGMENTS, fewer when the room is short:
// their points go into v3 (an old point replaces a point of the same epoch); the windows that changed are written, each once,
// read back and compared; then hist_meta is saved with valid_segments lowered by the batch; then the batch's seg_NNN keys are
// erased. The end of phase 1 converts every seg_NNN key that is left (an orphan of a cut, or a segment that hist_meta no longer
// counts) as a batch does, with fill, before it erases it, and then erases hist_meta. A source blob is erased only when every
// one of its points is in v3; an NVS error, a failed write or a failed compare stops the run with nothing of its batch
// erased. A point is never judged by its age. A blob that v7.7.2.1 did not serve (an old segment that it does not load) is
// counted and erased. Every legacy blob is judged from one read, so that a read error is never taken for a blob to erase. A
// run that stopped leaves m3_mig at "running": the next hourly tick, or the next boot, starts another run. While a task of
// the migration waits or runs, the hourly writer writes nothing (PLAN-089 (b)), so the first pass stays true for the run.

// Reads m3_mig. 1: the state, in *state. 0: no such key, or a blob of another size or format. -1: any other NVS error, which
// never counts as "no state" (R11 external round, X6).
static int dev3_mig_load_(nvs_handle_t handle, MigrationState *state) {
  MigrationState loaded;
  size_t size = sizeof(loaded);
  const esp_err_t err = nvs_get_blob(handle, "m3_mig", &loaded, &size);
  if (err == ESP_ERR_NVS_NOT_FOUND || err == ESP_ERR_NVS_INVALID_LENGTH) return 0;
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "V3 nvs_get_blob(m3_mig) failed: %s", esp_err_to_name(err));
    return -1;
  }
  if (size != sizeof(loaded) || loaded.magic != DEV3_MAGIC || loaded.version != DEV3_VERSION) return 0;
  *state = loaded;
  return 1;
}

static bool dev3_mig_save_(nvs_handle_t handle, const MigrationState &state) {
  esp_err_t err = nvs_set_blob(handle, "m3_mig", &state, sizeof(state));
  if (err == ESP_OK) err = nvs_commit(handle);
  if (err != ESP_OK) ESP_LOGE(TAG, "V3 migration: the write of m3_mig failed: %s", esp_err_to_name(err));
  return err == ESP_OK;
}

// Whether the key exists: 1 yes, 0 no, -1 an NVS error.
static int dev3_key_exists_(nvs_handle_t handle, const char *key) {
  size_t size = 0;
  const esp_err_t err = nvs_get_blob(handle, key, nullptr, &size);
  return err == ESP_OK || err == ESP_ERR_NVS_INVALID_LENGTH ? 1 : err == ESP_ERR_NVS_NOT_FOUND ? 0 : -1;
}

// The one probe of what is left for the migration (R11 re-audit, Astra M2 and Gemini F-12): 1 when the old engine's meta
// exists or a run did not end; 0 when nothing is left, with *state the saved state of a run that ended, or a new one; -1 on
// any NVS error, which never counts as "nothing left". The v2 rings are not the migration's (PLAN-089).
static int dev3_migration_probe_(nvs_handle_t handle, MigrationState *state) {
  *state = MigrationState();
  const int old = dev3_key_exists_(handle, "hist_meta");
  if (old < 0) return -1;
  MigrationState loaded;
  const int got = dev3_mig_load_(handle, &loaded);
  if (got < 0) return -1;
  if (got == 1) *state = loaded;
  return old == 1 || (got == 1 && loaded.state == DEV3_MIG_RUNNING) ? 1 : 0;
}

// Reads hist_meta once and judges it as load_history_meta_() does. 1: the old engine's meta, in *meta. 0: no such key, or
// a blob that the old engine does not use (another size or schema): v7.7.2.1 served nothing through it. -1: any other NVS
// error.
static int dev3_old_meta_read_(nvs_handle_t handle, HistoryMeta *meta) {
  std::memset((void *) meta, 0, sizeof(HistoryMeta));
  size_t size = sizeof(HistoryMeta);
  const esp_err_t err = nvs_get_blob(handle, "hist_meta", meta, &size);
  if (err == ESP_ERR_NVS_NOT_FOUND || err == ESP_ERR_NVS_INVALID_LENGTH) return 0;
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "V3 nvs_get_blob(hist_meta) failed: %s", esp_err_to_name(err));
    return -1;
  }
  if (meta->magic != HISTORY_META_MAGIC || meta->version != HISTORY_META_VERSION ||
      meta->points_per_series != HISTORY_POINTS_PER_SERIES || meta->points_per_segment != PERSIST_POINTS_PER_SEGMENT) {
    return 0;
  }
  if (meta->num_sensors == NUM_SENSORS) return meta->valid_segments <= PERSIST_SLOTS && meta->next_slot < PERSIST_SLOTS ? 1 : 0;
  // BUG-046: the old engine takes a meta of a build with another NUM_SENSORS and resets its fields that are out of range.
  meta->num_sensors = NUM_SENSORS;
  if (meta->valid_segments > PERSIST_SLOTS) meta->valid_segments = 0;
  if (meta->next_slot >= PERSIST_SLOTS) meta->next_slot = 0;
  if (meta->last_written_slot != 0xFFFF && meta->last_written_slot >= PERSIST_SLOTS) meta->last_written_slot = 0xFFFF;
  return 1;
}

// Reads the old engine's segment of `slot` once and judges it as load_snapshot_from_handle_() does. 1: a segment, in
// *snapshot. 0: no such key, or a blob that the old engine does not load (another size or schema): the export of v7.7.2.1
// did not serve it; *absent, when given, says which. -1: any other NVS error.
static int dev3_old_segment_read_(nvs_handle_t handle, int slot, SegmentSnapshot *snapshot, bool *absent = nullptr) {
  char key[12];
  make_segment_key_(slot, key, sizeof(key));
  std::memset((void *) snapshot, 0, sizeof(SegmentSnapshot));
  size_t size = sizeof(SegmentSnapshot);
  const esp_err_t err = nvs_get_blob(handle, key, snapshot, &size);
  if (absent != nullptr) *absent = err == ESP_ERR_NVS_NOT_FOUND;
  if (err == ESP_ERR_NVS_NOT_FOUND || err == ESP_ERR_NVS_INVALID_LENGTH) return 0;
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "V3 nvs_get_blob(%s) failed: %s", key, esp_err_to_name(err));
    return -1;
  }
  if (snapshot->header.magic != HISTORY_META_MAGIC || snapshot->header.version != HISTORY_META_VERSION ||
      snapshot->header.num_sensors != NUM_SENSORS || snapshot->header.points_per_series != HISTORY_POINTS_PER_SERIES ||
      snapshot->header.points_per_segment != PERSIST_POINTS_PER_SEGMENT) {
    return 0;
  }
  for (int i = 0; i < NUM_SENSORS; i++) {
    if (snapshot->temp_counts[i] > PERSIST_POINTS_PER_SEGMENT || snapshot->hum_counts[i] > PERSIST_POINTS_PER_SEGMENT) return 0;
  }
  return 1;
}

// ── The v2 rings, for the reader only ──
// The migration neither reads nor erases a ring (PLAN-089); the reader serves a ring's points as v7.7.2.1 did, in the order
// in which its boot restore took them.

// Whether a ring meta is one that /api/v2/history of v7.7.2.1 read: this device's, of this firmware's layout, with a ring
// that the write path of v7.7.1.3 to v7.7.2.1 leaves behind.
static bool dev_ring_usable_(const DeviceHistoryMeta &meta, int persist_index, int device_index) {
  return std::strncmp(meta.device_id, PERSIST_DEVICE_IDS[persist_index], sizeof(meta.device_id)) == 0 &&
         meta.metric_count == PERSIST_METRIC_COUNTS[persist_index] &&
         meta.points_per_segment == PERSIST_POINTS_PER_SEGMENT &&
         (meta.reserved == 0 || meta.reserved == dev_layout_mark_(device_index)) &&
         dev_row_buffer_(device_index, meta.metric_count - 1) != nullptr &&
         dev_ring_consistent_(meta.max_slots, meta.next_slot, meta.valid_segments);
}

// The writes of a usable ring in their order, oldest first, as the boot restore of v7.7.2.1 takes them
// (restore_device_ring_()): the valid_segments slots behind the cursor, from the oldest; and a valid segment at the cursor
// that is newer than the meta, the ring's newest write whose meta write did not happen, last. In a full ring the cursor's
// slot is otherwise the oldest write; in a ring that is not full a blob at the cursor that is not newer lies outside it.
struct DevRingOrder {
  int start = 0;   // the slot of the oldest write
  int count = 0;   // the writes: valid_segments, and one more for the newer segment at the cursor of a ring that is not full
};

// Fills *order for a usable ring from one read of the cursor's slot, with the buffer seg. false after an NVS error.
static bool dev_ring_order_(nvs_handle_t handle, const char *id, const DeviceHistoryMeta &meta, uint16_t mark,
                            DeviceSegment *seg, DevRingOrder *order) {
  const NvsKey key = device_segment_key_(id, meta.next_slot);
  size_t size = sizeof(DeviceSegment);
  const esp_err_t err = nvs_get_blob(handle, key.s, seg, &size);
  if (err != ESP_OK && err != ESP_ERR_NVS_NOT_FOUND && err != ESP_ERR_NVS_INVALID_LENGTH) {
    ESP_LOGE(TAG, "V3 nvs_get_blob(%s) failed: %s", key.s, esp_err_to_name(err));
    return false;
  }
  const bool unmarked_ok = (meta.reserved_tail[0] & DEV_META_MARKED_RING) == 0;
  const bool newer = err == ESP_OK && size == sizeof(DeviceSegment) &&
                     dev_segment_valid_(*seg, (uint8_t) meta.metric_count, mark, unmarked_ok) &&
                     dev_segment_newest_(*seg) > meta.last_persist_epoch;
  const bool full = meta.valid_segments == meta.max_slots;
  order->start = (meta.next_slot + meta.max_slots - meta.valid_segments + (full && newer ? 1 : 0)) % meta.max_slots;
  order->count = meta.valid_segments + (!full && newer ? 1 : 0);
  return true;
}

// Reads the index-th write of a usable ring in the order of dev_ring_order_(), 0 the oldest. Returns 1 for a segment to
// use, 0 for an empty slot, 2 for a blob that cannot be read as a segment of this ring (another size, format or layout
// mark), 3 for a segment of this ring that the boot restore of v7.7.2.1 refused (a slot of mark 0 in a ring that v7.7.1.4
// or later started, or newer than the meta at a slot that is not the cursor's; issue #248 A1, #258); -1 for another NVS
// error. The reader sends the points of 1 only.
static int dev_ring_read_(nvs_handle_t handle, const char *id, const DeviceHistoryMeta &meta, uint16_t mark,
                          const DevRingOrder &order, int index, DeviceSegment *seg) {
  const int slot = (order.start + index) % meta.max_slots;
  const NvsKey key = device_segment_key_(id, slot);
  size_t size = sizeof(DeviceSegment);
  const esp_err_t err = nvs_get_blob(handle, key.s, seg, &size);
  if (err == ESP_ERR_NVS_NOT_FOUND) return 0;
  if (err != ESP_OK && err != ESP_ERR_NVS_INVALID_LENGTH) {
    ESP_LOGE(TAG, "V3 nvs_get_blob(%s) failed: %s", key.s, esp_err_to_name(err));
    return -1;
  }
  const bool unmarked_ok = (meta.reserved_tail[0] & DEV_META_MARKED_RING) == 0;
  if (err != ESP_OK || size != sizeof(DeviceSegment) || !dev_segment_valid_(*seg, (uint8_t) meta.metric_count, mark, true)) {
    return 2;
  }
  if (!dev_segment_valid_(*seg, (uint8_t) meta.metric_count, mark, unmarked_ok)) return 3;
  return dev_segment_newest_(*seg) <= meta.last_persist_epoch || slot == meta.next_slot || meta.reserved == 0 ? 1 : 3;
}

// One point of a batch of the migration, with its row.
struct Dev3Point {
  HistEntry entry;
  uint8_t row;
};
// The points of one device in one batch, at most.
static constexpr int DEV3_BATCH_POINTS = DEV3_BATCH_SEGMENTS * DEV3_METRICS * PERSIST_POINTS_PER_SEGMENT;

// Puts the points of one batch of persistent device p into v3, in their order, window by window from the lowest, and
// writes each window that changed once. A point that v3 does not take (not valid, of a row that the device does not
// persist, or refused by a full row) is counted, and once such a point is counted nothing more is written. A point is never
// judged by its age. false after a failure.
static bool dev3_put_batch_(Dev3Work &work, int p, Dev3Cache &cache, const Dev3Point *points, int count, bool replace) {
  if (work.failed) return false;
  dev3_cache_init_(&cache, p);
  // The device's meta first: a key that holds another device's meta (a collision of the hash) stops the batch, also when
  // no point would change a window (R11 external round, X2).
  if (count > 0 && !dev3_meta_fetch_(work, p, cache)) return false;
  for (int i = 0; i < count; i++) {
    if (!dev3_epoch_valid_(points[i].entry.epoch, work.now)) work.invalid++;
    else if (points[i].row >= cache.metric_count || points[i].row >= DEV3_METRICS) work.dropped++;
  }
  uint32_t from = 0;
  while (work.dropped == 0 && work.invalid == 0) {
    uint32_t window = UINT32_MAX;
    for (int i = 0; i < count; i++) {
      const uint32_t w = points[i].entry.epoch / DEV3_WINDOW_SECONDS;
      if (w >= from && w < window) window = w;
    }
    if (window == UINT32_MAX) break;
    if (!dev3_cache_span_ok_(cache, window)) {
      for (int i = 0; i < count; i++) {
        if (points[i].entry.epoch / DEV3_WINDOW_SECONDS == window) work.span++;
      }
      break;
    }
    if (!dev3_cache_seek_(work, p, cache, window)) return false;
    for (int i = 0; i < count; i++) {
      if (points[i].entry.epoch / DEV3_WINDOW_SECONDS == window) dev3_cache_put_(work, cache, points[i].row, points[i].entry, replace);
    }
    if (work.dropped != 0) break;   // a full row refused a point: this window is not written
    if (!dev3_cache_flush_(work, p, cache)) return false;
    from = window + 1;
  }
  return true;
}

// The end of a batch, or of the first pass: false when a point did not go to v3, or after a failure. The counts of what
// stopped the run go to *state, in RAM, for /api/storage-stats.
static bool dev3_batch_ok_(const Dev3Work &work, MigrationState *state) {
  if (!work.failed && work.dropped == 0 && work.invalid == 0 && work.occupied == 0 && work.span == 0) return true;
  state->dropped += work.dropped;
  state->invalid += work.invalid;
  state->occupied += work.occupied;
  state->span += work.span;
  ESP_LOGE(TAG, "V3 migration stopped: %u points refused by a full row or without a row, %u windows whose key holds another "
           "window, %u not valid%s", (unsigned) work.dropped, (unsigned) work.occupied, (unsigned) work.invalid,
           work.failed ? ", or an NVS call, a compare or a collision" : "");
  return false;
}

// Puts the points of the old segments snapshots[0 .. count - 1] that the old engine loads (have[i]) into v3, sensor by
// sensor. With `replace` the segments come oldest first and a point replaces one of its epoch, so the later one in ring
// order wins; without, they come newest first, each segment's points from its last, and a point fills only an epoch that
// v3 lacks, so again the later one wins. A point of a sensor without a v3 row is counted in `dropped`.
static void dev3_put_old_(Dev3Work &work, Dev3Cache *cache, const SegmentSnapshot *snapshots, const bool *have, int count,
                          Dev3Point *points, bool replace) {
  for (int s = 0; s < NUM_SENSORS && !work.failed; s++) {
    const int p = dev3_persist_index_(s);
    int n_points = 0;
    for (int i = 0; i < count; i++) {
      for (int kind = 0; have[i] && kind < 2; kind++) {
        const HistEntry *entries = kind == HISTORY_SERIES_TEMP ? snapshots[i].temp[s] : snapshots[i].hum[s];
        const int n = kind == HISTORY_SERIES_TEMP ? snapshots[i].temp_counts[s] : snapshots[i].hum_counts[s];
        const int row = dev3_row_of_metric_(s, kind);
        for (int j = 0; j < n; j++) {
          const int k = replace ? j : n - 1 - j;
          if (entries[k].epoch == 0) continue;   // no point: the old export skips it too
          if (p < 0 || row < 0 || n_points >= DEV3_BATCH_POINTS) {
            work.dropped++;
            continue;
          }
          points[n_points++] = {entries[k], (uint8_t) row};
        }
      }
    }
    if (p >= 0) dev3_put_batch_(work, p, *cache, points, n_points, replace);
  }
}

// The slot of the old engine's ring at position n of the order in which the first pass reads it: the ring's order of
// writes, from the slot at next_slot (the oldest write) to the newest, so that the segments that hist_meta no longer counts
// (older than the counted ones, BUG-048) come before them and the windows rise.
static int dev3_check_slot_(const HistoryMeta &meta, bool usable, int n) {
  return ((usable ? meta.next_slot : 0) + n) % PERSIST_SLOTS;
}

// Puts one old point of sensor s into the first pass's window of its device (cache), as a batch would: a point of a sensor
// or a row that v3 does not take is counted in `dropped`, one that is not valid in `invalid`; a window whose key holds another
// window in `occupied` (a read of the window); a 25th epoch of a row in `dropped`. A point of a window below the cache's
// window goes to back[] (at most DEV3_CHECK_BACK_WINDOWS, then `dropped`). A point of `only`, when it is not UINT32_MAX, is
// the only one taken: the check of one window again. *lo and *hi follow the lowest and the highest window of the points.
static void dev3_check_point_(Dev3Work &work, Dev3Cache &cache, int s, int kind, const HistEntry &entry, uint32_t only,
                              uint32_t *back, int *n_back, uint32_t *lo, uint32_t *hi) {
  const int p = dev3_persist_index_(s);
  const int row = dev3_row_of_metric_(s, kind);
  const uint32_t window = entry.epoch / DEV3_WINDOW_SECONDS;
  if (only != UINT32_MAX && window != only) return;
  if (p < 0 || row < 0 || row >= cache.metric_count) {
    work.dropped++;
    return;
  }
  if (!dev3_epoch_valid_(entry.epoch, work.now)) {
    work.invalid++;
    return;
  }
  if (window < *lo) *lo = window;
  if (window > *hi) *hi = window;
  if (cache.loaded && window < cache.window) {
    for (int b = 0; b < *n_back; b++) {
      if (back[b] == window) return;
    }
    if (*n_back >= DEV3_CHECK_BACK_WINDOWS) {
      ESP_LOGE(TAG, "V3 migration: more than %d windows of %s out of time order", DEV3_CHECK_BACK_WINDOWS, PERSIST_DEVICE_IDS[p]);
      work.dropped++;
      return;
    }
    back[(*n_back)++] = window;
    return;
  }
  if (!cache.loaded || window != cache.window) {
    uint32_t held = UINT32_MAX;
    maybe_yield_nvs_scan_(++work.ops);
    if (dev3_window_load_(work.handle, PERSIST_DEVICE_IDS[p], window, cache.metric_count, cache.mark, &cache.win, &held) < 0) {
      work.failed = true;
      return;
    }
    cache.window = window;
    cache.loaded = true;
    if (held != UINT32_MAX) {
      ESP_LOGE(TAG, "V3 migration: the key of window %u of %s holds window %u", (unsigned) window, PERSIST_DEVICE_IDS[p],
               (unsigned) held);
      work.occupied++;
      return;
    }
  }
  if (dev3_row_put_(cache.win.data[row], &cache.win.header.counts[row], DEV3_POINTS, entry.epoch, entry.value, true) < 0) {
    work.dropped++;
  }
}

// One read of every old segment for the device of sensor s, in the order of dev3_check_slot_(), each point through
// dev3_check_point_(). Sensors without a persistent device are read too: any point of theirs is refused.
static void dev3_check_scan_(Dev3Work &work, Dev3Cache &cache, SegmentSnapshot *snap, const HistoryMeta &meta, bool usable,
                             int s, uint32_t only, uint32_t *back, int *n_back, uint32_t *lo, uint32_t *hi) {
  for (int n = 0; n < PERSIST_SLOTS && !work.failed && work.dropped == 0 && work.invalid == 0 && work.occupied == 0; n++) {
    maybe_yield_nvs_scan_(++work.ops);
    const int read = dev3_old_segment_read_(work.handle, dev3_check_slot_(meta, usable, n), snap);
    if (read < 0) {
      work.failed = true;
      break;
    }
    if (read == 0) continue;   // absent, or a blob that the old engine does not load: erased without its points, as v7.7.2.1 did not serve it
    // the segment's points window by window from the lowest, both rows of a window together, as a batch puts them: a segment
    // whose hour ends on a window's start reaches two windows
    uint32_t from = 0;
    for (;;) {
      uint32_t w = UINT32_MAX;
      for (int kind = 0; kind < 2; kind++) {
        const HistEntry *entries = kind == HISTORY_SERIES_TEMP ? snap->temp[s] : snap->hum[s];
        const int count = kind == HISTORY_SERIES_TEMP ? snap->temp_counts[s] : snap->hum_counts[s];
        for (int j = 0; j < count; j++) {
          const uint32_t pw = entries[j].epoch / DEV3_WINDOW_SECONDS;
          if (entries[j].epoch != 0 && pw >= from && pw < w) w = pw;
        }
      }
      if (w == UINT32_MAX) break;
      for (int kind = 0; kind < 2; kind++) {
        const HistEntry *entries = kind == HISTORY_SERIES_TEMP ? snap->temp[s] : snap->hum[s];
        const int count = kind == HISTORY_SERIES_TEMP ? snap->temp_counts[s] : snap->hum_counts[s];
        for (int j = 0; j < count; j++) {
          if (entries[j].epoch != 0 && entries[j].epoch / DEV3_WINDOW_SECONDS == w) {
            dev3_check_point_(work, cache, s, kind, entries[j], only, back, n_back, lo, hi);
          }
        }
      }
      from = w + 1;
    }
  }
}

// The first pass of a run (PLAN-089 (a)): reads hist_meta, every old segment and the v3 windows that their points go to, and
// writes nothing. It refuses the run when a batch would refuse a point: a point that is not valid, of a sensor or a row that
// v3 does not take, a window whose key holds another window, a row of a window that would hold more than DEV3_POINTS epochs.
// For each sensor the pass keeps the window that its points reach in the cache, with the epochs of v3 and of the old points
// merged; a point of a lower window (the clock went back) puts that window on a list, and each window of the list is checked
// again at the end, by one more read of every segment. Two windows of one device that share a key (DEV3_KEY_WINDOWS
// windows apart) would stop a batch: a device whose points and v3 range span that many windows is refused too, as
// `occupied`. Returns 1 to go on; 0 for a refusal, counted in *state; -1 after an NVS error. Nothing is written or erased
// in either case.
static int dev3_migrate_check_(nvs_handle_t handle, uint32_t now, Dev3Cache *cache, SegmentSnapshot *snap,
                               MigrationState *state) {
  HistoryMeta meta;
  const int usable = dev3_old_meta_read_(handle, &meta);
  if (usable < 0) return -1;
  Dev3Work work;
  work.handle = handle;
  work.now = now;
  for (int s = 0; s < NUM_SENSORS && !work.failed; s++) {
    const int p = dev3_persist_index_(s);
    uint32_t back[DEV3_CHECK_BACK_WINDOWS];
    int n_back = 0;
    uint32_t lo = UINT32_MAX, hi = 0;
    dev3_cache_init_(cache, p < 0 ? 0 : p);
    if (p >= 0 && !dev3_meta_fetch_(work, p, *cache)) break;   // a key that holds another device's meta stops here too
    dev3_check_scan_(work, *cache, snap, meta, usable == 1, s, UINT32_MAX, back, &n_back, &lo, &hi);
    for (int b = 0; b < n_back && !work.failed && work.dropped == 0 && work.invalid == 0 && work.occupied == 0; b++) {
      cache->loaded = false;
      dev3_check_scan_(work, *cache, snap, meta, usable == 1, s, back[b], back, &n_back, &lo, &hi);
    }
    if (p >= 0 && cache->has_meta && lo != UINT32_MAX) {
      if (cache->meta.oldest_window < lo) lo = cache->meta.oldest_window;
      if (cache->meta.newest_window > hi) hi = cache->meta.newest_window;
    }
    if (!work.failed && lo != UINT32_MAX && hi - lo >= DEV3_KEY_WINDOWS) {
      ESP_LOGE(TAG, "V3 migration: the windows of %s span %u windows: two of them would share a key", PERSIST_DEVICE_IDS[p],
               (unsigned) (hi - lo + 1));
      work.occupied++;
    }
    if (work.dropped != 0 || work.invalid != 0 || work.occupied != 0) break;
  }
  if (work.failed && !cache->collision) return -1;
  return dev3_batch_ok_(work, state) ? 1 : 0;
}

// The entries that converting snapshots[0 .. n - 1] may need at most before the batch frees anything: a window blob for each
// distinct sensor and window that their points reach, a meta for each sensor, the migration state and hist_meta (R11
// re-audit, Astra H1).
static uint32_t dev3_batch_need_(const SegmentSnapshot *snapshots, const bool *have, int n) {
  static constexpr int MAX = DEV3_BATCH_SEGMENTS * 2 * PERSIST_POINTS_PER_SEGMENT;
  uint32_t windows = 0;
  for (int s = 0; s < NUM_SENSORS; s++) {
    uint32_t seen[MAX];
    int n_seen = 0;
    for (int i = 0; i < n; i++) {
      for (int kind = 0; have[i] && kind < 2; kind++) {
        const HistEntry *entries = kind == HISTORY_SERIES_TEMP ? snapshots[i].temp[s] : snapshots[i].hum[s];
        const int count = kind == HISTORY_SERIES_TEMP ? snapshots[i].temp_counts[s] : snapshots[i].hum_counts[s];
        for (int j = 0; j < count; j++) {
          if (entries[j].epoch == 0) continue;
          const uint32_t w = entries[j].epoch / DEV3_WINDOW_SECONDS;
          int k = 0;
          while (k < n_seen && seen[k] != w) k++;
          if (k == n_seen && n_seen < MAX) seen[n_seen++] = w;
        }
      }
    }
    windows += (uint32_t) n_seen;
  }
  return windows * dev_nvs_blob_entries_(sizeof(DeviceWindow)) + NUM_SENSORS * dev_nvs_blob_entries_(sizeof(DeviceWindowMeta)) +
         dev_nvs_blob_entries_(sizeof(MigrationState)) + dev_nvs_blob_entries_(sizeof(HistoryMeta));
}

// The largest n, from `batch` down to 1, whose dev3_batch_need_() leaves dev3_min_free_() free; 0 when not even one segment
// fits, and -1 after an NVS error.
static int dev3_batch_fit_(const SegmentSnapshot *snapshots, const bool *have, int batch) {
  nvs_stats_t stats{};
  if (nvs_get_stats(HISTORY_PARTITION_LABEL, &stats) != ESP_OK) return -1;
  const uint32_t floor = dev3_min_free_((uint32_t) stats.total_entries, false);
  for (int n = batch; n > 0; n--) {
    if (stats.free_entries >= floor + dev3_batch_need_(snapshots, have, n)) return n;
  }
  return 0;
}

// One batch of phase 1, under the lock. Returns 1 when the old engine holds more segments; 0 when it holds none (no meta,
// a meta that v7.7.2.1 does not use, or no segment left); -1 when the run stops.
static int dev3_migrate_old_batch_(nvs_handle_t handle, uint32_t now, Dev3Cache *cache, DeviceWindow *verify,
                                   SegmentSnapshot *snapshots, Dev3Point *points, MigrationState *state) {
  HistoryMeta meta;
  const int usable = dev3_old_meta_read_(handle, &meta);
  if (usable < 0) return -1;
  if (usable == 0 || meta.valid_segments == 0) return 0;
  int batch = meta.valid_segments < DEV3_BATCH_SEGMENTS ? meta.valid_segments : DEV3_BATCH_SEGMENTS;
  const int oldest = (meta.next_slot + PERSIST_SLOTS - meta.valid_segments) % PERSIST_SLOTS;
  Dev3Work work;
  work.handle = handle;
  work.now = now;
  work.verify = verify;
  bool have[DEV3_BATCH_SEGMENTS] = {};
  for (int i = 0; i < batch; i++) {
    maybe_yield_nvs_scan_(++work.ops);
    const int read = dev3_old_segment_read_(handle, (oldest + i) % PERSIST_SLOTS, &snapshots[i]);
    if (read < 0) return -1;   // nothing was written or erased
    have[i] = read == 1;
  }
  // As many segments as the room takes, at least one (R11 re-audit, Astra H1): a batch never stops halfway for room.
  const int fit = dev3_batch_fit_(snapshots, have, batch);
  if (fit <= 0) {
    if (fit == 0) {
      state->no_room++;
      ESP_LOGE(TAG, "V3 migration: not enough free entries for one old segment; nothing is written");
    }
    return -1;
  }
  batch = fit;
  uint32_t converted = 0;
  uint32_t unreadable = 0;
  for (int i = 0; i < batch; i++) {
    if (have[i]) converted++;
    else unreadable++;
  }
  dev3_put_old_(work, cache, snapshots, have, batch, points, true);
  if (!dev3_batch_ok_(work, state)) return -1;
  meta.valid_segments = (uint16_t) (meta.valid_segments - batch);
  if (!save_history_meta_(handle, meta)) return -1;
  char key[12];
  for (int i = 0; i < batch; i++) {
    make_segment_key_((oldest + i) % PERSIST_SLOTS, key, sizeof(key));
    maybe_yield_nvs_scan_(++work.ops);
    const esp_err_t err = nvs_erase_key(handle, key);
    if (err != ESP_OK && err != ESP_ERR_NVS_NOT_FOUND) {
      ESP_LOGW(TAG, "V3 migration: erasing %s failed: %s; the end of phase 1 tries again", key, esp_err_to_name(err));
    }
  }
  nvs_commit(handle);
  state->old_segments += converted;
  state->old_unreadable += unreadable;
  state->points += work.points;
  if (!dev3_mig_save_(handle, *state)) return -1;
  return meta.valid_segments > 0 ? 1 : 0;
}

// The end of phase 1, after a read of hist_meta showed no segment left or a meta that v7.7.2.1 does not use. Every seg_NNN
// key that is left is read once: an orphan of a cut after the save of hist_meta, whose points are in v3, or a segment that
// hist_meta no longer counts (the old engine's boot restore lowers valid_segments when one of its newest segments does not
// load, BUG-048). The keys are read in ring order from the newest (the slot before next_slot) to the oldest. A segment that
// the old engine loads goes into v3 as a batch of phase 1 does, but with fill: its point takes only an epoch that v3
// lacks. An orphan is older in ring order than every segment that phase 1 converted; a segment that BUG-048 left
// uncounted is newer, so at an epoch that both hold the older value stays (no point is lost). Its windows are written
// and compared, then it is erased and counted in old_segments. A segment that the old engine
// does not load is erased and counted in old_unreadable: v7.7.2.1 did not serve it. Nothing is erased before its points
// are in v3 (operator, 2026-12-12). Then hist_meta. Each batch of up to DEV3_BATCH_SEGMENTS keys holds the lock, and so does
// the erase of hist_meta. false when the run stops: an NVS error, a failed write or compare, or a point that v3 does not
// take, with nothing of that batch erased.
static bool dev3_migrate_old_end_(nvs_handle_t handle, uint32_t now, Dev3Cache *cache, DeviceWindow *verify,
                                  SegmentSnapshot *snapshots, Dev3Point *points, MigrationState *state) {
  HistoryMeta meta;
  const int usable = dev3_old_meta_read_(handle, &meta);
  if (usable < 0) return false;
  const int newest = ((usable == 1 ? meta.next_slot : 0) + PERSIST_SLOTS - 1) % PERSIST_SLOTS;
  int n = 0;   // keys read
  while (n < PERSIST_SLOTS) {
    if (!dev3_lock_(portMAX_DELAY)) return false;
    dev3_store_changed_();
    Dev3Work work;
    work.handle = handle;
    work.now = now;
    work.verify = verify;
    int slots[DEV3_BATCH_SEGMENTS] = {};
    bool have[DEV3_BATCH_SEGMENTS] = {};
    int batch = 0;
    int scanned = 0;   // the lock goes back after 64 slots, also when they are all absent (R11 external round, X28)
    uint32_t converted = 0;
    uint32_t unreadable = 0;
    for (; n < PERSIST_SLOTS && batch < DEV3_BATCH_SEGMENTS && scanned < 64 && !work.failed; n++, scanned++) {
      const int slot = (newest + PERSIST_SLOTS - n) % PERSIST_SLOTS;
      maybe_yield_nvs_scan_(++work.ops);
      bool absent = false;
      const int read = dev3_old_segment_read_(handle, slot, &snapshots[batch], &absent);
      if (read < 0) work.failed = true;   // nothing of this batch is erased
      if (read < 0 || absent) continue;
      have[batch] = read == 1;
      slots[batch++] = slot;
    }
    if (batch > 0 && !work.failed) {
      const int fit = dev3_batch_fit_(snapshots, have, batch);
      if (fit <= 0) {
        if (fit == 0) state->no_room++;
        work.failed = true;
      } else if (fit < batch) {
        batch = fit;
        const int offset = (newest + PERSIST_SLOTS - slots[fit - 1]) % PERSIST_SLOTS;
        n = offset + 1;
      }
      for (int i = 0; i < batch; i++) {
        if (have[i]) converted++;
        else unreadable++;
      }
    }
    dev3_put_old_(work, cache, snapshots, have, batch, points, false);
    const bool ok = dev3_batch_ok_(work, state);
    if (ok && batch > 0) {
      char key[12];
      for (int i = 0; i < batch; i++) {
        make_segment_key_(slots[i], key, sizeof(key));
        maybe_yield_nvs_scan_(++work.ops);
        const esp_err_t err = nvs_erase_key(handle, key);
        if (err != ESP_OK && err != ESP_ERR_NVS_NOT_FOUND) {
          ESP_LOGE(TAG, "V3 migration: erasing %s failed: %s", key, esp_err_to_name(err));
          work.failed = true;
          break;
        }
      }
      if (!work.failed && nvs_commit(handle) != ESP_OK) work.failed = true;
      if (!work.failed) {
        state->old_segments += converted;
        state->old_unreadable += unreadable;
        state->points += work.points;
      }
    }
    dev3_store_changed_();   // at both ends of a batch, so that a read that overlaps it sees a change (X9)
    dev3_unlock_();
    if (!ok || work.failed || (batch > 0 && !dev3_mig_save_(handle, *state))) return false;
  }
  if (!dev3_lock_(portMAX_DELAY)) return false;
  dev3_store_changed_();   // hist_meta goes: a read that overlaps it sees a change (R11 re-audit, Gemini F-11)
  esp_err_t err = nvs_erase_key(handle, "hist_meta");
  if (err == ESP_ERR_NVS_NOT_FOUND) err = ESP_OK;
  if (err == ESP_OK) err = nvs_commit(handle);
  dev3_store_changed_();
  dev3_unlock_();
  if (err != ESP_OK) ESP_LOGE(TAG, "V3 migration: erasing hist_meta failed: %s", esp_err_to_name(err));
  return err == ESP_OK;
}

// One run of the migration, at the valid clock `now`. true: nothing is left and m3_mig says "done". false: it stopped;
// m3_mig stays at "running", and the next hourly tick or the next boot starts another run.
static bool dev3_migrate_run_(uint32_t now) {
  nvs_handle_t handle;
  MigrationState state;
  if (nvs_open_from_partition(HISTORY_PARTITION_LABEL, HISTORY_NAMESPACE, NVS_READWRITE, &handle) != ESP_OK) {
    dev3_mig_publish_(state, DEV3_VIEW_FAILED);
    return false;
  }
  Dev3Cache *cache = new (std::nothrow) Dev3Cache();
  DeviceWindow *verify = new (std::nothrow) DeviceWindow();
  SegmentSnapshot *snapshots = new (std::nothrow) SegmentSnapshot[DEV3_BATCH_SEGMENTS];
  Dev3Point *points = new (std::nothrow) Dev3Point[DEV3_BATCH_POINTS];
  bool ok = cache != nullptr && verify != nullptr && snapshots != nullptr && points != nullptr;
  const int loaded = ok ? dev3_mig_load_(handle, &state) : -1;
  if (loaded < 0) ok = false;   // a state that cannot be read is never replaced: the next run tries again
  if (ok && (loaded == 0 || state.state != DEV3_MIG_RUNNING)) {
    state = MigrationState();
    state.state = DEV3_MIG_RUNNING;
    state.started_epoch = now;
  }
  state.dropped = 0;   // what stopped the last run, not this one
  state.invalid = 0;
  state.occupied = 0;
  state.span = 0;
  if (ok) ok = dev3_mig_save_(handle, state);
  // "failed" is published only at the end of the run: the hourly tick starts the next run when it reads it.
  dev3_mig_publish_(state, DEV3_VIEW_RUNNING);
  const int old = ok ? dev3_key_exists_(handle, "hist_meta") : -1;
  if (old == 1) {
    // The first pass: nothing is written or erased before every point of the old store is known to go to v3.
    const int checked = dev3_migrate_check_(handle, now, cache, snapshots, &state);
    if (checked != 1) ok = false;
    if (checked == 0) dev3_mig_save_(handle, state);   // what refused the run, also after a restart
  }
  int more = ok ? old : -1;
  while (more == 1) {
    if (!dev3_lock_(portMAX_DELAY)) {
      more = -1;
      break;
    }
    dev3_store_changed_();
    more = dev3_migrate_old_batch_(handle, now, cache, verify, snapshots, points, &state);
    dev3_store_changed_();
    dev3_unlock_();
    dev3_mig_publish_(state, DEV3_VIEW_RUNNING);
  }
  ok = ok && more == 0;
  if (ok && old == 1) {
    // Only here: a read of hist_meta showed no segment left, or a meta that v7.7.2.1 does not use.
    ok = dev3_migrate_old_end_(handle, now, cache, verify, snapshots, points, &state);
    dev3_mig_publish_(state, DEV3_VIEW_RUNNING);
  }
  if (ok) {
    const uint32_t finished = dev3_clock_();
    state.state = DEV3_MIG_DONE;
    state.finished_epoch = finished != 0 ? finished : now;
    ok = dev3_mig_save_(handle, state);
  }
  if (ok && dev3_lock_(portMAX_DELAY)) {
    // The ranges of /api/storage-stats, which the next persist cycle would bring only an hour later.
    for (int p = 0; p < PERSIST_DEVICE_COUNT; p++) {
      DeviceWindowMeta meta;
      if (dev3_meta_load_(handle, PERSIST_DEVICE_IDS[p], &meta) != 1) continue;
      dev3_status_range_(p, meta.oldest_window, meta.newest_window);
    }
    dev3_unlock_();
  }
  nvs_close(handle);
  delete[] points;
  delete[] snapshots;
  delete verify;
  delete cache;
  dev3_mig_publish_(state, ok ? DEV3_VIEW_DONE : DEV3_VIEW_FAILED);
  ESP_LOGI(TAG, "V3 migration %s: %u old segments (%u unreadable), %u points; refused: %u dropped, %u invalid, %u occupied, "
           "%u for room", ok ? "done" : "stopped", (unsigned) state.old_segments, (unsigned) state.old_unreadable,
           (unsigned) state.points, (unsigned) state.dropped, (unsigned) state.invalid, (unsigned) state.occupied,
           (unsigned) state.no_room);
  return ok;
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

// The history reader of both history routes (v7.7.2.2): the points of one metric of a device in ascending order of epoch,
// each epoch once, from `since_epoch` on. It merges two streams and then adds RAM:
//   - the legacy stream, while the migration has left something: the old engine's segments in ring order (the first
//     NUM_SENSORS devices, metrics 0 and 1), then the ring in the order of its writes as the boot restore of v7.7.2.1 took
//     them (dev_ring_order_()), through a filter that lets only rising epochs pass. The migration converts the old engine
//     only: a ring stays and is read here after the migration too (PLAN-089);
//   - the v3 windows of the device's range. A v3 point is sent before the first legacy point that is newer. At the same
//     epoch an old point wins over v3, as the migration decides it, and v3 wins over a ring point;
//   - then the points of RAM that are newer than everything sent.
// A point that dev3_epoch_valid_() refuses is not sent and does not move the filter (PR #256, review C F1). It opens a
// read-only handle of its own, writes nothing and yields between reads (Rule 40's conditions for a read in a handler).
// It takes no lock: when a batch of the migration or an erase of the partition changed the store during the read, the
// stream ends with -1, as after an NVS error, because points may be missing from it. Before the migration ends, the
// legacy part is what v7.7.2.1 served, with one rising filter: a ring point inside a gap of the old engine, and a segment
// that hist_meta no longer counts, are not sent until the migration has converted them (R11 external round, X10).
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
          const uint32_t top = (now != 0 ? now / DEV3_WINDOW_SECONDS : meta3.newest_window) +
                               DEV3_FUTURE_SECONDS / DEV3_WINDOW_SECONDS;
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

      // One point of the legacy stream: the v3 points before it go first.
      uint32_t legacy_newest = 0;
      auto legacy = [&](const HistEntry &point, bool wins) {
        if (point.epoch <= legacy_newest || !dev3_epoch_valid_(point.epoch, now)) return true;
        legacy_newest = point.epoch;
        const HistEntry *v3 = dev3_cursor_peek_(cur);
        while (v3 != nullptr && v3->epoch < point.epoch) {
          if (!emit(*v3)) return false;
          cur.pos++;
          v3 = dev3_cursor_peek_(cur);
        }
        if (v3 != nullptr && v3->epoch == point.epoch) {
          const HistEntry kept = wins ? point : *v3;
          cur.pos++;
          return emit(kept);
        }
        return emit(point);
      };

      if (device_index < NUM_SENSORS && metric_index < 2) {
        HistoryMeta old_meta;
        maybe_yield_nvs_scan_(++reads);
        const int usable = dev3_old_meta_read_(handle, &old_meta);
        if (usable < 0) return false;
        if (usable == 1) {
          const int oldest = (old_meta.next_slot + PERSIST_SLOTS - old_meta.valid_segments) % PERSIST_SLOTS;
          SegmentSnapshot snapshot;
          for (int i = 0; i < old_meta.valid_segments; i++) {
            maybe_yield_nvs_scan_(++reads);
            const int read = dev3_old_segment_read_(handle, (oldest + i) % PERSIST_SLOTS, &snapshot);
            if (read < 0) return false;
            if (read == 0) continue;
            const HistEntry *entries = metric_index == 0 ? snapshot.temp[device_index] : snapshot.hum[device_index];
            const int count = metric_index == 0 ? snapshot.temp_counts[device_index] : snapshot.hum_counts[device_index];
            for (int p = 0; p < count; p++) {
              if (!legacy(entries[p], true)) return false;
            }
          }
        }
      }

      if (persist_index >= 0 && row >= 0) {
        DeviceHistoryMeta meta;
        maybe_yield_nvs_scan_(++reads);
        const int ring = load_device_meta_(handle, device.id, &meta);
        if (ring < 0) return false;
        if (ring == 1 && dev_ring_usable_(meta, persist_index, device_index) && row < meta.metric_count) {
          const uint16_t mark = dev_layout_mark_(device_index);
          DeviceSegment segment;
          DevRingOrder order;
          maybe_yield_nvs_scan_(++reads);
          if (!dev_ring_order_(handle, device.id, meta, mark, &segment, &order)) return false;
          for (int i = 0; i < order.count; i++) {
            maybe_yield_nvs_scan_(++reads);
            const int read = dev_ring_read_(handle, device.id, meta, mark, order, i, &segment);
            if (read < 0) return false;
            if (read != 1) continue;
            for (int p = 0; p < segment.counts[row]; p++) {
              if (!legacy(segment.data[row][p], false)) return false;
            }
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

// ── Phase 7 compile-time test of the budget and the ring size (v7.7.1.4): a supplied test; do not change it ──
static constexpr PersistPriority P7_PRIO_SAT[4] = {PERSIST_PRIORITY_HIGH, PERSIST_PRIORITY_HIGH, PERSIST_PRIORITY_HIGH, PERSIST_PRIORITY_LOW};
static constexpr PersistPriority P7_PRIO_AGG[1] = {PERSIST_PRIORITY_LOW};
static constexpr PersistPriority P7_PRIO_HNL[3] = {PERSIST_PRIORITY_HIGH, PERSIST_PRIORITY_NORMAL, PERSIST_PRIORITY_LOW};
static constexpr PersistPriority P7_PRIO_NL[2] = {PERSIST_PRIORITY_NORMAL, PERSIST_PRIORITY_LOW};
static constexpr PersistPriority P7_PRIO_ODD[2] = {PERSIST_PRIORITY_HIGH, (PersistPriority) 7};
static_assert(dev_nvs_blob_entries_(sizeof(DeviceSegment)) == 10, "a DeviceSegment blob uses 10 entries");
static_assert(dev_nvs_blob_entries_(sizeof(DeviceHistoryMeta)) == 4, "a DeviceHistoryMeta blob uses 4 entries");
static_assert(dev_nvs_blob_entries_(230) == 10 && dev_nvs_blob_entries_(32) == 3 && dev_nvs_blob_entries_(33) == 4, "entries of a blob");
static_assert(dev_nvs_pages_for_(1080, 10) == 90 && dev_nvs_pages_for_(1081, 10) == 91 && dev_nvs_pages_for_(4, 4) == 1, "pages of n blobs");
static_assert(dev_nvs_pages_for_(5, 0) == 0 && dev_nvs_pages_for_(5, 127) == 0 && dev_nvs_pages_for_(0, 10) == 0, "pages of no blob");
static_assert(sizeof(SegmentSnapshot) <= 400 && sizeof(DeviceSegment) <= 400 && sizeof(DeviceHistoryMeta) <= 400,
              "every blob of the budget fits one page: NVS never splits it");
static_assert(dev_budget_total_slots_(16128, 1080, 232, 4) == 408, "a 512 KB partition: 34 pages of 12 segments");
static_assert(dev_budget_total_slots_(129024, 1080, 28, 1) == 11928, "a 4 MB partition with the aggregator's old engine");
static_assert(dev_budget_total_slots_(126 * 94, 1080, 232, 4) == 0 && dev_budget_total_slots_(0, 1080, 232, 4) == 0, "no room: 0");
static_assert(dev_budget_slots_(408, P7_PRIO_SAT, 4, 0, true) == 119 && dev_budget_slots_(408, P7_PRIO_SAT, 4, 2, true) == 119, "PSRAM: high 87.5 % over three");
static_assert(dev_budget_slots_(408, P7_PRIO_SAT, 4, 3, true) == 51, "PSRAM: low 12.5 %");
static_assert(dev_budget_slots_(408, P7_PRIO_SAT, 4, 0, false) == 24 && dev_budget_slots_(408, P7_PRIO_SAT, 4, 3, false) == 24, "no PSRAM: 24 slots");
static_assert(dev_budget_slots_(11928, P7_PRIO_AGG, 1, 0, true) == 360, "PSRAM: at most 360 slots");
static_assert(dev_budget_slots_(100, P7_PRIO_HNL, 3, 0, true) == 70 && dev_budget_slots_(100, P7_PRIO_HNL, 3, 1, true) == 20 &&
              dev_budget_slots_(100, P7_PRIO_HNL, 3, 2, true) == 10, "the three shares");
static_assert(dev_budget_slots_(100, P7_PRIO_NL, 2, 0, true) == 66 && dev_budget_slots_(100, P7_PRIO_NL, 2, 1, true) == 33, "an empty tier's share goes to the others");
static_assert(dev_budget_slots_(100, P7_PRIO_ODD, 2, 1, true) == 12, "a priority outside the tiers counts as low");
static_assert(dev_budget_slots_(0, P7_PRIO_SAT, 4, 0, true) == 1 && dev_budget_slots_(408, P7_PRIO_SAT, 4, 4, true) == 0 &&
              dev_budget_slots_(408, nullptr, 4, 0, true) == 0, "at least 1 slot; 0 for no device");
static_assert(dev_ring_plan_(24, 5, 24, 24).max_slots == 24 && dev_ring_plan_(24, 5, 24, 24).next_slot == 5 && !dev_ring_plan_(24, 5, 24, 24).fresh, "the same size: the ring stays");
static_assert(dev_ring_plan_(24, 5, 24, 0).max_slots == 24 && !dev_ring_plan_(24, 5, 24, 0).fresh, "no budget: the ring stays");
static_assert(dev_ring_plan_(24, 10, 10, 119).max_slots == 119 && dev_ring_plan_(24, 10, 10, 119).next_slot == 10 &&
              dev_ring_plan_(24, 10, 10, 119).valid_segments == 10 && !dev_ring_plan_(24, 10, 10, 119).fresh, "a ring that never wrapped grows at once");
static_assert(dev_ring_plan_(24, 0, 24, 119).max_slots == 119 && dev_ring_plan_(24, 0, 24, 119).next_slot == 24 &&
              dev_ring_plan_(24, 0, 24, 119).valid_segments == 24 && !dev_ring_plan_(24, 0, 24, 119).fresh, "a full ring at slot 0 grows after its newest slot");
static_assert(dev_ring_plan_(24, 7, 24, 119).max_slots == 24 && dev_ring_plan_(24, 7, 24, 119).next_slot == 7 &&
              !dev_ring_plan_(24, 7, 24, 119).fresh, "a full ring elsewhere waits for slot 0");
static_assert(dev_ring_plan_(24, 3, 24, 5000).max_slots == 24 && dev_ring_plan_(24, 0, 24, 5000).max_slots == MAX_DEVICE_SLOTS, "the target stops at MAX_DEVICE_SLOTS");
static_assert(dev_ring_plan_(119, 10, 10, 24).max_slots == 24 && dev_ring_plan_(119, 10, 10, 24).next_slot == 10 &&
              !dev_ring_plan_(119, 10, 10, 24).fresh, "a ring that never wrapped shrinks at once while it fits");
static_assert(dev_ring_plan_(119, 24, 24, 24).max_slots == 24 && dev_ring_plan_(119, 24, 24, 24).next_slot == 0 &&
              dev_ring_plan_(119, 24, 24, 24).valid_segments == 24 && !dev_ring_plan_(119, 24, 24, 24).fresh,
              "a ring that never wrapped and fills the new size: kept, its cursor at slot 0");
static_assert(dev_ring_plan_(119, 30, 30, 24).fresh && dev_ring_plan_(119, 30, 30, 24).max_slots == 24 &&
              dev_ring_plan_(119, 30, 30, 24).next_slot == 0 && dev_ring_plan_(119, 30, 30, 24).valid_segments == 0, "a ring that does not fit: fresh");
static_assert(dev_ring_plan_(119, 5, 119, 24).fresh && dev_ring_plan_(119, 5, 119, 24).max_slots == 24, "a wrapped ring that shrinks: fresh");
static_assert(dev_tier_of_(7) == PERSIST_PRIORITY_LOW && dev_tier_name_(PERSIST_PRIORITY_NORMAL)[0] == 'n', "tiers");
static_assert(dev_restore_result_name_(DEV_RESTORE_COMPARED)[0] == 'c' && dev_restore_result_name_(DEV_RESTORE_FILLED)[0] == 'f' &&
              dev_restore_result_name_(200)[0] == 'u', "restore result names");
static_assert(DEV_BUDGET_NO_PSRAM_SLOTS == 24 && DEV_BUDGET_PSRAM_MAX_SLOTS <= MAX_DEVICE_SLOTS, "the two caps");
#if defined(CONFIG_SPIRAM)
static_assert(DEV_BUDGET_HAS_PSRAM, "a build with PSRAM (the S3 boards): the cap of 360 slots");
#else
static_assert(!DEV_BUDGET_HAS_PSRAM, "a build without PSRAM (C3, WROOM): 24 slots");
#endif
static_assert(dev_ring_consistent_(24, 0, 24) && dev_ring_consistent_(24, 7, 24) && dev_ring_consistent_(24, 3, 3) && dev_ring_consistent_(119, 24, 24) &&
              dev_ring_consistent_(24, 0, 0) && dev_ring_consistent_(1, 0, 1) &&
              !dev_ring_consistent_(24, 12, 4) && !dev_ring_consistent_(24, 24, 24) && !dev_ring_consistent_(0, 0, 0) &&
              !dev_ring_consistent_(MAX_DEVICE_SLOTS + 1, 0, 0), "the rings that the write path leaves");
static_assert(dev_ring_consistent_(dev_ring_plan_(24, 0, 24, 119).max_slots, dev_ring_plan_(24, 0, 24, 119).next_slot, dev_ring_plan_(24, 0, 24, 119).valid_segments) &&
              dev_ring_consistent_(dev_ring_plan_(119, 24, 24, 24).max_slots, dev_ring_plan_(119, 24, 24, 24).next_slot, dev_ring_plan_(119, 24, 24, 24).valid_segments) &&
              dev_ring_consistent_(dev_ring_plan_(119, 10, 10, 24).max_slots, dev_ring_plan_(119, 10, 10, 24).next_slot, dev_ring_plan_(119, 10, 10, 24).valid_segments),
              "every ring of the plan is consistent");

// ── Phase 7 compile-time test of the v3 store (v7.7.2.2): a supplied test; do not change it ──
static_assert(p7_key_is_(device3_meta_key_("office"), "m3_aa8eba31"), "v3 meta key of office");
static_assert(p7_key_is_(device3_meta_key_("wan_ping"), "m3_7a81c392"), "v3 meta key of wan_ping");
static_assert(p7_key_is_(device3_window_key_("office", 0), "d3_aa8eba31_000"), "v3 window key, window 0");
static_assert(p7_key_is_(device3_window_key_("office", 4096), "d3_aa8eba31_000"), "a window 4,096 windows later shares the key");
static_assert(p7_key_is_(device3_window_key_("office", 83340), "d3_aa8eba31_58c"), "v3 window key of epoch 1,800,144,000");
static_assert(p7_key_is_(device3_window_key_("wan_ping", 4095), "d3_7a81c392_fff"), "v3 window key, the last key");
static_assert(p7_key_is_(device3_meta_key_(""), "") && p7_key_is_(device3_window_key_(nullptr, 0), ""), "no id, no v3 key");
static_assert(dev_nvs_blob_entries_(sizeof(DeviceWindow)) == 15, "a window blob uses 15 entries");
static_assert(dev_nvs_blob_entries_(sizeof(DeviceWindowMeta)) == 4 && dev_nvs_blob_entries_(sizeof(MigrationState)) == 4,
              "a v3 meta and the migration state use 4 entries each");
static_assert(sizeof(DeviceWindow) > 384 && sizeof(DeviceWindow) <= 416,
              "a window blob fills 13 data entries: the rest of a page takes it whole or is below 400 bytes");
static_assert(dev3_min_free_(16128, false) == 128 * 6 + DEV_PERSIST_MIN_FREE_ENTRIES && dev3_min_free_(16128, true) == 1272 &&
              dev3_min_free_(129024, true) == 6648 && dev3_min_free_(129024, false) == 1024 * 6 + DEV_PERSIST_MIN_FREE_ENTRIES,
              "the free entries that v3 leaves: the page tails, and 2 pages or what a migration needs");
static_assert(dev3_epoch_valid_(1704067200u, 0) && !dev3_epoch_valid_(1704067199u, 0) && !dev3_epoch_valid_(0, 0),
              "no point before 2024");
static_assert(dev3_epoch_valid_(1800086400u, 1800000000u) && !dev3_epoch_valid_(1800086401u, 1800000000u) &&
              dev3_epoch_valid_(1790000000u, 1800000000u), "at most a day ahead of a valid clock");
static_assert(dev3_epoch_valid_(2000000000u, 0) && dev3_epoch_valid_(2000000000u, 1000), "a clock that is not valid refuses nothing");
static_assert(dev3_result_name_(DEV3_OK)[0] == 'o' && dev3_result_name_(DEV3_BUSY)[0] == 'b' &&
              dev3_result_name_(200)[0] == 'u' && dev3_view_name_(DEV3_VIEW_DONE)[0] == 'd' &&
              dev3_view_name_(DEV3_VIEW_NONE)[0] == 'n' && dev3_view_name_(200)[0] == 'n', "result and state names");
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
  uint8_t view = DEV3_VIEW_NONE;
  dev3_mig_get_(&view);
  uint8_t result = DEV3_ADMIT_OK;
  if (!g_dev3_mig_known || !dev3_delete_view_ok_(persist_index, view)) {
    result = DEV3_ADMIT_MIGRATION;
  } else {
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

static uint8_t dev3_count_admit_(int persist_index) {
  if (dev3_count_active_(dev3_keys_get_().state)) return DEV3_COUNT_BUSY;
  if (!dev3_lock_(0)) return DEV3_COUNT_LOCKED;
  uint8_t view;
  dev3_mig_get_(&view);
  uint8_t result = DEV3_COUNT_OK;
  if (view == DEV3_VIEW_WAITING || view == DEV3_VIEW_RUNNING) {
    result = DEV3_COUNT_LOCKED;
  } else if (dev3_count_active_(dev3_keys_get_().state)) {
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

// ── Deferred management task: the migration to v3 (v7.7.2.2, PLAN-067) ────
// The migration writes and erases NVS, so it runs on a task of its own (Rule 40). It waits for a valid clock, because a
// point is placed and judged by its time.

static void dev3_migration_task_(void *) {
  uint32_t now = dev3_clock_();
  while (now == 0) {
    vTaskDelay(pdMS_TO_TICKS(5000));
    now = dev3_clock_();
  }
  dev3_migrate_run_(now);
  vTaskDelete(nullptr);
}

// Starts the migration when something is left for it; otherwise it shows the state that an earlier run saved. Called at
// boot, after the restores (`retry` false), and by the hourly tick (`retry` true), which acts only after a run that stopped.
// It holds the v3 lock and reads the view under it, so that it never overlaps the erase of a delete and the hourly writer
// sees "waiting" before it writes (R11 re-audit, Gemini F-04); the hourly tick does not wait for the lock: it tries again an
// hour later. One probe of the store decides (Astra M2, Gemini F-12): an NVS error shows "failed", never "none".
static void schedule_history_migration_(bool retry) {
  if (!dev3_lock_(retry ? 0 : portMAX_DELAY)) return;
  if (dev3_delete_reserved_()) {
    dev3_unlock_();
    return;
  }
  if (dev3_import_reserved_() || dev3_count_active_(dev3_keys_get_().state)) {
    dev3_unlock_();
    return;
  }
  uint8_t view = DEV3_VIEW_NONE;
  dev3_mig_get_(&view);
  if (retry && view != DEV3_VIEW_FAILED) {
    dev3_unlock_();
    return;
  }
  MigrationState saved;
  int probe = -1;
  nvs_handle_t handle;
  const esp_err_t err = nvs_open_from_partition(HISTORY_PARTITION_LABEL, HISTORY_NAMESPACE, NVS_READONLY, &handle);
  if (err == ESP_ERR_NVS_NOT_FOUND) {
    probe = 0;   // no namespace yet: no key
  } else if (err == ESP_OK) {
    probe = dev3_migration_probe_(handle, &saved);
    nvs_close(handle);
  } else {
    // The store cannot be read: "failed", so that the hourly writer keeps the migration's room and the next hourly tick
    // tries again (R11 external round, X6).
    ESP_LOGE(TAG, "schedule_history_migration_: nvs_open_from_partition failed: %s", esp_err_to_name(err));
  }
  if (probe < 0) {
    dev3_mig_publish_(saved, DEV3_VIEW_FAILED);
  } else if (probe == 0) {
    const bool done = saved.state == DEV3_MIG_DONE;
    dev3_mig_publish_(done ? saved : MigrationState(), done ? DEV3_VIEW_DONE : DEV3_VIEW_NONE);
  } else {
    // "waiting" before the task exists: from here on the hourly writer writes nothing until the run ends.
    dev3_mig_publish_(saved, DEV3_VIEW_WAITING);
    if (xTaskCreate(dev3_migration_task_, "hist_mig3", 8192, nullptr, 1, nullptr) != pdPASS) {
      ESP_LOGE(TAG, "schedule_history_migration_: xTaskCreate failed");
      dev3_mig_publish_(saved, DEV3_VIEW_FAILED);
    }
  }
  g_dev3_mig_known = true;
  dev3_unlock_();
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

  // Accumulated per-cycle counters (written by callbacks, read after semaphore)
  uint32_t total_time_ms_ = 0;
  uint32_t recv_count_    = 0;
  uint32_t send_count_    = 0;

  // ── ESP-IDF ping callbacks ──────────────────────────────────────

  static void on_ping_success_(esp_ping_handle_t hdl, void* args) {
    uint32_t elapsed_ms = 0;
    esp_ping_get_profile(hdl, ESP_PING_PROF_TIMEGAP, &elapsed_ms, sizeof(elapsed_ms));
    auto* self = static_cast<PingAdapter*>(args);
    self->total_time_ms_ += elapsed_ms;
  }

  static void on_ping_timeout_(esp_ping_handle_t /*hdl*/, void* /*args*/) {
    // Counted in on_ping_end_ via send_count - recv_count
  }

  static void on_ping_end_(esp_ping_handle_t hdl, void* args) {
    auto* self = static_cast<PingAdapter*>(args);
    esp_ping_get_profile(hdl, ESP_PING_PROF_REQUEST, &self->send_count_, sizeof(self->send_count_));
    esp_ping_get_profile(hdl, ESP_PING_PROF_REPLY,   &self->recv_count_, sizeof(self->recv_count_));
    xSemaphoreGive(self->sem_);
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
      self->total_time_ms_ = 0;
      self->recv_count_    = 0;
      self->send_count_    = 0;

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

      esp_ping_start(hdl);
      // Wait for on_ping_end_ semaphore (timeout: 3 pings × 3s + 3 × 0.2s ≈ 10s; use 15s)
      bool completed = (xSemaphoreTake(self->sem_, pdMS_TO_TICKS(15000)) == pdTRUE);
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
static volatile bool s_import_ready = false;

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
    if (strcmp(p, "/api/import/begin") == 0) return true;
    if (strncmp(p, "/api/import/begin/single/", sizeof("/api/import/begin/single/") - 1) == 0) return true;
    if (strncmp(p, "/api/import/d/", sizeof("/api/import/d/") - 1) == 0) return true;
    if (strncmp(p, "/api/import/w/", sizeof("/api/import/w/") - 1) == 0) return true;
    if (strcmp(p, "/api/import/finish") == 0) return true;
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
      if (strcmp(p, "/api/import/begin") == 0) {
        handle_import_begin_(request, false, -1);
        return;
      }
      if (strncmp(p, "/api/import/begin/single/", 25) == 0) {
        const char *sid = p + 25;
        int idx = resolve_import_sensor_index_(sid);
        if (idx < 0) {
          send_json_error_(request, 400, "Unknown sensor ID in import path");
          return;
        }
        handle_import_begin_(request, true, idx);
        return;
      }
      if (strncmp(p, "/api/import/d/", 14) == 0) {
        handle_import_data_(request, p + 14, false);
        return;
      }
      if (strncmp(p, "/api/import/w/", 14) == 0) {
        handle_import_data_(request, p + 14, true);
        return;
      }
      if (strcmp(p, "/api/import/finish") == 0) {
        handle_import_finish_(request);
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
      const bool ready = import_active_ && s_import_ready && !import_prepare_active_;
      std::string body = ready ? "{\"ready\":true}" : "{\"ready\":false}";
      auto *resp = request->beginResponse(200, "application/json", body);
      add_common_headers_(resp);
      request->send(resp);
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

  // ── Import state ──────────────────────────────────────────────
  mutable bool import_active_{false};
  mutable uint16_t import_segments_written_{0};
  mutable HistoryMeta import_meta_;
  mutable SegmentSnapshot *import_snapshot_{nullptr};
  mutable volatile bool import_prepare_active_{false};

  // ── Single-sensor import state ────────────────────────────────
  mutable bool import_single_mode_{false};
  mutable int import_target_sensor_{-1};
  struct EpochSlotEntry { uint32_t hour_epoch; uint16_t slot; };
  mutable EpochSlotEntry *import_epoch_map_{nullptr};
  mutable uint16_t import_epoch_map_size_{0};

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
    if (retry_after_sec > 0) {
      char retry_after_buf[16];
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
    resp->print("{\"timestamp\":");
    resp->print((unsigned long)::time(nullptr));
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

  // send_snapshot_series_chunk_ formats one persisted snapshot series and sends
  // it via httpd_resp_send_chunk() without building a full response string.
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
    esp_err_t err = httpd_resp_send_chunk(req, nullptr, 0);
    if (err != ESP_OK) {
      if (prior_err == ESP_ERR_HTTPD_RESP_SEND && err == ESP_ERR_HTTPD_RESP_SEND) {
        ESP_LOGD(TAG, "%s final chunk skipped after client disconnect", context);
      } else {
        ESP_LOGW(TAG, "%s final chunk failed: %s",
                 context, esp_err_to_name(err));
      }
    }
  }

  static esp_err_t send_snapshot_series_chunk_(httpd_req_t *req,
                                               const SegmentSnapshot &snapshot,
                                               int sensor_idx,
                                               int series_kind) {
    if (sensor_idx < 0 || sensor_idx >= NUM_SENSORS) return ESP_OK;

    const HistEntry *entries = nullptr;
    int count = 0;
    if (series_kind == HISTORY_SERIES_TEMP) {
      entries = snapshot.temp[sensor_idx];
      count = snapshot.temp_counts[sensor_idx];
    } else {
      entries = snapshot.hum[sensor_idx];
      count = snapshot.hum_counts[sensor_idx];
    }

    char buf[512];
    int buf_pos = 0;

    for (int i = 0; i < count; i++) {
      const HistEntry &entry = entries[i];
      if (entry.epoch == 0) continue;

      esp_err_t err = append_csv_line_chunk_(req, buf, sizeof(buf), &buf_pos, entry);
      if (err != ESP_OK) return err;
    }

    return flush_chunk_buffer_(req, buf, &buf_pos);
  }

  // send_history_buffer_chunk_ formats RAM history entries and sends them via
  // httpd_resp_send_chunk() with the same CSV wire format.
  static esp_err_t send_history_buffer_chunk_(
      httpd_req_t *req, const HistoryBuffer &buf,
      uint32_t min_epoch_exclusive = 0) {
    char line_buf[512];
    int buf_pos = 0;

    for (int i = 0; i < buf.count(); i++) {
      HistEntry entry = buf.at_logical(i);
      if (entry.epoch == 0 || entry.epoch <= min_epoch_exclusive) continue;

      esp_err_t err = append_csv_line_chunk_(req, line_buf, sizeof(line_buf),
                                             &buf_pos, entry);
      if (err != ESP_OK) return err;
    }

    return flush_chunk_buffer_(req, line_buf, &buf_pos);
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

    if (!ram_only && dev3_migration_running_()) {
      // The migration moves points between the stores: a stream read now could miss some.
      send_json_error_(request, 503, "Migration in progress", 30);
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
    const int sent = dev_stream_history_(dev_idx, metric_idx, since_epoch, ram_only, sink, &stream);
    if (sent < 0 && stream.error == ESP_OK) {
      // The reader stopped on an NVS error or on a store that changed: the connection ends without the last chunk, so
      // that the client sees an incomplete response and not a shorter history.
      ESP_LOGW(TAG, "V2 history stream stopped: an NVS read failed or the store changed");
      httpd_sess_trigger_close(raw_req->handle, httpd_req_to_sockfd(raw_req));
      return;
    }
    esp_err_t err = stream.error;
    if (sent >= 0) err = flush_chunk_buffer_(raw_req, stream.buffer, &stream.pos);
    if (err != ESP_OK) {
      ESP_LOGW(TAG, "V2 history chunked send failed: %s", esp_err_to_name(err));
      finalize_chunked_response_(raw_req, "V2 history", err);
      return;
    }

    finalize_chunked_response_(raw_req, "V2 history");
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
      case DEV3_ADMIT_MIGRATION: send_json_error_(request, 409, "Migration not done"); break;
      case DEV3_ADMIT_RESERVED: send_json_error_(request, 409, "Delete already in progress"); break;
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


  // ── Import v1/v2 handlers ──────────────────────────────────────
  //
  //   POST /api/import/begin                  — multi: clear history, allocate buffer
  //   POST /api/import/begin/single/<sensor>  — single: build epoch map, allocate buffer (no erase)
  //   POST /api/import/d/<data>               — add data points (no NVS write)
  //   POST /api/import/w/<data>               — add data points AND write segment to NVS
  //   POST /api/import/finish                 — finalize metadata, restore RAM, free buffers
  //
  //   Data is encoded in the URL path as semicolon-delimited lines:
  //     sensor_id,series,epoch,value  (series is "temp" or "hum")
  //   The URL path is always preserved by all proxies including Cloudflare.
  //   /d/ adds data to the in-memory snapshot without writing.
  //   /w/ adds data then commits the snapshot to NVS (use for last batch of each segment).
  //
  //   Multi-sensor mode: erases all history, writes new segments sequentially.
  //   Single-sensor mode: preserves other sensors' data, merges into existing
  //   segments where they share the same hour epoch, creates new segments otherwise.

  int resolve_import_sensor_index_(const char *sensor_id) const {
    if (sensor_id == nullptr || sensor_id[0] == '\0') return -1;
    for (int i = 0; i < NUM_DEVICES; i++) {
      if (strcmp(devices[i].id, sensor_id) == 0) return i;
    }
    return -1;
  }

  int find_epoch_slot_(uint32_t hour_epoch) const {
    for (int i = 0; i < import_epoch_map_size_; i++) {
      if (import_epoch_map_[i].hour_epoch == hour_epoch) return (int) import_epoch_map_[i].slot;
    }
    return -1;
  }

  uint32_t get_snapshot_hour_epoch_(int sensor_idx) const {
    if (import_snapshot_ == nullptr || sensor_idx < 0) return 0;
    uint32_t min_epoch = UINT32_MAX;
    for (int n = 0; n < import_snapshot_->temp_counts[sensor_idx]; n++) {
      uint32_t e = import_snapshot_->temp[sensor_idx][n].epoch;
      if (e > 0 && e < min_epoch) min_epoch = e;
    }
    for (int n = 0; n < import_snapshot_->hum_counts[sensor_idx]; n++) {
      uint32_t e = import_snapshot_->hum[sensor_idx][n].epoch;
      if (e > 0 && e < min_epoch) min_epoch = e;
    }
    return (min_epoch == UINT32_MAX) ? 0 : (min_epoch - (min_epoch % 3600));
  }

  // Recalculate snapshot header first/last epoch from all sensor data.
  void recalculate_snapshot_epochs_(SegmentSnapshot *snap) const {
    uint32_t first = UINT32_MAX, last = 0;
    for (int i = 0; i < NUM_SENSORS; i++) {
      for (int n = 0; n < snap->temp_counts[i]; n++) {
        uint32_t e = snap->temp[i][n].epoch;
        if (e > 0 && e < first) first = e;
        if (e > last) last = e;
      }
      for (int n = 0; n < snap->hum_counts[i]; n++) {
        uint32_t e = snap->hum[i][n].epoch;
        if (e > 0 && e < first) first = e;
        if (e > last) last = e;
      }
    }
    snap->header.first_epoch = (first == UINT32_MAX) ? 0 : first;
    snap->header.last_epoch = last;
  }

  bool build_import_epoch_map_() {
    import_epoch_map_ = new (std::nothrow) EpochSlotEntry[PERSIST_SLOTS];
    if (import_epoch_map_ == nullptr) {
      ESP_LOGE(TAG, "Failed to allocate epoch-to-slot map (%u bytes)",
               (unsigned)(PERSIST_SLOTS * sizeof(EpochSlotEntry)));
      return false;
    }
    import_epoch_map_size_ = 0;

    nvs_handle_t handle;
    if (!open_history_nvs_(&handle, NVS_READONLY)) {
      delete[] import_epoch_map_;
      import_epoch_map_ = nullptr;
      return false;
    }

    HistoryMeta meta;
    if (!load_history_meta_(handle, &meta) || meta.valid_segments == 0) {
      nvs_close(handle);
      import_meta_ = meta;  // Use existing (possibly empty) meta as starting point.
      return true;
    }

    import_meta_ = meta;

    SegmentSnapshot *temp = allocate_snapshot_();
    if (temp == nullptr) {
      nvs_close(handle);
      return false;
    }

    int oldest_slot = (meta.next_slot + PERSIST_SLOTS - meta.valid_segments) % PERSIST_SLOTS;
    for (int i = 0; i < meta.valid_segments; i++) {
      maybe_yield_nvs_scan_(i);  // BUG-043: yield every 4 blobs to avoid HTTP task starvation
      int slot = (oldest_slot + i) % PERSIST_SLOTS;
      if (load_snapshot_from_handle_(handle, slot, temp)) {
        uint32_t hour_epoch = 0;
        if (temp->header.first_epoch > 0) {
          hour_epoch = temp->header.first_epoch - (temp->header.first_epoch % 3600);
        }
        if (hour_epoch > 0 && import_epoch_map_size_ < PERSIST_SLOTS) {
          import_epoch_map_[import_epoch_map_size_].hour_epoch = hour_epoch;
          import_epoch_map_[import_epoch_map_size_].slot = (uint16_t) slot;
          import_epoch_map_size_++;
        }
      }
    }

    delete temp;
    nvs_close(handle);
    ESP_LOGI(TAG, "Built epoch map: %u entries from %u valid segments",
             (unsigned) import_epoch_map_size_, (unsigned) meta.valid_segments);
    return true;
  }

  void cleanup_import_state_() {
    import_active_ = false;
    import_single_mode_ = false;
    import_target_sensor_ = -1;
    import_prepare_active_ = false;
    s_import_ready = false;
    if (import_snapshot_ != nullptr) {
      delete import_snapshot_;
      import_snapshot_ = nullptr;
    }
    if (import_epoch_map_ != nullptr) {
      delete[] import_epoch_map_;
      import_epoch_map_ = nullptr;
    }
    import_epoch_map_size_ = 0;
  }

  void finalize_import_snapshot_header_(uint32_t now_epoch) {
    if (import_snapshot_ == nullptr) return;
    recalculate_snapshot_epochs_(import_snapshot_);
    import_snapshot_->header.magic = HISTORY_META_MAGIC;
    import_snapshot_->header.version = HISTORY_META_VERSION;
    import_snapshot_->header.num_sensors = NUM_SENSORS;
    import_snapshot_->header.points_per_series = HISTORY_POINTS_PER_SERIES;
    import_snapshot_->header.points_per_segment = PERSIST_POINTS_PER_SEGMENT;
    import_snapshot_->header.saved_at_epoch = now_epoch > 0 ? now_epoch
        : import_snapshot_->header.last_epoch;
  }

  static void import_epoch_map_task_(void *arg) {
    auto *handler = static_cast<HistoryWebHandler*>(arg);
    if (handler == nullptr) {
      s_import_ready = false;
      vTaskDelete(nullptr);
      return;
    }

    if (!handler->build_import_epoch_map_()) {
      handler->cleanup_import_state_();
      handler->import_prepare_active_ = false;
      s_import_ready = false;
      ESP_LOGE(TAG, "Failed to build segment index for merge");
      vTaskDelete(nullptr);
      return;
    }

    handler->import_prepare_active_ = false;
    s_import_ready = true;
    ESP_LOGI(TAG, "Import epoch map ready");
    vTaskDelete(nullptr);
  }

  // import_snapshot_ (~6,710 B = sizeof(SegmentSnapshot)) is allocated on first call
  // to handle_import_begin_() and held until cleanup_import_state_() is called. If the
  // import session is abandoned (browser closed), this allocation is held until the
  // next /api/import/begin call or a reboot. This is accepted behaviour — the
  // allocation is bounded and a single session at a time is the expected pattern.
  // See Docs/decisions/SEC-ADR-001-residual-vulnerabilities.md RV-05 for rationale.
  void handle_import_begin_(AsyncWebServerRequest *request,
                            bool single_mode, int target_sensor) {
    if (!authenticate_management_(request)) return;

    if (!HISTORY_IMPORT_AVAILABLE) {
      send_json_error_(request, 409, "Import is not available in this firmware version");
      return;
    }

    if (import_prepare_active_) {
      send_json_error_(request, 409, "Import preparation already in progress");
      return;
    }

    // Clean up any leftover import state.
    cleanup_import_state_();
    s_import_ready = false;

    import_single_mode_ = single_mode;
    import_target_sensor_ = target_sensor;

    if (!single_mode) {
      // Multi-sensor mode: erase all history (original behavior).
      bool ok = clear_persisted_history_();
      if (!ok) {
        send_json_error_(request, 500, "Failed to clear history partition");
        return;
      }
      import_meta_ = default_history_meta_();
    }

    import_snapshot_ = allocate_snapshot_();
    if (import_snapshot_ == nullptr) {
      cleanup_import_state_();
      send_json_error_(request, 500, "Failed to allocate import buffer");
      return;
    }
    std::memset(import_snapshot_, 0, sizeof(SegmentSnapshot));

    import_active_ = true;
    import_segments_written_ = 0;

    if (single_mode) {
      import_prepare_active_ = true;
      BaseType_t created = xTaskCreate(import_epoch_map_task_, "imp_epoch",
                                       8192, (void*)this, 5, nullptr);
      if (created != pdPASS) {
        import_prepare_active_ = false;
        cleanup_import_state_();
        std::string err = "{\"ok\":false,\"message\":\"Failed to create import task\"}";
        auto *resp = request->beginResponse(500, "application/json", err.c_str());
        add_common_headers_(resp);
        request->send(resp);
        return;
      }
      ESP_LOGI(TAG, "Import begun (single-sensor: %s) - epoch map queued",
               devices[target_sensor].id);
    } else {
      s_import_ready = true;
      ESP_LOGI(TAG, "Import begun (multi) - history partition cleared");
    }

    std::string body = "{\"ok\":true,\"status\":\"queued\"}";
    auto *resp = request->beginResponse(200, "application/json", body.c_str());
    add_common_headers_(resp);
    request->send(resp);
  }

  void handle_import_data_(AsyncWebServerRequest *request,
                           const char *path_data, bool do_write) {
    if (!authenticate_management_(request)) return;

    if (!s_import_ready) {
      send_json_error_(request, 409, "Import not ready - poll /api/import/status");
      return;
    }

    if (!import_active_ || import_snapshot_ == nullptr) {
      send_json_error_(request, 409, "No import in progress. Call /api/import/begin first.");
      return;
    }

    if (path_data == nullptr || path_data[0] == '\0') {
      send_json_error_(request, 400, "No data in URL path");
      return;
    }

    const char *d_param = path_data;

    // Get current epoch for validation.
    uint32_t now_epoch = 0;
    {
      time_t t = ::time(nullptr);
      if (t > 1700000000) now_epoch = (uint32_t) t;
    }

    int accepted = 0;
    int rejected = 0;

    // Parse semicolon-delimited data lines from header.
    // Each line: sensor_id,series,epoch,value
    const char *pos = d_param;
    while (pos != nullptr && *pos != '\0') {
      // Extract one line (until ; or end).
      char line[80] = {};
      const char *sep = pos;
      while (*sep != '\0' && *sep != ';') sep++;
      size_t line_len = sep - pos;
      if (line_len >= sizeof(line)) line_len = sizeof(line) - 1;
      std::memcpy(line, pos, line_len);
      line[line_len] = '\0';

      // Advance past separator.
      if (*sep == ';') pos = sep + 1;
      else pos = sep;  // Stop at end.

      // Skip empty lines.
      if (line[0] == '\0') continue;

      // Parse: sensor_id,series,epoch,value
      char sid[32] = {};
      char ser[8] = {};
      unsigned int epoch = 0;
      float value = 0.0f;
      int parsed = sscanf(line, "%31[^,],%7[^,],%u,%f", sid, ser, &epoch, &value);

      if (parsed < 3) { rejected++; continue; }

      // Resolve sensor index.
      int sensor_idx = -1;
      for (int i = 0; i < NUM_DEVICES; i++) {
        if (strcmp(devices[i].id, sid) == 0) { sensor_idx = i; break; }
      }
      if (sensor_idx < 0) { rejected++; continue; }

      // Validate epoch.
      if (epoch == 0 || (now_epoch > 0 && epoch > now_epoch + 86400)) {
        rejected++; continue;
      }

      // Determine series.
      bool is_temp = (strcmp(ser, "temp") == 0);
      bool is_hum = (strcmp(ser, "hum") == 0);
      if (!is_temp && !is_hum) { rejected++; continue; }

      // Validate value ranges.
      if (parsed >= 4) {
        if (is_temp && (value < -50.0f || value > 80.0f)) { rejected++; continue; }
        if (is_hum && (value < 0.0f || value > 100.0f)) { rejected++; continue; }
      }

      // Place into snapshot.
      float store_value = (parsed >= 4) ? value : NAN;
      if (is_temp) {
        int idx = import_snapshot_->temp_counts[sensor_idx];
        if (idx < PERSIST_POINTS_PER_SEGMENT) {
          import_snapshot_->temp[sensor_idx][idx] = {epoch, store_value};
          import_snapshot_->temp_counts[sensor_idx]++;
          accepted++;
        } else { rejected++; }
      } else {
        int idx = import_snapshot_->hum_counts[sensor_idx];
        if (idx < PERSIST_POINTS_PER_SEGMENT) {
          import_snapshot_->hum[sensor_idx][idx] = {epoch, store_value};
          import_snapshot_->hum_counts[sensor_idx]++;
          accepted++;
        } else { rejected++; }
      }
    }

    // If write flag is set, commit this snapshot to NVS.
    int slot_written = -1;
    if (do_write && accepted > 0) {

      if (import_single_mode_ && import_target_sensor_ >= 0) {
        // ── Single-sensor merge write ──
        uint32_t hour_epoch = get_snapshot_hour_epoch_(import_target_sensor_);
        int existing_slot = (hour_epoch > 0) ? find_epoch_slot_(hour_epoch) : -1;

        nvs_handle_t handle;
        if (open_history_nvs_(&handle, NVS_READWRITE)) {
          if (existing_slot >= 0) {
            // Merge into existing segment: read, overlay target sensor, write back.
            SegmentSnapshot *existing = allocate_snapshot_();
            if (existing != nullptr) {
              if (load_snapshot_from_handle_(handle, existing_slot, existing)) {
                int si = import_target_sensor_;
                existing->temp_counts[si] = import_snapshot_->temp_counts[si];
                existing->hum_counts[si] = import_snapshot_->hum_counts[si];
                std::memcpy(existing->temp[si], import_snapshot_->temp[si],
                            sizeof(existing->temp[si]));
                std::memcpy(existing->hum[si], import_snapshot_->hum[si],
                            sizeof(existing->hum[si]));
                recalculate_snapshot_epochs_(existing);
                existing->header.saved_at_epoch = now_epoch > 0 ? now_epoch
                    : existing->header.last_epoch;

                char key[12];
                make_segment_key_(existing_slot, key, sizeof(key));
                esp_err_t err = nvs_set_blob(handle, key, existing, sizeof(*existing));
                if (err == ESP_OK) {
                  nvs_commit(handle);
                  import_segments_written_++;
                  slot_written = existing_slot;
                  if (existing->header.last_epoch > import_meta_.last_persist_epoch) {
                    import_meta_.last_persist_epoch = existing->header.last_epoch;
                  }
                }
              }
              delete existing;
            }
          } else {
            // New segment — no existing data at this hour. Write to next_slot.
            finalize_import_snapshot_header_(now_epoch);
            int slot = import_meta_.next_slot % PERSIST_SLOTS;
            char key[12];
            make_segment_key_(slot, key, sizeof(key));
            esp_err_t err = nvs_set_blob(handle, key, import_snapshot_,
                                          sizeof(*import_snapshot_));
            if (err == ESP_OK) {
              nvs_commit(handle);
              import_meta_.last_written_slot = slot;
              import_meta_.next_slot = (slot + 1) % PERSIST_SLOTS;
              if (import_meta_.valid_segments < PERSIST_SLOTS) import_meta_.valid_segments++;
              import_meta_.last_persist_epoch = import_snapshot_->header.last_epoch;
              import_segments_written_++;
              slot_written = slot;
              // Add to epoch map so subsequent segments at this hour can merge.
              if (hour_epoch > 0 && import_epoch_map_ != nullptr
                  && import_epoch_map_size_ < PERSIST_SLOTS) {
                import_epoch_map_[import_epoch_map_size_].hour_epoch = hour_epoch;
                import_epoch_map_[import_epoch_map_size_].slot = (uint16_t) slot;
                import_epoch_map_size_++;
              }
            }
          }
          nvs_close(handle);
        }

      } else {
        // ── Multi-sensor write (original behavior) ──
        finalize_import_snapshot_header_(now_epoch);

        nvs_handle_t handle;
        if (open_history_nvs_(&handle, NVS_READWRITE)) {
          int slot = import_meta_.next_slot % PERSIST_SLOTS;
          char key[12];
          make_segment_key_(slot, key, sizeof(key));

          esp_err_t err = nvs_set_blob(handle, key, import_snapshot_,
                                        sizeof(*import_snapshot_));
          if (err == ESP_OK) {
            nvs_commit(handle);
            import_meta_.last_written_slot = slot;
            import_meta_.next_slot = (slot + 1) % PERSIST_SLOTS;
            if (import_meta_.valid_segments < PERSIST_SLOTS) import_meta_.valid_segments++;
            import_meta_.last_persist_epoch = import_snapshot_->header.last_epoch;
            import_segments_written_++;
            slot_written = slot;
          }
          nvs_close(handle);
        }
      }

      // Clear snapshot for next segment.
      std::memset(import_snapshot_, 0, sizeof(SegmentSnapshot));
    }

    // Send response.
    auto *resp = request->beginResponseStream("application/json");
    add_common_headers_(resp);
    char num[64];
    resp->print("{\"ok\":true,");
    snprintf(num, sizeof(num), "\"accepted\":%d,\"rejected\":%d", accepted, rejected);
    resp->print(num);
    if (slot_written >= 0) {
      snprintf(num, sizeof(num), ",\"slot\":%d", slot_written);
      resp->print(num);
    }
    resp->print("}");
    request->send(resp);
  }

  void handle_import_finish_(AsyncWebServerRequest *request) {
    if (!authenticate_management_(request)) return;

    if (import_prepare_active_) {
      send_json_error_(request, 409, "Import preparation in progress - poll /api/import/status");
      return;
    }

    if (!import_active_) {
      send_json_error_(request, 409, "No import in progress");
      return;
    }

    uint16_t segs = import_segments_written_;
    bool was_single = import_single_mode_;

    // Free working buffers (snapshot, epoch map).
    if (import_snapshot_ != nullptr) {
      delete import_snapshot_;
      import_snapshot_ = nullptr;
    }
    if (import_epoch_map_ != nullptr) {
      delete[] import_epoch_map_;
      import_epoch_map_ = nullptr;
    }
    import_epoch_map_size_ = 0;

    if (segs == 0) {
      import_active_ = false;
      import_single_mode_ = false;
      import_target_sensor_ = -1;
      import_prepare_active_ = false;
      s_import_ready = false;
      auto *resp = request->beginResponseStream("application/json");
      add_common_headers_(resp);
      resp->print("{\"ok\":true,\"segments_written\":0,\"message\":\"Import finished with no segments\"}");
      request->send(resp);
      return;
    }

    // Save the accumulated metadata to NVS.
    nvs_handle_t handle;
    if (!open_history_nvs_(&handle, NVS_READWRITE)) {
      import_active_ = false;
      import_single_mode_ = false;
      import_target_sensor_ = -1;
      import_prepare_active_ = false;
      s_import_ready = false;
      send_json_error_(request, 500, "Failed to open NVS to finalize metadata");
      return;
    }
    bool meta_ok = save_history_meta_(handle, import_meta_);
    nvs_close(handle);

    if (!meta_ok) {
      import_active_ = false;
      import_single_mode_ = false;
      import_target_sensor_ = -1;
      import_prepare_active_ = false;
      s_import_ready = false;
      send_json_error_(request, 500, "Failed to write import metadata");
      return;
    }

    // Restore newest segments into RAM so charts work immediately.
    restore_from_nvs();

    import_active_ = false;
    import_single_mode_ = false;
    import_target_sensor_ = -1;
    import_prepare_active_ = false;
    s_import_ready = false;

    auto *resp = request->beginResponseStream("application/json");
    add_common_headers_(resp);
    char num[64];
    resp->print("{\"ok\":true,");
    snprintf(num, sizeof(num), "\"segments_written\":%u,", (unsigned) segs);
    resp->print(num);
    if (was_single) {
      resp->print("\"mode\":\"single\",");
    }
    resp->print("\"message\":\"Import complete, history restored to RAM\"}");
    request->send(resp);
    ESP_LOGI(TAG, "Import finished (%s) — %u segments written, RAM restored",
             was_single ? "single-sensor merge" : "multi-sensor replace",
             (unsigned) segs);
  }


  void handle_device_key_count_(AsyncWebServerRequest *request, const std::string &device_id) const {
    if (!authenticate_management_(request)) return;
    const int persist_index = dev3_persist_index_of_(device_id.c_str());
    if (persist_index < 0) {
      send_json_error_(request, 404, "Unknown device");
      return;
    }
    if (!dev3_lock_(0)) { send_json_error_(request, 409, "History store busy", 30); return; }
    const char *id = PERSIST_DEVICE_IDS[persist_index];
    const NvsKey meta3 = device3_meta_key_(id);
    unsigned counts[5] = {};
    nvs_handle_t handle;
    esp_err_t err = nvs_open_from_partition(HISTORY_PARTITION_LABEL, HISTORY_NAMESPACE, NVS_READONLY, &handle);
    if (err == ESP_OK) {
      size_t reads = 0;
      nvs_iterator_t iterator = nullptr;
      err = nvs_entry_find_in_handle(handle, NVS_TYPE_ANY, &iterator);
      while (err == ESP_OK) {
        nvs_entry_info_t info;
        err = nvs_entry_info(iterator, &info);
        maybe_yield_nvs_scan_(++reads);
        if (err != ESP_OK) break;
        ++counts[dev3_delete_key_class_(info.key, meta3.s)];
        err = nvs_entry_next(&iterator);
      }
      nvs_release_iterator(iterator);
      nvs_close(handle);
    }
    dev3_unlock_();
    if (err != ESP_ERR_NVS_NOT_FOUND && err != ESP_OK) {
      send_json_error_(request, 500, "NVS read failed");
      return;
    }

    httpd_req_t *raw_req = static_cast<httpd_req_t *>(*request);
    httpd_resp_set_type(raw_req, "application/json");
    httpd_resp_set_hdr(raw_req, "Cache-Control", "no-store");
    char chunk[160];
    int chunk_pos = snprintf(chunk, sizeof(chunk),
                             "{\"ok\":true,\"device\":\"%s\",\"d3\":%u,\"ds\":%u,\"dm\":%u,\"m3\":%u,\"total\":%u}",
                             id, counts[1], counts[2], counts[3], counts[4],
                             counts[1] + counts[2] + counts[3] + counts[4]);
    err = flush_chunk_buffer_(raw_req, chunk, &chunk_pos);
    finalize_chunked_response_(raw_req, "Device key count", err);
  }

  void handle_storage_stats_(AsyncWebServerRequest *request) const {
    if (request->hasParam("keys")) {
      handle_device_key_count_(request, request->getParam("keys")->value());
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

    HistoryMeta meta = default_history_meta_();
    bool namespace_initialized = false;
    nvs_handle_t handle;
    if (nvs_open_from_partition(HISTORY_PARTITION_LABEL, HISTORY_NAMESPACE, NVS_READONLY, &handle) == ESP_OK) {
      namespace_initialized = true;
      maybe_yield_nvs_scan_(0);
      load_history_meta_(handle, &meta);
      nvs_close(handle);
    }

    nvs_stats_t nvs_stats{};
    maybe_yield_nvs_scan_(1);
    esp_err_t nvs_stats_err = nvs_get_stats(HISTORY_PARTITION_LABEL, &nvs_stats);
    bool nvs_stats_ok = (nvs_stats_err == ESP_OK);

    uint32_t segment_size = (uint32_t) sizeof(SegmentSnapshot);
    uint32_t payload_bytes = (uint32_t) meta.valid_segments * segment_size;
    uint32_t payload_free_bytes =
        history_size > payload_bytes ? (history_size - payload_bytes) : 0;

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
             "\"partition_size_bytes\":%u,\"retention_days\":%u,\"segment_hours\":%u,",
             (unsigned) history_size,
             (unsigned) PERSIST_DAYS,
             (unsigned) PERSIST_SEGMENT_HOURS);
    append(num);

    snprintf(num, sizeof(num),
             "\"points_per_segment\":%u,\"segment_size_bytes\":%u,\"meta_size_bytes\":%u,",
             (unsigned) PERSIST_POINTS_PER_SEGMENT,
             (unsigned) segment_size,
             (unsigned) sizeof(HistoryMeta));
    append(num);

    snprintf(num, sizeof(num),
             "\"valid_segments\":%u,\"capacity_segments\":%u,",
             (unsigned) meta.valid_segments,
             (unsigned) PERSIST_SLOTS);
    append(num);

    snprintf(num, sizeof(num),
             "\"estimated_payload_bytes\":%u,\"estimated_free_payload_bytes\":%u,",
             (unsigned) payload_bytes,
             (unsigned) payload_free_bytes);
    append(num);

    snprintf(num, sizeof(num),
             "\"last_persist_epoch\":%u,\"namespace_initialized\":%s},",
             (unsigned) meta.last_persist_epoch,
             namespace_initialized ? "true" : "false");
    append(num);
    // The detailed restore report is requested with ?restore=1.
    const bool with_restore = request->hasParam("restore");
    snprintf(num, sizeof(num),
             "\"persist_v2\":{\"slots\":%u,\"min_free_entries\":%u,\"psram\":%s,\"budget_total\":%u,\"devices\":[",
             (unsigned) DEV_PERSIST_PROVISIONAL_SLOTS,
             (unsigned) DEV_PERSIST_MIN_FREE_ENTRIES,
             DEV_BUDGET_HAS_PSRAM ? "true" : "false",
             (unsigned) dev_budget_total_get_());
    append(num);
    for (int i = 0; i < PERSIST_DEVICE_COUNT; i++) {
      const DevicePersistStatus st = dev_persist_status_get_(i);
      snprintf(num, sizeof(num),
               "%s{\"id\":\"%s\",\"meta_key\":\"%s\",\"result\":\"%s\",",
               i == 0 ? "" : ",", PERSIST_DEVICE_IDS[i],
               device_meta_key_(PERSIST_DEVICE_IDS[i]).s,
               dev_persist_result_name_(st.last_result));
      append(num);
      snprintf(num, sizeof(num),
               "\"valid_segments\":%u,\"next_slot\":%u,\"last_persist_epoch\":%u,",
               (unsigned) st.valid_segments, (unsigned) st.next_slot,
               (unsigned) st.last_persist_epoch);
      append(num);
      snprintf(num, sizeof(num),
               "\"writes_ok\":%u,\"writes_skipped\":%u,\"writes_failed\":%u,\"budget_slots\":%u,\"ram_source\":\"%s\"%s",
               (unsigned) st.writes_ok, (unsigned) st.writes_skipped, (unsigned) st.writes_failed,
               (unsigned) dev_budget_get_(i), dev_ram_source_name_(dev_restore_get_(i).ram_source),
               with_restore ? "," : "}");
      append(num);
      if (with_restore) {
        dev_restore_json_(i, num, sizeof(num), 0);
        append(num);
        dev_restore_json_(i, num, sizeof(num), 1);
        append(num);
      }
    }
    append("]},");
    uint8_t mig_view = DEV3_VIEW_NONE;
    const MigrationState mig = dev3_mig_get_(&mig_view);
    snprintf(num, sizeof(num),
             "\"persist_v3\":{\"window_hours\":%u,\"points_per_window\":%u,",
             (unsigned) (DEV3_WINDOW_SECONDS / 3600), (unsigned) DEV3_POINTS);
    append(num);
    snprintf(num, sizeof(num),
             "\"migration\":{\"state\":\"%s\",\"old_segments\":%u,\"old_unreadable\":%u,\"no_room\":%u,",
             dev3_view_name_(mig_view), (unsigned) mig.old_segments, (unsigned) mig.old_unreadable, (unsigned) mig.no_room);
    append(num);
    snprintf(num, sizeof(num),
             "\"points\":%u,\"dropped\":%u,\"invalid\":%u,\"occupied\":%u,",
             (unsigned) mig.points, (unsigned) mig.dropped, (unsigned) mig.invalid, (unsigned) mig.occupied);
    append(num);
    snprintf(num, sizeof(num), "\"started\":%u,\"finished\":%u},",
             (unsigned) mig.started_epoch, (unsigned) mig.finished_epoch);
    append(num);
    const Dev3DeleteStatus deletion = dev3_delete_get_(nullptr);
    const int p = deletion.persist_index;
    snprintf(num, sizeof(num), "\"delete\":{\"state\":\"%s\",\"device\":\"%s\",\"erased\":%u,\"failed\":%u,\"finished\":%u},\"devices\":[",
             dev3_delete_state_name_(deletion.state), p >= 0 && p < PERSIST_DEVICE_COUNT ? PERSIST_DEVICE_IDS[p] : "*",
             (unsigned) deletion.erased, (unsigned) deletion.failed, (unsigned) deletion.finished_epoch);
    append(num);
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
               "\"writes_ok\":%u,\"writes_skipped\":%u,\"writes_failed\":%u,\"rejected\":%u,\"last_ms\":%u}",
               (unsigned) st.writes_ok, (unsigned) st.writes_skipped, (unsigned) st.writes_failed,
               (unsigned) st.rejected, (unsigned) st.last_ms);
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
    snprintf(num, sizeof(num), R"("persist_days":%d,)", PERSIST_DAYS);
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

    if (dev3_migration_running_()) {
      // The migration moves points between the stores: a stream read now could miss some.
      send_json_error_(request, 503, "Migration in progress", 30);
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
    if (sent < 0 && stream.error == ESP_OK) {
      // The reader stopped on an NVS error or on a store that changed: the connection ends without the last chunk, so
      // that the client sees an incomplete response and not a shorter history.
      ESP_LOGW(TAG, "History stream stopped: an NVS read failed or the store changed");
      httpd_sess_trigger_close(raw_req->handle, httpd_req_to_sockfd(raw_req));
      return;
    }
    esp_err_t err = stream.error;
    if (sent >= 0) err = flush_chunk_buffer_(raw_req, stream.buffer, &stream.pos);
    if (err != ESP_OK) {
      ESP_LOGW(TAG, "History chunked send failed: %s", esp_err_to_name(err));
      finalize_chunked_response_(raw_req, "History stream", err);
      return;
    }

    finalize_chunked_response_(raw_req, "History stream");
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

  restore_from_nvs();
  restore_all_devices_v2();
  restore_all_devices_v3();

  static auto *handler = new HistoryWebHandler(
      mgmt_username == nullptr ? std::string() : std::string(mgmt_username),
      mgmt_password == nullptr ? std::string() : std::string(mgmt_password),
      firmware_version == nullptr ? std::string("unknown") : std::string(firmware_version));
  base->add_handler(handler);
  schedule_history_migration_(false);

#if AGGREGATOR_ENABLED
  set_aggregator_poll_basic_auth_(mgmt_username, mgmt_password);
#endif

  ESP_LOGI(TAG,
           "handler registered (%d devices, %dh RAM, %d hourly slots in '%s', %d pts/segment)",
           NUM_DEVICES, HISTORY_HOURS, PERSIST_SLOTS,
           HISTORY_PARTITION_LABEL,
           PERSIST_POINTS_PER_SEGMENT);
  for (int i = 0; i < NUM_DEVICES; i++) {
    ESP_LOGI(TAG, "  [%d] %s -> /history/%s/{temp,hum}",
             i, devices[i].name, devices[i].id);
  }
  ESP_LOGI(TAG, "  management -> POST /api/reboot, POST /api/delete-data (Basic auth)");
  ESP_LOGI(TAG, "  import     -> POST /api/import/{begin,segment,finish} (Basic auth)");
  ESP_LOGI(TAG, "  storage    -> GET /api/storage-stats");
  ESP_LOGI(TAG, "  status     -> GET /api/status");
  ESP_LOGI(TAG, "  manifest -> GET /api/manifest (v2)");
  ESP_LOGI(TAG, "  storage -> dedicated NVS partition: %s / namespace: %s",
           HISTORY_PARTITION_LABEL, HISTORY_NAMESPACE);
}
