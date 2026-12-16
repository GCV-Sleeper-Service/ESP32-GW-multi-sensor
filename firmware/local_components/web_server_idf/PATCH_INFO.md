# web_server_idf local component override

## What
Six patches to `web_server_idf.cpp`: Patches 1 to 3 in `AsyncWebServer::begin()`, Patch 4 at
`AsyncEventSource::loop()`, Patches 5 and 6 in the status switch of `AsyncWebServerRequest::init_response_()`:

**Patch 1 — Stack size (BUG-076):** `config.stack_size = 16384` after `HTTPD_DEFAULT_CONFIG()` and after upstream's own
`stack_size` lines that follow it (ESPHome 2026.4.1 adds 256 there), so 16384 is the value that `httpd_start()` gets

**Patch 2 — DELETE handler (BUG-079):** Register an `HTTP_DELETE` URI handler so
ESP-IDF httpd routes DELETE requests to the AsyncWebServer handler chain instead
of returning a plain-text 405 "Specified method is invalid for this resource".

**Patch 3 — Socket cap (BUG-084, #224):** `config.max_open_sockets = 4` after
`config.lru_purge_enable = true`, only when `CONFIG_SPIRAM` is not defined (boards without
PSRAM: C3, C6). Boards with PSRAM keep ESP-IDF's default of 7.

**Patch 4 — Event stream LRU (BUG-084, #224; #265):** every 250 ms, `AsyncEventSource::loop()` queues one work
item with `httpd_queue_work()`, on every board; in the httpd task it calls `httpd_sess_update_lru_counter()` for each
open event stream whose socket still belongs to its session (`httpd_sess_get_ctx()`). At most one item is queued; an
item that has not run 1 s after it was queued counts as lost and is queued again (#265 item 3). The file includes
`<atomic>` directly (#265 item 4).

**Patch 5 — 202 Accepted (v7.7.2.3):** `case 202` maps to `"202 Accepted"`; without it the switch's default sends 500.

**Patch 6 — Status lines (v7.7.3.1):** the cases 204, 301, 302, 400, 401, 403, 405, 408, 414, 429, 500, 501, 502 and
503, after Patch 5. Upstream's switch knows only 200, 404 and 409, and its default sends 500 for every other code that
`firmware/core` sends.

## Why

### Patch 1 — Stack size
ESP-IDF's `HTTPD_DEFAULT_CONFIG()` hardcodes `.stack_size = 4096`.
ESPHome never overrides it. 4 KB is insufficient for any handler that
performs authentication + HTTP response formatting. Stack overflow crashes
with `StoreProhibited` in `vPortYieldFromInt`.

`CONFIG_HTTPD_STACK_SIZE` in `sdkconfig_options` has zero runtime effect.

### Patch 2 — DELETE handler
Stock ESPHome's `AsyncWebServer::begin()` registers only GET, POST, and OPTIONS
URI handlers. When a DELETE request arrives, ESP-IDF httpd finds no registered
handler for that method and immediately returns its built-in plain-text 405,
before calling any `canHandle()` or `handleRequest()` on our handler objects.
Adding an explicit DELETE handler registration routes DELETE requests through the
same `request_handler` path as GET (no body to read).

### Patch 3 — Socket cap
BUG-084: a board without PSRAM crashed under 8 concurrent HTTP connections; 4 held.
ESP-IDF's default is 7 open sockets. With LRU purge on, a new connection beyond the
cap closes the least recently used one instead of opening an eighth.

### Patch 4 — Event stream LRU
ESP-IDF counts a socket as used only when a request on it ends. The dashboard's event stream
(`/events`) gets no request after its GET, so at the cap of Patch 3 it became the least recently
used socket and a new connection (the aggregator polls with a new connection each time) closed it;
the browser then waits the stream's retry of 30 s. With Patch 4 the purge closes an idle socket.
A burst of requests that ends on every other socket within 250 ms of a refresh, followed by a new connection, can
still close the stream; the browser then reconnects after 30 s. httpd can lose a work item that it accepted (its
control datagram); without a recovery the refresh would stop until the next boot, so an item that has not run 1 s
after it was queued is queued again, and each item carries its number so that a late one never clears a newer item's
mark. When the queue refuses such a retry, the mark of the item still queued is restored: the list of streams is never
rewritten while an accepted item can still read it (v7.7.3.1).

## Reference
- BUG-075, BUG-076 (stack size)
- LESSON-OPS-100, LESSON-OPS-101 (stack size)
- Critical Rules 40, 41 (stack size)
- BUG-079 (DELETE handler)
- LESSON-OPS-108, LESSON-OPS-109 (DELETE handler)
- BUG-084, issue #224 (socket cap, event stream LRU)
- R12 external round, H1 (202 Accepted), H3 (one work item, session check)
- Issue #265 items 3 and 4 (a lost work item, `<atomic>`; v7.7.3.1)
- R14 audit, H3 (a refused retry) and M4 (the status lines; v7.7.3.1)

## Upstream source
- ESPHome version: Version: 2026.4.1
- ESP-IDF version: 5.5.4
- Source path: /opt/esphome/.venv/lib/python3.12/site-packages/esphome/components/web_server_idf
- Copied: 2026-04-23T16:53:02-07:00

## After ESPHome upgrade
Re-run: `bash scripts/patch-esphome-httpd-stack.sh`
