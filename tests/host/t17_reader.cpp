// Host test t17_reader (R17, v7.7.3.3, #259): the range that the history reader takes from flash, with its bound, and the boot
// restore when the newest window lies 0, 1, 4 and 5 windows ahead of the clock. Real code: data-model.h, nvs-persistence.h and
// deferred-management.h, whole (t17_reader_cut.py). Stubs: t17_fw_host.h, an NVS in RAM that counts its reads and waits.
#include <sys/wait.h>
#include <unistd.h>
#include "esp_http_server.h"
#include "t17_fw_host.h"

static int fails = 0;
__attribute__((format(printf, 2, 3))) static void check(bool good, const char *fmt, ...) {
  char text[240]; va_list ap; va_start(ap, fmt); vsnprintf(text, sizeof text, fmt, ap); va_end(ap);
  printf("%s %s\n", good ? "ok:  " : "FAIL:", text);
  if (!good) fails++;
}
typedef std::map<uint32_t, float> Series;
static constexpr uint32_t W = 21600, N0 = 83300;   // N0: a window of 2026-12
static const char *const ID = PERSIST_DEVICE_IDS[0];
static int dev() { return find_device_index_(ID); }
static float value_of(uint32_t t) { return (float) (t / 900 % 89) * 0.5f; }

// ── The store: windows of 15-minute points and the meta, put into the flash as the hourly save leaves them ──
static Series g_stored;   // every point of row 0 in flash
static void put_window(uint32_t w, int first = 0, int last = 23) {
  DeviceWindow win;
  win.header.metric_count = PERSIST_METRIC_COUNTS[0]; win.header.layout_mark = dev3_layout_mark_(dev());
  win.header.window_start = w * W; win.header.saved_at_epoch = w * W + W;
  for (int k = 0; k < 2; k++) for (int i = first; i <= last; i++) {
    const uint32_t t = w * W + 900u * i;
    win.data[k][win.header.counts[k]++] = {t, value_of(t)};
    if (k == 0) g_stored[t] = value_of(t);
  }
  host.keys[device3_window_key_(ID, w).s].assign((const char *) &win, sizeof win);
}
static void put_meta(uint32_t oldest, uint32_t newest) {
  DeviceWindowMeta m;
  m.metric_count = PERSIST_METRIC_COUNTS[0]; m.layout_mark = dev3_layout_mark_(dev()); m.oldest_window = oldest; m.newest_window = newest;
  strcpy(m.device_id, ID);
  host.keys[device3_meta_key_(ID).s].assign((const char *) &m, sizeof m);
}
static void empty() { host.keys.clear(); g_stored.clear(); host.fail_key.clear(); for (int k = 0; k < 2; k++) dev_row_buffer_(dev(), k)->clear(); }
static void fill(uint32_t oldest, uint32_t newest) { empty(); for (uint32_t w = oldest; w <= newest; w++) put_window(w); put_meta(oldest, newest); }
static Series export_(uint32_t since, int *sent, bool ram_only = false) {
  Series s; host.zero();
  *sent = dev_stream_history_(dev(), 0, since, ram_only, [](void *c, const HistEntry &e) { Series &s = *(Series *) c; const bool up = s.empty() || e.epoch > s.rbegin()->first; s[e.epoch] = e.value; return up; }, &s);
  return s;
}
static Series want(uint32_t since) {   // what a reader must send: every stored point that the clock allows
  Series s;
  for (auto &p : g_stored) if (p.first >= since && (host.now == 0 || p.first <= host.now + 86400)) s.insert(p);
  return s;
}
// One read: every point, one read of the meta, and exactly the windows from low to top.
static void reads_are(const char *name, uint32_t since, long windows) {
  int sent = 0;
  const Series have = export_(since, &sent), all = want(since);
  check(sent == (int) all.size() && have == all, "%s: %d points sent, %zu wanted", name, sent, all.size());
  check(host.meta_reads == 1 && host.window_reads == windows, "%s: %ld reads of the meta, %ld of windows (%ld wanted)", name, host.meta_reads, host.window_reads, windows);
  check(host.waits == (windows + 1) / 2 && host.waited_ms == 5 * host.waits && host.writes == 0, "%s: 5 ms of waiting at every second read: %ld waits", name, host.waits);
}
static void in_process(void (*body)(uint32_t), uint32_t arg) {   // a boot: fresh RAM, the same flash
  fflush(stdout);
  const pid_t pid = fork();
  if (pid == 0) { fails = 0; body(arg); fflush(stdout); exit(fails != 0); }
  int st = 0; waitpid(pid, &st, 0);
  if (!WIFEXITED(st) || WEXITSTATUS(st) != 0) { fails++; if (!WIFEXITED(st)) printf("FAIL: the boot ended with a signal\n"); }
}
// The boot with the newest window `ahead` windows after the clock's, every window of the range full. The restore is not
// changed: it takes the five newest windows, so RAM lacks the oldest 6 hours of the last day for each window ahead, and every
// recent hour from four full windows ahead. The flash keeps all of it, and the export serves it.
static void boot(uint32_t ahead) {
  char name[40]; snprintf(name, sizeof name, "boot, newest window %u ahead", (unsigned) ahead);
  fill(N0 - 20, N0 + ahead);
  host.now = N0 * W + W - 60;      // the end of window N0: the last day is the windows N0-3 to N0
  const auto before = host.keys;
  host.zero(); restore_all_devices_v3();
  check(host.window_reads == 5 && host.writes == 0 && host.keys == before, "%s: five windows are read and nothing is written", name);
  const HistoryBuffer *b = dev_row_buffer_(dev(), 0);
  int recent = 0; bool right = b->count() == HistoryBuffer::CAP;
  for (int i = 0; i < b->count(); i++) {
    const HistEntry e = b->at_logical(i);
    right = right && e.epoch == (N0 + ahead + 1) * W - 900u * (b->count() - i) && e.value == value_of(e.epoch);
    recent += e.epoch <= host.now;
  }
  const int hours = ahead >= 4 ? 0 : 24 - 6 * (int) ahead;
  check(right, "%s: RAM holds the 96 newest points of flash", name);
  check(recent == 4 * hours, "%s: %d of the last day's 96 points are in RAM (%d wanted)", name, recent, 4 * hours);
  int sent = 0; const Series have = export_(host.now - 86400, &sent);
  int day = 0; for (auto &p : have) day += p.first <= host.now;
  check(sent == (int) have.size() && have == want(host.now - 86400) && day == 96, "%s: the export gives the whole last day from flash: %d points", name, day);
  reads_are(name, 0, 21 + (ahead < 4 ? ahead : 4));
}

int main() {
  g_dev3_lock = xSemaphoreCreateMutex();
  // 1. the range is the meta's, not the clock's
  fill(N0 - 20, N0); host.now = N0 * W + 5 * 3600;
  reads_are("a right clock", 0, 21);
  host.now = 0; reads_are("no valid clock", 0, 21);
  host.now = N0 * W + 1100u * 86400u; reads_are("a clock 1,100 days ahead", 0, 21);
  host.now = N0 * W + 5000u * W; reads_are("a clock 5,000 windows ahead", 0, 21);
  // 2. since_epoch raises the lower end; a window above the newest is not read
  host.now = N0 * W + 5 * 3600;
  reads_are("since inside window -2", (N0 - 2) * W + 4000, 3);
  reads_are("since in the newest window", N0 * W + 900, 1);
  reads_are("since before the oldest window", (N0 - 30) * W, 21);
  reads_are("since after the newest window", (N0 + 1) * W, 0);
  // 3. windows ahead of the clock: four more are read, for the points of a day ahead; those above only hold hidden points
  fill(N0 - 3, N0 + 9); host.now = N0 * W;
  reads_are("nine windows ahead", 0, 8);
  { int sent = 0; const Series s = export_(0, &sent);
    check(!s.empty() && s.rbegin()->first == host.now + 86400, "a point of exactly a day ahead is the last one sent"); }
  host.now = (N0 - 10) * W; reads_are("a clock before the oldest window", 0, 0);
  // 4. the bound: the widest range, all but empty
  empty(); put_window(N0 - 4095, 3, 3); put_window(N0 - 2000); put_window(N0, 0, 5); put_meta(N0 - 4095, N0);
  host.now = N0 * W + 3 * 3600;
  reads_are("a range of 4,096 windows", 0, 4096);
  check(host.waited_ms <= 10300, "a range of 4,096 windows: %ld ms of waits, at most 10,300", host.waited_ms);
  host.now = 0; reads_are("a range of 4,096 windows without a clock", 0, 4096);
  // 5. the ends that stay: an NVS error ends the stream with -1; ram_only and an empty store read no key
  fill(N0 - 5, N0); host.now = N0 * W + 3600; host.fail_key = device3_window_key_(ID, N0 - 2).s;
  int sent = 0; export_(0, &sent);
  check(sent == -1 && host.window_reads == 4, "a failed read of the fourth window ends the stream: %d, %ld reads", sent, host.window_reads);
  host.fail_key.clear(); dev_row_buffer_(dev(), 0)->add(host.now, 7.0f);
  { const Series s = export_(0, &sent, true); check(sent == 1 && host.opens == 0 && s.count(host.now) == 1, "ram_only: RAM's point, no NVS call"); }
  { const Series s = export_(0, &sent);
    check(sent == (int) s.size() && s.size() == want(0).size(), "RAM adds nothing that is older than flash's last point: %d", sent); }
  // 6. random stores against the rule above
  { uint32_t x = 20261222; auto rnd = [&](uint32_t n) { x = x * 1664525u + 1013904223u; return (x >> 8) % n; };
    int bad = 0;
    for (int i = 0; i < 300; i++) {
      const uint32_t oldest = N0 - rnd(400), newest = oldest + rnd(i % 10 == 0 ? 4096 : 60);
      empty(); put_window(oldest, rnd(12)); put_window(newest, 0, rnd(24)); put_meta(oldest, newest);
      for (int n = rnd(20); n > 0; n--) { const uint32_t w = oldest + rnd(newest - oldest + 1); if (w != oldest && w != newest) put_window(w); }
      const uint32_t kind = rnd(4);
      host.now = kind == 0 ? 0 : kind == 1 ? (newest + rnd(9000)) * W + rnd(W) : kind == 2 ? (newest - rnd(8)) * W + rnd(W) : (oldest + rnd(newest - oldest + 1)) * W + rnd(W);
      const uint32_t since = rnd(2) ? 0 : (oldest + rnd(newest - oldest + 3)) * W + rnd(W);
      const uint32_t limit = host.now / W + 4, top = host.now != 0 && limit < newest ? limit : newest, low = since / W > oldest ? since / W : oldest;
      const Series s = export_(since, &sent);
      if (s != want(since) || host.window_reads != (low > top ? 0 : (long) (top - low + 1)) || host.meta_reads != 1) bad++;
    }
    check(bad == 0, "300 random stores, clocks and starts: %d differ", bad); }
#if T17_HAS_READ_TOP
  check(dev3_read_top_(N0, 0) == N0 && dev3_read_top_(N0, N0 * W) == N0 && dev3_read_top_(N0 + 4, N0 * W + W - 1) == N0 + 4 &&
        dev3_read_top_(N0 + 5, N0 * W + W - 1) == N0 + 4 && dev3_read_top_(N0, N0 * W + 1100u * 86400u) == N0, "dev3_read_top_(): the newest window, at most four after the clock's");
#else
  check(false, "dev3_read_top_() is missing");
#endif
  // 7. the boot restore: 0, 1, 4 and 5 windows ahead (from four on, RAM holds none of the last day)
  for (uint32_t ahead : {0u, 1u, 4u, 5u}) in_process(boot, ahead);
  printf(fails ? "T17_READER FAIL (%d)\n" : "T17_READER PASS: every case\n", fails);
  return fails ? 1 : 0;
}
