# PACE4: rc11's load as pseudo-random pictures (an LCG, a table of N per
# picture cycled; prime N against the frame's two pictures) for several
# seeds: the spread of the result.  Run: python3 -I seeds.py
import sys, os, math
here = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, here)
import pr_sim
from pr_sim import MS
import rc11_cells
from rc11_load import W, F


def table(seed, n=61):
    x = seed
    z = []
    for i in range(n):
        s = 0
        for _ in range(3):
            x = (x * 1103515245 + 12345) & 0x7fffffff
            s += x >> 15  # 0..65535
        z.append(s / 65536.0 - 1.5)  # mean 0, sd 0.5
    m = sum(z) / n
    z = [v - m for v in z]
    sd = math.sqrt(sum(v * v for v in z) / n)
    return [v / sd for v in z]


def load(seed, n=61, rsd=2.5):
    z = table(seed, n)
    reads = [10 * MS + int(round(v * rsd * 10)) * MS // 10 for v in z]
    interp = [36 * MS // 10 + (r - 10 * MS) * 6 // 10 for r in reads]
    rest = [8 * MS + int(round(z[(i + 23) % n] * 15)) * MS // 10 for i in range(n)]
    return reads, interp, rest


if __name__ == '__main__':
    for rule in ('pace3', 'pace4', 'typ+one'):
        for g in (24, 25, 26):
            out = []
            for seed in range(1, 9):
                r, i, s = load(seed)
                R = rc11_cells.go(rule, g * MS, steps=6000, reads=r, interp=i, rest=s)
                out.append((R['presents'], R['misses'], R['big60'], R['backoffs'], R['strict'], round(R['lagMax'] / 1e6, 1)))
            print(rule, g, 'presents/misses/over floor/back-offs/strict/lag', out)
