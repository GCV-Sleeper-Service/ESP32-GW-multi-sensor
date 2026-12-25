// @ts-check
/**
 * tests/browser/storage-delete.spec.js
 * v7.7.2.3 (#219, PLAN-087): the settings panel shows the v3 store, and a device's Delete button sends
 * DELETE /api/v2/history/<id> behind the login and shows the result of persist_v3.delete.
 * v7.7.3.1 (#263): after a delete only that device is cleared and loaded again (E5); one delete at a time.
 * v7.7.3.2 (#274 item 1): a done delete whose history reload fails still reads as done; no Delete while the panel's
 * own import runs (the board's import never erases, a delete between two of its sessions would lose the first).
 */
'use strict';
const { test, expect } = require('@playwright/test');
const crypto = require('crypto');
const { loadDashboard, stopDashboardNetwork } = require('./test-helpers');

// A login made for this run only, never a fixed one (R12 external round, H8).
const TEST_USER = 'test-' + crypto.randomBytes(4).toString('hex');
const TEST_PASS = crypto.randomBytes(12).toString('hex');
const TEST_AUTH = 'Basic ' + Buffer.from(TEST_USER + ':' + TEST_PASS).toString('base64');

function stats(deleteState) {
  return {
    ok: true,
    layout: { nvs_bytes: 20480, otadata_bytes: 8192, phy_init_bytes: 4096, ota_0_bytes: 1769472, ota_1_bytes: 1769472,
      history_bytes: 524288, coredump_bytes: 65536 },
    nvs_stats: { available: true, used_entries: 9000, free_entries: 7128, total_entries: 16128, namespace_count: 1 },
    history: { partition_size_bytes: 524288, namespace_initialized: true },
    persist_v3: {
      window_hours: 6, points_per_window: 24,
      'delete': deleteState,
      devices: [
        { id: 'office', result: 'ok', evicted: 0, oldest: 1765000800, newest: 1765670400 },
        { id: 'wan_ping', result: 'ok', evicted: 3, oldest: 0, newest: 0 },
      ],
    },
  };
}

test.describe('v7.7.2.3 storage panel and per-device delete', () => {
  test.afterEach(async ({ page }) => { await stopDashboardNetwork(page); });

  test('the panel shows the v3 store, not the old engine numbers', async ({ page }) => {
    await page.route('**/api/storage-stats*', route => route.fulfill({ json: stats({ state: 'none', device: '*', erased: 0, failed: 0, finished: 0 }) }));
    await loadDashboard(page);
    await page.evaluate(() => loadStorageStats(0));
    await expect(page.locator('#st-store')).toContainText('6 h windows');
    await expect(page.locator('#st-devices tbody tr')).toHaveCount(2);
    await expect(page.locator('#st-history-size')).toHaveText('512 KiB');
    await expect(page.locator('#st-nvs-usage')).toHaveText('9000 / 16128 entries (55.8%)');
    // v7.7.3.3 (R17): the old engine and its migration are gone, and so are their row and their words.
    await expect(page.locator('#st-migration')).toHaveCount(0);
    await expect(page.locator('#body-storage')).toHaveCount(1);
    await expect(page.locator('.storage-card')).not.toContainText(/migration|estimates|segment|unavailable|loading/i);
  });

  test('the mock answers storage-stats in the shape of the board, and the panel shows it', async ({ page, request }) => {
    const answer = await request.get('/api/storage-stats');
    const data = await answer.json();
    expect(Object.keys(data)).toEqual(['ok', 'layout', 'nvs_stats', 'history', 'persist_v3']);
    expect(Object.keys(data.history)).toEqual(['partition_label', 'namespace', 'partition_size_bytes', 'namespace_initialized']);
    expect(Object.keys(data.persist_v3)).toEqual(['window_hours', 'points_per_window', 'delete', 'keys', 'census', 'devices']);
    await loadDashboard(page);
    await page.evaluate(() => loadStorageStats(0));
    await expect(page.locator('#storage-status')).toHaveText('');
    await expect(page.locator('#st-store')).toHaveText('v3: 6 h windows, 24 points per metric');
    await expect(page.locator('#st-devices tbody tr')).toHaveCount(data.persist_v3.devices.length);
  });

  test('the mock counts every key once in a census behind the login', async ({ request }) => {
    const refused = await request.get('/api/storage-stats?census=1');
    expect(refused.status()).toBe(401);
    const started = await request.get('/api/storage-stats?census=1&auth=mock');
    expect(started.status()).toBe(202);
    expect(await started.json()).toEqual({ ok: true, state: 'scheduled' });
    const stats = await (await request.get('/api/storage-stats')).json();
    const census = stats.persist_v3.census;
    expect(census.state).toBe('done');
    expect(census.devices.map(row => row.id)).toEqual(stats.persist_v3.devices.map(device => device.id));
    let keys = census.old_meta + census.old_seg + census.m3_mig + census.other + census.other_ns + census.foreign_over;
    census.devices.concat(census.foreign).forEach(row => { keys += row.d3 + row.m3 + row.ds + row.dm; });
    expect(census.total).toBe(keys);
  });

  test('Delete sends DELETE with the login and shows the result', async ({ page }) => {
    let deleted = null;
    let auth = null;
    let state = { state: 'none', device: '*', erased: 0, failed: 0, finished: 0 };
    await page.route('**/api/storage-stats*', route => route.fulfill({ json: stats(state) }));
    await page.route('**/api/v2/history/office', route => {
      if (route.request().method() !== 'DELETE') return route.fallback();
      deleted = route.request().url();
      auth = route.request().headers()['authorization'] || null;
      state = { state: 'done', device: 'office', erased: 42, failed: 0, finished: 1765670500 };
      return route.fulfill({ status: 202, json: { ok: true, device_id: 'office', state: 'scheduled' } });
    });
    page.on('dialog', dialog => dialog.accept());
    await loadDashboard(page);
    await page.evaluate(([u, p]) => { setAuthCredentials(u, p); return loadStorageStats(0); }, [TEST_USER, TEST_PASS]);
    await page.locator('[data-delete-device="office"]').click();
    await expect(page.locator('#st-delete-status')).toHaveText('Deleted the history of office (42 keys).', { timeout: 10000 });
    expect(deleted).toContain('/api/v2/history/office');
    expect(auth).toBe(TEST_AUTH);
  });

  test('a refused delete shows the board message', async ({ page }) => {
    await page.route('**/api/storage-stats*', route => route.fulfill({ json: stats({ state: 'none', device: '*', erased: 0, failed: 0, finished: 0 }) }));
    await page.route('**/api/v2/history/office', route => {
      if (route.request().method() !== 'DELETE') return route.fallback();
      return route.fulfill({ status: 409, json: { ok: false, message: 'Delete already in progress', status: 409 } });
    });
    page.on('dialog', dialog => dialog.accept());
    await loadDashboard(page);
    await page.evaluate(([u, p]) => { setAuthCredentials(u, p); return loadStorageStats(0); }, [TEST_USER, TEST_PASS]);
    await page.locator('[data-delete-device="office"]').click();
    await expect(page.locator('#st-delete-status')).toHaveText('Delete failed: Delete already in progress', { timeout: 10000 });
  });

  test('a delete that the board refuses for its owner check shows it, and nothing else', async ({ page }) => {
    let state = { state: 'none', device: '*', erased: 0, failed: 0, finished: 0 };
    await page.route('**/api/storage-stats*', route => route.fulfill({ json: stats(state) }));
    await page.route('**/api/v2/history/office', route => {
      if (route.request().method() !== 'DELETE') return route.fallback();
      state = { state: 'refused', device: 'office', erased: 0, failed: 0, finished: 1765670500 };
      return route.fulfill({ status: 202, json: { ok: true, device_id: 'office', state: 'scheduled' } });
    });
    page.on('dialog', dialog => dialog.accept());
    await loadDashboard(page);
    await page.evaluate(([u, p]) => { setAuthCredentials(u, p); return loadStorageStats(0); }, [TEST_USER, TEST_PASS]);
    await page.locator('[data-delete-device="office"]').click();
    await expect(page.locator('#st-delete-status')).toHaveText(
      'Delete of office refused: a stored meta names another device or cannot be read. Nothing was erased.', { timeout: 10000 });
  });

  test('a cancelled confirmation sends no request', async ({ page }) => {
    let requests = 0;
    await page.route('**/api/storage-stats*', route => route.fulfill({ json: stats({ state: 'none', device: '*', erased: 0, failed: 0, finished: 0 }) }));
    await page.route('**/api/v2/history/office', route => {
      if (route.request().method() === 'DELETE') requests++;
      return route.fallback();
    });
    let dialogs = 0;
    page.on('dialog', dialog => { dialogs++; return dialog.dismiss(); });
    await loadDashboard(page);
    await page.evaluate(([u, p]) => { setAuthCredentials(u, p); return loadStorageStats(0); }, [TEST_USER, TEST_PASS]);
    await page.locator('[data-delete-device="office"]').click();
    await expect.poll(() => dialogs).toBe(1);
    await page.waitForTimeout(500);
    expect(requests).toBe(0);
  });

  test('#263 item 1 (E5): after a delete only that device is cleared and loaded again; the other series stay', async ({ page }) => {
    let state = { state: 'none', device: '*', erased: 0, failed: 0, finished: 0 };
    let deleted = false;
    const afterDelete = [];
    await page.route('**/api/storage-stats*', route => route.fulfill({ json: stats(state) }));
    await page.route('**/history/*/*', route => {
      if (route.request().method() !== 'GET') return route.fallback();
      const path = new URL(route.request().url()).pathname;
      if (deleted) afterDelete.push(path);
      if (deleted && path.startsWith('/history/office/')) return route.fulfill({ status: 200, body: '' });
      return route.fallback();
    });
    await page.route('**/api/v2/history/office', route => {
      if (route.request().method() !== 'DELETE') return route.fallback();
      deleted = true;
      state = { state: 'done', device: 'office', erased: 42, failed: 0, finished: 1765670500 };
      return route.fulfill({ status: 202, json: { ok: true, device_id: 'office', state: 'scheduled' } });
    });
    page.on('dialog', dialog => dialog.accept());
    await loadDashboard(page);
    await page.evaluate(() => loadHistory());
    const lengths = () => page.evaluate(() => {
      const s = App.State.getAvgHistoryStore();
      const n = id => (s[id] ? s[id].temp.length + s[id].hum.length : -1);
      return { office: n('office'), first_floor: n('first_floor'), outside: n('outside') };
    });
    await expect.poll(lengths, { timeout: 20000 }).toEqual({ office: 192, first_floor: 192, outside: 192 });
    await page.evaluate(([u, p]) => { setAuthCredentials(u, p); return loadStorageStats(0); }, [TEST_USER, TEST_PASS]);
    await page.locator('[data-delete-device="office"]').click();
    await expect(page.locator('#st-delete-status')).toHaveText('Deleted the history of office (42 keys).', { timeout: 10000 });
    await expect.poll(() => afterDelete.slice().sort(), { timeout: 10000 }).toEqual(['/history/office/hum', '/history/office/temp']);
    await expect.poll(lengths).toEqual({ office: 0, first_floor: 192, outside: 192 });
  });

  test('#263 item 2: every Delete button is disabled until the result, and a second click sends nothing', async ({ page }) => {
    let state = { state: 'none', device: '*', erased: 0, failed: 0, finished: 0 };
    const deletes = [];
    await page.route('**/api/storage-stats*', route => route.fulfill({ json: stats(state) }));
    await page.route('**/api/v2/history/*', route => {
      if (route.request().method() !== 'DELETE') return route.fallback();
      deletes.push(new URL(route.request().url()).pathname);
      state = { state: 'running', device: 'office', erased: 0, failed: 0, finished: 0 };
      return route.fulfill({ status: 202, json: { ok: true, device_id: 'office', state: 'scheduled' } });
    });
    let dialogs = 0;
    page.on('dialog', dialog => { dialogs++; return dialog.accept(); });
    await loadDashboard(page);
    await page.evaluate(([u, p]) => { setAuthCredentials(u, p); return loadStorageStats(0); }, [TEST_USER, TEST_PASS]);
    await page.locator('[data-delete-device="office"]').click();
    await expect.poll(() => deletes.length).toBe(1);
    await expect(page.locator('[data-delete-device="wan_ping"]')).toBeDisabled({ timeout: 3000 });
    await expect(page.locator('[data-delete-device="office"]')).toBeDisabled();
    await page.locator('[data-delete-device="wan_ping"]').click({ force: true });
    await page.waitForTimeout(1500);   // the panel polls and redraws the table meanwhile
    expect(deletes).toEqual(['/api/v2/history/office']);
    expect(dialogs).toBe(1);
    state = { state: 'done', device: 'office', erased: 7, failed: 0, finished: 1765670500 };
    await expect(page.locator('#st-delete-status')).toHaveText('Deleted the history of office (7 keys).', { timeout: 10000 });
    await expect(page.locator('[data-delete-device="wan_ping"]')).toBeEnabled({ timeout: 5000 });
  });
});

const T0 = 1765000800;

// A fake board for /api/import/*: each begin opens the next session (41 first); a finished session reads finishing for
// openForMs, then done; the counters are the points sent. With clockNotSet, every begin answers 409 "Clock not set"; with
// room: k, a finish sets the session's room to k.
async function fakeImportBoard(page, openForMs, opts = {}) {
  const log = [];
  let session = null;
  let number = 40;
  await page.route('**/api/import/**', route => {
    const req = route.request();
    const path = decodeURIComponent(new URL(req.url()).pathname);
    log.push(req.method() + ' ' + path);
    let m = path.match(/^\/api\/import\/begin\/([^/]+)\/([^/]+)$/);
    if (m && req.method() === 'POST') {
      if (opts.clockNotSet) return route.fulfill({ status: 409, json: { ok: false, message: 'Clock not set', status: 409 } });
      number++;
      session = { state: 'open', device: m[1], metric: m[2], session: number, queued: 0, written: 0, kept: 0, invalid: 0,
        span: 0, full: 0, room: 0, stack_free: 5000 };
      return route.fulfill({ status: 202, json: { ok: true, device_id: m[1], metric: m[2], state: 'open', session: number } });
    }
    m = path.match(/^\/api\/import\/d\/([^/]+)\/(.+)$/);
    if (m && req.method() === 'POST' && session && session.state === 'open' && m[1] === String(session.session)) {
      const n = m[2].split(';').length;
      session.queued += n;
      session.written += n;
      return route.fulfill({ json: { ok: true, queued: n } });
    }
    m = path.match(/^\/api\/import\/finish\/([^/]+)$/);
    if (m && req.method() === 'POST' && session && session.state === 'open' && m[1] === String(session.session)) {
      const finished = session;
      finished.state = 'finishing';
      if (opts.room) finished.room = opts.room;
      setTimeout(() => { finished.state = 'done'; }, openForMs);
      return route.fulfill({ status: 202, json: { ok: true, state: 'finishing' } });
    }
    if (path === '/api/import/status') return route.fulfill({ json: session || { state: 'none', session: 0 } });
    return route.fulfill({ status: 409, json: { ok: false, message: 'No import', status: 409 } });
  });
  return log;
}

// The v3 part of the storage statistics, as renderStorageDevices() draws it; the two Delete buttons of the table.
const V3 = stats({ state: 'none', device: '*', erased: 0, failed: 0, finished: 0 }).persist_v3;
const DELETE_BUTTONS = '#st-devices button[data-delete-device]';

// Chooses the two-series file and logs in (the panel asks for the login again); cancel clicks Cancel instead. atLogin
// runs while the login is asked for: the import has started.
async function startImport(page, cancel, atLogin) {
  const chooser = page.waitForEvent('filechooser');
  await page.evaluate(() => importHistoryData());
  await (await chooser).setFiles({ name: 'two.csv', mimeType: 'text/csv',
    buffer: Buffer.from('device,metric,epoch,value\n' + `office,hum,${T0},45.00\noffice,temp,${T0},20.50\n`) });
  if (atLogin) {
    await expect(page.locator('#authSubmit')).toBeVisible();
    await atLogin();
  }
  if (cancel) return page.locator('#authCancel').click();
  await page.locator('#authUsername').fill(TEST_USER);
  await page.locator('#authPassword').fill(TEST_PASS);
  await page.locator('#authSubmit').click();
}

// Draws the storage table again, as a refresh of the storage statistics does, and returns each button's disabled state.
async function redrawButtons(page) {
  await page.evaluate(v3 => renderStorageDevices(v3), V3);
  await expect(page.locator(DELETE_BUTTONS)).toHaveCount(2);
  return page.locator(DELETE_BUTTONS).evaluateAll(buttons => buttons.map(button => button.disabled));
}

test.describe('v7.7.3.2 delete: the result after a failed reload, and no delete during an import', () => {
  test.afterEach(async ({ page }) => { await stopDashboardNetwork(page); });

  test('#274 item 1: a done delete whose history reload fails keeps the success text', async ({ page }) => {
    let state = { state: 'none', device: '*', erased: 0, failed: 0, finished: 0 };
    let deleted = false;
    const reloads = [];
    await page.route('**/api/storage-stats*', route => route.fulfill({ json: stats(state) }));
    await page.route('**/history/office/*', route => {
      if (route.request().method() !== 'GET' || !deleted) return route.fallback();
      reloads.push(new URL(route.request().url()).pathname);
      return route.fulfill({ status: 500, body: 'error' });
    });
    await page.route('**/api/v2/history/office', route => {
      if (route.request().method() !== 'DELETE') return route.fallback();
      deleted = true;
      state = { state: 'done', device: 'office', erased: 42, failed: 0, finished: 1765670500 };
      return route.fulfill({ status: 202, json: { ok: true, device_id: 'office', state: 'scheduled' } });
    });
    page.on('dialog', dialog => dialog.accept());
    await loadDashboard(page);
    await page.evaluate(([u, p]) => { setAuthCredentials(u, p); return loadStorageStats(0); }, [TEST_USER, TEST_PASS]);
    await page.locator('[data-delete-device="office"]').click();
    await expect(page.locator('#st-delete-status')).toHaveText(
      'Deleted the history of office (42 keys). History not reloaded: HTTP 500; reload the page.', { timeout: 10000 });
    expect(reloads.length).toBeGreaterThan(0);
    await expect(page.locator('[data-delete-device="office"]')).toBeEnabled();
    await expect(page.locator('[data-delete-device="wan_ping"]')).toBeEnabled();
  });

  test('while an import runs every Delete button is disabled and a click sends nothing', async ({ page }) => {
    const deletes = [];
    let dialogs = 0;
    await page.route('**/api/storage-stats*', route => route.fulfill({
      json: stats({ state: 'none', device: '*', erased: 0, failed: 0, finished: 0 }) }));
    await page.route('**/api/v2/history/*', route => {
      if (route.request().method() !== 'DELETE') return route.fallback();
      deletes.push(new URL(route.request().url()).pathname);
      return route.fulfill({ status: 202, json: { ok: true, device_id: 'office', state: 'scheduled' } });
    });
    const log = await fakeImportBoard(page, 2000);
    page.on('dialog', dialog => { dialogs++; return dialog.accept(); });
    await loadDashboard(page);
    await page.evaluate(([u, p]) => { setAuthCredentials(u, p); return loadStorageStats(0); }, [TEST_USER, TEST_PASS]);
    await expect(page.locator('[data-delete-device="office"]')).toBeEnabled();

    const chooser = page.waitForEvent('filechooser');
    await page.evaluate(() => importHistoryData());
    await (await chooser).setFiles({ name: 'two.csv', mimeType: 'text/csv',
      buffer: Buffer.from('device,metric,epoch,value\n' + `office,hum,${T0},45.00\noffice,temp,${T0},20.50\n`) });
    await page.locator('#authUsername').fill(TEST_USER);
    await page.locator('#authPassword').fill(TEST_PASS);
    await page.locator('#authSubmit').click();
    // the first session is finished and reads finishing for 2 s: the import runs
    await expect(page.locator('#mgmt-status')).toHaveText('Finishing office/hum...', { timeout: 10000 });
    await expect(page.locator('[data-delete-device="office"]')).toBeDisabled();
    await expect(page.locator('[data-delete-device="wan_ping"]')).toBeDisabled();
    expect(dialogs).toBe(1);   // the import's confirmation
    await page.locator('[data-delete-device="office"]').click({ force: true });
    await page.evaluate(() => deleteDeviceHistory('wan_ping'));
    await page.waitForTimeout(500);
    expect(deletes).toEqual([]);
    expect(dialogs).toBe(1);
    await expect(page.locator('#mgmt-status')).toContainText('Import complete: ', { timeout: 20000 });
    expect(log.filter(r => r.startsWith('POST /api/import/begin/'))).toEqual(
      ['POST /api/import/begin/office/hum', 'POST /api/import/begin/office/temp']);
    await expect(page.locator('[data-delete-device="office"]')).toBeEnabled({ timeout: 5000 });
    await expect(page.locator('[data-delete-device="wan_ping"]')).toBeEnabled();
    expect(deletes).toEqual([]);
  });

  test('while an import runs a redraw of the storage table keeps every Delete button disabled; a direct call sends nothing', async ({ page }) => {
    const deletes = [];
    let dialogs = 0;
    await page.route('**/api/storage-stats*', route => route.fulfill({ json: stats(V3.delete) }));
    await page.route('**/api/v2/history/*', route => {
      if (route.request().method() !== 'DELETE') return route.fallback();
      deletes.push(new URL(route.request().url()).pathname);
      return route.fulfill({ status: 202, json: { ok: true, device_id: 'office', state: 'scheduled' } });
    });
    await fakeImportBoard(page, 2000);
    page.on('dialog', dialog => { dialogs++; return dialog.accept(); });
    await loadDashboard(page);
    await page.evaluate(([u, p]) => { setAuthCredentials(u, p); return loadStorageStats(0); }, [TEST_USER, TEST_PASS]);
    await expect(page.locator('[data-delete-device="office"]')).toBeEnabled();
    await startImport(page);
    await expect(page.locator('#mgmt-status')).toHaveText('Finishing office/hum...', { timeout: 10000 });
    // the import alone disables them: no delete is in flight
    expect(await page.evaluate(() => [isImportActive(), _deleteInFlight])).toEqual([true, false]);
    expect(await redrawButtons(page)).toEqual([true, true]);
    await page.evaluate(() => deleteDeviceHistory('office'));
    await page.evaluate(() => deleteDeviceHistory('wan_ping'));
    await page.waitForTimeout(500);
    expect(deletes).toEqual([]);
    expect(dialogs).toBe(1);   // the import's confirmation
    await expect(page.locator('#mgmt-status')).toContainText('Import complete: ', { timeout: 20000 });
    await expect.poll(() => page.evaluate(() => isImportActive()), { timeout: 10000 }).toBe(false);
    expect(await redrawButtons(page)).toEqual([false, false]);
  });

  const ENDS = [
    ['ends done', {}, 'Import complete: '],
    ['fails (a begin answered 409 Clock not set)', { clockNotSet: true }, 'Import failed: Clock not set'],
    ['is stopped (a session with room)', { room: 3 }, 'Import stopped: '],
    ['is cancelled at the login', { cancel: true }, 'Import cancelled'],
  ];
  for (const [what, opts, text] of ENDS) {
    test(`after an import that ${what}, a redraw of the storage table enables every Delete button again`, async ({ page }) => {
      await page.route('**/api/storage-stats*', route => route.fulfill({ json: stats(V3.delete) }));
      await fakeImportBoard(page, 0, opts);
      page.on('dialog', dialog => dialog.accept());
      await loadDashboard(page);
      await page.evaluate(([u, p]) => { setAuthCredentials(u, p); return loadStorageStats(0); }, [TEST_USER, TEST_PASS]);
      await expect(page.locator('[data-delete-device="office"]')).toBeEnabled();
      await startImport(page, opts.cancel, async () => {
        expect(await page.evaluate(() => isImportActive())).toBe(true);
        expect(await redrawButtons(page)).toEqual([true, true]);
      });
      await expect(page.locator('#mgmt-status')).toContainText(text, { timeout: 20000 });
      await expect(page.locator(DELETE_BUTTONS).first()).toBeEnabled({ timeout: 5000 });
      expect(await page.evaluate(() => [isImportActive(), _deleteInFlight])).toEqual([false, false]);
      expect(await redrawButtons(page)).toEqual([false, false]);
    });
  }

  test('a delete in flight alone, without an import, disables every Delete button on a redraw', async ({ page }) => {
    let state = { state: 'none', device: '*', erased: 0, failed: 0, finished: 0 };
    const deletes = [];
    await page.route('**/api/storage-stats*', route => route.fulfill({ json: stats(state) }));
    await page.route('**/api/v2/history/*', route => {
      if (route.request().method() !== 'DELETE') return route.fallback();
      deletes.push(new URL(route.request().url()).pathname);
      state = { state: 'running', device: 'office', erased: 0, failed: 0, finished: 0 };
      return route.fulfill({ status: 202, json: { ok: true, device_id: 'office', state: 'scheduled' } });
    });
    page.on('dialog', dialog => dialog.accept());
    await loadDashboard(page);
    await page.evaluate(([u, p]) => { setAuthCredentials(u, p); return loadStorageStats(0); }, [TEST_USER, TEST_PASS]);
    await page.locator('[data-delete-device="office"]').click();
    await expect.poll(() => deletes.length).toBe(1);
    expect(await page.evaluate(() => [isImportActive(), _deleteInFlight])).toEqual([false, true]);
    expect(await redrawButtons(page)).toEqual([true, true]);
    state = { state: 'done', device: 'office', erased: 7, failed: 0, finished: 1765670500 };
    await expect(page.locator('#st-delete-status')).toHaveText('Deleted the history of office (7 keys).', { timeout: 10000 });
    // the panel ends the delete after the history reload that follows the text
    await expect.poll(() => page.evaluate(() => _deleteInFlight), { timeout: 10000 }).toBe(false);
    expect(await redrawButtons(page)).toEqual([false, false]);
  });
});
