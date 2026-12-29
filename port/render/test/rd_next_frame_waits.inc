/* rd_next_frame_test.c's calls and their waits, by flags and not by the clock:
 *
 *   reask    the close asks the gate again while it answers RD_GATE_WAIT,
 *            with what is busy read anew each time, and makes one picture
 *   openAsk  the close asks the gate with the picture before still in its
 *            walk: the reads' end is given as now (0 ago), not as an earlier
 *            picture's, so the window's rule waits and the picture is made
 *   waits    a call beside a picture's reads.  At Original and at 60 every
 *            one returns with them open, a pack's texture and mesh too
 *            (rd_beside.h); a state load ends them.  Under ICO_RD_DECOUPLE=0
 *            the calls of the next frame that change nothing the picture
 *            reads go on beside a walk under Original alone, and the others
 *            end the reads at both
 *   evicted  the interpolation on and the mesh registry full: the render
 *            thread's scratch meshes take none of the game's slots, so the
 *            oldest mesh is still there and rewritten beside the picture; the
 *            next mesh made waits for the reads and takes its place */

static void envSet(const char *name, const char *v)
{
#ifdef _WIN32
    _putenv_s(name, v ? v : "");
#else
    if (v) {
        setenv(name, v, 1);
    } else {
        unsetenv(name);
    }
#endif
}

static int s_go;      /* the game thread is about to make the call (atomic) */
static int s_holdAt;  /* the phase held until then */
static int s_started; /* the phase was reached (atomic) */

#define HOLD_LIMIT_MS 20000.0 /* a broken order fails, it does not hang */

/* true when *flag was set */
static bool untilSet(int *flag)
{
    const double t0 = ico_thread_now_ms();
    while (!__atomic_load_n(flag, __ATOMIC_ACQUIRE)) {
        if (ico_thread_now_ms() - t0 > HOLD_LIMIT_MS) {
            return false;
        }
        spin(0.05);
    }
    return true;
}

/* the render thread: held at s_holdAt until the game thread's call begins,
 * and a while longer, so that a call that does not wait is seen */
static void holdUntilGo(int at)
{
    if (at == __atomic_load_n(&s_holdAt, __ATOMIC_ACQUIRE)) {
        __atomic_store_n(&s_started, 1, __ATOMIC_RELEASE);
        if (untilSet(&s_go)) {
            spin(20.0);
        }
    }
}

static void holdNext(int at)
{
    __atomic_store_n(&s_go, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&s_started, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&s_holdAt, at, __ATOMIC_RELEASE);
}

static void go(void)
{
    __atomic_store_n(&s_go, 1, __ATOMIC_RELEASE);
}

/* ------------------------------------------------------------- the re-ask */

static struct {
    unsigned asks;
    bool busy[4];
    bool ended; /* the job before was seen to end between two asks */
} s_script;

/* WAIT while the job before is busy, WAIT again after it ended, PRESENT */
static int gateScript(int keep, bool busy)
{
    (void)keep;
    const unsigned n = s_script.asks++;
    if (n < 4) {
        s_script.busy[n] = busy;
    }
    if (n == 1) {
        go();
        const double t0 = ico_thread_now_ms();
        while (rd__thread_picture_busy() != RD_BUSY_NONE &&
               ico_thread_now_ms() - t0 < HOLD_LIMIT_MS) {
            spin(0.05);
        }
        s_script.ended = rd__thread_picture_busy() == RD_BUSY_NONE;
    }
    return n < 2 ? RD_GATE_WAIT : RD_GATE_PRESENT;
}

static void reask(void)
{
    if (!rd_thread_local_start(RD_THREAD_ON)) {
        CHECK(0, "re-ask: the renderer's own thread could not start");
        return;
    }
    makeAssets();
    RdTarget t = openFrame();
    rd_frame_go();
    body(0, t);
    CHECK(rd__picture_held(), "re-ask: the picture is not kept back");
    t = openFrame();
    holdNext(RD_READ_PHASES); /* the job's rest, after its reads */
    rd__thread_test_hook(holdUntilGo);
    rd_frame_go();
    RdFramePost post;
    rd_frame_post_take(&post);
    memset(&s_script, 0, sizeof(s_script));
    rd_set_replay_gate(gateScript);
    body(1, t);
    CHECK(s_script.asks == 3, "re-ask: the gate was asked %u times, not 3", s_script.asks);
    CHECK(s_script.busy[0] && s_script.busy[1], "re-ask: not busy (%d, %d) before the job ended",
          s_script.busy[0], s_script.busy[1]);
    CHECK(s_script.ended && !s_script.busy[2],
          "re-ask: the third ask still says busy after the job ended (%d)", s_script.ended);
    rd_set_replay_gate(gateAll);
    go();
    (void)openFrame();
    rd_frame_go();
    rd_frame_post_take(&post);
    CHECK(post.posts == 1 && post.inlines == 0 && post.busySkips == 0 && post.lateSkips == 0,
          "re-ask: %u handed over, %u in the step, %u and %u left out: not one picture", post.posts,
          post.inlines, post.busySkips, post.lateSkips);
    rd_discard_frame();
    (void)rd_thread_drain();
    rd__thread_test_hook(NULL);
    freeAssets();
    rd_thread_local_stop();
}

/* --------------------------------------------------- asked beside the reads */

static struct {
    unsigned asks;
    bool open, busy, ended, busyAfter;
    uint64_t ago, agoAfter;
    PaceOrig rule;
} s_openAsk;

static bool jobEnded(void)
{
    const double t0 = ico_thread_now_ms();
    while (rd__thread_picture_busy() != RD_BUSY_NONE) {
        if (ico_thread_now_ms() - t0 > HOLD_LIMIT_MS) {
            return false;
        }
        spin(0.05);
    }
    return true;
}

/* the first ask with the walk held, the window's rule on a clock of its own: a
 * frame shown at 1 s, its tick 3 ms, no time to spare.  The second once the
 * job ended */
static int gateBesideReads(int keep, bool busy)
{
    (void)keep;
    if (s_openAsk.asks++ != 0) {
        s_openAsk.busyAfter = busy;
        return RD_GATE_PRESENT;
    }
    const uint64_t ms = 1000000u;
    PaceOrigAsk a;
    memset(&a, 0, sizeof(a));
    (void)pace_original_ask(&a, false, false, 1000 * ms, 1000 * ms, VSYNC_NS, UINT64_MAX,
                            UINT64_MAX, 0);
    s_openAsk.busy = busy;
    s_openAsk.open = rd__reads_open();
    s_openAsk.ago = rd_original_reads_ago_ns();
    s_openAsk.rule = pace_original_ask(&a, false, busy, 1003 * ms, 1003 * ms, VSYNC_NS,
                                       s_openAsk.ago, UINT64_MAX, 0);
    go();
    s_openAsk.ended = jobEnded();
    s_openAsk.agoAfter = rd_original_reads_ago_ns();
    return RD_GATE_WAIT;
}

static void openAsk(void)
{
    if (!rd_thread_local_start(RD_THREAD_ON)) {
        CHECK(0, "asked beside the reads: the renderer's own thread could not start");
        return;
    }
    makeAssets();
    if (rd__beside_on()) { /* else the close waits for the reads */
        RdFramePost post;
        RdTarget t = openFrame();
        rd_frame_go();
        body(0, t);
        t = openFrame();
        rd_frame_go(); /* a first picture, over well before the next: 8 ms for the rule's 3 */
        CHECK(jobEnded(), "asked beside the reads: the first picture did not end");
        spin(8.0);
        body(1, t);
        t = openFrame();
        holdNext(RD_READ_WALK);
        rd__thread_test_hook(holdUntilGo);
        rd_frame_go();
        CHECK(untilSet(&s_started), "asked beside the reads: the second picture did not begin");
        rd_frame_post_take(&post);
        memset(&s_openAsk, 0, sizeof(s_openAsk));
        rd_set_replay_gate(gateBesideReads);
        body(2, t);
        CHECK(s_openAsk.asks == 2 && s_openAsk.open && s_openAsk.busy,
              "asked beside the reads: %u asks, not 2, the first with the reads %s and %s",
              s_openAsk.asks, s_openAsk.open ? "open" : "ended", s_openAsk.busy ? "busy" : "free");
        CHECK(s_openAsk.ago == 0,
              "asked beside the reads: their end given as %.1f ms ago, an earlier picture's",
              (double)s_openAsk.ago / 1e6);
        CHECK(s_openAsk.rule == PACE_ORIG_WAIT,
              "asked beside the reads: the window's rule answers %d and leaves the picture out",
              (int)s_openAsk.rule);
        CHECK(s_openAsk.ended && s_openAsk.agoAfter != UINT64_MAX && !s_openAsk.busyAfter,
              "asked beside the reads: the picture before did not end");
        rd_set_replay_gate(gateAll);
        (void)openFrame();
        rd_frame_go();
        rd_frame_post_take(&post);
        CHECK(post.posts == 1 && post.inlines == 0 && post.busySkips == 0 && post.lateSkips == 0,
              "asked beside the reads: %u handed over, %u in the step, %u and %u left out: not one "
              "picture",
              post.posts, post.inlines, post.busySkips, post.lateSkips);
        rd_discard_frame();
    }
    (void)rd_thread_drain();
    rd__thread_test_hook(NULL);
    freeAssets();
    rd_thread_local_stop();
}

/* -------------------------------------------------------------- the waits */

static void interpolate(int on)
{
    RdSettings s = *rd_get_settings();
    s.interpolate = on;
    rd_set_settings(&s); /* taken by the next rd_begin_frame */
}

#define CACHE_ID 0x7001u

/* up to CALLS_BESIDE those that go on beside a walk under Original, up to
 * CALLS_OPEN those made in an open frame */
enum {
    CALL_REWRITE,
    CALL_DRAW,
    CALL_TEXTURE,
    CALL_VIEW,
    CALL_SWEEP,
    CALLS_BESIDE,
    CALL_PACK_TEXTURE = CALLS_BESIDE,
    CALL_PACK_MESH,
    CALL_STATE,
    CALLS_OPEN,
    CALLS = CALLS_OPEN + 1
};

/* a texture pack's file in the place of the texture the walk draws */
static void packTexture(void)
{
    TexpackImage img;
    memset(&img, 0, sizeof(img));
    img.fmt = RD_TEXEL_RGBA8;
    img.w = img.h = 16;
    img.levels = 1;
    img.bytes = 16 * 16 * 4;
    img.blob = calloc(1, img.bytes);
    CHECK(img.blob != NULL, "waits: no memory");
    if (!img.blob) {
        return;
    }
    img.lv[0] = (TexpackImageLevel){img.blob, 16, 16, 16 * 4, img.bytes};
    const RdTex rep = rdtex_create_replacement(&img, 8, 8, "next frame pack");
    CHECK(rep.id != 0 && rdtex_replace(CACHE_ID, 1, RDTEX_TEXA_REPLAY, rep) == 0,
          "waits: the pack's texture was not taken");
    CHECK(rdtex_find(CACHE_ID, 1, RDTEX_TEXA_REPLAY).id == rep.id,
          "waits: the cache does not give the pack's texture");
}

/* a model pack's mesh made and freed; a packet does not rewrite it */
static void packMesh(void)
{
    meshQw(5);
    RdVuBatchDesc b = {0};
    RdVuMeshDesc d;
    memset(&d, 0, sizeof(d));
    d.qw = (const float (*)[4])s_qw;
    d.qwCount = 1 + MESH_VERTS * QPV;
    d.qwPerVertex = QPV;
    d.batches = &b;
    d.batchCount = 1;
    d.debugName = "next frame model";
    const RdVuReplacementBatch rb = {0, 30};
    const RdVuReplacement rep = {(const float (*)[4])(s_qw + 1), 30, QPV, &rb, 1};
    const RdMesh m = rd_create_vu_mesh_replacement(&d, &rep, NULL);
    CHECK(rd_vu_mesh_replaced(m), "waits: the pack's mesh was not made");
    CHECK(!rd_update_vu_mesh(m, (const float (*)[4])s_qw), "waits: a pack's mesh was rewritten");
    rd_destroy_vu_mesh(m);
}

static void call(int which)
{
    switch (which) {
    case CALL_REWRITE:
        meshQw(77);
        CHECK(rd_update_vu_mesh(s_mesh[0], (const float (*)[4])s_qw), "waits: not rewritten");
        break;
    case CALL_DRAW: {
        RdVuDraw d;
        memset(&d, 0, sizeof(d));
        d.prog = RD_PROG_PRELIT;
        d.code = 32;
        d.clip = RD_VU_CLIP_REGION;
        d.batchCount = 1;
        rd_draw_vu_mesh(s_mesh[1], &d, RD_KEY(1, 1u, 0));
        break;
    }
    case CALL_TEXTURE:
        CHECK(rdtex_find(CACHE_ID, 1, RDTEX_TEXA_REPLAY).id != 0, "waits: the texture missed");
        break;
    case CALL_VIEW:
        CHECK(rd_target_texture(rd_target(RD_TARGET_SCENE), RD_VIEW_RGBA).id != 0,
              "waits: no view of SCENE");
        break;
    case CALL_SWEEP:
        rd__vu_mesh_sweep_stale();
        break;
    case CALL_PACK_TEXTURE:
        packTexture();
        break;
    case CALL_PACK_MESH:
        packMesh();
        break;
    case CALL_STATE:
        rd_drop_vu_meshes(0);
        CHECK(!rd_vu_mesh_valid(s_mesh[0]), "waits: a mesh is still valid after a state load");
        break;
    default:
        rd_begin_frame();
        break;
    }
}

/* off: under ICO_RD_DECOUPLE=0 */
static void waits(bool original, bool off)
{
    static const char *const names[CALLS] = {
        "rd_update_vu_mesh",   "rd_draw_vu_mesh",         "rdtex_find",
        "rd_target_texture",   "rd__vu_mesh_sweep_stale", "a texture pack's texture",
        "a model pack's mesh", "rd_drop_vu_meshes",       "rd_begin_frame"};
    static uint8_t px[8 * 8 * 4];
    const char *mode = original ? off ? "Original, ICO_RD_DECOUPLE=0" : "Original"
                       : off    ? "60, ICO_RD_DECOUPLE=0"
                                : "60";
    envSet("ICO_RD_DECOUPLE", off ? "0" : NULL);
    const bool started = rd_thread_local_start(RD_THREAD_ON);
    envSet("ICO_RD_DECOUPLE", NULL);
    if (!started) {
        CHECK(0, "waits: the renderer's own thread could not start");
        return;
    }
    makeAssets();
    interpolate(original ? 0 : 1);
    RdTexImage im;
    RdTexSampler smp;
    memset(&im, 0, sizeof(im));
    memset(&smp, 0, sizeof(smp));
    im.w = im.h = 8;
    im.psm = RDTEX_PSMCT32;
    im.pixels = px;
    rd_destroy_texture(s_tex[1]);
    s_tex[1] = rdtex_store(CACHE_ID, 1, RDTEX_TEXA_REPLAY, &im, &smp, "next frame cache");
    CHECK(s_tex[1].id != 0, "waits: the texture was not stored"); /* the pictures draw it */
    (void)rd_target_texture(rd_target(RD_TARGET_SCENE), RD_VIEW_RGBA);
    body(0, openFrame());
    body(1, openFrame());
    CHECK(rd_interpolation_active() == !original, "waits: the interpolation is %d",
          rd_interpolation_active());
    (void)rd_thread_drain(); /* the hook is set beside no job */
    rd__thread_test_hook(holdUntilGo);
    /* under Original the next frame's opening is made with the picture kept
       back, before any reads: nothing of it to hold here */
    for (int i = 0; i < (original ? (int)CALLS_OPEN : (int)CALLS); i++) {
        RdTarget t = {0};
        if (original) {
            t = openFrame();
            rd_frame_go();
            body(2 + i * 2, t);
        }
        holdNext(-1);
        if (original || i < CALLS_OPEN) {
            t = openFrame();
        }
        __atomic_store_n(&s_holdAt, original ? RD_READ_WALK : RD_READ_INTERP, __ATOMIC_RELEASE);
        if (original) {
            rd_frame_go();
        } else {
            CHECK(rd_present_post(0.5f), "waits: the present was not made");
        }
        CHECK(untilSet(&s_started), "waits, %s: the picture did not begin", mode);
        /* the switch keeps no rewrite: it waits as the others that change
           what the picture reads */
        const bool beside =
            off ? original && i < (int)CALLS_BESIDE && i != CALL_REWRITE : i != CALL_STATE;
        if (!beside) {
            go();
        }
        call(i);
        const bool open = rd__reads_open();
        CHECK(open == beside, "waits, %s: %s returned with the picture's reads %s", mode, names[i],
              open ? "open" : "ended");
        go();
        rd_discard_frame();
        (void)rd_thread_drain();
        if (i == CALL_PACK_TEXTURE) {
            s_tex[1] = rdtex_find(CACHE_ID, 1, RDTEX_TEXA_REPLAY); /* drawn from here on */
        }
    }
    rd__thread_test_hook(NULL);
    rdtex_drop(CACHE_ID);
    interpolate(0);
    rd_begin_frame();
    rd_discard_frame();
    freeAssets();
    rd_thread_local_stop();
}

/* -------------------------------------------------------- the full registry */

static RdMesh tiny(void)
{
    static float qw[1 + 3 * QPV][4];
    const uint32_t tag = 3u | 0x8000u;
    memcpy(qw[0], &tag, 4);
    for (int v = 0; v < 3; v++) {
        qw[1 + v * QPV][v] = 1.0f;
        qw[1 + v * QPV][3] = 1.0f;
        qw[1 + v * QPV + 1][3] = 1.0f;
    }
    RdVuBatchDesc b = {0};
    RdVuMeshDesc d;
    memset(&d, 0, sizeof(d));
    d.qw = (const float (*)[4])qw;
    d.qwCount = 1 + 3 * QPV;
    d.qwPerVertex = QPV;
    d.batches = &b;
    d.batchCount = 1;
    d.debugName = "next frame filler";
    return rd_create_vu_mesh(&d);
}

static void evicted(void)
{
    RdMesh *fill = calloc(RD_MAX_MESHES, sizeof(*fill));
    if (!fill || !rd_thread_local_start(RD_THREAD_ON)) {
        CHECK(0, "evicted: no memory or no thread");
        free(fill);
        return;
    }
    makeAssets();
    interpolate(1);
    const RdMesh old = tiny();
    for (int k = 0; k < 8; k++) { /* no present: no scratch mesh yet, old grows old */
        body(k, openFrame());
    }
    CHECK(rd_vu_mesh_valid(old), "evicted: the old mesh is gone before the registry is full");
    uint32_t live = 0, n = 0;
    for (uint32_t i = 0; i < RD_MAX_MESHES; i++) {
        live += g_rd.meshes[i].live;
    }
    while (live + n < RD_MAX_MESHES) {
        fill[n++] = tiny();
    }
    CHECK(rd_vu_mesh_valid(old), "evicted: the old mesh is gone before the present");
    (void)openFrame();
    holdNext(RD_READ_INTERP);
    rd__thread_test_hook(holdUntilGo);
    CHECK(rd_present_post(0.5f), "evicted: the present was not made");
    CHECK(untilSet(&s_started), "evicted: the picture did not begin");
    static float qw[1 + 3 * QPV][4];
    go();
    const bool made = rd_update_vu_mesh(old, (const float (*)[4])qw);
    CHECK(made && rd_vu_mesh_valid(old),
          "evicted: the oldest mesh was not rewritten: the picture took its slot");
    const RdMesh next = tiny();
    CHECK(rd_vu_mesh_valid(next) && !rd_vu_mesh_valid(old),
          "evicted: a mesh made with the registry full did not take the oldest one's place");
    rd_destroy_vu_mesh(next);
    rd_discard_frame();
    (void)rd_thread_drain();
    rd__thread_test_hook(NULL);
    for (uint32_t i = 0; i < n; i++) {
        rd_destroy_vu_mesh(fill[i]);
    }
    free(fill);
    interpolate(0);
    rd_begin_frame();
    rd_discard_frame();
    freeAssets();
    rd_thread_local_stop();
}
