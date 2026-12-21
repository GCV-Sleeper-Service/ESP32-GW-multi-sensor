// R16 (v7.7.3.2) host test t16_ble_guard (supplied test; do not change it). #277: a BLE sample reaches add_sample() only
// inside the range test that the lambda already has: temperature !isnan(x) && x > -50 && x < 80, humidity !isnan(x) &&
// x >= 0 && x <= 100 (v7.5.3.7's bounds). mark_seen() stays outside the test. Both generator paths of
// scripts/render_sensor_config.py: (a) the committed C3 YAML, (b) generate_board_yaml(). Real code (t16_ble_guard_cut.py):
// the model types of data-model.h and the two lambdas of each path. Stubs: id(), the SNTP time, the text sensors.
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <string>
using std::isnan;
static const char *const TAG = "t16_ble";
#define ESP_LOGI(...) do { } while (0)
#define ESP_LOGW(...) do { } while (0)
static constexpr int HISTORY_POINTS_PER_SERIES = 96;
#include "t16_ble_types.inc"
static HistoryBuffer hb_t, hb_h;
static const MetricDef defs[4] = {{"temp_c", "Temperature", "C", 0, true}, {"humidity_pct", "Humidity", "%", 0, true},
                                  {"battery", "Battery", "%", 0, false}, {"rssi", "RSSI", "dBm", 0, false}};
static SensorEntity devices[1];
static void reset() {
  hb_t = HistoryBuffer(); hb_h = HistoryBuffer();
  devices[0] = SensorEntity{.id = "office", .name = "Office", .category_id = 0, .adapter = "thermopro_ble", .metric_defs = defs,
    .metric_states = {{NAN, 0, 0, false, 0, &hb_t}, {NAN, 0, 0, false, 0, &hb_h}, {NAN, 0, 0, false, 0, nullptr}, {NAN, 0, 0, false, 0, nullptr}},
    .metric_count = 4, .mac = "A4:C1:38:00:00:01", .last_rssi = 0, .last_seen_epoch = 0};
}
struct FakeNow { int hour = 1, minute = 2, second = 3, month = 4, day_of_month = 5; bool is_valid() const { return true; } };
struct FakeAny { FakeNow now() { return {}; } void publish_state(const char *) {} };
static FakeAny g_any;
#define id(x) g_any
#include "t16_ble_lambdas.inc"
#undef id
static int fails = 0;
#define CHECK(c, msg) do { if (!(c)) { std::printf("FAIL: %s\n", msg); fails++; } else std::printf("ok:   %s\n", msg); } while (0)
static void path(const char *name, void (*temp)(float), void (*hum)(float)) {
  char m[160];
  reset();
  // a sentinel temperature (int16 0x7FFF / 10) and humidity byte 0xFF between good samples; NaN; the bounds themselves
  temp(21.0f); temp(3276.7f); temp(NAN); temp(80.0f); temp(-50.0f); temp(23.0f);
  hum(40.0f); hum(255.0f); hum(NAN); hum(100.5f); hum(-0.5f); hum(0.0f); hum(100.0f);
  snprintf(m, sizeof m, "%s: only in-range samples reach add_sample (2 temperature, 3 humidity)", name);
  CHECK(devices[0].metric_states[0].sample_count == 2 && devices[0].metric_states[1].sample_count == 3, m);
  devices[0].compute_and_format(1800000000);
  snprintf(m, sizeof m, "%s: the stored 15-minute means are 22.00 and 46.67", name);
  CHECK(hb_t.count() == 1 && std::fabs(hb_t.at_logical(0).value - 22.0f) < 0.005f && hb_h.count() == 1 &&
        std::fabs(hb_h.at_logical(0).value - 46.6667f) < 0.005f, m);
  reset(); temp(3276.7f);
  snprintf(m, sizeof m, "%s: a refused temperature still marks the device seen", name);
  CHECK(devices[0].last_seen_epoch != 0, m);
  reset(); hum(255.0f);
  snprintf(m, sizeof m, "%s: a refused humidity still marks the device seen", name);
  CHECK(devices[0].last_seen_epoch != 0, m);
  reset(); temp(3276.7f); hum(255.0f); devices[0].compute_and_format(1800000900);
  snprintf(m, sizeof m, "%s: a window of out-of-range samples only stores no value", name);
  CHECK(devices[0].metric_states[0].sample_count == 0 && devices[0].metric_states[1].sample_count == 0 &&
        (hb_t.count() == 0 || std::isnan(hb_t.at_logical(0).value)), m);
  reset(); temp(-49.9f); temp(79.9f); hum(0.0f); hum(100.0f);
  snprintf(m, sizeof m, "%s: values just inside the bounds are taken", name);
  CHECK(devices[0].metric_states[0].sample_count == 2 && devices[0].metric_states[1].sample_count == 2, m);
}
int main() {
  path("C3 YAML", a_temp, a_hum);
  path("generate_board_yaml", b_temp, b_hum);
  std::printf(fails ? "T16_BLE_GUARD FAIL (%d)\n" : "T16_BLE_GUARD PASS: every case\n", fails);
  return fails ? 1 : 0;
}
