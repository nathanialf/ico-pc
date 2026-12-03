# PACE4: the overrun hold (a picture in progress past its estimate) by the
# whole job's recent maximum (kept, PACE4) or by its typical time, at rc11's
# load.  Run: python3 -I overrun_cells.py
import sys, os
here = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, here)
import pr_sim
from pr_sim import MS
import rc11_cells

orig = pr_sim.further_ask2
for how in ('longest', 'typical'):
    if how == 'typical':
        def f(q, pp):
            q = dict(q); q['picLong'] = q['pic']
            return orig(q, pp)
        pr_sim.further_ask2 = f
    for g in (24, 25, 26):
        R = rc11_cells.go('pace4', g * MS, steps=6000)
        print(f'overrun by the {how:8s} GPU {g} ms, 100 s: presents {R["presents"]}, overrun holds {R["over"]}, '
              f'misses {R["misses"]} (over the floor {R["big60"]}), back-offs {R["backoffs"]}')
    pr_sim.further_ask2 = orig
