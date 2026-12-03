# PACE3: pace_policy_test.c testStepTyp's numbers (pr_sim.py typ_note, the C
# pace_step_typ_note line for line).  Run: python3 -I typ_cells.py
import sys
sys.path.insert(0, '.')
from pr_sim import *
P = NTSC
t = Typ(); typ_note(t, 9 * MS, P)
print('one 9 ms step: mean', t.mean, 'var', t.var, 'plan', typ_ns(t))
typ_note(t, 10 * MS, P); print('then 10: mean', t.mean, 'var', t.var, 'plan', typ_ns(t))
typ_note(t, 8 * MS, P); print('then 8: mean', t.mean, 'var', t.var, 'plan', typ_ns(t))
m, v = t.mean, t.var
typ_note(t, 40 * MS, P); print('then an isolated 40 ms: left out', t.mean == m and t.var == v, 'skipped', t.skipped, 'over', t.over)
typ_note(t, 9 * MS, P); print('then 9: mean', t.mean, 'var', t.var, 'plan', typ_ns(t), 'over', t.over)
typ_note(t, 20 * MS, P); typ_note(t, 20 * MS, P); print('two of 20 ms: skipped', t.skipped, 'mean', t.mean, 'var', t.var, 'plan', typ_ns(t))
typ_note(t, 9 * MS, P, load=True); print('a loading step: skipped', t.skipped, 'mean', t.mean)
# rc10's steps: closing 8, 9, 8.5, 10, 7.5, 9.5, 8.5, 9 ms, between 0.5 ms, 30 frames
W = [8 * MS, 9 * MS, 17 * MS // 2, 10 * MS, 15 * MS // 2, 19 * MS // 2, 17 * MS // 2, 9 * MS]
a, b, both = Typ(), Typ(), Typ(); old = 0
for f in range(30):
    for x, k in ((W[f % 8], a), (MS // 2, b)):
        typ_note(k, x, P); typ_note(both, x, P); old = est(old, x)
print('rc10 30 frames: closing plan', typ_ns(a), 'mean', a.mean, 'var', a.var, '; between plan', typ_ns(b),
      'mean', b.mean, 'var', b.var, '; one kind for both: plan', typ_ns(both), 'mean', both.mean, '; the recent maximum', old)
# step_miss2 cells
D = 5 * MS
for after, between in ((0, False), (MS // 2, False), (0, True)):
    q = dict(now=0, due=D, period=P, step=19 * MS // 2, after=after, between=between, reads=10 * MS, cpu=0,
             interp=0, pic=10 * MS, pres=0, refresh=0, gpu=0, sub=0)
    print('step_miss after', after, 'between', between, '->', step_miss2(q, 0, Pipe()))
q = dict(now=0, due=D, period=P, step=19 * MS // 2, after=MS // 2, between=True, reads=10183334, cpu=0,
         interp=0, pic=10183334, pres=0, refresh=0, gpu=0, sub=0)
print('reads past the next slack by 1 ns, between ->', step_miss2(q, 0, Pipe()), 'slack', P - 19 * MS // 2 - MARGIN)
