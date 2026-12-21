// R16 (v7.7.3.2) host test t16_import_guard (supplied test; do not change it). #221: the import refuses a point
// more than 900 s ahead of the board's clock and counts it `invalid`; with no valid clock it takes no point.
// DEV3_FUTURE_SECONDS and dev3_epoch_valid_() do not change (the hourly writer, the reader, the migration keep a day).
// Real code (t16_import_guard_cut.py): the model types of data-model.h; from nvs-persistence.h the epoch tests, the row put,
// the import's status, cache and work types, the horizon, DEV3_IMPORT_FUTURE_SECONDS, dev3_import_epoch_ok_() and
// dev3_import_batch_(). Stubs: the meta fetch, the window seek and the flush (the store is not under test here).
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cmath>
typedef uint32_t nvs_handle_t;
#include "t16_ig_types.inc"
static int g_flushes = 0, g_seeks = 0;
static void dev3_cache_init_(Dev3Cache *cache, int) { *cache = Dev3Cache(); cache->metric_count = 2; }
static bool dev3_meta_fetch_(Dev3Work &, int, Dev3Cache &cache) { cache.meta_fetched = true; cache.has_meta = false; return true; }
static bool dev3_cache_seek_(Dev3Work &, int, Dev3Cache &cache, uint32_t window) {
  g_seeks++;
  if (!cache.loaded || cache.window != window) { cache.win = DeviceWindow(); cache.window = window; cache.loaded = true; }
  return true;
}
static bool dev3_cache_flush_(Dev3Work &, int, Dev3Cache &cache) { g_flushes++; cache.dirty = false; return true; }
#include "t16_ig_batch.inc"
static int fails = 0;
#define CHECK(c, msg) do { if (!(c)) { std::printf("FAIL: %s\n", msg); fails++; } else std::printf("ok:   %s\n", msg); } while (0)
static constexpr uint32_t N = 1800000000u;   // a valid clock: 2027-01-15 08:00:00 UTC
static Dev3ImportStatus run(uint32_t now, const uint32_t *epochs, int n) {
  HistEntry pts[DEV3_IMPORT_BATCH];
  for (int i = 0; i < n; i++) { pts[i].epoch = epochs[i]; pts[i].value = 20.0f + i; }
  Dev3Work work; work.now = now; Dev3Cache cache; Dev3ImportStatus st;
  const bool ok = dev3_import_batch_(work, 0, cache, 0, pts, n, &st);
  if (!ok) std::printf("FAIL: the batch failed\n"), fails++;
  return st;
}
static uint32_t total(const Dev3ImportStatus &s) { return s.written + s.kept + s.invalid + s.span + s.full + s.room; }
int main() {
  // 1. the boundary with a valid clock: 900 s ahead is taken, 901 s is invalid
  { const uint32_t e[] = {N + 900}; Dev3ImportStatus s = run(N, e, 1);
    CHECK(s.written == 1 && s.invalid == 0, "a point 900 s ahead of the clock is written"); }
  { const uint32_t e[] = {N + 901}; Dev3ImportStatus s = run(N, e, 1);
    CHECK(s.invalid == 1 && s.written == 0, "a point 901 s ahead of the clock is invalid"); }
  // 2. what v7.7.3.1 took and the guard refuses: a day ahead, three windows ahead
  { const uint32_t e[] = {N + 86400, N + 3 * 21600 + 900, N + 86401}; Dev3ImportStatus s = run(N, e, 3);
    CHECK(s.invalid == 3 && total(s) == 3, "points 1 day, 3 windows and 1 day + 1 s ahead are invalid"); }
  // 3. the past and the clock itself are written; before 2024 stays invalid
  { const uint32_t e[] = {N - 10 * 86400, N - 900, N, 1700000000u}; Dev3ImportStatus s = run(N, e, 4);
    CHECK(s.written == 3 && s.invalid == 1 && total(s) == 4, "past points and the clock's own second are written, 2023 is invalid"); }
  // 4. a refused point stops no other point, and each point is counted once
  { const uint32_t e[] = {N + 901, N - 1800, N + 5000, N - 900}; Dev3ImportStatus s = run(N, e, 4);
    CHECK(s.written == 2 && s.invalid == 2 && total(s) == 4, "a batch with points ahead writes the others"); }
  // 5. no valid clock: the import takes no point. The begin already refuses (409 Clock not set); a batch that reads
  //    an unset clock counts every point invalid
  { const uint32_t e[] = {N, N - 86400, 1704067200u}; Dev3ImportStatus s = run(0, e, 3);
    CHECK(s.invalid == 3 && s.written == 0, "with no valid clock every point is invalid");
    s = run(HISTORY_VALID_EPOCH_MIN - 1, e, 3);
    CHECK(s.invalid == 3 && s.written == 0, "a clock before 2024 is not valid: every point is invalid"); }
  // 6. the function itself
  CHECK(dev3_import_epoch_ok_(N + 900, N) && !dev3_import_epoch_ok_(N + 901, N) && dev3_import_epoch_ok_(N, N) &&
        dev3_import_epoch_ok_(N - 30 * 86400, N), "dev3_import_epoch_ok_: 900 s ahead yes, 901 s no, the past yes");
  CHECK(!dev3_import_epoch_ok_(1703980800u, N) && !dev3_import_epoch_ok_(N, 0) && !dev3_import_epoch_ok_(N, 1000),
        "dev3_import_epoch_ok_: before 2024 no, with no valid clock no");
  // 7. what does not change: the hourly writer's, the reader's and the migration's bound stays a day
  CHECK(DEV3_FUTURE_SECONDS == 86400u && DEV3_IMPORT_FUTURE_SECONDS == 900u, "DEV3_FUTURE_SECONDS 86400, DEV3_IMPORT_FUTURE_SECONDS 900");
  CHECK(dev3_epoch_valid_(N + 86400, N) && !dev3_epoch_valid_(N + 86401, N) && dev3_epoch_valid_(N, 0),
        "dev3_epoch_valid_ unchanged: a day ahead, and a clock that is not valid refuses nothing");
  CHECK(dev3_import_horizon_(N) == N / DEV3_WINDOW_SECONDS + 4 + 64 - 4095, "the import horizon unchanged");
  // 8. the ends of the valid clock: no sum may wrap. A clock 100 s below 2^32 - 1 takes its own second, the past and
  //    the last epoch (100 s ahead); the first valid clock takes its own second and refuses a point 901 s ahead
  { const uint32_t T = 0xFFFFFFFFu - 100; const uint32_t e[] = {T, T - 900, 0xFFFFFFFFu}; Dev3ImportStatus s = run(T, e, 3);
    CHECK(s.written == 3 && s.invalid == 0 && total(s) == 3, "a clock 100 s below 2^32 - 1: its second, 900 s back and 2^32 - 1 are written");
    CHECK(dev3_import_epoch_ok_(T, T) && dev3_import_epoch_ok_(T - 900, T) && dev3_import_epoch_ok_(0xFFFFFFFFu, T),
          "dev3_import_epoch_ok_ near 2^32 - 1: no wrap"); }
  { const uint32_t M = HISTORY_VALID_EPOCH_MIN; const uint32_t e[] = {1704067200u, M + 901}; Dev3ImportStatus s = run(M, e, 2);
    CHECK(s.written == 1 && s.invalid == 1 && total(s) == 2, "the first valid clock: 1704067200 is written, 901 s ahead is invalid"); }
  std::printf(fails ? "T16_IMPORT_GUARD FAIL (%d)\n" : "T16_IMPORT_GUARD PASS: every case\n", fails);
  return fails ? 1 : 0;
}
