# Supplied file; do not change it. Cuts for tests/host/t16_import_guard.cpp: real code by quoted lines. Usage: python3 -I t16_import_guard_cut.py <repo> <out dir>
import os, sys
sys.dont_write_bytecode = True   # the cut writes nothing in the tree (no __pycache__)
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from t16_cut_lib import lines, cut, one
repo, out = sys.argv[1], sys.argv[2]
DM, NV = "firmware/core/data-model.h", "firmware/core/nvs-persistence.h"
dm, nv = lines(repo, DM), lines(repo, NV)
t = []
t += cut(dm, "struct HistEntry {", "};", DM)
t += one(dm, "static constexpr int DEVICE_ID_MAX_LEN = 32;    // the manifest allows ids of up to 32 characters", DM)
t += cut(dm, 'static constexpr uint32_t DEV3_MAGIC = 0x44485633UL;    // "DHV3"',
         "static constexpr uint32_t DEV3_KEY_WINDOWS = 4096;      // three hex digits of the window key", DM)
for s in ["struct DeviceWindowHeader {", "struct DeviceWindow {", "struct DeviceWindowMeta {"]:
    t += cut(dm, s, "};", DM)
t += one(nv, "static constexpr uint32_t HISTORY_VALID_EPOCH_MIN = 1704067200UL;  // 2024-01-01", NV)
t += one(nv, "static constexpr uint32_t DEV3_FUTURE_SECONDS = 86400;", NV)
t += cut(nv, "static constexpr bool dev3_epoch_valid_(uint32_t epoch, uint32_t now) {", "}", NV)
t += cut(nv, "static int dev3_row_put_(HistEntry *row, uint16_t *count, int cap, uint32_t epoch, float value, bool replace) {", "}", NV)
t += cut(nv, "enum Dev3ImportState : uint8_t {", "};", NV)
t += cut(nv, "struct Dev3ImportStatus {", "};", NV)
t += one(nv, "static constexpr int DEV3_IMPORT_BATCH = 64;", NV)
t += cut(nv, "struct Dev3Cache {", "};", NV)
t += cut(nv, "static constexpr bool dev3_span_ok_(uint32_t oldest, uint32_t newest, uint32_t window) {", "}", NV)
t += cut(nv, "static bool dev3_cache_span_ok_(const Dev3Cache &cache, uint32_t window) {", "}", NV)
t += cut(nv, "struct Dev3Work {", "};", NV)
t += one(nv, "static constexpr uint32_t DEV3_IMPORT_HEADROOM = 64;", NV)
t += cut(nv, "static constexpr uint32_t dev3_import_horizon_(uint32_t now) {", "}", NV)
t += one(nv, "static constexpr uint32_t DEV3_IMPORT_FUTURE_SECONDS = 900;", NV)
t += cut(nv, "static constexpr bool dev3_import_epoch_ok_(uint32_t epoch, uint32_t now) {", "}", NV)
open(out + "/t16_ig_types.inc", "w").write("\n".join(t) + "\n")
f = cut(nv, "static bool dev3_import_batch_(Dev3Work &work, int p, Dev3Cache &cache, int row, const HistEntry *points, int count,", "}", NV)
open(out + "/t16_ig_batch.inc", "w").write("\n".join(f) + "\n")
print("t16_import_guard_cut: OK")
