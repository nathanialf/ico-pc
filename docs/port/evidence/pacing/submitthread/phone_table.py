# SUBMITTHREAD: the model (st_sim.py) at the rc7 phone's numbers: presents in 10 s
# for 300 frames, today (submit and present on the render thread) and with the
# submit thread, by step, reads (holds) and submit+present (takes - holds); GPU 8 ms
# (under a refresh), no back-pressure, the holds on (RT_HOLDS)
import sys
sys.path.insert(0, '.')
from st_sim import run, MS
print('step reads rest interp | today presents held | split presents held')
for step in (4.5, 5.0, 5.5, 6.0):
    for reads, rest in ((10.3, 3.1), (11.5, 3.8), (11.5, 5.5), (13.9, 5.4)):
        L=(int(step*MS),MS//10,int(reads*MS),int(rest*MS),8*MS,0,0,0,0,MS//2)
        a=run(600,L,2); b=run(600,L,2,int(3.2*MS))
        print(f'{step:4.1f} {reads:5.1f} {rest:4.1f} 3.2 | {a["presents"]:4d} {a["held"]:4d} | {b["presents"]:4d} {b["held"]:4d}')
