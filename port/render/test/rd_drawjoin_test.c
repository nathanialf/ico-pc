/* rd_drawjoin_test.c: the draw joins' pure parts and counts
 * (port/render/rd_drawjoin.h), CPU only:
 *
 *   choice   rd_dj_choice over the environment's words: on by default, off
 *            under ICO_RD_PASS_JOIN=0 / false / off / no, off for the start
 *            under ICO_LOSS_ROW 1 and 3 (the loss ladder's words, the count
 *            and its plural), ICO_LOSS_ROW 0 on, the sabotage on with its
 *            words; the start line's words to the byte for each
 *   sets     the Vulkan backend's switch (rhi_bind_cache.h): on as read
 *            here, the bench's force off and back (its earlier choice
 *            returned), the words of the choice
 *   text     rd_dj_text on fixed sums over 10 replays, to the byte: with
 *            the calls (Vulkan), without them (another backend: no "in N
 *            calls"), no replay (empty), a buffer too short (cut, ended)
 *   pipes    rd__dj_pipe_note: a change counted once (a repeat of the same
 *            pipeline not), a key that differs from the one before in the
 *            depth test and write alone counted as such, one that differs
 *            in the mask too not, a pipeline without a key not; the same
 *            pipeline bound under another key (the blend set dynamically)
 *            no change, and rd__dj_bound's key the one bound last
 *   groups   rd__dj_group_note over replays: a group made by one of the two
 *            replays before that made groups is alike, another texture,
 *            offset or layout not, a group never made not; the made and
 *            alike counts
 *   sums     rd__dj_add of two records and rd__dj_block's clause from them,
 *            the sums cleared after; nothing without a set bound
 *   stats    rd__dj_stats_text on a record: the words rd_drawjoin_ab parses
 * A mutation of any count or word fails its check here.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_drawjoin.h"
#include "rhi_bind_cache.h"
#include "../../test/ico_check.h"

static void checkChoice(void)
{
    char why[256];
    bool drop = true;
    CHECK(rd_dj_choice(NULL, NULL, NULL, why, sizeof(why), &drop) == 1);
    CHECK(!drop);
    CHECK_STR(why, "on (a run of the same two pipelines as the run before it in the pass: every "
                   "colour pass, then every alpha pass)");
    const char *offs[] = {"0", "false", "off", "no"};
    for (int i = 0; i < 4; i++) {
        CHECK(rd_dj_choice(offs[i], NULL, NULL, why, sizeof(why), &drop) == 0, "%s", offs[i]);
        CHECK_STR(why, "off (ICO_RD_PASS_JOIN=0: each run's two passes together)");
    }
    CHECK(rd_dj_choice("1", "1", NULL, why, sizeof(why), &drop) == 0);
    CHECK_STR(why, "off for this start (the loss ladder: 1 start in a row before this one lost "
                   "the graphics device or hung its driver, ICO_LOSS_ROW 1; nothing written to "
                   "the settings)");
    CHECK(rd_dj_choice(NULL, "3", "drop", why, sizeof(why), &drop) == 0);
    CHECK(!drop);
    CHECK_STR(why, "off for this start (the loss ladder: 3 starts in a row before this one lost "
                   "the graphics device or hung its driver, ICO_LOSS_ROW 3; nothing written to "
                   "the settings)");
    CHECK(rd_dj_choice(NULL, "0", NULL, why, sizeof(why), &drop) == 1);
    CHECK(rd_dj_choice(NULL, NULL, "drop", why, sizeof(why), &drop) == 1);
    CHECK(drop);
    CHECK_STR(why, "on with the tests' sabotage (ICO_RD_PASS_JOIN_SABOTAGE=drop: the first held "
                   "alpha pass of every stretch not drawn)");
    CHECK(rd_dj_choice(NULL, NULL, "other", why, sizeof(why), &drop) == 1);
    CHECK(!drop);
}

static void checkSets(void)
{
    /* this test's environment sets neither ICO_RHI_BIND_JOIN nor ICO_LOSS_ROW */
    CHECK(rhi_bind_join_enabled());
    CHECK(!rhi_bind_join_sabotage());
    CHECK_STR(rhi_bind_join_words(), "on (consecutive changed sets in one call)");
    CHECK(rhi_bind_join_force(0) == 1);
    CHECK(!rhi_bind_join_enabled());
    CHECK(rhi_bind_join_force(-1) == 0);
    CHECK(rhi_bind_join_enabled());
}

static void checkText(void)
{
    const RdDjSums s = {.joinable = 420,
                        .joined = 410,
                        .fewer = 820,
                        .sets = 8900,
                        .calls = 7300,
                        .offsetOnly = 6100,
                        .pipeChanges = 6740,
                        .pipeDepth = 30,
                        .made = 640,
                        .alike = 580};
    char out[1024];
    size_t n = rd_dj_text(out, sizeof(out), &s, 10.0, "on", "on", false);
    const char *want =
        "; draw joins: 41.0 two-pass runs a replay drawn pass by pass after the run before, of "
        "42.0 that could (82.0 pipeline binds fewer; on), descriptor sets: 890.0 bound in 730.0 "
        "calls (together on), 610.0 a set bound again with new offsets alone; pipeline changes: "
        "674.0, 3.0 of them in the depth state alone (dynamic depth off); bind groups: 58.0 of "
        "64.0 made as one of the two pictures before made it";
    CHECK_STR(out, want);
    CHECK(n == strlen(want), "%zu", n);
    RdDjSums t = s;
    t.calls = 0; /* another backend counts no calls */
    (void)rd_dj_text(out, sizeof(out), &t, 10.0, "off: ICO_RD_PASS_JOIN=0", "off", true);
    CHECK_STR(out,
              "; draw joins: 41.0 two-pass runs a replay drawn pass by pass after the run before, "
              "of 42.0 that could (82.0 pipeline binds fewer; off: ICO_RD_PASS_JOIN=0), "
              "descriptor sets: 890.0 bound, 610.0 a set bound again with new offsets alone; "
              "pipeline changes: 674.0, 3.0 of them in the depth state alone (dynamic depth on); "
              "bind groups: 58.0 of 64.0 made as one of the two pictures before made it");
    CHECK(rd_dj_text(out, sizeof(out), &s, 0.0, "on", "on", false) == 0);
    CHECK_STR(out, "");
    char shortBuf[40];
    n = rd_dj_text(shortBuf, sizeof(shortBuf), &s, 10.0, "on", "on", false);
    CHECK(n < sizeof(shortBuf) && strlen(shortBuf) == sizeof(shortBuf) - 1u, "%zu %zu", n,
          strlen(shortBuf));
}

static void checkPipes(void)
{
    memset(&g_rdPerf, 0, sizeof(g_rdPerf));
    RdPipeKeyInt a;
    memset(&a, 0, sizeof(a));
    a.gs.ztst = 2;
    a.gs.zwrite = 1;
    a.gs.colorMask = 7;
    RdPipeKeyInt b = a;
    b.gs.ztst = 3;
    b.gs.zwrite = 0;
    RdPipeKeyInt c = b;
    c.gs.colorMask = 8;
    rd__dj_pipe_note((RhiPipeline){11}, &a);
    rd__dj_pipe_note((RhiPipeline){11}, &a); /* the same: not a change */
    rd__dj_pipe_note((RhiPipeline){12}, &b); /* the depth alone */
    rd__dj_pipe_note((RhiPipeline){13}, &c); /* the mask too */
    rd__dj_pipe_note((RhiPipeline){14}, NULL);
    rd__dj_pipe_note((RhiPipeline){15}, &c); /* after a pipeline without a key */
    CHECK(g_rdPerf.djPipeChanges == 5u, "%u", g_rdPerf.djPipeChanges);
    CHECK(g_rdPerf.djPipeDepth == 1u, "%u", g_rdPerf.djPipeDepth);

    /* one object under two keys (the blend set dynamically): not a change,
       and rd__dj_bound has the key bound last, not the object's first */
    RdPipeKeyInt opaque = c, blended = c, got;
    opaque.gs.blend = RD_BLEND_COUNT;
    blended.gs.blend = RD_BLEND_LERP_AS;
    RhiPipeline p = {0};
    rd__dj_pipe_note((RhiPipeline){16}, &opaque);
    rd__dj_pipe_note((RhiPipeline){16}, &blended);
    CHECK(rd__dj_bound(&p, &got) && p.id == 16u, "%u", p.id);
    CHECK(got.gs.blend == RD_BLEND_LERP_AS, "%u", (unsigned)got.gs.blend);
    rd__dj_pipe_note((RhiPipeline){16}, &opaque);
    CHECK(rd__dj_bound(&p, &got) && got.gs.blend == RD_BLEND_COUNT, "%u", (unsigned)got.gs.blend);
    rd__dj_pipe_note((RhiPipeline){16}, NULL);
    CHECK(!rd__dj_bound(&p, &got), "a bind without a key");
    CHECK(g_rdPerf.djPipeChanges == 6u, "%u", g_rdPerf.djPipeChanges);
}

static void bindings(RhiBinding b[2], uint32_t tex, uint64_t off)
{
    memset(b, 0, 2 * sizeof(RhiBinding));
    b[0].slot = 0;
    b[0].type = RHI_BIND_SAMPLED_TEXTURE;
    b[0].texture.id = tex;
    b[1].slot = 1;
    b[1].type = RHI_BIND_UNIFORM_BUFFER_DYNAMIC;
    b[1].buffer.id = 9;
    b[1].offset = off;
    b[1].size = 256;
}

static void checkGroups(void)
{
    RhiBinding b[2];
    memset(&g_rdPerf, 0, sizeof(g_rdPerf));
    g_rd.replayCounter = 100;
    bindings(b, 5, 0);
    rd__dj_group_note(3, b, 2); /* replay 100: new */
    g_rd.replayCounter = 101;
    bindings(b, 6, 0);
    rd__dj_group_note(3, b, 2); /* new */
    bindings(b, 5, 0);
    rd__dj_group_note(3, b, 2); /* alike: 100's */
    g_rd.replayCounter = 102;
    rd__dj_group_note(3, b, 2); /* alike: 101's */
    bindings(b, 6, 256);
    rd__dj_group_note(3, b, 2); /* another offset: new */
    bindings(b, 6, 0);
    rd__dj_group_note(4, b, 2); /* another layout: new */
    CHECK(g_rdPerf.djGroupsMade == 6u, "%u", g_rdPerf.djGroupsMade);
    CHECK(g_rdPerf.djGroupsAlike == 2u, "%u", g_rdPerf.djGroupsAlike);
    g_rd.replayCounter = 103;
    g_rd.replayCounter = 104;
    bindings(b, 5, 0);
    rd__dj_group_note(3, b, 2); /* 101 and 102 back: replay 103 made nothing, so 102's and 101's
                                   tables are the two before (alike) */
    g_rd.replayCounter = 105;
    rd__dj_group_note(3, b, 2); /* 104's: alike */
    g_rd.replayCounter = 108;
    bindings(b, 7, 0);
    rd__dj_group_note(3, b, 2); /* never made: new */
    CHECK(g_rdPerf.djGroupsMade == 9u, "%u", g_rdPerf.djGroupsMade);
    CHECK(g_rdPerf.djGroupsAlike == 4u, "%u", g_rdPerf.djGroupsAlike);
}

static void checkSums(void)
{
    RdPerfRecord a, b;
    memset(&a, 0, sizeof(a));
    a.djJoinable = 3;
    a.djJoined = 2;
    a.djBindsFewer = 4;
    a.bindGroupBinds = 100;
    a.bindGroupCalls = 80;
    a.bindGroupOffsetBinds = 60;
    a.djPipeChanges = 70;
    a.djPipeDepth = 1;
    a.djGroupsMade = 10;
    a.djGroupsAlike = 9;
    b = a;
    b.djJoined = 3;
    b.djBindsFewer = 6;
    rd__dj_add(&a);
    rd__dj_add(&b);
    char out[1024] = "x";
    size_t at = 1;
    rd__dj_block(out, sizeof(out), &at, 2);
    const char *want =
        "x; draw joins: 2.5 two-pass runs a replay drawn pass by pass after the run before, of "
        "3.0 that could (5.0 pipeline binds fewer; ";
    CHECK(strncmp(out, want, strlen(want)) == 0, "%s", out);
    CHECK(strstr(out, "descriptor sets: 100.0 bound in 80.0 calls (together on), 60.0 a set bound "
                      "again with new offsets alone; pipeline changes: 70.0, 1.0 of them in the "
                      "depth state alone (dynamic depth ") != NULL,
          "%s", out);
    CHECK(strstr(out, "bind groups: 9.0 of 10.0 made as one of the two pictures before made it") !=
              NULL,
          "%s", out);
    CHECK(at == strlen(out), "%zu %zu", at, strlen(out));
    /* cleared: the next block has nothing */
    char again[64] = "";
    size_t at2 = 0;
    rd__dj_block(again, sizeof(again), &at2, 2);
    CHECK(at2 == 0u && again[0] == '\0', "%s", again);
}

static void checkStats(void)
{
    RdPerfRecord r;
    memset(&r, 0, sizeof(r));
    r.djJoined = 7;
    r.djJoinable = 8;
    r.djBindsFewer = 14;
    r.bindGroupBinds = 900;
    r.bindGroupCalls = 750;
    r.bindGroupOffsetBinds = 600;
    r.djPipeChanges = 660;
    r.djPipeDepth = 2;
    r.djGroupsAlike = 0;
    r.djGroupsMade = 64;
    char out[512];
    (void)rd__dj_stats_text(&r, out, sizeof(out));
    char want[512];
    snprintf(want, sizeof(want),
             "draw joins: 7 of 8 two-pass runs drawn pass by pass after the run before (14 "
             "pipeline binds fewer, %s), descriptor sets 900 bound in 750 calls (together on), 600 "
             "a set bound again with new offsets alone, 660 pipeline changes (2 in the depth state "
             "alone), 0 of 64 bind groups made as one of the two replays before made it",
             rd__dj_batch_on() ? "on" : "off");
    CHECK_STR(out, want);
}

int main(void)
{
    checkChoice();
    checkSets();
    checkText();
    checkPipes();
    checkGroups();
    checkSums();
    checkStats();
    return ico_check_summary("rd_drawjoin_test");
}
