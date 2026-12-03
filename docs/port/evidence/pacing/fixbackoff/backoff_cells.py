# FIX-BACKOFF (from FIX-HANDOVER's): pace_loop_test.c testBackoffCause's first
# cells (pr_sim.py run() with the rule now, against the rule before
# FIX-HANDOVER: every miss arming FIX-HANDOVER's back-off, RULE 'handover'
# and byPicRule False, the C RT_RULE_ANYMISS).  Run: python3 -I backoff_cells.py
import sys
sys.path.insert(0, '.')
import pr_sim
from pr_sim import *


def before(*a, **k):
    pr_sim.RULE = 'handover'
    try:
        return run(*a, byPicRule=False, **k)
    finally:
        pr_sim.RULE = 'new'


base = (9 * MS // 2, MS // 10, 10 * MS, 16 * MS // 5, 8 * MS, 0, 0, 0, 0, 0, 0, MS // 2)
print('cell A: the phone at reads 10 ms (cell 1), one game step of 24.5 ms at step 300 (the game, '
      'a load, a compile: not the pictures)')
for slow in (20, 40, 700):
    show(f' +{slow} ms new ', run(600, base, RT_STEP, 3 * MS, slowAt=300, slowNs=slow * MS))
    show(f' +{slow} ms before', before(600, base, RT_STEP, 3 * MS, slowAt=300, slowNs=slow * MS))
print('cell A0: the same load with no slow step')
show(' none', run(600, base, RT_STEP, 3 * MS))
print('cell B: the reads jump (cell 2): the miss is the pictures\'')
L = (9 * MS // 2, MS // 10, 10 * MS, 16 * MS // 5, 8 * MS, 16 * MS, 16 * MS // 5, 240, 120, 0, 0, MS // 2)
show(' new   ', run(600, L, RT_STEP, 3 * MS))
show(' before', before(600, L, RT_STEP, 3 * MS))
