// @ts-check
/**
 * tests/browser/import-long.spec.js
 * v7.7.3.1 (spec 2.3, 2.5; PLAN-103): the import panel reads the long format device,metric,epoch,value for every
 * stored metric and the old exports (R12's backups), and imports one session per device and metric:
 * POST /api/import/begin/<device>/<metric>, which answers the session number <n>, POST /api/import/d/<n>/<epoch>,<value>;...,
 * POST /api/import/finish/<n>, then GET /api/import/status until it names the session (PLAN-105). Every POST is
 * form-encoded with the body a=1 (AGENTS.md).
 * v7.7.3.2 (#221, #274 item 2, #275 items 1 and 3): a value goes in the script's text form, never with '+'; dropped
 * points are counted by cause and a repeated epoch is sent once; points more than 900 s ahead of the browser's clock are
 * named before the import; a begin answered 409 "History store busy" is sent again at most 3 times, one answered 409
 * "Import in progress" at most 7 times, then the import stops; a session with room stops the import; the final text
 * carries the totals; a file above 32 MB is refused before it is read.
 */
'use strict';
const { test, expect } = require('@playwright/test');
const crypto = require('crypto');
const { execFileSync } = require('child_process');
const fs = require('fs');
const os = require('os');
const { join } = require('path');
const { loadDashboard, stopDashboardNetwork } = require('./test-helpers');

// A login made for this run only, never a fixed one (R12 external round, H8).
const TEST_USER = 'test-' + crypto.randomBytes(4).toString('hex');
const TEST_PASS = crypto.randomBytes(12).toString('hex');
const T0 = 1765000800;

// A fake board for /api/import/*: records every request; each begin opens a session with the next number (41 first);
// a data request or a finish with another number answers 409 "No import". It answers 409 "Import queue full" to the
// first data request when queueFull is set, and 409 "Clock not set" to every begin when clockNotSet is set; with lose
// 'begin' or 'finish', the board acts on that request and its answer never comes (the connection fails); with
// body {begin|finish: text}, it acts on that request and answers it 2xx with that text as the body, and with
// body {data: text} so its first data request; with staleStatus, the first status read of each session names the
// session before it, done; with number, the first begin answers number + 1.
// As the board (firmware/core/web-handler.h, the begin route), a begin while a session is open answers 409 "Import in
// progress"; the open session ends expired after expireAfterBegins (1 by default) such begins. With busy: k, the first
// k begins answer 409 "History store busy" with Retry-After: 30; with inProgress: k, the first k begins (after the busy
// ones) answer 409 "Import in progress", as another client's open session would. With final: {'<device>/<metric>':
// {...}}, a finish sets those counters of the session (written, kept, invalid, span, full, room). With openFor: ms, a
// finished session reads open for that long before it reads done.
async function fakeImportBoard(page, opts = {}) {
  const log = [];
  let session = null;
  let number = opts.number || 40;
  let stale = 0;
  let queueFull = opts.queueFull || 0;
  let busy = opts.busy || 0;
  let inProgress = opts.inProgress || 0;
  let refusedBegins = 0;
  let badData = opts.body && opts.body.data !== undefined ? 1 : 0;
  const body = opts.body || {};
  const refuse = (message, headers) =>
    ({ status: 409, headers: headers || {}, json: { ok: false, message, status: 409 } });
  const raw = (status, text) => ({ status, contentType: 'application/json', body: text });
  await page.route('**/api/import/**', route => {
    const req = route.request();
    const path = decodeURIComponent(new URL(req.url()).pathname);
    log.push({ method: req.method(), path, url: req.url(), ctype: req.headers()['content-type'] || null, body: req.postData() });
    let m = path.match(/^\/api\/import\/begin\/([^/]+)\/([^/]+)$/);
    if (m && req.method() === 'POST') {
      if (opts.clockNotSet) return route.fulfill({ status: 409, json: { ok: false, message: 'Clock not set', status: 409 } });
      if (busy > 0) {
        busy--;
        return route.fulfill(refuse('History store busy', { 'Retry-After': '30' }));
      }
      if (inProgress > 0) {
        inProgress--;
        return route.fulfill(refuse('Import in progress'));
      }
      if (session && session.state === 'open') {
        refusedBegins++;
        if (refusedBegins >= (opts.expireAfterBegins || 1)) {
          session.state = 'expired';
          refusedBegins = 0;
        }
        return route.fulfill(refuse('Import in progress'));
      }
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
      if (badData > 0) {
        badData--;
        return route.fulfill(raw(200, body.data));
      }
      return route.fulfill({ json: { ok: true, queued: n } });
    }
    m = path.match(/^\/api\/import\/finish\/([^/]+)$/);
    if (m && req.method() === 'POST') {
      if (!open(m[1])) return route.fulfill({ status: 409, json: { ok: false, message: 'No import', status: 409 } });
      Object.assign(session, (opts.final || {})[session.device + '/' + session.metric] || {});
      if (opts.openFor) {
        const finished = session;
        finished.state = 'finishing';
        setTimeout(() => { finished.state = 'done'; }, opts.openFor);
      } else {
        session.state = 'done';
      }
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

// Chooses the file, accepts the confirmation and logs in; returns the confirmation's text.
async function importFile(page, name, text) {
  const confirmed = new Promise(resolve => page.once('dialog', dialog => { resolve(dialog.message()); dialog.accept(); }));
  const chooser = page.waitForEvent('filechooser');
  await page.evaluate(() => importHistoryData());
  await (await chooser).setFiles({ name, mimeType: 'text/csv', buffer: Buffer.from(text) });
  const message = await confirmed;
  await page.locator('#authUsername').fill(TEST_USER);
  await page.locator('#authPassword').fill(TEST_PASS);
  await page.locator('#authSubmit').click();
  return message;
}

// The retry tests wait 50 ms where the panel waits 30 s or 10 s.
async function shortWaits(page) {
  await page.evaluate(() => { IMPORT_BUSY_WAIT_MS = 50; IMPORT_IN_PROGRESS_WAIT_MS = 50; });
}

// Records every text that #mgmt-status shows.
async function recordStatus(page) {
  await page.evaluate(() => {
    const el = document.getElementById('mgmt-status');
    window.__statusTexts = [];
    new MutationObserver(() => window.__statusTexts.push(el.textContent))
      .observe(el, { childList: true, characterData: true, subtree: true });
  });
  return () => page.evaluate(() => window.__statusTexts.slice());
}

const part = (series, written) => `${series} done (written ${written}, kept 0, invalid 0, span 0, full 0, room 0)`;
const total = (written) => `. Total: written ${written}, kept 0, invalid 0, span 0, full 0, room 0.`;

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
    await expect(page.locator('#mgmt-status')).toHaveText('Import complete: ' + part('office/hum', 1) + '; ' +
      part('office/temp', 2) + '; ' + part('wan_ping/ping_ms', 2) + total(5) + ' \u2714');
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
    await shortWaits(page);
    await importFile(page, 'backup-long.csv', file);
    // #275 item 3: no finish after the failed data request; the board's open session refuses the next begin until it
    // ends, and that begin is sent again
    await expect(page.locator('#mgmt-status')).toHaveText('Import finished with errors: office/hum failed: data request: ' +
      'a malformed answer (not JSON); ' + part('office/temp', 1) + total(1), { timeout: 20000 });
    expect(log.filter(r => r.method === 'POST').map(r => r.path)).toEqual([
      '/api/import/begin/office/hum', `/api/import/d/41/${T0},45`, '/api/import/begin/office/temp',
      '/api/import/begin/office/temp', `/api/import/d/42/${T0},20.5`, '/api/import/finish/42',
    ]);
  });

  test('a long series goes in data paths of at most 479 characters, the longest session number included', async ({ page }) => {
    const log = await fakeImportBoard(page, { number: 4294967294 });
    await loadDashboard(page);
    let file = 'device,metric,epoch,value\n';
    for (let i = 0; i < 40; i++) file += `office,temp,${T0 + 900 * i},${20 + i}.25\n`;  // two windows
    await importFile(page, 'backup-long.csv', file);
    await expect(page.locator('#mgmt-status')).toHaveText('Import complete: ' + part('office/temp', 40) + total(40) + ' \u2714',
      { timeout: 20000 });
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
    await expect(page.locator('#mgmt-status')).toHaveText('Import complete: ' + part('first_floor/hum', 1) + '; ' +
      part('first_floor/temp', 2) + total(3) + ' \u2714', { timeout: 20000 });
    expect(log.filter(r => r.method === 'POST').map(r => r.path)).toEqual([
      '/api/import/begin/first_floor/hum', `/api/import/d/41/${T0},48`, '/api/import/finish/41',
      '/api/import/begin/first_floor/temp', `/api/import/d/42/${T0},21.5;${T0 + 900},21.6`, '/api/import/finish/42',
    ]);
  });
});

test.describe('v7.7.3.2 import panel: values, dropped points, retries, stop rules and totals', () => {
  test.afterEach(async ({ page }) => { await stopDashboardNetwork(page); });

  const posts = (log) => log.filter(r => r.method === 'POST').map(r => r.path);

  test('#275 item 1: values with a plus sign go without it', async ({ page }) => {
    const log = await fakeImportBoard(page);
    await loadDashboard(page);
    const file = 'device,metric,epoch,value\n' +
      `office,temp,${T0},+5\noffice,temp,${T0 + 900},1e21\noffice,temp,${T0 + 1800},3e38\noffice,temp,${T0 + 2700},1.5e+02\n`;
    await importFile(page, 'plus.csv', file);
    await expect(page.locator('#mgmt-status')).toHaveText('Import complete: ' + part('office/temp', 4) + total(4) + ' \u2714',
      { timeout: 20000 });
    expect(posts(log)).toEqual([
      '/api/import/begin/office/temp', `/api/import/d/41/${T0},5;${T0 + 900},1e21;${T0 + 1800},3e38;${T0 + 2700},1.5e02`,
      '/api/import/finish/41',
    ]);
    // the board decodes '+' as a space and refuses the point (#275 item 1): no request carries one, plain or encoded
    for (const r of log) expect(r.url).not.toMatch(/\+|%2B/i);
  });

  // Each value goes as the script's format_value writes it (the table of the script's value form): the decimal text,
  // never a double's form. 100000.003906250001 as a double is 100000.00390625, which the board's strtof rounds to
  // 100000.0; its text rounds to 100000.0078125, as the script sends it.
  const VALUE_FORMS = [['+5', '5'], ['+.5', '.5'], ['+5.0', '5'], ['+.0', '0'], ['1.5e+02', '1.5e02'], ['1E+2', '1e2'],
    ['+1.50E+02', '1.5e02'], ['.0', '0'], ['-.0', '-0'], ['20.50', '20.5'], ['48.00', '48'], ['1e-7', '1e-7'],
    ['100000.003906250001', '100000.003906250001']];

  test("each value goes in the script's text form: no '+', no trailing zeros, 'e', and the digits as written", async ({ page }) => {
    // the script's own form of each value, from scripts/history_backup.py of this tree
    const script = JSON.parse(execFileSync('python3', ['-I', '-c',
      'import json, sys; sys.path.insert(0, sys.argv[1]); import history_backup as hb; ' +
      'print(json.dumps([hb.format_value(v) for v in json.load(sys.stdin)]))', join(__dirname, '..', '..', 'scripts')],
    { input: JSON.stringify(VALUE_FORMS.map(([v]) => v)), encoding: 'utf8' }));
    expect(script).toEqual(VALUE_FORMS.map(([, wire]) => wire));
    const log = await fakeImportBoard(page);
    await loadDashboard(page);
    let file = 'device,metric,epoch,value\n';
    VALUE_FORMS.forEach(([value], i) => { file += `office,temp,${T0 + 900 * i},${value}\n`; });
    file += `office,temp,${T0 + 900 * VALUE_FORMS.length},1e39\n`;   // outside the finite float32 range: dropped
    const dropped = 'Dropped 0 point(s) with a malformed epoch, 1 with a malformed value, 0 with a repeated epoch.';
    const message = await importFile(page, 'forms.csv', file);
    expect(message).toContain('\n' + dropped + '\n');
    const n = VALUE_FORMS.length;
    await expect(page.locator('#mgmt-status')).toHaveText('Import complete: ' + part('office/temp', n) + total(n) + ' ' +
      dropped + ' \u2714', { timeout: 20000 });
    expect(posts(log)).toEqual(['/api/import/begin/office/temp',
      '/api/import/d/41/' + VALUE_FORMS.map(([, wire], i) => `${T0 + 900 * i},${wire}`).join(';'), '/api/import/finish/41']);
    for (const r of log) expect(r.url).not.toMatch(/\+|%2B/i);
  });

  test('a point whose item cannot fit in one data path of at most 479 characters is a malformed value, never sent', async ({ page }) => {
    const log = await fakeImportBoard(page, { number: 4294967294 });   // the longest session number
    await loadDashboard(page);
    const fits = '1.' + '1'.repeat(441);   // its item is 454 characters: with the prefix, a path of exactly 479
    const file = 'device,metric,epoch,value\n' + `office,temp,${T0},20.5\noffice,temp,${T0 + 900},${fits}\n` +
      `office,temp,${T0 + 1800},1.${'1'.repeat(442)}\noffice,temp,${T0 + 2700},1.${'1'.repeat(468)}\noffice,temp,${T0 + 3600},21\n`;
    const dropped = 'Dropped 0 point(s) with a malformed epoch, 2 with a malformed value, 0 with a repeated epoch.';
    const message = await importFile(page, 'long-values.csv', file);
    expect(message).toContain('\n' + dropped + '\n');
    await expect(page.locator('#mgmt-status')).toHaveText('Import complete: ' + part('office/temp', 3) + total(3) + ' ' +
      dropped + ' \u2714', { timeout: 20000 });
    const prefix = '/api/import/d/4294967295/';
    expect(posts(log)).toEqual(['/api/import/begin/office/temp', `${prefix}${T0},20.5`, `${prefix}${T0 + 900},${fits}`,
      `${prefix}${T0 + 3600},21`, '/api/import/finish/4294967295']);
    for (const r of log) expect(new URL(r.url).pathname.length).toBeLessThanOrEqual(479);
  });

  test('#274 item 2: dropped points are counted by cause and only good points are sent', async ({ page }) => {
    const log = await fakeImportBoard(page);
    await loadDashboard(page);
    const file = 'device,metric,epoch,value\n' +
      `office,temp,${T0},20.50\noffice,temp,${T0 + 900},abc\noffice,temp,${T0 + 1800},1e39\noffice,temp,17x,21.00\n` +
      `office,temp,${T0},22.00\noffice,temp,${T0 + 2700},21.00\n`;
    const dropped = 'Dropped 1 point(s) with a malformed epoch, 2 with a malformed value, 1 with a repeated epoch.';
    const message = await importFile(page, 'dropped.csv', file);
    expect(message).toContain('\n' + dropped + '\n');
    await expect(page.locator('#mgmt-status')).toHaveText('Import complete: ' + part('office/temp', 2) + total(2) + ' ' +
      dropped + ' \u2714', { timeout: 20000 });
    // the repeated epoch goes once, with its first value
    expect(posts(log)).toEqual(['/api/import/begin/office/temp', `/api/import/d/41/${T0},20.5;${T0 + 2700},21`, '/api/import/finish/41']);
  });

  test('#320: a file whose every point is dropped shows the counts by cause; a file without points keeps the short text', async ({ page }) => {
    const log = await fakeImportBoard(page);
    await loadDashboard(page);
    page.on('dialog', dialog => { throw new Error('unexpected dialog: ' + dialog.message()); });
    await page.evaluate(text => processImportFile(text, 'dropped.csv'),
      `device,metric,epoch,value\noffice,temp,17x,21.00\noffice,temp,${T0},abc\noffice,hum,${T0},1e39\n`);
    await expect(page.locator('#mgmt-status')).toHaveText('No importable points found in file. ' +
      'Dropped 1 point(s) with a malformed epoch, 2 with a malformed value, 0 with a repeated epoch.');
    await page.evaluate(text => processImportFile(text, 'other.csv'), `device,metric,epoch,value\nnosuch,temp,${T0},21.00\n`);
    await expect(page.locator('#mgmt-status')).toHaveText('No importable points found in file');
    expect(posts(log)).toEqual([]);
  });

  test("points more than 900 s ahead of the browser's clock are named before the import; they are still sent", async ({ page }) => {
    const log = await fakeImportBoard(page);
    await loadDashboard(page);
    const now = Math.floor(Date.now() / 1000);
    const file = 'device,metric,epoch,value\n' + `office,temp,${now + 900},20.00\noffice,temp,${now + 5000},21.00\n`;
    const message = await importFile(page, 'ahead.csv', file);
    // exactly 900 s ahead is not named: one point of two
    expect(message).toContain(`\n1 point(s) lie more than 900 s ahead of this browser's clock (first: epoch ${now + 5000}): ` +
      'the board refuses points more than 900 s ahead of its own clock when it takes them.\nContinue?');
    await expect(page.locator('#mgmt-status')).toContainText('Import complete: ', { timeout: 20000 });
    expect(posts(log)).toEqual(['/api/import/begin/office/temp', `/api/import/d/41/${now + 900},20;${now + 5000},21`, '/api/import/finish/41']);
  });

  test('#275 item 3: a begin answered 409 Import in progress is sent again and the series ends done', async ({ page }) => {
    const log = await fakeImportBoard(page, { inProgress: 7 });
    await loadDashboard(page);
    await shortWaits(page);
    const texts = await recordStatus(page);
    const file = 'device,metric,epoch,value\n' + `office,hum,${T0},45.00\noffice,temp,${T0},20.50\n`;
    await importFile(page, 'backup-long.csv', file);
    await expect(page.locator('#mgmt-status')).toHaveText('Import complete: ' + part('office/hum', 1) + '; ' +
      part('office/temp', 1) + total(2) + ' \u2714', { timeout: 20000 });
    // seven refusals, seven retries: the eighth begin opens the session
    expect(posts(log)).toEqual([
      ...Array(8).fill('/api/import/begin/office/hum'), `/api/import/d/41/${T0},45`, '/api/import/finish/41',
      '/api/import/begin/office/temp', `/api/import/d/42/${T0},20.5`, '/api/import/finish/42',
    ]);
    const shown = await texts();
    for (let i = 1; i <= 7; i++) {
      expect(shown).toContain(`Importing office/hum: begin answered 409 Import in progress; sending it again in 10 s (${i} of 7)...`);
    }
  });

  test('#275 item 3: a begin still refused after 7 retries stops the import', async ({ page }) => {
    const log = await fakeImportBoard(page, { inProgress: 8 });
    await loadDashboard(page);
    await shortWaits(page);
    const file = 'device,metric,epoch,value\n' + `office,hum,${T0},45.00\noffice,temp,${T0},20.50\n`;
    await importFile(page, 'backup-long.csv', file);
    await expect(page.locator('#mgmt-status')).toHaveText('Import failed: office/hum: the board still had another import open ' +
      'after 7 retries (409 Import in progress); no later session was sent', { timeout: 20000 });
    expect(posts(log)).toEqual(Array(8).fill('/api/import/begin/office/hum'));
  });

  test('a begin answered 409 History store busy is sent again, at most 3 times', async ({ page }) => {
    const log = await fakeImportBoard(page, { busy: 4 });
    await loadDashboard(page);
    await shortWaits(page);
    const texts = await recordStatus(page);
    const file = 'device,metric,epoch,value\n' + `office,hum,${T0},45.00\noffice,temp,${T0},20.50\n`;
    await importFile(page, 'backup-long.csv', file);
    await expect(page.locator('#mgmt-status')).toHaveText('Import finished with errors: office/hum failed: History store busy; ' +
      part('office/temp', 1) + total(1), { timeout: 20000 });
    expect(posts(log)).toEqual([
      ...Array(4).fill('/api/import/begin/office/hum'),
      '/api/import/begin/office/temp', `/api/import/d/41/${T0},20.5`, '/api/import/finish/41',
    ]);
    const shown = await texts();
    for (let i = 1; i <= 3; i++) {
      expect(shown).toContain(`Importing office/hum: begin answered 409 History store busy; sending it again in 30 s (${i} of 3)...`);
    }
  });

  test('invalid, span and full give Import complete with warnings and the totals', async ({ page }) => {
    const log = await fakeImportBoard(page, { final: {
      'office/hum': { written: 0, invalid: 2, span: 1 },
      'office/temp': { written: 1, kept: 1, full: 1 },
      'wan_ping/ping_ms': { written: 0, full: 2 },
    } });
    await loadDashboard(page);
    let file = 'device,metric,epoch,value\n' +
      `office,hum,${T0},45.00\noffice,hum,${T0 + 900},46.00\noffice,hum,${T0 + 1800},47.00\n` +
      `office,temp,${T0},20.50\noffice,temp,${T0 + 900},20.75\noffice,temp,${T0 + 1800},21.00\n`;
    await importFile(page, 'warn.csv', file);
    await expect(page.locator('#mgmt-status')).toHaveText('Import complete with warnings: ' +
      'office/hum done (written 0, kept 0, invalid 2, span 1, full 0, room 0); ' +
      'office/temp done (written 1, kept 1, invalid 0, span 0, full 1, room 0)' +
      '. Total: written 1, kept 1, invalid 2, span 1, full 1, room 0.', { timeout: 20000 });
    // full alone is a warning too: the board already held that window's points
    file = 'device,metric,epoch,value\n' + `wan_ping,ping_ms,${T0},12.00\n`;
    await importFile(page, 'full.csv', file);
    await expect(page.locator('#mgmt-status')).toHaveText('Import complete with warnings: ' +
      'wan_ping/ping_ms done (written 0, kept 0, invalid 0, span 0, full 2, room 0)' +
      '. Total: written 0, kept 0, invalid 0, span 0, full 2, room 0.', { timeout: 20000 });
    expect(posts(log).filter(p => p.startsWith('/api/import/begin/'))).toEqual(
      ['/api/import/begin/office/hum', '/api/import/begin/office/temp', '/api/import/begin/wan_ping/ping_ms']);
  });

  test('a session with room stops the import', async ({ page }) => {
    const log = await fakeImportBoard(page, { final: { 'office/hum': { room: 3 } } });
    await loadDashboard(page);
    const file = 'device,metric,epoch,value\n' + `office,hum,${T0},45.00\noffice,temp,${T0},20.50\n`;
    await importFile(page, 'backup-long.csv', file);
    await expect(page.locator('#mgmt-status')).toHaveText('Import stopped: ' +
      'office/hum done (written 1, kept 0, invalid 0, span 0, full 0, room 3)' +
      '. Total: written 1, kept 0, invalid 0, span 0, full 0, room 3.' +
      " office/hum: the board's history partition is full (room 3); no later session was sent.", { timeout: 20000 });
    expect(posts(log)).toEqual(['/api/import/begin/office/hum', `/api/import/d/41/${T0},45`, '/api/import/finish/41']);
  });

  test('a file above 32 MB is refused before it is read', async ({ page }) => {
    const log = await fakeImportBoard(page);
    let dialogs = 0;
    page.on('dialog', dialog => { dialogs++; return dialog.dismiss(); });
    await loadDashboard(page);
    // The two files are written outside the tree, in a fresh directory of the system's temporary folder, and removed
    // when the test ends: a run leaves nothing under tests/playwright-results/.
    const dir = fs.mkdtempSync(join(os.tmpdir(), 'import-long-'));
    try {
      const choose = async (name, size) => {
        const file = join(dir, name);
        fs.writeFileSync(file, Buffer.alloc(size, 0x20));
        const chooser = page.waitForEvent('filechooser');
        await page.evaluate(() => importHistoryData());
        await (await chooser).setFiles(file);
      };
      await choose('big.csv', 33554433);
      await expect(page.locator('#mgmt-status')).toHaveText(
        'Import error: the file is larger than 32 MB (33554433 bytes); import it with scripts/history_backup.py');
      // 33,554,432 bytes is not above the limit: the file is read (spaces only: too short)
      await choose('limit.csv', 33554432);
      await expect(page.locator('#mgmt-status')).toHaveText('Import error: File too short (need header + data)', { timeout: 20000 });
      expect(log).toEqual([]);
      expect(dialogs).toBe(0);
    } finally {
      fs.rmSync(dir, { recursive: true, force: true });
    }
  });
});
