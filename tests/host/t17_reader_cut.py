# Cuts for tests/host/t17_reader.cpp: three fragments whole, without their #include lines, and whether the tree has
# dev3_read_top_(). Usage: python3 -I t17_reader_cut.py <repo> <out dir>
import os, sys
sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from t16_cut_lib import lines
repo, out = sys.argv[1], sys.argv[2]
fw = [l for f in ("data-model", "nvs-persistence", "deferred-management")
      for l in lines(repo, "firmware/core/%s.h" % f) if not l.lstrip().startswith("#include")]
has = any("dev3_read_top_(uint32_t" in l for l in fw)
open(out + "/t17_fw.inc", "w").write("\n".join(fw) + "\n#define T17_HAS_READ_TOP %d\n" % has)
print("t17_reader_cut: OK")
