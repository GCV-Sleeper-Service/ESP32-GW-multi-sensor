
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
