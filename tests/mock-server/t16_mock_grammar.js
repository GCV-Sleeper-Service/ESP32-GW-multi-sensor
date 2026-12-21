#!/usr/bin/env node
/**
 * tests/mock-server/t16_mock_grammar.js
 * v7.7.3.2 (#275 item 5): the mock server answers every row of tests/fixtures/import-grammar.tsv as the board does.
 * It starts its own mock server on a free port, opens an import session of office/temp and posts each row's data
 * component, then the generated cases of 256 items (200), 257 items (400) and 256 items with a trailing ';' (200).
 * Run from the repository root: node tests/mock-server/t16_mock_grammar.js
 * Last line: "T16_MOCK_GRAMMAR PASS: every case" (exit 0) or "T16_MOCK_GRAMMAR FAIL (<k>)" (exit 1).
 */
'use strict';

const fs = require('fs');
const http = require('http');
const net = require('net');
const path = require('path');
const { spawn } = require('child_process');

const ROOT = path.join(__dirname, '..', '..');
const TABLE = path.join(ROOT, 'tests', 'fixtures', 'import-grammar.tsv');
const ROWS = 37;
const T0 = 1765000800;

function fail(message) {
  console.log('FAIL: ' + message);
  console.log('T16_MOCK_GRAMMAR FAIL (1)');
  process.exit(1);
}

function freePort() {
  return new Promise((resolve, reject) => {
    const probe = net.createServer();
    probe.once('error', reject);
    probe.listen(0, '127.0.0.1', () => {
      const port = probe.address().port;
      probe.close(() => resolve(port));
    });
  });
}

function post(port, urlPath) {
  return new Promise((resolve, reject) => {
    const req = http.request({
      host: '127.0.0.1', port, path: urlPath, method: 'POST',
      headers: { 'Content-Type': 'application/x-www-form-urlencoded', 'Content-Length': 3 },
    }, res => {
      let body = '';
      res.setEncoding('utf8');
      res.on('data', chunk => { body += chunk; });
      res.on('end', () => resolve({ status: res.statusCode, body }));
    });
    req.on('error', reject);
    req.end('a=1');
  });
}

function readTable() {
  let text;
  try { text = fs.readFileSync(TABLE, 'utf8'); } catch (e) { fail('cannot read ' + TABLE + ': ' + e.message); }
  const cases = [];
  text.split('\n').forEach((line, index) => {
    if (line === '' || line.startsWith('#')) return;
    const fields = line.split('\t');
    if (fields.length !== 2 || !/^(200|400)$/.test(fields[1])) fail('line ' + (index + 1) + ' of the table is not <data>\\t<200|400>');
    cases.push({ data: fields[0], want: Number(fields[1]) });
  });
  if (cases.length !== ROWS) fail('the table holds ' + cases.length + ' rows, not ' + ROWS);
  const many = Array.from({ length: 256 }, (_, i) => `${T0 + i},1`).join(';');
  cases.push({ data: many, want: 200, label: '<256 items>' });
  cases.push({ data: many + `;${T0 + 256},1`, want: 400, label: '<257 items>' });
  cases.push({ data: many + ';', want: 200, label: "<256 items and ';'>" });
  return cases;
}

function startServer(port) {
  return new Promise((resolve, reject) => {
    const child = spawn(process.execPath, ['tests/mock-server/server.js', '--port', String(port)],
      { cwd: ROOT, stdio: ['ignore', 'pipe', 'pipe'] });
    const ready = `Mock ESP32 gateway server listening on http://127.0.0.1:${port}`;
    let out = '';
    const timer = setTimeout(() => { child.kill(); reject(new Error('the mock server did not start within 10 s')); }, 10000);
    child.stdout.on('data', chunk => {
      out += chunk;
      if (out.split('\n').some(line => line.trim() === ready)) {
        clearTimeout(timer);
        resolve(child);
      }
    });
    child.on('exit', code => { clearTimeout(timer); reject(new Error('the mock server ended with ' + code)); });
  });
}

async function main() {
  const cases = readTable();
  const port = await freePort();
  let child;
  try { child = await startServer(port); } catch (e) { fail(e.message); }
  let failures = 0;
  try {
    const begin = await post(port, '/api/import/begin/office/temp');
    let number = null;
    try { number = JSON.parse(begin.body).session; } catch (e) { /* checked below */ }
    if (begin.status !== 202 || !Number.isInteger(number)) {
      console.log(`FAIL: begin of office/temp answered ${begin.status} ${begin.body}`);
      failures++;
    } else {
      for (const c of cases) {
        const got = (await post(port, `/api/import/d/${number}/${c.data}`)).status;
        if (got !== c.want) {
          console.log(`FAIL: '${c.label || c.data}' expected ${c.want} got ${got}`);
          failures++;
        }
      }
    }
  } catch (e) {
    console.log('FAIL: ' + e.message);
    failures++;
  } finally {
    child.removeAllListeners('exit');
    child.kill();
  }
  if (failures) {
    console.log(`T16_MOCK_GRAMMAR FAIL (${failures})`);
    process.exit(1);
  }
  console.log('T16_MOCK_GRAMMAR PASS: every case');
  process.exit(0);
}

main();
