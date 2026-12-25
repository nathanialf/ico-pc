/* rd_check_state.c: the state a check's verdict is judged in (rd_check_state.h). */
#include "rd_check_state.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "rd_internal.h"
#include "rd_start_checks.h"

#define STATES_MAX 64 /* the oldest given up for a new one */
#define APART (1.0f / 256.0f)

static struct {
    RdCheckState s[STATES_MAX];
    uint64_t id[STATES_MAX]; /* 0 free */
    uint32_t n;
} s_cs;

static const char *const kTarget[RD_CS_TARGETS] = {"SCENE", "DISPLAY", "AA0", "WORK0", "WORK2"};
static const char *const kWord[RD_CS_WORDS] = {"the preset",
                                               "the texture filter",
                                               "the disc's shadow step",
                                               "the two-pass blend",
                                               "the scene's samples",
                                               "the fog's local read",
                                               "the destination read's form",
                                               "the fog's depth path",
                                               "MSAA held off"};

/* What every check's verdict is taken to depend on.  SCENE's size, scale and
 * left edge: each one below draws at them.  The blend's form (noDual, the
 * destination read's) and the disc's step: what its draws are made of.  The
 * fog's local read: whether SCENE's depth is made readable.  And the checks
 * before it in the table: the count's fixed window is judged with the shadow
 * count's own read, the fog's Z test with the fog's straight entry, AA0's
 * quads with the a1x entry */
#define BASE (RD_CS_SCENE | RD_CS_DISC | RD_CS_NODUAL | RD_CS_LOCAL | RD_CS_DST | RD_CS_VERDICTS)

/* And each one's own parts, by its frame.  Three parts are in no row but the
 * default's:
 *   the preset, the texture filter: these checks record sprites, shadow
 *     strips, clears and fog sheets, no VU draw (rd__vu_extended,
 *     rd_pixel_plan.c), and their textures have one level, so neither
 *     texSampler nor the level choice (rd_replay.c, rd_upload.c) looks at
 *     them; the crack fill's own test does not ask for the preset;
 *   the samples: every replay but the two rows' that name them holds MSAA off
 *     (g_rd.msaaBlocked), or draws on textures of its own.
 * A check without a row depends on every part. */
static const struct {
    bool row;
    uint32_t own;
} kDepends[RD_CHECK_COUNT] = {
    /* sprites, a leaf and a glyph on SCENE, both nearest */
    [RD_CHECK_BLEND] = {true, 0},
    /* the count's frame on SCENE (its record's key names DISPLAY too: its
       words are the same there) */
    [RD_CHECK_SHADOW] = {true, 0},
    /* the aura's paste at SCENE's size and crop, its own textures */
    [RD_CHECK_PASTE] = {true, 0},
    /* the case "own": DISPLAY's texture and GS size */
    [RD_CHECK_REDUCE] = {true, RD_CS_DISPLAY},
    /* a case from DISPLAY's size to SCENE's */
    [RD_CHECK_MBLUR_SPEC] = {true, RD_CS_DISPLAY},
    [RD_CHECK_MBLUR_FORMS] = {true, RD_CS_DISPLAY},
    [RD_CHECK_MBG] = {true, RD_CS_DISPLAY},
    [RD_CHECK_MBLUR_AXIS] = {true, RD_CS_DISPLAY},
    /* the fold on its own textures, at SCENE's size and scale */
    [RD_CHECK_SOFT_FOLD] = {true, 0},
    [RD_CHECK_CONST] = {true, 0},
    [RD_CHECK_MASK] = {true, 0},
    /* the scene as the settings ask for it, multisampled too; the path is
       what it chose */
    [RD_CHECK_FOG] = {true, RD_CS_SAMPLES | RD_CS_FOG_PATH | RD_CS_BLOCKED},
    /* the count in the MSAA epoch, resolved into the work buffer the
       composites read */
    [RD_CHECK_MSAA_SHADOW] = {true, RD_CS_SAMPLES | RD_CS_BLOCKED | RD_CS_WORK2},
    /* SCENE into AA0 */
    [RD_CHECK_AA0_PAIRS] = {true, RD_CS_AA0},
    [RD_CHECK_AA0_QUADS] = {true, RD_CS_AA0},
    /* they draw, or have nothing to draw, by the fog's depth path */
    [RD_CHECK_FOG_FILL] = {true, RD_CS_FOG_PATH | RD_CS_BLOCKED},
    [RD_CHECK_FOG_STRAIGHT] = {true, RD_CS_FOG_PATH | RD_CS_BLOCKED},
    [RD_CHECK_FOG_ZTEST] = {true, RD_CS_FOG_PATH | RD_CS_BLOCKED},
    [RD_CHECK_COUNT_STRAIGHT] = {true, 0},
    /* the last step at SCENE's size, on textures of its own */
    [RD_CHECK_TAIL_DEPTH] = {true, 0},
    /* the glow's two passes on its own textures, at SCENE's size, scale and
       crop */
    [RD_CHECK_GLOW_BOX] = {true, 0},
    /* the count's frame on SCENE */
    [RD_CHECK_VOLUME_BOUNDS] = {true, 0},
    [RD_CHECK_VOLUME_PAIRS] = {true, 0},
};

bool rd__cs_carries(int check, uint32_t parts)
{
    const uint32_t d = check >= 0 && check < RD_CHECK_COUNT && kDepends[check].row
                           ? (uint32_t)BASE | kDepends[check].own
                           : (uint32_t)RD_CS_ALL;
    return (parts & d) == 0u;
}

bool rd__cs_row(int check)
{
    return check >= 0 && check < RD_CHECK_COUNT && kDepends[check].row;
}

void rd__cs_read(RdCheckState *s)
{
    static const RdTargetId kT[RD_CS_TARGETS] = {RD_TARGET_SCENE, RD_TARGET_DISPLAY, RD_TARGET_AA0,
                                                 RD_TARGET_WORK0, RD_TARGET_WORK2};
    memset(s, 0, sizeof(*s));
    for (int i = 0; i < RD_CS_TARGETS; i++) {
        const RdTargetRec *t = rd__target_rec(rd_target(kT[i]).id);
        if (t != NULL) {
            s->size[i][0] = t->w;
            s->size[i][1] = t->h;
            s->size[i][2] = t->tw;
            s->size[i][3] = t->th;
            s->scale[i][0] = t->sx;
            s->scale[i][1] = t->sy;
            s->scale[i][2] = t->ox;
        }
    }
    s->word[0] = (uint32_t)g_rd.settings.preset;
    s->word[1] = (uint32_t)g_rd.filterUpgrade;
    s->word[2] = rd__shadow_disc_step();
    s->word[3] = g_rd.noDual ? 1u : 0u;
    s->word[4] = rd_aa_samples(rd__aa_requested());
    s->word[5] = g_rd.profile.fogLocal ? 1u : 0u;
    s->word[6] = (uint32_t)g_rd.dstMode;
    s->word[7] = (uint32_t)g_rd.fogPath;
    s->word[8] = g_rd.msaaBlocked ? 1u : 0u;
}

uint32_t rd__cs_diff(const RdCheckState *a, const RdCheckState *b, bool exact)
{
    uint32_t parts = 0;
    for (int i = 0; i < RD_CS_TARGETS; i++) {
        bool same = memcmp(a->size[i], b->size[i], sizeof(a->size[i])) == 0;
        for (int k = 0; k < 3 && same; k++) {
            const float over = k < 2 ? (float)a->size[i][k] : 1.0f;
            const float d = fabsf(a->scale[i][k] - b->scale[i][k]);
            const bool whole = a->scale[i][k] == floorf(a->scale[i][k]) ||
                               b->scale[i][k] == floorf(b->scale[i][k]);
            same = exact || whole ? d == 0.0f : d * over < APART;
        }
        parts |= same ? 0u : 1u << i;
    }
    for (int i = 0; i < RD_CS_WORDS; i++) {
        parts |= a->word[i] == b->word[i] ? 0u : 1u << (RD_CS_TARGETS + i);
    }
    return parts;
}

static uint64_t fold(uint64_t h, const void *p, size_t n)
{
    const uint8_t *b = p;
    for (size_t i = 0; i < n; i++) {
        h = (h ^ b[i]) * 1099511628211ull;
    }
    return h;
}

/* the parts a state's number holds: not what the checks leave */
#define NUMBERED (RD_CS_DST - 1u)

uint64_t rd__cs_now(void)
{
    RdCheckState s;
    rd__cs_read(&s);
    for (int i = 0; i < STATES_MAX; i++) {
        if (s_cs.id[i] != 0u && (rd__cs_diff(&s_cs.s[i], &s, false) & NUMBERED) == 0u) {
            return s_cs.id[i];
        }
    }
    const uint32_t at = s_cs.n++ % STATES_MAX;
    uint64_t h = 14695981039346656037ull;
    h = fold(h, s.size, sizeof(s.size));
    h = fold(h, s.scale, sizeof(s.scale));
    h = fold(h, s.word, 6u * sizeof(s.word[0]));
    s_cs.s[at] = s;
    s_cs.id[at] = h != 0u ? h : 1u;
    return s_cs.id[at];
}

const RdCheckState *rd__cs_find(uint64_t id)
{
    for (int i = 0; id != 0u && i < STATES_MAX; i++) {
        if (s_cs.id[i] == id) {
            return &s_cs.s[i];
        }
    }
    return NULL;
}

void rd__cs_forget(void)
{
    memset(&s_cs, 0, sizeof(s_cs));
}

static void add(char *out, size_t cap, const char *fmt, ...)
{
    const size_t n = strlen(out);
    va_list ap;
    if (n + 1u >= cap) {
        return;
    }
    va_start(ap, fmt);
    (void)vsnprintf(out + n, cap - n, fmt, ap);
    va_end(ap);
}

void rd__cs_names(uint32_t parts, char *out, size_t cap)
{
    out[0] = '\0';
    for (int i = 0; i < RD_CS_TARGETS; i++) {
        if (parts & (1u << i)) {
            add(out, cap, "%s%s's size or scale", out[0] ? ", " : "", kTarget[i]);
        }
    }
    for (int i = 0; i < RD_CS_WORDS; i++) {
        if (parts & (1u << (RD_CS_TARGETS + i))) {
            add(out, cap, "%s%s", out[0] ? ", " : "", kWord[i]);
        }
    }
    if (parts & RD_CS_VERDICTS) {
        add(out, cap, "%sanother check before it", out[0] ? ", " : "");
    }
}

void rd__cs_values(uint32_t parts, const RdCheckState *was, const RdCheckState *now, char *out,
                   size_t cap)
{
    out[0] = '\0';
    for (int i = 0; i < RD_CS_TARGETS; i++) {
        const uint32_t *a = was->size[i], *b = now->size[i];
        const float *f = was->scale[i], *g = now->scale[i];
        if (!(parts & (1u << i))) {
            continue;
        }
        if (memcmp(a, b, sizeof(was->size[i])) != 0) {
            add(out, cap, "%s%s's size %ux%u texels for %ux%u -> %ux%u for %ux%u",
                out[0] ? ", " : "", kTarget[i], a[2], a[3], a[0], a[1], b[2], b[3], b[0], b[1]);
        }
        if (f[0] != g[0] || f[1] != g[1]) {
            add(out, cap, "%s%s's scale %.9g x %.9g -> %.9g x %.9g", out[0] ? ", " : "", kTarget[i],
                (double)f[0], (double)f[1], (double)g[0], (double)g[1]);
        }
        if (f[2] != g[2]) {
            add(out, cap, "%s%s's left edge %.9g -> %.9g", out[0] ? ", " : "", kTarget[i],
                (double)f[2], (double)g[2]);
        }
    }
    for (int i = 0; i < RD_CS_WORDS; i++) {
        if (parts & (1u << (RD_CS_TARGETS + i))) {
            add(out, cap, "%s%s %u -> %u", out[0] ? ", " : "", kWord[i], was->word[i],
                now->word[i]);
        }
    }
}
