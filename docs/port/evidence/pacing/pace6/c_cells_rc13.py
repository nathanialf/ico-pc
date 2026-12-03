# PACE6: every number pace_loop_test.c testRc13 CHECKs, the C loop's
# reference (pr_sim.py with SLOTS, gpuSeq, GPU_EST 'median8'), and the
# tables it embeds.  Run: python3 -I c_cells_rc13.py
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import rc13_cells as c
import rc12_load
from rc13_load import LOADS, alt
from pr_sim import MS

T = lambda xs: [x * 10 // MS for x in xs]
for b in 'OEX':
    v = LOADS[b]
    print(f'{b} closing tenths {T(v["closing"])} between {T(v["between"])}')


def cell(n, v, fix, steps=600, gpuSeq=None):
    R = c.go(v, fix, steps=steps, gpuSeq=gpuSeq)
    t = R['trace']
    print(f'  {n}: presents {R["presents"]}, held {R["held"]}, asks {t["asks"]}, byNext {t["first"]}, '
          f'byAfter {t["second"]}, fenceBefore {t["behind"]}, misses {R["misses"]}, pictures {R["picMisses"]}, '
          f'overFloor {R["big60"]}, strict {R["strict"]}, backoffs {R["backoffs"]}, lateMax {R["late"]}, '
          f'missMax {R["missMax"]}, shown {R["shown"]}/{R["frames"]}, resyncs {R["resyncs"]}, overrun {R["over"]}' +
          (f', blocks {R["blk"]}' if steps > 600 else ''))


for b in 'OEX':
    v = LOADS[b]
    cell(f'{b} as run', v, False)
    cell(f'{b} now', v, True)
O = LOADS['O']
cell('O alternating as run', O, False, gpuSeq=alt(210, 86))
cell('O alternating now', O, True, gpuSeq=alt(210, 86))
cell('O 100 s now', O, True, steps=6000)
for b in 'ABC':
    v = dict(rc12_load.LOADS[b]); v['subPart'] = 46 * MS // 10
    cell(f'rc12 {b} as run', v, False)
    cell(f'rc12 {b} now', v, True)
