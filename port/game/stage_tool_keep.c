/*
 * port/game/stage_tool_keep.c
 *
 * The Stage Setting tools' values kept between areas (stage_tool_keep.h).
 */
#include "stage_tool_keep.h"

#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "typedef.h"
#include "main.h"         /* GlobalStageSetting */
#include "StageManager.h" /* mpegPlay */
#include "Light.h"        /* light_AddLight */
#include "Texture.h"      /* tex_RemakeRegistersSampleMin */

#include "options.h" /* the option, developer mode, ico_mv_active */
#include "../core/region.h"

typedef union Record {
    StageSetting s;
    int i[sizeof(StageSetting) / 4];
    float f[sizeof(StageSetting) / 4];
} Record;

/* what a field is: a whole number, a float, or a light's words, which the
   game copies into its lights (light_resetFlatLight) */
enum { INT, FLT, LIGHT };

typedef struct Field {
    const char *name;
    int offset;
    int size;
    int kind;
} Field;

/* a member by name, so an offset or a size cannot leave typedef.h's struct */
#define FIELD(member, size, kind) {#member, (int)offsetof(StageSetting, member), (size), (kind)}
#define ONE(member, kind) FIELD(member, (int)sizeof(((StageSetting *)0)->member), kind)
#define RGB(member, kind) ONE(member[0], kind), ONE(member[1], kind), ONE(member[2], kind)
#define FILM(n)                                                                                    \
    RGB(targetCol[n], INT), ONE(targetCol[n][3], INT), ONE(subMotionBlur[n], INT),                 \
        ONE(antiLevel[n].a, INT), ONE(antiLevel[n].b, INT)

/* every word the tools' own tables name (Light.c light_Tool, Shadow.c
   shadowToolRows, ZFog.c fogToolItems, GsBase.c filmNoiseItems and
   stageSettingItems); stage_tool_keep_test reads those tables and finds each
   here.  Not here: the background colour, which no tool edits, the vectors'
   fourth words and the padding. */
static const Field kFields[] = {
    /* Light Tool */
    FIELD(flatLightDir[0], 12, LIGHT),
    FIELD(flatLightDir[1], 12, LIGHT),
    FIELD(flatLightDir[2], 12, LIGHT),
    RGB(flatLightCol[0], LIGHT),
    RGB(flatLightCol[1], LIGHT),
    RGB(flatLightCol[2], LIGHT),
    RGB(ambientCol, FLT),
    /* Fog Tool */
    ONE(fogOn, INT),
    ONE(fogColR, INT),
    ONE(fogColG, INT),
    ONE(fogColB, INT),
    ONE(fogColA, INT),
    ONE(fogOffsetA, INT),
    ONE(fogNear, INT),
    ONE(fogFar, INT),
    ONE(fogStrength, INT),
    /* Shadow Tool */
    ONE(shadowDepth, INT),
    ONE(shadowColR, INT),
    ONE(shadowColG, INT),
    ONE(shadowColB, INT),
    RGB(shadowBlend, INT),
    ONE(shadowBlend[3], INT),
    /* Other Settings */
    RGB(reductionCol, INT),
    ONE(viewScale, INT),
    ONE(texSampleMode, INT),
    ONE(postEffect, INT),
    ONE(feedbackEffect, INT),
    RGB(feedbackCol, INT),
    ONE(feedbackCol[3], INT),
    ONE(depthFieldLevel, INT),
    ONE(depthFieldStart, INT),
    ONE(depthFieldWidth, INT),
    ONE(motionBlur, INT),
    ONE(antiLevel0, INT),
    ONE(antiLevel1, INT),
    /* the European, Japanese, Korean and Asian discs' own: Other Settings'
       last four and Film Noise 1 to 4 */
    ONE(handCameraLimitP, INT),
    ONE(handCameraLimitV, INT),
    ONE(zoomMaxInDemo, INT),
    ONE(grainScale, FLT),
    FILM(0),
    FILM(1),
    FILM(2),
    FILM(3),
};

#define N_FIELDS ((int)(sizeof(kFields) / sizeof(kFields[0])))

/* the 2001 discs' record ends here (GsBase.c gsb_LoadStageSettings): their
   area loads leave the words past it alone, and they have no tool for them */
#define RECORD_2001 0x130

/* a float this near the area's own counts as put back: a quarter of a step
   of an 8-bit colour, a tenth of the tools' own step */
#define NEAR_FLOAT (1.0f / 1024.0f)

/* the Light Tool writes its direction again at every tick, turned or not,
   through a matrix (Light.c light_Tool, the VEC page): -0.0 comes back as 0.0
   and a last bit may differ.  A float that moved less than this part of itself
   in a tick was not changed by the player, whose smallest step is a hundredth
   of the value (Light Tool's x 1.01) */
#define SAME_FLOAT 1e-5f
#define SAME_FLOAT_ZERO 1e-7f

static Record s_own;    /* the area's own values */
static Record s_last;   /* the record when it was last looked at */
static Record s_before; /* the record as the tool began */
static Record s_kept;   /* the player's values, where s_on */
static unsigned char s_on[N_FIELDS];
static unsigned char s_ownUnknown[N_FIELDS]; /* s_own holds a kept value (a state's area) */
static int s_haveOwn;                        /* s_own and s_last are this area's */
static int s_armed;                          /* before without its after */

static int active(void)
{
    return ico_opt_stage_tool_keep() && ico_opt_developer_mode();
}

static int rowOnDisc(int i)
{
    return !ICO_NTSCAUG6JUN26 || kFields[i].offset < RECORD_2001;
}

static void copyField(Record *to, const Record *from, int i)
{
    memcpy((char *)to + kFields[i].offset, (const char *)from + kFields[i].offset,
           (size_t)kFields[i].size);
}

static int sameField(const Record *a, const Record *b, int i)
{
    return memcmp((const char *)a + kFields[i].offset, (const char *)b + kFields[i].offset,
                  (size_t)kFields[i].size) == 0;
}

/* the field put back to b's value, as far as the tools' floats can */
static int backTo(const Record *a, const Record *b, int i)
{
    const int at = kFields[i].offset / 4;

    if (kFields[i].kind == INT) {
        return sameField(a, b, i);
    }
    for (int w = at; w < at + kFields[i].size / 4; w++) {
        const float d = a->f[w] - b->f[w];

        if (!(d <= NEAR_FLOAT && d >= -NEAR_FLOAT)) {
            return 0;
        }
    }
    return 1;
}

/* the tool left the field alone from a to b */
static int untouched(const Record *a, const Record *b, int i)
{
    const int at = kFields[i].offset / 4;

    if (kFields[i].kind == INT) {
        return sameField(a, b, i);
    }
    for (int w = at; w < at + kFields[i].size / 4; w++) {
        const float was = a->f[w] < 0.0f ? -a->f[w] : a->f[w];
        const float d = b->f[w] - a->f[w];
        const float room = was * SAME_FLOAT + SAME_FLOAT_ZERO;

        if (!(d <= room && d >= -room)) {
            return 0;
        }
    }
    return 1;
}

static void readRecord(Record *r)
{
    memcpy(&r->s, &GlobalStageSetting, sizeof(r->s));
}

static void forget(void)
{
    const int n = ico_stage_tool_kept();

    if (n > 0) {
        fprintf(stderr,
                "stage settings: %d kept values forgotten (keep_stage_settings %s, developer mode "
                "%s); this area stays as it is until the next one loads\n",
                n, ico_opt_stage_tool_keep() ? "on" : "off",
                ico_opt_developer_mode() ? "on" : "off");
    }
    memset(s_on, 0, sizeof(s_on));
    s_haveOwn = 0;
    s_armed = 0;
}

/* the record as it is, the area's own */
static void takeOwn(void)
{
    readRecord(&s_own);
    s_last = s_own;
    memset(s_ownUnknown, 0, sizeof(s_ownUnknown));
    s_haveOwn = 1;
    s_armed = 0;
}

/* field i's value in r, as the log writes it */
static const char *valueText(const Record *r, int i, char *buf, size_t size)
{
    const int at = kFields[i].offset / 4;

    if (kFields[i].size == 12) {
        snprintf(buf, size, "%g %g %g", (double)r->f[at], (double)r->f[at + 1],
                 (double)r->f[at + 2]);
    } else if (kFields[i].kind == INT) {
        snprintf(buf, size, "%d", r->i[at]);
    } else {
        snprintf(buf, size, "%g", (double)r->f[at]);
    }
    return buf;
}

/* one line for field i: a kept value and the area's own */
static void logField(const char *lead, int i, const char *what)
{
    char kept[64], own[64];

    fprintf(stderr, "stage settings: %s%s %s%s (the area's own %s)\n", lead, kFields[i].name,
            valueText(&s_kept, i, kept, sizeof(kept)), what,
            valueText(&s_own, i, own, sizeof(own)));
}

/* why this area takes no kept values, NULL when it does.  A film between
   areas builds no area at all (StageManager.c start_stage_Load_thread), the
   title's opening movie among them; the word is asked so that stays true. */
static const char *leftAlone(int stage)
{
    if (ico_mv_active != 0) {
        return "the model viewer";
    }
    if (stage == ico_region_cur()->stage_title) {
        return "the title screen";
    }
    return mpegPlay != 0 ? "a film" : NULL;
}

void ico_stage_tool_stage_loaded(int stage)
{
    Record r;
    int lights = 0;
    int filter = 0;
    const int n = ico_stage_tool_kept();
    const char *why;

    if (!active()) {
        forget();
        return;
    }
    takeOwn();
    if (n == 0) {
        return;
    }
    if ((why = leftAlone(stage)) != NULL) {
        fprintf(stderr,
                "stage settings: stage %d is %s and stays its own; the %d kept values go on from "
                "the next area\n",
                stage, why, n);
        return;
    }
    fprintf(stderr, "stage settings: stage %d takes the %d kept values:\n", stage, n);
    r = s_own;
    for (int i = 0; i < N_FIELDS; i++) {
        if (!s_on[i]) {
            continue;
        }
        logField("  ", i, "");
        copyField(&r, &s_kept, i);
        lights |= kFields[i].kind == LIGHT;
        filter |= kFields[i].offset == (int)offsetof(StageSetting, texSampleMode);
    }
    memcpy(&GlobalStageSetting, &r.s, sizeof(r.s));
    s_last = r;
    if (lights) {
        light_AddLight(0, 0, 0);
    }
    if (filter) {
        tex_RemakeRegistersSampleMin(0);
    }
}

void ico_stage_tool_before(void)
{
    if (!active()) {
        return;
    }
    if (!s_haveOwn) {
        takeOwn(); /* turned on in this area */
    }
    readRecord(&s_before);
    for (int i = 0; i < N_FIELDS; i++) {
        if (!sameField(&s_before, &s_last, i)) {
            /* the game wrote it since: the area's own value now */
            copyField(&s_own, &s_before, i);
            s_ownUnknown[i] = 0;
        }
    }
    s_armed = 1;
}

void ico_stage_tool_after(void)
{
    Record now;

    if (!active()) {
        forget();
        return;
    }
    if (!s_armed) {
        return;
    }
    s_armed = 0;
    readRecord(&now);
    for (int i = 0; i < N_FIELDS; i++) {
        if (!rowOnDisc(i) || untouched(&s_before, &now, i)) {
            continue;
        }
        if (!s_ownUnknown[i] && backTo(&now, &s_own, i)) {
            if (s_on[i]) {
                logField("let go: ", i, " was the kept value");
            }
            s_on[i] = 0;
        } else {
            const int first = !s_on[i];

            s_on[i] = 1;
            copyField(&s_kept, &now, i);
            if (first) {
                logField("kept from now on: ", i, "");
            }
        }
    }
    s_last = now;
}

void ico_stage_tool_state_loaded(void)
{
    if (!active()) {
        forget();
        return;
    }
    takeOwn();
    /* the state's area may show a kept value, whose own value nothing here
       knows: changing it goes on keeping it */
    memcpy(s_ownUnknown, s_on, sizeof(s_ownUnknown));
    if (ico_stage_tool_kept() > 0) {
        fprintf(stderr,
                "stage settings: the loaded state's area shows its own; the %d kept values go on "
                "from the next area\n",
                ico_stage_tool_kept());
    }
}

int ico_stage_tool_kept(void)
{
    int n = 0;

    for (int i = 0; i < N_FIELDS; i++) {
        n += s_on[i];
    }
    return n;
}

int ico_stage_tool_field(int i, const char **name, int *offset, int *size)
{
    if (i < 0 || i >= N_FIELDS) {
        return 0;
    }
    *name = kFields[i].name;
    *offset = kFields[i].offset;
    *size = kFields[i].size;
    return 1;
}
