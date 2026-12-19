"""Print the heaviest nodes of each ProfileGPU dump in a log (inclusive ms). usage: perf_gpu_tree.py <log> [maxdepth=4] [minms=0.4]"""
import re, sys
log = sys.argv[1]
maxd = int(sys.argv[2]) if len(sys.argv) > 2 else 4
minms = float(sys.argv[3]) if len(sys.argv) > 3 else 0.4
n = 0
for l in open(log, encoding="utf-8", errors="ignore"):
    m = re.search(r".*│\s*([\d.]+) ms ┃( *)(\S.*?)\s*┃\s*$", l)
    if not m:
        continue
    ms, ind, name = float(m.group(1)), len(m.group(2)), m.group(3)
    if name == "<root>":
        n += 1
        print(f"--- dump {n}")
    d = ind // 3
    if d <= maxd and ms >= minms:
        print(f"{'  ' * d}{ms:6.2f} {name[:100]}")
