# PACE5: run with FIX (argument 'fix': the fences at two in flight while the
# submit thread runs, pace_policy.c pace_rt_pipe_behind) or without (PACE4's
# numbers, c_cells.out of ../pace4/ byte for byte).
# PACE4: every number pace_loop_test.c CHECKs in testStepRule, testBackoffCause,
# testFrameShape and testRc11 under PACE4's estimates (pr_sim.py EST 'typ',
# STEP_SHARE 'half'; the rules before keep the recent maximum), the C
# rtTimerLoopRule line for line.  Run: python3 -I c_cells.py
import sys, os
here = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, here)
import pr_sim
pr_sim.FIX = len(sys.argv) > 1 and sys.argv[1] == 'fix'
from pr_sim import run, MS, NTSC, RT_HOLDS, RT_STEP, RT_ASMADE

FLOOR = 2 * MS


def go(*a, est='typ', share='half', rule='new', **k):
    pr_sim.EST, pr_sim.STEP_SHARE, pr_sim.RULE = est, share, rule
    try:
        return run(*a, **k)
    finally:
        pr_sim.EST, pr_sim.STEP_SHARE, pr_sim.RULE = 'max', 'one', 'new'


def p(n, R):
    print(f'  {n}: presents {R["presents"]}, misses {R["misses"]} (pictures {R["picMisses"]}, over the floor {R["big60"]}), '
          f'back-offs {R["backoffs"]}, widens {R["widens"]}, strict {R["strict"]}, lateMax {R["late"]}, missMax {R["missMax"]}, '
          f'shown {R["shown"]}/{R["frames"]}, resyncs {R["resyncs"]}, overrun {R["over"]}, behind {R["behind"]}, '
          f'miss holds {R["miss"]} of {R["held"]}, blocked {R["blocked"]}' +
          (f', blocks {R["blk"]}' if R['blk'] else ''))


slack45 = NTSC - 9 * MS // 2 - 2 * MS
print('testStepRule (the step slack at 4.5 ms:', slack45, ')')
for r in (10, 12, 13, 15, 17):
    L = (9 * MS // 2, MS // 10, r * MS, 16 * MS // 5, 8 * MS, 0, 0, 0, 0, 0, 0, MS // 2)
    p(f'phone reads {r} rule', go(600, L, RT_STEP, 3 * MS))
    p(f'phone reads {r} before', go(600, L, RT_HOLDS, 3 * MS))
L = (9 * MS // 2, MS // 10, 10 * MS, 16 * MS // 5, 8 * MS, 16 * MS, 16 * MS // 5, 240, 120, 0, 0, MS // 2)
p('jump rule', go(600, L, RT_STEP, 3 * MS)); p('jump before', go(600, L, RT_HOLDS, 3 * MS))
for G in (9, 12, 13, 15, 17, 25):
    L = (9 * MS // 2, MS // 10, 6 * MS, 2 * MS, G * MS, 0, 0, 0, 0, 0, 0, MS // 2)
    p(f'made GPU {G} asMade', go(600, L, RT_ASMADE, 2 * MS, True))
    p(f'made GPU {G} before', go(600, L, RT_HOLDS, 2 * MS, True))
L = (9 * MS // 2, MS // 10, 6 * MS, 2 * MS, 26 * MS, 0, 0, 0, 0, 0, 1, MS // 2)
p('powervr asMade', go(600, L, RT_ASMADE, 2 * MS)); p('powervr before', go(600, L, RT_HOLDS, 2 * MS))

print('testBackoffCause')
L = (9 * MS // 2, MS // 10, 10 * MS, 16 * MS // 5, 8 * MS, 0, 0, 0, 0, 0, 0, MS // 2)
for s in (20, 40, 700):
    p(f'slow {s} now', go(600, L, RT_STEP, 3 * MS, slowAt=300, slowNs=s * MS))
    # RT_RULE_ANYMISS: every miss arming the rule before (FIX-HANDOVER's back-off)
    p(f'slow {s} anymiss', go(600, L, RT_STEP, 3 * MS, slowAt=300, slowNs=s * MS, byPicRule=False, rule='handover'))
L = (9 * MS // 2, MS // 10, 10 * MS, 16 * MS // 5, 8 * MS, 16 * MS, 16 * MS // 5, 240, 120, 0, 0, MS // 2)
p('jump now', go(600, L, RT_STEP, 3 * MS))
L = (9 * MS // 2, MS // 10, 13 * MS, 6 * MS, 25 * MS, 0, 0, 0, 0, 0, 0, 3 * MS)


def pat(extra):
    sp = {300: 26 * MS}
    k, i = 550, 0
    while k < 6000:
        sp[k] = extra[i % len(extra)]
        k += 250; i += 1
    return sp


for name, sp in (('S', pat((12 * MS, 25 * MS // 2))), ('M', pat((12 * MS, 15 * MS, 18 * MS, 25 * MS // 2, 14 * MS, 13 * MS))),
                 ('B', {300: 26 * MS, 1000: 15 * MS, 1100: 16 * MS, 1200: 17 * MS})):
    R = go(6000, L, RT_STEP, 3 * MS, spikes=sp, blocks=True)
    p(f'rc9 {name} now', R)
    print(f'    strictBlockMax {max(b[1] for b in R["blk"])}, blockPresentsMin {min(b[0] for b in R["blk"])}')
    R = go(6000, L, RT_STEP, 3 * MS, spikes=sp, blocks=True, rule='handover')
    p(f'rc9 {name} handover', R)

print('testFrameShape')
W8 = [8 * MS, 9 * MS, 17 * MS // 2, 10 * MS, 15 * MS // 2, 19 * MS // 2, 17 * MS // 2, 9 * MS]


def fs(reads, gpu, seq, depth=0, touches=False, blind=False):
    pr_sim.SHAPE = not blind
    try:
        L = (9 * MS // 2, MS // 10, reads, 7 * MS, gpu, 0, 0, 0, 0, 0, depth, 3 * MS)
        return go(600, L, RT_ASMADE, 21 * MS // 5, frameSeq=seq, fieldNs=MS // 2, fieldTouches=touches)
    finally:
        pr_sim.SHAPE = True


for g, d in ((21.7, 0), (23, 0), (25, 0), (26, 0), (25, 1)):
    p(f'gpu {g} depth {d} shape', fs(12 * MS, int(g * MS) if g != 21.7 else 21700000, W8, d))
    p(f'gpu {g} depth {d} blind', fs(12 * MS, int(g * MS) if g != 21.7 else 21700000, W8, d, blind=True))
for w in (17 * MS // 2, 19 * MS // 2):
    for r in (8 * MS, 10 * MS, 21 * MS // 2, 12 * MS):
        p(f'cpu W {w} reads {r} shape', fs(r, 8 * MS, [w]))
        p(f'cpu W {w} reads {r} blind', fs(r, 8 * MS, [w], blind=True))
for r in (10 * MS, 12 * MS):
    p(f'loud reads {r} shape', fs(r, 8 * MS, W8, touches=True))
    p(f'loud reads {r} blind', fs(r, 8 * MS, W8, touches=True, blind=True))

print('testRc11')
import rc11_cells
for g in (24, 25, 26):
    for rule in ('pace3', 'pace4'):
        R = rc11_cells.go(rule, g * MS, steps=6000)
        p(f'rc11 GPU {g} {rule}', R)
        print(f'    small {R["small"]}, lagMax {R["lagMax"]}, blockPresentsMin {min(b[0] for b in R["blk"])}, strictBlockMax {max(b[1] for b in R["blk"])}, read waits {R["rw"]}')
for rule in ('pace3', 'pace4'):
    R = rc11_cells.go(rule, 25 * MS, depth=1)
    p(f'rc11 depth 1 {rule}', R)
    R = rc11_cells.go(rule, 25 * MS, quiet=False)
    p(f'rc11 loud {rule}', R)

print('testRc12 (PACE5; FIX as the argument says: "before" runs the pipe with PACE4\'s behind whatever FIX is)')
import rc12_cells
from rc12_load import LOADS, pres_const
for b in 'ABC':
    for name, pres in (('presents 1 ms', pres_const(10)), ('presents 5 ms', pres_const(50))):
        R = rc12_cells.go(b, pres, False)
        p(f'rc12 {b} {name} before', R)
        print(f'    trace {R["trace"]}')
        R = rc12_cells.go(b, pres, True)
        p(f'rc12 {b} {name} fixed', R)
        print(f'    trace {R["trace"]}')
    R = rc12_cells.go(b, pres_const(50), True, steps=6000)
    p(f'rc12 {b} 100 s fixed', R)
    print(f'    blockPresentsMin {min(x[0] for x in R["blk"])}, strictBlockMax {max(x[1] for x in R["blk"])}')
