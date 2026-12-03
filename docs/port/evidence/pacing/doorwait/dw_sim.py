# DOORWAIT: pace_loop_test.c testRenderThreadQueue's reference: rtTimerLoop
# (TEXLOCK's rt_plan_sim.py, RTHREAD-C's rtc_behind_sim.py) with a new frame's
# present queued behind the picture in progress (mode 3) and the step's part
# before its first renderer call (prefix).
exec(open('base.py').read())
QUEUED=4
def run(steps,L,mode,prefix=0,jit=False):
    stepNs,postNs,readsN,restN,gpuNs,bG,bF,bL,depth,pBase=L
    h=Hist(); refresh=8333333
    gap=refresh-refresh//16
    t=dl=cost=np=0; rStart=rRE=rFree=0; rE=wE=pE=0; rPres=0; ready=[0]*8; folded=True; made=0
    frame=presented=skipFrame=0; skipOpen=False; slow=False
    R=dict(frames=0,presents=0,shown=0,resyncs=0,held=0,over=0,behind=0,queuedHold=0,queued=0,
           rw=0,rwns=0,sw=0,swns=0,swNew=0,swNewNs=0,late=0,blocked=0)
    st={'rS':0,'rRE':0,'rF':0,'rP':0}
    def fold(a,b,c,d):
        nonlocal rE,wE,pE
        rE=est(rE,b-a); wE=est(wE,c-a); pE=est(pE,d)
    for k in range(steps):
        burst = bF<=k<bF+bL
        g = bG if burst else gpuNs
        due=dl
        first=t+prefix
        if rRE>first:
            if k>=60: R['rw']+=1; R['rwns']+=rRE-first
            t=rRE-prefix
        if k>=60 and t-due>R['late']: R['late']=t-due
        t+=stepNs
        if k%2==0: frame+=1; R['frames']+=1
        dl+=NTSC
        while True:
            newFrame = presented!=frame
            if not folded and rFree<=t:
                fold(rStart,rRE,rFree,rPres); folded=True
            if late_skip(newFrame, skipOpen and skipFrame!=frame, slow, t, dl, NTSC):
                skipOpen=True; skipFrame=frame; break
            if not newFrame:
                old = t>=dl or slow or t+cost>dl
                why = GO
                if not old and mode>=1 and wE!=0:
                    if mode==3 and rStart>t: why=QUEUED
                    else:
                        since = rStart if rFree>t else 0
                        why = further_hold(t,dl,stepNs,since,rE,wE,pE,refresh,True,mode)
                if why!=GO:
                    R['held']+=1
                    if why==OVER: R['over']+=1
                    if why==BEHIND: R['behind']+=1
                    if why==QUEUED: R['queuedHold']+=1
                if old or why!=GO:
                    t=max(t,dl); break
            if np and t<np:
                if np>=dl: t=max(t,dl); break
                t=np; continue
            start=t
            if rFree>t and mode==3 and newFrame and rStart<=t:
                # queued behind the picture in progress: no wait; its
                # estimates folded now (it ends before this one starts)
                if not folded: fold(rStart,rRE,rFree,rPres); folded=True
                if k>=60: R['queued']+=1
                t+=postNs; rStart=max(t,rFree)
            else:
                if rFree>t:
                    if k>=60:
                        R['sw']+=1; R['swns']+=rFree-t
                        if newFrame: R['swNew']+=1; R['swNewNs']+=rFree-t
                    t=rFree
                    if not folded:
                        fold(rStart,rRE,rFree,rPres); folded=True
                t+=postNs; rStart=t
            two = ready[(made-2)%8] if made>=2 else 0
            fence = two-rStart if two>rStart else 0
            prev = ready[(made-1)%8] if made>=1 else 0
            rRE=rStart+fence+readsN
            pAt=rRE+restN
            back = ready[(made-depth)%8] if depth and made>=depth else 0
            block = back-pAt if back>pAt else 0
            rFree=pAt+block
            rPres=pBase+block
            if block>0 and k>=60: R['blocked']+=1
            j = ((((made*1103515245+12345)&0xffffffff)>>8)%21-10)*MS if (jit and burst) else 0
            ready[made%8]=max(prev,rRE)+g+j
            folded=False; made+=1
            cost=t-start
            slow=slow_present(h,cost,refresh,NTSC)
            R['shown']+= 1 if newFrame else 0
            presented=frame; skipOpen=False; R['presents']+=1
            np=next_present(np,start,gap)
        if t>dl and t-dl>100*MS: R['resyncs']+=1; dl=t
    return R
def show(n,R):
    print(n,{k:R[k] for k in ('frames','presents','shown','held','queuedHold','queued','rw','sw','swNew','blocked','resyncs')},
          'rw ms',round(R['rwns']/1e6,1),'sw ms',round(R['swns']/1e6,1),'swNew ms',round(R['swNewNs']/1e6,1),'late ms',round(R['late']/1e6,2))
# regression: RTHREAD-C's numbers with mode 2 and prefix 0 must match its .out
for g in (26,20):
    L=(5*MS,MS//10,4*MS,5*MS,3*MS,g*MS,120,240,1,MS//2)
    show('stage %d holds'%g,run(600,L,2)); show('stage %d queue'%g,run(600,L,3))
for gg in (30,36,40):
    for pre in (0,2*MS,4*MS):
        L=(6*MS,MS//10,6*MS,6*MS,3*MS,gg*MS,120,240,1,MS//2)
        for jit in (False,True):
            hh=run(600,L,2,pre,jit); qq=run(600,L,3,pre,jit)
            show('gpu %d prefix %d jit %d holds'%(gg,pre//MS,jit),hh); show('gpu %d prefix %d jit %d queue'%(gg,pre//MS,jit),qq)
