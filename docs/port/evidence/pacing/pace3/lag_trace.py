# PACE3: the lag (a step's start past its due time) step by step, steps
# 300-339, at rc10's load (GPU 25 ms) and the CPU side alone (GPU 8 ms, the
# closing step 9.5 ms, reads 12 ms): the rule by the frame's shape against
# the alternative (the closing step late by up to a field).  Run: python3 -I lag_trace.py
import sys
sys.path.insert(0, '.')
from rc10_cells import go, W
from pr_sim import MS
for what, kw in (('rc10, GPU 25 ms', dict(reads=12 * MS, gpu=25 * MS)),
                 ('CPU side, W 9.5 ms, reads 12 ms', dict(reads=12 * MS, gpu=8 * MS, frameSeq=[19 * MS // 2]))):
    for rule in ('shape', 'fieldlag'):
        R = go(rule, **kw)
        print(f'{what}, {rule}: lag ms (closing step, step between) ' +
              ' '.join(f'{R["lags"][k] / 1e6:.1f}/{R["lags"][k + 1] / 1e6:.1f}' for k in range(300, 340, 2)))
