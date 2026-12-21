# Supplied file; do not change it. Cuts for tests/host/t16_ping.cpp: real code by quoted lines. Usage: python3 -I t16_ping_cut.py <repo> <out dir>
import os, sys
sys.dont_write_bytecode = True   # the cut writes nothing in the tree (no __pycache__)
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from t16_cut_lib import lines, cut
repo, out = sys.argv[1], sys.argv[2]
PA, DM = "firmware/core/ping-adapter.h", "firmware/core/data-model.h"
pa, dm = lines(repo, PA), lines(repo, DM)
open(out + "/t16_ping_class.inc", "w").write("\n".join(cut(pa, "class PingAdapter {", "};", PA)) + "\n")
t = ["#define MAX_METRICS_PER_DEVICE 4"]
for s in ["struct HistEntry {", "class HistoryBuffer {", "struct MetricDef {", "struct MetricState {", "struct SensorEntity {"]:
    t += cut(dm, s, "};", DM)
open(out + "/t16_ping_types.inc", "w").write("\n".join(t) + "\n")
print("t16_ping_cut: OK")
