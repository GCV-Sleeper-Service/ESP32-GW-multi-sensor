#!/usr/bin/env bash
# ─────────────────────────────────────────────────────────────────────────────
# patch-esphome-httpd-stack.sh
#
# Creates a local ESPHome component override for web_server_idf that increases
# the httpd task stack from the hardcoded 4 KB to 16 KB.
#
# WHY:  ESP-IDF's HTTPD_DEFAULT_CONFIG() macro hardcodes .stack_size = 4096.
#       ESPHome's web_server_idf.cpp calls httpd_start() with that default and
#       never overrides it. Any HTTP handler doing auth + response formatting
#       overflows 4 KB, crashing with StoreProhibited in vPortYieldFromInt.
#       CONFIG_HTTPD_STACK_SIZE in sdkconfig_options has ZERO effect — it is
#       dead config.  See BUG-075/076, LESSON-OPS-100.
#
# HOW:  Copies ESPHome's installed web_server_idf component into the project
#       as a local override, then applies a single-line patch to set
#       config.stack_size = 16384 after HTTPD_DEFAULT_CONFIG().
#
# USAGE:
#       bash scripts/patch-esphome-httpd-stack.sh          # first time or after ESPHome upgrade
#       bash scripts/patch-esphome-httpd-stack.sh --check  # verify patch is applied, exit 0/1
#
# AFTER ESPHOME UPGRADE:
#       Re-run this script.  It copies the NEW upstream files and re-applies
#       the same one-line patch.  If the patch target changed (ESPHome rewrote
#       the begin() method), the script fails loudly so you can inspect.
#
# YAML: Each board profile or generated YAML must include:
#         external_components:
#           - source:
#               type: local
#               path: local_components
#             components: [web_server_idf]
#
# ─────────────────────────────────────────────────────────────────────────────
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"
TARGET_DIR="$PROJECT_ROOT/firmware/local_components/web_server_idf"

# ── Locate ESPHome's installed component ──────────────────────────────────────
ESPHOME_COMPONENT=""
for candidate in \
    /opt/esphome/.venv/lib/python3.*/site-packages/esphome/components/web_server_idf \
    "$HOME/.local/lib/python3.*/site-packages/esphome/components/web_server_idf" \
    "$(python3 -c 'import esphome; import os; print(os.path.join(os.path.dirname(esphome.__file__), "components", "web_server_idf"))' 2>/dev/null || true)"
do
    # Expand globs
    for expanded in $candidate; do
        if [[ -f "$expanded/web_server_idf.cpp" ]]; then
            ESPHOME_COMPONENT="$expanded"
            break 2
        fi
    done
done

if [[ -z "$ESPHOME_COMPONENT" ]]; then
    echo "ERROR: Cannot find ESPHome's web_server_idf component."
    echo "       Is ESPHome installed?  Tried common paths and Python import."
    exit 1
fi

echo "Found ESPHome component: $ESPHOME_COMPONENT"

# ── Check mode ────────────────────────────────────────────────────────────────
if [[ "${1:-}" == "--check" ]]; then
    if [[ ! -f "$TARGET_DIR/web_server_idf.cpp" ]]; then
        echo "FAIL: Local override not found at $TARGET_DIR"
        exit 1
    fi
    FAIL=0
    if grep -q 'config\.stack_size = 16384;' "$TARGET_DIR/web_server_idf.cpp"; then
        ESPHOME_VERSION=$(esphome version 2>/dev/null || echo "unknown")
        echo "OK: httpd stack patch is applied (ESPHome $ESPHOME_VERSION)"
    else
        echo "FAIL: Stack size patch line is missing."
        FAIL=1
    fi
    if grep -q 'httpd_register_uri_handler(this->server_, &handler_delete);' "$TARGET_DIR/web_server_idf.cpp"; then
        echo "OK: HTTP_DELETE handler registration patch is applied"
    else
        echo "FAIL: HTTP_DELETE handler registration is missing."
        FAIL=1
    fi
    if grep -q 'config\.max_open_sockets = 4;' "$TARGET_DIR/web_server_idf.cpp"; then
        echo "OK: socket cap patch is applied"
    else
        echo "FAIL: Socket cap patch (BUG-084) is missing."
        FAIL=1
    fi
    if grep -q 'stream_lru_refresh, (void \*) (uintptr_t) stream_lru_seq)' "$TARGET_DIR/web_server_idf.cpp" &&
       grep -q '^#include <atomic>  // PATCHED: #265' "$TARGET_DIR/web_server_idf.cpp"; then
        echo "OK: event stream LRU patch is applied"
    else
        echo "FAIL: Event stream LRU patch (BUG-084) is missing."
        FAIL=1
    fi
    if grep -q 'status = "202 Accepted";' "$TARGET_DIR/web_server_idf.cpp"; then
        echo "OK: 202 Accepted patch is applied"
    else
        echo "FAIL: 202 Accepted patch (v7.7.2.3) is missing."
        FAIL=1
    fi
    if grep -q 'PATCH6-BEGIN' "$TARGET_DIR/web_server_idf.cpp" &&
       grep -q 'status = "503 Service Unavailable";' "$TARGET_DIR/web_server_idf.cpp"; then
        echo "OK: status lines patch is applied"
    else
        echo "FAIL: Status lines patch (v7.7.3.1) is missing."
        FAIL=1
    fi
    if [[ "$FAIL" -eq 0 ]]; then
        echo "    $TARGET_DIR/web_server_idf.cpp"

        # Check for upstream drift — warn if installed copy differs from our
        # base (ignoring both patch lines)
        UPSTREAM="$ESPHOME_COMPONENT/web_server_idf.cpp"
        LOCAL="$TARGET_DIR/web_server_idf.cpp"
        DIFF_COUNT=$(diff \
            <(sed -e '/config\.stack_size = 16384;/d' \
                  -e '/PATCH2-BEGIN/,/PATCH2-END/d' \
                  -e '/PATCH3-BEGIN/,/PATCH3-END/d' \
                  -e '/PATCH4-BEGIN/,/PATCH4-END/d' \
                  -e '/PATCH5-BEGIN/,/PATCH5-END/d' \
                  -e '/PATCH6-BEGIN/,/PATCH6-END/d' "$LOCAL") \
            "$UPSTREAM" | grep -c '^[<>]' || true)
        if [[ "$DIFF_COUNT" -gt 0 ]]; then
            echo "WARNING: Upstream web_server_idf.cpp has diverged ($DIFF_COUNT line differences)."
            echo "         Re-run this script without --check to update."
        fi
        exit 0
    else
        exit 1
    fi
fi

# ── Copy upstream files ───────────────────────────────────────────────────────
echo "Copying upstream component to $TARGET_DIR ..."
mkdir -p "$TARGET_DIR"

# Copy all source files (.cpp, .h, .py)
for ext in cpp h py; do
    for src in "$ESPHOME_COMPONENT"/*."$ext"; do
        [[ -f "$src" ]] || continue
        cp "$src" "$TARGET_DIR/"
        echo "  copied $(basename "$src")"
    done
done

# ── Apply patches ─────────────────────────────────────────────────────────────
CPP_FILE="$TARGET_DIR/web_server_idf.cpp"

# Verify the patch targets exist
if ! grep -q 'httpd_config_t config = HTTPD_DEFAULT_CONFIG();' "$CPP_FILE"; then
    echo "ERROR: Cannot find HTTPD_DEFAULT_CONFIG() in $CPP_FILE"
    echo "       ESPHome may have changed the httpd init code."
    echo "       Manual inspection required."
    exit 1
fi

if ! grep -q 'httpd_register_uri_handler(this->server_, &handler_options);' "$CPP_FILE"; then
    echo "ERROR: Cannot find handler_options registration anchor in $CPP_FILE"
    echo "       ESPHome may have changed the URI handler registration code."
    echo "       Manual inspection required."
    exit 1
fi

# ── Patch 1: Stack size ────────────────────────────────────────────────────────
# Check if already patched (re-run after copy means it's not)
if grep -q 'config\.stack_size = 16384;' "$CPP_FILE"; then
    echo "Patch 1 (stack size) already present — skipping."
else
    # The line goes after HTTPD_DEFAULT_CONFIG() and after upstream's own stack_size lines that follow it (ESPHome 2026.4.1
    # adds 256 there), so 16384 is the value that httpd_start() gets.
    python3 - "$CPP_FILE" << 'PYEOF'
import re, sys

path = sys.argv[1]
with open(path, 'r') as f:
    lines = f.read().split('\n')
i = [k for k, l in enumerate(lines) if 'httpd_config_t config = HTTPD_DEFAULT_CONFIG();' in l][0] + 1
while i < len(lines) and re.match(r'\s*config\.stack_size\s*=', lines[i]):
    i += 1
lines.insert(i, '  config.stack_size = 16384;  // PATCHED: BUG-076 — ESPHome default 4KB overflows with any non-trivial handler')
with open(path, 'w') as f:
    f.write('\n'.join(lines))
PYEOF

    if grep -q 'config\.stack_size = 16384;' "$CPP_FILE"; then
        echo "Patch 1 (stack size) applied successfully."
    else
        echo "ERROR: Patch 1 (stack size) application failed — sed did not produce expected output."
        exit 1
    fi
fi

# ── Patch 2: HTTP_DELETE handler registration (BUG-079) ───────────────────────
# Stock ESPHome only registers GET, POST, OPTIONS. DELETE requests are blocked
# at the ESP-IDF httpd layer (plain-text 405) unless we register a handler.
if grep -q 'httpd_register_uri_handler(this->server_, &handler_delete);' "$CPP_FILE"; then
    echo "Patch 2 (HTTP_DELETE handler) already present — skipping."
else
    # Insert the DELETE handler block after the OPTIONS handler registration line.
    # Use a Python script for reliable multi-line insertion.
    python3 - "$CPP_FILE" << 'PYEOF'
import sys

path = sys.argv[1]
with open(path, 'r') as f:
    content = f.read()

anchor = '    httpd_register_uri_handler(this->server_, &handler_options);'
new_block = """

    // PATCH2-BEGIN: BUG-079 HTTP_DELETE registration
    // PATCHED: BUG-079 — Register DELETE so ESP-IDF httpd routes DELETE requests
    // to our handler chain instead of returning plain-text 405.
    // DELETE requests have no body, so they use the same request_handler as GET.
    const httpd_uri_t handler_delete = {
        .uri = "",
        .method = HTTP_DELETE,
        .handler = AsyncWebServer::request_handler,
        .user_ctx = this,
    };
    httpd_register_uri_handler(this->server_, &handler_delete);
    // PATCH2-END: BUG-079 HTTP_DELETE registration"""

if anchor not in content:
    print("ERROR: anchor not found", file=sys.stderr)
    sys.exit(1)

content = content.replace(anchor, anchor + new_block, 1)
with open(path, 'w') as f:
    f.write(content)
print("Patch 2 (HTTP_DELETE handler) applied successfully.")
PYEOF

    if [[ $? -ne 0 ]]; then
        echo "ERROR: Patch 2 (HTTP_DELETE handler) application failed."
        exit 1
    fi
fi

# ── Patch 3: socket cap for boards without PSRAM (BUG-084, #224) ─────────────
if grep -q 'config\.max_open_sockets = 4;' "$CPP_FILE"; then
    echo "Patch 3 (socket cap) already present — skipping."
else
    if ! grep -q '  config.lru_purge_enable = true;' "$CPP_FILE"; then
        echo "ERROR: Cannot find the lru_purge_enable anchor in $CPP_FILE"
        exit 1
    fi
    sed -i '/  config.lru_purge_enable = true;/a\  // PATCH3-BEGIN: BUG-084 socket cap (#224)\n#if !defined(CONFIG_SPIRAM)\n  config.max_open_sockets = 4;  // PATCHED: BUG-084 — a board without PSRAM crashed under 8 connections; 4 held\n#endif\n  // PATCH3-END: BUG-084 socket cap' "$CPP_FILE"
    if grep -q 'config\.max_open_sockets = 4;' "$CPP_FILE"; then
        echo "Patch 3 (socket cap) applied successfully."
    else
        echo "ERROR: Patch 3 (socket cap) application failed."
        exit 1
    fi
fi

# ── Patch 4: an open event stream counts as used (BUG-084, #224; #265) ───────
if grep -q 'stream_lru_refresh, (void \*) (uintptr_t) stream_lru_seq)' "$CPP_FILE"; then
    echo "Patch 4 (event stream LRU) already present — skipping."
else
    python3 - "$CPP_FILE" << 'PYEOF'
import sys

path = sys.argv[1]
with open(path, 'r') as f:
    content = f.read()

include_anchor = '#include <cinttypes>\n'
include = """// PATCH4-BEGIN: <atomic> for Patch 4 (#265 item 4)
#include <atomic>  // PATCHED: #265 — Patch 4 uses std::atomic directly
// PATCH4-END: <atomic> for Patch 4
"""
anchor = 'bool AsyncEventSource::loop() {\n'
before = """// PATCH4-BEGIN: BUG-084 an open event stream counts as used (#224)
// PATCHED: BUG-084 — httpd counts a socket as used only when a request on it ends, and an event stream gets no request
// after its GET, so the LRU purge of a full server closes the stream first and the browser waits its retry of 30 s.
// Every 250 ms the main loop notes each open stream (its socket and its session) and queues ONE work item with
// httpd_queue_work(); in the httpd task the item counts a socket as used only while it still belongs to that session
// (httpd_sess_get_ctx), so a closed or reused socket is never promoted. One item at most is queued: the next only after it
// ran, or 250 ms after the queue refused it. One event source per server: WebServer::events_.
// PATCHED: #265 item 3 — httpd can lose an item that it accepted (its control datagram). An item that has not run
// STREAM_LRU_LOST_MS after it was queued counts as lost: the tick queues it again, with the same streams. Each item carries
// its number, and only the newest one clears the mark, so an item that was only late never clears a newer item's mark.
// When the queue refuses such a retry, the mark of the item still queued is restored (H3, v7.7.3.1): the lists above are
// rewritten only while no accepted item can still read them, and the next retry comes STREAM_LRU_LOST_MS later.
static constexpr int STREAM_LRU_MAX = 8;
static constexpr uint32_t STREAM_LRU_LOST_MS = 1000;
static httpd_handle_t s_stream_lru_hd = nullptr;
static int s_stream_lru_fd[STREAM_LRU_MAX] = {};
static void *s_stream_lru_ctx[STREAM_LRU_MAX] = {};
static int s_stream_lru_n = 0;
static std::atomic<uint32_t> s_stream_lru_pending{0};  // the number of the queued item, 0 for none
static void stream_lru_refresh(void *arg) {
  for (int i = 0; i < s_stream_lru_n; i++) {
    if (httpd_sess_get_ctx(s_stream_lru_hd, s_stream_lru_fd[i]) == s_stream_lru_ctx[i]) {
      httpd_sess_update_lru_counter(s_stream_lru_hd, s_stream_lru_fd[i]);
    }
  }
  uint32_t mine = (uint32_t) (uintptr_t) arg;
  s_stream_lru_pending.compare_exchange_strong(mine, 0);
}
// PATCH4-END: BUG-084 an open event stream counts as used
"""
after = """  // PATCH4-BEGIN: BUG-084 an open event stream counts as used (#224)
  static uint32_t stream_lru_ms = 0;  // PATCHED: BUG-084 — see stream_lru_refresh()
  static uint32_t stream_lru_queued_ms = 0;
  static uint32_t stream_lru_seq = 0;
  if (millis() - stream_lru_ms >= 250) {
    stream_lru_ms = millis();
    const uint32_t queued = s_stream_lru_pending.load();
    int n = 0;
    for (auto *ses : this->sessions_) {
      const int fd = ses->fd_.load();
      if (queued != 0 || fd == 0 || n >= STREAM_LRU_MAX) continue;
      s_stream_lru_hd = ses->hd_;
      s_stream_lru_fd[n] = fd;
      s_stream_lru_ctx[n] = ses;
      n++;
    }
    if (n > 0) s_stream_lru_n = n;
    if (n > 0 || (queued != 0 && millis() - stream_lru_queued_ms >= STREAM_LRU_LOST_MS)) {
      if (++stream_lru_seq == 0) ++stream_lru_seq;
      s_stream_lru_pending.store(stream_lru_seq);
      stream_lru_queued_ms = millis();
      if (httpd_queue_work(s_stream_lru_hd, stream_lru_refresh, (void *) (uintptr_t) stream_lru_seq) != ESP_OK) {
        s_stream_lru_pending.store(queued);
      }
    }
  }
  // PATCH4-END: BUG-084 an open event stream counts as used
"""

if content.count(include_anchor) != 1:
    print("ERROR: anchor '#include <cinttypes>' not found once", file=sys.stderr)
    sys.exit(1)
if content.count(anchor) != 1:
    print("ERROR: anchor 'bool AsyncEventSource::loop() {' not found once", file=sys.stderr)
    sys.exit(1)

content = content.replace(include_anchor, include_anchor + include, 1)
content = content.replace(anchor, before + anchor + after, 1)
with open(path, 'w') as f:
    f.write(content)
print("Patch 4 (event stream LRU) applied successfully.")
PYEOF
fi

# ── Patch 5: 202 Accepted in the status switch (v7.7.2.3) ────────────────────
if grep -q 'status = "202 Accepted";' "$CPP_FILE"; then
    echo "Patch 5 (202 Accepted) already present — skipping."
else
    python3 - "$CPP_FILE" << 'PYEOF'
import sys

path = sys.argv[1]
with open(path, 'r') as f:
    content = f.read()

anchor = """    case 200:
      status = HTTPD_200;
      break;
"""
patch = """    // PATCH5-BEGIN: 202 Accepted (v7.7.2.3)
    case 202:
      status = "202 Accepted";  // PATCHED: v7.7.2.3 — both deletes answer 202; the default below maps it to 500
      break;
    // PATCH5-END: 202 Accepted
"""

if content.count(anchor) != 1:
    print("ERROR: the anchor of 'case 200:' not found once", file=sys.stderr)
    sys.exit(1)

content = content.replace(anchor, anchor + patch, 1)
with open(path, 'w') as f:
    f.write(content)
print("Patch 5 (202 Accepted) applied successfully.")
PYEOF
fi

# ── Patch 6: the status lines that firmware/core sends (v7.7.3.1) ────────────
# Upstream's switch knows only 200, 404 and 409; its default sends 500 for every other code.
if grep -q 'PATCH6-BEGIN' "$CPP_FILE"; then
    echo "Patch 6 (status lines) already present — skipping."
else
    python3 - "$CPP_FILE" << 'PYEOF'
import re, sys

path = sys.argv[1]
with open(path, 'r') as f:
    content = f.read()

anchor = "    // PATCH5-END: 202 Accepted\n"
codes = [(204, '"204 No Content"'), (301, '"301 Moved Permanently"'), (302, '"302 Found"'), (400, 'HTTPD_400'),
         (401, '"401 Unauthorized"'), (403, '"403 Forbidden"'), (405, '"405 Method Not Allowed"'),
         (408, '"408 Request Timeout"'), (414, '"414 URI Too Long"'), (429, '"429 Too Many Requests"'),
         (500, 'HTTPD_500'), (501, '"501 Not Implemented"'), (502, '"502 Bad Gateway"'),
         (503, '"503 Service Unavailable"')]
patch = "    // PATCH6-BEGIN: the status lines that firmware/core sends (v7.7.3.1)\n"
patch += "    // PATCHED: v7.7.3.1 — upstream's switch knows only 200, 404 and 409, and its default sends 500 for any other code\n"
patch += "".join("    case %d:\n      status = %s;\n      break;\n" % c for c in codes)
patch += "    // PATCH6-END: the status lines that firmware/core sends\n"

if content.count(anchor) != 1:
    print("ERROR: the end of Patch 5 not found once", file=sys.stderr)
    sys.exit(1)
have = [c for c, _ in codes if re.search(r"\bcase\s+%d\s*:" % c, content)]
if have:
    print("ERROR: upstream's switch already has case %s: inspect it and change Patch 6" % ", ".join(map(str, have)), file=sys.stderr)
    sys.exit(1)

content = content.replace(anchor, anchor + patch, 1)
with open(path, 'w') as f:
    f.write(content)
print("Patch 6 (status lines) applied successfully.")
PYEOF
fi

# ── Record metadata ───────────────────────────────────────────────────────────
ESPHOME_VERSION=$(esphome version 2>/dev/null || echo "unknown")
cat > "$TARGET_DIR/PATCH_INFO.md" << EOF
# web_server_idf local component override

## What
Six patches to \`web_server_idf.cpp\`: Patches 1 to 3 in \`AsyncWebServer::begin()\`, Patch 4 at
\`AsyncEventSource::loop()\`, Patches 5 and 6 in the status switch of \`AsyncWebServerRequest::init_response_()\`:

**Patch 1 — Stack size (BUG-076):** \`config.stack_size = 16384\` after \`HTTPD_DEFAULT_CONFIG()\` and after upstream's own
\`stack_size\` lines that follow it (ESPHome 2026.4.1 adds 256 there), so 16384 is the value that \`httpd_start()\` gets

**Patch 2 — DELETE handler (BUG-079):** Register an \`HTTP_DELETE\` URI handler so
ESP-IDF httpd routes DELETE requests to the AsyncWebServer handler chain instead
of returning a plain-text 405 "Specified method is invalid for this resource".

**Patch 3 — Socket cap (BUG-084, #224):** \`config.max_open_sockets = 4\` after
\`config.lru_purge_enable = true\`, only when \`CONFIG_SPIRAM\` is not defined (boards without
PSRAM: C3, C6). Boards with PSRAM keep ESP-IDF's default of 7.

**Patch 4 — Event stream LRU (BUG-084, #224; #265):** every 250 ms, \`AsyncEventSource::loop()\` queues one work
item with \`httpd_queue_work()\`, on every board; in the httpd task it calls \`httpd_sess_update_lru_counter()\` for each
open event stream whose socket still belongs to its session (\`httpd_sess_get_ctx()\`). At most one item is queued; an
item that has not run 1 s after it was queued counts as lost and is queued again (#265 item 3). The file includes
\`<atomic>\` directly (#265 item 4).

**Patch 5 — 202 Accepted (v7.7.2.3):** \`case 202\` maps to \`"202 Accepted"\`; without it the switch's default sends 500.

**Patch 6 — Status lines (v7.7.3.1):** the cases 204, 301, 302, 400, 401, 403, 405, 408, 414, 429, 500, 501, 502 and
503, after Patch 5. Upstream's switch knows only 200, 404 and 409, and its default sends 500 for every other code that
\`firmware/core\` sends.

## Why

### Patch 1 — Stack size
ESP-IDF's \`HTTPD_DEFAULT_CONFIG()\` hardcodes \`.stack_size = 4096\`.
ESPHome never overrides it. 4 KB is insufficient for any handler that
performs authentication + HTTP response formatting. Stack overflow crashes
with \`StoreProhibited\` in \`vPortYieldFromInt\`.

\`CONFIG_HTTPD_STACK_SIZE\` in \`sdkconfig_options\` has zero runtime effect.

### Patch 2 — DELETE handler
Stock ESPHome's \`AsyncWebServer::begin()\` registers only GET, POST, and OPTIONS
URI handlers. When a DELETE request arrives, ESP-IDF httpd finds no registered
handler for that method and immediately returns its built-in plain-text 405,
before calling any \`canHandle()\` or \`handleRequest()\` on our handler objects.
Adding an explicit DELETE handler registration routes DELETE requests through the
same \`request_handler\` path as GET (no body to read).

### Patch 3 — Socket cap
BUG-084: a board without PSRAM crashed under 8 concurrent HTTP connections; 4 held.
ESP-IDF's default is 7 open sockets. With LRU purge on, a new connection beyond the
cap closes the least recently used one instead of opening an eighth.

### Patch 4 — Event stream LRU
ESP-IDF counts a socket as used only when a request on it ends. The dashboard's event stream
(\`/events\`) gets no request after its GET, so at the cap of Patch 3 it became the least recently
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
- Issue #265 items 3 and 4 (a lost work item, \`<atomic>\`; v7.7.3.1)
- R14 audit, H3 (a refused retry) and M4 (the status lines; v7.7.3.1)

## Upstream source
- ESPHome version: ${ESPHOME_VERSION}
- Source path: ${ESPHOME_COMPONENT}
- Copied: $(date -Iseconds)

## After ESPHome upgrade
Re-run: \`bash scripts/patch-esphome-httpd-stack.sh\`
EOF

echo ""
echo "Done. Metadata written to $TARGET_DIR/PATCH_INFO.md"
echo ""
echo "IMPORTANT — each board YAML needs this block:"
echo ""
echo "  external_components:"
echo "    - source:"
echo "        type: local"
echo "        path: local_components"
echo "      components: [web_server_idf]"
echo ""
echo "Then: esphome clean <yaml> && esphome compile <yaml>, then timeout 300 esphome upload <yaml> --device=<board IP>"
