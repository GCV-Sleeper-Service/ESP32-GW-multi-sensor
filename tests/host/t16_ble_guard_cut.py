# Supplied file; do not change it. Cuts for tests/host/t16_ble_guard.cpp: the model types of data-model.h, and the temperature and humidity lambdas of the
# first BLE sensor from both generator paths of scripts/render_sensor_config.py: (A) the committed C3 YAML, which
# render_yaml_thermopro() writes, and (B) the YAML that generate_board_yaml() writes for a C6 board with one sensor.
# Usage: python3 -I t16_ble_guard_cut.py <repo> <out dir>
import importlib.util, os, sys, textwrap
sys.dont_write_bytecode = True   # the cut writes nothing in the tree (no __pycache__)
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from t16_cut_lib import lines, cut
repo, out = sys.argv[1], sys.argv[2]
DM, C3 = "firmware/core/data-model.h", "firmware/esp32-c3-multi-sensor.yaml"
dm = lines(repo, DM)
t = ["#define MAX_METRICS_PER_DEVICE 4"]
for s in ["struct HistEntry {", "class HistoryBuffer {", "struct MetricDef {", "struct MetricState {", "struct SensorEntity {"]:
    t += cut(dm, s, "};", DM)
open(out + "/t16_ble_types.inc", "w").write("\n".join(t) + "\n")
def lam(y, metric, where):
    # the lambda of devices[0]'s sensor whose on_value block holds "id: raw_temp_" (metric 0) or "id: raw_hum_" (metric 1)
    key = "id: raw_temp_" if metric == 0 else "id: raw_hum_"
    a = [i for i, l in enumerate(y) if l.strip().startswith(key)]
    if not a: sys.exit("CUT FAIL: no '%s' in %s" % (key, where))
    j = a[0]
    while "- lambda: |-" not in y[j]: j += 1
    ind = len(y[j + 1]) - len(y[j + 1].lstrip())
    body = []; k = j + 1
    while k < len(y) and (y[k].strip() == "" or len(y[k]) - len(y[k].lstrip()) >= ind):
        body.append(y[k]); k += 1
    text = textwrap.dedent("\n".join(body))
    if "devices[0].add_sample(%d, x);" % metric not in text:
        sys.exit("CUT FAIL: the lambda of %s in %s does not call devices[0].add_sample(%d, x)" % (key, where, metric))
    return text
c3 = lines(repo, C3)
sys.path.insert(0, repo + "/scripts")
spec = importlib.util.spec_from_file_location("render_sensor_config", repo + "/scripts/render_sensor_config.py")
gen = importlib.util.module_from_spec(spec); sys.modules["render_sensor_config"] = gen; spec.loader.exec_module(gen)
prof = gen.load_board_profile("esp32-c6-supermini-4m")
gy = gen.generate_board_yaml(prof, {"board": "esp32-c6-supermini-4m", "esphome_name": "t16-host", "wifi_address": "192.0.2.1"},
                             [{"id": "t16dev", "name": "T16", "mac": "A4:C1:38:00:00:01", "adapter": "thermopro_ble"}], None,
                             "0.0.0").split("\n")
o = ""
for tag, y, where in [("a", c3, C3), ("b", gy, "generate_board_yaml()")]:
    o += "static void %s_temp(float x) {\n%s\n}\n" % (tag, lam(y, 0, where))
    o += "static void %s_hum(float x) {\n%s\n}\n" % (tag, lam(y, 1, where))
open(out + "/t16_ble_lambdas.inc", "w").write(o)
print("t16_ble_guard_cut: OK")
