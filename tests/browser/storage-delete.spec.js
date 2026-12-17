// @ts-check
/**
 * tests/browser/storage-delete.spec.js
 * v7.7.2.3 (#219, PLAN-087): the settings panel shows the v3 store, and a device's Delete button sends
 * DELETE /api/v2/history/<id> behind the login and shows the result of persist_v3.delete.
 * v7.7.3.1 (#263): after a delete only that device is cleared and loaded again (E5); one delete at a time.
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
    history: { partition_size_bytes: 524288, namespace_initialized: true, valid_segments: 0, capacity_segments: 1080,
      retention_days: 45, segment_hours: 1, segment_size_bytes: 400, estimated_payload_bytes: 0,
      estimated_free_payload_bytes: 0, last_persist_epoch: 0 },
    persist_v3: {
      window_hours: 6, points_per_window: 24,
      migration: { state: 'done' },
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
    await expect(page.locator('#st-migration')).toHaveText('done');
    await expect(page.locator('#st-store')).toContainText('6 h windows');
    await expect(page.locator('#st-devices tbody tr')).toHaveCount(2);
    await expect(page.locator('#body-storage')).not.toContainText('1080');
    await expect(page.locator('#body-storage')).not.toContainText('45 days');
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
      return route.fulfill({ status: 409, json: { ok: false, message: 'Migration not done', status: 409 } });
    });
    page.on('dialog', dialog => dialog.accept());
    await loadDashboard(page);
    await page.evaluate(([u, p]) => { setAuthCredentials(u, p); return loadStorageStats(0); }, [TEST_USER, TEST_PASS]);
    await page.locator('[data-delete-device="office"]').click();
    await expect(page.locator('#st-delete-status')).toHaveText('Delete failed: Migration not done', { timeout: 10000 });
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
