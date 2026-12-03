# FIX-REVIEW2: PACE6's pr_sim.py with the present gap given (GAP: None the
# 120 Hz mailbox's one a refresh, else the cap's gap, pace_present_gap: 60
# on a 120 Hz mailbox gives 1e9 / 60) and HOLD_FIX: the paced path's
# PACE_RT_BEHIND hold only with the submit thread off (pace_policy.c
# pace_rt_further_trace).  GAP None and HOLD_FIX False are PACE6's exactly.
# PACE6: PACE5's pr_sim.py with the frame slots apart (SLOTS: VKSLOTS'
# render thread waits for the submit thread only for the picture two
# before's job, the submit thread runs the jobs one after another, and the
# window's pipe gets the submit thread's job 0 with submitOn true:
# render_thread.c ico_render_thread_plan), the GPU's time per picture
# (gpuSeq, cycled by the picture's number; the GPU starts a picture once
# the submit thread has run subPart of its job), and the GPU input the
# window's pipe reads (GPU_EST 'load': the load's constant, PACE5's;
# 'median8': window_host.c perf_drain, the median of the last 8 records,
# each two pictures late).  With SLOTS False, gpuSeq None and GPU_EST
# 'load' the model is PACE5's exactly.
# PACE5: PACE4's pr_sim.py with a per-picture present wait (presSeq, cycled
# by the picture's number: the present call's wait the rule's PACE_RT_BEHIND
# reads, its recent longest; the time itself is in the submit thread's job,
# restSeq), the refusing test counted (TRACE: 'first' readsEnd > due +
# slack, 'second' startB past the step after's slack; 'behind' the asks
# that predicted the fence of the picture before) and FIX: with the submit
# thread on (the submit job's estimate not 0) the pipe predicts the slot
# fences at two in flight whatever the present waited (pace_policy.c
# pace_rt_pipe_behind): the present's wait is the submit thread's, inside
# submitFreeNs.  FIX False is PACE4's model exactly.
# PACE4: PACE3's pr_sim.py with the typical estimates (EST 'typ': the
# render thread's reads, its whole job, its own reads, its interpolation and
# the submit thread's job as a decaying mean, a sixteenth a picture, plus
# half its deviation, at most a quarter of the mean, a sample counted at
# twice the mean at most: pace_policy.c pace_rt_typ_note / pace_rt_typ_ns;
# the overrun hold by the recent maximum of the whole job as before; EST
# 'max' PACE3's recent maximum for all), the step kinds' typical time
# (STEP_SHARE 'half': the mean plus half the deviation, at most a quarter
# of the mean; 'one' PACE3's mean plus one deviation), and per-picture
# loads (readsSeq, interpSeq, restSeq cycled by the picture's number;
# fieldSeq the step between's times cycled by the frame).  The typical
# estimates only in the window's rule (mode RT_STEP / RT_ASMADE); the rules
# before (RT_PLAN, RT_HOLDS) keep the recent maximum they ran with.  With
# EST 'max' and STEP_SHARE 'one' the model is PACE3's exactly.
# PACE3: FIX-BACKOFF's pr_sim.py with the game's frame shape (the step that
# closes a frame carries the game's work, frameSeq cycling; the step between
# frames fieldNs, fieldTouches: whether it calls the renderer, rc10's does
# not), the step's typical time per class (pace_policy.c pace_step_typ_note:
# a decaying mean and one deviation, an isolated step over the period left
# out) and the rule by the frame's shape (SHAPE: each step planned by its
# own class, the step after the next behind the new frame's own picture only
# when the next one closes a frame).  RULE 'new' with SHAPE False is
# FIX-BACKOFF's model exactly.  VARIANT (exploration, no C): 'strict' the
# brief's frame rule (the step closing a frame never started late),
# 'fieldlag' the alternative (that step may start late by a field less the
# margin; misses counted at the frame's end).
# FIX-BACKOFF: FIX-HANDOVER's pr_sim.py with the proportionate back-off
# (pace_policy.c pace_step_est_note: the floor, the widened margin, the
# third miss's strict plan; pace_step_by_pictures's floor) beside the rule
# before it (RULE = 'handover'), reads spikes and slow game steps at given
# steps, and per-10 s-block counts.
# PACERULE: pace_loop_test.c rtTimerLoopRule's reference.  A port of
# rtTimerLoopSplit (SUBMITTHREAD's st_sim.py, with the burst's reads and
# rest that st_sim.py left out) plus the step-deadline rule
# (pace_rt_step_miss), the step's estimate with its back-off
# (PaceStepEst), the vsync-off "as made" mode (no BEHIND hold, no
# allowance: the model never had the allowance), the immediate gap (vsync
# off, no mailbox: back to back) and the step misses counted.
# Integer arithmetic as the C.  Run: python3 -I pr_sim.py
MS = 1000000
NTSC = 16683333
MARGIN = 2 * MS            # PACE_RT_STEP_MARGIN_NS
BACKOFF_MIN = 120          # PACE_STEP_BACKOFF_MIN
BACKOFF_MAX = 1920         # PACE_STEP_BACKOFF_MAX

GO, LATE, OVER, BEHIND, MISS = 0, 1, 2, 3, 4
RT_NONE, RT_PLAN, RT_HOLDS, RT_STEP, RT_ASMADE = 0, 1, 2, 3, 4


DEBUG = False
FIX = False
TRACE = dict(first=0, second=0, behind=0, asks=0)


def pipe_behind(q):
    # pace_rt_pipe_behind
    b = q['refresh'] != 0 and q['pres'] * 2 >= q['refresh']
    if FIX and (q.get('sub', 0) != 0 or q.get('on', False)):
        return False
    return b
WAKE = 500000  # PACE_STEP_WAKE_NS


def est(e, s):
    return s if s >= e else e - (e - s) // 8


def busy_left(now, since, e):
    if since == 0:
        return 0
    if now < since:
        return e
    d = now - since
    return e - d if d < e else 0


def further_late(now, dl, step, left, reads, pic):
    p = now + left
    return p + reads > dl or p + pic > dl + step


def further_hold(now, dl, step, since, reads, pic, pres, refresh, paced):
    if paced:
        if since != 0 and now >= since and now - since >= pic:
            return OVER
        if refresh != 0 and pres * 2 >= refresh:
            return BEHIND
    return LATE if further_late(now, dl, step, busy_left(now, since, pic), reads, pic) else GO


def step_miss(now, due, period, step, left, reads, pic):
    need = step + MARGIN
    slack = period - need if period > need else 0
    post = now + left
    rEnd = post + reads
    pEnd = post + pic
    if rEnd > due + slack:
        return True
    startA = rEnd if rEnd > due else due
    endA = startA + step
    endA0 = due + step
    newPost = pEnd if pEnd > endA else endA
    startB = max(due + period, newPost + reads)
    startB0 = max(due + period, endA0 + reads)
    return startB > startB0 and startB > due + period + slack


def further_ask(now, due, period, step, since, reads, pic, pres, refresh, paced, asMade):
    if paced:
        if since != 0 and now >= since and now - since >= pic:
            return OVER
        if not asMade and refresh != 0 and pres * 2 >= refresh:
            return BEHIND
    return MISS if step_miss(now, due, period, step, busy_left(now, since, pic), reads, pic) else GO


RULE = 'new'               # 'new' (FIX-BACKOFF) or 'handover' (the rule before)
FLOOR = MARGIN             # PACE_STEP_MISS_FLOOR_NS
NEW_MIN, NEW_MAX = 120, 480  # PACE_STEP_BACKOFF_MIN, PACE_STEP_BACKOFF_MAX
CLEAN = 300                # PACE_STEP_BACKOFF_CLEAN
WINDOW = 300               # PACE_STEP_MISS_WINDOW
WIDEN_MAX = 100 * MS       # PACE_STEP_WIDEN_MAX_NS
WIDEN_CUT = 1000           # below this the widening is gone


class StepEst:
    def __init__(s):
        s.est = 0; s.backoff = 0; s.len = 0; s.clean = 0; s.misses = 0; s.backoffs = 0
        s.widen = 0; s.recent = 0; s.since = [0, 0]; s.widens = 0; s.small = 0


def step_note_handover(e, own, missed, byPic):
    if own:
        e.est = est(e.est, own)
    if missed:
        e.misses += 1
    if missed and byPic:
        e.backoffs += 1
        e.len = BACKOFF_MIN if e.len == 0 else min(2 * e.len, BACKOFF_MAX)
        e.backoff = e.len
        e.clean = 0
    elif e.backoff:
        e.backoff -= 1
    else:
        e.clean += 1
        if e.clean >= BACKOFF_MAX and e.len:
            e.len = e.len // 2 if e.len > BACKOFF_MIN else 0
            e.clean = 0


def step_note(e, own, missed, byPic=True, late=0):
    # pace_step_est_note (FIX-BACKOFF)
    if RULE == 'handover':
        return step_note_handover(e, own, missed, byPic)
    if own:
        e.est = est(e.est, own)
    # the widening decays an eighth a step; the recent misses age
    e.widen -= e.widen // 8
    if e.widen < WIDEN_CUT:
        e.widen = 0
    if e.recent >= 1:
        e.since[0] += 1
    if e.recent >= 2:
        e.since[1] += 1
    if e.recent == 2 and e.since[1] > WINDOW:
        e.recent = 1
    if e.recent == 1 and e.since[0] > WINDOW:
        e.recent = 0
    if missed:
        e.misses += 1
    big = missed and byPic and late >= FLOOR
    if missed and byPic and not big:
        e.small += 1
    third = False
    if big:
        e.widens += 1
        e.widen = min(e.widen + late, WIDEN_MAX)
        third = e.recent == 2
        e.since = [0, e.since[0]]
        e.recent = min(e.recent + 1, 2)
        e.clean = 0
    if third:
        e.backoffs += 1
        e.len = NEW_MIN if e.len == 0 else min(2 * e.len, NEW_MAX)
        e.backoff = e.len
    elif e.backoff:
        e.backoff -= 1
    elif not big:
        e.clean += 1
        if e.clean >= CLEAN and e.len:
            e.len = e.len // 2 if e.len > NEW_MIN else 0
            e.clean = 0


import math
SHAPE = True               # the rule by the frame's shape (PACE3)
VARIANT = ''               # '', 'strict', 'fieldlag' (exploration only)


class Typ:
    def __init__(s):
        s.mean = 0; s.var = 0; s.n = 0; s.over = False; s.skipped = 0


def typ_note(t, x, period, load=False):
    # pace_step_typ_note: a decaying mean (an eighth a step of the class)
    # and its deviation; a step with the game's loading work, or one over
    # the period whose class's step before was not, left out
    if x == 0:
        return
    if load:
        t.skipped += 1
        return
    if x > period:
        if not t.over:
            t.over = True
            t.skipped += 1
            return
    else:
        t.over = False
    x = min(x, 4 * period)
    if t.n == 0:
        t.mean = x; t.var = 0
    else:
        d = x - t.mean
        q = abs(d) // 8
        t.mean += q if d >= 0 else -q
        t.var = t.var - t.var // 8 + d * d * 7 // 64
    t.n += 1


STEP_SHARE = 'one'         # 'one' (PACE3) or 'half' (PACE4)
EST = 'max'                # 'max' (PACE3) or 'typ' (PACE4)
RT_SHIFT = 4               # PACE_RT_TYP_SHIFT: a sixteenth a picture
RT_CLAMP = 2               # a sample counted at RT_CLAMP times the mean at most
RT_MAX = 250 * MS          # PACE_RT_TYP_MAX_NS


def share(mean, var):
    # pace_policy.c typ_share: half the deviation, at most a quarter of the mean
    return min(math.isqrt(var) // 2, mean // 4)


def typ_ns(t):
    if not t.n:
        return 0
    if STEP_SHARE == 'one':
        return t.mean + math.isqrt(t.var)
    return t.mean + share(t.mean, t.var)


class RtTyp:
    def __init__(s):
        s.mean = 0; s.var = 0; s.n = 0; s.over = False


def rt_typ_note(t, x):
    # pace_rt_typ_note: a sample over twice the mean whose sample before was
    # not counts as twice the mean (a spike: its share only); two in a row
    # count in full (the scene's time)
    x = min(x, RT_MAX)
    if t.n == 0:
        t.mean = x; t.var = 0; t.over = False; t.n = 1
        return
    if RT_CLAMP and x > RT_CLAMP * t.mean:
        if not t.over:
            t.over = True
            x = RT_CLAMP * t.mean
    else:
        t.over = False
    if True:
        w = 1 << RT_SHIFT
        d = x - t.mean
        q = abs(d) >> RT_SHIFT
        t.mean += q if d >= 0 else -q
        t.var = t.var - (t.var >> RT_SHIFT) + d * d * (w - 1) // (w * w)
    t.n += 1


def rt_typ_ns(t):
    return t.mean + share(t.mean, t.var) if t.n else 0


def plan_ns(e, typ, period):
    # pace_step_plan_ns
    if typ.n == 0 or e.backoff:
        return step_ns(e, period)
    return typ_ns(typ) + e.widen


def step_ns(e, period):
    if e.est == 0 or e.backoff:
        return e.est if e.est > period else period
    return e.est + (e.widen if RULE != 'handover' else 0)


def by_pictures(missed, late, pic):
    # pace_step_by_pictures: the pictures' hold at least the floor too
    if RULE == 'handover':
        return missed and pic > 0 and late <= pic
    return missed and pic >= FLOOR and late <= pic


def median(c):
    v = sorted(c); n = len(v)
    if n == 0:
        return 0
    return v[n // 2] if n % 2 else v[n // 2 - 1] // 2 + v[n // 2] // 2


class Hist:
    def __init__(s):
        s.c = [0] * 8; s.n = 0; s.nx = 0; s.over = 0; s.slow = False


def slow_present(h, cost, refresh, period):
    thr = max(refresh, period) + period // 2
    h.c[h.nx] = cost; h.nx = (h.nx + 1) % 8; h.n = min(h.n + 1, 8)
    med = median(h.c[:h.n])
    if h.slow:
        if med < thr // 10 * 8:
            h.slow = False; h.over = 0
    elif med > thr:
        h.over += 1
        if h.over >= 3:
            h.slow = True
    else:
        h.over = 0
    return h.slow


def late_skip(newFrame, skippedLast, slow, now, dl, period):
    if now < dl or not newFrame or skippedLast:
        return 0
    if now - dl >= period:
        return 1
    return 2 if slow else 0


def next_present(np, start, gap):
    n = np + gap
    if np == 0 or start > n:
        return start + gap
    return n


# L = (stepNs, postNs, readsNs, restNs, gpuNs, burstReads, burstRest, burstFrom, burstLen,
#      burstGpu, depth, presentBase)
def run(steps, L, mode, interp=0, immediate=False, slowAt=-1, slowNs=0, byPicRule=True,
        spikes=None, slows=None, blocks=False, frameSeq=None, fieldNs=None, fieldTouches=True,
        readsSeq=None, interpSeq=None, restSeq=None, fieldSeq=None, presSeq=None,
        gpuSeq=None, subPart=0):
    (stepNs, postNs, readsL, restL, gpuL, bReads, bRest, bFrom, bLen, bGpu, depth, pBase) = L
    h = Hist()
    refresh = 8333333
    gap = 0 if immediate else (refresh - refresh // 16 if GAP is None else GAP)
    t = dl = cost = np = 0
    rStart = rRE = rFree = rE = wE = pE = 0
    rPres = 0
    rCpu = 0
    rSub = sSub = 0
    sFree = sPres = 0
    ready = [0, 0, 0, 0]
    folded = True
    made = 0
    frame = presented = skipFrame = 0
    skipOpen = False; slow = False
    se = StepEst()
    typ = [Typ(), Typ()]   # [between frames, closing a frame]
    R_lagMax = 0
    frameMiss = 0
    prevEnd = 0
    sl = Pipe()
    sE = 0  # the submit thread's job estimate
    cE = 0   # the CPU reads estimate (the reads less the waits)
    iE = 0   # the interpolation's estimate (interpSeq: else the load's constant)
    wL = 0   # the whole job's recent maximum (the overrun hold)
    rT, wT, cT, iT, sT = RtTyp(), RtTyp(), RtTyp(), RtTyp(), RtTyp()
    typNow = EST == 'typ' and mode >= RT_STEP
    rInterp = 0
    ests = []
    subEnd = [0, 0, 0, 0]   # SLOTS: each picture's submit job's end
    gpuRec = []             # the records' GPU times, by picture
    gEst = 0                # the pipe's GPU input (GPU_EST)

    def gpu_input(made):
        if GPU_EST == 'load':
            return gpuL
        v = gpuRec[max(0, made - 1 - 8):max(0, made - 1)]
        return median(v) if v else 0
    R = dict(frames=0, presents=0, shown=0, resyncs=0, held=0, rw=0, rwns=0, sw=0, swns=0,
             late=0, over=0, behind=0, miss=0, blocked=0, subw=0, subwns=0,
             misses=0, missMax=0, lateStarts=0, backoffs=0, picMisses=0, gameMisses=0,
             strict=0, big60=0, big=0, blk=[])
    spikes = spikes or {}; slows = slows or {}
    spike = 0
    bp = bs = 0

    def fold():
        nonlocal rE, wE, pE, cE, sE, iE, wL
        pE = est(pE, rPres)
        wL = est(wL, rFree - rStart)
        if typNow:
            rt_typ_note(rT, rRE - rStart); rE = rt_typ_ns(rT)
            rt_typ_note(wT, rFree - rStart); wE = rt_typ_ns(wT)
            rt_typ_note(cT, rCpu); cE = rt_typ_ns(cT)
            rt_typ_note(iT, min(rInterp, rCpu)); iE = rt_typ_ns(iT)
            if rSub:
                rt_typ_note(sT, rSub); sE = rt_typ_ns(sT)
        else:
            rE = est(rE, rRE - rStart); wE = est(wE, rFree - rStart)
            cE = est(cE, rCpu)
            iE = est(iE, min(rInterp, rCpu))
            if rSub:
                sE = est(sE, rSub)
        ests.append((rE, cE, iE, sE, wE, wL))

    for k in range(steps):
        burst = bFrom <= k < bFrom + bLen
        readsNs = bReads if burst else readsL
        restNs = bRest if burst else restL
        gpuNs = bGpu if (burst and bGpu) else gpuL
        due = dl
        # the presents' part of a late start: past the later of the due time
        # and the step before's end (a game step that ran late carries its
        # lateness into the next start: the game's, not the pictures')
        ref = due if due > prevEnd else prevEnd
        startLate = t - ref - WAKE if t > ref + WAKE else 0  # pace_step_start_late
        waited = 0
        closes = k % 2 == 0
        touches = closes or fieldNs is None or fieldTouches
        if rRE > t and touches:
            if k >= 60:
                R['rw'] += 1; R['rwns'] += rRE - t
                R['lateStarts'] += 1
            waited = rRE - t
            t = rRE
        if k >= 60 and t - due > R['late']:
            R['late'] = t - due
        base = stepNs
        if fieldNs is not None:
            base = frameSeq[(k // 2) % len(frameSeq)] if closes else (
                fieldSeq[(k // 2) % len(fieldSeq)] if fieldSeq else fieldNs)
        own = base + (slowNs if k == slowAt else 0) + slows.get(k, 0)
        if k >= 60 and t - due > R_lagMax:
            R_lagMax = t - due
        R.setdefault('lags', []).append(t - due if t > due else 0)
        spike = spikes.get(k, 0)
        t += own
        prevEnd = t
        if k % 2 == 0:
            frame += 1; R['frames'] += 1
        dl += NTSC
        missed = t > dl
        pic = startLate + waited
        byPic = by_pictures(missed, t - dl, pic) if byPicRule else missed
        if missed and byPic and t - dl >= FLOOR:
            R['big'] += 1
            if k >= 60:
                R['big60'] += 1
        if missed and k >= 60:
            R['misses'] += 1
            R['missMax'] = max(R['missMax'], t - dl)
            R['picMisses' if byPic else 'gameMisses'] += 1
            if DEBUG: print('  miss k', k, 'late', (t - dl) / 1e6, 'startLate', startLate / 1e6, 'waited', waited / 1e6, 'own', own / 1e6, 'pic' if byPic else 'game')
        if VARIANT == 'fieldlag' and closes:
            # the frame's first step may end past its period: judged at the frame's end
            missed = False; byPic = False
        if VARIANT == 'fieldlag' and not closes and t > dl and k >= 60:
            frameMiss += 1
        if SHAPE:
            typ_note(typ[1 if closes else 0], own, NTSC)
        step_note(se, own, missed, byPic, t - dl if missed else 0)
        if se.backoff:
            R['strict'] += 1; bs += 1
        while True:
            newFrame = presented != frame
            if not folded and rFree <= t:
                fold(); folded = True
            if late_skip(newFrame, skipOpen and skipFrame != frame, slow, t, dl, NTSC):
                skipOpen = True; skipFrame = frame
                break
            if not newFrame:
                old = t >= dl or slow or t + cost > dl
                why = GO
                if not old and mode != RT_NONE and wE != 0:
                    since = rStart if rFree > t else 0
                    if mode >= RT_STEP:
                        stepPlan = step_ns(se, NTSC); afterPlan = 0; nb = False
                        if SHAPE:
                            c1 = (k + 1) % 2 == 0; c2 = (k + 2) % 2 == 0
                            stepPlan = plan_ns(se, typ[1 if c1 else 0], NTSC)
                            afterPlan = plan_ns(se, typ[1 if c2 else 0], NTSC)
                            nb = not c1
                        ov = None
                        if SHAPE and VARIANT == 'strict' and (k + 1) % 2 == 0:
                            ov = 0                  # never started late
                        if SHAPE and VARIANT == 'fieldlag' and (k + 1) % 2 == 0:
                            ov = NTSC - MARGIN      # late by a field less the margin
                        q = dict(now=t, due=dl, period=NTSC, step=stepPlan, after=afterPlan,
                                 between=nb, slackOv=ov, since=since,
                                 reads=rE, cpu=cE, interp=iE if interpSeq else interp, pic=wE,
                                 pres=pE,
                                 refresh=refresh, gpu=(gpu_input(made) if GPU_EST != 'load' else gpuNs) if PREDICT else 0,
                                 sub=0 if SLOTS else sE, on=SLOTS,
                                 paced=True, asMade=mode == RT_ASMADE)
                        why = further_ask2(q, sl)
                    else:
                        why = further_hold(t, dl, stepNs, since, rE, wE, pE, refresh,
                                           mode == RT_HOLDS)
                if why != GO:
                    R['held'] += 1
                    if why == OVER: R['over'] += 1
                    if why == BEHIND: R['behind'] += 1
                    if why == MISS: R['miss'] += 1
                if old or why != GO:
                    t = max(t, dl)
                    break
            if np and t < np:
                if np >= dl:
                    t = max(t, dl)
                    break
                t = np
                continue
            start = t
            if rFree > t:
                if k >= 60:
                    R['sw'] += 1; R['swns'] += rFree - t
                t = rFree
                if not folded:
                    fold(); folded = True
            t += postNs
            rStart = t
            two = ready[(made - 2) % 4] if made >= 2 else 0
            fence = two - rStart if two > rStart else 0
            prev = ready[(made - 1) % 4] if made >= 1 else 0
            back = ready[(made - depth) % 4] if depth != 0 and made >= depth else 0
            if readsSeq:
                readsNs = readsSeq[made % len(readsSeq)]
            if restSeq:
                restNs = restSeq[made % len(restSeq)]
            pInterp = interpSeq[made % len(interpSeq)] if interpSeq else interp
            rInterp = pInterp
            readsNs += spike
            if interp == 0:
                rRE = rStart + fence + readsNs
                end = rRE + restNs
                block = back - end if back > end else 0
                rFree = end + block
                rPres = pBase + block
            else:
                at = rStart + pInterp
                sw = (subEnd[(made - 2) % 4] if made >= 2 else 0) if SLOTS else sFree
                if sw > at:
                    if k >= 60:
                        R['subw'] += 1; R['subwns'] += sw - at
                    at = sw
                at = two if two > at else at
                rRE = at + (readsNs - pInterp if readsNs > pInterp else 0)
                rFree = rRE
                sBeg = (rRE if rRE > sFree else sFree) if SLOTS else rRE
                end = sBeg + restNs
                block = back - end if back > end else 0
                sFree = end + block
                subEnd[made % 4] = sFree
                rPres = sPres
                sPres = (presSeq[made % len(presSeq)] if presSeq else pBase) + block
                rSub = sSub
                sSub = restNs + block
            rCpu = readsNs
            readsNs -= spike
            spike = 0
            if PREDICT and mode >= RT_STEP:
                q = dict(reads=rE, cpu=cE, interp=iE if interpSeq else interp,
                         gpu=gpu_input(made) if GPU_EST != 'load' else gpuNs, sub=0 if SLOTS else sE,
                         on=SLOTS, refresh=refresh, pres=pE)
                behindNow = pipe_behind(q)
                pipe_post(sl, pipe_reads_end(sl, rStart, q, behindNow), q)
            if block > 0 and k >= 60:
                R['blocked'] += 1
            gi = gpuSeq[made % len(gpuSeq)] if gpuSeq else gpuNs
            gs = rRE
            if SLOTS and interp != 0:
                gs = sBeg + subPart
            ready[made % 4] = (prev if prev > gs else gs) + gi
            gpuRec.append(gi)
            R.setdefault('gpuBusy', 0)
            R['gpuBusy'] += gi
            folded = False
            made += 1
            cost = t - start
            slow = slow_present(h, cost, refresh, NTSC)
            R['shown'] += 1 if newFrame else 0
            presented = frame
            skipOpen = False
            R['presents'] += 1
            bp += 1
            np = next_present(np, start, gap) if gap else 0
        if blocks and (k + 1) % 600 == 0:
            R['blk'].append((bp, bs)); bp = bs = 0
        if t > dl and t - dl > 100 * MS:
            R['resyncs'] += 1
            dl = t
    R['backoffs'] = se.backoffs
    R['est'] = ests
    R['lagMax'] = R_lagMax; R['frameMiss'] = frameMiss
    R['plan'] = (typ_ns(typ[1]), typ_ns(typ[0])); R['skipped'] = typ[0].skipped + typ[1].skipped
    R['estMax'] = se.est
    R['widens'] = se.widens; R['small'] = se.small
    return R


def show(n, R):
    print(n, {k: R[k] for k in ('frames', 'presents', 'shown', 'held', 'miss', 'over', 'behind',
                                'rw', 'sw', 'subw', 'blocked', 'resyncs', 'misses', 'backoffs',
                                'lateStarts', 'picMisses', 'gameMisses')},
          'rw ms', round(R['rwns'] / 1e6, 1), 'late ms', round(R['late'] / 1e6, 2),
          'missMax ms', round(R['missMax'] / 1e6, 2))


# The window's prediction of a picture's reads (PaceRtPipe): the render
# thread's next picture makes no graphics call for its interpolation, then
# waits for the submit thread to finish the picture before (its submit and
# present, subNs) and for the GPU to finish the picture two before it (one
# before when the presents wait for the GPU: the driver's back-pressure),
# the GPU finishing a picture every gpuNs (the 10 s line's GPU span), at
# most RHI_FRAMES_IN_FLIGHT (2) in flight; then its own CPU reads (the
# reads less those waits).  At least the reads as measured, waits in.
PREDICT = True
SLOTS = False
GAP = None
HOLD_FIX = False
GPU_EST = 'load'


class Pipe:
    def __init__(s):
        s.sFree = 0
        s.done = [0, 0]   # [older, newer] predicted GPU ends


def pipe_reads_end(pp, post, q, behind):
    # pace_rt_pipe_reads_end
    e = post + q['reads']
    if q['cpu'] == 0:
        return e
    at = post + q['interp']
    if pp.sFree > at:
        at = pp.sFree
    if q['gpu']:
        fence = pp.done[1] if behind else pp.done[0]
        if fence > at:
            at = fence
    c = at + (q['cpu'] - q['interp'] if q['cpu'] > q['interp'] else 0)
    return c if c > e else e


def pipe_post(pp, rEnd, q):
    pp.sFree = rEnd + q['sub']
    if q['gpu']:
        start = rEnd if rEnd > pp.done[1] else pp.done[1]
        pp.done = [pp.done[1], start + q['gpu']]


def step_miss2(q, left, pp):
    # pace_rt_step_miss
    need = q['step'] + MARGIN
    P = q['period']
    slack = P - need if P > need else 0
    if q.get('slackOv') is not None:
        slack = q['slackOv']
    after = q.get('after', 0) or q['step']
    needB = after + MARGIN
    slackB = P - needB if P > needB else 0
    due = q['due']
    post = q['now'] + left
    behind = pipe_behind(q)
    TRACE['asks'] += 1
    TRACE['behind'] += 1 if behind else 0
    rEnd = pipe_reads_end(pp, post, q, behind)
    tail = q['pic'] - q['reads'] if q['pic'] > q['reads'] else 0
    pEnd = rEnd + tail
    if rEnd > due + slack:
        TRACE['first'] += 1
        return True
    if q.get('between', False):
        # the next step closes no frame: no new frame's picture after it,
        # and the step after it starts past its due time only by the next
        # one's end, which the test above keeps inside the period
        return False
    startA = rEnd if rEnd > due else due
    endA = startA + q['step']
    endA0 = due + q['step']
    after_ = Pipe(); after_.sFree = pp.sFree; after_.done = list(pp.done)
    pipe_post(after_, rEnd, q)
    newPost = pEnd if pEnd > endA else endA
    rB = pipe_reads_end(after_, newPost, q, behind)
    rB0 = pipe_reads_end(pp, endA0, q, behind)
    startB = max(due + P, rB)
    startB0 = max(due + P, rB0)
    r = startB > startB0 and startB > due + P + slackB
    TRACE['second'] += 1 if r else 0
    return r


def further_ask2(q, pp):
    now, since, pic = q['now'], q['since'], q['pic']
    if q['paced']:
        if since != 0 and now >= since and now - since >= q.get('picLong', pic):
            return OVER
        if not q['asMade'] and not (HOLD_FIX and q.get('on', False)) and q['refresh'] != 0 and q['pres'] * 2 >= q['refresh']:
            return BEHIND
    return MISS if step_miss2(q, busy_left(now, since, pic), pp) else GO
