# FIX-BACKOFF: the rc9 phone's numbers (the v0.9.8-rc9 test log (not in the repo): ico-pc.log:
# reads 11-15 ms, step 4-5 ms, GPU 22-29 ms, the submit thread 6 ms a picture,
# its present 2.4-3.5 ms) with rc9's miss pattern: one picture's reads 15 ms
# longer once (a 15 ms miss), then a picture's reads a few ms longer every few
# hundred steps (0-7 ms misses).  The rule before (FIX-HANDOVER: every picture
# miss arms and doubles to 1920) against the proportionate one.
# Run: python3 -I rc9_cells.py
import sys
sys.path.insert(0, '.')
import pr_sim
from pr_sim import *

STEPS = 6000


def pattern(first=300, every=250, extra=(3, 6, 9, 5, 8, 4, 10, 7)):
    sp = {first: 15 * MS}
    k, i = first + every, 0
    while k < STEPS:
        sp[k] = extra[i % len(extra)] * MS
        k += every; i += 1
    return sp


def cell(name, readsMs, gpuMs, spikes, slows=None):
    L = (9 * MS // 2, MS // 10, readsMs * MS, 6 * MS, gpuMs * MS, 0, 0, 0, 0, 0, 0, 3 * MS)
    out = {}
    for rule in ('handover', 'new'):
        pr_sim.RULE = rule
        R = run(STEPS, L, RT_STEP, 3 * MS, spikes=spikes, slows=slows or {}, blocks=True)
        out[rule] = R
        strict = [b[1] for b in R['blk']]
        fps = [b[0] / 10 for b in R['blk']]
        print(f'{name} {rule:8s}: presents {R["presents"]} ({R["presents"] / STEPS * 60:.1f} fps), '
              f'misses {R["misses"]} (pictures {R["picMisses"]}, game {R["gameMisses"]}, '
              f'over the floor {R["big"]}), strict steps {R["strict"]} '
              f'({R["strict"] / (STEPS / 600):.0f} a block), back-offs {R["backoffs"]}, '
              f'widened {R.get("widens", 0)}, missMax {R["missMax"] / 1e6:.2f} ms')
        print('   per block strict', strict)
        print('   per block fps   ', fps)
    pr_sim.RULE = 'new'
    return out


print('the GPU makes', [round(600 * NTSC / (g * MS) / 10, 1) for g in (22, 25, 29)], 'fps at 22/25/29 ms')
for r in (11, 13, 15):
    for g in (22, 25, 29):
        cell(f'reads {r} GPU {g}', r, g, pattern())
print('no spikes (the floor of the model):')
for r in (11, 13, 15):
    cell(f'reads {r} GPU 25 none', r, 25, {})
print('a burst: three picture misses over the floor within 300 steps (a stage load), then none')
cell('reads 13 GPU 25 burst', 13, 25, {300: 15 * MS, 1000: 8 * MS, 1030: 9 * MS, 1060: 10 * MS})
