#!/usr/bin/env python3
"""Compare a run of the tests with the results of a real Nintendo DS.

    python3 compare.py HWREF_DIR [--ref results/ds] [--tol 5] [-v]

HWREF_DIR is the /hwref/ folder a run left on the SD card. Every file that the
reference has under the same name is compared (dstrip's with dstrip's, the others with the folder of their own test):
  .csv  row by row; a number counts as different when it is more than --tol
        percent (and more than 1) away from the DS's, any other text when it isn't equal
  .bin  byte by byte (captures of pictures and sound)
Addresses, build dates and sample order can differ between good runs, so read
the rows (-v) before calling a difference a fault. Exit code 1 when anything differs.
"""
import argparse
import csv
import sys
from pathlib import Path


def num(s):
    try:
        return float(s)
    except ValueError:
        return None


def rows(path):
    with open(path, newline='', errors='replace') as f:
        return list(csv.reader(f))


def same(a, b, tol):
    if a == b:                          # hex like 7e12345 would read as infinity
        return True
    x, y = num(a), num(b)
    if x is None or y is None:
        return a == b
    return abs(x - y) <= max(1.0, abs(y) * tol / 100)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('dir', type=Path)
    ap.add_argument('--ref', type=Path, default=Path(__file__).resolve().parent / 'results' / 'ds')
    ap.add_argument('--tol', type=float, default=5)
    ap.add_argument('-v', action='store_true', help='print every row that differs')
    a = ap.parse_args()
    ref = {}
    for p in sorted(a.ref.rglob('*')):
        if p.suffix in ('.csv', '.bin'):
            ref.setdefault(p.name, []).append(p)
    seen = bad = 0
    for p in sorted(a.dir.rglob('*')):
        if p.name not in ref:
            continue
        home = 'dstrip' if (p.parent / 'trip_info.txt').exists() else p.parent.name
        r = min(ref[p.name], key=lambda q: (q.parent.name != home, not p.name.startswith(q.parent.name)))
        seen += 1
        if p.suffix == '.bin':
            x, y = p.read_bytes(), r.read_bytes()
            n = sum(i != j for i, j in zip(x, y)) + abs(len(x) - len(y))
            total, what = max(len(x), len(y)), 'bytes'
        else:
            x, y = rows(p), rows(r)
            n, total, what = abs(len(x) - len(y)), max(len(x), len(y)), 'rows'
            for i, (u, v) in enumerate(zip(x, y)):
                if len(u) != len(v) or not all(same(c, d, a.tol) for c, d in zip(u, v)):
                    n += 1
                    if a.v:
                        print(f'  {p.name}:{i + 1}\n    run {",".join(u)}\n    DS  {",".join(v)}')
        bad += n > 0
        print(f'{"same" if n == 0 else "DIFF":4}  {p.name}: {n} of {total} {what} differ')
    if not seen:
        sys.exit('no file here has a DS result to compare with')
    print(f'{seen - bad} of {seen} files the same as the DS')
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
