# PACE6: rc13's blocks (the v0.9.8-rc13 test log (not in the repo): ico-pc.log) as
# per-picture loads, PACE5's shapes (rc12_load.py: seq, frame, lin).  The
# means are chosen so the typical times (mean + half the deviation) are the
# clauses' asks' means:
#   O :572-:579 the Original preset, scene 512x448, stage 6: reads 10.3 typ
#       (9.1 its own, 2.6 the interpolation; the replays line: interp 2.19,
#       wait 0.92, acquire 0.07, upload 1.05, walk 4.27, bind 0.19: 8.7
#       mean), the submit thread 7.2 a picture (submit 4.6, present 2.6),
#       the game's step 3.4 ms (planned 3.6 closing, 0.8 between), the GPU
#       14.76 ms a replay on average (the asks' median-of-8 mean 13.4; the
#       window line's 1.9 is the last 8's median at the block's end, the
#       loading pictures after it: :588-:615 GPU 1.7-4.4), 45.6 fps
#   E :977-:981 the Enhanced preset at the window's 1x (scene 848x448):
#       reads 9.7 typ (8.8, 3.0), submit 6.9 (4.3 + 2.6), closing 6.3 mean
#       dev 2.5, between 0.4, GPU 14.64 mean (asks 13.6), 45.5 fps
#   X :909-:913 the Enhanced preset at 2x (1696x896) for part of the
#       block: reads 10.2 typ (9.1, 3.3), submit 6.9 (4.5 + 2.4), closing
#       9.4 mean dev 1.4, GPU 17.77 mean (asks 18.3), 34.3 fps
# rc12's native blocks (2364x1080, the brief's 19-25 ms) are rc12_load.py's.
MS = 1000000
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from rc12_load import seq, frame, lin

LOADS = {
    'O': dict(reads=seq(78, 26), interp_mean=22, submit=seq(72, 15, 23), subPart=46 * MS // 10,
              closing=frame(34, 8), between=[x * MS // 10 for x in (5, 8, 6, 10)], gpu=148 * MS // 10),
    'E': dict(reads=seq(76, 24), interp_mean=25, submit=seq(69, 15, 23), subPart=43 * MS // 10,
              closing=frame(63, 25), between=[x * MS // 10 for x in (3, 5, 4, 4)], gpu=146 * MS // 10),
    'X': dict(reads=seq(79, 25), interp_mean=29, submit=seq(69, 15, 23), subPart=45 * MS // 10,
              closing=frame(94, 14), between=[x * MS // 10 for x in (3, 5, 4, 4)], gpu=178 * MS // 10),
}
for k, v in LOADS.items():
    r = v['reads']
    m = sum(r) // len(r)
    v['interp'] = lin(v['interp_mean'] * MS // 10, r, m, 0.5)


def alt(long_t, short_t):
    """the GPU's time by the picture's parity (the slow replay lines :768-:779:
    21.2 / 8.2 / 21.1 / 8.1 ms on consecutive replays), tenths of a ms"""
    return [long_t * MS // 10, short_t * MS // 10]
