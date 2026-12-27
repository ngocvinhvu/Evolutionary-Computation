#!/usr/bin/env python3
"""So nhieu cau hinh cua bin/memetic tren cung (instance, m, seed), xen ke cac cau hinh de tai may nhu nhau.
Dung: ablate.py --configs "cu:LAGPACK=0,PACK=10;moi:" --pairs pr05:3,r205:2 --seeds 1,2,3 --time 20 --jobs 8 --out x.csv
      ablate.py --from-ref data/bks_amarouche2020.csv ...
Moi cau hinh la ten:BIEN=gia_tri,BIEN=gia_tri. Bao cao: do kem trung binh so voi nghiem tot nhat cua moi cau hinh
(hoac BKS neu co), thang/hoa/thua theo cap so voi cau hinh dau, va kiem dinh Wilcoxon dau hang hai phia theo cap."""
import argparse, csv, math, os, re, subprocess, tempfile
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ap = argparse.ArgumentParser()
ap.add_argument("--configs", required=True)
ap.add_argument("--pairs", default="")
ap.add_argument("--from-ref", default=None)
ap.add_argument("--seeds", default="1,2,3,4,5")
ap.add_argument("--time", type=float, default=20)
ap.add_argument("--jobs", type=int, default=8)
ap.add_argument("--out", required=True)
a = ap.parse_args()

configs = []
for c in a.configs.split(";"):
    name, _, env = c.partition(":")
    configs.append((name, dict(e.split("=") for e in env.split(",") if e)))
ref = {}
if a.from_ref:
    ref = {(r["instance"], int(r["m"])): int(r["best"]) for r in csv.DictReader(open(a.from_ref))}
pairs = [(p.split(":")[0], int(p.split(":")[1])) for p in a.pairs.split(",") if p] or list(ref)
tmp = tempfile.mkdtemp()

def run(job):
    (inst, m), seed, (name, env) = job
    path, sol = os.path.join(ROOT, "data", inst + ".txt"), os.path.join(tmp, f"{inst}_{m}_{seed}_{name}")
    p = subprocess.run([os.path.join(ROOT, "bin", "memetic"), path, "-m", str(m), "--seed", str(seed), "--time", str(a.time),
                        "--out", sol], capture_output=True, text=True, env={**os.environ, **env})
    c = subprocess.run([os.path.join(ROOT, "bin", "checker"), path, sol, "-m", str(m)], capture_output=True, text=True)
    v = re.search(r"VALID profit=(\d+)", c.stdout)
    g = lambda k: (re.search(k + r"=([\d./-]+)", p.stderr) or [None, ""])[1]
    return dict(config=name, instance=inst, m=m, seed=seed, profit=int(v.group(1)) if v and c.returncode == 0 else 0,
                best_time=g("best_time"), lns_iters=g("lns_iters"), steal=g("steal"), pack=g("pack"))

jobs = [(p, int(s), c) for s in a.seeds.split(",") for p in pairs for c in configs]
with ThreadPoolExecutor(a.jobs) as ex:
    rows = list(ex.map(run, jobs))
with open(a.out, "w", newline="") as f:
    w = csv.DictWriter(f, fieldnames=list(rows[0])); w.writeheader(); w.writerows(rows)

def wilcoxon(d):
    d = [x for x in d if abs(x) > 1e-12]
    n = len(d)
    if n < 6: return float("nan")
    order = sorted(range(n), key=lambda i: abs(d[i]))
    rank, ties, i = [0.0] * n, 0, 0
    while i < n:
        j = i
        while j + 1 < n and abs(abs(d[order[j + 1]]) - abs(d[order[i]])) < 1e-12: j += 1
        for k in range(i, j + 1): rank[order[k]] = (i + j) / 2 + 1
        ties += (j - i + 1) ** 3 - (j - i + 1)
        i = j + 1
    wp = sum(r for r, x in zip(rank, d) if x > 0)
    sd = math.sqrt(n * (n + 1) * (2 * n + 1) / 24 - ties / 48)
    z = max(0.0, abs(wp - n * (n + 1) / 4) - 0.5) / sd
    return math.erfc(z / math.sqrt(2))

best = {p: ref.get(p) or max(r["profit"] for r in rows if (r["instance"], r["m"]) == p) for p in pairs}
avg = {}
for name, _ in configs:
    for p in pairs:
        x = [r["profit"] for r in rows if r["config"] == name and (r["instance"], r["m"]) == p]
        avg[name, p] = 100 * (best[p] - sum(x) / len(x)) / best[p]
print(f"{len(rows)} lan chay, khong hop le: {sum(r['profit'] == 0 for r in rows)}, {len(pairs)} cap, {a.time}s")
print(f"{'cau hinh':14s} {'gap TB':>7s} {'dat':>5s} {'vong':>8s}  thang/hoa/thua  p")
b0 = configs[0][0]
for name, _ in configs:
    rs = [r for r in rows if r["config"] == name]
    d = [avg[b0, p] - avg[name, p] for p in pairs]
    print(f"{name:14s} {sum(avg[name, p] for p in pairs)/len(pairs):6.3f}% {sum(r['profit'] >= best[r['instance'], r['m']] for r in rs):5d} "
          f"{sum(int(r['lns_iters'] or 0) for r in rs)//len(rs):8d}  {sum(x > 1e-12 for x in d)}/{sum(abs(x) <= 1e-12 for x in d)}/{sum(x < -1e-12 for x in d)}  {wilcoxon(d):.3f}")
