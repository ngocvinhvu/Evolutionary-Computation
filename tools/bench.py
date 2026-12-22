#!/usr/bin/env python3
"""Chay solver (bin/memetic hoac bin/ils) tren nhieu instance, kiem tra bang bin/checker va so voi gia tri tham chieu.
Dung: bench.py [--solver memetic|ils] [--time 55] [--seeds 42,123] [--m 1,2,3,4] [--jobs 4] [--out results/bench.csv] inst1 inst2 ...
Chay song song nhieu tien trinh, moi tien trinh van chi dung 1 core.
Nghiem luu o --sol-dir (mac dinh results/solutions/<ten file out>/<instance>_m<m>_s<seed>.txt).
Cot valid_exact: nghiem con hop le khi dung khoang cach chinh xac (khong cat chu so thap phan)."""
import argparse, csv, os, re, subprocess
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ap = argparse.ArgumentParser()
ap.add_argument("instances", nargs="*")
ap.add_argument("--from-ref", action="store_true", help="chay moi cap (instance, m) co trong file --ref")
ap.add_argument("--time", type=float, default=55)
ap.add_argument("--seeds", default="42")
ap.add_argument("--m", default="1,2,3,4")
ap.add_argument("--jobs", type=int, default=4)
ap.add_argument("--solver", default="memetic", help="ils hoac memetic")
ap.add_argument("--extra", default="", help="tham so bo sung truyen cho solver, vi du \"--edu 200\"")
ap.add_argument("--ref", default=os.path.join(ROOT, "data", "reference_kuleuven_2010.csv"))
ap.add_argument("--out", default=None)
ap.add_argument("--sol-dir", default=None, help="thu muc luu nghiem")
a = ap.parse_args()

a.out = a.out or os.path.join(ROOT, "results", f"bench_{a.solver}.csv")
ref = {(r["instance"], int(r["m"])): int(r["best"]) for r in csv.DictReader(open(a.ref))}
a.sol_dir = a.sol_dir or os.path.join(ROOT, "results", "solutions", os.path.splitext(os.path.basename(a.out))[0])
os.makedirs(a.sol_dir, exist_ok=True)

def check(inst, sol, m, *opt):
    c = subprocess.run([os.path.join(ROOT, "bin", "checker"), inst, sol, "-m", str(m), *opt],
                       capture_output=True, text=True)
    pm = re.search(r"VALID profit=(\d+)", c.stdout)
    return int(pm.group(1)) if pm else None

def run(job):
    name, m, seed = job
    inst = os.path.join(ROOT, "data", name + ".txt")
    sol = os.path.join(a.sol_dir, f"{name}_m{m}_s{seed}.txt")
    p = subprocess.run([os.path.join(ROOT, "bin", a.solver), inst, "-m", str(m), "--seed", str(seed),
                        "--time", str(a.time), "--out", sol] + a.extra.split(), capture_output=True, text=True)
    bt = re.search(r"best_time=([\d.]+)", p.stderr)
    pv = check(inst, sol, m)
    profit = pv or 0
    r = ref.get((name, m))
    return dict(instance=name, m=m, seed=seed, valid=int(pv is not None), profit=profit,
                valid_exact=int(check(inst, sol, m, "--decimals", "exact") is not None), ref=r or "",
                gap_pct=f"{100 * (r - profit) / r:.2f}" if r else "",
                best_time_s=bt.group(1) if bt else "")

if a.from_ref:
    jobs = [(n, m, int(s)) for (n, m) in ref for s in a.seeds.split(",")]
else:
    jobs = [(n, int(m), int(s)) for n in a.instances for m in a.m.split(",") for s in a.seeds.split(",")]
with ThreadPoolExecutor(a.jobs) as ex:
    rows = list(ex.map(run, jobs))
os.makedirs(os.path.dirname(a.out), exist_ok=True)
with open(a.out, "w", newline="") as f:
    w = csv.DictWriter(f, fieldnames=list(rows[0]))
    w.writeheader(); w.writerows(rows)
for r in rows:
    print("{instance:7s} m={m} seed={seed:<5d} valid={valid} profit={profit:5d} ref={ref!s:>5} gap={gap_pct:>6}% t_best={best_time_s}s".format(**r))
g = [float(r["gap_pct"]) for r in rows if r["gap_pct"] != ""]
print(f"\n{len(rows)} lan chay, hop le {sum(r['valid'] for r in rows)}, gap trung binh {sum(g)/len(g):.2f}%, "
      f"dat/vuot tham chieu {sum(x <= 0 for x in g)}/{len(g)}")

# Tom tat theo cap (instance, m) khi chay nhieu seed
pairs = {}
for r in rows:
    pairs.setdefault((r["instance"], r["m"]), []).append(r)
if any(len(v) > 1 for v in pairs.values()):
    print(f"\n{'instance':7s} m  ref    best   avg     worst  gap_best gap_avg  beat")
    gb, ga = [], []
    for (n, m), rs in pairs.items():
        ps = [r["profit"] for r in rs]
        best, avg, ref_v = max(ps), sum(ps) / len(ps), rs[0]["ref"]
        line = f"{n:7s} {m}  {ref_v!s:>5}  {best:5d}  {avg:7.1f} {min(ps):5d}"
        if ref_v:
            gb.append(100 * (ref_v - best) / ref_v); ga.append(100 * (ref_v - avg) / ref_v)
            line += f"  {gb[-1]:6.2f}%  {ga[-1]:6.2f}%  {sum(p > ref_v for p in ps)}/{len(ps)}"
        print(line)
    if gb:
        print(f"\n{len(pairs)} cap: gap best TB {sum(gb)/len(gb):.2f}%, gap avg TB {sum(ga)/len(ga):.2f}%, "
              f"best vuot/bang/kem {sum(x < 0 for x in gb)}/{sum(x == 0 for x in gb)}/{sum(x > 0 for x in gb)}")
