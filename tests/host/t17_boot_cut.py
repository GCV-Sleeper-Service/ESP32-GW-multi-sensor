# Cuts for tests/host/t17_boot.cpp: the storage-stats handler, the routes of ?keys and ?census and the two chunk helpers of
# web-handler.h, by quoted lines.
# The other fragments are included whole. Usage: python3 -I t17_boot_cut.py <repo> <out dir>
import os, sys
sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from t16_cut_lib import lines, cut
repo, out = sys.argv[1], sys.argv[2]
WH = "firmware/core/web-handler.h"
wh = lines(repo, WH)
h = []
for s in ["  static esp_err_t flush_chunk_buffer_(httpd_req_t *req, char *buf, int *buf_pos) {",
          "  static void finalize_chunked_response_(httpd_req_t *req, const char *context,",
          "  void handle_device_key_count_(AsyncWebServerRequest *request, const std::string &device_id) const {",
          "  void handle_census_(AsyncWebServerRequest *request) const {",
          "  void handle_storage_stats_(AsyncWebServerRequest *request) const {"]:
    h += cut(wh, s, "  }", WH)
open(out + "/t17_boot_handler.inc", "w").write("\n".join(h) + "\n")
print("t17_boot_cut: OK")
