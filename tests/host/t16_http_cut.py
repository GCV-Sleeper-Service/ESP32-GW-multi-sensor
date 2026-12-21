# Supplied file; do not change it. Cuts for tests/host/t16_http.cpp: real code by quoted lines. Usage: python3 -I t16_http_cut.py <repo> <out dir>
import os, sys
sys.dont_write_bytecode = True   # the cut writes nothing in the tree (no __pycache__)
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from t16_cut_lib import lines, cut, one
repo, out = sys.argv[1], sys.argv[2]
WS, WH = "firmware/local_components/web_server_idf/web_server_idf.cpp", "firmware/core/web-handler.h"
NV, DM = "firmware/core/nvs-persistence.h", "firmware/core/data-model.h"
ws, wh, nv, dm = lines(repo, WS), lines(repo, WH), lines(repo, NV), lines(repo, DM)
srv = []
for s in ["AsyncWebServerRequest::~AsyncWebServerRequest() {",
          "void AsyncWebServerRequest::init_response_(AsyncWebServerResponse *rsp, int code, const char *content_type) {",
          "void AsyncWebServerResponse::addHeader(const char *name, const char *value) {",
          "void AsyncResponseStream::print(float value) {",
          "void AsyncResponseStream::printf(const char *fmt, ...) {"]:
    srv += cut(ws, s, "}", WS)
open(out + "/t16_http_server.inc", "w").write("\n".join(srv) + "\n")
h = []
for s in ["  void add_common_headers_(AsyncWebServerResponse *resp) const {",
          "  void send_json_error_(AsyncWebServerRequest *request, int status_code,",
          "  void handle_api_v2_live_(AsyncWebServerRequest *request) const {",
          "  static esp_err_t flush_chunk_buffer_(httpd_req_t *req, char *buf, int *buf_pos) {",
          "  static esp_err_t append_csv_line_chunk_(httpd_req_t *req, char *buf,",
          "  static void finalize_chunked_response_(httpd_req_t *req, const char *context,",
          "  void handle_api_v2_history_(AsyncWebServerRequest *request, const char *rest) const {",
          "  void handle_history_(AsyncWebServerRequest *request, const char *rest) const {"]:
    h += cut(wh, s, "  }", WH)
open(out + "/t16_http_handler.inc", "w").write("\n".join(h) + "\n")
m = cut(nv, "// ── The state of the migration to v3, in RAM ──", "static constexpr const char *dev3_view_name_(uint8_t view) {", NV)[:-1]
m += cut(nv, "static MigrationState g_dev3_mig = {};", "static bool dev3_migration_running_() {", NV)[:-1]
m += cut(nv, "static bool dev3_migration_running_() {", "}", NV)
open(out + "/t16_http_mig.inc", "w").write("\n".join(m) + "\n")
t = ["#define MAX_METRICS_PER_DEVICE 4"]
t += one(dm, 'static constexpr uint32_t DEV3_MAGIC = 0x44485633UL;    // "DHV3"', DM)
t += one(dm, "static constexpr uint16_t DEV3_VERSION = 1;", DM)
for s in ["struct HistEntry {", "class HistoryBuffer {", "struct MetricDef {", "struct MetricState {", "struct SensorEntity {",
          "struct MigrationState {"]:
    t += cut(dm, s, "};", DM)
open(out + "/t16_http_types.inc", "w").write("\n".join(t) + "\n")
print("t16_http_cut: OK")
