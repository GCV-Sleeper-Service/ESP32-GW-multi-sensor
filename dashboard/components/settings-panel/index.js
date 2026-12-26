function exportSensorCSV(sensorId, sensorName) {
  var statusEl = document.getElementById('export-status');
  if (statusEl) statusEl.textContent = 'Fetching ' + sensorName + '...';

  var sensor = { id: sensorId, name: sensorName };
  Promise.all([
    getGatewayExportMeta(),
    fetchSensorHistoryRows(sensor)
  ]).then(function(results) {
    var meta = results[0];
    var rows = results[1];
    var csv = buildSingleSensorCsv(meta, sensor, rows);
    triggerCsvDownload(csv, 'gateway-history-' + getExportSensorPrefix(sensor) + '-' + currentExportDateTag() + '.csv');
    if (statusEl) statusEl.textContent = sensorName + ' exported (' + rows.length + ' rows) \u2714';
  }).catch(function(e) {
    if (statusEl) statusEl.textContent = 'Export failed: ' + e.message;
  });
}

function exportAllCSV() {
  var statusEl = document.getElementById('export-status');
  if (statusEl) statusEl.textContent = 'Fetching merged history...';

  var sensors = SENSORS.slice();
  Promise.all([
    getGatewayExportMeta(),
    fetchAllSensorHistoryRowsSequentially(sensors, function(idx, sensor, total) {
      if (statusEl) statusEl.textContent = 'Fetching merged history (' + (idx + 1) + '/' + total + '): ' + sensor.name + '...';
    })
  ]).then(function(results) {
    var meta = results[0];
    var history = results[1];
    var csv = buildMergedSensorCsv(meta, sensors, history.rows);
    var rowCount = csv.split(/\r?\n/).filter(Boolean).length - 1;
    if (history.failed.length) {
      var names = history.failed.map(function(sensor) { return sensor.name; }).join(', ');
      if (!rowCount) {
        if (statusEl) statusEl.textContent = 'Export failed: ' + names + ' failed; no rows, no file';
        return;
      }
      var ids = history.failed.map(function(sensor) { return sensor.id; }).join('-');
      var filename = 'gateway-history-multi-partial-without-' + ids + '-' + currentExportDateTag() + '.csv';
      triggerCsvDownload(csv, filename);
      if (statusEl) statusEl.textContent = 'Merged export incomplete: ' + names + ' failed; ' +
        rowCount + ' rows of the other devices in ' + filename;
      return;
    }
    triggerCsvDownload(csv, 'gateway-history-multi-' + currentExportDateTag() + '.csv');
    if (statusEl) statusEl.textContent = 'Merged export ready (' + rowCount + ' rows) \u2714';
  }).catch(function(e) {
    if (statusEl) statusEl.textContent = 'Export failed: ' + e.message;
  });
}

var _backupInFlight = false;

async function backupAllDevices() {
  if (_backupInFlight) return;
  var statusEl = document.getElementById('export-status');
  if (!window._manifest) {
    if (statusEl) statusEl.textContent = 'Backup failed: no manifest; reload the page';
    return;
  }

  var stored = importStoredSeries(window._manifest);
  var series = Array.from(stored.keys()).sort();
  var lines = ['device,metric,epoch,value'];
  var seriesWritten = 0;
  var label = '';
  _backupInFlight = true;
  try {
    for (var i = 0; i < series.length; i++) {
      label = series[i];
      var entry = stored.get(label);
      if (statusEl) statusEl.textContent = 'Backup: reading ' + label + ' (' + (i + 1) + '/' + series.length + ')...';
      var response = await authFetch(ESP_HOST + '/api/v2/history/' + encodeURIComponent(entry.device) + '/' +
        encodeURIComponent(entry.metric), { cache: 'no-store' });
      if (response.status !== 200) throw new Error('HTTP ' + response.status);
      var text = await response.text();
      var points = new Map();
      text.split(/\r?\n/).forEach(function(line) {
        if (line === '') return;
        var fields = line.split(',');
        if (fields.length !== 2 || !/^[+-]?\d+$/.test(fields[0].trim())) {
          throw new Error('expected epoch,value');
        }
        var epoch = BigInt(fields[0]);
        var value = fields[1];
        if (value.trim().toLowerCase() === 'nan') value = '';
        if (!points.has(epoch)) points.set(epoch, value);
      });
      if (points.size) {
        seriesWritten++;
        var epochs = Array.from(points.keys()).sort(function(a, b) { return a < b ? -1 : a > b ? 1 : 0; });
        epochs.forEach(function(epoch) {
          lines.push(entry.device + ',' + entry.metric + ',' + epoch + ',' + points.get(epoch));
        });
      }
      if (i + 1 < series.length) await delay(300);
    }
    var filename = 'gateway-backup-' + sensorSlug(getExportGatewayHostname()) + '-' + currentExportDateTag() + '.csv';
    triggerCsvDownload(lines.join('\n') + '\n', filename);
    if (statusEl) statusEl.textContent = 'Backup ready: ' + (lines.length - 1) + ' points of ' + seriesWritten +
      ' series in ' + filename + ' \u2714';
  } catch (error) {
    if (statusEl) statusEl.textContent = 'Backup failed: ' + label + ': ' + error.message + '; run it again';
  } finally {
    _backupInFlight = false;
  }
}


function resetHistoryVisuals() {
  App.State.resetAvgHistoryStore();
  historyPoints = 0;
  liveAvgPoints = 0;
  SENSORS.forEach(function(s) {
    ensureHistoryStore(s.id);
    updateMinMax([], s.id, true);
    updateMinMax([], s.id, false);
  });
  if (chartsReady) {
    tempAvgChart.data.datasets.forEach(function(ds) { ds.data = []; });
    humAvgChart.data.datasets.forEach(function(ds) { ds.data = []; });
    document.getElementById('tempAvgNoData').classList.remove('hidden');
    document.getElementById('humAvgNoData').classList.remove('hidden');
    tempAvgChart.update('none');
    humAvgChart.update('none');
  }
  totalPoints = 0;
  document.getElementById('pointCount').textContent = '0 data points';
  updateBadge();
}


function applyStorageStats(data) {
  var statusEl = document.getElementById('storage-status');
  if (!data || !data.ok || !data.history || !data.layout) {
    if (statusEl) statusEl.textContent = 'Storage statistics unavailable';
    return;
  }
  var h = data.history, l = data.layout, ns = data.nvs_stats || {};
  var layoutText = 'nvs ' + formatBytes(l.nvs_bytes) +
                   ' | otadata ' + formatBytes(l.otadata_bytes) +
                   ' | phy ' + formatBytes(l.phy_init_bytes) +
                   ' | ota_0 ' + formatBytes(l.ota_0_bytes) +
                   ' | ota_1 ' + formatBytes(l.ota_1_bytes) +
                   ' | history ' + formatBytes(l.history_bytes) +
                   ' | coredump ' + formatBytes(l.coredump_bytes);
  var set = function(id, text) {
    var el = document.getElementById(id);
    if (el) el.textContent = text;
  };
  var nvsUsage = 'unavailable';
  var nvsFree = 'unavailable';
  var nvsNs = 'unavailable';
  if (ns.available && ns.total_entries > 0) {
    var pct = ((ns.used_entries * 100) / ns.total_entries).toFixed(1) + '%';
    nvsUsage = String(ns.used_entries) + ' / ' + String(ns.total_entries) + ' entries (' + pct + ')';
    nvsFree = String(ns.free_entries) + ' entries';
    nvsNs = String(ns.namespace_count);
  }
  set('st-layout', layoutText);
  set('st-history-size', formatBytes(h.partition_size_bytes));
  set('st-nvs-usage', nvsUsage);
  set('st-nvs-free', nvsFree);
  set('st-nvs-ns', nvsNs);
  var v3 = data.persist_v3;
  set('st-store', v3
    ? 'v3: ' + v3.window_hours + ' h windows, ' + v3.points_per_window + ' points per metric'
    : 'unavailable');
  renderStorageDevices(data.persist_v3);
  if (statusEl) {
    statusEl.textContent = ns.available ? '' : 'Live NVS entry statistics are unavailable on this build.';
  }
}

var _deleteInFlight = false;

function setDeleteInFlight(active) {
  _deleteInFlight = active;
  updateDeleteButtons();
}

function updateDeleteButtons() {
  var disabled = _deleteInFlight || isImportActive();
  document.querySelectorAll('#st-devices button[data-delete-device]').forEach(function(button) {
    button.disabled = disabled;
  });
}

function renderStorageDevices(v3) {
  var el = document.getElementById('st-devices');
  if (!el) return;
  if (!v3 || !Array.isArray(v3.devices) || !v3.devices.length) {
    el.textContent = '';
    return;
  }
  var rows = v3.devices.map(function(device) {
    var range = device.oldest && device.newest
      ? formatEpochLocal(device.oldest) + ' – ' + formatEpochLocal(device.newest)
      : 'no stored windows';
    var cells = [device.id, range, device.result, device.evicted].map(function(value) {
      return '<td>' + escHtml(String(value)) + '</td>';
    });
    return '<tr>' + cells.join('') + '<td><button type="button" data-delete-device="' +
      escAttr(device.id) + '"' + (_deleteInFlight || isImportActive() ? ' disabled' : '') + '>Delete</button></td></tr>';
  });
  el.innerHTML = '<table><thead><tr><th>Device</th><th>Stored range</th><th>Result</th>' +
    '<th>Evicted</th><th>Action</th></tr></thead><tbody>' + rows.join('') + '</tbody></table>';
}

function deleteDeviceHistory(deviceId) {
  if (_deleteInFlight || isImportActive()) return;
  setDeleteInFlight(true);
  if (!confirm('Delete stored history for ' + deviceId + '?')) {
    setDeleteInFlight(false);
    return;
  }
  var auth = isAuthenticated() ? Promise.resolve(true) : requestAuth('history deletion');
  return auth.then(function(granted) {
    if (!granted || !isAuthenticated()) {
      document.getElementById('st-delete-status').textContent = 'Delete cancelled';
      return;
    }
    return authFetch(ESP_HOST + '/api/v2/history/' + encodeURIComponent(deviceId), {
      method: 'DELETE',
      cache: 'no-store'
    }).then(function(response) {
      if (response.status === 202) return pollDeleteResult(deviceId, 0);
      return response.json().catch(function() { return {}; }).then(function(data) {
        throw new Error(data.message || ('HTTP ' + response.status));
      });
    });
  }).catch(function(err) {
    document.getElementById('st-delete-status').textContent = 'Delete failed: ' + err.message;
  }).finally(function() {
    setDeleteInFlight(false);
  });
}

function pollDeleteResult(deviceId, attempt) {
  if (attempt >= 180) {
    document.getElementById('st-delete-status').textContent =
      'Delete of ' + deviceId + ': no result after 3 minutes. Refresh the storage statistics.';
    return;
  }
  return new Promise(function(resolve) {
    setTimeout(resolve, 1000);
  }).then(function() {
    return loadStorageStats(0).catch(function() { return null; });
  }).then(function(data) {
    var result = data && data.persist_v3 && data.persist_v3.delete;
    if (result && result.device === deviceId) {
      var statusEl = document.getElementById('st-delete-status');
      if (result.state === 'done') {
        var deleted = 'Deleted the history of ' + deviceId + ' (' + result.erased + ' keys).';
        statusEl.textContent = deleted;
        return Promise.resolve().then(function() { return reloadDeviceHistory(deviceId); }).catch(function(error) {
          document.getElementById('st-delete-status').textContent =
            deleted + ' History not reloaded: ' + error.message + '; reload the page.';
        });
      }
      if (result.state === 'failed') {
        statusEl.textContent = 'Delete of ' + deviceId + ' failed after ' + result.erased +
          ' keys; ' + result.failed + ' could not be erased.';
        return;
      }
      if (result.state === 'refused') {
        statusEl.textContent = 'Delete of ' + deviceId +
          ' refused: a stored meta names another device or cannot be read. Nothing was erased.';
        return;
      }
    }
    return pollDeleteResult(deviceId, attempt + 1);
  });
}

// BUG-037: in-flight guard prevents concurrent /api/storage-stats requests;
// internal retries (attempt > 0) bypass the guard since they are sequential (LESSON-OPS-050)
var _storageStatsInFlight = false;

function loadStorageStats(attempt) {
  if (isImportActive()) return Promise.resolve(null);
  var tryNum = Number(attempt || 0);
  if (_storageStatsInFlight && tryNum === 0) return Promise.resolve(null);
  _storageStatsInFlight = true;
  var statusEl = document.getElementById('storage-status');
  if (statusEl) {
    statusEl.textContent = tryNum === 0
      ? 'Refreshing storage statistics...'
      : 'Retrying storage statistics (' + (tryNum + 1) + '/3)...';
  }
  return authFetch(ESP_HOST + '/api/storage-stats', {cache:'no-store'})
    .then(function(r) { if (!r.ok) throw new Error('HTTP ' + r.status); return r.json(); })
    .then(function(data) { _storageStatsInFlight = false; applyStorageStats(data); return data; })
    .catch(function(err) {
      if (tryNum < 2) {
        return new Promise(function(resolve) {
          setTimeout(resolve, 600 * (tryNum + 1));
        }).then(function() {
          return loadStorageStats(tryNum + 1);
        });
      }
      _storageStatsInFlight = false;
      if (statusEl) {
        var hint = (window.location.protocol === 'file:')
          ? ' Check fallback host and CORS headers.'
          : '';
        statusEl.textContent = 'Storage stats failed: ' + err.message + hint;
      }
      throw err;
    });
}


var importState = {
  active: false,
  startedAt: 0
};
var pollingLiveIntervalId = null;
var pollingDeviceIntervalId = null;
var storageStatsIntervalId = null;
var statusSnapshotIntervalId = null;
var historyBootstrapTimerId = null;
var historyBootstrapConsumed = false;
