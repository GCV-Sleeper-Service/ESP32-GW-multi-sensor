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

