# PACE5: how much of the time the rule saw the presents "behind" (the
# present wait's recent longest, an eighth a picture back down, at half the
# 120 Hz refresh or more) against the presented fps, rc12's block B load
# (rc12_load.py), PACE4's pipe and the fix.  The presents wait 1 ms and
# every Nth picture S ms (the replays' longest 22.8 ms; slow replay lines
# 3.9, 7.6, 19.8 ms).  Run: python3 -I rc12_partly.py
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pr_sim
from pr_sim import MS
from rc12_cells import go


def seq(n, s):
    return [s * MS // 10 if i % n == 0 else MS for i in range(60)]


if __name__ == '__main__':
    for blk in 'ABC':
        print(f'block {blk}')
        for n, s in ((60, 10), (30, 80), (20, 80), (12, 80), (8, 80), (6, 80), (4, 80), (3, 80), (2, 80), (20, 200), (10, 200)):
            b = go(blk, seq(n, s), False)
            f = go(blk, seq(n, s), True)
            t = b['trace']
            print(f'  every {n:2d}th present {s / 10:4.1f} ms: the asks behind {t["behind"]:4d} of {t["asks"]:4d} '
                  f'({100 * t["behind"] / max(1, t["asks"]):3.0f} %): {b["presents"] / 10:.1f} fps before, '
                  f'{f["presents"] / 10:.1f} fixed (misses {b["misses"]} / {f["misses"]})')
