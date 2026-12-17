#pragma once
// ═══════════════════════════════════════════════════════════════════
// config-v7.7.3.1.h - hourly persistence with dedicated history NVS partition
// Source fragment: firmware/core/config.h. Assembled output: dashboard/sensor_history_multi.h.
//
// CSV import merges one device and metric into v3, using a session number in each data and finish path.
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
//   - Dashboard endpoints: reboot + delete history (Basic-auth protected with lockout); dashboard UI keeps centralized bindEvents() wiring and App.State write chokepoints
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
//   POST /api/import/begin/<device_id>/<metric_key> -> open a v3 import session (requires Basic auth)
//   POST /api/import/d/<n>/<data> -> queue points for the session (requires Basic auth)
//   POST /api/import/finish/<n> -> finish the session after its queue drains (requires Basic auth)
//   GET  /api/import/status -> status and point counts for the last session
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
