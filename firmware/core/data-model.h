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
// ── SENSOR COUNT CONFIGURATION GUIDE (v7.7.2.1) ──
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
// The CSV import writes the old engine's keys, which v7.7.2.2 no longer reads: it answers 409 until the per-device import
// of v7.7.3.1 (operator, 2026-12-11).
static constexpr bool HISTORY_IMPORT_AVAILABLE = false;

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
  uint32_t reserved = 0;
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
