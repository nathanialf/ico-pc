# PACE6: the Original preset's load (rc13_load.py O) with the submitOn fix,
# the GPU's real time per picture against the input the pipe reads: if the
# timestamps' 14.8 ms overstated the GPU's work (idle inside the span), the
# pipe's 14.8 holds where the GPU would have made more.  Run: python3 -I overstate.py
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import rc13_cells as c
from rc13_load import LOADS
from pr_sim import MS
v = LOADS['O']
for w in (2, 8, 14.8):
    c.line(f'GPU {w} ms, pipe reads 14.8', c.go(v, True, gpuSeq=[int(w * MS)], est='load'))
    c.line(f'GPU {w} ms, pipe reads its records', c.go(v, True, gpuSeq=[int(w * MS)]))
