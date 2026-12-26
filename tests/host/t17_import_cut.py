# Cuts for tests/host/t17_import.cpp (#303): three fragments of firmware/core, whole. Usage: python3 -I t17_import_cut.py <repo> <out dir>
import sys
repo, out = sys.argv[1], sys.argv[2]
for name in ["data-model", "nvs-persistence", "deferred-management"]:
    open(out + "/t17_im_" + name + ".inc", "w").write(open(repo + "/firmware/core/" + name + ".h", encoding="utf-8").read())
print("t17_import_cut: OK")
