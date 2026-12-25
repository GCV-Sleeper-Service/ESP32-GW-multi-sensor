// @ts-check
/**
 * tests/browser/export-all.spec.js
 * v7.7.3.3 (#311): "Export All" with a device whose read fails. The file and the status name the device, without the check
 * mark; when no row came at all there is no file. A device without a history metric is not asked, and its own export
 * button still answers "Export failed: HTTP 404". A failed read is a status other than 200: the board's history routes
 * answer 404, 400 or 409.
 */
'use strict';
const { test, expect } = require('@playwright/test');
const fs = require('fs');
const http = require('http');
const path = require('path');
const { loadDashboard, stopDashboardNetwork } = require('./test-helpers');

const MIXED = JSON.parse(fs.readFileSync(path.join(__dirname, '..', 'fixtures', 'variants', 'mixed', 'manifest.json'), 'utf8'));
const T0 = 1765000800;
const HISTORY = /\/history\/([^/]+)\/([^/?]+)/;

// Answers every history request of the page from a table of <device>/<metric>: a text (200) or a status code.
async function serveHistory(page, table) {
  await page.route(HISTORY, route => {
    const m = new URL(route.request().url()).pathname.match(HISTORY);
    const answer = m ? table[m[1] + '/' + m[2]] : undefined;
    if (typeof answer === 'string') return route.fulfill({ status: 200, contentType: 'text/plain', body: answer });
    return route.fulfill({ status: answer || 404, contentType: 'text/plain', body: 'error' });
  });
}

// Clicks Export All and gives the file's name, its text and the page's date tag.
async function exportAll(page) {
  const waiting = page.waitForEvent('download', { timeout: 20000 });
  await page.locator('[data-export-all="1"]').click();
  const download = await waiting;
  return {
    name: download.suggestedFilename(),
    text: fs.readFileSync(/** @type {string} */ (await download.path()), 'utf8'),
    date: await page.evaluate(() => currentExportDateTag()),
  };
}

const TWO_ROWS = `${T0},21.25\n${T0 + 900},21.50\n`;

test.describe('v7.7.3.3 Export All: a failed device is named (#311)', () => {
  test.afterEach(async ({ page }) => { await stopDashboardNetwork(page); });

  test('a device with rows, an empty one and a failed one: only the failed one is named, in the status and the file name', async ({ page }) => {
    await serveHistory(page, {
      'office/temp': TWO_ROWS, 'office/hum': TWO_ROWS,
      'first_floor/temp': '', 'first_floor/hum': '',
      'outside/temp': TWO_ROWS, 'outside/hum': 409,
      'wan_ping/ping_ms': `${T0},12.50\n`, 'wan_ping/success_pct': `${T0},100.00\n`,
    });
    await loadDashboard(page);
    const name = await page.evaluate(() => SENSORS.find(sensor => sensor.id === 'outside').name);
    const file = await exportAll(page);
    expect(file.name).toBe(`gateway-history-multi-partial-without-outside-${file.date}.csv`);
    await expect(page.locator('#export-status')).toHaveText(
      `Merged export incomplete: ${name} failed; 2 rows of the other devices in ${file.name}`);
    // line 1 is the header that both importers read, and no line is added
    const lines = file.text.split('\n');
    expect(lines).toHaveLength(4);
    expect(lines[0]).toMatch(/^gateway_host,.*,office_temp_c,.*,outside_temp_c,/);
    expect(lines[1]).toContain(`,${T0},`);
    expect(lines[2]).toContain(`,${T0 + 900},`);
    expect(lines[3]).toBe('');
    const at = lines[0].split(',').indexOf('outside_temp_c');
    expect(lines[1].split(',')[at]).toBe('');
  });

  test('two failed devices are both named', async ({ page }) => {
    await serveHistory(page, { 'office/temp': 404, 'office/hum': 404, 'first_floor/temp': TWO_ROWS, 'first_floor/hum': TWO_ROWS,
      'outside/temp': '', 'outside/hum': '', 'wan_ping/ping_ms': 404, 'wan_ping/success_pct': 404 });
    await loadDashboard(page);
    const names = await page.evaluate(() => SENSORS.filter(sensor => sensor.id === 'office' || sensor.id === 'wan_ping')
      .map(sensor => sensor.name).join(', '));
    const file = await exportAll(page);
    expect(file.name).toBe(`gateway-history-multi-partial-without-office-wan_ping-${file.date}.csv`);
    await expect(page.locator('#export-status')).toHaveText(
      `Merged export incomplete: ${names} failed; 2 rows of the other devices in ${file.name}`);
  });

  test('every request fails: no file, and the status names every device that was asked', async ({ page }) => {
    await serveHistory(page, {});
    await loadDashboard(page);
    // nas01, which some fixture sets hold, has no history metric: it is not asked and not named
    const names = await page.evaluate(() => SENSORS.filter(sensor => sensor.id !== 'nas01').map(sensor => sensor.name).join(', '));
    const downloads = [];
    page.on('download', download => downloads.push(download.suggestedFilename()));
    await page.locator('[data-export-all="1"]').click();
    await expect(page.locator('#export-status')).toHaveText(`Export failed: ${names} failed; no rows, no file`, { timeout: 20000 });
    await page.waitForTimeout(1000);
    expect(downloads).toEqual([]);
  });

  test('a failed device and no row from the others: no file, and the status names only the failed device', async ({ page }) => {
    await serveHistory(page, { 'office/temp': '', 'office/hum': '', 'first_floor/temp': '', 'first_floor/hum': '',
      'outside/temp': 400, 'outside/hum': '', 'wan_ping/ping_ms': '', 'wan_ping/success_pct': '' });
    await loadDashboard(page);
    const name = await page.evaluate(() => SENSORS.find(sensor => sensor.id === 'outside').name);
    const downloads = [];
    page.on('download', download => downloads.push(download.suggestedFilename()));
    await page.locator('[data-export-all="1"]').click();
    await expect(page.locator('#export-status')).toHaveText(`Export failed: ${name} failed; no rows, no file`, { timeout: 20000 });
    await page.waitForTimeout(1000);
    expect(downloads).toEqual([]);
  });

  test('an answer cut in the middle, as the board closes the socket: the device is named', async ({ page }) => {
    // A chunked answer without its last chunk, from a real server: page.route cannot cut a body.
    const server = http.createServer((req, res) => {
      res.writeHead(200, { 'Content-Type': 'text/plain', 'Access-Control-Allow-Origin': '*' });
      res.write(TWO_ROWS, () => setTimeout(() => res.destroy(), 100));
    });
    await new Promise(resolve => server.listen(0, '127.0.0.1', () => resolve(undefined)));
    const port = /** @type {import('net').AddressInfo} */ (server.address()).port;
    try {
      await page.route('**/history/office/hum', route => route.continue({ url: `http://127.0.0.1:${port}/` }));
      await loadDashboard(page);
      const name = await page.evaluate(() => SENSORS.find(sensor => sensor.id === 'office').name);
      const file = await exportAll(page);
      expect(file.name).toBe(`gateway-history-multi-partial-without-office-${file.date}.csv`);
      await expect(page.locator('#export-status')).toContainText(`Merged export incomplete: ${name} failed; `);
      await expect(page.locator('#export-status')).not.toContainText('\u2714');
    } finally {
      server.closeAllConnections();
      server.close();
    }
  });

  test('a device without a history metric is not asked, and the export is ready', async ({ page }) => {
    const asked = [];
    page.on('request', request => { if (HISTORY.test(request.url())) asked.push(new URL(request.url()).pathname); });
    await page.route('**/api/manifest', route => route.fulfill({ json: MIXED }));
    await loadDashboard(page);
    expect(await page.evaluate(() => SENSORS.map(sensor => sensor.id))).toEqual(['office', 'first_floor', 'wan_ping', 'nas01']);
    const file = await exportAll(page);
    expect(file.name).toBe(`gateway-history-multi-${file.date}.csv`);
    await expect(page.locator('#export-status')).toHaveText(/^Merged export ready \(\d+ rows\) \u2714$/);
    expect(asked.filter(pathname => pathname.includes('/wan_ping/')).length).toBeGreaterThan(0);
    expect(asked.filter(pathname => pathname.includes('/nas01/'))).toEqual([]);
  });

  test('the single button of a device without a history metric still answers Export failed: HTTP 404', async ({ page }) => {
    await page.route('**/api/manifest', route => route.fulfill({ json: MIXED }));
    await page.route('**/nas01/**', route => route.fulfill({ status: 404, contentType: 'text/plain', body: 'error' }));
    await loadDashboard(page);
    const name = await page.evaluate(() => SENSORS.find(sensor => sensor.id === 'nas01').name);
    const downloads = [];
    page.on('download', download => downloads.push(download.suggestedFilename()));
    await page.evaluate(sensorName => exportSensorCSV('nas01', sensorName), name);
    await expect(page.locator('#export-status')).toHaveText('Export failed: HTTP 404', { timeout: 20000 });
    expect(downloads).toEqual([]);
  });
});
