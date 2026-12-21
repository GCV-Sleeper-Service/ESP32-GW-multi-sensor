# Supplied file; do not change it. Cuts for tests/host/t16_import_grammar.cpp (#275 item 5): the firmware's import data
# parser of nvs-persistence.h, url_decode() of the committed web_server_idf/utils.cpp (the server decodes the whole path
# with it before the handler reads the data component), and the rows of tests/fixtures/import-grammar.tsv, the table that
# the script's fake board and the mock server read too. Usage: python3 -I t16_import_grammar_cut.py <repo> <out dir>
import os, sys
sys.dont_write_bytecode = True   # the cut writes nothing in the tree (no __pycache__)
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from t16_cut_lib import lines, cut, one
repo, out = sys.argv[1], sys.argv[2]
DM, NV = "firmware/core/data-model.h", "firmware/core/nvs-persistence.h"
UT, TSV = "firmware/local_components/web_server_idf/utils.cpp", "tests/fixtures/import-grammar.tsv"
dm, nv, ut = lines(repo, DM), lines(repo, NV), lines(repo, UT)
t = cut(dm, "struct HistEntry {", "};", DM)
t += one(nv, "static constexpr int DEV3_IMPORT_QUEUE = 256;", NV)
for s in ["static const char *dev3_import_uint_(const char *s, uint32_t *result) {",
          "static const char *dev3_import_point_(const char *s, HistEntry *point) {",
          "static int dev3_import_parse_(const char *data) {"]:
    t += cut(nv, s, "}", NV)
open(out + "/t16_gr_parse.inc", "w").write("\n".join(t) + "\n")
open(out + "/t16_gr_url.inc", "w").write("\n".join(cut(ut, "size_t url_decode(char *str) {", "}", UT)) + "\n")
if not os.path.isfile(repo + "/" + TSV):
    sys.exit("CUT FAIL: no file %s" % TSV)
def c_literal(b):   # every byte as an octal escape: no trigraph, no hex run-on
    return '"' + "".join("\\%03o" % c for c in b) + '"'
rows = []
for k, line in enumerate(open(repo + "/" + TSV, "rb").read().split(b"\n"), 1):
    if line == b"" or line.startswith(b"#"):
        continue
    parts = line.split(b"\t")
    if len(parts) != 2 or parts[1] not in (b"200", b"400"):
        sys.exit("CUT FAIL: line %d of %s is not '<data><TAB><200|400>'" % (k, TSV))
    rows.append("{%s, %s}," % (c_literal(parts[0]), parts[1].decode()))
if not rows:
    sys.exit("CUT FAIL: %s has no row" % TSV)
open(out + "/t16_gr_rows.inc", "w").write("\n".join(rows) + "\n")
print("t16_import_grammar_cut: OK (%d rows)" % len(rows))
