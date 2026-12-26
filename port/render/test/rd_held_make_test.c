/* rd_held_make_test.c: on a virtual graphics device (llvmpipe under
 * ICO_GL_FAKE_LATE_COMPILE_MS) the pipelines the start-up set leaves out are
 * made while the picture is held and never between two pictures of play
 * (rd_held_make.h; rd_pipeline.c heldTick; rd_pp_judge_run.h, the second set):
 *   - the start-up set holds no key of the second set, and the second set is
 *     not empty; each VU key of the start-up set that a native draw can take the
 *     place of has its native prelit and lit forms in the set;
 *   - three asked for in play, two of them by a picture's draws as the ones they
 *     would take with the VU pre-pass, and any number of pictures of play:
 *     none made; the start-up screen's held pictures: none either;
 *   - a stage load: none in its first half second, then one a picture at the
 *     most, the draws' two before the other, and nothing nobody asked for;
 *   - play again: none.
 * The scenes start without the pre-pass there, its shaders not in the set, and
 * the pictures with it make none: once the judge's answer is on, a picture whose
 * commands were all drawn before goes with it, one with a new command or one
 * whose pipeline is missing is drawn without it:
 *   - a command left out of every picture so far (it adds nothing) has its
 *     planned pipeline queued, and is drawn with it once that is made;
 *   - another mesh in the same record, whose vertices' alpha plans another
 *     pipeline, is another command; one that plans the same is the same.
 * No trial while the device gives no GPU times, nor right after pictures with
 * nothing for the pre-pass (a logo, a movie); a save state loaded in a trial
 * ends it with no answer; a start-up check's replay is drawn with it whatever
 * is in force; a renderer made again starts without it and is timed again.  77
 * without a device. */
#include <stdio.h>
#include <string.h>

#include "rd_internal.h"
#include "rd_ab.h"
#include "rd_ab_run.h"
#include "rd_bench_pipes.h"
#include "rd_held_make.h"
#include "rd_mesh.h"
#include "rd_fastps.h"
#include "rd_native.h"
#include "rd_nodiscard.h"
#include "rd_pp_judge_run.h"
#include "rd_replay.h"
#include "rd_start_checks.h"
#include "rd_submit.h"

#include <SDL3/SDL_timer.h>

static int failures;

#define CHECK(c, ...)                                                                              \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                            \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

#define SECOND 256u

static RdPipeKeyInt s_set[RD_PIPELINE_CACHE_MAX], s_second[SECOND];

static bool cached(const RdPipeKeyInt *k)
{
    RdPipeKeyInt norm;
    return rd__pipeline_cached(k, &norm).id != 0u;
}

static uint32_t picture(bool keep)
{
    const uint32_t n = rd__pipeline_count();
    rd__held_picture_note(keep);
    rd__pipe_finish_tick(0.0);
    return rd__pipeline_count() - n;
}

/* a command: by its name; or by what is planned for it (plan); or a specular mesh
   command as the walk has it, blended by its vertices' alpha */
typedef struct Cmd {
    uint64_t sig;
    const RdPipeKeyInt *plan;
    const RdMeshRec *mesh;
} Cmd;

static bool s_gpuTimes = true;
static double s_offMs = 20.0; /* a picture without it; with it 10 */

static uint64_t sigOf(const Cmd *c)
{
    if (c->mesh) {
        static uint8_t payload[sizeof(RdVuPayload) + sizeof(RdVuBlock)];
        static RdFrame f;
        static IcoVuCB vcb;
        f.payload = payload;
        f.payloadSize = sizeof(payload);
        const RdCmd cmd = {.type = RDC_MESH, .u = {1u, 0u, sizeof(payload), 0u}};
        RdStateBlock st;
        rd__reset_state_block(&st);
        st.color = rd_target(RD_TARGET_SCENE).id;
        st.depth = 0; /* (pipelines nothing else has made) */
        st.ds.abe = 1;
        st.ds.blend = RD_BLEND_LERP_AS;
        return rd__ppj_command(&f, &cmd, &st, RD_PROG_LIT_SPEC, RD_VS_VU_LIT_SPEC, false, c->mesh,
                               &vcb, NULL, 0u);
    }
    if (c->plan) {
        const RdDrawState ds = {0};
        return rd__ppj_cmd_sig(&ds, 1u, 1u, RDC_PARTICLES, RD_VS_VU_PARTICLE, c->plan, 1u);
    }
    return c->sig;
}

/* a picture of play as rd_ab_run.c and vuPrepassRun have it: one command whose
   draws take the n keys with the pre-pass; true where it was drawn with it */
static bool playCmd(int stage, bool scenery, const Cmd *c, const RdPipeKeyInt *keys, uint32_t n)
{
    RdPerfRecord *r = &g_rdPerf;
    memset(r, 0, sizeof(*r));
    rd__ppj_begin(r, stage, scenery, RD_AB_AUTO, false);
    const uint64_t sig = sigOf(c);
    const bool off = rd__ppj_skip(false, rd__ppj_cmd_known(sig));
    rd__ppj_cmd_begin(sig);
    for (uint32_t i = 0; i < n; i++) {
        RdPipeKeyInt k = keys[i]; /* as the draw has it: its own entry's without */
        const uint8_t own = k.vs == RD_VS_VU_PARTICLE_MAIN ? RD_VS_VU_PARTICLE : RD_VS_VU_PRELIT;
        k.vs = off ? own : k.vs;
        rd__ppj_pipeline(&k, !off, own, k.gs.program);
    }
    rd__ppj_cmd_end();
    rd__ppj_end();
    r->gpuValid = s_gpuTimes;
    r->gpuMs = off ? s_offMs : 10.0;
    r->vuTris = 1000u;
    rd__ppj_collect(r);
    return !off;
}

static bool play(int stage, bool scenery, uint64_t sig, const RdPipeKeyInt *keys, uint32_t n)
{
    return playCmd(stage, scenery, &(Cmd){.sig = sig}, keys, n);
}

/* a stage load until every pipeline asked for is made */
static void load(void)
{
    const double t0 = rd__now_ms();
    while (rd__ppj_own_left() != 0u && rd__now_ms() - t0 < 60000.0) {
        (void)picture(true);
        SDL_Delay(1);
    }
    (void)picture(false);
    CHECK(rd__ppj_own_left() == 0u, "%u not made in a load", rd__ppj_own_left());
}

int main(void)
{
    RdSettings st;
    memset(&st, 0, sizeof(st));
    st.preset = RD_PRESET_ORIGINAL;
    st.aspect = 4.0f / 3.0f;
    st.sceneScale = 1.0f;
    st.outputWidth = 640;
    st.outputHeight = 480;
    if (!rd_init(640, 448, &st, NULL)) {
        printf("rd_held_make_test: SKIP: no usable device\n");
        return 77;
    }
    CHECK(rhi_limits()->firstDrawCompiles && rd__ppj_wanted(), "not the device this is about");
    const uint32_t n = rd__enumerate_reachable(s_set, RD_PIPELINE_CACHE_MAX);
    uint32_t m = rd__vu_second_keys(s_second, SECOND);
    CHECK(m > 1u && m <= SECOND, "the second set: %u keys", m);
    uint32_t both = 0;
    for (uint32_t i = 0; i < n; i++) {
        for (uint32_t j = 0; j < m; j++) {
            both += rd__pipe_key_equal(&s_set[i], &s_second[j]);
        }
    }
    CHECK(both == 0u, "%u of the second set's %u keys in the start-up set of %u", both, m, n);
    /* the scenes start without the pre-pass: none of its shaders in the set,
       all of them in the second */
    uint32_t with[2] = {0, 0}, stages[2] = {0, 0}, draws = 0;
    for (uint32_t k = 0; k < 2u; k++) {
        for (uint32_t i = 0; i < (k ? m : n); i++) {
            const uint8_t vs = (k ? s_second : s_set)[i].vs;
            with[k] += vs == RD_VS_VU_MAIN || vs == RD_VS_VU_PARTICLE_MAIN;
            stages[k] += (vs >= RD_VS_VU_PRE_FIRST && vs <= RD_VS_VU_PRE_LAST) ||
                         vs == RD_VS_VU_TRI_RULE_PRE || vs == RD_VS_VU_TRI_TICK_PRE ||
                         vs == RD_VS_VU_TRI_PLANES_PRE || vs == RD_VS_VU_PARTICLE_PRE;
        }
    }
    CHECK(!rd_vu_prepass_on() && with[0] == 0u && stages[0] == 0u,
          "the start draws with it: %u drawing keys, %u stages in the start-up set", with[0],
          stages[0]);
    CHECK(with[1] != 0u && stages[1] == 15u, "%u drawing keys and %u stages in the second set",
          with[1], stages[1]);
    CHECK(rd_scene_way() == 1, "the pause menu's line: %d", rd_scene_way());
    /* from here the drawing keys alone, which a picture's draws ask for */
    for (uint32_t i = 0; i < m; i++) {
        if (s_second[i].vs == RD_VS_VU_MAIN || s_second[i].vs == RD_VS_VU_PARTICLE_MAIN) {
            s_second[draws++] = s_second[i];
        }
    }
    m = draws;
    CHECK(m >= 6u, "%u drawing keys: too few for what follows", m);

    /* the native draw's: each VU key of the start-up set that a native draw can
       take the place of has its native prelit and lit forms there too */
    uint32_t natives = 0, missing = 0;
    for (uint32_t i = 0; rd_native_draw_on() && i < n; i++) {
        RdPipeKeyInt k = s_set[i];
        const uint8_t fs = rd__native_fs(k.fs);
        if (k.vs < RD_VS_VU_PRELIT || k.vs > RD_VS_VU_GRID_SPEC || fs == RD_NATIVE_FS_NONE ||
            k.dst == RHI_DST_READ_STORAGE || k.gs.msaa > 1u) {
            continue;
        }
        k.fs = fs;
        k.gs.program = RD_PROG_PRELIT;
        k.gs.nodual = (uint8_t)(k.gs.nodual & ~(RD_NODUAL_NODISCARD | RD_NODUAL_FAST));
        static const uint8_t kForms[] = {RD_VS_VU_NATIVE, RD_VS_VU_NATIVE_LIT};
        for (size_t v = 0; v < sizeof(kForms); v++) {
            if (!g_rd.vs[kForms[v]].id) {
                continue;
            }
            k.vs = kForms[v];
            RdPipeKeyInt norm, have;
            (void)rd__pipeline_cached(&k, &norm);
            bool in = false;
            for (uint32_t j = 0; j < n && !in; j++) {
                (void)rd__pipeline_cached(&s_set[j], &have);
                in = rd__pipe_key_equal(&have, &norm);
            }
            natives++;
            missing += !in;
        }
    }
    CHECK(!rd_native_draw_on() || natives != 0u, "no native form asked about");
    CHECK(missing == 0u, "%u of %u native forms not in the start-up set", missing, natives);

    /* the draws' two are the set's last, the other asked for first */
    const RdPipeKeyInt other = s_second[0], own[2] = {s_second[m - 1u], s_second[m - 2u]};
    CHECK(rd__pipeline_twin(&other).id == 0u, "made when asked for");
    play(3, true, 1u, own, 2u);
    CHECK(rd__ppj_own_left() == 2u && !cached(&own[0]) && !cached(&own[1]), "%u asked for",
          rd__ppj_own_left());
    uint32_t made = 0;
    for (int i = 0; i < 200; i++) {
        made += picture(false);
    }
    CHECK(made == 0u, "%u made between pictures of play", made);
    double t0 = rd__now_ms();
    while (rd__now_ms() - t0 < RD_HELD_LEAD_MS + 200.0) {
        made += picture(true);
        SDL_Delay(5);
    }
    CHECK(made == 0u, "%u made at the start-up screen", made);
    (void)picture(false);

    rd__ab_scene(4, 0); /* a stage is named: the game runs */
    t0 = rd__now_ms();
    uint32_t pictures = 0, most = 0, early = 0;
    bool last = false;
    while (made < 3u && rd__now_ms() - t0 < 100000.0) {
        const uint32_t c = picture(true);
        early += rd__now_ms() - t0 < RD_HELD_LEAD_MS ? c : 0u;
        most = c > most ? c : most;
        made += c;
        if (c != 0u && made == 2u) {
            last = cached(&own[0]) && cached(&own[1]) && !cached(&other);
        }
        pictures++;
        SDL_Delay(1);
    }
    const double heldS = (rd__now_ms() - t0) / 1000.0;
    CHECK(made == 3u && cached(&other) && rd__ppj_own_left() == 0u, "%u of 3 made in %u pictures",
          made, pictures);
    CHECK(early == 0u && most == 1u, "%u in the hold's lead, at most %u after a picture", early,
          most);
    CHECK(last, "the other was made before the draws'");
    t0 = rd__now_ms();
    while (rd__now_ms() - t0 < 300.0) {
        made += picture(true);
        SDL_Delay(1);
    }
    CHECK(made == 3u && picture(false) == 0u, "one made that nobody asked for");

    /* no GPU times: no trial, long after one is due */
    s_gpuTimes = false;
    bool busy = false;
    for (t0 = rd__now_ms(); rd__now_ms() - t0 < 3000.0; SDL_Delay(5)) {
        play(4, true, 1u, own, 2u);
        busy = busy || rd__ppj_busy();
    }
    CHECK(!busy, "a trial without GPU times");
    s_gpuTimes = true;
    /* a logo, a movie: nothing for the pre-pass, however long, begins none */
    for (t0 = rd__now_ms(); rd__now_ms() - t0 < 3000.0; SDL_Delay(5)) {
        RdPerfRecord *r = &g_rdPerf;
        memset(r, 0, sizeof(*r));
        rd__ppj_begin(r, 5, true, RD_AB_AUTO, false);
        rd__ppj_end();
        r->gpuValid = 1;
        r->gpuMs = 1.0;
        rd__ppj_collect(r);
        busy = busy || rd__ppj_busy();
    }
    CHECK(!busy, "a trial of pictures with nothing for the pre-pass");
    /* a start-up check's replay (a display change in play), without it in force */
    CHECK(!play(4, true, 1u, own, 2u), "the start's form");
    rd__check_begin((RdCheckId)0);
    CHECK(play(4, true, 1u, own, 2u) && !rd__ppj_asks(), "a check's replay is judged");
    rd__check_end((RdCheckId)0);
    CHECK(!play(4, true, 1u, own, 2u), "the picture after the check");
    /* a save state loaded in a trial */
    for (t0 = rd__now_ms(); !rd__ppj_busy() && rd__now_ms() - t0 < 10000.0; SDL_Delay(5)) {
        play(4, true, 1u, own, 2u);
    }
    CHECK(rd__ppj_busy(), "no trial with GPU times");
    rd_drop_vu_meshes(0);
    play(4, true, 1u, own, 2u);
    CHECK(!rd__ppj_busy() && !rd_vu_prepass_on(), "the trial goes on in a loaded state");

    /* a trial, the pictures without the pre-pass twice as dear */
    t0 = rd__now_ms();
    while (!rd_vu_prepass_on() && rd__now_ms() - t0 < 60000.0) {
        play(4, true, 1u, own, 2u);
        SDL_Delay(20);
    }
    CHECK(rd_vu_prepass_on() && rd_scene_way() == 3, "no answer in 60 s (way %d)", rd_scene_way());
    CHECK(play(4, true, 1u, own, 2u), "a picture of known commands drawn without the pre-pass");
    const RdPipeKeyInt miss = s_second[1];
    CHECK(!cached(&miss), "made before");
    CHECK(!play(4, true, 2u, &miss, 1u), "a new command drawn with the pre-pass");
    CHECK(rd__ppj_own_left() == 1u && !cached(&miss), "its pipeline not asked for");
    CHECK(!play(4, true, 2u, &miss, 1u), "a command whose pipeline is missing drawn with it");
    CHECK(play(4, true, 1u, own, 2u), "the known commands' picture after it");
    CHECK(rd__pipeline_twin(&miss).id == 0u && picture(false) == 0u, "made in play");
    t0 = rd__now_ms();
    while (!cached(&miss) && rd__now_ms() - t0 < 60000.0) {
        (void)picture(true);
        SDL_Delay(1);
    }
    (void)picture(false);
    CHECK(!play(4, true, 2u, &miss, 1u) && play(4, true, 2u, &miss, 1u),
          "the command once its pipeline is made: learnt without it, then with");
    /* one the pictures ask for no more is not waited for */
    const RdPipeKeyInt gone = s_second[2];
    CHECK(!play(4, true, 3u, &gone, 1u) && rd__ppj_own_left() == 1u, "not asked for");
    for (int i = 0; i < 8; i++) {
        CHECK(rd__ppj_own_left() == 1u, "given up after %d pictures", i);
        (void)play(4, true, 1u, own, 2u);
    }
    CHECK(rd__ppj_own_left() == 0u && !cached(&gone), "still waited for");

    /* a command left out of its pictures: its draw comes later */
    const RdPipeKeyInt quiet = s_second[3];
    const Cmd left = {.plan = &quiet};
    CHECK(!cached(&quiet), "made before");
    CHECK(!playCmd(4, true, &left, NULL, 0u), "a new command, left out: drawn with it");
    CHECK(!playCmd(4, true, &left, NULL, 0u), "its pipeline is missing: drawn with it");
    CHECK(rd__ppj_own_left() == 1u && picture(false) == 0u && !cached(&quiet),
          "%u queued for the next load", rd__ppj_own_left());
    load();
    CHECK(playCmd(4, true, &left, NULL, 0u), "left out for good: the pre-pass held off");
    CHECK(cached(&quiet) && playCmd(4, true, &left, &quiet, 1u), "its first draw");
    /* one whose draw asked for another pipeline than planned, then left out */
    const RdPipeKeyInt odd = gone; /* (given up, not made) */
    CHECK(!cached(&odd), "made before");
    const Cmd two = {.sig = 4u};
    CHECK(!playCmd(4, true, &two, &odd, 1u) && !playCmd(4, true, &two, NULL, 0u),
          "its pipeline is missing");
    load();
    CHECK(!playCmd(4, true, &two, NULL, 0u) && playCmd(4, true, &two, NULL, 0u),
          "left out after the load: the pre-pass held off");

    /* another mesh in the record of one drawn before */
    const bool dyn = g_rd.dynBlend;
    static float quads[3 * RD_VU_QW_LIT][4];
    RdMeshRec mesh;
    memset(&mesh, 0, sizeof(mesh));
    mesh.stream = quads;
    mesh.vertexCount = 3;
    mesh.qwPerVertex = RD_VU_QW_LIT;
    const Cmd drawn = {.mesh = &mesh};
    /* (as on a device whose pipelines hold the blend: here it is dynamic state,
       and the vertices' alpha changes no pipeline) */
    g_rd.dynBlend = false;
    const float alphas[] = {128.0f, 64.0f, 64.0f, 128.0f};
    for (uint32_t i = 0; i < 4u; i++) {
        for (uint32_t v = 0; v < 3u; v++) {
            quads[v * RD_VU_QW_LIT + 3u][3] = alphas[i];
        }
        mesh.gen++;
        mesh.streamSerial = 1000u + i;
        if (i < 2u) {
            CHECK(!playCmd(4, true, &drawn, NULL, 0u), "mesh %u in the record taken as known", i);
            CHECK(rd__ppj_own_left() != 0u && picture(false) == 0u, "mesh %u: %u queued", i,
                  rd__ppj_own_left());
            load();
        }
        CHECK(playCmd(4, true, &drawn, NULL, 0u), "mesh %u drawn without the pre-pass", i);
    }
    g_rd.dynBlend = dyn;

    /* a renderer made again: the start's form, and timed again, also after a
       hang's sign; this time without it the quicker */
    rd__ppj_stop("the GPU's own sign of a hang (a test's)", false);
    rd__ppj_renderer();
    CHECK(!rd_vu_prepass_on() && !play(4, true, 1u, own, 2u) && rd_scene_way() == 1,
          "a renderer made again (way %d)", rd_scene_way());
    s_offMs = 5.0;
    t0 = rd__now_ms();
    while (rd_scene_way() != 2 && rd__now_ms() - t0 < 60000.0) {
        play(4, true, 1u, own, 2u);
        SDL_Delay(20);
    }
    CHECK(rd_scene_way() == 2 && !rd_vu_prepass_on(), "not timed again: way %d", rd_scene_way());
    printf("rd_held_make_test: 3 of %u made in %u held pictures, %.1f s\n", m, pictures, heldS);
    rd_shutdown();
    if (failures) {
        printf("rd_held_make_test: %d failures\n", failures);
        return 1;
    }
    printf("rd_held_make_test: all passed\n");
    return 0;
}
