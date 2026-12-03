# PACE3: the rule at rc10's numbers (the v0.9.8-rc10 test log (not in the repo): ico-pc.log,
# stage 6): the step closing a frame 8-10 ms (the game's work: every slow
# step line at an odd vsync), the step between under 1 ms, no renderer call
# there; reads 12 ms (4.2 interpolation), the submit thread's job 7 ms, the
# present 3 ms, GPU 23-26 ms, vsync off uncapped (as made) on a 120 Hz mailbox.
# Rules: before (FIX-BACKOFF: one estimate, every step alike), shape (each step
# by its class), strict (the brief's frame rule: the closing step never late),
# fieldlag (the alternative: it may start late by a field).  Run: python3 -I rc10_cells.py
import sys
sys.path.insert(0, '.')
import pr_sim
from pr_sim import *

W = [8 * MS, 9 * MS, 17 * MS // 2, 10 * MS, 15 * MS // 2, 19 * MS // 2, 17 * MS // 2, 9 * MS]
F = MS // 2


def go(rule, reads, gpu, frameSeq=W, field=F, touches=False, steps=600, mode=RT_ASMADE, depth=0):
    pr_sim.SHAPE = rule != 'before'
    pr_sim.VARIANT = rule if rule in ('strict', 'fieldlag') else ''
    L = (9 * MS // 2, MS // 10, reads, 7 * MS, gpu, 0, 0, 0, 0, 0, depth, 3 * MS)
    R = run(steps, L, mode, 21 * MS // 5, frameSeq=frameSeq, fieldNs=field, fieldTouches=touches)
    pr_sim.SHAPE = True; pr_sim.VARIANT = ''
    return R


def line(n, R):
    print(f'  {n:9s} presents {R["presents"]:4d} ({R["presents"] / 10:.1f} fps), shown {R["shown"]}/{R["frames"]}, '
          f'held {R["held"]}, misses {R["misses"]} (pictures {R["picMisses"]}), frame misses {R["frameMiss"]}, '
          f'lag max {R["lagMax"] / 1e6:.1f} ms, read waits {R["rw"]}, plan {R["plan"][0] / 1e6:.2f}/{R["plan"][1] / 1e6:.2f} ms, '
          f'old estimate {R["estMax"] / 1e6:.2f} ms, resyncs {R["resyncs"]}')


if __name__ == '__main__':
    print('A: rc10, by GPU (reads 12 ms)')
    for g in (21.7, 23, 25, 26):
        gpu = int(g * MS)
        print(f' GPU {g} ms (the GPU makes {10000 / g:.0f} in 10 s)')
        for rule in ('before', 'shape', 'strict', 'fieldlag'):
            line(rule, go(rule, 12 * MS, gpu))
    print('A2: rc10 at GPU 25 ms, the PowerVR back-pressure (depth 1)')
    for rule in ('before', 'shape', 'strict', 'fieldlag'):
        line(rule, go(rule, 12 * MS, 25 * MS, depth=1))
    print('B: the CPU side alone (GPU 8 ms), the closing step 8.5 / 9.5 ms (a mean step 4.5 / 5), by reads')
    for w in (17 * MS // 2, 19 * MS // 2):
        for r in (8, 10, 21 / 2, 11, 12, 13, 15):
            print(f' W {w / 1e6} ms reads {r} ms')
            for rule in ('before', 'shape', 'strict', 'fieldlag'):
                line(rule, go(rule, int(r * MS), 8 * MS, frameSeq=[w]))
    print('C: the step between frames calling the renderer too (the rule must hold anyway)')
    for r in (10, 12):
        print(f' reads {r}')
        for rule in ('before', 'shape'):
            line(rule, go(rule, r * MS, 8 * MS, touches=True))
