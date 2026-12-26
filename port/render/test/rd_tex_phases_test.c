/* rd_tex_phases_test: a texture whose content comes back is uploaded once a
 * state (rd_tex_phases.h).  A 128x128 PSMT4 texture whose palette goes round
 * as Texture.c's tex_scrollClut turns it (14 entries, 2 steps of fade: 28
 * states), stored a generation a picture through the texture cache:
 *
 *   rounds   the first round uploads its 28 states, the second
 *            nothing, and copy no more than a picture at rest; SCENE after
 *            each picture is byte for byte what it is with every
 *            change uploaded (rd__tex_phases_off).  In the Original preset
 *            with the Enhanced filter's mip chain, under a
 *            TEX1 whose draws reach level 3 and with the TIM2's own levels
 *   pack     the same with one state a round drawn from a texture pack's
 *            picture (rdtex_replace)
 *   skipped  pictures that show every third state: every state uploaded
 *            once, then nothing
 *   filter   the chain asked for in the middle of a round: the states of
 *            the other layout go, the picture the same
 *   bound    675 of a Chromebook's 6580 MB available: every state kept, in
 *            three shared allocations at most (Vulkan); 4 MB for one look:
 *            the states cut to an eighth of it, the rest uploaded, all kept
 *            again a look later; the low-memory signal: none kept until a
 *            quarter more is available; the memory up and down at every
 *            look: 6 cuts in 64 at most; a texture no longer drawn gives
 *            its states up for the next; no memory object left at the end.
 *            The picture the same throughout
 *   long     a content that never comes back: given up at the most states
 *   device   the renderer made again: none left, all made anew; the
 *            texture dropped: none left
 *
 * Any backend; 77 without a device. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_internal.h"
#include "rd_tex.h"
#include "rd_tex_phases.h"
#include "rhi.h"
#include "texpack.h"

static int s_fail;

#define CHECK(cond, ...)                                                                           \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                            \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
            s_fail++;                                                                              \
        }                                                                                          \
    } while (0)

#define W 256
#define H 224
#define SIDE 128u
#define LO 1u
#define SPAN 14u
#define FADE 2u
#define ROUND (SPAN * FADE)
#define PICTURES (2u * ROUND)
#define TEX1_PLAIN 0x60ull
#define TEX1_MIPS (0x20ull | (4ull << 6) | (3ull << 2)) /* LINEAR_MIPMAP_NEAREST, MXL 3 */

static uint8_t s_index[SIDE * SIDE / 2], s_level[SIDE * SIDE / 8];
static uint32_t s_gen;
static uint32_t s_id = 500;

/* the palette after f game frames */
static void palette(uint32_t f, uint8_t out[16][4])
{
    static const uint8_t ends[2][4] = {{9, 5, 2, 0x80}, {90, 60, 200, 0x40}};
    memcpy(out[0], ends[0], 4);
    memcpy(out[15], ends[1], 4);
    const uint32_t turn = f / FADE, rem = f % FADE;
    for (uint32_t i = 0; i < SPAN; i++) {
        for (uint32_t c = 0; c < 4; c++) {
            const uint32_t a = (i + turn) % SPAN, b = (i + turn + 1u) % SPAN;
            const int va = (int)((a * (37u + 11u * c) + 13u * c) & 0x7Fu);
            const int vb = (int)((b * (37u + 11u * c) + 13u * c) & 0x7Fu);
            out[LO + i][c] = (uint8_t)(va + (vb - va) * (int)rem / (int)FADE);
        }
    }
}

typedef struct Kind {
    const char *name;
    float scale;
    uint8_t filter; /* the Enhanced filter */
    uint64_t tex1;
    bool authored; /* a second level of the TIM2's own */
    bool pack;     /* the 7th state of each round is a pack's picture */
    uint32_t step; /* states a picture */
} Kind;

static RdTex store(uint32_t f, const Kind *k)
{
    uint8_t pal[16][4];
    palette(f, pal);
    RdTexImage im[2];
    memset(im, 0, sizeof(im));
    im[0].w = im[0].h = SIDE;
    im[0].psm = RDTEX_PSMT4;
    im[0].cpsm = RDTEX_PSMCT32;
    im[0].clutColors = 16;
    im[0].pixels = s_index;
    im[0].clut = pal;
    im[1] = im[0];
    im[1].w = im[1].h = SIDE / 2;
    im[1].pixels = s_level;
    RdTexSampler smp;
    memset(&smp, 0, sizeof(smp));
    smp.tex1Lod = rd_tex1_lod(k->tex1);
    const RdTex t = k->authored
                        ? rdtex_store_levels(s_id, ++s_gen, RDTEX_TEXA_REPLAY, im, 2, &smp, "round")
                        : rdtex_store(s_id, ++s_gen, RDTEX_TEXA_REPLAY, im, &smp, "round");
    if (k->pack && f % ROUND == 6u) {
        TexpackImage img;
        memset(&img, 0, sizeof(img));
        uint8_t *px = malloc(16 * 16 * 4);
        for (uint32_t i = 0; px && i < 16 * 16 * 4; i++) {
            px[i] = (uint8_t)(i * 7u & 0x7Fu);
        }
        img.fmt = RD_TEXEL_RGBA8;
        img.w = img.h = 16;
        img.levels = 1;
        img.lv[0] = (TexpackImageLevel){px, 16, 16, 64, 16 * 16 * 4};
        img.blob = px;
        img.bytes = 16 * 16 * 4;
        const RdTex r = rdtex_create_replacement(&img, SIDE, SIDE, "pack");
        CHECK(r.id && rdtex_replace(s_id, s_gen, RDTEX_TEXA_REPLAY, r) == 0, "the pack's picture");
        return r;
    }
    return t;
}

static void sprite(RdTex t, uint64_t tex1, int x, int y, int side)
{
    RdScreenVtx v[2];
    memset(v, 0, sizeof(v));
    for (int i = 0; i < 2; i++) {
        v[i].x = (2048 - W / 2 + x + i * side) * 16;
        v[i].y = (2048 - H / 2 + y + i * side) * 16;
        v[i].z = 1000;
        v[i].s = v[i].t = (float)(i * (int)SIDE * 16);
        v[i].q = 1.0f;
        memset(v[i].rgba, 128, 4);
    }
    rd_sampler_tex1(tex1);
    rd_texture(t, RD_TEXFN_MODULATE, RD_TCC_RGBA);
    rd_screen_prims(RD_PRIM_SPRITES, v, 2, RD_SPACE_UI, 1, RD_KEY(1, (uint32_t)(x + y), 0));
}

/* one picture: the texture large and small; its texture uploads */
static uint32_t picture(RdTex t, uint64_t tex1)
{
    static const uint8_t bg[4] = {16, 24, 32, 0x80};
    const RdTarget scene = rd_target(RD_TARGET_SCENE);
    rd_begin_frame();
    rd_select_list(0);
    rd_set_target(scene, scene, W, H, RD_TARGET_OFFSET);
    rd_clear_target(scene, bg, 1, 0);
    rd_test_gs(0x30000);
    rd_abe(0);
    sprite(t, tex1, 4, 4, 128);
    sprite(t, tex1, 140, 4, 60);
    sprite(t, tex1, 140, 70, 20);
    rd_end_frame(0); /* replayed */
    rdtex_frame_tick();
    return g_rdPerf.textureUploads;
}

static uint8_t *scene(size_t *bytes)
{
    static uint8_t px[W * H * 4 * 4];
    uint32_t w = 0, h = 0;
    if (!rd__read_target(rd_target(RD_TARGET_SCENE), px, sizeof(px), &w, &h)) {
        CHECK(false, "SCENE not read");
        w = h = 0;
    }
    *bytes = (size_t)w * h * 4u;
    return px;
}

static void settings(const Kind *k)
{
    RdSettings st;
    memset(&st, 0, sizeof(st));
    st.outputWidth = 640;
    st.outputHeight = 480;
    st.aspect = 4.0f / 3.0f;
    st.preset = k->filter ? RD_PRESET_ENHANCED : RD_PRESET_ORIGINAL;
    st.sceneScale = k->scale;
    st.filterUpgrade = k->filter;
    rd_set_settings(&st);
}

/* the texture gone and the states with it */
static void drop(void)
{
    rdtex_drop(s_id++);
    for (int i = 0; i < 3; i++) {
        rdtex_frame_tick();
    }
    uint64_t bytes = 1;
    const uint32_t n = rd__tex_phases_kept(&bytes);
    CHECK(n == 0 && bytes == 0, "the texture dropped: %u states (%llu bytes) left", n,
          (unsigned long long)bytes);
}

/* n pictures of k into ref (made: filled, else compared); up: each one's
   uploads */
static void run(const Kind *k, uint32_t n, uint8_t **ref, bool made, uint32_t *up)
{
    uint32_t bad = 0;
    for (uint32_t i = 0; i < n; i++) {
        up[i] = picture(store(i * k->step, k), k->tex1);
        size_t bytes = 0;
        const uint8_t *px = scene(&bytes);
        CHECK(bytes == (size_t)((float)(W * H * 4) * k->scale * k->scale), "%s: SCENE of %zu bytes",
              k->name, bytes);
        if (made) {
            ref[i] = malloc(bytes ? bytes : 1);
            if (ref[i]) {
                memcpy(ref[i], px, bytes);
            }
        } else if (!ref[i] || memcmp(ref[i], px, bytes) != 0) {
            bad++;
        }
    }
    CHECK(bad == 0, "%s: %u of %u pictures unlike those with every change uploaded", k->name, bad,
          n);
}

static uint32_t sum(const uint32_t *up, uint32_t from, uint32_t n)
{
    uint32_t s = 0;
    for (uint32_t i = 0; i < n; i++) {
        s += up[from + i];
    }
    return s;
}

static void rounds(const Kind *k)
{
    static uint8_t *ref[PICTURES];
    uint32_t off[PICTURES], on[PICTURES];
    /* every second state: a round of half the pictures */
    const uint32_t round = k->step == 2u ? ROUND / 2u : ROUND, pictures = 2u * round;
    memset(ref, 0, sizeof(ref));
    settings(k);
    rd__tex_phases_off(true);
    run(k, pictures, ref, true, off);
    drop();
    rd__tex_phases_off(false);
    run(k, pictures, ref, false, on);
    uint32_t same = 0;
    for (uint32_t i = 1; i < pictures; i++) {
        same += ref[i] && ref[i - 1] &&
                memcmp(ref[i], ref[i - 1], (size_t)((float)(W * H * 4) * k->scale * k->scale)) == 0;
    }
    CHECK(same == 0, "%s: %u pictures like the one before: the round is not seen", k->name, same);
    printf("%s: uploads a round, every change %u %u, kept %u %u\n", k->name, sum(off, 0, round),
           sum(off, round, round), sum(on, 0, round), sum(on, round, round));
    if (!k->pack) {
        CHECK(sum(off, round, round) == round, "%s: %u uploads in a round with every change",
              k->name, sum(off, round, round));
        CHECK(sum(on, 0, round) == round, "%s: the first round's uploads %u, %u wanted", k->name,
              sum(on, 0, round), round);
        CHECK(sum(on, round, round) == 0, "%s: %u uploads in the second round", k->name,
              sum(on, round, round));
        CHECK(rd__tex_phases_kept(NULL) == round, "%s: %u states kept", k->name,
              rd__tex_phases_kept(NULL));
        /* no copy of any kind more than a picture at rest */
        RhiStats a, b, c;
        const RdTex t = store(pictures * k->step, k);
        (void)picture(t, k->tex1);
        rhi_get_stats(&a);
        (void)picture(t, k->tex1);
        rhi_get_stats(&b);
        (void)picture(store((pictures + 1u) * k->step, k), k->tex1);
        rhi_get_stats(&c);
        CHECK(c.copies - b.copies == b.copies - a.copies,
              "%s: a change of state makes %llu copies more", k->name,
              (unsigned long long)((c.copies - b.copies) - (b.copies - a.copies)));
    }
    for (uint32_t i = 0; i < pictures; i++) {
        free(ref[i]);
    }
    drop();
}

static const Kind kPlain = {"Original", 1.0f, 0, TEX1_PLAIN, false, false, 1};

static void filterChange(void)
{
    const Kind mips = {"filter", 1.0f, RD_FILTER_UPGRADE_ANISOTROPIC, TEX1_PLAIN, false, false, 1};
    static uint8_t want[ROUND][W * H * 4];
    size_t bytes = 0;
    for (int pass = 0; pass < 2; pass++) {
        rd__tex_phases_off(pass == 0);
        settings(&kPlain);
        for (uint32_t i = 0; i < 10; i++) {
            (void)picture(store(2u * i, &kPlain), TEX1_PLAIN);
        }
        settings(&mips);
        uint32_t n = 0, bad = 0;
        for (uint32_t i = 0; i < ROUND; i++) {
            const uint32_t u = picture(store(20 + 2u * i, &mips), TEX1_PLAIN);
            n += i >= ROUND / 2u ? u : 0u;
            const uint8_t *px = scene(&bytes);
            if (pass == 0) {
                memcpy(want[i], px, sizeof(want[i]));
            } else {
                bad += memcmp(want[i], px, sizeof(want[i])) != 0;
            }
        }
        if (pass == 1) {
            CHECK(bad == 0, "the filter changed in a round: %u pictures differ", bad);
            CHECK(n == 0 && rd__tex_phases_kept(NULL) == ROUND / 2u,
                  "the filter changed in a round: %u uploads in the second after it, %u states", n,
                  rd__tex_phases_kept(NULL));
        }
        drop();
    }
}

/* ------------------------------------------------------------ the bound */

static uint64_t s_free; /* the memory available without the states kept */
static unsigned int s_signals;

static bool memory(uint64_t *available)
{
    uint64_t kept = 0;
    (void)rd__tex_phases_kept(&kept);
    *available = s_free > kept ? s_free - kept : 0u;
    return true;
}

static unsigned int signals(void)
{
    return s_signals;
}

#define MEGA 1048576ull
#define STATE_BYTES (SIDE * SIDE * 4ull)

/* the 10 s block's line, and the memory asked for at the next replay */
static const char *block(void)
{
    static char line[1024];
    (void)rd_tex_phases_block(line, sizeof(line));
    return line;
}

/* pictures without the textures dropped: the frames in flight are over */
static void settle(void)
{
    for (int i = 0; i < 4; i++) {
        (void)picture((RdTex){0}, TEX1_PLAIN);
    }
}

static void fresh(uint64_t available)
{
    s_free = available;
    rd_tex_phases_memory(memory, signals);
}

static void bound(void)
{
    uint32_t up[PICTURES];
    static uint8_t *ref[PICTURES];
    memset(ref, 0, sizeof(ref));
    settings(&kPlain);
    rd__tex_phases_off(true);
    run(&kPlain, PICTURES, ref, true, up);
    drop();
    rd__tex_phases_off(false);

    /* a Chromebook at the title: 675 of its 6580 MB available, under the
       start-up set's floor.  An eighth: 84.4 MB, the title's 18 MB too */
    fresh(675 * MEGA);
    RhiStats before, after;
    memset(&before, 0, sizeof(before));
    memset(&after, 0, sizeof(after));
    settle();
    rhi_get_stats(&before);
    (void)block();
    run(&kPlain, PICTURES, ref, false, up);
    rhi_get_stats(&after);
    CHECK(sum(up, 0, ROUND) == ROUND && sum(up, ROUND, ROUND) == 0 &&
              rd__tex_phases_kept(NULL) == ROUND,
          "675 MB available: %u and %u uploads, %u states", sum(up, 0, ROUND),
          sum(up, ROUND, ROUND), rd__tex_phases_kept(NULL));
    const char *line = block();
    CHECK(strstr(line, "keep 28 states, 1792 KB (at most 84.4 MB: an eighth of the memory "
                       "available without them, 67") != NULL &&
              strstr(line, "made in the 10 s: 27 textures for them in ") != NULL,
          "675 MB available: %s", line);
    printf("%s\n", line);
    const uint64_t shared = after.sharedAllocs - before.sharedAllocs;
    CHECK(rhi_backend() == RHI_BACKEND_VULKAN ? shared >= 2 && shared <= 3 : shared == 0,
          "27 textures in %llu shared allocations", (unsigned long long)shared);

    /* the memory gone for one look: cut to what is left, and kept again
       after the next */
    s_free = 4 * MEGA; /* an eighth: 8 states */
    (void)block();
    run(&kPlain, PICTURES, ref, false, up);
    CHECK(rd__tex_phases_kept(NULL) == 8 && sum(up, ROUND, ROUND) == ROUND - 8u,
          "4 MB available: %u states, %u uploads a round", rd__tex_phases_kept(NULL),
          sum(up, ROUND, ROUND));
    line = block();
    CHECK(strstr(line, "at most 512 KB for 10 s more: the free memory fell below") != NULL,
          "after a cut: %s", line);
    printf("%s\n", line);
    s_free = 675 * MEGA;
    run(&kPlain, PICTURES, ref, false, up);
    CHECK(rd__tex_phases_kept(NULL) == ROUND && sum(up, ROUND, ROUND) == 0,
          "the memory back: %u states, %u uploads a round", rd__tex_phases_kept(NULL),
          sum(up, ROUND, ROUND));

    /* the low-memory signal: all at once, for 60 s and until there is a
       quarter more than then */
    s_signals++;
    run(&kPlain, 1, ref, false, up);
    CHECK(rd__tex_phases_kept(NULL) == 0, "the signal: %u states", rd__tex_phases_kept(NULL));
    for (uint32_t i = 0; i < 8; i++) {
        line = block();
        run(&kPlain, 3, ref, false, up);
    }
    CHECK(rd__tex_phases_kept(NULL) == 0 && strstr(line, "at most 0 KB until 8") != NULL &&
              strstr(line, "the system said memory was short") != NULL,
          "as little memory as at the signal: %u states; %s", rd__tex_phases_kept(NULL), line);
    printf("%s\n", line);
    s_free = 900 * MEGA;
    (void)block();
    run(&kPlain, PICTURES, ref, false, up);
    CHECK(rd__tex_phases_kept(NULL) == ROUND && sum(up, ROUND, ROUND) == 0,
          "a quarter more than at the signal: %u states", rd__tex_phases_kept(NULL));
    drop();

    /* the memory up and down at every look of 64: cut at looks 1, 3, 6
       and so on, twice as far apart each time */
    fresh(675 * MEGA);
    uint32_t uploads = 0, again = 0, was = 0;
    for (uint32_t i = 0; i < 64; i++) {
        s_free = (i & 1u) ? MEGA / 4u : 675 * MEGA;
        (void)block();
        run(&kPlain, 2, ref, false, up);
        uploads += sum(up, 0, 2);
        const uint32_t kept = rd__tex_phases_kept(NULL);
        again += kept > 1u && was == 0u;
        was = kept;
    }
    CHECK(rd__tex_phases_cuts() >= 3 && rd__tex_phases_cuts() <= 6 && again >= 3 && again <= 7,
          "memory up and down 32 times: %u cuts, kept again %u times", rd__tex_phases_cuts(),
          again);
    printf("memory up and down 32 times: %u cuts, kept again %u times, %u uploads\n",
           rd__tex_phases_cuts(), again, uploads);
    drop();

    /* another stage: room for 32 states, 28 of a texture not drawn any more */
    fresh(16 * MEGA);
    rd__tex_phases_limits(0, 3);
    run(&kPlain, ROUND, ref, false, up);
    s_id++; /* its slot stays */
    run(&kPlain, PICTURES, ref, false, up);
    CHECK(sum(up, ROUND, ROUND) == 0 && rd__tex_phases_kept(NULL) == ROUND,
          "a texture left with its states: %u uploads in the next one's second round, %u states",
          sum(up, ROUND, ROUND), rd__tex_phases_kept(NULL));
    rd__tex_phases_limits(0, 0);
    rdtex_drop(s_id - 1u);
    drop();

    /* no figure */
    rd_tex_phases_memory(NULL, NULL);
    run(&kPlain, 4, ref, false, up);
    drop();
    /* every shared allocation went with its last texture */
    settle();
    rhi_get_stats(&after);
    CHECK(after.memoryLive <= before.memoryLive, "%llu memory objects, %llu before",
          (unsigned long long)after.memoryLive, (unsigned long long)before.memoryLive);
    for (uint32_t i = 0; i < PICTURES; i++) {
        free(ref[i]);
    }
}

/* 16x16 texels that never come back */
static void tooLong(void)
{
    static uint8_t px[16 * 16 * 4];
    RdTexImage im;
    memset(&im, 0, sizeof(im));
    im.w = im.h = 16;
    im.psm = RDTEX_PSMCT32;
    im.pixels = px;
    const uint32_t limit = 40;
    uint32_t most = 0, n = 0;
    rd__tex_phases_limits(limit, 0);
    for (uint32_t i = 0; i < limit + 20u; i++) {
        memcpy(px, &i, sizeof(i));
        n += picture(rdtex_store(s_id, ++s_gen, RDTEX_TEXA_REPLAY, &im, NULL, "endless"),
                     TEX1_PLAIN);
        const uint32_t kept = rd__tex_phases_kept(NULL);
        most = kept > most ? kept : most;
    }
    CHECK(most == limit && rd__tex_phases_kept(NULL) == 0 && n == limit + 20u,
          "a content without a round: at most %u states, %u at the end, %u uploads", most,
          rd__tex_phases_kept(NULL), n);
    rd__tex_phases_limits(0, 0);
    drop();
}

static bool begin(void)
{
    RdSettings st;
    memset(&st, 0, sizeof(st));
    st.outputWidth = 640;
    st.outputHeight = 480;
    st.aspect = 4.0f / 3.0f;
    st.preset = RD_PRESET_ORIGINAL;
    st.sceneScale = 1.0f;
    return rd_init(W, H, &st, NULL);
}

static void madeAgain(void)
{
    static uint8_t want[W * H * 4];
    size_t bytes = 0;
    settings(&kPlain);
    for (uint32_t i = 0; i < ROUND + 3u; i++) {
        (void)picture(store(i, &kPlain), TEX1_PLAIN);
    }
    memcpy(want, scene(&bytes), sizeof(want));
    CHECK(rd__tex_phases_kept(NULL) == ROUND, "before: %u states", rd__tex_phases_kept(NULL));
    rd_shutdown();
    rdtex_reset();
    CHECK(rd__tex_phases_kept(NULL) == 0, "the renderer ended: %u states left",
          rd__tex_phases_kept(NULL));
    if (!begin()) {
        CHECK(false, "the renderer not made again");
        return;
    }
    settings(&kPlain);
    uint32_t n = 0;
    for (uint32_t i = 0; i < ROUND; i++) {
        n += picture(store(i, &kPlain), TEX1_PLAIN);
    }
    CHECK(n == ROUND, "made again: %u uploads in the first round, %u wanted", n, ROUND);
    n = 0;
    for (uint32_t i = ROUND; i < ROUND + 3u; i++) {
        n += picture(store(i, &kPlain), TEX1_PLAIN);
    }
    CHECK(n == 0 && memcmp(want, scene(&bytes), sizeof(want)) == 0,
          "made again: %u uploads in the second round, and the picture", n);
    drop();
}

int main(void)
{
    if (!begin()) {
        printf("rd_tex_phases_test: SKIP: no device\n");
        return 77;
    }
    for (uint32_t i = 0; i < sizeof(s_index); i++) {
        s_index[i] = (uint8_t)((i * 7u + (i >> 6) * 3u) & 0xFFu);
    }
    /* a level of the last entry alone, brighter than the base: authored */
    memset(s_level, 0xFF, sizeof(s_level));

    static const Kind k[] = {
        {"Original", 1.0f, 0, TEX1_PLAIN, false, false, 1},
        {"Enhanced filter", 1.0f, RD_FILTER_UPGRADE_ANISOTROPIC, TEX1_PLAIN, false, false, 2},
        {"Enhanced filter 2x", 2.0f, RD_FILTER_UPGRADE_ANISOTROPIC, TEX1_PLAIN, false, false, 2},
        {"levels to 3", 1.0f, 0, TEX1_MIPS, false, false, 2},
        {"the TIM2's levels", 1.0f, 0, TEX1_MIPS, true, false, 2},
        {"every third state", 1.0f, 0, TEX1_PLAIN, false, false, 3},
        {"a pack's picture", 1.0f, 0, TEX1_PLAIN, false, true, 2},
    };
    for (uint32_t i = 0; i < sizeof(k) / sizeof(k[0]); i++) {
        rounds(&k[i]);
    }
    filterChange();
    bound();
    settings(&kPlain);
    tooLong();
    madeAgain();
    rd_shutdown();
    printf("rd_tex_phases_test: %d failure(s)\n", s_fail);
    return s_fail ? 1 : 0;
}
