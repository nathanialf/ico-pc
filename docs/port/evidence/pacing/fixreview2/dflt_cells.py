# FIX-REVIEW2 (M2): the step rule at rc14's native regime
# (the v0.9.8-rc14 test log (not in the repo): ico-pc.log :639-:644, stage 6, the
# Enhanced preset at the window's 2364x1080, the PowerVR DXT-48, 120 Hz,
# the frame slots apart, the submit thread on) under Android's default
# settings: Vertical sync on, Frame rate 60 (port/game/video_options.c),
# so no vsync lock on 120 Hz and a mailbox present (window_host.c), the
# paced path not as made (pace_budget_paced_mode, pace_rt_as_made), the
# cap's gap 1e9 / 60 (pace_present_gap).  Rows:
#   rc14 as run  vsync off, uncapped: as made, one present a refresh at most
#   defaults before  the paced path's PACE_RT_BEHIND hold whatever the
#                submit thread (HOLD_FIX False)
#   defaults now the hold only with the submit thread off (HOLD_FIX True)
# The loads (tenths of a ms, rc12_load.py's shapes; typical = mean + half
# the deviation): reads mean 8.8 dev 2.8 (the 10 s line: 'a picture holds
# the renderer for 10.2 ms typically (its mean 8.8 ms and half its
# deviation of 2.8 ms)'), the interpolation 1.35 (the replays line's interp
# 1.35), the submit thread's job 8.3 (submit 2.71 + present 5.59), the GPU
# 13.0 a replay (the replays line's GPU 13.02), the game's step 5.7 a step
# (the replays line's simulation step 5.72: closing 11.0 mean dev 3.0,
# between 0.3-0.5), the present call's wait 2.5 ms with one of 14 ms every
# 13 pictures (its mean 5.59, the longest 31.8; the 'at the longest lately'
# estimate over half the 4.17 ms refresh in about 9 of 13 pictures: the
# phone's 703 of 1027 asks).  Run: python3 -I dflt_cells.py
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pr_sim
from pr_sim import run, MS, RT_ASMADE, RT_STEP
from rc12_load import seq, frame, lin

V = dict(reads=seq(88, 28), interp_mean=14, submit=seq(83, 15, 23), subPart=46 * MS // 10,
         closing=frame(110, 30), between=[x * MS // 10 for x in (3, 5, 4, 4)], gpu=130 * MS // 10)
_m = sum(V['reads']) // len(V['reads'])
V['interp'] = lin(V['interp_mean'] * MS // 10, V['reads'], _m, 0.5)
PRES = [140 * MS // 10] + [25 * MS // 10] * 12


def go(mode, gap, fix, steps=600):
    pr_sim.EST, pr_sim.STEP_SHARE = 'typ', 'half'
    pr_sim.FIX, pr_sim.SLOTS, pr_sim.GPU_EST = True, True, 'median8'
    pr_sim.GAP, pr_sim.HOLD_FIX = gap, fix
    for k in pr_sim.TRACE:
        pr_sim.TRACE[k] = 0
    L = (9 * MS // 2, MS // 10, 10 * MS, 7 * MS, V['gpu'], 0, 0, 0, 0, 0, 0, 0)
    R = run(steps, L, mode, 3 * MS, frameSeq=V['closing'], fieldNs=MS, fieldTouches=False,
            readsSeq=V['reads'], interpSeq=V['interp'], restSeq=V['submit'], fieldSeq=V['between'],
            presSeq=PRES, blocks=True, subPart=V['subPart'])
    R['trace'] = dict(pr_sim.TRACE)
    pr_sim.EST, pr_sim.STEP_SHARE, pr_sim.FIX, pr_sim.SLOTS, pr_sim.GPU_EST = 'max', 'one', False, False, 'load'
    pr_sim.GAP, pr_sim.HOLD_FIX = None, False
    return R


def line(n, R, steps=600):
    t = R['trace']
    print(f'  {n:22s} {R["presents"] * 600 / steps / 10:5.1f} fps: presents {R["presents"]}, shown {R["shown"]}/{R["frames"]}, '
          f'held {R["held"]} (behind {R["behind"]}, overrun {R["over"]}, miss {R["miss"]}), asks {t["asks"]}, '
          f'fenceBefore {t["behind"]}, misses {R["misses"]}, overFloor {R["big60"]}, strict {R["strict"]}, '
          f'backoffs {R["backoffs"]}, resyncs {R["resyncs"]}, blocks {R["blk"] if steps > 600 else "-"}')


if __name__ == '__main__':
    import statistics as st
    for k in ('reads', 'interp', 'submit', 'closing'):
        x = V[k]
        print(f'{k}: mean {st.mean(x) / 1e6:.2f} dev {st.pstdev(x) / 1e6:.2f} max {max(x) / 1e6:.2f}')
    line('rc14 as run (as made)', go(RT_ASMADE, None, False))
    line('defaults before', go(RT_STEP, 1000000000 // 60, False))
    line('defaults now', go(RT_STEP, 1000000000 // 60, True))
    line('defaults now 100 s', go(RT_STEP, 1000000000 // 60, True, 6000), 6000)
