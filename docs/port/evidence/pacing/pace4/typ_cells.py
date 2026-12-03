# PACE4: pace_policy_test.c's numbers for the typical times (testStepTyp's
# PACE3 sequence re-run with the deviation's share; testRtTyp: a picture's
# typical time, a spike, two in a row, the decay, rc11's reads), pr_sim.py's
# typ_note / rt_typ_note, the C line for line.  Run: python3 -I typ_cells.py
import sys, os, math
here = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, here)
import pr_sim
from pr_sim import *
pr_sim.STEP_SHARE = 'half'
P = NTSC
print('share: mean 9 ms var 4 ms^2 ->', share(9 * MS, 4 * MS * MS), '; mean 4 ms var 9 ms^2 ->', share(4 * MS, 9 * MS * MS))
print('testStepTyp (PACE3 sequence), the plans with the share:')
t = Typ(); typ_note(t, 9 * MS, P); print(' 9: plan', typ_ns(t))
typ_note(t, 10 * MS, P); print(' then 10: plan', typ_ns(t), 'mean', t.mean, 'var', t.var)
typ_note(t, 8 * MS, P); print(' then 8: plan', typ_ns(t))
typ_note(t, 40 * MS, P); typ_note(t, 9 * MS, P); print(' 40 left out, 9: plan', typ_ns(t))
typ_note(t, 20 * MS, P); typ_note(t, 20 * MS, P); print(' two 20: plan', typ_ns(t), 'mean', t.mean, 'dev', math.isqrt(t.var), '(one deviation:', t.mean + math.isqrt(t.var), ')')
W = [8 * MS, 9 * MS, 17 * MS // 2, 10 * MS, 15 * MS // 2, 19 * MS // 2, 17 * MS // 2, 9 * MS]
a, b, both = Typ(), Typ(), Typ()
for f in range(30):
    for x, k in ((W[f % 8], a), (MS // 2, b)):
        typ_note(k, x, P); typ_note(both, x, P)
print(' rc10 30 frames: closing plan', typ_ns(a), 'between', typ_ns(b), 'both', typ_ns(both), 'mean', both.mean)
# the rare long closing step: 9 ms steps, one of 15 ms
t = Typ()
for i in range(40):
    typ_note(t, 9 * MS, P)
p0 = typ_ns(t)
typ_note(t, 15 * MS, P)
p1 = typ_ns(t); d1 = math.isqrt(t.var)
typ_note(t, 9 * MS, P)
p2 = typ_ns(t)
for i in range(15):
    typ_note(t, 9 * MS, P)
p3 = typ_ns(t)
print(' a 15 ms closing step among 9 ms ones: plan', p0, '->', p1, f'(mean {t.mean}; deviation {d1}, one deviation would plan', 9 * MS + 6 * MS // 8 + d1, ') ->', p2, '; 16 steps later', p3)
# a run of long ones: the quarter's cap
t = Typ()
for i in range(8):
    typ_note(t, 6 * MS, P); typ_note(t, 16 * MS, P)
print(' 6 / 16 ms in turn, 16 steps: mean', t.mean, 'dev', math.isqrt(t.var), 'plan', typ_ns(t), '(cap a quarter of the mean', t.mean // 4, ')')

print('testRtTyp:')
t = RtTyp(); rt_typ_note(t, 10 * MS); print(' 10: mean', t.mean, 'var', t.var, 'plan', rt_typ_ns(t))
rt_typ_note(t, 12 * MS); print(' then 12: mean', t.mean, 'var', t.var, 'plan', rt_typ_ns(t))
rt_typ_note(t, 8 * MS); print(' then 8: mean', t.mean, 'var', t.var, 'plan', rt_typ_ns(t), 'dev', math.isqrt(t.var))
# a spike: 100 ms, counted at twice the mean
m0, v0, p0 = t.mean, t.var, rt_typ_ns(t)
rt_typ_note(t, 100 * MS); print(' then a 100 ms spike: mean', t.mean, 'var', t.var, 'plan', rt_typ_ns(t), 'over', t.over, '(no clamp would plan',
                                 end=' ')
u = RtTyp(); u.mean, u.var, u.n = m0, v0, 3; pr_sim.RT_CLAMP = 0; rt_typ_note(u, 100 * MS); pr_sim.RT_CLAMP = 2; print(rt_typ_ns(u), '; the recent maximum 100000000)')
rt_typ_note(t, 10 * MS); print(' then 10: mean', t.mean, 'var', t.var, 'plan', rt_typ_ns(t), 'over', t.over)
# the decay: 60 pictures of 10 ms after the spike
for i in range(59):
    rt_typ_note(t, 10 * MS)
print(' then 59 more of 10 ms (60 after the spike): mean', t.mean, 'var', t.var, 'plan', rt_typ_ns(t))
# two in a row over twice the mean: the scene's time
t = RtTyp()
for i in range(10):
    rt_typ_note(t, 10 * MS)
rt_typ_note(t, 30 * MS); m1 = t.mean
rt_typ_note(t, 30 * MS); print(' 10 x 10 ms, then 30, 30: mean after the first', m1, 'after the second', t.mean, 'var', t.var, 'plan', rt_typ_ns(t), 'over', t.over)
# zero counts (no interpolation), and the way back
t = RtTyp()
rt_typ_note(t, 0); rt_typ_note(t, 0); rt_typ_note(t, 4 * MS); m1 = t.mean; rt_typ_note(t, 4 * MS)
print(' 0, 0, 4, 4 ms: n', t.n, 'mean after the first 4', m1, 'after the second', t.mean, 'var', t.var, 'plan', rt_typ_ns(t))
# the stall: counted at 250 ms at most (two in a row)
t = RtTyp(); rt_typ_note(t, 10 * MS); rt_typ_note(t, 900 * MS); rt_typ_note(t, 900 * MS)
print(' 10, 900, 900 ms: mean', t.mean, 'var', t.var, 'plan', rt_typ_ns(t))
# rc11's reads, 300 pictures of rc11_load's table, against the recent maximum
from rc11_load import READS
t = RtTyp(); old = 0; hi = 0; lo = 1 << 62; ohi = 0; olo = 1 << 62
for i in range(300):
    rt_typ_note(t, READS[i % 61]); old = est(old, READS[i % 61])
    if i >= 60:
        hi = max(hi, rt_typ_ns(t)); lo = min(lo, rt_typ_ns(t)); ohi = max(ohi, old); olo = min(olo, old)
print(' rc11 reads, 300 pictures: mean', t.mean, 'dev', math.isqrt(t.var), 'plan', rt_typ_ns(t), f'(pictures 60-299: {lo}-{hi}); the recent maximum',
      old, f'({olo}-{ohi})')
