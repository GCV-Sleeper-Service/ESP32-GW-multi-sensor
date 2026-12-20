// @ts-check
/**
 * tests/browser/backup-all.spec.js
 * v7.7.3.2 (#221): the dashboard's button "Backup (all devices)" reads every stored series of the board, one
 * GET /api/v2/history/<device>/<metric> at a time, and saves one file in the long format device,metric,epoch,value that
 * scripts/history_backup.py export writes, byte for byte. A read that fails gives no file. The old Export All stays
 * (tests/browser/theme-export.spec.js).
 */
'use strict';
const { test, expect } = require('@playwright/test');
const crypto = require('crypto');
const fs = require('fs');
const http = require('http');
const os = require('os');
const path = require('path');
const { execFile, execFileSync } = require('child_process');
const { loadDashboard, stopDashboardNetwork } = require('./test-helpers');

const ROOT = path.join(__dirname, '..', '..');
const FIXTURES = path.join(ROOT, 'tests', 'fixtures');
const MANIFEST = JSON.parse(fs.readFileSync(path.join(FIXTURES, 'manifest.json'), 'utf8'));
// A history file as the mock server serves it: from tests/fixtures/variants/<FIXTURE_SET>/ when the job sets one (the CI job
// browser-tests (3sensor) does), else, or when that folder lacks the file, from tests/fixtures/, as loadFixture() of
// tests/mock-server/server.js reads it (PR #319).
function servedFixture(name) {
  const primary = path.join(FIXTURES, 'variants', process.env.FIXTURE_SET || '', name);
  return fs.readFileSync(process.env.FIXTURE_SET && fs.existsSync(primary) ? primary : path.join(FIXTURES, name), 'utf8');
}
// A login made for this run only, never a fixed one (R12 external round, H8).
const TEST_USER = 'test-' + crypto.randomBytes(4).toString('hex');
const TEST_PASS = crypto.randomBytes(12).toString('hex');
const T0 = 1765000800;

// The stored series of the fixture manifest (category environmental or network, a history metric), sorted.
const SERIES = ['first_floor/hum', 'first_floor/temp', 'office/hum', 'office/temp', 'outside/hum', 'outside/temp',
  'wan_ping/ping_ms', 'wan_ping/success_pct'];

// The script's export, run without blocking this test's own server (a synchronous call would).
function scriptExport(host, out) {
  return new Promise(resolve => {
    execFile('python3', ['scripts/history_backup.py', 'export', '--host', host, '--out', out],
      { cwd: ROOT, encoding: 'utf8', timeout: 60000 },
      (error, stdout, stderr) => resolve({ code: error ? (error.code ?? 1) : 0, out: stdout + stderr }));
  });
}

// A file of the running test, outside the tree: in a fresh directory of the system's temporary folder, which the
// afterEach below removes. A run leaves nothing under tests/playwright-results/.
/** @type {string|null} */
let scratch = null;
function scratchFile(name) {
  if (!scratch) scratch = fs.mkdtempSync(path.join(os.tmpdir(), 'backup-all-'));
  return path.join(scratch, name);
}
function removeScratch() {
  if (scratch) fs.rmSync(scratch, { recursive: true, force: true });
  scratch = null;
}

// Clicks the button and returns the download (or the time-out error when none comes).
async function backup(page) {
  const download = page.waitForEvent('download', { timeout: 20000 });
  await page.locator('[data-export-backup="1"]').click();
  return download;
}

async function downloadBytes(download) {
  return fs.readFileSync(/** @type {string} */ (await download.path()));
}

// Counts the downloads of the page.
function countDownloads(page) {
  const seen = [];
  page.on('download', d => seen.push(d.suggestedFilename()));
  return seen;
}

test.describe('v7.7.3.2 Backup (all devices): the script\'s long format', () => {
  test.afterEach(async ({ page }) => { await stopDashboardNetwork(page); });
  test.afterEach(() => { removeScratch(); });

  test('the backup file equals the script\'s export of the same mock, byte for byte', async ({ page }) => {
    const out = scratchFile('script.csv');
    const run = await scriptExport('127.0.0.1:3737', out);
    expect(run.out).toContain(`export: 576 points of 6 series to ${out}`);
    expect(run.code).toBe(0);
    await loadDashboard(page);
    await expect(page.locator('[data-export-all="1"]')).toHaveText('Export All');
    const download = await backup(page);
    const name = await page.evaluate(() => 'gateway-backup-' + sensorSlug(getExportGatewayHostname()) + '-' +
      currentExportDateTag() + '.csv');
    expect(name).toMatch(/^gateway-backup-[a-z0-9_]+-\d{4}-\d{2}-\d{2}\.csv$/);
    expect(download.suggestedFilename()).toBe(name);
    const bytes = await downloadBytes(download);
    expect(bytes.equals(fs.readFileSync(out))).toBe(true);
    expect(bytes.subarray(0, 26).toString()).toBe('device,metric,epoch,value\n');
    await expect(page.locator('#export-status')).toHaveText(`Backup ready: 576 points of 6 series in ${name} \u2714`);
  });

  test('NaN, nan, unsorted and repeated epochs and an empty series: the backup equals the script\'s export', async ({ page }) => {
    // Answers of the board's form (<epoch>,<%.2f> or <epoch>, for NaN), and some it never sends; both readers get them.
    const table = {
      'office/temp': `${T0 + 900},21.25\n${T0},nan\n${T0 + 1800},21.40\n${T0},22.00\n`,
      'office/hum': '',
      'first_floor/temp': `${T0},\n`,
      'first_floor/hum': `${T0},45.00\n\n${T0 + 900},-0.00\n`,
      'outside/temp': `${T0},NaN\n${T0 + 900},21.5\n`,
      'outside/hum': `${T0 + 21600},50.10\n${T0},49.90\n`,
      'wan_ping/ping_ms': `${T0},12.50\n`,
      'wan_ping/success_pct': `${T0},100.00\n`,
    };
    const answer = (pathname) => {
      const m = pathname.match(/^\/api\/v2\/history\/([^/]+)\/([^/]+)$/);
      return m ? table[m[1] + '/' + m[2]] : undefined;
    };
    const server = http.createServer((req, res) => {
      const pathname = new URL(req.url || '/', 'http://x').pathname;
      if (pathname === '/api/manifest') {
        res.writeHead(200, { 'Content-Type': 'application/json' });
        return res.end(JSON.stringify(MANIFEST));
      }
      const text = answer(pathname);
      if (text !== undefined) {
        res.writeHead(200, { 'Content-Type': 'text/plain' });
        return res.end(text);
      }
      res.writeHead(404, { 'Content-Type': 'text/plain' });
      res.end('Not found');
    });
    await new Promise(resolve => server.listen(0, '127.0.0.1', () => resolve(undefined)));
    const out = scratchFile('script.csv');
    let run;
    try {
      run = await scriptExport(`127.0.0.1:${/** @type {import('net').AddressInfo} */ (server.address()).port}`, out);
    } finally {
      server.close();
    }
    expect(run.out).toContain(`export: 12 points of 7 series to ${out}`);
    expect(run.code).toBe(0);
    await page.route('**/api/v2/history/**', route => {
      const text = answer(new URL(route.request().url()).pathname);
      if (text === undefined) return route.fulfill({ status: 404, body: 'Not found' });
      return route.fulfill({ status: 200, contentType: 'text/plain', body: text });
    });
    await loadDashboard(page);
    const bytes = await downloadBytes(await backup(page));
    expect(bytes.toString()).toBe(fs.readFileSync(out, 'utf8'));
    expect(bytes.equals(fs.readFileSync(out))).toBe(true);
    await expect(page.locator('#export-status')).toContainText('Backup ready: 12 points of 7 series in gateway-backup-');
  });

  test('a series that answers 500 gives no file and names it', async ({ page }) => {
    await page.route('**/api/v2/history/office/hum', route => route.fulfill({ status: 500, body: 'error' }));
    await loadDashboard(page);
    const downloads = countDownloads(page);
    await page.locator('[data-export-backup="1"]').click();
    await expect(page.locator('#export-status')).toHaveText('Backup failed: office/hum: HTTP 500; run it again', { timeout: 20000 });
    await page.waitForTimeout(1000);
    expect(downloads).toEqual([]);
  });

  test('a read that fails gives no file', async ({ page }) => {
    await page.route('**/api/v2/history/office/temp', route => route.abort('connectionreset'));
    await loadDashboard(page);
    const downloads = countDownloads(page);
    await page.locator('[data-export-backup="1"]').click();
    await expect(page.locator('#export-status')).toHaveText(/^Backup failed: office\/temp: .+; run it again$/, { timeout: 20000 });
    await page.waitForTimeout(1000);
    expect(downloads).toEqual([]);
  });

  test('the reads go one at a time through /api/v2/history with no query', async ({ page }) => {
    const reads = [];
    let inFlight = 0;
    let most = 0;
    await page.route('**/api/v2/history/**', async route => {
      const url = new URL(route.request().url());
      const read = { path: url.pathname, search: url.search, method: route.request().method(), start: Date.now(), end: 0 };
      reads.push(read);
      inFlight++;
      most = Math.max(most, inFlight);
      const response = await route.fetch();
      await new Promise(resolve => setTimeout(resolve, 100));
      read.end = Date.now();
      inFlight--;
      return route.fulfill({ response });
    });
    await loadDashboard(page);
    await backup(page);
    await expect(page.locator('#export-status')).toContainText('Backup ready: 576 points of 6 series');
    expect(reads.map(r => r.path)).toEqual(SERIES.map(s => '/api/v2/history/' + s));
    expect(reads.every(r => r.search === '' && r.method === 'GET')).toBe(true);
    expect(most).toBe(1);
    // 300 ms between the end of one read and the start of the next (BUG-043)
    for (let i = 1; i < reads.length; i++) expect(reads[i].start - reads[i - 1].end).toBeGreaterThanOrEqual(250);
  });

  test('the backup file imports in the panel as one session per series', async ({ page }) => {
    test.setTimeout(60000);
    await loadDashboard(page);
    const bytes = await downloadBytes(await backup(page));

    // The import panel's fake board (as tests/browser/import-long.spec.js): records each request; each begin opens the
    // next session; the counters are the points sent.
    const log = [];
    let session = null;
    let number = 40;
    await page.route('**/api/import/**', route => {
      const req = route.request();
      const p = decodeURIComponent(new URL(req.url()).pathname);
      log.push(p);
      let m = p.match(/^\/api\/import\/begin\/([^/]+)\/([^/]+)$/);
      if (m) {
        number++;
        session = { state: 'open', device: m[1], metric: m[2], session: number, queued: 0, written: 0, kept: 0, invalid: 0,
          span: 0, full: 0, room: 0, stack_free: 5000 };
        return route.fulfill({ status: 202, json: { ok: true, device_id: m[1], metric: m[2], state: 'open', session: number } });
      }
      m = p.match(/^\/api\/import\/d\/([^/]+)\/(.+)$/);
      if (m && session && session.state === 'open' && m[1] === String(session.session)) {
        const n = m[2].split(';').length;
        session.queued += n;
        session.written += n;
        return route.fulfill({ json: { ok: true, queued: n } });
      }
      m = p.match(/^\/api\/import\/finish\/([^/]+)$/);
      if (m && session && session.state === 'open' && m[1] === String(session.session)) {
        session.state = 'done';
        return route.fulfill({ status: 202, json: { ok: true, state: 'finishing' } });
      }
      if (p === '/api/import/status') return route.fulfill({ json: session || { state: 'none', session: 0 } });
      return route.fulfill({ status: 409, json: { ok: false, message: 'No import', status: 409 } });
    });
    page.once('dialog', dialog => dialog.accept());
    const chooser = page.waitForEvent('filechooser');
    await page.evaluate(() => importHistoryData());
    await (await chooser).setFiles({ name: 'gateway-backup.csv', mimeType: 'text/csv', buffer: bytes });
    await page.locator('#authUsername').fill(TEST_USER);
    await page.locator('#authPassword').fill(TEST_PASS);
    await page.locator('#authSubmit').click();
    await expect(page.locator('#mgmt-status')).toContainText('Import complete: ', { timeout: 40000 });
    await expect(page.locator('#mgmt-status')).toContainText('. Total: written 576, kept 0, invalid 0, span 0, full 0, room 0.');

    // one session per series with points (the empty ones have no line); each value goes in the script's text form, as
    // format_value of scripts/history_backup.py writes it ('45.00' as '45')
    const textForm = values => JSON.parse(execFileSync('python3', ['-I', '-c',
      'import json, sys; sys.path.insert(0, sys.argv[1]); import history_backup as hb; ' +
      'print(json.dumps([hb.format_value(v) for v in json.load(sys.stdin)]))', path.join(ROOT, 'scripts')],
    { input: JSON.stringify(values), encoding: 'utf8' }));
    const filled = SERIES.filter(s => servedFixture(`history-${s.replace('/', '-')}.csv`).trim());
    expect(log.filter(p => p.startsWith('/api/import/begin/'))).toEqual(filled.map(s => '/api/import/begin/' + s));
    filled.forEach((s, i) => {
      const want = new Map();
      const rows = servedFixture(`history-${s.replace('/', '-')}.csv`).split('\n')
        .filter(Boolean).map(line => line.split(','));
      const forms = textForm(rows.map(([, value]) => value));
      rows.forEach(([epoch], k) => { if (!want.has(Number(epoch))) want.set(Number(epoch), forms[k]); });
      const items = Array.from(want.keys()).sort((a, b) => a - b).map(e => `${e},${want.get(e)}`);
      const prefix = `/api/import/d/${41 + i}/`;
      expect(log.filter(p => p.startsWith(prefix)).flatMap(p => p.slice(prefix.length).split(';'))).toEqual(items);
    });
  });
});
