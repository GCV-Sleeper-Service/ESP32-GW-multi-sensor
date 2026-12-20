# Shared helpers of the R16 host-test cut scripts (supplied file; do not change it): a cut starts at a line equal to a
# quoted text, which must occur exactly once, and ends at the first following line equal to the end text.
import sys
sys.dont_write_bytecode = True
def lines(repo, path):
    return open(repo + "/" + path, encoding="utf-8").read().split("\n")
def find(L, text, path):
    a = [i for i, l in enumerate(L) if l == text]
    if len(a) != 1:
        sys.exit("CUT FAIL: %d lines of %s equal '%s'" % (len(a), path, text))
    return a[0]
def cut(L, start, end, path):
    i = find(L, start, path); j = i
    while j < len(L) and L[j] != end: j += 1
    if j == len(L): sys.exit("CUT FAIL: no line '%s' after '%s' in %s" % (end, start, path))
    return L[i:j + 1]
def one(L, text, path):
    return [L[find(L, text, path)]]
