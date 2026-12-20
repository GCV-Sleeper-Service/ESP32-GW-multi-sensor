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
