"""Per block of account.py's table: the GPU idle (10 s less the pictures' own GPU time)
split by the ledger, with the render and game threads' figures.  Usage: blocks.py TSV"""
import sys, csv
rows = list(csv.DictReader(open(sys.argv[1]), delimiter='\t'))
def v(r, k):
    x = r.get(k) or ''
    return float(x) if x else 0.0
print('per block: line scene shown keep idle=10-own ceilrule ceilother allowpart(idle-ceil) meanG psCPU rtCPU subms subwait_s readw_s rw_interp rw_fence rw_walk lc_n lc_rt lc_gt alone over12 backoff missed')
for r in rows:
    own = v(r,'own'); idle = 10-own if own else None
    if idle is None:
        print(r['line'], r['scene'], r['shown'], r['keep'], 'idle(from GPU-between) %.2f' % (v(r,'idle_n')*v(r,'idle_avg')/1000), 'psCPU', r['ps_cpu'], 'sub', r['sub_ms'], 'subwait %.2f' % (v(r,'sub_wait_ms')/1000), 'readw %.2f' % (v(r,'readw_ms')/1000), 'interp %.2f fence %.2f walk %.2f' % (v(r,'rw_interp')/1000, v(r,'rw_fence')/1000, v(r,'rw_walk')/1000), 'lc', r['lc_n'], r['lc_rt'], r['lc_gt'], 'backoff', r['backoff'])
        continue
    print(r['line'], r['scene'], r['shown'], r['keep'], '%.2f %.2f %.2f %.2f %.1f' % (idle, v(r,'ceilrule'), v(r,'ceil')-v(r,'ceilrule'), idle-v(r,'ceil'), 1000*own/(v(r,'owncount') or v(r,'presents'))), r['ps_cpu'], r['rt_cpu'], r['sub_ms'], '%.2f %.2f %.2f %.2f %.2f' % (v(r,'sub_wait_ms')/1000, v(r,'readw_ms')/1000, v(r,'rw_interp')/1000, v(r,'rw_fence')/1000, v(r,'rw_walk')/1000), r['lc_n'], r['lc_rt'], r['lc_gt'], r['alone'], r['over12'], r['backoff'], r['missed'])
