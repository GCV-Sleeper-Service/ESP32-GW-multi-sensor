// R17 (v7.7.3.3) host test t17_census: GET /api/storage-stats?census=1 counts every key of the history partition once, by
// kind and owner, and only reads. Real code (t17_census_cut.py): data-model.h, nvs-persistence.h, deferred-management.h,
// whole; of web-handler.h the storage-stats handler, the census and key-count routes, the two chunk helpers. Stubs:
// stubs/t17_idf.h (FreeRTOS, an NVS partition in RAM), the request, the login, the headers. An oracle in this file counts
// the same keys by its own rules; the JSON is compared whole. The status lines on the wire are t16_http's.
#include <map>
#include <sys/socket.h>   // shutdown() of finalize_chunked_response_()
#include "t17_idf.h"
struct AsyncWebParameter { std::string v; const std::string &value() const { return v; } };
struct AsyncWebServerResponse { int code; std::string body; };
struct AsyncWebServerRequest {
  httpd_req_t raw;
  std::map<std::string, std::string> params;
  AsyncWebParameter param;
  std::unique_ptr<AsyncWebServerResponse> resp;
  int status = 0, retry = 0, tasks_at_send = -1, state_at_send = -1;
  bool census_read = false;
  std::string message;
  bool hasParam(const char *name) const { return params.count(name) != 0; }
  bool hasParam(const std::string &name) const { return params.count(name) != 0; }
  AsyncWebParameter *getParam(const std::string &name) { census_read = census_read || name == "census"; param.v = params[name]; return &param; }
  operator httpd_req_t *() { return &raw; }
  AsyncWebServerResponse *beginResponse(int code, const char *, const std::string &body) { resp.reset(new AsyncWebServerResponse{code, body}); return resp.get(); }
  void send(AsyncWebServerResponse *r);
};
#define time t17_time
#include "t17_cs_data-model.inc"
#include "t17_cs_nvs-persistence.inc"
#include "t17_cs_deferred-management.inc"
#undef time
void AsyncWebServerRequest::send(AsyncWebServerResponse *r) { status = r->code; tasks_at_send = (int) g_tasks.size(); state_at_send = dev3_census_get_().state; }
static bool g_login = true;
struct Handler {
  bool authenticate_management_(AsyncWebServerRequest *r) const { if (!g_login) r->status = 401; return g_login; }
  void add_common_headers_(AsyncWebServerResponse *) const {}
  void send_json_error_(AsyncWebServerRequest *r, int code, const char *message, int retry = 0) const { r->status = code; r->message = message; r->retry = retry; }
#define time t17_time
#include "t17_cs_handler.inc"
#undef time
};
static const Handler g_handler;
static constexpr uint32_t N = 1800000000u;   // a valid clock
static const std::string HN = HISTORY_NAMESPACE;
typedef std::vector<std::string> Strings;

// ── The store ──
static void put(const std::string &ns, const std::string &key, const std::string &blob = "x") { g_flash.push_back({ns, key, blob}); }
static std::string hex8(uint32_t h) { char s[9]; std::snprintf(s, sizeof s, "%08x", (unsigned) h); return s; }
static std::string slot(int i) { char s[5]; std::snprintf(s, sizeof s, "_%03x", (unsigned) i); return s; }
template <typename Meta> static std::string meta_of(const std::string &id, int change = 0) {   // 0 whole, 1 magic, 2 version, 3 short, 4 long
  Meta m; std::strncpy(m.device_id, id.c_str(), sizeof(m.device_id) - 1);
  if (change == 1) m.magic ^= 1;
  if (change == 2) m.version++;
  std::string b((const char *) &m, sizeof m);
  if (change == 3) b.pop_back();
  if (change == 4) b += 'x';
  return b;
}
static void put_v3(const std::string &id, int windows, bool meta = true) {
  for (int i = 0; i < windows; i++) put(HN, "d3_" + hex8(device_id_hash_(id.c_str())) + slot(i + 0xff0));
  if (meta) put(HN, "m3_" + hex8(device_id_hash_(id.c_str())), meta_of<DeviceWindowMeta>(id));
}
static void put_ring(const std::string &id, int slots, bool meta = true) {
  for (int i = 0; i < slots; i++) put(HN, "ds_" + hex8(device_id_hash_(id.c_str())) + slot(i));
  if (meta) put(HN, "dm_" + hex8(device_id_hash_(id.c_str())), meta_of<DeviceHistoryMeta>(id));
}

// ── The oracle: its own reading of a key, its own owner rule, its own JSON ──
struct Row { std::string hash; uint32_t d3 = 0, m3 = 0, ds = 0, dm = 0; };
struct Count { uint32_t old_meta = 0, old_seg = 0, mig = 0, other = 0, other_ns = 0, over = 0; std::vector<Row> devices, foreign; uint32_t total = 0; };
static bool all_in(const std::string &s, const char *set) { return !s.empty() && s.find_first_not_of(set) == std::string::npos; }
static Count oracle() {
  Count c;
  for (const char *id : PERSIST_DEVICE_IDS) c.devices.push_back({hex8(device_id_hash_(id))});
  for (const FakeEntry &e : g_flash) {
    const std::string &k = e.key;
    c.total++;
    if (e.ns != HN) { c.other_ns++; continue; }
    if (k == "hist_meta") { c.old_meta++; continue; }
    if (k == "m3_mig") { c.mig++; continue; }
    if (k.size() == 7 && k.substr(0, 4) == "seg_" && all_in(k.substr(4), "0123456789")) { c.old_seg++; continue; }
    const std::string kind = k.substr(0, 3), hash = k.size() >= 11 ? k.substr(3, 8) : "";
    const bool hexed = all_in(hash, "0123456789abcdef");
    const bool meta = hexed && k.size() == 11 && (kind == "m3_" || kind == "dm_");
    const bool blob = hexed && k.size() == 15 && k[11] == '_' && all_in(k.substr(12), "0123456789abcdef") && (kind == "d3_" || kind == "ds_");
    if (!meta && !blob) { c.other++; continue; }
    Row *row = nullptr;
    for (Row &r : c.devices) if (r.hash == hash) row = &r;
    for (Row &r : c.foreign) if (r.hash == hash) row = &r;
    if (row == nullptr && c.foreign.size() < 4) { c.foreign.push_back({hash}); row = &c.foreign.back(); }
    if (row == nullptr) { c.over++; continue; }
    (kind == "d3_" ? row->d3 : kind == "ds_" ? row->ds : kind == "m3_" ? row->m3 : row->dm)++;
  }
  return c;
}
template <typename Meta> static std::string owner(const std::string &key, const std::string &hash, uint32_t magic, uint16_t version) {
  for (const FakeEntry &e : g_flash) if (e.ns == HN && e.key == key) {
    Meta m;
    if (e.blob.size() != sizeof m) return "refused";
    std::memcpy((void *) &m, e.blob.data(), sizeof m);
    if (m.magic != magic || m.version != version) return "refused";
    return hex8(device_id_hash_(std::string(m.device_id, strnlen(m.device_id, 32)).c_str())) == hash ? "own" : "refused";
  }
  return "none";
}
static std::string text(const char *format, ...) {
  char s[1024]; va_list ap; va_start(ap, format); std::vsnprintf(s, sizeof s, format, ap); va_end(ap); return s;
}
static std::string json_head(const char *state, const Count &c, uint32_t total, uint32_t finished, uint32_t stack) {
  return text("\"census\":{\"state\":\"%s\",\"total\":%u,\"old_meta\":%u,\"old_seg\":%u,\"m3_mig\":%u,", state, (unsigned) total, (unsigned) c.old_meta, (unsigned) c.old_seg, (unsigned) c.mig) +
         text("\"other\":%u,\"other_ns\":%u,\"foreign_over\":%u,\"finished\":%u,\"stack_free\":%u,\"devices\":[", (unsigned) c.other, (unsigned) c.other_ns, (unsigned) c.over, (unsigned) finished, (unsigned) stack);
}
static std::string json_row(bool first, const std::string &name, const Row &r, const std::string &v3, const std::string &ring) {
  return text("%s{%s,\"d3\":%u,\"m3\":%u,\"ds\":%u,\"dm\":%u,\"v3\":\"%s\",\"ring\":\"%s\"}", first ? "" : ",", name.c_str(), (unsigned) r.d3, (unsigned) r.m3, (unsigned) r.ds, (unsigned) r.dm, v3.c_str(), ring.c_str());
}
static std::string v3_of(const Row &r) { return owner<DeviceWindowMeta>("m3_" + r.hash, r.hash, DEV3_MAGIC, DEV3_VERSION); }
static std::string ring_of(const Row &r) { return owner<DeviceHistoryMeta>("dm_" + r.hash, r.hash, DEV_HIST_MAGIC, DEV_HIST_VERSION); }
static std::string json_done(const Count &c, uint32_t finished) {
  std::string s = json_head("done", c, c.total, finished, 4096);
  for (size_t i = 0; i < c.devices.size(); i++) s += json_row(i == 0, text("\"id\":\"%s\"", PERSIST_DEVICE_IDS[i]), c.devices[i], v3_of(c.devices[i]), ring_of(c.devices[i]));
  s += "],\"foreign\":[";
  for (size_t i = 0; i < c.foreign.size(); i++) s += json_row(i == 0, "\"hash\":\"" + c.foreign[i].hash + "\"", c.foreign[i], v3_of(c.foreign[i]), ring_of(c.foreign[i]));
  return s + "]}";
}
static std::string json_empty(const char *state, uint32_t finished, uint32_t stack) { return json_head(state, Count(), 0, finished, stack) + "],\"foreign\":[]}"; }

// ── The routes ──
static void ask(AsyncWebServerRequest &r, const Strings &names, const char *value = "1") {
  for (const std::string &n : names) r.params[n] = value;
  g_handler.handle_storage_stats_(&r);
}
static std::string census_json() {   // the census object of the public JSON, with its place between keys and devices proved
  AsyncWebServerRequest r; ask(r, {});
  const std::string w = r.raw.wire;
  const size_t a = w.find("},\"census\":{"), b = w.find(",\"devices\":[{\"id\":\"office\",\"meta_key\":");
  if (w.rfind("HTTP/1.1 200 OK", 0) != 0 || a == std::string::npos || b == std::string::npos || b < a || w.find("\"keys\":{") > a) return "no census in: " + w.substr(0, 60);
  return w.substr(a + 2, b - a - 2);
}
static bool started() {   // one accepted request; the task waits
  AsyncWebServerRequest r; ask(r, {"census"});
  if (r.status == 202 && g_tasks.size() == 1) return true;
  CHECK(false, "the request is accepted and starts one task: status %d, %u tasks", r.status, (unsigned) g_tasks.size());
  g_tasks.clear(); g_lock_held = false;
  return false;
}
static bool is(const std::string &want, const char *what) {
  const std::string got = census_json();
  CHECK(got == want, "%s", what);
  if (got != want) std::printf("      want %s\n      got  %s\n", want.substr(0, 900).c_str(), got.substr(0, 900).c_str());
  return got == want;
}
static void count_all(const char *what) {   // one census: the oracle's JSON, the total rule, read only, the lock, the pauses
  const std::vector<FakeEntry> before = g_flash;
  g_writes = g_rw_opens = g_unlocked_reads = g_delays = g_blob_reads = 0;
  if (!started()) return;
  run_tasks();
  const int writes = g_writes + g_rw_opens, unlocked = g_unlocked_reads, delays = g_delays, blobs = g_blob_reads;
  const Count c = oracle();
  is(json_done(c, g_now), what);
  CHECK(dev3_census_get_().total == before.size() && c.total == before.size(), "%s: total = the %u keys of the store", what, (unsigned) before.size());
  CHECK(g_flash == before && writes == 0 && dev3_census_get_().state == DEV3_CNT_DONE, "%s: done, and the store is byte-identical, no write, no handle that could", what);
  CHECK(unlocked == 0 && !g_lock_held && g_open_handles == 0 && g_iterators == 0, "%s: every read under the v3 lock; lock, handle and iterator given back", what);
  CHECK(2 * delays + 4 >= (int) before.size() + blobs && (blobs >= 2 * (int) (c.devices.size() + c.foreign.size()) || c.other_ns == before.size()), "%s: %d pauses for %u keys and %d metas", what, delays, (unsigned) before.size(), blobs);
}
static const char *const D0 = "office", *const D1 = "first_floor", *const D2 = "outside";
static const std::string D3 = "a_device_id_of_thirty_two_chars_";

int main() {
  g_dev3_lock = xSemaphoreCreateMutex(); g_now = N;
  int bad = 0, cases = 0, all = 0;
  auto end_case = [&](const char *name) { cases++; if (fails) bad++; std::printf("CASE %s: %s\n", name, fails ? "FAILED" : "passed"); all += fails; fails = 0; };

  is(json_empty("none", 0, 0), "after a boot: state none, no count");
  AsyncWebServerRequest first; ask(first, {"census"}, "a value nobody reads");
  CHECK(first.status == 202 && first.resp != nullptr && first.resp->body == "{\"ok\":true,\"state\":\"scheduled\"}", "202 with its body: %d", first.status);
  CHECK(first.tasks_at_send == 0 && first.state_at_send == DEV3_CNT_SCHEDULED && !first.census_read, "scheduled before the 202, the task after it; the value is not read");
  CHECK(g_tasks.size() == 1 && g_tasks[0].name == "hist_census" && g_tasks[0].stack == 8192, "one task hist_census with 8192 B");
  is(json_empty("scheduled", 0, 0), "scheduled: no count");
  run_tasks();
  is(json_done(oracle(), N), "an empty partition: done with 0");
  end_case("1 none, scheduled, 202, empty partition");

  put_v3(D0, 3); put_ring(D1, 5); put_v3(D2, 2); put_ring(D2, 4);
  count_all("v3 only, ring only, both, none");
  end_case("2 a manifest device with v3 only, ring only, both, none");

  g_flash.clear();
  put_v3(D3, 1); put_ring(D0, 2, false); put_v3(D1, 2, false);
  for (int i = 0; i < 4; i++) {   // four metas that are not whole, one of another device, one whose name never ends
    const std::string id = "gone_" + std::to_string(i), h = hex8(device_id_hash_(id.c_str()));
    put(HN, "m3_" + h, meta_of<DeviceWindowMeta>(id, i + 1)); put(HN, "dm_" + h, meta_of<DeviceHistoryMeta>(id, i + 1));
  }
  put(HN, "m3_" + hex8(device_id_hash_(D2)), meta_of<DeviceWindowMeta>("office"));
  { std::string b = meta_of<DeviceHistoryMeta>(D2); std::memset(&b[offsetof(DeviceHistoryMeta, device_id)], 'z', b.size() - offsetof(DeviceHistoryMeta, device_id)); put(HN, "dm_" + hex8(device_id_hash_(D2)), b); }
  count_all("refused metas: magic, version, short, long, another device, a name without an end; keys without a meta");
  end_case("3 a refused meta");

  for (int n : {0, 4, 5, 9}) {
    g_flash.clear();
    put_v3(D0, 1);
    for (int i = 0; i < n; i++) { const std::string id = "\"x\\evil_" + std::to_string(i); if (i % 3 != 1) put_v3(id, i + 1); if (i % 3 != 0) put_ring(id, 2); }
    if (n > 1) put(HN, "m3_" + hex8(0x0000002au), meta_of<DeviceWindowMeta>("not the hash"));
    count_all(text("%d foreign hashes and %d more", n, n > 1).c_str());
    CHECK(dev3_census_get_().foreign == std::min(n + (n > 1), 4) && census_json().find("evil") == std::string::npos, "rows in use %u; no name from flash in the JSON", (unsigned) dev3_census_get_().foreign);
  }
  end_case("4 foreign hashes 0, 4, 5 and more");

  g_flash.clear();
  for (const char *k : {"hist_meta", "seg_000", "seg_039", "seg_999", "m3_mig"}) put(HN, k);
  count_all("the old engine's keys");
  for (const char *k : {"seg_01", "seg_0001", "seg_0a1", "seg_", "hist_meta2", "hist_met", "m3_mi", "m3_migr", "d3", "x", "d3_00000000", "dm_00000000_000", "m3_00000000_", "d3_0000000g_000",
                        "ds_0000000A_000", "d3_00000001_00A", "ds_00000001-000", "d3_00000001_0000", "D3_00000001_000", "d4_00000001_000"}) put(HN, std::string(k).substr(0, 15));
  put(HN, "dm_" + hex8(device_id_hash_(D0)) + "_000"); put(HN, "d3_" + hex8(device_id_hash_(D0)));
  count_all("keys that are nearly one of the known kinds: other");
  end_case("5 the old engine's keys, near misses");

  g_flash.clear();
  for (const char *k : {"hist_meta", "m3_mig", "seg_001"}) put("history", k);
  put("other", "d3_" + hex8(device_id_hash_(D0)) + "_000"); put("other", "m3_" + hex8(device_id_hash_(D0)), meta_of<DeviceWindowMeta>(D0));
  count_all("only other namespaces: done, the history namespace is not there");
  put(HN, "hist_meta"); put_v3(D0, 1);
  count_all("other namespaces and ours");
  end_case("6 other namespaces");

  { uint32_t x = 12345; auto rnd = [&](uint32_t n) { x = x * 1103515245u + 12345u; return (x >> 16) % n; };
    const char *const kinds[] = {"d3_", "ds_", "dm_", "m3_", "dx_", "seg_", "D3_", "xx_"};
    for (int store = 0; store < 60; store++) {
      g_flash.clear(); std::map<std::string, bool> used;
      const int keys = rnd(120), hashes = 1 + rnd(12);
      for (int i = 0; i < keys; i++) {
        const uint32_t h = rnd(hashes);
        const std::string hash = hex8(h < 4 ? device_id_hash_(PERSIST_DEVICE_IDS[h]) : 0x1000u * h), id = h < 4 ? PERSIST_DEVICE_IDS[h] : "g";
        std::string k = std::string(kinds[rnd(8)]) + hash, blob = "x";
        if (rnd(10) < 7) k += slot(rnd(24));
        if (rnd(12) == 0) k = text("seg_%03u", (unsigned) rnd(40));
        if (rnd(40) == 0) k = rnd(2) ? "hist_meta" : "m3_mig";
        if (rnd(25) == 0) k = k.substr(0, 1 + rnd((uint32_t) k.size()));
        if (k.compare(0, 3, "m3_") == 0) blob = meta_of<DeviceWindowMeta>(id, rnd(6)); else if (k.compare(0, 3, "dm_") == 0) blob = meta_of<DeviceHistoryMeta>(id, rnd(6));
        const std::string ns = rnd(9) == 0 ? "phy" : HN;
        k = k.substr(0, 15);
        if (!used[ns + "/" + k]) { used[ns + "/" + k] = true; put(ns, k, blob); }
      }
      const int before = fails;
      count_all(text("random store %d", store).c_str());
      if (fails > before + 12) break;
    } }
  end_case("7 the total rule, random stores against the oracle");

  g_flash.clear(); put_v3(D0, 4); put_ring("gone", 3);
  { int seen = 0, wrong = 0; std::string json;
    g_during = [&] { if (json.empty()) json = census_json(); seen++; if (dev3_census_get_().state != DEV3_CNT_RUNNING || !g_lock_held) wrong++; };
    if (started()) run_tasks();
    g_during = nullptr;
    CHECK(seen >= 9 && wrong == 0, "state running and the v3 lock held at each of %d keys (%d not)", seen, wrong);
    CHECK(json == json_empty("running", 0, 0), "a run shows no count: %s", json.substr(0, 120).c_str());
    is(json_done(oracle(), N), "after the run: done"); }
  end_case("8 running shows no partial count");

  { auto failed = [&](const char *what, uint32_t finished, uint32_t stack) { is(json_empty("failed", finished, stack), what); CHECK(!g_lock_held && g_iterators == 0 && g_open_handles == 0, "%s: lock, iterator and handle given back", what); };
    const Count c = oracle(); is(json_done(c, N), "before: a finished census");
    g_started = false; if (started()) run_tasks();
    failed("a partition that does not start: failed, not done with 0", N, 4096); g_started = true;
    g_fail_next_at = g_nexts + 3; if (started()) run_tasks();
    failed("a read error after some keys: failed, no partial count", N, 4096); g_fail_next_at = -1;
    g_fail_info_at = g_infos + 2; if (started()) run_tasks();
    failed("a key that cannot be read: failed", N, 4096); g_fail_info_at = -1;
    if (started()) { g_dev3_lock = nullptr; g_blob_reads = 0; run_tasks(); g_dev3_lock = xSemaphoreCreateMutex(); }
    failed("no lock: failed", N, 4096); CHECK(g_blob_reads == 0, "and nothing was read");
    g_task_ok = false; { AsyncWebServerRequest r; ask(r, {"census"}); CHECK(r.status == 202, "the answer goes out before the task: %d", r.status); }
    failed("the task is not created: failed", N, 0); g_task_ok = true;
    g_now = 0; if (started()) run_tasks();
    is(json_done(c, 0), "the next request counts again; without a valid clock finished is 0"); g_now = N; }
  end_case("9 failures, a partition that does not start");

  { Count c; const uint32_t M = 4294967295u;
    if (started()) run_tasks();
    Dev3Census big = {}; big.total = big.old_meta = big.old_seg = big.m3_mig = big.other = big.other_ns = big.foreign_over = big.finished_epoch = big.stack_free = M; big.foreign = 4;
    CHECK(DEV3_CENSUS_FOREIGN == 4 && sizeof(g_dev3_census_rows) / sizeof(Dev3CensusRow) == 8, "4 rows for the devices, then 4 foreign ones");
    std::string want = "\"devices\":[";
    for (int i = 0; i < 8; i++) {
      Dev3CensusRow &r = g_dev3_census_rows[i]; r.d3 = r.m3 = r.ds = r.dm = M; r.v3 = r.ring = 2;
      if (i >= 4) r.hash = 0xfffffff0u + i;
      if (i == 4) want += "],\"foreign\":[";
      want += json_row(i % 4 == 0, i < 4 ? text("\"id\":\"%s\"", PERSIST_DEVICE_IDS[i]) : "\"hash\":\"" + hex8(0xfffffff0u + i) + "\"", {"", M, M, M, M}, "refused", "refused");
    }
    big.state = dev3_census_get_().state; dev3_census_put_(big);
    c.old_meta = c.old_seg = c.mig = c.other = c.other_ns = c.over = M;
    std::string head = json_head("done", c, M, M, M); head.resize(head.size() - std::strlen("\"devices\":["));
    is(head + want + "]}", "every counter 4294967295, an id of 32 characters, the longest words: no piece is cut");
    CHECK(D3.size() == 32 && json_row(false, "\"id\":\"" + D3 + "\"", {"", M, M, M, M}, "refused", "refused").size() == 138, "the longest piece of the page is 138"); }
  end_case("10 the JSON pieces at their largest length");

  { AsyncWebServerRequest a, b, c, d, e, f, g;
    ask(a, {"census"}); ask(b, {"census"});
    CHECK(a.status == 202 && b.status == 409 && b.message == "Count in progress" && b.retry == 0, "a second census: 409 '%s', Retry-After %d", b.message.c_str(), b.retry);
    ask(c, {"keys"}, "office");
    CHECK(c.status == 409 && c.message == "Count in progress" && g_tasks.size() == 1, "a key count during a census: 409 '%s', no second task", c.message.c_str());
    int running = 0; g_during = [&] { if (running++ == 0) { AsyncWebServerRequest r; ask(r, {"census"}); CHECK(r.status == 409 && r.message == "Count in progress", "while the census holds the lock: 409 '%s'", r.message.c_str()); } };
    run_tasks(); g_during = nullptr;
    CHECK(running > 0, "the census ran");
    ask(d, {"keys", "census"}, "office");
    CHECK(d.status == 202 && g_tasks.size() == 1 && g_tasks[0].name == "hist_keys" && dev3_census_get_().state == DEV3_CNT_DONE, "keys and census both given: keys wins");
    ask(e, {"census"});
    CHECK(e.status == 409 && e.message == "Count in progress" && e.retry == 0, "a census during a key count: 409 '%s'", e.message.c_str());
    run_tasks();
    g_lock_held = true; ask(f, {"census"}); g_lock_held = false;
    CHECK(f.status == 409 && f.message == "History store busy" && f.retry == 30 && g_tasks.empty() && dev3_census_get_().state == DEV3_CNT_DONE, "the v3 lock is held: 409 '%s', Retry-After %d, nothing scheduled, the last census stays", f.message.c_str(), f.retry);
    const uint8_t keys_state = dev3_keys_get_().state;   // row 22: a reserved import or delete keeps every count out
    AsyncWebServerRequest i, k, m;
    g_dev3_import_reserved = true; ask(i, {"census"}); ask(k, {"keys"}, "office"); g_dev3_import_reserved = false;
    CHECK(i.status == 409 && i.message == "History store busy" && i.retry == 30 && k.status == 409 && k.message == "History store busy" && g_tasks.empty() &&
          dev3_census_get_().state == DEV3_CNT_DONE && dev3_keys_get_().state == keys_state, "an import is reserved: the census and the key count answer 409 '%s', '%s', nothing scheduled, no state changes", i.message.c_str(), k.message.c_str());
    g_dev3_delete_reserved = true; ask(m, {"census"}); g_dev3_delete_reserved = false;
    CHECK(m.status == 409 && m.message == "History store busy" && g_tasks.empty() && dev3_census_get_().state == DEV3_CNT_DONE, "a delete is reserved: the census answers 409 '%s', nothing scheduled", m.message.c_str());
    ask(g, {"census"}); CHECK(g.status == 202 && !g_lock_held, "then a census is taken again: %d", g.status);
    run_tasks(); }
  end_case("11 the admission and its two 409 texts");

  { if (started()) run_tasks();
    is(json_done(oracle(), N), "with the login: a census");
    g_login = false; AsyncWebServerRequest r; ask(r, {"census"}); g_login = true;
    CHECK(r.status == 401 && r.resp == nullptr && g_tasks.empty() && dev3_census_get_().state == DEV3_CNT_DONE, "without the login: 401, no task, no state");
    CHECK(sizeof(Dev3Census) + sizeof(g_dev3_census_rows) <= 232, "at most 232 B of static RAM with 4 devices: %u", (unsigned) (sizeof(Dev3Census) + sizeof(g_dev3_census_rows))); }
  end_case("12 the login");

  std::printf("%d of %d cases failed\n", bad, cases);
  std::printf(all ? "T17_CENSUS FAIL (%d)\n" : "T17_CENSUS PASS: every case\n", all);
  return all ? 1 : 0;
}
