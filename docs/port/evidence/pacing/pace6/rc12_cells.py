# PACE5: the rule at rc12's three blocks (rc12_load.py), presents by the
# present wait the rule reads (never behind: 1 ms; always behind: 5 ms, the
# recent longest over half the 120 Hz refresh, as rc12's 5.2 / 7.6 / 4.5 ms),
# PACE4's pipe (FIX False) against the fix (FIX True: the fences at two in
# flight while the submit thread runs).  vsync off uncapped on a 120 Hz
# mailbox (pictures as made), the post 0.1 ms.  Run: python3 -I rc12_cells.py
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pr_sim
from pr_sim import run, MS, RT_ASMADE
from rc12_load import LOADS, pres_const


def go(blk, pres, fix, steps=600, depth=0, gpu=None):
    v = LOADS[blk]
    pr_sim.EST, pr_sim.STEP_SHARE = 'typ', 'half'
    pr_sim.FIX = fix
    for k in pr_sim.TRACE:
        pr_sim.TRACE[k] = 0
    L = (9 * MS // 2, MS // 10, 10 * MS, 7 * MS, gpu or v['gpu'], 0, 0, 0, 0, 0, depth, 0)
    R = run(steps, L, RT_ASMADE, 3 * MS, frameSeq=v['closing'], fieldNs=MS, fieldTouches=False,
            readsSeq=v['reads'], interpSeq=v['interp'], restSeq=v['submit'], fieldSeq=v['between'],
            presSeq=pres, blocks=True)
    R['trace'] = dict(pr_sim.TRACE)
    pr_sim.EST, pr_sim.STEP_SHARE, pr_sim.FIX = 'max', 'one', False
    return R


def mean(v):
    return sum(v) / len(v) / 1e6 if v else 0


def line(n, R, steps=600):
    e = R['est'][len(R['est']) // 10:]
    t = R['trace']
    print(f'  {n:22s} presents {R["presents"]:5d} ({R["presents"] * 600 / steps / 10:.1f} fps), shown {R["shown"]}/{R["frames"]}, '
          f'held {R["held"]} (the first test {t["first"]}, the second {t["second"]}; {t["behind"]} of {t["asks"]} asks '
          f'with the fence of the picture before), misses {R["misses"]} (pictures {R["picMisses"]}, over the floor '
          f'{R["big60"]}; game {R["gameMisses"]}), back-offs {R["backoffs"]}, lag max {R["lagMax"] / 1e6:.1f} ms')
    print(f'  {"":22s} planned by: reads {mean([x[0] for x in e]):.2f}, own {mean([x[1] for x in e]):.2f}, '
          f'interp {mean([x[2] for x in e]):.2f}, submit {mean([x[3] for x in e]):.2f} ms; steps '
          f'{R["plan"][0] / 1e6:.2f} closing / {R["plan"][1] / 1e6:.2f} between')


PHONE = {'A': 44.6, 'B': 32.6, 'C': 31.0}

if __name__ == '__main__':
    print('A-C: rc12 blocks, 10 s')
    for b in 'ABC':
        g = LOADS[b]['gpu']
        print(f' {b}: GPU span {g / 1e6:.1f} ms (the GPU makes {1e10 / g:.0f} in 10 s); the phone {PHONE[b]} fps')
        line('never behind', go(b, pres_const(10), False))
        line('always behind', go(b, pres_const(50), False))
        line('always behind, fixed', go(b, pres_const(50), True))
    print('D: 100 s, the fix, presents always behind')
    for b in 'ABC':
        R = go(b, pres_const(50), True, steps=6000)
        print(f' {b}:')
        line('fixed', R, 6000)
        print('   per block (presents, strict)', R['blk'])
    print('E: the driver\'s back-pressure (depth 1: the present waits for the GPU), B\'s load')
    line('before', go('B', pres_const(10), False, depth=1))
    line('fixed', go('B', pres_const(10), True, depth=1))
