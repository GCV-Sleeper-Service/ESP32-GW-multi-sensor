# Supplied file; do not change it. Cuts for tests/host/t16_http.cpp: the answers of web_server_idf.cpp and the handlers of
# web-handler.h by quoted lines; three fragments whole, without their #include lines. handle_census_() is cut when the tree
# has it, so that a tree without it fails in the test and not here. Usage: python3 -I t16_http_cut.py <repo> <out dir>
import os, sys
sys.dont_write_bytecode = True   # the cut writes nothing in the tree (no __pycache__)
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from t16_cut_lib import lines, cut
repo, out = sys.argv[1], sys.argv[2]
WS, WH = "firmware/local_components/web_server_idf/web_server_idf.cpp", "firmware/core/web-handler.h"
ws, wh = lines(repo, WS), lines(repo, WH)
srv = []
for s in ["AsyncWebServerRequest::~AsyncWebServerRequest() {",
          "void AsyncWebServerRequest::init_response_(AsyncWebServerResponse *rsp, int code, const char *content_type) {",
          "void AsyncWebServerResponse::addHeader(const char *name, const char *value) {",
          "void AsyncResponseStream::print(float value) {",
          "void AsyncResponseStream::printf(const char *fmt, ...) {"]:
    srv += cut(ws, s, "}", WS)
open(out + "/t16_http_server.inc", "w").write("\n".join(srv) + "\n")
CENSUS = "  void handle_census_(AsyncWebServerRequest *request) const {"
h = []
for s in ["  static int64_t now_ms_() {",
          "  static std::string trim_copy_(const std::string &input) {",
          "  static int base64_value_(unsigned char c) {",
          "  static bool base64_decode_(const std::string &input, std::string *output) {",
          "  static bool secure_equals_(const std::string &a, const std::string &b) {",
          "  void add_common_headers_(AsyncWebServerResponse *resp) const {",
          "  void send_json_error_(AsyncWebServerRequest *request, int status_code,",
          "  bool extract_basic_auth_(const std::string &auth_header,",
          "  bool authenticate_management_(AsyncWebServerRequest *request) const {",
          "  void handle_api_v2_live_(AsyncWebServerRequest *request) const {",
          "  static esp_err_t flush_chunk_buffer_(httpd_req_t *req, char *buf, int *buf_pos) {",
          "  static esp_err_t append_csv_line_chunk_(httpd_req_t *req, char *buf,",
          "  static void finalize_chunked_response_(httpd_req_t *req, const char *context,",
          "  void handle_api_v2_history_(AsyncWebServerRequest *request, const char *rest) const {",
          "  void handle_history_(AsyncWebServerRequest *request, const char *rest) const {",
          "  void handle_device_key_count_(AsyncWebServerRequest *request, const std::string &device_id) const {",
          CENSUS,
          "  void handle_storage_stats_(AsyncWebServerRequest *request) const {"]:
    if s != CENSUS or CENSUS in wh: h += cut(wh, s, "  }", WH)
open(out + "/t16_http_handler.inc", "w").write("\n".join(h) + "\n")
fw = [l for f in ("data-model", "nvs-persistence", "deferred-management")
      for l in lines(repo, "firmware/core/%s.h" % f) if not l.lstrip().startswith("#include")]
open(out + "/t17_fw.inc", "w").write("\n".join(fw) + "\n")
print("t16_http_cut: OK")
