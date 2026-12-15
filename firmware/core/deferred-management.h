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
    s_delete_ram_done.store(number);
  });
  for (int i = 0; i < 300 && s_delete_ram_done.load() != number; ++i) {
    vTaskDelay(pdMS_TO_TICKS(100));
  }
  if (s_delete_ram_done.load() == number) return true;
  uint32_t claim = number;
  if (s_delete_ram_claim.compare_exchange_strong(claim, 0)) return false;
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
  dev3_delete_put_(status, false);
  dev3_unlock_();
  vTaskDelete(nullptr);
}

static uint8_t dev3_delete_admit_(int persist_index) {
  if (persist_index != DEV3_DELETE_ALL && (persist_index < 0 || persist_index >= PERSIST_DEVICE_COUNT)) {
    return DEV3_ADMIT_UNKNOWN;
  }
  if (!dev3_lock_(0)) return DEV3_ADMIT_LOCKED;
  uint8_t view = DEV3_VIEW_NONE;
  dev3_mig_get_(&view);
  uint8_t result = DEV3_ADMIT_OK;
  if (!g_dev3_mig_known || !dev3_delete_view_ok_(persist_index, view)) {
    result = DEV3_ADMIT_MIGRATION;
  } else if (dev3_delete_reserved_()) {
    result = DEV3_ADMIT_RESERVED;
  } else {
    Dev3DeleteStatus status;
    status.persist_index = persist_index;
    status.state = DEV3_DEL_SCHEDULED;
    dev3_delete_put_(status, true);
  }
  dev3_unlock_();
  return result;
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

