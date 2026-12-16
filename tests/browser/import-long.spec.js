// @ts-check
/**
 * tests/browser/import-long.spec.js
 * v7.7.3.1 (spec 2.3, 2.5; PLAN-103): the import panel reads the long format device,metric,epoch,value for every
 * stored metric and the old exports (R12's backups), and imports one session per device and metric:
 * POST /api/import/begin/<device>/<metric>, which answers the session number <n>, POST /api/import/d/<n>/<epoch>,<value>;...,
 * POST /api/import/finish/<n>, then GET /api/import/status until it names the session (PLAN-105). Every POST is
 * form-encoded with the body a=1 (AGENTS.md).
 */
'use strict';
const { test, expect } = require('@playwright/test');
const crypto = require('crypto');
const { loadDashboard, stopDashboardNetwork } = require('./test-helpers');

// A login made for this run only, never a fixed one (R12 external round, H8).
const TEST_USER = 'test-' + crypto.randomBytes(4).toString('hex');
const TEST_PASS = crypto.randomBytes(12).toString('hex');
const T0 = 1765000800;

// A fake board for /api/import/*: records every request; each begin opens a session with the next number (41 first);
// a data request or a finish with another number answers 409 "No import". It answers 409 "Import queue full" to the
// first data request when queueFull is set, and 409 "Clock not set" to every begin when clockNotSet is set; with lose
// 'begin' or 'finish', the board acts on that request and its answer never comes (the connection fails); with
// body {begin|data|finish: text}, it acts on that request and answers it 2xx with that text as the body; with
// staleStatus, the first status read of each session names the session before it, done; with number, the first begin
// answers number + 1.
async function fakeImportBoard(page, opts = {}) {
  const log = [];
  let session = null;
  let number = opts.number || 40;
  let stale = 0;
  let queueFull = opts.queueFull || 0;
  const body = opts.body || {};
  const raw = (status, text) => ({ status, contentType: 'application/json', body: text });
  await page.route('**/api/import/**', route => {
    const req = route.request();
    const path = decodeURIComponent(new URL(req.url()).pathname);
    log.push({ method: req.method(), path, ctype: req.headers()['content-type'] || null, body: req.postData() });
    let m = path.match(/^\/api\/import\/begin\/([^/]+)\/([^/]+)$/);
    if (m && req.method() === 'POST') {
      if (opts.clockNotSet) return route.fulfill({ status: 409, json: { ok: false, message: 'Clock not set', status: 409 } });
      number++;
      stale = opts.staleStatus ? 1 : 0;
      session = { state: 'open', device: m[1], metric: m[2], session: number, queued: 0, written: 0, kept: 0, invalid: 0, span: 0, full: 0, room: 0, stack_free: 5000 };
      if (opts.lose === 'begin') return route.abort('connectionreset');
      if (body.begin !== undefined) return route.fulfill(raw(202, body.begin));
      return route.fulfill({ status: 202, json: { ok: true, device_id: m[1], metric: m[2], state: 'open', session: number } });
    }
    const open = (n) => session && session.state === 'open' && n === String(session.session);
    m = path.match(/^\/api\/import\/d\/([^/]+)\/(.+)$/);
    if (m && req.method() === 'POST') {
      if (!open(m[1])) return route.fulfill({ status: 409, json: { ok: false, message: 'No import', status: 409 } });
      if (queueFull > 0) {
        queueFull--;
        return route.fulfill({ status: 409, headers: { 'Retry-After': '1' }, json: { ok: false, message: 'Import queue full', status: 409 } });
      }
      const n = m[2].split(';').length;
      session.queued += n;
      session.written += n;
      if (body.data !== undefined) return route.fulfill(raw(200, body.data));
      return route.fulfill({ json: { ok: true, queued: n } });
    }
    m = path.match(/^\/api\/import\/finish\/([^/]+)$/);
    if (m && req.method() === 'POST') {
      if (!open(m[1])) return route.fulfill({ status: 409, json: { ok: false, message: 'No import', status: 409 } });
      session.state = 'done';
      if (opts.lose === 'finish') return route.abort('connectionreset');
      if (body.finish !== undefined) return route.fulfill(raw(202, body.finish));
      return route.fulfill({ status: 202, json: { ok: true, state: 'finishing' } });
    }
    if (path === '/api/import/status') {
      if (stale > 0 && session) {
        stale--;
        return route.fulfill({ json: Object.assign({}, session, { state: 'done', session: session.session - 1, written: 99 }) });
      }
      return route.fulfill({ json: session || { state: 'none', session: 0 } });
    }
    return route.fulfill({ status: 404, json: { ok: false, message: 'Not found' } });
  });
  return log;
}

async function importFile(page, name, text) {
  page.on('dialog', dialog => dialog.accept());
  const chooser = page.waitForEvent('filechooser');
  await page.evaluate(() => importHistoryData());
  await (await chooser).setFiles({ name, mimeType: 'text/csv', buffer: Buffer.from(text) });
  await page.locator('#authUsername').fill(TEST_USER);
  await page.locator('#authPassword').fill(TEST_PASS);
  await page.locator('#authSubmit').click();
}

test.describe('v7.7.3.1 import panel: long format and old formats', () => {
  test.afterEach(async ({ page }) => { await stopDashboardNetwork(page); });

  test('a long-format file posts begin, data and finish for each device and metric, form-encoded with a=1', async ({ page }) => {
    const log = await fakeImportBoard(page, { queueFull: 1, staleStatus: true });
    await loadDashboard(page);
    const file = 'device,metric,epoch,value\n' +
      `office,temp,${T0},20.50\noffice,temp,${T0 + 900},20.75\noffice,hum,${T0},45.00\n` +
      `wan_ping,ping_ms,${T0},12.00\nwan_ping,ping_ms,${T0 + 900},\nnas01,cpu_pct,${T0},5.00\n`;
    await importFile(page, 'backup-long.csv', file);
    await expect(page.locator('#mgmt-status')).toContainText('Import complete:', { timeout: 20000 });
    const posts = log.filter(r => r.method === 'POST');
    expect(posts.map(r => r.path)).toEqual([
      // the first data request met 409 "Import queue full" and was sent again, the same path; each session's data and
      // finish carry the number that its begin answered
      '/api/import/begin/office/hum', `/api/import/d/41/${T0},45`, `/api/import/d/41/${T0},45`, '/api/import/finish/41',
      '/api/import/begin/office/temp', `/api/import/d/42/${T0},20.5;${T0 + 900},20.75`, '/api/import/finish/42',
      '/api/import/begin/wan_ping/ping_ms', `/api/import/d/43/${T0},12;${T0 + 900},`, '/api/import/finish/43',
    ]);
    for (const r of posts) {
      expect(r.ctype).toBe('application/x-www-form-urlencoded');
      expect(r.body).toBe('a=1');
    }
    // each session's first status read named the session before it, done: the panel waited for its own
    expect(log.filter(r => r.path === '/api/import/status').length).toBeGreaterThanOrEqual(6);
    await expect(page.locator('#mgmt-status')).toContainText('office/temp done (written 2, kept 0, invalid 0, span 0, full 0, room 0)');
  });

  test('a begin answered 409 Clock not set stops the import and shows the message', async ({ page }) => {
    const log = await fakeImportBoard(page, { clockNotSet: true });
    await loadDashboard(page);
    const file = 'device,metric,epoch,value\n' + `office,hum,${T0},45.00\noffice,temp,${T0},20.50\n`;
    await importFile(page, 'backup-long.csv', file);
    await expect(page.locator('#mgmt-status')).toHaveText('Import failed: Clock not set', { timeout: 20000 });
    expect(log.filter(r => r.method === 'POST').map(r => r.path)).toEqual(['/api/import/begin/office/hum']);
  });

  for (const what of ['begin', 'finish']) {
    test(`a ${what} without an answer is never sent again, and no later session is sent`, async ({ page }) => {
      const log = await fakeImportBoard(page, { lose: what });
      await loadDashboard(page);
      const file = 'device,metric,epoch,value\n' + `office,hum,${T0},45.00\noffice,temp,${T0},20.50\n`;
      await importFile(page, 'backup-long.csv', file);
      await expect(page.locator('#mgmt-status')).toContainText(
        `Import failed: office/hum: the outcome of the ${what} is unknown (`, { timeout: 20000 });
      await expect(page.locator('#mgmt-status')).toContainText('): it was not sent again, and no later session was sent');
      const want = what === 'begin' ? ['/api/import/begin/office/hum']
        : ['/api/import/begin/office/hum', `/api/import/d/41/${T0},45`, '/api/import/finish/41'];
      expect(log.filter(r => r.method === 'POST').map(r => r.path)).toEqual(want);
    });
  }

  // OBS-3.2-4 (operator decision 8) and H2 (PLAN-105): a 2xx answer to a begin or a finish whose body is not a JSON
  // object, or a begin's without a valid session number, is an unknown outcome, as the script takes it.
  for (const [what, text, reason] of [
    ['begin', '{"ok":true,"state":"op', 'a malformed answer (not JSON)'],
    ['begin', '{"ok":true,"state":"open","session":0}', 'a malformed answer (session 0 is not a number from 1 to 4294967295)'],
    ['finish', '{"ok":true,"state":"fin', 'a malformed answer (not JSON)'],
  ]) {
    test(`a ${what} answered 2xx with the body ${text} has an unknown outcome: nothing more is sent`, async ({ page }) => {
      const log = await fakeImportBoard(page, { body: { [what]: text } });
      await loadDashboard(page);
      const file = 'device,metric,epoch,value\n' + `office,hum,${T0},45.00\noffice,temp,${T0},20.50\n`;
      await importFile(page, 'backup-long.csv', file);
      await expect(page.locator('#mgmt-status')).toHaveText(`Import failed: office/hum: the outcome of the ${what} is unknown (` +
        `${reason}): it was not sent again, and no later session was sent`, { timeout: 20000 });
      const want = what === 'begin' ? ['/api/import/begin/office/hum']
        : ['/api/import/begin/office/hum', `/api/import/d/41/${T0},45`, '/api/import/finish/41'];
      expect(log.filter(r => r.method === 'POST').map(r => r.path)).toEqual(want);
    });
  }

  test('a data request answered 200 with a body that is not JSON ends that session; the next one runs', async ({ page }) => {
    const log = await fakeImportBoard(page, { body: { data: '{"ok":true,"que' } });
    await loadDashboard(page);
    const file = 'device,metric,epoch,value\n' + `office,hum,${T0},45.00\noffice,temp,${T0},20.50\n`;
    await importFile(page, 'backup-long.csv', file);
    await expect(page.locator('#mgmt-status')).toHaveText('Import finished with errors: office/hum failed: data request: ' +
      'a malformed answer (not JSON); office/temp failed: data request: a malformed answer (not JSON)', { timeout: 20000 });
    expect(log.filter(r => r.method === 'POST').map(r => r.path)).toEqual([
      '/api/import/begin/office/hum', `/api/import/d/41/${T0},45`, '/api/import/begin/office/temp', `/api/import/d/42/${T0},20.5`,
    ]);
  });

  test('a long series goes in data paths of at most 479 characters, the longest session number included', async ({ page }) => {
    const log = await fakeImportBoard(page, { number: 4294967294 });
    await loadDashboard(page);
    let file = 'device,metric,epoch,value\n';
    for (let i = 0; i < 40; i++) file += `office,temp,${T0 + 900 * i},${20 + i}.25\n`;  // two windows
    await importFile(page, 'backup-long.csv', file);
    await expect(page.locator('#mgmt-status')).toContainText('office/temp done (written 40,', { timeout: 20000 });
    const posts = log.filter(r => r.method === 'POST').map(r => r.path);
    expect(posts[0]).toBe('/api/import/begin/office/temp');
    expect(posts[posts.length - 1]).toBe('/api/import/finish/4294967295');
    const data = posts.slice(1, -1);
    expect(data.length).toBe(2);
    for (const p of data) {
      expect(p.startsWith('/api/import/d/4294967295/')).toBe(true);
      expect(p.length).toBeLessThanOrEqual(479);
    }
    expect(data[0].length).toBeGreaterThan(479 - 17);   // the first path is filled up to the budget
    const items = data.flatMap(p => p.slice('/api/import/d/4294967295/'.length).split(';'));
    expect(items).toEqual(Array.from({ length: 40 }, (_, i) => `${T0 + 900 * i},${20 + i}.25`));
  });

  test('an old-format file (R12 backup) still imports temp and hum, not the derived columns', async ({ page }) => {
    const log = await fakeImportBoard(page);
    await loadDashboard(page);
    const file = 'gateway_host,gateway_ip,timestamp,datetime_utc,first_floor_temp_c,first_floor_temp_f,' +
      'first_floor_humidity_pct,first_floor_dewpoint_c\n' +
      `192.168.120.173,192.168.120.173,${T0},2025-12-06 06:00:00,21.5,70.7,48,10.1\n` +
      `192.168.120.173,192.168.120.173,${T0 + 900},2025-12-06 06:15:00,21.6,70.9,,\n`;
    await importFile(page, 'history-173-2026-12-10.csv', file);
    await expect(page.locator('#mgmt-status')).toContainText('Import complete:', { timeout: 20000 });
    expect(log.filter(r => r.method === 'POST').map(r => r.path)).toEqual([
      '/api/import/begin/first_floor/hum', `/api/import/d/41/${T0},48`, '/api/import/finish/41',
      '/api/import/begin/first_floor/temp', `/api/import/d/42/${T0},21.5;${T0 + 900},21.6`, '/api/import/finish/42',
    ]);
  });
});
