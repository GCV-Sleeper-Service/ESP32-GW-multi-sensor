static void reboot_task_(void *param) {
  (void) param;
  vTaskDelay(pdMS_TO_TICKS(250));
  esp_restart();
  vTaskDelete(nullptr);
}

static void schedule_reboot_() {
  xTaskCreate(reboot_task_, "hist_reboot", 2048, nullptr, 1, nullptr);
}

// ── Deferred management task: delete-data ─────────────────────────────────
// Runs NVS erase on its own stack so the httpd task (hardcoded 4 KB by
// ESPHome/ESP-IDF) is never exposed to NVS frames.
// Pattern mirrors the existing schedule_reboot_() / reboot_task_ pair.

static volatile bool s_delete_data_in_progress = false;

static void delete_data_task_(void *) {
  if (!dev3_delete_begin_()) {   // v7.7.2.2: under the v3 lock, never while a migration waits or runs
    s_delete_data_in_progress = false;
    vTaskDelete(nullptr);
    return;
  }
  bool ok = clear_persisted_history_();
  dev3_delete_end_(ok);
  if (!ok) {
    ESP_LOGE(TAG, "delete_data task: clear_persisted_history_() failed");
  }
  s_delete_data_in_progress = false;
  vTaskDelete(nullptr);
}

static void schedule_delete_data_() {
  BaseType_t ret = xTaskCreate(delete_data_task_, "hist_delete", 8192, nullptr, 1, nullptr);
  if (ret != pdPASS) {
    ESP_LOGE(TAG, "schedule_delete_data_: xTaskCreate failed (ret=%d)", (int)ret);
    s_delete_data_in_progress = false;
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

