# PACE4: the typical estimates' constants against rc11's load (GPU 25 ms, 100 s)
# and the reads' jump (FIX-BACKOFF's cell 2: 10 -> 16 ms for 2 s).
# Run: python3 -I sensitivity.py
import sys, os
here = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, here)
import pr_sim, math
from pr_sim import run, MS, RT_STEP
import rc11_cells

shares = {
    'half,cap q': lambda m, v: min(math.isqrt(v) // 2, m // 4),
    'one,cap q': lambda m, v: min(math.isqrt(v), m // 4),
    'half': lambda m, v: math.isqrt(v) // 2,
    'none': lambda m, v: 0,
}
orig = pr_sim.share
for sh in (4, 3, 5):
    for cl in (2, 0):
        for sn, sf in shares.items():
            pr_sim.RT_SHIFT, pr_sim.RT_CLAMP, pr_sim.share = sh, cl, sf
            R = rc11_cells.go('pace4', 25 * MS, steps=6000)
            pr_sim.EST, pr_sim.STEP_SHARE = 'typ', 'half'
            L = (9 * MS // 2, MS // 10, 10 * MS, 16 * MS // 5, 8 * MS, 16 * MS, 16 * MS // 5, 240, 120, 0, 0, MS // 2)
            J = run(600, L, RT_STEP, 3 * MS)
            pr_sim.EST, pr_sim.STEP_SHARE = 'max', 'one'
            print(f'shift {sh} clamp {cl} share {sn:10s}: rc11 100 s presents {R["presents"]} misses {R["misses"]} '
                  f'(over the floor {R["big60"]}) back-offs {R["backoffs"]} strict {R["strict"]} lag {R["lagMax"] / 1e6:.1f}; '
                  f'jump presents {J["presents"]} misses {J["misses"]} over {J["big60"]} back-offs {J["backoffs"]} missMax {J["missMax"] / 1e6:.1f}')
pr_sim.share = orig
