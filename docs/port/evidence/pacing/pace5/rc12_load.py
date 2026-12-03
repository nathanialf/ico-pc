# PACE5: rc12's three stage-6 blocks (the v0.9.8-rc12 test log (not in the repo):
# ico-pc.log :595-:601, :648-:654, :769-:772) as per-picture sequences, the
# same pseudo-random shape as PACE4's rc11_load.py (_table(1), 61 pictures).
# The means are chosen so the typical times the model's estimates reach
# (mean + half the deviation, pace_rt_typ_ns) are the clause's:
#   A :601  own reads 12.4 typ, interp 5.4, submit 7.8, closing 9.9 (mean
#           9.0, dev 1.7), between 1.1; GPU span 22.4; present 5.2 at the
#           longest lately (replays: mean 3.92, longest 31.7); 44.6 fps
#   B :654  own reads 8.6 typ, interp 3.2, submit 7.7, closing 9.2 (mean
#           8.2, dev 2.0), between 0.6; GPU span 21.7; present 7.6 at the
#           longest lately (replays: mean 2.23, longest 22.8; slow replay
#           lines 3.9, 7.6, 19.8); 32.6 fps
#   C :772  own reads 10.0 typ, interp 2.8, submit 8.2, closing 7.9 (mean
#           6.5, dev 2.8), between 0.3; GPU span 29.5; present 4.5 at the
#           longest lately (replays: mean 2.53); 31.0 fps
MS = 1000000
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from rc11_load import _table

_Z = _table(1)


# PACE5: rc11's two tables (rc11_load.py READS_T, REST_T: 100 + round(Z
# 25) and 80 + round(Z' 15), tenths of a ms) scaled in integers, the C's
# arithmetic (pace_loop_test.c testRc12: the division truncated toward
# zero): reads mean + (READS_T - 100) dev / 25, the submit mean + (REST_T -
# 80) dev / 15
from rc11_load import READS_T, REST_T


def _tdiv(a, b):
    q = abs(a) // b
    return q if a >= 0 else -q


def seq(mean_t, dev_t, shift=0):
    """tenths of a ms -> ns, 61 pictures: shift 0 the reads' table, 23 the submit's"""
    if shift == 0:
        t = [mean_t + _tdiv((x - 100) * dev_t, 25) for x in READS_T]
    else:
        t = [mean_t + _tdiv((x - 80) * dev_t, 15) for x in REST_T]
    return [max(1, v) * MS // 10 for v in t]


def lin(base, src, mean, k):
    """base + k (src - mean), ns"""
    return [max(MS // 10, base + int((x - mean) * k)) for x in src]


def frame(mean_t, dev_t):
    return [max(5, mean_t + int(round(_Z[(i * 7 + 3) % 61] * dev_t))) * MS // 10 for i in range(16)]


LOADS = {
    # own reads, interp, submit, closing, between, GPU span
    'A': dict(reads=seq(110, 28), interp_mean=48, submit=seq(70, 15, 23),
              closing=frame(90, 17), between=[x * MS // 10 for x in (6, 14, 8, 12)], gpu=224 * MS // 10),
    'B': dict(reads=seq(76, 22), interp_mean=28, submit=seq(69, 15, 23),
              closing=frame(82, 20), between=[x * MS // 10 for x in (3, 7, 4, 6)], gpu=217 * MS // 10),
    'C': dict(reads=seq(88, 25), interp_mean=25, submit=seq(73, 18, 23),
              closing=frame(65, 28), between=[x * MS // 10 for x in (2, 3, 2, 4)], gpu=295 * MS // 10),
}
for k, v in LOADS.items():
    r = v['reads']
    m = sum(r) // len(r)
    v['interp'] = lin(v['interp_mean'] * MS // 10, r, m, 0.5)


def pres_const(ms_t):
    return [ms_t * MS // 10] * 61


if __name__ == '__main__':
    def st(x):
        m = sum(x) / len(x)
        return f'mean {m / 1e6:.2f} dev {(sum((y - m) ** 2 for y in x) / len(x)) ** 0.5 / 1e6:.2f} max {max(x) / 1e6:.2f}'
    for k, v in LOADS.items():
        print(k, 'reads', st(v['reads']), '| interp', st(v['interp']), '| submit', st(v['submit']),
              '| closing', st(v['closing']), '| between', st(v['between']), '| GPU', v['gpu'] / 1e6)
