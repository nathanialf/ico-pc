/*
 * port/game/game_journal.c
 *
 * The game journal's first half (game_journal.h): the trackers, the lines,
 * the values block and the report's ring.  Names no game symbol; the
 * samples come from game_journal_live.c (the program) or a test.
 */
#include "game_journal.h"

#include <limits.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "difficulty.h"
#include "ico_rows.h"
#include "options.h"
#include "variants.h"

#include "../core/region.h" /* ico_region_cur: the disc's slug */

/* --- the lines ---------------------------------------------------------- */

/* the kinds of line and their budgets a run (lines; past one every 100th) */
enum {
    K_STAGE,
    K_CAPTURE,
    K_FIGHT,
    K_FALL,
    K_DOWN,
    K_DEATH,
    K_SAVE,
    K_LOAD,
    K_STORY,
    K_VALUES,
    K_COUNT
};

static const unsigned kBudget[K_COUNT] = {1500, 600, 600, 400, 400, 200, 400, 200, 800, 3000};
static const char *const kKindName[K_COUNT] = {"stage", "capture", "fight", "fall",  "down",
                                               "death", "save",    "load",  "story", "values"};

static void (*s_sink)(const char *line);
static unsigned long s_lines, s_left_out;
static unsigned s_kind_n[K_COUNT];
static char s_ring[ICO_JN_RING][ICO_JN_RING_LINE];
static unsigned s_ring_n; /* lines put in the ring so far */

static void put(const char *line)
{
    char *slot = s_ring[s_ring_n % ICO_JN_RING];

    size_t n = strlen(line);

    if (n > ICO_JN_RING_LINE - 1) {
        n = ICO_JN_RING_LINE - 1; /* the ring keeps the head of a long line */
    }
    memcpy(slot, line, n);
    slot[n] = '\0';
    s_ring_n++;
    s_lines++;
    if (s_sink != NULL) {
        s_sink(line);
    } else {
        fprintf(stderr, "%s\n", line);
    }
}

/* A line: "game: <event>: tick <T>, stage <S> "<name>"; <the rest>", the
   event being body's words before its first ": " (all of it when it has
   none): the reader (tools/report_read.py) keys a kind by those words. */
static void line_out(const IcoJnSample *s, const char *body, const char *tail)
{
    char line[ICO_JN_LINE];
    const char *colon = strstr(body, ": ");
    const int ev = colon != NULL ? (int)(colon - body) : (int)strlen(body);
    const char *rest = colon != NULL ? colon + 2 : "";
    int at;

    at = snprintf(line, sizeof line, "game: %.*s: tick %u, stage %d", ev, body, s->tick, s->stage);
    if (at < 0 || (size_t)at >= sizeof line) {
        return;
    }
    if (s->stage_name != NULL && s->stage_name[0] != '\0') {
        at += snprintf(line + at, sizeof line - (size_t)at, " \"%s\"", s->stage_name);
    }
    if ((size_t)at < sizeof line) {
        snprintf(line + at, sizeof line - (size_t)at, "%s%s%s", rest[0] != '\0' ? "; " : "", rest,
                 tail);
    }
    put(line);
}

static void emit(int kind, const IcoJnSample *s, const char *fmt, ...)
    __attribute__((format(printf, 3, 4)));

static void emit(int kind, const IcoJnSample *s, const char *fmt, ...)
{
    char body[ICO_JN_LINE], tail[128];
    const unsigned n = ++s_kind_n[kind];
    va_list ap;

    if (n > kBudget[kind] && n % 100u != 0u) {
        s_left_out++;
        return;
    }
    va_start(ap, fmt);
    vsnprintf(body, sizeof body, fmt, ap);
    va_end(ap);
    tail[0] = '\0';
    if (n > kBudget[kind]) {
        snprintf(tail, sizeof tail,
                 " (line %u of this kind; past its budget of %u a run only every 100th is "
                 "written)",
                 n, kBudget[kind]);
    }
    line_out(s, body, tail);
}

/* the note when a kind's budget is used up (once a kind) */
static void budget_note(int kind, const IcoJnSample *s)
{
    char body[160];

    if (s_kind_n[kind] != kBudget[kind]) {
        return;
    }
    snprintf(body, sizeof body,
             "journal full: %u %s lines this run; from here every 100th is written", kBudget[kind],
             kKindName[kind]);
    line_out(s, body, "");
}

void ico_journal_set_sink(void (*fn)(const char *line))
{
    s_sink = fn;
}

unsigned long ico_journal_lines(void)
{
    return s_lines;
}

unsigned long ico_journal_left_out(void)
{
    return s_left_out;
}

/* --- the motions ------------------------------------------------------------- */

/* Each disc's Shadow motions (options.h ico_opt_shadow_speed_motion, the
   decomp's motion tables): FLY, CARRY_FLY, WALKLOOP1/2, RUNLOOP1-4, then the
   two carry motions (CARRY_RUN and CARRY_RUN_13C on the European family,
   CARRY_WALK and CARRY_RUN on the North American disc and the 2001 builds),
   and the first and last of the pit dive's five SINK motions
   (enemy_act.c actEnemyKidnapEnd and its twins). */
typedef struct {
    const char *slug;
    int fly, carry_fly, walk_lo, run_hi, carry_a, carry_b, carry_a_walks, sink_lo, sink_hi;
} DiscMotions;

static const DiscMotions kMotions[] = {
    {"ntsc", 790, 792, 795, 800, 888, 889, 1, 899, 903},
    {"aug6", 792, 794, 797, 802, 890, 891, 1, 901, 905},
    {"jun26", 823, 825, 828, 833, 923, 924, 1, 934, 938},
    /* the European, Japanese, Korean and Chinese discs */
    {"", 836, 838, 841, 846, 941, 942, 0, 948, 952},
};

IcoJnMotion ico_journal_motion_kind(const char *slug, int motion)
{
    const DiscMotions *d = &kMotions[sizeof kMotions / sizeof kMotions[0] - 1];
    size_t i;

    for (i = 0; slug != NULL && i + 1 < sizeof kMotions / sizeof kMotions[0]; i++) {
        if (strcmp(slug, kMotions[i].slug) == 0) {
            d = &kMotions[i];
            break;
        }
    }
    if (motion >= d->sink_lo && motion <= d->sink_hi) {
        return ICO_JN_MOT_DIVE;
    }
    if (motion == d->carry_fly) {
        return ICO_JN_MOT_CARRY_FLY;
    }
    if (motion == d->carry_a) {
        return d->carry_a_walks ? ICO_JN_MOT_CARRY_WALK : ICO_JN_MOT_CARRY_RUN;
    }
    if (motion == d->carry_b) {
        return ICO_JN_MOT_CARRY_RUN;
    }
    if (motion == d->fly || (slug != NULL && strcmp(slug, "jun26") == 0 && motion == 942)) {
        return ICO_JN_MOT_FLY;
    }
    if (motion >= d->walk_lo && motion <= d->run_hi) {
        return ICO_JN_MOT_RUN;
    }
    return ICO_JN_MOT_OTHER;
}

const char *ico_journal_motion_name(IcoJnMotion m)
{
    static const char *const kNames[ICO_JN_MOT_COUNT] = {
        "other", "carry run", "carry walk", "carry fly", "run", "fly", "dive"};

    return m >= 0 && m < ICO_JN_MOT_COUNT ? kNames[m] : "other";
}

/* --- geometry ------------------------------------------------------------------ */

#define PI_F 3.14159265f
/* a step on the floor shorter than this (units a tick) gives no heading;
   one longer than JUMP_STEP is a jump (a warp, a restart), not travel */
#define HEADING_STEP 0.5f
#define JUMP_STEP 200.0f

static float flat_dist(const float *a, const float *b)
{
    const float dx = a[0] - b[0], dz = a[2] - b[2];

    return sqrtf(dx * dx + dz * dz);
}

static float wrap_deg(float d)
{
    while (d > 180.0f) {
        d -= 360.0f;
    }
    while (d < -180.0f) {
        d += 360.0f;
    }
    return d;
}

/* --- the state --------------------------------------------------------------- */

typedef struct {
    int on;
    unsigned n;
    unsigned start_tick;
    const void *carrier;
    int label, mother, model, carriers, grab_label;
    unsigned ticks;
    unsigned mot[ICO_JN_MOT_COUNT];
    int last_other;
    float start[3], last[3];
    float dist;
    unsigned jumps;
    float turn_abs, turn_net, heading;
    int have_heading;
    unsigned nodes;
    float node[3];
    int have_node;
    unsigned still;
    int portal, portal_label, portal_changes;
    float portal_pos[3];
    unsigned dive_at; /* ticks carried when the dive began, 0 none */
    int brain;
    float girl[3];
    /* issue 231's checks (handbacks/I231B.md): flights (edges into act 6),
       the rises of the after-fly bits 0 and 9 of flags20, the angle swept
       round the portal and the nearest the carrier came to it */
    unsigned flights, bit0_rises, bit9_rises;
    int last_act;
    unsigned long long last_f20;
    float round_deg, round_prev, nearest;
    int have_round;
} Capture;

typedef struct {
    int on;
    unsigned n;
    unsigned start_tick;
    unsigned came, vanished, kills, captures, downs;
    int most;
    unsigned empty;
} Fight;

typedef struct {
    int mode;
    int falling;
    unsigned fall_tick;
    float fall_from[3];
} Body;

static int s_started;
static IcoJnSample s_prev;
static int s_have_prev;

static int s_stage = INT_MIN; /* no stage seen yet (no disc has this number) */
static const char *s_stage_name_prev;
static int s_stage_pending, s_stage_from;
static unsigned s_stage_tick;
static unsigned s_room_falls, s_room_downs, s_room_kills, s_room_captures;

static Capture s_cap;
static unsigned s_captures;
static int s_grab_label = -1;

static Fight s_fight;
static unsigned s_fights;
static IcoJnShadow s_last[ICO_JN_SHADOWS];
static int s_last_n;

static Body s_boy = {-1, 0, 0, {0, 0, 0}}, s_girl = {-1, 0, 0, {0, 0, 0}};

static char s_values[3072];
static int s_have_values;
static unsigned s_values_tick;

char *ico_journal__ring_slot(unsigned k)
{
    return s_ring[k % ICO_JN_RING];
}

void ico_journal_reset(void)
{
    s_lines = s_left_out = 0;
    memset(s_kind_n, 0, sizeof s_kind_n);
    memset(s_ring, 0, sizeof s_ring);
    s_ring_n = 0;
    s_started = 0;
    s_have_prev = 0;
    s_stage = INT_MIN;
    s_stage_name_prev = NULL;
    s_stage_pending = 0;
    s_room_falls = s_room_downs = s_room_kills = s_room_captures = 0;
    memset(&s_cap, 0, sizeof s_cap);
    s_captures = 0;
    s_grab_label = -1;
    memset(&s_fight, 0, sizeof s_fight);
    s_fights = 0;
    s_last_n = 0;
    s_boy.mode = s_girl.mode = -1;
    s_boy.falling = s_girl.falling = 0;
    s_values[0] = '\0';
    s_have_values = 0;
    s_values_tick = 0;
}

/* --- the values block ------------------------------------------------------- */

static size_t add(char *out, size_t cap, size_t at, const char *fmt, ...)
    __attribute__((format(printf, 4, 5)));

static size_t add(char *out, size_t cap, size_t at, const char *fmt, ...)
{
    va_list ap;
    int n;

    if (at >= cap) {
        return at;
    }
    va_start(ap, fmt);
    n = vsnprintf(out + at, cap - at, fmt, ap);
    va_end(ap);
    return n < 0 ? at : at + (size_t)n;
}

/* the words of a that are not in b at the same place ("key=value" lists
   in the same key order, difficulty.h ico_difficulty_rows_format) */
static void words_not_in(const char *a, const char *b, char *out, size_t cap)
{
    size_t at = 0;

    out[0] = '\0';
    while (*a != '\0') {
        const size_t na = strcspn(a, " "), nb = strcspn(b, " ");

        if (na != nb || strncmp(a, b, na) != 0) {
            at = add(out, cap, at, "%s%.*s", at ? " " : "", (int)na, a);
        }
        a += na;
        b += nb;
        a += *a == ' ';
        b += *b == ' ';
    }
}

static const char *mode_name(int mode)
{
    return mode >= 0 && mode < ICO_DIFF_MODE_COUNT ? ico_difficulty_mode_name((IcoDiffMode)mode)
                                                   : "unknown";
}

int ico_journal_values_text(char *out, size_t cap, const IcoJnValuesIn *v)
{
    const IcoDifficulty *d = ico_difficulty_active();
    IcoDifficulty normal;
    char rows[ICO_DIFF_ROWS_TEXT_MAX], nrows[ICO_DIFF_ROWS_TEXT_MAX], diff[ICO_DIFF_ROWS_TEXT_MAX];
    char journey[24];
    const int hz = v != NULL ? v->tick_hz : 0;
    const float speed = ico_opt_shadow_speed_factor();
    const int pit = ico_opt_pit_time();
    const int pit_ticks = ico_opt_pit_chain_ticks();
    char pit_s[24];
    static const IcoVariantId kGlobal[] = {
        ICO_VARIANT_NO_CUTSCENE_LOOK,  ICO_VARIANT_IGNORE_CUTSCENE_CAMERAS,
        ICO_VARIANT_SWORD_COLOUR,      ICO_VARIANT_WEAPON,
        ICO_VARIANT_CHAIN_SWING_SPEED, ICO_VARIANT_CHAIN_SWING_DAMPING};
    size_t at = 0, i;
    int changed = 0;

    if (cap == 0) {
        return 0;
    }
    out[0] = '\0';
    pit_s[0] = '\0';
    if (pit != ICO_PIT_ORIGINAL) {
        snprintf(pit_s, sizeof pit_s, "%d s", ico_opt_pit_seconds());
    }
    /* the tick rate and its source */
    if (v == NULL) {
        at = add(out, cap, at, "value tick_rate: not known\n");
    } else if (v->fixed_60hz) {
        at = add(out, cap, at, "value tick_rate: %d a second (60 Hz: the disc's only video mode)\n",
                 hz);
    } else if (v->video_setting < 0) {
        at = add(out, cap, at,
                 "value tick_rate: %d a second (%d Hz: [video] video_mode not set, the port's "
                 "default 60 Hz; the disc's own default is 50 Hz)\n",
                 hz, v->video_hz);
    } else {
        at = add(out, cap, at,
                 "value tick_rate: %d a second (%d Hz: the setting [video] video_mode = %s)\n", hz,
                 v->video_hz, v->video_setting ? "pal50" : "60hz");
    }
    at = add(out, cap, at, "value disc_tables: %s\n",
             v != NULL && v->tables != NULL ? v->tables : "not known");
    at = add(out, cap, at, "value enemy_table: %s\n",
             v != NULL && v->enemy_table != NULL ? v->enemy_table : "not known");
    /* the journey's record: Normal's rows are the game's own */
    ico_difficulty_preset(ICO_DIFF_NORMAL, &normal);
    ico_difficulty_rows_format(d, rows, sizeof rows);
    ico_difficulty_rows_format(&normal, nrows, sizeof nrows);
    words_not_in(rows, nrows, diff, sizeof diff);
    ico_difficulty_journey_text(d, journey, sizeof journey);
    at = add(
        out, cap, at,
        "value difficulty: %s (chosen %s; the journey's record, origin %s, journey %s): %s%s\n",
        mode_name((int)ico_difficulty_classify(d)), mode_name(d->mode),
        d->origin >= 0 && d->origin < ICO_DIFF_ORIGIN_COUNT
            ? ico_difficulty_origin_name((IcoDiffOrigin)d->origin)
            : "unknown",
        journey, diff[0] != '\0' ? "rows not the game's own: " : "every row the game's own", diff);
    at = add(out, cap, at, "value rows: %s (the journey's record)\n", rows);
    at = add(out, cap, at,
             "value shadow_speed: x%.2f, turn x%.2f on the walking, running and flying motions "
             "(the journey's record, row shadow_speed; x1.00 is the game's own)\n",
             (double)speed, (double)speed);
    at = add(out, cap, at,
             "value pit_time: %s%s, the disc's pull-in %d ticks (%.1f s), factor %.2f (the "
             "journey's record, row pit_time; original is the game's own)\n",
             pit == ICO_PIT_ORIGINAL ? "original" : "", pit_s, pit_ticks, (double)pit_ticks / 30.0,
             (double)ico_opt_pit_time_factor());
    at = add(out, cap, at,
             "value hold_type: %s, in force %s (the setting Hold type, [gameplay] hold_type; disc "
             "is the game's own)\n",
             ico_opt_hold_type_name(ico_opt_hold_choice()),
             ico_opt_hold_type() == ICO_HOLD_TOGGLE ? "toggle" : "hold");
    at = add(out, cap, at,
             "value door_fix: %s (the setting Doorway fix, [gameplay] door_fix; off is the game's "
             "own)\n",
             ico_opt_door_fix() ? "on" : "off");
    at = add(out, cap, at,
             "value stick_fix: %s (the setting [gameplay] stick_fix; off is the game's own)\n",
             ico_opt_stick_fix() ? "on" : "off");
    at = add(out, cap, at, "value variants:");
    for (i = 0; i < sizeof kGlobal / sizeof kGlobal[0]; i++) {
        const IcoVariantId id = kGlobal[i];
        const int x = ico_variant_get(id);
        /* the shipped value: index 0, the chain rows' index 3 (the game's 4) */
        const int own =
            id == ICO_VARIANT_CHAIN_SWING_SPEED || id == ICO_VARIANT_CHAIN_SWING_DAMPING ? 3 : 0;

        changed += x != own;
        at = add(out, cap, at, " %s=%s%s", ico_variant_key(id), ico_variant_value_name(id, x),
                 x != own ? "*" : "");
    }
    at = add(out, cap, at, " (the settings in [variants]; %s)\n",
             changed ? "* is not the game's own" : "each the game's own");
    at = add(out, cap, at, "value developer: developer mode %s, free movement %s\n",
             ico_opt_developer_mode() ? "on" : "off", ico_free_movement() ? "on" : "off");
    return at > (size_t)0x7fffffff ? 0x7fffffff : (int)at;
}

/* the block as lines, each with the head; why names the occasion */
static void values_block(const IcoJnSample *s, const IcoJnValuesIn *v, const char *why,
                         const char *text)
{
    const char *p = text;
    int n = 0;

    for (const char *q = text; *q != '\0'; q++) {
        n += *q == '\n';
    }
    emit(K_VALUES, s, "values: %d lines follow (%s)", n, why);
    while (*p != '\0') {
        const size_t len = strcspn(p, "\n");

        emit(K_VALUES, s, "%.*s", (int)len, p);
        p += len;
        p += *p == '\n';
    }
    budget_note(K_VALUES, s);
    snprintf(s_values, sizeof s_values, "%s", text);
    s_have_values = 1;
    s_values_tick = s->tick;
    (void)v;
}

static void values_now(const IcoJnSample *s, const IcoJnValuesIn *v, const char *why, int always)
{
    char text[sizeof s_values];

    ico_journal_values_text(text, sizeof text, v);
    if (always || !s_have_values || strcmp(text, s_values) != 0) {
        values_block(s, v, why, text);
    }
}

/* --- captures ------------------------------------------------------------------ */

static void cap_begin(const IcoJnSample *s)
{
    memset(&s_cap, 0, sizeof s_cap);
    s_cap.on = 1;
    s_cap.n = ++s_captures;
    s_cap.start_tick = s->tick;
    s_cap.carrier = s->carrier;
    s_cap.label = s->c_label;
    s_cap.mother = s->c_mother;
    s_cap.model = s->c_model;
    s_cap.carriers = 1;
    s_cap.grab_label = s_grab_label;
    s_cap.last_other = -1;
    memcpy(s_cap.start, s->c_pos, sizeof s_cap.start);
    memcpy(s_cap.last, s->c_pos, sizeof s_cap.last);
    memcpy(s_cap.girl, s->girl_pos, sizeof s_cap.girl);
    s_cap.brain = s->c_brain;
    s_cap.last_act = s->c_act_mode;
    s_cap.last_f20 = s->c_flags20;
    s_cap.nearest = -1.0f;
    s_room_captures++;
    if (s_fight.on) {
        s_fight.captures++;
    }
    emit(K_CAPTURE, s,
         "capture: %u, Shadow label %d (model %d, from generator %d) took her at (%.0f, %.0f, "
         "%.0f), Ico %.0f units away; %d Shadows active%s",
         s_cap.n, s->c_label, s->c_model, s->c_mother, (double)s->c_pos[0], (double)s->c_pos[1],
         (double)s->c_pos[2], (double)flat_dist(s->boy, s->c_pos), s->n_shadows,
         s_grab_label >= 0 ? "" : " (no grab signal seen)");
    s_grab_label = -1;
}

static void cap_step(const IcoJnSample *s)
{
    IcoJnMotion m = ico_journal_motion_kind(ico_region_cur()->slug, s->c_motion);
    const float step = flat_dist(s->c_pos, s_cap.last);

    s_cap.ticks++;
    if (s->carrier != s_cap.carrier) {
        s_cap.carriers++;
        s_cap.carrier = s->carrier;
        s_cap.label = s->c_label;
        s_cap.model = s->c_model;
        s_cap.mother = s->c_mother;
        s_cap.have_heading = 0;
    }
    s_cap.mot[m]++;
    if (m == ICO_JN_MOT_OTHER) {
        s_cap.last_other = s->c_motion;
    }
    if (m == ICO_JN_MOT_DIVE && s_cap.dive_at == 0) {
        s_cap.dive_at = s_cap.ticks;
    }
    if (step > JUMP_STEP) {
        s_cap.jumps++;
        s_cap.have_heading = 0;
    } else {
        s_cap.dist += step;
        if (step >= HEADING_STEP) {
            const float h =
                atan2f(s->c_pos[0] - s_cap.last[0], s->c_pos[2] - s_cap.last[2]) * (180.0f / PI_F);

            if (s_cap.have_heading) {
                const float t = wrap_deg(h - s_cap.heading);

                s_cap.turn_net += t;
                s_cap.turn_abs += fabsf(t);
            }
            s_cap.heading = h;
            s_cap.have_heading = 1;
        } else {
            s_cap.still++;
        }
    }
    memcpy(s_cap.last, s->c_pos, sizeof s_cap.last);
    if (!s_cap.have_node || memcmp(s_cap.node, s->c_node, sizeof s_cap.node) != 0) {
        s_cap.nodes += s_cap.have_node;
        memcpy(s_cap.node, s->c_node, sizeof s_cap.node);
        s_cap.have_node = 1;
    }
    if (s->portal) {
        if (s_cap.portal && s->portal_label != s_cap.portal_label) {
            s_cap.portal_changes++;
        }
        s_cap.portal = 1;
        s_cap.portal_label = s->portal_label;
        memcpy(s_cap.portal_pos, s->portal_pos, sizeof s_cap.portal_pos);
    }
    s_cap.brain = s->c_brain;
    if (s->c_act_mode == 6 && s_cap.last_act != 6) {
        s_cap.flights++;
    }
    s_cap.bit0_rises += (unsigned)((s->c_flags20 & 1ull) && !(s_cap.last_f20 & 1ull));
    s_cap.bit9_rises += (unsigned)((s->c_flags20 & 0x200ull) && !(s_cap.last_f20 & 0x200ull));
    s_cap.last_act = s->c_act_mode;
    s_cap.last_f20 = s->c_flags20;
    if (s_cap.portal) {
        const float d = flat_dist(s->c_pos, s_cap.portal_pos);
        const float a =
            atan2f(s->c_pos[0] - s_cap.portal_pos[0], s->c_pos[2] - s_cap.portal_pos[2]) *
            (180.0f / PI_F);

        if (s_cap.nearest < 0.0f || d < s_cap.nearest) {
            s_cap.nearest = d;
        }
        if (s_cap.have_round && d >= 1.0f) {
            s_cap.round_deg += wrap_deg(a - s_cap.round_prev);
        }
        if (d >= 1.0f) {
            s_cap.round_prev = a;
            s_cap.have_round = 1;
        }
    }
    if (s->girl) {
        memcpy(s_cap.girl, s->girl_pos, sizeof s_cap.girl);
    }
}

static const char *brain_name(int mode)
{
    /* enemy_act.c brainModeTable, one table on every disc */
    static const char *const kNames[] = {
        "START",     "IDLE",  "AWAIT",  "TO_BOY",   "TO_GIRL", "TO_GENE",  "FIND_GIRL",
        "BODYGUARD", "CLING", "ATTACK", "SHOULDER", "PICKUP",  "BODYSLAM", "IRREGULAR"};

    return mode >= 0 && mode < (int)(sizeof kNames / sizeof kNames[0]) ? kNames[mode] : "unknown";
}

static void cap_end(const IcoJnSample *s, const char *how)
{
    char portal[160], dive[64], carriers[32], other[32];
    const float hz = s->tick_hz > 0 ? (float)s->tick_hz : 30.0f;
    const float secs = (float)s_cap.ticks / hz;
    const float *goal = s_cap.portal ? s_cap.portal_pos : s_cap.last;
    const float straight = flat_dist(s_cap.start, goal);
    const float circles = floorf(fabsf(s_cap.turn_net) / 360.0f);
    char ratio[24];

    if (s_cap.portal) {
        char changed[40];

        changed[0] = '\0';
        if (s_cap.portal_changes) {
            snprintf(changed, sizeof changed, " (changed %d times)", s_cap.portal_changes);
        }
        snprintf(portal, sizeof portal,
                 "portal label %d at (%.0f, %.0f, %.0f)%s, she ended %.0f units from it",
                 s_cap.portal_label, (double)s_cap.portal_pos[0], (double)s_cap.portal_pos[1],
                 (double)s_cap.portal_pos[2], changed,
                 (double)flat_dist(s_cap.girl, s_cap.portal_pos));
    } else {
        snprintf(portal, sizeof portal, "no portal named (her brain never headed for one)");
    }
    dive[0] = '\0';
    if (s_cap.dive_at != 0) {
        snprintf(dive, sizeof dive, ", the dive from its tick %u", s_cap.dive_at);
    }
    carriers[0] = '\0';
    if (s_cap.carriers > 1) {
        snprintf(carriers, sizeof carriers, ", %d carriers in turn", s_cap.carriers);
    }
    other[0] = '\0';
    if (s_cap.last_other >= 0) {
        snprintf(other, sizeof other, " (last %d)", s_cap.last_other);
    }
    if (straight >= 1.0f) {
        snprintf(ratio, sizeof ratio, "%.2f", (double)(s_cap.dist / straight));
    } else {
        snprintf(ratio, sizeof ratio, "-");
    }
    emit(K_CAPTURE, s,
         "capture end: %u, %s; carried %u ticks (%.1f s)%s by Shadow label %d (model %d, from "
         "generator %d)%s; motions carry run %u, carry walk %u, carry fly %u, run %u, fly %u, dive "
         "%u, other %u%s; travelled %.0f units (%.0f a second), straight line %.0f units (path %s "
         "times it), %u jumps; turned %.0f degrees, net %.0f (%.0f full circles); path nodes %u; "
         "still %u ticks; %s; round the portal %.1f times, nearest %.0f units, reached it %s; "
         "flights %u, after-fly bit 0 rose %u, bit 9 rose %u; from (%.0f, %.0f, %.0f) to (%.0f, "
         "%.0f, %.0f); brain %s at the end",
         s_cap.n, how, s_cap.ticks, (double)secs, dive, s_cap.label, s_cap.model, s_cap.mother,
         carriers, s_cap.mot[ICO_JN_MOT_CARRY_RUN], s_cap.mot[ICO_JN_MOT_CARRY_WALK],
         s_cap.mot[ICO_JN_MOT_CARRY_FLY], s_cap.mot[ICO_JN_MOT_RUN], s_cap.mot[ICO_JN_MOT_FLY],
         s_cap.mot[ICO_JN_MOT_DIVE], s_cap.mot[ICO_JN_MOT_OTHER], other, (double)s_cap.dist,
         secs > 0.0f ? (double)(s_cap.dist / secs) : 0.0, (double)straight, ratio, s_cap.jumps,
         (double)s_cap.turn_abs, (double)s_cap.turn_net, (double)circles, s_cap.nodes, s_cap.still,
         portal, (double)(fabsf(s_cap.round_deg) / 360.0f), (double)s_cap.nearest,
         s_cap.dive_at != 0 ? "yes" : "no", s_cap.flights, s_cap.bit0_rises, s_cap.bit9_rises,
         (double)s_cap.start[0], (double)s_cap.start[1], (double)s_cap.start[2],
         (double)s_cap.last[0], (double)s_cap.last[1], (double)s_cap.last[2],
         brain_name(s_cap.brain));
    budget_note(K_CAPTURE, s);
    s_cap.on = 0;
}

/* --- fights ------------------------------------------------------------------- */

static int listed(const IcoJnShadow *list, int n, const IcoJnShadow *x)
{
    int i;

    for (i = 0; i < n; i++) {
        if (list[i].id == x->id && list[i].label == x->label) {
            return 1;
        }
    }
    return 0;
}

static void fight_end(const IcoJnSample *s, const char *why, int left)
{
    const float hz = s->tick_hz > 0 ? (float)s->tick_hz : 30.0f;
    const unsigned ticks = s->tick - s_fight.start_tick;
    const unsigned gone = s_fight.vanished > s_fight.kills ? s_fight.vanished - s_fight.kills : 0;

    emit(
        K_FIGHT, s,
        "fight end: %u, %s; lasted %u ticks (%.1f s); Shadows came %u (at most %d at once), killed "
        "%u, gone otherwise %u, left %d; captures %u, Ico down %u",
        s_fight.n, why, ticks, (double)((float)ticks / hz), s_fight.came, s_fight.most,
        s_fight.kills, gone, left, s_fight.captures, s_fight.downs);
    budget_note(K_FIGHT, s);
    s_fight.on = 0;
}

static void fight_step(const IcoJnSample *s, int kills)
{
    const int hz = s->tick_hz > 0 ? s->tick_hz : 30;
    unsigned came = 0, vanished = 0;
    int i;

    for (i = 0; i < s->n_shadows; i++) {
        came += !listed(s_last, s_last_n, &s->shadows[i]);
    }
    for (i = 0; i < s_last_n; i++) {
        vanished += !listed(s->shadows, s->n_shadows, &s_last[i]);
    }
    if (!s_fight.on && s->n_shadows > 0) {
        char labels[160];
        size_t at = 0;

        memset(&s_fight, 0, sizeof s_fight);
        s_fight.on = 1;
        s_fight.n = ++s_fights;
        s_fight.start_tick = s->tick;
        labels[0] = '\0';
        for (i = 0; i < s->n_shadows && i < 8; i++) {
            at = add(labels, sizeof labels, at, "%s%d", i ? ", " : "", s->shadows[i].label);
        }
        emit(K_FIGHT, s, "fight: %u, %d Shadows came (labels %s%s)", s_fight.n, s->n_shadows,
             labels, s->n_shadows > 8 ? ", ..." : "");
    }
    if (s_fight.on) {
        s_fight.came += came;
        s_fight.vanished += vanished;
        s_fight.kills += (unsigned)kills;
        if (s->n_shadows > s_fight.most) {
            s_fight.most = s->n_shadows;
        }
        s_fight.empty = s->n_shadows > 0 ? 0 : s_fight.empty + 1;
        if (s_fight.empty >= (unsigned)(3 * hz)) {
            fight_end(s, "no Shadow for 3 s", 0);
        }
    }
    s_last_n = s->n_shadows < ICO_JN_SHADOWS ? s->n_shadows : ICO_JN_SHADOWS;
    memcpy(s_last, s->shadows, (size_t)s_last_n * sizeof s_last[0]);
}

/* --- falls, downs, deaths ----------------------------------------------------- */

#define MODE_FALL 5    /* actModeTbl's FALL, every disc (difficulty.h) */
#define MODE_DOWN 0x15 /* actCommonDown */
#define MODE_DEAD 0x16 /* actCommonDie */
#define MODE_STONE 24  /* actCommonStoneDead (gamestate.c STONEDEAD_ACT_MODE) */

static void body_step(const IcoJnSample *s, Body *b, const char *who, int mode, const float *pos)
{
    if (mode == b->mode) {
        return;
    }
    if (b->falling && mode != MODE_FALL) {
        emit(K_FALL, s,
             "fall: %s fell %.0f units in %u ticks from (%.0f, %.0f, %.0f), landed in act mode %d",
             who, (double)(b->fall_from[1] - pos[1]), s->tick - b->fall_tick,
             (double)b->fall_from[0], (double)b->fall_from[1], (double)b->fall_from[2], mode);
        budget_note(K_FALL, s);
        b->falling = 0;
        s_room_falls++;
    }
    if (mode == MODE_FALL) {
        b->falling = 1;
        b->fall_tick = s->tick;
        memcpy(b->fall_from, pos, sizeof b->fall_from);
    } else if (mode == MODE_DOWN) {
        emit(K_DOWN, s, "down: %s knocked down at (%.0f, %.0f, %.0f)", who, (double)pos[0],
             (double)pos[1], (double)pos[2]);
        budget_note(K_DOWN, s);
        s_room_downs++;
        if (s_fight.on && b == &s_boy) {
            s_fight.downs++;
        }
    } else if (mode == MODE_DEAD) {
        emit(K_DEATH, s, "death: %s, %s at (%.0f, %.0f, %.0f)", who,
             b == &s_boy ? "a fatal fall" : "her death", (double)pos[0], (double)pos[1],
             (double)pos[2]);
    } else if (mode == MODE_STONE && b == &s_boy) {
        emit(K_DEATH, s, "death: Ico turned to stone at (%.0f, %.0f, %.0f)", (double)pos[0],
             (double)pos[1], (double)pos[2]);
    }
    b->mode = mode;
}

/* --- stages and signals ------------------------------------------------------ */

static void stage_line(const IcoJnSample *s, int placed)
{
    char where[96];

    if (placed) {
        snprintf(where, sizeof where, "Ico at (%.0f, %.0f, %.0f)%s", (double)s->boy[0],
                 (double)s->boy[1], (double)s->boy[2], s->girl ? ", Yorda here" : "");
    } else {
        snprintf(where, sizeof where, "Ico not placed");
    }
    emit(K_STAGE, s,
         "stage: entered from %d \"%s\" %u ticks after it began; %s; in the room before falls %u, "
         "downs %u, Shadows killed %u, captures %u; values of tick %u",
         s_stage_from, s_stage_name_prev != NULL ? s_stage_name_prev : "", s->tick - s_stage_tick,
         where, s_room_falls, s_room_downs, s_room_kills, s_room_captures, s_values_tick);
    budget_note(K_STAGE, s);
    s_room_falls = s_room_downs = s_room_kills = s_room_captures = 0;
    s_stage_pending = 0;
}

static void story(const IcoJnSample *s, const int count[ICO_GS_EV_COUNT],
                  const int arg[ICO_GS_EV_COUNT], const IcoJnValuesIn *v)
{
    if (count[ICO_GS_EV_NEW_GAME]) {
        emit(K_STORY, s, "new game");
        values_now(s, v, "new game", 1);
    }
    if (count[ICO_GS_EV_LOAD]) {
        emit(K_LOAD, s, "load: a memory card load began");
        values_now(s, v, "card load", 1);
    }
    if (count[ICO_GS_EV_SAVE_DONE]) {
        emit(K_SAVE, s, "save: a memory card save on the couch label %d", arg[ICO_GS_EV_SAVE_DONE]);
    }
    if (count[ICO_GS_EV_CHECKPOINT]) {
        emit(K_SAVE, s,
             "checkpoint: the game block kept (a script's checkpoint, an idol door or a couch; "
             "%d this tick)",
             count[ICO_GS_EV_CHECKPOINT]);
    }
    if (count[ICO_GS_EV_GAME_OVER]) {
        emit(K_STORY, s, "game over");
    }
    if (count[ICO_GS_EV_ENDING]) {
        emit(K_STORY, s, "ending: game clear %d", arg[ICO_GS_EV_ENDING]);
    }
    if (count[ICO_GS_EV_FMV_END]) {
        emit(K_STORY, s, "movie: %s", arg[ICO_GS_EV_FMV_END] ? "skipped" : "played out");
    }
    if (count[ICO_GS_EV_DEMO_END]) {
        emit(K_STORY, s, "cutscene: part %d %s", arg[ICO_GS_EV_DEMO_END] >> 1,
             arg[ICO_GS_EV_DEMO_END] & 1 ? "skipped" : "played out");
    }
    if (count[ICO_GS_EV_WEAPON]) {
        emit(K_STORY, s, "weapon: kind %d picked up", arg[ICO_GS_EV_WEAPON]);
    }
    budget_note(K_STORY, s);
    budget_note(K_SAVE, s);
    budget_note(K_LOAD, s);
}

void ico_journal_feed(const IcoJnSample *s, const int count[ICO_GS_EV_COUNT],
                      const int arg[ICO_GS_EV_COUNT], const IcoJnValuesIn *v)
{
    const int kills = count[ICO_GS_EV_ENEMY_KILLED];

    if (!s->valid) {
        return;
    }
    if (!s_started) {
        s_started = 1;
        s_stage = s->stage;
        s_stage_tick = s->tick;
        values_now(s, v, "start", 1);
    }
    if (count[ICO_GS_EV_YORDA_GRABBED]) {
        s_grab_label = arg[ICO_GS_EV_YORDA_GRABBED];
    }
    s_room_kills += (unsigned)kills;
    /* a stage change ends what the room held */
    if (s->stage != s_stage) {
        if (s_cap.on) {
            cap_end(s, "cut off (the stage changed)");
        }
        if (s_fight.on) {
            fight_end(s, "stage left", s_last_n);
        }
        s_last_n = 0;
        if (s_stage_pending) {
            stage_line(s, 0);
        }
        s_stage_from = s_stage;
        s_stage_name_prev = s_have_prev ? s_prev.stage_name : NULL;
        s_stage = s->stage;
        s_stage_tick = s->tick;
        s_stage_pending = 1;
        s_boy.mode = s_girl.mode = -1;
        s_boy.falling = s_girl.falling = 0;
        values_now(s, v, "stage change: a value changed", 0);
    }
    story(s, count, arg, v);
    if (s->actors) {
        if (s_stage_pending) {
            stage_line(s, 1);
        }
        body_step(s, &s_boy, "Ico", s->boy_mode, s->boy);
        if (s->girl) {
            body_step(s, &s_girl, "Yorda", s->girl_mode, s->girl_pos);
        }
        if (s_cap.on && s->gameover) {
            cap_step(s);
            cap_end(s, "portal (she was taken in: the game over)");
        } else if (s_cap.on && !s->carried) {
            cap_end(s, s_cap.dive_at != 0 ? "rescued (pulled out at the portal)"
                                          : "dropped (before the portal)");
        } else if (s_cap.on) {
            cap_step(s);
        } else if (s->carried && !s->gameover) {
            cap_begin(s);
            cap_step(s);
        }
        fight_step(s, kills);
    } else if (s_cap.on) {
        cap_end(s, "cut off (the objects went: a load or a movie)");
    } else if (s_fight.on) {
        s_fight.kills += (unsigned)kills;
    }
    s_prev = *s;
    s_have_prev = 1;
}

void ico_journal_state_loaded(const IcoJnSample *s, const IcoJnValuesIn *v)
{
    if (s_cap.on) {
        cap_end(s, "cut off (a save state was loaded)");
    }
    if (s_fight.on) {
        fight_end(s, "a save state was loaded", s_last_n);
    }
    s_last_n = 0;
    s_boy.mode = s_girl.mode = -1;
    s_boy.falling = s_girl.falling = 0;
    s_started = 1;
    s_stage = s->stage;
    s_stage_tick = s->tick;
    s_stage_pending = 0;
    emit(K_LOAD, s, "state load: a save state put the game back to this tick");
    values_now(s, v, "state load", 1);
    s_prev = *s;
    s_have_prev = 1;
}

/* --- the report ---------------------------------------------------------------- */

size_t ico_journal_report_text(char *out, size_t cap)
{
    size_t at = 0;
    unsigned first, i;

    if (out == NULL || cap == 0) {
        return 0;
    }
    out[0] = '\0';
    at = add(out, cap, at,
             "ICO PC game journal (docs/port/GAME_JOURNAL.md): %lu lines this run, %lu left out "
             "past their budgets\n\nvalues in effect (the block of tick %u):\n%s\n",
             s_lines, s_left_out, s_values_tick, s_have_values ? s_values : "(none yet)\n");
    first = s_ring_n > ICO_JN_RING ? s_ring_n - ICO_JN_RING : 0;
    at = add(out, cap, at, "the last %u lines:\n", s_ring_n - first);
    for (i = first; i < s_ring_n && at < cap; i++) {
        /* bounded: a crash's report on another thread may read a slot the
           host thread is rewriting, before its NUL (put) */
        at = add(out, cap, at, "%.*s\n", ICO_JN_RING_LINE - 1, s_ring[i % ICO_JN_RING]);
    }
    return at < cap ? at : cap - 1;
}
