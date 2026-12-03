# PACE4: the rule at rc11's load (rc11_load.py) with PACE3's estimates (the
# render thread's by their recent maximum, each step kind's mean plus one
# deviation) against PACE4's (decaying means plus half the deviation, at most
# a quarter of the mean), and the two halves apart.  vsync off uncapped on a
# 120 Hz mailbox (pictures as made), the post 0.1 ms, the present 3 ms.
# Run: python3 -I rc11_cells.py
import sys, os, math
here = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, here)
import pr_sim
from pr_sim import run, MS, NTSC, RT_ASMADE, typ_note, Typ
from rc11_load import READS, INTERP, REST, W, F

RULES = {'pace3': ('max', 'one'), 'pace4': ('typ', 'half'), 'typ+one': ('typ', 'one'), 'max+half': ('max', 'half')}


def go(rule, gpu, steps=600, depth=0, reads=READS, interp=INTERP, rest=REST, w=W, f=F, quiet=True):
    pr_sim.EST, pr_sim.STEP_SHARE = RULES[rule]
    L = (9 * MS // 2, MS // 10, 10 * MS, 8 * MS, gpu, 0, 0, 0, 0, 0, depth, 3 * MS)
    R = run(steps, L, RT_ASMADE, 36 * MS // 10, frameSeq=w, fieldNs=MS, fieldTouches=not quiet,
            readsSeq=reads, interpSeq=interp, restSeq=rest, fieldSeq=f, blocks=True)
    pr_sim.EST, pr_sim.STEP_SHARE = 'max', 'one'
    return R


def mean(v):
    return sum(v) / len(v) / 1e6 if v else 0


def line(n, R, steps=600):
    e = R['est'][len(R['est']) // 10:]
    print(f'  {n:8s} presents {R["presents"]:5d} ({R["presents"] * 600 / steps / 10:.1f} fps), shown {R["shown"]}/{R["frames"]}, '
          f'held {R["held"]}, misses {R["misses"]} (pictures {R["picMisses"]}, over the floor {R["big60"]}; '
          f'game {R["gameMisses"]}), widened {R["widens"]}, back-offs {R["backoffs"]}, strict {R["strict"]}, '
          f'lag max {R["lagMax"] / 1e6:.1f} ms, read waits {R["rw"]}, resyncs {R["resyncs"]}')
    print(f'           planned by: reads {mean([x[0] for x in e]):.2f}, own {mean([x[1] for x in e]):.2f}, '
          f'interp {mean([x[2] for x in e]):.2f}, submit {mean([x[3] for x in e]):.2f}, whole {mean([x[4] for x in e]):.2f} '
          f'(longest kept {mean([x[5] for x in e]):.2f}) ms on average; steps {R["plan"][0] / 1e6:.2f} closing / '
          f'{R["plan"][1] / 1e6:.2f} between at the end')


if __name__ == '__main__':
    # the closing step's deviation as PACE3's estimate keeps it
    t = Typ()
    for i in range(300):
        typ_note(t, W[i % len(W)], NTSC)
    dev = math.isqrt(t.var)
    print(f'closing step: mean {t.mean / 1e6:.2f} ms, deviation {dev / 1e6:.2f} ms (at the end of 300 frames); '
          f'PACE3 plans {(t.mean + dev) / 1e6:.2f}, PACE4 {(t.mean + min(dev // 2, t.mean // 4)) / 1e6:.2f}')
    devs = []
    t = Typ()
    for i in range(300):
        typ_note(t, W[i % len(W)], NTSC)
        if i >= 32:
            devs.append(math.isqrt(t.var))
    print(f'  over frames 32-299: deviation {min(devs) / 1e6:.2f}-{max(devs) / 1e6:.2f} ms, PACE3 plan '
          f'{(t.mean + min(devs)) / 1e6:.1f}-{(t.mean + max(devs)) / 1e6:.1f} ms (mean about {t.mean / 1e6:.2f})')
    print('A: rc11, by GPU, 10 s')
    for g in (24, 25, 26):
        print(f' GPU {g} ms (the GPU makes {10000 / g:.0f} in 10 s)')
        for rule in RULES:
            line(rule, go(rule, g * MS))
    print('A2: GPU 25 ms, the PowerVR back-pressure (depth 1)')
    for rule in ('pace3', 'pace4'):
        line(rule, go(rule, 25 * MS, depth=1))
    print('B: rc11 over 100 s: presents and steps at the whole period per 10 s block, the misses')
    for g in (24, 25, 26):
        print(f' GPU {g} ms')
        for rule in ('pace3', 'pace4'):
            R = go(rule, g * MS, steps=6000)
            line(rule, R, 6000)
            print('           per block (presents, strict)', R['blk'])
            print(f'           misses of the pictures: {R["small"]} under 2 ms (nothing changed), {R["widens"]} over it '
                  f'(the margin widened), {R["backoffs"]} back-offs; the latest {R["missMax"] / 1e6:.1f} ms past its period')
    print('C: the step between calling the renderer too (the rule must hold anyway), GPU 25 ms')
    for rule in ('pace3', 'pace4'):
        line(rule, go(rule, 25 * MS, quiet=False))
    print('E: the lag (a step start past its due time, ms), steps 3000-3039, GPU 25 ms; the sound leads the game by up to 120 ms')
    for rule in ('pace3', 'pace4'):
        R = go(rule, 25 * MS, steps=6000)
        print(f'  {rule}: ' + ' '.join(f'{R["lags"][k] / 1e6:.1f}/{R["lags"][k + 1] / 1e6:.1f}' for k in range(3000, 3040, 2)))
        print(f'         the longest {R["lagMax"] / 1e6:.1f} ms in 100 s (after the first second)')
    print('D: the CPU side alone (GPU 8 ms)')
    for rule in ('pace3', 'pace4'):
        line(rule, go(rule, 8 * MS))
