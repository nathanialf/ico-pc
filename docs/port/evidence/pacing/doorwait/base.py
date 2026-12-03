# RTHREAD-C: pace_loop_test.c testRenderThreadBehind's reference (rtTimerLoop with
# the driver's back-pressure and pace_rt_further_hold), extending TEXLOCK's rt_plan_sim.py
# The render thread's further-present plan with a present that waits for the
# GPU (RTHREAD-C): a port of pace_loop_test.c rtTimerLoop (TEXLOCK's
# rt_plan_sim.py) plus the driver's back-pressure: a picture's present
# returns once the GPU has finished the picture before it (depth 1: the
# PowerVR log, fence 0.0 and present 34 ms) and the holds of
# pace_rt_further_hold (OVERRUN, BEHIND).
import sys
MS=1000000; NTSC=16683333
def est(e,s): return s if s>=e else e-(e-s)//8
def busy_left(now,since,e):
    if since==0: return 0
    if now<since: return e
    d=now-since; return e-d if d<e else 0
def further_late(now,dl,step,left,reads,pic):
    p=now+left; return p+reads>dl or p+pic>dl+step
GO,LATE,OVER,BEHIND=0,1,2,3
def further_hold(now,dl,step,since,reads,pic,pres,refresh,paced,mode):
    if paced and mode>=2:
        if since!=0 and now>=since and now-since>=pic: return OVER
        if refresh!=0 and pres*2>=refresh: return BEHIND
    return LATE if further_late(now,dl,step,busy_left(now,since,pic),reads,pic) else GO
def median(c):
    v=sorted(c); n=len(v)
    if n==0: return 0
    return v[n//2] if n%2 else v[n//2-1]//2+v[n//2]//2
class Hist:
    def __init__(s): s.c=[0]*8; s.n=0; s.nx=0; s.over=0; s.slow=False
def slow_present(h,cost,refresh,period):
    thr=max(refresh,period)+period//2
    h.c[h.nx]=cost; h.nx=(h.nx+1)%8; h.n=min(h.n+1,8)
    med=median(h.c[:h.n])
    if h.slow:
        if med< thr//10*8: h.slow=False; h.over=0
    elif med>thr:
        h.over+=1
        if h.over>=3: h.slow=True
    else: h.over=0
    return h.slow
def late_skip(newFrame,skippedLast,slow,now,dl,period):
    if now<dl or not newFrame or skippedLast: return 0
    if now-dl>=period: return 1
    return 2 if slow else 0
def next_present(np,start,gap):
    n=np+gap
    if np==0 or start>n: return start+gap
    return n
# L: step, post, reads, rest, gpu, burstGpu, burstFrom, burstLen, depth, presentBase
