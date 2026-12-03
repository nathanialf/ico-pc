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
# mode: 0 none, 1 TEXLOCK's plan, 2 plan + holds
def run(steps,L,mode):
    stepNs,postNs,readsN,restN,gpuNs,bG,bF,bL,depth,pBase=L
    h=Hist(); refresh=8333333
    gap=refresh-refresh//16
    t=dl=cost=np=0; rStart=rRE=rFree=rE=wE=pE=0; rPres=0; ready=[0]*8; folded=True; made=0
    frame=presented=skipFrame=0; skipOpen=False; slow=False
    R=dict(frames=0,presents=0,shown=0,resyncs=0,held=0,over=0,behind=0,rw=0,rwns=0,sw=0,swns=0,late=0,blocked=0)
    def fold():
        nonlocal rE,wE,pE
        rE=est(rE,rRE-rStart); wE=est(wE,rFree-rStart); pE=est(pE,rPres)
    for k in range(steps):
        burst = bF<=k<bF+bL
        g = bG if burst else gpuNs
        due=dl
        if rRE>t:
            if k>=60: R['rw']+=1; R['rwns']+=rRE-t
            t=rRE
        if k>=60 and t-due>R['late']: R['late']=t-due
        t+=stepNs
        if k%2==0: frame+=1; R['frames']+=1
        dl+=NTSC
        while True:
            newFrame = presented!=frame
            if not folded and rFree<=t:
                fold(); folded=True
            if late_skip(newFrame, skipOpen and skipFrame!=frame, slow, t, dl, NTSC):
                skipOpen=True; skipFrame=frame; break
            if not newFrame:
                old = t>=dl or slow or t+cost>dl
                why = GO
                if not old and mode>=1 and wE!=0:
                    since = rStart if rFree>t else 0
                    why = further_hold(t,dl,stepNs,since,rE,wE,pE,refresh,True,mode)
                if why!=GO:
                    R['held']+=1
                    if why==OVER: R['over']+=1
                    if why==BEHIND: R['behind']+=1
                if old or why!=GO:
                    t=max(t,dl); break
            if np and t<np:
                if np>=dl: t=max(t,dl); break
                t=np; continue
            start=t
            if rFree>t:
                if k>=60: R['sw']+=1; R['swns']+=rFree-t
                t=rFree
                if not folded:
                    fold(); folded=True
            t+=postNs; rStart=t
            two = ready[(made-2)%8] if made>=2 else 0
            fence = two-rStart if two>rStart else 0
            prev = ready[(made-1)%8] if made>=1 else 0
            rRE=rStart+fence+readsN
            pAt=rRE+restN
            # the present returns once the GPU finished the picture depth before
            back = ready[(made-depth)%8] if depth and made>=depth else 0
            block = back-pAt if back>pAt else 0
            rFree=pAt+block
            rPres=pBase+block
            if block>0 and k>=60: R['blocked']+=1
            ready[made%8]=max(prev,rRE)+g
            folded=False; made+=1
            cost=t-start
            slow=slow_present(h,cost,refresh,NTSC)
            R['shown']+= 1 if newFrame else 0
            presented=frame; skipOpen=False; R['presents']+=1
            np=next_present(np,start,gap)
        if t>dl and t-dl>100*MS: R['resyncs']+=1; dl=t
    return R

# the C test's cells (pace_loop_test.c testRenderThreadBehind), in its order
refresh=8333333
F=further_hold
assert F(5*MS,NTSC,6*MS,MS,MS,3*MS,0,refresh,True,2)==OVER
assert F(5*MS,NTSC,6*MS,MS,MS,3*MS,0,refresh,False,2)==GO
assert F(3*MS,NTSC,6*MS,MS,MS,3*MS,0,refresh,True,2)==GO
assert F(5*MS,NTSC,6*MS,0,MS,3*MS,refresh//2,refresh,True,2)==GO
assert F(5*MS,NTSC,6*MS,0,MS,3*MS,refresh//2+1,refresh,True,2)==BEHIND
assert F(5*MS,NTSC,6*MS,0,MS,3*MS,34*MS,refresh,False,2)==GO
assert F(5*MS,NTSC,6*MS,0,MS,3*MS,34*MS,0,True,2)==GO
assert F(10*MS,NTSC,6*MS,0,7*MS,9*MS,0,refresh,True,2)==LATE
assert F(10*MS,NTSC,6*MS,0,7*MS,9*MS,0,refresh,False,2)==LATE
print('pure cases ok')
def show(n,R):
    print(n,{k:R[k] for k in ('frames','presents','shown','held','over','behind','rw','sw','blocked','resyncs')},'rw ms',round(R['rwns']/1e6,1),'sw ms',round(R['swns']/1e6,1),'late ms',round(R['late']/1e6,2))
for L in [(3*MS,MS//10,3*MS//2,3*MS//2,3*MS,0,0,0,0,MS//2),(6*MS,MS//10,4*MS,5*MS,8*MS,0,0,0,0,MS//2),(6*MS,MS//10,8*MS,14*MS,8*MS,0,0,0,0,MS//2)]:
    p=run(600,L,1); h=run(600,L,2)
    assert h['presents']==p['presents'] and h['shown']==p['shown'] and h['rw']==p['rw'] and h['sw']==p['sw'] and h['over']==0 and h['behind']==0
    show('texlock load plan',p); show('texlock load holds',h)
L=(5*MS,MS//10,4*MS,5*MS,3*MS,0,0,0,1,MS//2)
p=run(600,L,1); h=run(600,L,2); show('light bp plan',p); show('light bp holds',h)
assert h['presents']==p['presents'] and h['blocked']==0 and h['sw']==0 and h['rw']==0 and h['shown']==h['frames']
for g in (26,20):
    L=(5*MS,MS//10,4*MS,5*MS,3*MS,g*MS,120,240,1,MS//2)
    n=run(600,L,0); p=run(600,L,1); h=run(600,L,2)
    show('stage %d none'%g,n); show('stage %d plan'%g,p); show('stage %d holds'%g,h)
    assert p['blocked']>0 and p['sw']>=20 and n['sw']>p['sw']
    assert h['sw']==0 and h['rw']==0 and h['late']<MS and h['resyncs']==0 and h['shown']==h['frames']
    assert h['behind']>0 and h['blocked']<p['blocked'] and h['presents']>=h['frames']+150
print('model cells ok')
