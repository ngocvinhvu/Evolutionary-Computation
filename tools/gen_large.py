#!/usr/bin/env python3
"""Sinh instance TOPTW lon de thu nghiem, theo kieu Gehring-Homberger (KHONG phai benchmark da cong bo).
Dung: gen_large.py <thu muc ra>. Ten: xl_<r|c><1|2>_<n>; 1 = tuyen ngan, 2 = tuyen dai."""
import os, random, sys

out = sys.argv[1]
for n in (400, 800):
    for geo in "rc":
        for h in (1, 2):
            rnd = random.Random(f"{geo}{h}{n}")
            size, tmax, serv = (n / 100) ** 0.5 * 70, 0, 10
            tmax = int((230 if h == 1 else 800) * (n / 100) ** 0.35)
            centers = [(rnd.uniform(0, size), rnd.uniform(0, size)) for _ in range(n // 25)]
            rows = [f"4 10 {n} 1", "0 200", f"0 {size/2:.2f} {size/2:.2f} 0 0 0 0 0 {tmax}"]
            for i in range(1, n + 1):
                if geo == "r": x, y = rnd.uniform(0, size), rnd.uniform(0, size)
                else:
                    cx, cy = rnd.choice(centers)
                    x, y = (min(size, max(0, rnd.gauss(v, size / 25))) for v in (cx, cy))
                d = ((x - size / 2) ** 2 + (y - size / 2) ** 2) ** 0.5
                w = rnd.randint(30, 90) * (1 if h == 1 else 3)
                mid = rnd.uniform(d, max(d, tmax - d - serv))
                rows.append(f"{i} {x:.2f} {y:.2f} {serv} {rnd.randint(1, 50)} 0 0 {max(0, int(mid - w / 2))} {int(mid + w / 2) + 1}")
            with open(os.path.join(out, f"xl_{geo}{h}_{n}.txt"), "w", newline="\n") as f:
                f.write("\n".join(rows) + "\n")
