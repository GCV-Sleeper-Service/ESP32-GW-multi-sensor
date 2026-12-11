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
    ESP_LOGW(TAG, "History partition '%s' needs erase/re-init: %s",
             HISTORY_PARTITION_LABEL, esp_err_to_name(err));
    esp_err_t erase_err = nvs_flash_erase_partition(HISTORY_PARTITION_LABEL);
    if (erase_err != ESP_OK) {
      ESP_LOGE(TAG, "nvs_flash_erase_partition(%s) failed: %s",
               HISTORY_PARTITION_LABEL, esp_err_to_name(erase_err));
      return erase_err;
    }
    err = nvs_flash_init_partition(HISTORY_PARTITION_LABEL);
    if (err == ESP_OK || err == ESP_ERR_NVS_INVALID_STATE) {
      return ESP_OK;
    }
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

static bool clear_persisted_history_() {
  esp_err_t err = nvs_flash_erase_partition(HISTORY_PARTITION_LABEL);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "nvs_flash_erase_partition(%s) failed: %s",
             HISTORY_PARTITION_LABEL, esp_err_to_name(err));
    return false;
  }
  err = ensure_history_nvs_ready_();
  if (err != ESP_OK) return false;

  clear_runtime_histories_();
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

static int dev_stream_history_(int device_index, int metric_index, uint32_t since_epoch, bool ram_only,
                               DevHistorySink sink, void *ctx) {
  if (sink == nullptr || device_index < 0 || device_index >= NUM_DEVICES) return -1;
  const SensorEntity &device = devices[device_index];
  if (metric_index < 0 || metric_index >= device.metric_count) return -1;
  const HistoryBuffer *history = device.metric_states[metric_index].history;
  if (history == nullptr) return -1;

  uint32_t newest = 0;
  int sent = 0;
  auto emit = [&](const HistEntry &point) {
    if (point.epoch < since_epoch || point.epoch <= newest) return true;
    if (!sink(ctx, point)) return false;
    newest = point.epoch;
    sent++;
    return true;
  };

  nvs_handle_t handle;
  if (!ram_only && nvs_open_from_partition(HISTORY_PARTITION_LABEL, HISTORY_NAMESPACE, NVS_READONLY, &handle) == ESP_OK) {
    const bool complete = [&]() {
      int reads = 0;
      int persist_index = 0;
      while (persist_index < PERSIST_DEVICE_COUNT &&
             std::strcmp(PERSIST_DEVICE_IDS[persist_index], device.id) != 0) persist_index++;
      int row = 0;
      for (int i = 0; i < metric_index; i++) {
        if (device.metric_states[i].history != nullptr) row++;
      }

      DeviceHistoryMeta meta;
      const uint16_t mark = dev_layout_mark_(device_index);
      bool have_ring = false;
      if (persist_index < PERSIST_DEVICE_COUNT) {
        maybe_yield_nvs_scan_(++reads);
        have_ring = load_device_meta_(handle, device.id, &meta) == 1 &&
                    std::strncmp(meta.device_id, device.id, sizeof(meta.device_id)) == 0 &&
                    meta.metric_count == PERSIST_METRIC_COUNTS[persist_index] &&
                    meta.points_per_segment == PERSIST_POINTS_PER_SEGMENT &&
                    (meta.reserved == 0 || meta.reserved == mark) &&
                    dev_row_buffer_(device_index, meta.metric_count - 1) != nullptr &&
                    row < meta.metric_count &&
                    dev_ring_consistent_(meta.max_slots, meta.next_slot, meta.valid_segments);
      }

      DeviceSegment segment;
      const int ring_count = have_ring ? meta.valid_segments : 0;
      const int ring_start = have_ring ? (meta.next_slot + meta.max_slots - ring_count) % meta.max_slots : 0;
      const bool unmarked_ok = (meta.reserved_tail[0] & DEV_META_MARKED_RING) == 0;
      auto read_ring = [&](int index) {
        const int slot = (ring_start + index) % meta.max_slots;
        const NvsKey key = device_segment_key_(device.id, slot);
        size_t size = sizeof(segment);
        maybe_yield_nvs_scan_(++reads);
        if (nvs_get_blob(handle, key.s, &segment, &size) != ESP_OK || size != sizeof(segment) ||
            !dev_segment_valid_(segment, meta.metric_count, mark, unmarked_ok)) return false;
        return dev_segment_newest_(segment) <= meta.last_persist_epoch ||
               (meta.reserved == 0 && slot != meta.next_slot);
      };

      // Keep the first contributing segment while streaming the older history.
      int first_ring = 0;
      uint32_t cut = 0;
      for (; first_ring < ring_count; first_ring++) {
        if (!read_ring(first_ring) || segment.counts[row] == 0) continue;
        cut = segment.data[row][0].epoch;
        for (int i = 1; i < segment.counts[row]; i++) {
          if (segment.data[row][i].epoch < cut) cut = segment.data[row][i].epoch;
        }
        break;
      }

      if (device_index < NUM_SENSORS && metric_index < 2 && (cut == 0 || since_epoch < cut)) {
        HistoryMeta old_meta;
        maybe_yield_nvs_scan_(++reads);
        if (load_history_meta_(handle, &old_meta)) {
          const int oldest = (old_meta.next_slot + PERSIST_SLOTS - old_meta.valid_segments) % PERSIST_SLOTS;
          SegmentSnapshot snapshot;
          for (int i = 0; i < old_meta.valid_segments; i++) {
            maybe_yield_nvs_scan_(++reads);
            if (!load_snapshot_from_handle_(handle, (oldest + i) % PERSIST_SLOTS, &snapshot)) continue;
            const HistEntry *entries = metric_index == 0 ? snapshot.temp[device_index] : snapshot.hum[device_index];
            const int count = metric_index == 0 ? snapshot.temp_counts[device_index] : snapshot.hum_counts[device_index];
            for (int p = 0; p < count; p++) {
              if ((cut == 0 || entries[p].epoch < cut) && !emit(entries[p])) return false;
            }
          }
        }
      }

      for (int i = first_ring; i < ring_count; i++) {
        if (i != first_ring && !read_ring(i)) continue;
        for (int p = 0; p < segment.counts[row]; p++) {
          if (!emit(segment.data[row][p])) return false;
        }
      }
      return true;
    }();
    nvs_close(handle);
    if (!complete) return -1;
  }

  for (int i = 0; i < history->count(); i++) {
    if (!emit(history->at_logical(i))) return -1;
  }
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

