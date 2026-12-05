"""Per scene sums of account.py's tables.  Usage: scene.py TSV [TSV ...]"""
import sys, csv
from collections import OrderedDict
def v(r, k):
    x = r.get(k) or ''
    return float(x) if x else 0.0
for fn in sys.argv[1:]:
    rows = list(csv.DictReader(open(fn), delimiter='\t'))
    g = OrderedDict()
    for r in rows: g.setdefault(r['scene'], []).append(r)
    print('==', fn)
    print('scene blocks presents keep own_s idleOwn_s idleBetween_s ceilrule ceilother allowpart refused halved backoff missed readw_interp_s subwait_s lc_n lc_rt_s lc_gt_s ruleheld h_reads h_sub h_fence psCPU')
    for s, rs in g.items():
        S = lambda k: sum(v(r,k) for r in rs)
        own = S('own'); n = len(rs)
        print(s, n, int(S('presents')), int(S('keep')), '%.2f' % own, '%.2f' % (10*n-own) if own else '-', '%.2f' % (sum(v(r,'idle_n')*v(r,'idle_avg') for r in rs)/1000),
              '%.2f %.2f %.2f' % (S('ceilrule'), S('ceil')-S('ceilrule'), (10*n-own)-S('ceil')) if own else '- - -',
              int(S('refused')), int(S('halved')), int(S('backoff')), int(S('missed')), '%.2f %.2f' % (S('rw_interp')/1000, S('sub_wait_ms')/1000), int(S('lc_n')), '%.2f %.2f' % (S('lc_rt')/1000, S('lc_gt')/1000), int(S('rule_held')), int(S('h_reads')), int(S('h_sub')), int(S('h_fence')), '%.1f' % (S('ps_cpu')/n))
