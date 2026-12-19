#!/usr/bin/env python3
"""Sinh instance thu nghiem theo dinh dang KU Leuven (khong phai benchmark chinh thuc).
Dung: gen_instance.py <n> <seed> > data/test.txt"""
import random, sys

n, seed = int(sys.argv[1]), int(sys.argv[2])
rnd = random.Random(seed)
tmax = 240
print(f"4 10 {n} 2")
print("0 200")
print(f"0 50.000 50.000 0.000 0.000 0 0 0 {tmax}")
for i in range(1, n + 1):
    o = rnd.randint(0, tmax - 60)
    c = o + rnd.randint(10, 60)
    extra = rnd.randint(0, 2)
    lst = " ".join(str(rnd.randint(1, 9)) for _ in range(extra))
    print(f"{i} {rnd.uniform(0, 100):.3f} {rnd.uniform(0, 100):.3f} 10.000 {rnd.randint(5, 40)}.000 1 {extra} {lst} {o} {c}".replace("  ", " "))
