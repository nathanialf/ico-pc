# PACERULE: pace_loop_test.c testStepRule's reference (pr_sim.py run(), the C
# rtTimerLoopRule line for line).  Run: python3 -I step_rule_cells.py
import sys
sys.path.insert(0, '.')
from pr_sim import *

print('cell 1: the step rule at the phone (4.5 ms step, 3 ms interpolation, 3.2 ms submit '
      'and present on the submit thread, 8 ms GPU, 120 Hz mailbox), by reads')
for r in (10, 12, 13, 15, 17):
    L = (9 * MS // 2, MS // 10, r * MS, 16 * MS // 5, 8 * MS, 0, 0, 0, 0, 0, 0, MS // 2)
    a = run(600, L, RT_HOLDS, 3 * MS); b = run(600, L, RT_STEP, 3 * MS)
    show(f' reads {r} today', a); show(f' reads {r} rule ', b)
print('cell 2: reads jump from 10 to 16 ms for 2 s (steps 240-359)')
L = (9 * MS // 2, MS // 10, 10 * MS, 16 * MS // 5, 8 * MS, 16 * MS, 16 * MS // 5, 240, 120, 0, 0, MS // 2)
show(' today', run(600, L, RT_HOLDS, 3 * MS)); show(' rule ', run(600, L, RT_STEP, 3 * MS))
print('cell 2b (not a ctest): TEXLOCK-s burst, 14 ms reads and 16 ms submit and present')
L = (9 * MS // 2, MS // 10, 10 * MS, 16 * MS // 5, 8 * MS, 14 * MS, 16 * MS, 240, 120, 0, 0, MS // 2)
show(' today', run(600, L, RT_HOLDS, 3 * MS)); show(' rule ', run(600, L, RT_STEP, 3 * MS))
print('cell 3: vsync off, uncapped, immediate (6 ms reads, 2 ms interpolation, 2 ms submit), by GPU')
for G in (9, 12, 13, 15, 17, 25):
    L = (9 * MS // 2, MS // 10, 6 * MS, 2 * MS, G * MS, 0, 0, 0, 0, 0, 0, MS // 2)
    a = run(600, L, RT_HOLDS, 2 * MS, True); b = run(600, L, RT_ASMADE, 2 * MS, True)
    print(f' GPU {G} ms: the GPU makes {600 * NTSC / (G * MS):.0f}')
    show('  today(model, no allowance)', a); show('  as made', b)
print('cell 4: vsync off, mailbox, the PowerVR back-pressure (a present returns once the GPU '
      'finished the picture before)')
for G in (20, 26, 30):
    L = (9 * MS // 2, MS // 10, 6 * MS, 2 * MS, G * MS, 0, 0, 0, 0, 0, 1, MS // 2)
    a = run(600, L, RT_HOLDS, 2 * MS); b = run(600, L, RT_ASMADE, 2 * MS)
    print(f' GPU {G} ms: the GPU makes {600 * NTSC / (G * MS):.0f}')
    show('  today', a); show('  as made', b)
