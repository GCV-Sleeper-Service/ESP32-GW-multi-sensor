# Cuts for tests/host/t17_census.cpp: three fragments of firmware/core, whole, and the storage-stats handlers of web-handler.h.
# The fourth manifest id becomes one of 32 characters, the longest that a manifest allows. Usage: python3 -I t17_census_cut.py <repo> <out dir>
import os, sys
sys.dont_write_bytecode = True   # the cut writes nothing in the tree (no __pycache__)
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from t16_cut_lib import lines, cut
repo, out = sys.argv[1], sys.argv[2]
WH = "firmware/core/web-handler.h"
for name in ["data-model", "nvs-persistence", "deferred-management"]:
    text = open(repo + "/firmware/core/" + name + ".h", encoding="utf-8").read()
    if name == "data-model":
        ids = [l for l in text.split("\n") if l.startswith("static const char *const PERSIST_DEVICE_IDS[")]
        if len(ids) != 1 or ids[0].count('"') != 8:
            sys.exit("CUT FAIL: no single line of data-model.h names four persisted devices")
        text = text.replace(ids[0], ids[0].replace(ids[0].split('"')[7], "a_device_id_of_thirty_two_chars_"))
    open(out + "/t17_cs_" + name + ".inc", "w").write(text)
wh = lines(repo, WH)
h = []
for s in ["  static esp_err_t flush_chunk_buffer_(httpd_req_t *req, char *buf, int *buf_pos) {",
          "  static void finalize_chunked_response_(httpd_req_t *req, const char *context,",
          "  void handle_device_key_count_(AsyncWebServerRequest *request, const std::string &device_id) const {",
          "  void handle_census_(AsyncWebServerRequest *request) const {",
          "  void handle_storage_stats_(AsyncWebServerRequest *request) const {"]:
    h += cut(wh, s, "  }", WH)
open(out + "/t17_cs_handler.inc", "w").write("\n".join(h) + "\n")
print("t17_census_cut: OK")
