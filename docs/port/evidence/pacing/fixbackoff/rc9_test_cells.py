# FIX-BACKOFF: pace_loop_test.c testBackoffCause's rc9 cells (pr_sim.py run(),
# the C rtTimerLoopRule line for line).  The rc9 phone: 4.5 ms step, 13 ms
# reads (3 ms interpolation), 6 ms submit and present on the submit thread,
# 3 ms present wait, 25 ms GPU pictures, a 120 Hz mailbox; 6000 steps (100 s,
# ten 10 s blocks).  One picture's reads 26 ms longer at step 300 (a 15 ms
# miss), then one picture's reads longer every 250 steps:
#   cell S (small): 12 / 12.5 ms longer, misses of 0.7 / 1.2 ms (under the floor)
#   cell M (rc9's mix): 12, 15, 18, 12.5, 14, 13 ms longer, misses 0.7-6.7 ms
#   cell B (a burst): 26 ms at 300, then 15, 16, 17 ms at 1000, 1100, 1200
#           (three over the floor within 300 steps: the strict plan once)
# The rule before (RULE 'handover', FIX-HANDOVER) beside the rule now.
# Run: python3 -I rc9_test_cells.py
import sys
sys.path.insert(0, '.')
import pr_sim
from pr_sim import *

STEPS = 6000
L = (9 * MS // 2, MS // 10, 13 * MS, 6 * MS, 25 * MS, 0, 0, 0, 0, 0, 0, 3 * MS)


def pat(extra):
    sp = {300: 26 * MS}
    k, i = 550, 0
    while k < STEPS:
        sp[k] = extra[i % len(extra)]
        k += 250; i += 1
    return sp


cells = {
    'S': pat((12 * MS, 25 * MS // 2)),
    'M': pat((12 * MS, 15 * MS, 18 * MS, 25 * MS // 2, 14 * MS, 13 * MS)),
    'B': {300: 26 * MS, 1000: 15 * MS, 1100: 16 * MS, 1200: 17 * MS},
}
for name, sp in cells.items():
    for rule in ('handover', 'new'):
        pr_sim.RULE = rule
        R = run(STEPS, L, RT_STEP, 3 * MS, spikes=sp, blocks=True)
        print(f'cell {name} {rule:8s}: presents {R["presents"]}, frames {R["frames"]}, shown '
              f'{R["shown"]}, misses {R["misses"]} (pictures {R["picMisses"]}, game '
              f'{R["gameMisses"]}), over the floor {R["big"]} (from step 0; {R["big60"]} from step 60), strict {R["strict"]}, '
              f'max block strict {max(b[1] for b in R["blk"])}, back-offs {R["backoffs"]}, '
              f'widened {R.get("widens", 0)}, missMax {R["missMax"] / 1e6:.2f} ms, resyncs '
              f'{R["resyncs"]}')
        print('   per block (presents, strict)', R['blk'])
        print('   min block presents', min(b[0] for b in R['blk']))
