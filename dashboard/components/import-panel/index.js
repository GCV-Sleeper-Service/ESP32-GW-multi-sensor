function importHistoryData() {
  var statusEl = document.getElementById('mgmt-status');
  var fileInput = document.getElementById('importFileInput');
  if (!fileInput) return;
  if (isImportActive()) {
    if (statusEl) statusEl.textContent = 'Import already in progress...';
    return;
  }

  // Reset file input so re-selecting the same file triggers change.
  fileInput.value = '';
  fileInput.onchange = function() {
    var file = fileInput.files && fileInput.files[0];
    if (!file) return;
    if (statusEl) statusEl.textContent = 'Reading file...';
    var reader = new FileReader();
    reader.onload = function(e) {
      processImportFile(e.target.result, file.name);
    };
    reader.onerror = function() {
      if (statusEl) statusEl.textContent = 'Failed to read file';
    };
    reader.readAsText(file);
  };
  fileInput.click();
}

function processImportFile(csvText, fileName) {
  var statusEl = document.getElementById('mgmt-status');
  if (statusEl) statusEl.textContent = 'Parsing CSV...';
  var result = parseImportCsv(csvText);
  if (result.error) {
    if (statusEl) statusEl.textContent = 'Import error: ' + result.error;
    return;
  }
  if (!result.sessions.length) {
    if (statusEl) statusEl.textContent = 'No importable points found in file';
    return;
  }

  var count = result.sessions.reduce(function(total, session) { return total + session.points.length; }, 0);
  var names = result.sessions.map(function(session) { return session.device + '/' + session.metric; });
  var message = 'Import ' + count + ' points of ' + fileName + ' in ' + names.length + ' series: ' + names.join(', ') +
    '.\nPoints the board already holds keep their values; nothing is erased.';
  if (result.skipped.length) message += '\nSkipped (not stored on this board): ' + result.skipped.join(', ') + '.';
  if (!confirm(message + '\nContinue?')) {
    if (statusEl) statusEl.textContent = 'Import cancelled';
    return;
  }
  return executeImport(result.sessions, statusEl);
}

function importStoredSeries(manifest) {
  var stored = new Map();
  if (!manifest) return stored;
  var historyKeys = new Set((manifest.metrics || []).filter(function(metric) {
    return metric.history === true;
  }).map(function(metric) { return metric.key; }));
  (manifest.sensors || []).forEach(function(sensor) {
    if (sensor.category !== 'environmental' && sensor.category !== 'network') return;
    (sensor.measurements || []).forEach(function(metric) {
      if (metric.history === true || historyKeys.has(metric.key)) {
        stored.set(sensor.id + '/' + metric.key, { device: sensor.id, metric: metric.key });
      }
    });
  });
  return stored;
}

function resolveImportColumn(column, metricKeys) {
  if (column.endsWith('_temp_f') || column.endsWith('_dewpoint_c')) return null;
  var suffix = column.endsWith('_temp_c') ? '_temp_c' : column.endsWith('_humidity_pct') ? '_humidity_pct' : '';
  if (suffix) {
    return { device: column.slice(0, -suffix.length), metric: suffix === '_temp_c' ? 'temp' : 'hum' };
  }
  var key = metricKeys.find(function(metric) { return column.endsWith('_' + metric); });
  return key ? { device: column.slice(0, -key.length - 1), metric: key } : null;
}

function formatImportValue(text) {
  var value = text.trim();
  if (value === '') return '';
  if (!/^[+-]?(?:\d+(?:\.\d*)?|\.\d+)(?:[eE][+-]?\d+)?$/.test(value)) return null;
  var number = Number(value);
  return Number.isFinite(Math.fround(number)) ? String(number) : null;
}

function parseImportCsv(csvText) {
  var lines = csvText.split(/\r?\n/).map(function(line, index) {
    return { text: line, number: index + 1 };
  }).filter(function(line) { return line.text.trim() !== ''; });
  var result = { error: null, sessions: [], skipped: [] };
  if (lines.length < 2) {
    result.error = 'File too short (need header + data)';
    return result;
  }

  function columns(text) {
    var fields = [];
    var start = 0;
    var quoted = false;
    for (var i = 0; i < text.length; i++) {
      if (text[i] === '"') quoted = !quoted;
      if (text[i] === ',' && !quoted) {
        fields.push(text.slice(start, i));
        start = i + 1;
      }
    }
    fields.push(text.slice(start));
    return fields.map(function(field) {
      var trimmed = field.trim();
      if (trimmed.startsWith('"') && trimmed.endsWith('"')) return trimmed.slice(1, -1).replace(/""/g, '"');
      return trimmed;
    });
  }

  var manifest = window._manifest;
  var stored = importStoredSeries(manifest);
  var metricKeys = Array.from(new Set(Array.from(stored.values()).map(function(series) { return series.metric; })
    .concat((manifest && manifest.metrics || []).map(function(metric) { return metric.key; }))));
  metricKeys.sort(function(a, b) { return b.length - a.length; });
  var exportIds = new Map();
  stored.forEach(function(series) { exportIds.set(sensorSlug(series.device), series.device); });
  var seriesByName = new Map();
  var skipped = new Set();

  function append(device, metric, epoch, text, allowEmpty) {
    if (!/^\d{1,10}$/.test(epoch) || Number(epoch) > 4294967295) return;
    var value = formatImportValue(text);
    if (value === null || (!allowEmpty && value === '')) return;
    var name = device + '/' + metric;
    if (!stored.has(name)) {
      skipped.add(name);
      return;
    }
    if (!seriesByName.has(name)) seriesByName.set(name, { device: device, metric: metric, points: [] });
    seriesByName.get(name).points.push([Number(epoch), value]);
  }

  var header = columns(lines[0].text).map(function(column) { return column.toLowerCase(); });
  var longFormat = header.join(',') === 'device,metric,epoch,value';
  if (longFormat) {
    for (var n = 1; n < lines.length; n++) {
      var row = columns(lines[n].text);
      if (row.length !== 4 || !row[0] || !row[1]) {
        result.error = 'Line ' + lines[n].number + ' is not device,metric,epoch,value';
        return result;
      }
      append(row[0], row[1], row[2], row[3], true);
    }
  } else {
    var timestamp = header.indexOf('timestamp');
    if (timestamp < 0) {
      result.error = 'Missing "timestamp" column or a device,metric,epoch,value header';
      return result;
    }
    var wide = header.map(function(column) { return resolveImportColumn(column, metricKeys); });
    if (!wide.some(function(series) {
      return series && stored.has(exportIds.get(series.device) + '/' + series.metric);
    })) {
      result.error = 'No column of a stored metric in the header';
      return result;
    }
    lines.slice(1).forEach(function(line) {
      var row = columns(line.text);
      wide.forEach(function(series, index) {
        if (!series || !row[index] || !row[timestamp]) return;
        var device = exportIds.get(series.device) || series.device;
        append(device, series.metric, row[timestamp], row[index], false);
      });
    });
  }
  result.sessions = Array.from(seriesByName.keys()).sort().map(function(name) { return seriesByName.get(name); });
  result.skipped = Array.from(skipped).sort();
  return result;
}

function buildImportDataPaths(number, points) {
  var prefix = '/api/import/d/' + number + '/';
  var paths = [];
  var path = prefix;
  points.slice().sort(function(a, b) { return a[0] - b[0]; }).forEach(function(point) {
    var item = point[0] + ',' + point[1];
    if (path.length > prefix.length && path.length + 1 + item.length >= 480) {
      paths.push(path);
      path = prefix;
    }
    path += (path.length === prefix.length ? '' : ';') + item;
  });
  if (path.length > prefix.length) paths.push(path);
  return paths;
}

function safeJsonResponse(r) {
  var status = r.status;
  return r.text().then(function(body) {
    if (!r.ok) throw new Error('HTTP ' + status + ': ' + body.substring(0, 100));
    try { return JSON.parse(body); }
    catch(e) { throw new Error('HTTP ' + status + ' non-JSON: ' + body.substring(0, 100)); }
  });
}

async function importPost(path) {
  var controller = new AbortController();
  var timer = setTimeout(function() { controller.abort(); }, 60000);
  try {
    var response = await authFetch(ESP_HOST + path, {
      method: 'POST',
      cache: 'no-store',
      headers: { 'Content-Type': 'application/x-www-form-urlencoded' },
      body: 'a=1',
      signal: controller.signal
    });
    var body = await response.json().catch(function() { return null; });
    if (!body || typeof body !== 'object' || Array.isArray(body)) body = null;
    return {
      ok: response.ok,
      status: response.status,
      body: body,
      message: (body && body.message) || 'HTTP ' + response.status
    };
  } finally {
    clearTimeout(timer);
  }
}

async function importPostData(path, statusEl, attempt) {
  var result = await importPost(path);
  if (result.status === 409 && result.message === 'Import queue full' && attempt < 300) {
    if (statusEl) statusEl.textContent = 'Import queue full; sending the request again...';
    await delay(1000);
    return importPostData(path, statusEl, attempt + 1);
  }
  if (!result.ok) throw new Error(result.message);
  if (!result.body) throw new Error('data request: a malformed answer (not JSON)');
  return result.body;
}

async function waitImportStatus(session, number, attempt) {
  for (var poll = attempt; poll < 600; poll++) {
    await delay(1000);
    var status = await authFetch(ESP_HOST + '/api/import/status', { cache: 'no-store' })
      .then(safeJsonResponse).catch(function() { return null; });
    if (status && status.device === session.device && status.metric === session.metric && status.session === number &&
        (status.state === 'done' || status.state === 'failed' || status.state === 'expired')) return status;
  }
  throw new Error('no result after 10 minutes');
}

async function runImportSession(session, idx, total, statusEl) {
  var series = session.device + '/' + session.metric;
  var progress = series + ' (' + (idx + 1) + '/' + total + ')';
  if (statusEl) statusEl.textContent = 'Importing ' + progress + '...';

  function stop(message) {
    var error = new Error(message);
    error.stopImport = true;
    throw error;
  }

  function unknown(phase, message) {
    stop(series + ': the outcome of the ' + phase + ' is unknown (' + message +
      '): it was not sent again, and no later session was sent');
  }

  async function postOnce(path, phase) {
    var result;
    try { result = await importPost(path); }
    catch (error) { unknown(phase, error.message); }
    if (!result.ok) {
      if (phase === 'begin' && result.status === 409 && result.message === 'Clock not set') stop(result.message);
      throw new Error(result.message);
    }
    if (!result.body) unknown(phase, 'a malformed answer (not JSON)');
    return result.body;
  }

  var begin = await postOnce('/api/import/begin/' + encodeURIComponent(session.device) + '/' +
    encodeURIComponent(session.metric), 'begin');
  var number = begin.session;
  if (!Number.isInteger(number) || number < 1 || number > 4294967295) {
    unknown('begin', 'a malformed answer (session ' + String(number) + ' is not a number from 1 to 4294967295)');
  }
  var paths = buildImportDataPaths(number, session.points);
  for (var i = 0; i < paths.length; i++) {
    if (statusEl) statusEl.textContent = 'Importing ' + progress + ': request ' + (i + 1) + ' / ' + paths.length + '...';
    await importPostData(paths[i], statusEl, 0);
  }
  if (statusEl) statusEl.textContent = 'Finishing ' + series + '...';
  await postOnce('/api/import/finish/' + number, 'finish');
  return waitImportStatus(session, number, 0);
}

async function executeImport(sessions, statusEl) {
  if (isImportActive()) {
    if (statusEl) statusEl.textContent = 'Import already in progress...';
    return;
  }
  importState.active = true;
  if (statusEl) statusEl.textContent = 'Authenticating...';
  var suspended = false;
  try {
    await requestAuth('history import');
    if (!isAuthenticated()) {
      if (statusEl) statusEl.textContent = 'Import cancelled';
      return;
    }
    suspendDashboardNetworkActivity(statusEl);
    suspended = true;
    var parts = [];
    var allDone = true;
    for (var i = 0; i < sessions.length; i++) {
      var session = sessions[i];
      var series = session.device + '/' + session.metric;
      try {
        var status = await runImportSession(session, i, sessions.length, statusEl);
        if (status.state !== 'done') allDone = false;
        parts.push(series + ' ' + status.state + ' (written ' + status.written + ', kept ' + status.kept +
          ', invalid ' + status.invalid + ', span ' + status.span + ', full ' + status.full + ', room ' + status.room + ')');
      } catch (error) {
        if (error.stopImport) throw error;
        allDone = false;
        parts.push(series + ' failed: ' + error.message);
      }
    }
    if (statusEl) statusEl.textContent = (allDone ? 'Import complete: ' : 'Import finished with errors: ') +
      parts.join('; ') + (allDone ? ' \u2714' : '');
  } catch (error) {
    if (statusEl) statusEl.textContent = error.message === 'Authentication cancelled'
      ? 'Import cancelled' : 'Import failed: ' + error.message;
  } finally {
    if (suspended) {
      resetHistoryVisuals();
      resumeDashboardNetworkActivity();
      loadHistory();
      loadStorageStats().catch(function() {});
    } else {
      importState.active = false;
    }
  }
}
