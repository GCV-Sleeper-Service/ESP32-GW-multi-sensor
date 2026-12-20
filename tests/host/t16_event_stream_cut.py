# Supplied file; do not change it. Cuts for tests/host/t16_event_stream.cpp (#276, Patch 7): real code of
# web_server_idf.{cpp,h} by quoted lines. Usage: python3 -I t16_event_stream_cut.py <repo> <out dir>
import os, sys
sys.dont_write_bytecode = True   # the cut writes nothing in the tree (no __pycache__)
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from t16_cut_lib import lines, cut
repo, out = sys.argv[1], sys.argv[2]
WS = "firmware/local_components/web_server_idf/web_server_idf.cpp"
WSH = "firmware/local_components/web_server_idf/web_server_idf.h"
cpp, hdr = lines(repo, WS), lines(repo, WSH)
h = cut(hdr, "struct DeferredEvent {", "};", WSH) + cut(hdr, "class AsyncEventSourceResponse {", "};", WSH)
h += ["using AsyncEventSourceClient = AsyncEventSourceResponse;"]
h += cut(hdr, "class AsyncEventSource : public AsyncWebHandler {", "};", WSH)
open(out + "/t16_es_classes.inc", "w").write("\n".join(h) + "\n")
f = []
if "// PATCH7-BEGIN: #276 the list of new event streams" in cpp:   # absent from the file without Patch 7, which then builds
    f += cut(cpp, "// PATCH7-BEGIN: #276 the list of new event streams", "// PATCH7-END: #276 the list of new event streams", WS)
for s, e in [("AsyncEventSource::~AsyncEventSource() {", "}"),
             ("void AsyncEventSource::handleRequest(AsyncWebServerRequest *request) {", "}"),
             ("// PATCH4-BEGIN: BUG-084 an open event stream counts as used (#224)", "// PATCH4-END: BUG-084 an open event stream counts as used"),
             ("bool AsyncEventSource::loop() {", "}"),
             ("void AsyncEventSource::try_send_nodefer(const char *message, const char *event, uint32_t id, uint32_t reconnect) {", "}"),
             ("void AsyncEventSource::deferrable_send_state(void *source, const char *event_type,", "}"),
             ("void AsyncEventSourceResponse::destroy(void *ptr) {", "}"),
             ("void AsyncEventSourceResponse::process_buffer_() {", "}"),
             ("void AsyncEventSourceResponse::loop() {", "}")]:
    f += cut(cpp, s, e, WS)
open(out + "/t16_es_funcs.inc", "w").write("\n".join(f) + "\n")
c = cut(cpp, "  req->sess_ctx = this;", "  this->fd_.store(httpd_req_to_sockfd(req));", WS)
open(out + "/t16_es_ctor.inc", "w").write("\n".join(c) + "\n")
print("t16_event_stream_cut: OK")
