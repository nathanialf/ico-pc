# PACE6: the rule at rc13's loads (rc13_load.py) and rc12's native ones
# (rc12_load.py) in VKSLOTS' world (pr_sim.SLOTS: the frame slots apart),
# vsync off uncapped on a 120 Hz mailbox (pictures as made).  Rows:
#   rc13 as run   the pipe's fence of the picture before (pr_sim.FIX False:
#                 the base's submitOn never reached the rule, IcoRtPlan has
#                 no such field and window_present.c rt_ask never copied it)
#   submitOn      the fences at two in flight (FIX True)
# each with the GPU input the window reads (GPU_EST 'median8') and the GPU
# per picture uniform or alternating long / short.  Run: python3 -I rc13_cells.py
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pr_sim
from pr_sim import run, MS, RT_ASMADE
from rc13_load import LOADS, alt
import rc12_load


def go(v, fix, steps=600, gpuSeq=None, pres=50, slots=True, est='median8', gpu=None):
    pr_sim.EST, pr_sim.STEP_SHARE = 'typ', 'half'
    pr_sim.FIX, pr_sim.SLOTS, pr_sim.GPU_EST = fix, slots, est
    for k in pr_sim.TRACE:
        pr_sim.TRACE[k] = 0
    L = (9 * MS // 2, MS // 10, 10 * MS, 7 * MS, gpu or v['gpu'], 0, 0, 0, 0, 0, 0, 0)
    R = run(steps, L, RT_ASMADE, 3 * MS, frameSeq=v['closing'], fieldNs=MS, fieldTouches=False,
            readsSeq=v['reads'], interpSeq=v['interp'], restSeq=v['submit'], fieldSeq=v['between'],
            presSeq=[pres * MS // 10] * 61, blocks=True, gpuSeq=gpuSeq, subPart=v.get('subPart', 0))
    R['trace'] = dict(pr_sim.TRACE)
    pr_sim.EST, pr_sim.STEP_SHARE, pr_sim.FIX, pr_sim.SLOTS, pr_sim.GPU_EST = 'max', 'one', False, False, 'load'
    return R


def line(n, R, steps=600):
    t = R['trace']
    busy = R.get('gpuBusy', 0) / (steps * 16683333)
    print(f'  {n:34s} {R["presents"] * 600 / steps / 10:5.1f} fps ({R["presents"]}), held {R["held"]} '
          f'(first {t["first"]}, second {t["second"]}; fence before {t["behind"]} of {t["asks"]}), '
          f'misses {R["misses"]} (pictures {R["picMisses"]}, over the floor {R["big60"]}), back-offs {R["backoffs"]}, '
          f'lag max {R["lagMax"] / 1e6:.1f} ms, GPU busy {busy * 100:.0f} %')


PHONE = {'O': 45.6, 'E': 45.5, 'X': 34.3}
if __name__ == '__main__':
    for b in 'OEX':
        v = LOADS[b]
        g = v['gpu']
        print(f'{b}: GPU {g / 1e6:.1f} ms a picture (makes {1e10 / g:.0f} in 10 s); the phone {PHONE[b]} fps')
        for gname, gs in (('uniform', None), ('alternating', alt(2 * g // 100000 - 86, 86) if b == 'O' else None)):
            if gs is None and gname != 'uniform':
                continue
            line(f'{gname}, rc13 as run', go(v, False, gpuSeq=gs))
            line(f'{gname}, submitOn', go(v, True, gpuSeq=gs))
    print('O: 100 s, submitOn')
    for gname, gs in (('uniform', None), ('alternating', alt(210, 86))):
        R = go(LOADS['O'], True, steps=6000, gpuSeq=gs)
        line(gname, R, 6000)
        print('   per block', R['blk'])
    print('rc12 native (2364x1080), VKSLOTS world, submitOn')
    for b in 'ABC':
        v = dict(rc12_load.LOADS[b]); v['subPart'] = 46 * MS // 10
        line(f'{b} GPU {v["gpu"] / 1e6:.1f}, as run', go(v, False))
        line(f'{b} GPU {v["gpu"] / 1e6:.1f}, submitOn', go(v, True))
