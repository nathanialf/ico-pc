# SUBMITTHREAD: pace_loop_test.c testSubmitThread's reference.  RTHREAD-C's
# rtTimerLoop port (base.py: its first 61 lines, the pace functions) with
# the submit thread: a picture's job on the render thread ends with its
# reads (the walk); its end, submit and present (rest) run on the submit
# thread from there; the render thread's next picture makes no graphics
# call for its first interp ns (the interpolation), then waits for the
# submit thread to be idle and for the fence of the picture two before;
# the present estimate folded at a job's end is the submit thread's last
# finished present (the picture before).  interp 0: today's model, line for
# line (rtc_behind_sim.py run()).
import sys
sys.path.insert(0, '.')
from base import *

def run(steps, L, mode, interp=0):
    stepNs,postNs,readsN,restN,gpuNs,bG,bF,bL,depth,pBase=L
    h=Hist(); refresh=8333333
    gap=refresh-refresh//16
    t=dl=cost=np=0; rStart=rRE=rFree=rE=wE=pE=0; rPres=0; ready=[0]*8; folded=True; made=0
    sFree=0; sPres=0
    frame=presented=skipFrame=0; skipOpen=False; slow=False
    R=dict(frames=0,presents=0,shown=0,resyncs=0,held=0,over=0,behind=0,rw=0,rwns=0,sw=0,swns=0,late=0,blocked=0,subw=0,subwns=0)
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
            prev = ready[(made-1)%8] if made>=1 else 0
            back = ready[(made-depth)%8] if depth and made>=depth else 0
            if interp == 0:
                fence = two-rStart if two>rStart else 0
                rRE=rStart+fence+readsN
                pAt=rRE+restN
                block = back-pAt if back>pAt else 0
                rFree=pAt+block
                rPres=pBase+block
            else:
                at=rStart+interp
                if sFree>at:
                    if k>=60: R['subw']+=1; R['subwns']+=sFree-at
                    at=sFree
                if two>at: at=two
                rRE=at+(readsN-interp)
                rFree=rRE
                pAt=rRE+restN
                block = back-pAt if back>pAt else 0
                sFree=pAt+block
                rPres=sPres            # the submit thread's last finished present
                sPres=pBase+block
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

def show(n,R):
    print(n,{k:R[k] for k in ('frames','presents','shown','held','over','behind','rw','sw','subw','blocked','resyncs')},'rw ms',round(R['rwns']/1e6,1),'sw ms',round(R['swns']/1e6,1),'subw ms',round(R['subwns']/1e6,1),'late ms',round(R['late']/1e6,2))

if __name__ == '__main__':
    # pace_loop_test.c testSubmitThread's three cells (RT_HOLDS = mode 2)
    L=(9*MS//2,MS//10,10*MS,8*MS,8*MS,0,0,0,0,MS//2)
    off=run(600,L,2); on=run(600,L,2,3*MS)
    show('cell 1 (8 ms submit and present) on the render thread',off)
    show('cell 1 on the submit thread',on)
    assert off['shown']==off['frames'] and off['presents']<=off['frames']+5
    assert on['shown']==on['frames'] and on['presents']+10>=2*on['frames']
    assert on['rw']==0 and on['sw']==0 and on['subw']==0 and on['resyncs']==0 and on['late']<MS
    assert off['rw']==0 and off['sw']==0 and off['late']<MS
    L=(9*MS//2,MS//10,10*MS,4*MS,8*MS,0,0,0,0,MS//2)
    off=run(600,L,2); on=run(600,L,2,3*MS)
    show('cell 2 (4 ms) on the render thread',off); show('cell 2 on the submit thread',on)
    assert off['presents']+10>=2*off['frames'] and on['presents']+10>=2*on['frames']
    assert on['rw']==0 and on['sw']==0 and on['late']<MS
    L=(5*MS,MS//10,4*MS,5*MS,3*MS,26*MS,120,240,1,MS//2)
    on=run(600,L,2,2*MS)
    show('cell 3 (a 26 ms GPU stage, back-pressure) on the submit thread',on)
    assert on['sw']==0 and on['rw']==0 and on['late']<MS and on['resyncs']==0
    assert on['shown']==on['frames'] and on['behind']>0 and on['presents']>=on['frames']+150
    # today's model unchanged by the edit (interp 0 = rtc_behind_sim.py run())
    show('cell 3 on the render thread (RTHREAD-C stage 26 holds)',run(600,L,2))
    print('testSubmitThread cells ok')
