#!/usr/bin/env node
/**
 * generate-fixtures.js
 *
 * Generates deterministic JSON and CSV fixtures for the mock server.
 */
'use strict';

const fs = require('fs');
const path = require('path');

const FIXTURES_ROOT = path.join(__dirname);
const VARIANTS_ROOT = path.join(FIXTURES_ROOT, 'variants');
const ROOT = path.join(__dirname, '..', '..');
const VERSION = 'v7.7.3.3';

const SENSOR_LIBRARY = [
  { id: 'office', name: 'Office', tempBase: 21.4, humBase: 44 },
  { id: 'first_floor', name: 'First Floor', tempBase: 19.2, humBase: 51 },
  { id: 'outside', name: 'Outside', tempBase: 8.1, humBase: 68 },
  { id: 'garage', name: 'Garage', tempBase: 12.8, humBase: 57 },
];

// Network device always appended to every variant — reflects the real firmware
// configuration where wan_ping is present alongside BLE environmental sensors.
const WAN_PING_DEVICE = {
  id: 'wan_ping',
  name: 'WAN Latency',
  category: 'network',
  adapter: 'icmp_ping',
  source: { target: '8.8.8.8' },
};

// System device (external_push) — included in system + mixed variants.
const NAS01_DEVICE = {
  id: 'nas01',
  name: 'NAS Health',
  category: 'system',
  adapter: 'external_push',
  source: {},
};

const ANCHOR_EPOCH_SEC = 1741694400; // 2025-03-11 12:00:00 UTC
const POINTS = 96;
const INTERVAL_SEC = 15 * 60;
const WINDOW_SEC = 6 * 3600; // DEV3_WINDOW_SECONDS

function pseudoRand(seed) {
  const x = Math.sin(seed + 1) * 10000;
  return x - Math.floor(x);
}

function buildCsvLines(sensorIdx, series, base) {
  const lines = [];
  for (let i = 0; i < POINTS; i++) {
    const ts = ANCHOR_EPOCH_SEC - (POINTS - 1 - i) * INTERVAL_SEC;
    const noise = (pseudoRand(sensorIdx * 1000 + i + (series === 'hum' ? 5000 : 0)) - 0.5) * 2.0;
    const val = (base + noise).toFixed(2);
    lines.push(`${ts},${val}`);
  }
  return lines.join('\n') + '\n';
}

function materializeSensors(sensors) {
  return sensors.map((sensor, idx) => ({
    id: sensor.id,
    name: sensor.name,
    mac: sensor.mac || null,
    category: sensor.category || 'environmental',
    adapter: sensor.adapter || 'thermopro_ble',
    source: sensor.source || null,
    tempBase: typeof sensor.tempBase === 'number' ? sensor.tempBase : (18.0 + idx * 2.1),
    humBase: typeof sensor.humBase === 'number' ? sensor.humBase : (42 + idx * 7),
  }));
}

function readManifestSensors(manifestPath) {
  const absolute = path.isAbsolute(manifestPath) ? manifestPath : path.join(ROOT, manifestPath);
  const payload = JSON.parse(fs.readFileSync(absolute, 'utf8'));
  const sensors = Array.isArray(payload) ? payload : payload.sensors;
  if (!Array.isArray(sensors) || sensors.length === 0) {
    throw new Error(`Manifest has no sensors: ${manifestPath}`);
  }
  return materializeSensors(sensors);
}

function fixtureManifestV1(sensors) {
  // Legacy v1 format: only environmental (BLE) sensors, id/name only
  return sensors
    .filter(s => !s.adapter || s.adapter === 'thermopro_ble')
    .map(({ id, name }) => ({ id, name }));
}

const PING_METRICS = [
  {
    key: 'ping_ms',
    name: 'Latency',
    unit: 'ms',
    unit_symbol: 'ms',
    class: 'analog_numeric',
    data_type: 'float',
    bounds: { min: 0, max: 10000 },
    history: true,
    history_suffix: 'ping_ms',
    display: { precision: 0, chart: true },
  },
  {
    key: 'success_pct',
    name: 'Success Rate',
    unit: 'percent',
    unit_symbol: '%',
    class: 'analog_numeric',
    data_type: 'float',
    bounds: { min: 0, max: 100 },
    history: true,
    history_suffix: 'success_pct',
    display: { precision: 0, chart: true },
  },
];

const SYSTEM_METRICS = [
  {
    key: 'cpu_pct',
    name: 'CPU Usage',
    unit: 'percent',
    unit_symbol: '%',
    class: 'analog_numeric',
    data_type: 'float',
    bounds: { min: 0, max: 100 },
    history: false,
    history_suffix: '',
    display: { precision: 0, chart: true },
  },
  {
    key: 'ram_pct',
    name: 'RAM Usage',
    unit: 'percent',
    unit_symbol: '%',
    class: 'analog_numeric',
    data_type: 'float',
    bounds: { min: 0, max: 100 },
    history: false,
    history_suffix: '',
    display: { precision: 0, chart: true },
  },
  {
    key: 'disk_pct',
    name: 'Disk Usage',
    unit: 'percent',
    unit_symbol: '%',
    class: 'analog_numeric',
    data_type: 'float',
    bounds: { min: 0, max: 100 },
    history: false,
    history_suffix: '',
    display: { precision: 0, chart: true },
  },
  {
    key: 'uptime_hrs',
    name: 'Uptime',
    unit: 'hours',
    unit_symbol: 'h',
    class: 'analog_numeric',
    data_type: 'float',
    bounds: { min: 0, max: 87600 },
    history: false,
    history_suffix: '',
    display: { precision: 1, chart: false },
  },
];

function fixtureManifestV2(sensors, tag) {
  const envMetrics = [
    {
      key: 'temp',
      name: 'Temperature',
      unit: 'celsius',
      unit_symbol: '°C',
      class: 'analog_numeric',
      data_type: 'float',
      bounds: { min: -50, max: 80 },
      history: true,
      history_suffix: 'temp',
      display: { precision: 1, chart: true },
    },
    {
      key: 'hum',
      name: 'Humidity',
      unit: 'percent',
      unit_symbol: '%',
      class: 'analog_numeric',
      data_type: 'float',
      bounds: { min: 0, max: 100 },
      history: true,
      history_suffix: 'hum',
      display: { precision: 1, chart: true },
    },
  ];
  const source = tag || 'mock';

  const sensorEntries = sensors.map(s => {
    if (!s.adapter || s.adapter === 'thermopro_ble') {
      return {
        id: s.id,
        name: s.name,
        category: s.category || 'environmental',
        adapter: 'thermopro_ble',
        source: { mac: s.mac || null },
        measurements: envMetrics.map(m => ({
          key: m.key,
          history_url: `/history/${s.id}/${m.history_suffix}`,
        })),
      };
    }
    if (s.adapter === 'icmp_ping') {
      return {
        id: s.id,
        name: s.name,
        category: s.category || 'network',
        adapter: 'icmp_ping',
        source: s.source || {},
        measurements: PING_METRICS.map(m => ({
          key: m.key,
          history_url: `/api/v2/history/${s.id}/${m.history_suffix}`,
        })),
      };
    }
    if (s.adapter === 'external_push') {
      const measurements = SYSTEM_METRICS.map(m => {
        const entry = { key: m.key };
        if (m.history) {
          entry.history_url = `/api/v2/history/${s.id}/${m.history_suffix}`;
        }
        return entry;
      });
      return {
        id: s.id,
        name: s.name,
        category: s.category || 'system',
        adapter: 'external_push',
        source: s.source || {},
        measurements,
      };
    }
    return {
      id: s.id,
      name: s.name,
      category: s.category || 'unknown',
      adapter: s.adapter,
      measurements: [],
    };
  });

  return {
    ok: true,
    schema_version: 2,
    source: source,
    version: VERSION,
    gateway: {
      id: 'gw-main',
      name: 'Main Gateway',
      role: 'satellite',
      hardware: 'ESP32-C3',
      firmware_version: VERSION,
      api_version: 'v2',
    },
    history: {
      backend: 'nvs',
      retention_hours: 1080,
      ram_window_hours: 24,
      sample_interval_seconds: 900,
    },
    sensor_count: sensors.length,
    metrics: envMetrics.concat(PING_METRICS, SYSTEM_METRICS),
    sensors: sensorEntries,
  };
}

// The key of a device's v3 meta, as device3_meta_key_() builds it: m3_ and the FNV-1a hash of the device id.
function deviceMetaKey(id) {
  let hash = 0x811c9dc5;
  for (const byte of Buffer.from(id)) hash = Math.imul(hash ^ byte, 0x01000193) >>> 0;
  return 'm3_' + hash.toString(16).padStart(8, '0');
}

// The answer of GET /api/storage-stats after the boot, field by field as handle_storage_stats_() sends it (v7.7.3.3).
// Each stored device holds the 6 h windows of its history files: one d3_ key for each window, and one m3_ key.
function writeStorageStats(targetDir, sensors) {
  let d3Keys = 0;
  let metaKeys = 0;
  const devices = sensors.filter(s => s.adapter !== 'external_push').map(sensor => {
    const metrics = sensor.adapter === 'icmp_ping' ? ['ping_ms', 'success_pct'] : ['temp', 'hum'];
    const windows = metrics.flatMap(metric => fs.readFileSync(path.join(targetDir, `history-${sensor.id}-${metric}.csv`), 'utf8')
      .split('\n').filter(Boolean).map(line => Math.floor(parseInt(line, 10) / WINDOW_SEC)));
    const oldest = windows.length ? Math.min(...windows) : 0;
    const newest = windows.length ? Math.max(...windows) : 0;
    d3Keys += new Set(windows).size;
    if (windows.length) metaKeys++;
    return {
      id: sensor.id, meta_key: deviceMetaKey(sensor.id), result: 'pending', evicted: 0,
      oldest: oldest * WINDOW_SEC, newest: newest * WINDOW_SEC, restored: windows.length,
      writes_ok: 0, writes_skipped: 0, writes_failed: 0, rejected: 0, span: 0, last_ms: 0,
    };
  });
  const usedEntries = d3Keys ? 15 * d3Keys + 4 * metaKeys + 1 : 0;
  fs.writeFileSync(path.join(targetDir, 'storage-stats.json'), JSON.stringify({
    ok: true,
    layout: {
      nvs_bytes: 16384, otadata_bytes: 8192, phy_init_bytes: 4096, ota_0_bytes: 1769472, ota_1_bytes: 1769472,
      history_bytes: 524288, coredump_bytes: 65536,
    },
    nvs_stats: {
      available: true, used_entries: usedEntries, free_entries: 16128 - usedEntries, total_entries: 16128,
      namespace_count: d3Keys ? 1 : 0,
    },
    history: { partition_label: 'history', namespace: 'histv631', partition_size_bytes: 524288, namespace_initialized: d3Keys > 0 },
    persist_v3: {
      window_hours: WINDOW_SEC / 3600,
      points_per_window: WINDOW_SEC / INTERVAL_SEC,
      delete: { state: 'none', device: '*', erased: 0, failed: 0, finished: 0, stack_free: 0 },
      keys: { state: 'none', device: '', d3: 0, ds: 0, dm: 0, m3: 0, total: 0, finished: 0, stack_free: 0 },
      census: {
        state: 'none', total: 0, old_meta: 0, old_seg: 0, m3_mig: 0, other: 0, other_ns: 0, foreign_over: 0,
        finished: 0, stack_free: 0, devices: [], foreign: [],
      },
      devices,
    },
  }, null, 2) + '\n');
}

function writeFixtureSet(targetDir, sensors, tag) {
  fs.mkdirSync(targetDir, { recursive: true });
  const legacyManifest = fixtureManifestV1(sensors);
  const v2Manifest = fixtureManifestV2(sensors, tag || 'mock');
  const role = (tag || 'mock') === 'aggregator' ? 'aggregator' : 'satellite';

  fs.writeFileSync(path.join(targetDir, 'sensors.json'), JSON.stringify(legacyManifest, null, 2) + '\n');
  fs.writeFileSync(path.join(targetDir, 'manifest.json'), JSON.stringify(v2Manifest, null, 2) + '\n');
  fs.writeFileSync(path.join(targetDir, 'api-status.json'), JSON.stringify({
    ok: true,
    role: role,
    id: v2Manifest.gateway.id || 'gw-main',
  }, null, 2) + '\n');
  sensors.forEach((sensor, idx) => {
    if (!sensor.adapter || sensor.adapter === 'thermopro_ble') {
      fs.writeFileSync(path.join(targetDir, `history-${sensor.id}-temp.csv`), buildCsvLines(idx, 'temp', sensor.tempBase));
      fs.writeFileSync(path.join(targetDir, `history-${sensor.id}-hum.csv`), buildCsvLines(idx, 'hum', sensor.humBase));
    } else if (sensor.adapter === 'icmp_ping') {
      // Stub history files for ping device (RAM-only, no data at this phase)
      fs.writeFileSync(path.join(targetDir, `history-${sensor.id}-ping_ms.csv`), '');
      fs.writeFileSync(path.join(targetDir, `history-${sensor.id}-success_pct.csv`), '');
    } else if (sensor.adapter === 'external_push') {
      // System metrics are live-only (history disabled): remove stale CSV fixtures.
      fs.rmSync(path.join(targetDir, `history-${sensor.id}-cpu_pct.csv`), { force: true });
      fs.rmSync(path.join(targetDir, `history-${sensor.id}-ram_pct.csv`), { force: true });
      fs.rmSync(path.join(targetDir, `history-${sensor.id}-disk_pct.csv`), { force: true });
    }
  });
  writeStorageStats(targetDir, sensors);
}

function buildPingCsvLines(metricKey, pointCount) {
  // Anchor 24h in the past so timestamps are within last 24h
  const anchor = ANCHOR_EPOCH_SEC;
  const lines = [];
  for (let i = 0; i < pointCount; i++) {
    const ts = anchor - (pointCount - 1 - i) * INTERVAL_SEC;
    let val;
    if (metricKey === 'ping_ms') {
      // Realistic WAN ping latency: 15 ms median, ±10 ms noise, clamped to 5–50 ms.
      // Mirrors the acceptable range from the firmware ICMP adapter (ESP32-C3 to 8.8.8.8).
      const noise = (pseudoRand(i * 37 + 7) - 0.5) * 20.0;
      val = Math.max(5, Math.min(50, 15 + noise)).toFixed(1);
    } else {
      // success_pct: 95–100%. 95% minimum reflects realistic transient packet loss;
      // 100% maximum reflects nominal healthy WAN connection.
      const noise = pseudoRand(i * 41 + 3) * 5.0;
      val = Math.min(100, 95 + noise).toFixed(1);
    }
    lines.push(`${ts},${val}`);
  }
  return lines.join('\n') + '\n';
}

function generateMixedFixtures() {
  // Mixed variant: 2 ThermoPro BLE sensors + 1 wan_ping network device + 1 nas01 system device
  const bleSensors = materializeSensors(SENSOR_LIBRARY.slice(0, 2));
  const pingSensor = materializeSensors([WAN_PING_DEVICE])[0];
  const sysSensor = materializeSensors([NAS01_DEVICE])[0];
  const sensors = [...bleSensors, pingSensor, sysSensor];
  const dir = path.join(VARIANTS_ROOT, 'mixed');

  writeFixtureSet(dir, sensors, 'mixed');

  // Overwrite stub ping CSV files with realistic data (12 points per metric)
  const PING_POINTS = 12;
  fs.writeFileSync(
    path.join(dir, 'history-wan_ping-ping_ms.csv'),
    buildPingCsvLines('ping_ms', PING_POINTS)
  );
  fs.writeFileSync(
    path.join(dir, 'history-wan_ping-success_pct.csv'),
    buildPingCsvLines('success_pct', PING_POINTS)
  );
  writeStorageStats(dir, sensors); // the ping files changed

  console.log(`generated variant: mixed -> ${dir}`);
}

function generateSystemFixtures() {
  // System variant: 2 ThermoPro BLE sensors + 1 wan_ping network device + 1 nas01 system device
  const bleSensors = materializeSensors(SENSOR_LIBRARY.slice(0, 2));
  const pingSensor = materializeSensors([WAN_PING_DEVICE])[0];
  const sysSensor = materializeSensors([NAS01_DEVICE])[0];
  const sensors = [...bleSensors, pingSensor, sysSensor];
  const dir = path.join(VARIANTS_ROOT, 'system');

  writeFixtureSet(dir, sensors, 'system');

  // Overwrite stub ping CSV files with realistic data (12 points per metric)
  const PING_POINTS = 12;
  fs.writeFileSync(
    path.join(dir, 'history-wan_ping-ping_ms.csv'),
    buildPingCsvLines('ping_ms', PING_POINTS)
  );
  fs.writeFileSync(
    path.join(dir, 'history-wan_ping-success_pct.csv'),
    buildPingCsvLines('success_pct', PING_POINTS)
  );
  writeStorageStats(dir, sensors); // the ping files changed

  console.log(`generated variant: system -> ${dir}`);
}

function writeVariant(count) {
  const bleSensors = materializeSensors(SENSOR_LIBRARY.slice(0, count));
  const sensors = [...bleSensors, materializeSensors([WAN_PING_DEVICE])[0]];
  const dir = path.join(VARIANTS_ROOT, `${count}sensor`);
  writeFixtureSet(dir, sensors, `${count}sensor`);
  console.log(`generated variant: ${count}sensor -> ${dir}`);
}

(function main() {
  const args = process.argv.slice(2);
  let targetCount = null;
  let overwriteBaseline = false;
  let manifestPath = '';

  for (let i = 0; i < args.length; i++) {
    if (args[i] === '--count' && args[i + 1]) {
      targetCount = parseInt(args[i + 1], 10);
      i++;
    } else if (args[i] === '--overwrite-baseline') {
      overwriteBaseline = true;
    } else if (args[i] === '--manifest') {
      const next = args[i + 1];
      if (next && !next.startsWith('--')) {
        manifestPath = next;
        i++;
      } else {
        manifestPath = 'config/sensors.json';
      }
    }
  }

  if (manifestPath) {
    const sensors = readManifestSensors(manifestPath);
    if (!overwriteBaseline) {
      console.error('--manifest requires --overwrite-baseline so the root mock fixtures stay aligned with the active repo configuration.');
      process.exit(1);
    }
    writeFixtureSet(FIXTURES_ROOT, sensors, 'active-manifest');
    console.log(`baseline fixtures overwritten from manifest: ${manifestPath}`);
    process.exit(0);
  }

  if (targetCount !== null) {
    if (targetCount < 1 || targetCount > 4) {
      console.error('Error: --count must be 1, 2, 3, or 4');
      process.exit(1);
    }
    writeVariant(targetCount);
    if (overwriteBaseline) {
      writeFixtureSet(FIXTURES_ROOT, materializeSensors(SENSOR_LIBRARY.slice(0, targetCount)), `${targetCount}sensor`);
      console.log(`baseline fixtures overwritten with ${targetCount} sensor(s)`);
    }
    process.exit(0);
  }

  [1, 2, 3, 4].forEach(writeVariant);
  generateMixedFixtures();
  generateSystemFixtures();
  // The root set and the aggregator set are kept by hand; only their storage-stats.json is computed.
  [FIXTURES_ROOT, path.join(VARIANTS_ROOT, 'aggregator')].forEach(dir =>
    writeStorageStats(dir, JSON.parse(fs.readFileSync(path.join(dir, 'manifest.json'), 'utf8')).sensors));
  if (overwriteBaseline) {
    console.error('Warning: --overwrite-baseline requires either --count N or --manifest <path>. Skipped baseline overwrite.');
  }
})();
