/* rd_hold_test: the paused scene's hold, its CPU half (rd_hold_key.c), on
 * frames recorded without a device.
 *
 *   counters    a texture made, given the same texels (no change), new
 *               texels, a rectangle of the same and of new texels,
 *               destroyed; a mesh made, morphed to the same stream (no
 *               change) and to another, destroyed: each change moves its
 *               counter by one, an unchanged write by none
 *   lists key   two ticks with the same scene and another menu: one key;
 *               the menu's payload recorded before the scene's (every
 *               offset moved): the same key; one scene sprite's colour, one
 *               scene state command (the blend's FIX) and one command more:
 *               another key each
 *   state key   a setting changed and back
 *   scratch     a mesh draw: its live mesh written again keeps the key; as
 *               the interpolation's scratch mesh (transient) the key holds
 *               while it is rewritten with the same bytes (a new serial),
 *               and one byte of its stream, an index, a batch word, its
 *               tiles or the draw's payload gives another (the sabotage
 *               twins)
 *   scan        a plain frame: qualifies, list 11's draws counted; the aura
 *               into FEED128: FEED128 carried; the motion blur reading
 *               DISPLAY: the picture before; a list 11 sprite with a Z
 *               test on SCENE's depth, one reading WORK0, one drawn into
 *               WORK0: list 11 refused, its command named; a keep frame
 *   decision    rd__hold_why for every input in its order
 *   moved       what moved the key: nothing (another menu), a command (one
 *               colour word, at its index), a list's length, over the cap
 *   shown again a keep frame with no command is not the pause's end; one
 *               with a command is (the sabotage twin)
 *   phone       the paused Pixel 4 XL's pictures at Frame rate 60 through
 *               rd__interp_frame: a tick picture, an in-between picture and
 *               a picture shown again each tick, the aura's head copy turned
 *               at every in-between picture and a morph part drawn from its
 *               two packets in turn, the shadow count (a temporary target,
 *               a new id at every tick) in list 3 and the room's recorded
 *               camera blended at alpha 0.43 and 0.92: every key the
 *               picture before's, most pictures held, one first, the
 *               camera blended to its own bits; the other packet with
 *               another shape keys apart (the sabotage twin)
 *   uploads     the phone sequence reads the upload facts as rd_hold.c does,
 *               the menu's page (list 11) given new texels at every tick and
 *               the shadow count's view destroyed with its temporary: no
 *               refusal; the twin: a room texture list 0 reads given new
 *               texels refuses at that picture alone, named; the same texels
 *               written again refuse nothing
 *   temps       a frame's temporaries recorded again (new ids): one key;
 *               another size, one temporary for two, a target kept across
 *               frames made again: another (the sabotage twins)
 *   cmd diff    the moved line's field: a target id, a byte, none; the
 *               camera's word
 *   feed pair   FEED128 and FEED_HELD the same bytes in a readback: one; a
 *               byte apart or one of them missing: not (the sabotage twins)
 *   diff        the self-test's difference (rd_hold_diff.c): per channel,
 *               the largest, the box, the 4:3 centre and the sides, the
 *               first pixels, the words, the three PNGs written and named
 */
#include <stdio.h>
#include <string.h>

#include "rd_hold.h"
#include "rd_mesh.h"
#include "rd_internal.h"
#include "rd_tex_need.h"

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

#define TW 256
#define TH 128
#define OX ((2048 - TW / 2) * 16)
#define OY ((2048 - TH / 2) * 16)

static void sprite(int x0, int y0, int x1, int y1, const uint8_t c[4])
{
    RdScreenVtx v[2];
    memset(v, 0, sizeof(v));
    v[0].x = OX + x0 * 16;
    v[0].y = OY + y0 * 16;
    v[1].x = OX + x1 * 16;
    v[1].y = OY + y1 * 16;
    v[0].q = v[1].q = 1.0f;
    memcpy(v[0].rgba, c, 4);
    memcpy(v[1].rgba, c, 4);
    rd_screen_prims(RD_PRIM_SPRITES, v, 2, RD_SPACE_UI, 0, 0);
}

/* what a frame holds besides its plain scene and menu */
enum {
    F_MENU_FIRST = 1,  /* the menu's sprite recorded before the scene's */
    F_AURA = 2,        /* an aura post into FEED128 in list 8 */
    F_BLUR = 4,        /* a motion blur reading DISPLAY in list 7 */
    F_MENU_ZTEST = 8,  /* the menu sprite under a Z GEQUAL test on SCENE's depth */
    F_MENU_WORK0 = 16, /* the menu sprite reads WORK0 */
    F_MENU_INTO = 32,  /* the menu sprite drawn into WORK0 */
    F_FIX = 64,        /* the scene's blend FIX 0x40 instead of 0x80 */
    F_MORE = 128,      /* one scene sprite more */
};

static void scene(uint8_t blue, int flags)
{
    static const uint8_t black[4] = {0, 0, 0, 0x80};
    const uint8_t c[4] = {90, 90, blue, 0x80};
    rd_select_list(0);
    rd_set_target(rd_target(RD_TARGET_SCENE), rd_target(RD_TARGET_SCENE), TW, TH, 0);
    rd_clear_target(rd_target(RD_TARGET_SCENE), black, 1, 0);
    rd_test_gs(RD_TEST_Z_ALWAYS);
    rd_z_write(0);
    rd_blend(RD_BLEND_LERP_AS, (flags & F_FIX) ? 0x40 : 0x80, 0);
    rd_texture_off();
    sprite(10, 10, 60, 40, c);
    if (flags & F_MORE) {
        sprite(70, 10, 90, 40, c);
    }
    RdPostParams pp;
    memset(&pp, 0, sizeof(pp));
    pp.fix = 0x20;
    pp.blend = RD_BLEND_LERP_FIX;
    pp.scalar[2] = 1.0f;
    if (flags & F_BLUR) {
        rd_select_list(7);
        rd_blend_func(RD_BLEND_LERP_FIX, 0x20);
        rd_texture(rd_target_texture(rd_target(RD_TARGET_DISPLAY), RD_VIEW_RGB24_TA0),
                   RD_TEXFN_MODULATE, RD_TCC_RGBA);
        rd_post(RD_POST_MOTION_BLUR, &pp);
        rd_texture_off();
    }
    if (flags & F_AURA) {
        rd_select_list(8);
        rd_set_target(rd_target(RD_TARGET_FEED128), (RdTarget){0}, 128, 128, 0);
        rd_post(RD_POST_AURA, &pp);
    }
}

static void menu(uint8_t red, int flags)
{
    const uint8_t c[4] = {red, 20, 20, 0x80};
    rd_select_list(11);
    if (flags & F_MENU_INTO) {
        rd_set_target(rd_target(RD_TARGET_WORK0), (RdTarget){0}, TW, TH, 0);
    } else {
        rd_set_target(rd_target(RD_TARGET_SCENE), rd_target(RD_TARGET_SCENE), TW, TH, 0);
    }
    rd_test_gs((flags & F_MENU_ZTEST) ? RD_TEST_Z_GEQUAL : RD_TEST_Z_ALWAYS);
    if (flags & F_MENU_WORK0) {
        rd_texture(rd_target_texture(rd_target(RD_TARGET_WORK0), RD_VIEW_RGBA), RD_TEXFN_MODULATE,
                   RD_TCC_RGBA);
    } else {
        rd_texture_off();
    }
    sprite(100, 50, 120, 60, c);
    rd_texture_off();
}

static const RdFrame *frame(uint8_t blue, uint8_t red, int flags, int keep)
{
    rd_begin_frame();
    if (flags & F_MENU_FIRST) {
        menu(red, flags);
        scene(blue, flags);
    } else {
        scene(blue, flags);
        menu(red, flags);
    }
    rd_end_frame(keep);
    return rd__last_frame();
}

static uint64_t keyOf(uint8_t blue, uint8_t red, int flags)
{
    return rd__hold_lists_key(frame(blue, red, flags, 0));
}

static void testCounters(void)
{
    uint8_t px[16 * 16 * 4];
    memset(px, 7, sizeof(px));
    uint64_t t0 = rd__hold_tex_gen();
    const RdTex tex = rd_create_texture(16, 16, px, (RdTexA)0, "hold test");
    CHECK(tex.id != 0, "a texture");
    CHECK(rd__hold_tex_gen() == t0 + 1, "made: one change (%llu)",
          (unsigned long long)(rd__hold_tex_gen() - t0));
    t0 = rd__hold_tex_gen();
    rd_update_texture(tex, px);
    CHECK(rd__hold_tex_gen() == t0, "the same texels: no change");
    px[5] = 9;
    rd_update_texture(tex, px);
    CHECK(rd__hold_tex_gen() == t0 + 1, "new texels: one change");
    t0 = rd__hold_tex_gen();
    rd_update_texture_rect(tex, 0, 0, 2, 2, px);
    CHECK(rd__hold_tex_gen() == t0, "a rectangle of the same texels: no change");
    uint8_t four[2 * 2 * 4];
    memset(four, 200, sizeof(four));
    rd_update_texture_rect(tex, 0, 0, 2, 2, four);
    CHECK(rd__hold_tex_gen() == t0 + 1, "a rectangle of new texels: one change");
    int what = -1;
    CHECK(rd__hold_tex_serial(tex.id, &what) == rd__hold_tex_gen() && what == RD_HOLD_TEX_TEXELS,
          "its serial the last change's, new texels (%d)", what);
    t0 = rd__hold_tex_gen();
    const uint64_t gone = rd__hold_tex_count(RD_HOLD_TEX_GONE);
    rd_destroy_texture(tex);
    CHECK(rd__hold_tex_gen() == t0 + 1, "destroyed: one change");
    CHECK(rd__hold_tex_count(RD_HOLD_TEX_GONE) == gone + 1, "counted as destroyed");

    /* a mesh of 3 vertices of one quadword, one batch whose tag is
       quadword 0 of the update's stream (the vertices from quadword 1) */
    float stream[3][4], qw[4][4];
    memset(stream, 0, sizeof(stream));
    for (int i = 0; i < 3; i++) {
        stream[i][0] = (float)i;
    }
    const uint32_t index[3] = {0, 1, 2};
    RdVuBatchRec b;
    memset(&b, 0, sizeof(b));
    b.indexCount = 3;
    b.vertexCount = 3;
    /* a mesh's own writes are the lists key's (its stream's bytes): counted
       apart (rd__hold_mesh_writes), not as a change the key does not read */
    const uint64_t g0 = rd__hold_mesh_gen();
    uint64_t m0 = rd__hold_mesh_writes();
    const uint32_t id = rd__vu_mesh_create_raw(stream, 3, 1, index, 3, &b, 1, "hold test");
    CHECK(id != 0, "a mesh");
    CHECK(rd__hold_mesh_writes() == m0 + 1, "made: one write (%llu)",
          (unsigned long long)(rd__hold_mesh_writes() - m0));
    memset(qw, 0, sizeof(qw));
    memcpy(qw[1], stream, sizeof(stream));
    m0 = rd__hold_mesh_writes();
    CHECK(rd_update_vu_mesh((RdMesh){id}, (const float (*)[4])qw), "morphed");
    CHECK(rd__hold_mesh_writes() == m0, "morphed to the same stream: no write");
    qw[2][1] = 5.0f;
    CHECK(rd_update_vu_mesh((RdMesh){id}, (const float (*)[4])qw), "morphed again");
    CHECK(rd__hold_mesh_writes() == m0 + 1, "another stream: one write");
    m0 = rd__hold_mesh_writes();
    rd_destroy_vu_mesh((RdMesh){id});
    CHECK(rd__hold_mesh_writes() == m0 + 1, "destroyed: one write");
    CHECK(rd__hold_mesh_gen() == g0, "none of them a change the key does not read");
}

static void testKeys(void)
{
    /* the start state is the frame before's end: one frame first, so every
       frame compared starts from the same */
    (void)keyOf(90, 200, 0);
    const uint64_t base = keyOf(90, 200, 0);
    CHECK(keyOf(90, 200, 0) == base, "the same scene and menu, the next tick: one key");
    CHECK(keyOf(90, 10, 0) == base, "another menu: the same key");
    CHECK(keyOf(90, 10, F_MENU_FIRST) == base, "the menu recorded first: the same key");
    CHECK(keyOf(91, 200, 0) != base, "one colour word of the scene: another key");
    CHECK(keyOf(90, 200, F_FIX) != base, "one state command of the scene: another key");
    CHECK(keyOf(90, 200, F_MORE) != base, "one scene command more: another key");
    const uint64_t s0 = rd__hold_state_key();
    CHECK(rd__hold_state_key() == s0, "the state key again: the same");
    g_rd.settings.fullPixel ^= 1;
    CHECK(rd__hold_state_key() != s0, "a setting changed: another state key");
    g_rd.settings.fullPixel ^= 1;
    CHECK(rd__hold_state_key() == s0, "the setting back: the same state key");
}

/* a mesh draw's key and the interpolation's scratch meshes (rd_interp.c
   morphDraw: one id rewritten at every present, transient) */
static void testScratch(void)
{
    float stream[3][4];
    memset(stream, 0, sizeof(stream));
    const uint32_t index[3] = {0, 1, 2};
    RdVuBatchRec b;
    memset(&b, 0, sizeof(b));
    b.indexCount = 3;
    b.vertexCount = 3;
    const uint32_t id = rd__vu_mesh_create_raw(stream, 3, 1, index, 3, &b, 1, "hold scratch");
    RdMeshRec *m = rd__mesh_rec(id);
    CHECK(id != 0 && m != NULL, "a mesh");
    if (!m) {
        return;
    }
    static uint8_t payload[sizeof(RdVuPayload) + sizeof(RdVuBlock)];
    static RdCmd c;
    static RdFrame f;
    memset(&c, 0, sizeof(c));
    c.type = RDC_MESH;
    c.u[0] = id;
    c.u[1] = 0;
    c.u[2] = (uint32_t)sizeof(payload);
    f.lists[0].cmds = &c;
    f.lists[0].count = 1;
    f.payload = payload;
    f.payloadSize = (uint32_t)sizeof(payload);
    const uint64_t live = rd__hold_lists_key(&f);
    rd__mesh_stream_written(m);
    CHECK(rd__hold_lists_key(&f) == live,
          "a live mesh written again: the same key (its changes are the mesh counter's)");
    m->transient = 1;
    const uint64_t s0 = rd__hold_lists_key(&f);
    CHECK(rd__hold_lists_key(&f) == s0, "a scratch mesh not rewritten: the same key");
    /* the next present's scratchFor: the same bytes copied in again, a new
       serial (a mesh the game writes every tick, the scene still) */
    rd__mesh_stream_written(m);
    CHECK(rd__hold_lists_key(&f) == s0,
          "a scratch mesh rewritten with the same bytes (the next present): the same key");
    /* the sabotage twins: one byte of what the draw reads from it */
    uint8_t *sb = (uint8_t *)m->stream;
    sb[5] ^= 1u;
    rd__mesh_stream_written(m);
    CHECK(rd__hold_lists_key(&f) != s0, "one byte of the scratch mesh's stream: another key");
    sb[5] ^= 1u;
    CHECK(rd__hold_lists_key(&f) == s0, "the byte back: the same key");
    m->index[1] ^= 1u;
    CHECK(rd__hold_lists_key(&f) != s0, "one index of the scratch mesh: another key");
    m->index[1] ^= 1u;
    m->batches[0].firstVertex ^= 1u;
    CHECK(rd__hold_lists_key(&f) != s0, "one batch word of the scratch mesh: another key");
    m->batches[0].firstVertex ^= 1u;
    m->tiledFrom ^= 1u;
    CHECK(rd__hold_lists_key(&f) != s0, "the scratch mesh's tiles: another key");
    m->tiledFrom ^= 1u;
    CHECK(rd__hold_lists_key(&f) == s0, "every field back: the same key");
    payload[3] ^= 1u;
    CHECK(rd__hold_lists_key(&f) != s0, "one payload byte of the draw: another key");
    payload[3] ^= 1u;
    m->transient = 0;
    rd_destroy_vu_mesh((RdMesh){id});
}

static void testScan(void)
{
    RdHoldScan s;
    CHECK(rd__hold_scan(frame(90, 200, 0, 0), &s) == RD_HOLD_RULE_OK, "a plain frame qualifies");
    CHECK(s.crossN == 0 && s.menuDraws == 1, "nothing carried (%u), list 11's draw (%u)", s.crossN,
          s.menuDraws);
    CHECK(rd__hold_scan(frame(90, 200, F_AURA, 0), &s) == RD_HOLD_RULE_OK, "the aura qualifies");
    CHECK(s.crossN == 1 && s.cross[0] == rd_target(RD_TARGET_FEED128).id,
          "FEED128 carried (%u targets)", s.crossN);
    CHECK(rd__hold_scan(frame(90, 200, F_BLUR, 0), &s) == RD_HOLD_RULE_PICTURE,
          "the motion blur reads the picture before");
    CHECK(rd__hold_scan(frame(90, 200, F_MENU_ZTEST, 0), &s) == RD_HOLD_RULE_MENU &&
              s.badList == 11,
          "a Z test in list 11 refused (list %d)", s.badList);
    CHECK(rd__hold_scan(frame(90, 200, F_MENU_WORK0, 0), &s) == RD_HOLD_RULE_MENU,
          "list 11 reading WORK0 refused");
    CHECK(rd__hold_scan(frame(90, 200, F_MENU_INTO, 0), &s) == RD_HOLD_RULE_MENU,
          "list 11 drawing into WORK0 refused");
    CHECK(rd__hold_scan(frame(90, 200, 0, 1), &s) == RD_HOLD_RULE_KEEP, "a keep frame");
}

static RdHoldIn held(void)
{
    RdHoldIn in;
    memset(&in, 0, sizeof(in));
    in.paused = in.on = in.device = in.take = in.settled = true;
    in.rule = RD_HOLD_RULE_OK;
    in.lists = in.refLists = 11;
    in.state = in.refState = 12;
    in.meshGen = in.refMeshGen = 13;
    in.texGen = in.refTexGen = 14;
    return in;
}

static void testDecision(void)
{
    RdHoldIn in = held();
    CHECK(rd__hold_why(&in) == RD_HOLD_HELD, "every fact holds: held");
    in = held();
    in.paused = false;
    CHECK(rd__hold_why(&in) == RD_HOLD_NOT_PAUSED, "not paused");
    in = held();
    in.on = false;
    CHECK(rd__hold_why(&in) == RD_HOLD_OFF, "off");
    in = held();
    in.device = false;
    CHECK(rd__hold_why(&in) == RD_HOLD_DEVICE, "the device");
    in = held();
    in.rule = RD_HOLD_RULE_PICTURE;
    CHECK(rd__hold_why(&in) == RD_HOLD_PICTURE, "the picture before");
    in = held();
    in.rule = RD_HOLD_RULE_MENU;
    CHECK(rd__hold_why(&in) == RD_HOLD_MENU, "the menu's lists");
    in.rule = RD_HOLD_RULE_KEEP;
    CHECK(rd__hold_why(&in) == RD_HOLD_MENU, "a keep frame: the lists the hold cannot keep");
    in = held();
    in.take = false;
    CHECK(rd__hold_why(&in) == RD_HOLD_FIRST, "no copy yet: first");
    in = held();
    in.lists ^= 1;
    CHECK(rd__hold_why(&in) == RD_HOLD_LISTS, "lists differ");
    in = held();
    in.state ^= 1;
    CHECK(rd__hold_why(&in) == RD_HOLD_SETTINGS, "settings");
    in = held();
    in.meshGen++;
    CHECK(rd__hold_why(&in) == RD_HOLD_UPLOADS, "a mesh changed");
    in = held();
    in.texGen++;
    CHECK(rd__hold_why(&in) == RD_HOLD_UPLOADS, "a texture changed");
    in = held();
    in.texWaiting = true;
    CHECK(rd__hold_why(&in) == RD_HOLD_UPLOADS, "a texture waits for its upload");
    in = held();
    in.settled = false;
    CHECK(rd__hold_why(&in) == RD_HOLD_FEEDBACK, "the feedback not settled");
    /* the order: a list change outranks a texture change */
    in = held();
    in.lists ^= 1;
    in.texGen++;
    CHECK(rd__hold_why(&in) == RD_HOLD_LISTS, "lists first");
    for (int w = 0; w < RD_HOLD_COUNT; w++) {
        CHECK(strcmp(rd__hold_why_text(w), "unknown") != 0, "reason %d has words", w);
    }
}

/* the copy while the scene moves (rd__hold_motion_step) over the keys of
 * recorded frames: a still sequence (the same scene under a changing menu)
 * copies at every take; a moving one (the scene's colour each picture
 * another) copies at the first change, leaves the copy out while the key
 * keeps changing and copies again once it repeats; a picture without a key
 * forgets the history */
static void testMotion(void)
{
    RdHoldMotion m;
    memset(&m, 0, sizeof(m));
    for (int i = 0; i < 6; i++) {
        /* the menu's colour moves, the scene does not: the same key */
        const uint64_t k = keyOf(40, (uint8_t)(10 + i), 0);
        CHECK(rd__hold_motion_step(&m, true, k), "still sequence: picture %d leaves the copy out",
              i);
    }
    memset(&m, 0, sizeof(m));
    const uint8_t blue[] = {10, 20, 30, 40, 50, 50, 50, 60, 70};
    const bool want[] = {true, true, false, false, false, true, true, true, false};
    int skipped = 0;
    for (unsigned i = 0; i < sizeof(blue); i++) {
        const uint64_t k = keyOf(blue[i], 9, 0);
        const bool got = rd__hold_motion_step(&m, true, k);
        skipped += !got;
        CHECK(got == want[i], "moving sequence: picture %u (blue %u) copy %d, want %d", i, blue[i],
              got, want[i]);
    }
    CHECK(skipped == 4, "moving sequence: %d copies left out, want 4", skipped);
    /* no key (the rules refused the picture): forgotten, the next copies */
    CHECK(rd__hold_motion_step(&m, false, 0), "no key: the copy taken");
    CHECK(rd__hold_motion_step(&m, true, keyOf(80, 9, 0)) &&
              rd__hold_motion_step(&m, true, keyOf(90, 9, 0)),
          "after a picture without a key: two changes copy");
    CHECK(!rd__hold_motion_step(&m, true, keyOf(100, 9, 0)), "a third change leaves it out");
    CHECK(rd__hold_moving_env("") == -1 && rd__hold_moving_env("0") == 0 &&
              rd__hold_moving_env("1") == 1,
          "ICO_RD_HOLD_MOVING words");
}

/* what moved the key (rd__hold_moved_where, pure): two recordings of one
 * scene under other menus: nothing; one colour word: a command, at the
 * sprite's index in list 0; one command more: list 0's length */
static void testMoved(void)
{
    static uint64_t ka[4096], kb[4096];
    RdHoldKeyParts a = {.cmd = ka, .cap = 4096}, b = {.cmd = kb, .cap = 4096};
    (void)keyOf(90, 200, 0); /* the start state the next frames share */
    const uint64_t k0 = rd__hold_lists_key_parts(frame(90, 200, 0, 0), &a);
    CHECK(k0 == rd__hold_lists_key(frame(90, 10, 0, 0)), "the parts' key is the key");
    (void)rd__hold_lists_key_parts(frame(90, 10, 0, 0), &b);
    int list = -9;
    uint32_t index = 99;
    CHECK(a.valid && b.valid && a.n > 4, "the parts kept (%u commands)", a.n);
    CHECK(rd__hold_moved_where(&a, &b, &list, &index) == RD_HOLD_MOVED_NONE && list == -1,
          "another menu: nothing moved");
    (void)rd__hold_lists_key_parts(frame(91, 200, 0, 0), &b);
    int why = rd__hold_moved_where(&a, &b, &list, &index);
    const RdFrame *f = frame(91, 200, 0, 0);
    CHECK(why == RD_HOLD_MOVED_CMD && list == 0 && index < f->lists[0].count &&
              f->lists[0].cmds[index].type == RDC_SCREEN,
          "one colour word: a command (%d) at list %d command %u", why, list, index);
    (void)rd__hold_lists_key_parts(frame(90, 200, F_MORE, 0), &b);
    why = rd__hold_moved_where(&a, &b, &list, &index);
    CHECK(why == RD_HOLD_MOVED_LENGTH && list == 0, "one command more: list 0's length (%d, %d)",
          why, list);
    RdHoldKeyParts small = {.cmd = kb, .cap = 2};
    (void)rd__hold_lists_key_parts(frame(90, 200, 0, 0), &small);
    CHECK(!small.valid && rd__hold_moved_where(&a, &small, &list, &index) == RD_HOLD_MOVED_UNKNOWN,
          "parts over the cap: not recorded");
    for (int w = 0; w < RD_HOLD_MOVED_COUNT; w++) {
        CHECK(strcmp(rd__hold_moved_text_of(w), "unknown") != 0, "moved part %d has words", w);
    }
}

/* a picture shown again (rd_reshow.c: a keep frame with no command) is not
 * the pause's end: no picture counted for it; its sabotage twin, a keep
 * frame with a command, still counts as not paused (the old rule) */
static void testShownAgain(void)
{
    static RdFrame empty;
    empty.keep = 1;
    const uint64_t n0 = rd__hold_count(RD_HOLD_NOT_PAUSED);
    CHECK(rd__hold_frame(&empty, 1, true) == &empty, "shown again: the frame itself");
    CHECK(rd__hold_count(RD_HOLD_NOT_PAUSED) == n0,
          "shown again: not counted as the pause's end (%llu)",
          (unsigned long long)(rd__hold_count(RD_HOLD_NOT_PAUSED) - n0));
    const RdFrame *k = frame(90, 200, 0, 1);
    CHECK(k->keep && rd__hold_frame(k, 1, true) == k, "a keep frame with commands");
    CHECK(rd__hold_count(RD_HOLD_NOT_PAUSED) == n0 + 1,
          "a keep frame with commands: counted as not paused (%llu)",
          (unsigned long long)(rd__hold_count(RD_HOLD_NOT_PAUSED) - n0));
}

/* The Pixel 4 XL's paused first room at Frame rate 60: the game records a
 * tick every 33 ms while paused, and the presenter shows each tick through
 * the interpolation (rd_interp.c rd__interp_frame) as a tick picture (the
 * tick's first present), an in-between picture (a later present) and a
 * picture shown again (rd_reshow.c's empty keep frame), in that order.  Two
 * things differ from picture to picture while the scene stands still:
 *
 *   the head copy   the aura writes FEED128, so the interpolation puts a
 *                   copy at list 0's head: FEED128 into FEED_HELD at a tick
 *                   picture, FEED_HELD into FEED128 at an in-between one
 *                   (rd_interp.c feedback)
 *   a morph part    a part with morphCount is drawn from grp->packets on
 *                   odd frames and grp->morph on even ones (RegistPacket.c,
 *                   buffer_ID = frame_count & 1): two meshes of one layout
 *                   and the same bytes, the mesh id another every tick
 *                   (the boy's "boymodel" part, key ...0308)
 *
 * Each picture's lists key and what the chain makes of it (the decision
 * rd__hold_why and the copy's rule rd__hold_motion_step, as rd__hold_frame
 * applies them: a new chain at "first" or "lists differ", its take copying
 * unless the copy is left out, the feedback taken as settled) over 12
 * ticks: most pictures must come from the held scene. */
static const char kPart;

static void identityAt(float (*m)[4], int at)
{
    for (int c = 0; c < 4; c++) {
        for (int r = 0; r < 4; r++) {
            m[at + c][r] = c == r ? 1.0f : 0.0f;
        }
    }
}

/* list 3 as the phone's paused dump has it: the shadow count, a per-frame
 * temporary target (rd_shadow_count_target, a new id at every tick: its
 * generation and often its slot), set with SCENE's depth, reset and resolved
 * into, then read as a texture in list 4 */
static void shadowCount(uint32_t w, uint32_t h)
{
    static const uint8_t c[4] = {40, 40, 40, 0x80};
    const RdTarget cnt = rd_shadow_count_target(w, h);
    rd_select_list(3);
    rd_set_target(cnt, rd_target(RD_TARGET_SCENE), TW, TH, 0);
    rd_shadow_reset();
    rd_shadow_resolve();
    rd_select_list(4);
    rd_set_target(rd_target(RD_TARGET_SCENE), rd_target(RD_TARGET_SCENE), TW, TH, 0);
    rd_texture(rd_target_texture(cnt, RD_VIEW_RGBA), RD_TEXFN_MODULATE, RD_TCC_RGBA);
    sprite(0, 0, 16, 16, c);
    rd_texture_off();
}

/* the room's camera, the same at every tick: the paused Pixel 4 XL's
 * recorded camera word for word (its paused first room's dump: the view,
 * the projection, zoom, aspect, near, far and the flag bytes); the
 * interpolation blends it at every picture */
static void stillCamera(void)
{
    static const uint32_t w[37] = {
        0xbf77ba39u, 0x3d95d8b2u, 0xbe76ff65u, 0x00000000u, 0x00000000u, 0x3f74f88fu, 0x3e949defu,
        0x00000000u, 0x3e810f19u, 0x3e8fd07du, 0xbf6d0e05u, 0x00000000u, 0xc43d5021u, 0x43f097c3u,
        0x425e7ca8u, 0x3f800000u, 0x43ec8360u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
        0x4409f74cu, 0x00000000u, 0x00000000u, 0x45000000u, 0x45000000u, 0xc57ff07eu, 0x3f800000u,
        0x00000000u, 0x00000000u, 0x4e80003fu, 0x00000000u, 0x43ec8360u, 0x40071c71u, 0x40000000u,
        0x48800000u, 0x00000000u};
    RdCamera cam;
    memset(&cam, 0, sizeof(cam));
    memcpy(&cam, w, sizeof(w) < sizeof(cam) ? sizeof(w) : sizeof(cam));
    rd_set_camera(&cam);
}

/* the pause menu's text page, drawn by list 11 alone, given new texels at
 * every tick (tick parity: two texel sets in turn); a room texture drawn
 * by list 0 (0: none) */
static void pausePage(RdTex page, int tick)
{
    uint8_t px[8 * 8 * 4];
    memset(px, (tick & 1) ? 0x40 : 0xC0, sizeof(px));
    rd_update_texture_rect(page, 0, 0, 8, 8, px);
}

/* what the replay's upload (rd_upload.c rd__upload_dirty_textures) leaves
 * on a device: no texture dirty, the levels' filter walked; a context made
 * without one uploads nothing */
static void uploaded(void)
{
    for (uint32_t i = 0; i < RD_MAX_TEXTURES; i++) {
        g_rd.textures[i].dirty = 0;
    }
    g_rd.texDirtyCount = 0;
    g_rd.texLevelsFilter = (int)g_rd.filterUpgrade;
}

static const RdFrame *pausedTick(RdMesh part, RdTex page, RdTex wall)
{
    static const uint8_t white[4] = {128, 128, 128, 0x80};
    rd_begin_frame();
    stillCamera();
    scene(90, F_AURA);
    if (wall.id) {
        rd_select_list(0);
        rd_texture(wall, RD_TEXFN_MODULATE, RD_TCC_RGBA);
        sprite(20, 20, 40, 40, white);
        rd_texture_off();
    }
    rd_select_list(0);
    RdVuDraw d;
    memset(&d, 0, sizeof(d));
    d.prog = RD_PROG_PRELIT;
    d.code = 32;
    identityAt(d.vu.mem, 4);
    identityAt(d.vu.mem, 12);
    identityAt(d.vu.mem, 16);
    identityAt(d.vu.mem, 24);
    d.vu.mem[19][0] = 2048.0f;
    d.vu.mem[19][1] = 2048.0f;
    rd_draw_vu_mesh(part, &d, RD_KEY(&kPart, 0, 32));
    shadowCount(TW, TH);
    menu(200, 0);
    if (page.id) {
        rd_select_list(11);
        rd_texture(page, RD_TEXFN_MODULATE, RD_TCC_RGBA);
        sprite(100, 70, 140, 80, white);
        rd_texture_off();
    }
    rd_end_frame(0);
    uploaded();
    return rd__last_frame();
}

typedef struct Chain {
    RdHoldMotion motion;
    bool take;
    uint64_t ref;
    RdHoldIn refIn; /* the chain's first take's upload facts */
    int counts[RD_HOLD_COUNT];
} Chain;

/* one picture (frame f, its lists key) through the chain's rules, the
 * upload facts read as rd_hold.c decide reads them: its decision */
static int chainStep(Chain *ch, const RdFrame *f, uint64_t key)
{
    const bool copyOk = rd__hold_motion_step(&ch->motion, true, key);
    RdHoldIn in;
    memset(&in, 0, sizeof(in));
    in.paused = in.on = in.device = in.settled = true;
    in.rule = RD_HOLD_RULE_OK;
    in.take = ch->take;
    in.lists = key;
    in.refLists = ch->ref;
    rd__hold_upload_facts(f, &in);
    in.refMeshGen = ch->refIn.meshGen;
    in.refTexGen = ch->refIn.texGen;
    const int why = rd__hold_why(&in);
    if (why == RD_HOLD_FIRST || why == RD_HOLD_LISTS || why == RD_HOLD_UPLOADS) {
        ch->ref = key;     /* a new chain: this picture its first take */
        ch->refIn = in;    /* rd_hold.c: s_h.meshGen, s_h.texGen */
        ch->take = copyOk; /* the copy left out: no take (rd_hold.c take) */
    } else if (why == RD_HOLD_FEEDBACK) {
        ch->take = ch->take || copyOk;
    }
    ch->counts[why]++;
    return why;
}

static void testPhoneSequence(void)
{
    float stream[3][4];
    memset(stream, 0, sizeof(stream));
    for (int i = 0; i < 3; i++) {
        stream[i][0] = (float)(i * 8);
        stream[i][1] = (float)(i & 1) * 8.0f;
    }
    const uint32_t index[3] = {0, 1, 2};
    RdVuBatchRec b;
    memset(&b, 0, sizeof(b));
    b.indexCount = 3;
    b.vertexCount = 3;
    /* the part's two packets: one layout, the same bytes */
    const RdMesh pa = {rd__vu_mesh_create_raw(stream, 3, 1, index, 3, &b, 1, "boymodel")};
    const RdMesh pb = {rd__vu_mesh_create_raw(stream, 3, 1, index, 3, &b, 1, "boymodel")};
    CHECK(pa.id && pb.id && pa.id != pb.id, "the morph part's two meshes");
    static RdFrame shown;
    shown.keep = 1;
    Chain ch;
    memset(&ch, 0, sizeof(ch));
    int pictures = 0, keyed = 0, sameAsBefore = 0;
    uint64_t before = 0;
    RdHoldKeyParts prevParts;
    memset(&prevParts, 0, sizeof(prevParts));
    bool said = false;
    /* the pause menu's page: list 11 alone draws it, new texels each tick */
    uint8_t px0[8 * 8 * 4];
    memset(px0, 0x80, sizeof(px0));
    const RdTex page = rd_create_texture(8, 8, px0, (RdTexA)0, "pause menu page");
    CHECK(page.id != 0, "the menu's page");
    const RdTex none = {0};
    pausePage(page, 1);
    (void)pausedTick(pb, page, none); /* the tick before the first */
    for (int t = 0; t < 12; t++) {
        pausePage(page, t);
        (void)pausedTick((t & 1) ? pb : pa, page, none);
        for (int k = 0; k < 2; k++) {
            /* the tick picture, then the in-between one; at 0.43 the room's
               still camera blended through rd__blend_affine came out with
               view[4] (0 recorded) -1.4e-17 and at 0.92 -4.2e-17 on the
               host before the still camera was kept to its bits: a key
               apart between a tick's two pictures, the phone's "the
               camera" moves */
            const RdFrame *f = rd__interp_frame(rd__prev_frame(), rd__last_frame(),
                                                k ? 0.92f : 0.43f, k == 0, NULL);
            CHECK(f != NULL, "tick %d picture %d: a frame", t, k);
            if (!f) {
                continue;
            }
            if (t == 0) {
                /* the head copy is there (the premise) */
                const RdCmd *c0 = &f->lists[0].cmds[0];
                CHECK(f->lists[0].count && c0->type == RDC_COPY &&
                          c0->u[0] == rd_target(k ? RD_TARGET_FEED_HELD : RD_TARGET_FEED128).id,
                      "picture %d: the interpolation's head copy (%u)", k, c0->type);
                CHECK(f->hasCamera && memcmp(f->camera.view, rd__last_frame()->camera.view,
                                             sizeof(f->camera.view)) == 0,
                      "picture %d: the room's camera, blended to its own bits", k);
                RdHoldScan s;
                CHECK(rd__hold_scan(f, &s) == RD_HOLD_RULE_OK && s.feedPair,
                      "picture %d: qualifies, the feedback pair copied", k);
            }
            static uint64_t kp[2][4096];
            RdHoldKeyParts parts = {.cmd = kp[pictures & 1], .cap = 4096};
            const uint64_t key = rd__hold_lists_key_parts(f, &parts);
            if (keyed && key != before && !said) {
                int list = -1;
                uint32_t index = 0;
                const int why = rd__hold_moved_where(&prevParts, &parts, &list, &index);
                printf("rd_hold_test: phone sequence: the first move at tick %d picture %d: %s at "
                       "list %d command %u (type %u)\n",
                       t, k, rd__hold_moved_text_of(why), list, index,
                       list >= 0 && index < f->lists[list].count
                           ? (unsigned)f->lists[list].cmds[index].type
                           : 0u);
                said = true;
            }
            prevParts = parts;
            sameAsBefore += keyed && key == before;
            keyed++;
            before = key;
            (void)chainStep(&ch, f, key);
            pictures++;
        }
        /* the picture shown again: no list, left out of the chain */
        CHECK(rd__hold_frame(&shown, 1, true) == &shown, "tick %d: shown again", t);
    }
    printf("rd_hold_test: phone sequence: %d pictures: %d held, %d first, %d lists differ, "
           "%d feedback, %d uploads; keys equal to the picture before's %d of %d\n",
           pictures, ch.counts[RD_HOLD_HELD], ch.counts[RD_HOLD_FIRST], ch.counts[RD_HOLD_LISTS],
           ch.counts[RD_HOLD_FEEDBACK], ch.counts[RD_HOLD_UPLOADS], sameAsBefore, keyed - 1);
    /* the shadow count's view destroyed with its temporary at every tick
       and the menu's page given new texels: neither is read by lists 0-10
       (the paused Pixel 4 XL: "145 replayed (... 140 uploads ...)", 0
       textures uploaded a replay) */
    CHECK(ch.counts[RD_HOLD_UPLOADS] == 0, "uploads %d times, want none",
          ch.counts[RD_HOLD_UPLOADS]);
    CHECK(sameAsBefore == keyed - 1, "every key equals the picture before's (%d of %d)",
          sameAsBefore, keyed - 1);
    CHECK(ch.counts[RD_HOLD_HELD] * 2 > pictures, "held %d of %d pictures, want above half",
          ch.counts[RD_HOLD_HELD], pictures);
    CHECK(ch.counts[RD_HOLD_FIRST] <= 1, "first %d times, want once", ch.counts[RD_HOLD_FIRST]);
    /* the sabotage twin: the part's other packet with one byte of another
       shape (a real morph) keys apart */
    RdMeshRec *mb = rd__mesh_rec(pb.id);
    if (mb) {
        (void)pausedTick(pa, none, none);
        const uint64_t ka =
            rd__hold_lists_key(rd__interp_frame(rd__prev_frame(), rd__last_frame(), 0.4f, 1, NULL));
        ((uint8_t *)mb->stream)[4] ^= 1u;
        rd__mesh_stream_written(mb);
        (void)pausedTick(pb, none, none);
        const uint64_t kb =
            rd__hold_lists_key(rd__interp_frame(rd__prev_frame(), rd__last_frame(), 0.4f, 1, NULL));
        CHECK(ka != kb, "the other packet with another shape: another key");
        ((uint8_t *)mb->stream)[4] ^= 1u;
        rd__mesh_stream_written(mb);
    }
    rd_destroy_vu_mesh(pa);
    rd_destroy_vu_mesh(pb);
    rd_destroy_texture(page);
}

/* The sabotage twin of the phone sequence's uploads: a room texture lists
 * 0-10 read, given new texels once at tick 4 and then at every tick from
 * tick 8: each change refuses the hold at its first picture ("uploads"),
 * named; the same texels written again refuse nothing */
static char s_twinText[224];

static int twinTick(Chain *ch, RdMesh part, RdTex wall)
{
    (void)pausedTick(part, (RdTex){0}, wall);
    int ups = 0;
    for (int k = 0; k < 2; k++) {
        const RdFrame *f =
            rd__interp_frame(rd__prev_frame(), rd__last_frame(), k ? 0.92f : 0.43f, k == 0, NULL);
        if (f && chainStep(ch, f, rd__hold_lists_key(f)) == RD_HOLD_UPLOADS) {
            ups++;
            /* named as rd_hold.c's line names it */
            RdHoldIn in;
            memset(&in, 0, sizeof(in));
            rd__hold_upload_facts(f, &in);
            in.refMeshGen = in.meshGen;
            in.refTexGen = in.texGen - 1u;
            (void)rd__hold_upload_text(&in, s_twinText, sizeof(s_twinText));
        }
    }
    return ups;
}

/* a texture bound but sampled by no draw keeps its change (rd_tex_need.h):
 * the scene held does not wait for its upload, and waits for one a draw
 * samples */
static void testWaitsForDraw(void)
{
    uint8_t px[8 * 8 * 4];
    memset(px, 0x30, sizeof(px));
    const RdTex wall = rd_create_texture(8, 8, px, (RdTexA)0, "waiting");
    const RdFrame *f = pausedTick((RdMesh){0}, (RdTex){0}, wall);
    RdTexRec *t = rd__tex_rec(wall.id);
    RdHoldIn in;
    memset(&in, 0, sizeof(in));
    rd__hold_upload_facts(f, &in);
    CHECK(!in.texWaiting, "uploaded: waits");
    t->dirty = 1;
    g_rd.texDirtyCount = 1;
    rd__hold_upload_facts(f, &in);
    CHECK(in.texWaiting && rd__tex_need_uploads_owed(), "changed: does not wait");
    rd__tex_need_changed(t); /* as the cache's change is listed */
    t->left = 1;
    rd__hold_upload_facts(f, &in);
    CHECK(!in.texWaiting && !rd__tex_need_uploads_owed(),
          "changed, and no draw samples it: the scene held waits for an upload that is not made");
    uploaded();
    rd_destroy_texture(wall);
}

static void testUploadTwin(void)
{
    float stream[3][4];
    memset(stream, 0, sizeof(stream));
    const uint32_t index[3] = {0, 1, 2};
    RdVuBatchRec b;
    memset(&b, 0, sizeof(b));
    b.indexCount = 3;
    b.vertexCount = 3;
    const RdMesh part = {rd__vu_mesh_create_raw(stream, 3, 1, index, 3, &b, 1, "twin")};
    uint8_t px[8 * 8 * 4];
    memset(px, 0x30, sizeof(px));
    const RdTex wall = rd_create_texture(8, 8, px, (RdTexA)0, "room wall");
    Chain ch;
    memset(&ch, 0, sizeof(ch));
    int ups[12];
    for (int t = 0; t < 12; t++) {
        if (t == 4 || t >= 8) {
            px[3] = (uint8_t)(0x31 + t); /* new texels */
        }
        rd_update_texture(wall, px); /* the same texels at the other ticks */
        ups[t] = twinTick(&ch, part, wall);
    }
    printf("rd_hold_test: upload twin: %d held, %d first, %d uploads, %d feedback; uploads at "
           "ticks 0-11: %d %d %d %d %d %d %d %d %d %d %d %d\n",
           ch.counts[RD_HOLD_HELD], ch.counts[RD_HOLD_FIRST], ch.counts[RD_HOLD_UPLOADS],
           ch.counts[RD_HOLD_FEEDBACK], ups[0], ups[1], ups[2], ups[3], ups[4], ups[5], ups[6],
           ups[7], ups[8], ups[9], ups[10], ups[11]);
    CHECK(ups[4] == 1, "the wall's new texels at tick 4: one picture refused (%d)", ups[4]);
    for (int t = 8; t < 12; t++) {
        CHECK(ups[t] == 1, "tick %d: the wall changed again: refused (%d)", t, ups[t]);
    }
    for (int t = 1; t < 8; t++) {
        CHECK(t == 4 || ups[t] == 0, "tick %d: the same texels: not refused (%d)", t, ups[t]);
    }
    CHECK(ch.counts[RD_HOLD_HELD] >= 12, "held %d of 24, want 12 or more", ch.counts[RD_HOLD_HELD]);
    printf("rd_hold_test: upload twin: the refusal named: %s\n", s_twinText);
    CHECK(strstr(s_twinText, "\"room wall\"") && strstr(s_twinText, "8x8") &&
              strstr(s_twinText, "list 0 command") && strstr(s_twinText, "new texels"),
          "the wall named: %s", s_twinText);
    rd_destroy_texture(wall);
    rd_destroy_vu_mesh(part);
}

/* a frame with list 3 drawing into temporaries: shape 0 one temporary of
 * w x h set and cleared, then set again; shape 1 two temporaries of w x h,
 * one each; keep: the second made as kept across frames */
static uint64_t tempsKey(uint32_t w, uint32_t h, int shape, int keep)
{
    static const uint8_t black[4] = {0, 0, 0, 0x80};
    rd_begin_frame();
    scene(90, 0);
    const RdTarget a = rd_temp_target(w, h, 0, 0);
    const RdTarget b = shape ? rd_temp_target(w, h, 0, keep) : a;
    rd_select_list(3);
    rd_set_target(a, rd_target(RD_TARGET_SCENE), TW, TH, 0);
    rd_clear_target(a, black, 0, 0);
    rd_set_target(b, rd_target(RD_TARGET_SCENE), TW, TH, 0);
    rd_clear_target(b, black, 0, 0);
    menu(200, 0);
    rd_end_frame(0);
    const uint64_t k = rd__hold_lists_key(rd__last_frame());
    if (keep && shape) {
        rd__temp_target_free(b.id);
    }
    return k;
}

/* the frame's temporaries by the order they are named in and what they
 * were made as: one shape recorded again (new ids) keys alike; another
 * size, one temporary where there were two, and a target kept across
 * frames (its own id) key apart (the sabotage twins) */
static void testTemps(void)
{
    const uint64_t k0 = tempsKey(64, 32, 1, 0);
    CHECK(tempsKey(64, 32, 1, 0) == k0, "two temporaries recorded again: the same key");
    CHECK(tempsKey(64, 32, 1, 0) == k0, "and again: the same key");
    CHECK(tempsKey(64, 16, 1, 0) != k0, "another size: another key");
    CHECK(tempsKey(64, 32, 0, 0) != k0, "one temporary for both: another key");
    const uint64_t kk = tempsKey(64, 32, 1, 1);
    CHECK(tempsKey(64, 32, 1, 1) != kk, "a target kept across frames, made again: its own id");
}

/* the moved line's field: a target id, a colour byte, the payload alone */
static void testCmdDiff(void)
{
    RdCmd a, b;
    memset(&a, 0, sizeof(a));
    a.type = RDC_TARGET;
    a.u[0] = 0x109b0015u;
    b = a;
    b.u[0] = 0x10a80014u;
    char t[96];
    rd__hold_cmd_diff(&a, &b, t, sizeof(t));
    CHECK(strcmp(t, "u[0] 0x109b0015 then 0x10a80014") == 0, "a target id: %s", t);
    b = a;
    b.b[2] = 7;
    rd__hold_cmd_diff(&a, &b, t, sizeof(t));
    CHECK(strcmp(t, "b[2] 0 then 7") == 0, "a byte: %s", t);
    rd__hold_cmd_diff(&a, &a, t, sizeof(t));
    CHECK(strncmp(t, "its fields the same", 19) == 0, "the same fields: %s", t);
    RdCamera ca, cb;
    memset(&ca, 0, sizeof(ca));
    cb = ca;
    const uint32_t tiny = 0xa43ffb15u;
    memcpy(&cb.view[4], &tiny, 4);
    rd__hold_camera_diff(&ca, &cb, t, sizeof(t));
    CHECK(strncmp(t, "view[4] 00000000 (0) then a43ffb15", 34) == 0, "the camera's word: %s", t);
    cb = ca;
    cb.farZ = 2.0f;
    rd__hold_camera_diff(&ca, &cb, t, sizeof(t));
    CHECK(strncmp(t, "farZ ", 5) == 0, "the camera's far: %s", t);
}

/* the feedback pair's two directions are one only where FEED128 and
 * FEED_HELD hold the same bytes in the settled readback (rd_hold.c collect):
 * a byte apart, not settled (the sabotage twin) */
static void testFeedPair(void)
{
    uint8_t rows[2 * 64];
    memset(rows, 7, sizeof(rows));
    const uint32_t feed = rd_target(RD_TARGET_FEED128).id;
    const uint32_t held = rd_target(RD_TARGET_FEED_HELD).id;
    const RdHoldPart parts[2] = {{feed, 0, 64}, {held, 64, 64}};
    CHECK(rd__hold_pair_equal(rows, parts, 2), "the pair the same: one");
    rows[70] ^= 1u;
    CHECK(!rd__hold_pair_equal(rows, parts, 2), "a byte apart: not one");
    CHECK(!rd__hold_pair_equal(rows, parts, 1), "one of the two not read: not one");
}

/* the self-test's difference (rd_hold_diff.c): an alpha-only difference
 * counted in A alone, the box, the 4:3 centre against the sides, the first
 * pixels with both values, the line's words; the same pictures: nothing */
static void testDiff(void)
{
    enum { W = 32, H = 12 }; /* the 4:3 centre: x 8 to 23 */

    static uint8_t a[W * H * 4], b[W * H * 4];
    for (size_t i = 0; i < sizeof(a); i++) {
        a[i] = b[i] = (uint8_t)(i * 7u);
    }
    RdHoldDiff d;
    rd__hold_diff(a, b, W, H, &d);
    CHECK(d.bytes == 0 && d.pixels == 0 && d.firstN == 0, "the same: nothing apart");
    b[(3 * W + 2) * 4 + 3] ^= 0x10u; /* alpha at 2,3: beside the centre */
    b[(5 * W + 12) * 4 + 0] += 1u;   /* R at 12,5: in the centre */
    b[(9 * W + 20) * 4 + 1] -= 9u;   /* G at 20,9 */
    rd__hold_diff(a, b, W, H, &d);
    CHECK(d.bytes == 3 && d.pixels == 3, "three bytes, three pixels (%llu, %llu)",
          (unsigned long long)d.bytes, (unsigned long long)d.pixels);
    CHECK(d.chan[0] == 1 && d.chan[1] == 1 && d.chan[2] == 0 && d.chan[3] == 1, "per channel");
    CHECK(d.maxd[0] == 1 && d.maxd[1] == 9 && d.maxd[3] == 16, "the largest (%u %u %u)", d.maxd[0],
          d.maxd[1], d.maxd[3]);
    CHECK(d.x0 == 2 && d.y0 == 3 && d.x1 == 20 && d.y1 == 9, "the box %u,%u-%u,%u", d.x0, d.y0,
          d.x1, d.y1);
    CHECK(d.centre == 2 && d.sides == 1, "centre %llu sides %llu", (unsigned long long)d.centre,
          (unsigned long long)d.sides);
    CHECK(d.firstN == 3 && d.first[0].x == 2 && d.first[0].y == 3 && d.first[1].x == 12,
          "the first in order");
    char t[600];
    rd__hold_diff_text(&d, t, sizeof(t));
    printf("diff: %s\n", t);
    CHECK(strstr(t, "bytes apart R 1, G 1, B 0, A 1") && strstr(t, "the box 2,3 to 20,9") &&
              strstr(t, "2 of them in the 4:3 centre, 1 beside it") && strstr(t, " 2,3 held "),
          "the words");
    /* the files: no folder, none written */
    char files[100];
    CHECK(!rd__hold_diff_write("", "scene", a, b, W, H, files, sizeof(files)) && !files[0],
          "no folder: no file");
    /* written into the test's folder (the build's), read back, removed */
    CHECK(rd__hold_diff_write(".", "test", a, b, W, H, files, sizeof(files)) &&
              strcmp(files, "hold-selftest-test-held.png, hold-selftest-test-full.png, "
                            "hold-selftest-test-diff.png") == 0,
          "three files named (%s)", files);
    static const char *const kFile[3] = {"./hold-selftest-test-held.png",
                                         "./hold-selftest-test-full.png",
                                         "./hold-selftest-test-diff.png"};
    for (int k = 0; k < 3; k++) {
        FILE *fp = fopen(kFile[k], "rb");
        unsigned char sig[8] = {0};
        CHECK(fp && fread(sig, 1, 8, fp) == 8 && sig[1] == 'P' && sig[2] == 'N', "%s a PNG",
              kFile[k]);
        if (fp) {
            fclose(fp);
        }
        remove(kFile[k]);
    }
}

int main(void)
{
    if (!rd__init_record_only(512, 512)) {
        printf("rd_hold_test: no context\n");
        return 1;
    }
    testCounters();
    testKeys();
    testScratch();
    testScan();
    testDecision();
    testMotion();
    testMoved();
    testShownAgain();
    testPhoneSequence();
    testUploadTwin();
    testWaitsForDraw();
    testTemps();
    testCmdDiff();
    testFeedPair();
    testDiff();
    rd_shutdown();
    if (failures) {
        printf("rd_hold_test: %d failures\n", failures);
        return 1;
    }
    printf("rd_hold_test: ok\n");
    return 0;
}
