/*
 * port/game/game_journal_live.c
 *
 * The game journal's second half (game_journal.h): the game read into a
 * sample once a Main tick.  Built with the game's include path and record
 * layout into the program (and into game_journal_test with the game
 * stubbed).
 *
 * Where it runs.  gamestate.c calls ico_journal_live_tick at the end of
 * ico_gs_tick, which achievements.c's poll runs once a new Main tick on the
 * host loop's thread after the game's threads ran (host_loop.c): every
 * game thread is parked, as for the achievements' own snapshot.  No game
 * function changes, so a save state of an earlier version resumes in the
 * same code.
 *
 * What it reads, and nothing else: plain loads of the game's globals and
 * objects (stage_no, gameover_flag, the boy's and girl's records, the
 * carrier's record, its enemy work's brain mode, its brain target, the
 * enemy kind list through gobj.c's own list walk) and the objects' root
 * positions computed here as geometryManager.c GetRootPosition computes
 * them, into this file's own buffers.  test_CURRENTROOT is not called: it
 * writes the actor's root buffer and, for other kinds, a global the game
 * reads.  Objects are followed only while the stage is not torn down and no
 * movie runs (gamestate.c's rule), and a pointer only when its table entry
 * names itself (GObj.self).
 */
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "typedef.h"
#include "main.h"
#include "enemy_act.h"
#include "enemy.h"
#include "gobj.h"

#include "../core/region.h"         /* ico_region, ico_region_cur */
#include "../config/sysconf.h"      /* ico_sysconf_video_mode */
#include "../data/tables.h"         /* ico_tables_loaded_*, ico_table_sets */
#include "../platform/report.h"     /* ico_report_set_journal */
#include "../platform/trace_host.h" /* ico_host_main_ticks */
#include "game_journal.h"
#include "ico_gamestate.h"
#include "variants.h"

extern int stageManagerFreeResourceFlag; /* common/src/StageManager.c */
extern int mpegPlay;                     /* common/src/StageManager.c */
extern int systemStatus[];               /* common/src/main.c */

#define ENEMY_KIND 4      /* GObj.kind of an enemy (gamestate.c) */
#define GENERATOR_KIND 33 /* GObj.kind of a generator, a portal (enemy_act.c) */
#define KIND_WALK_MAX 256 /* the enemy list walk's bound */

static int live(const GObj *o)
{
    return o != NULL && o->self == o;
}

/* geometryManager.c GetRootPositionByDObj_i: the root position, through
   the parent node's matrix when the object hangs from one, plus the root
   height; into out only */
static void root_pos(const GObj *o, float out[3])
{
    const Sub15C *d = o->dobj;
    const GObj *q;
    const float *p;

    out[0] = out[1] = out[2] = 0.0f;
    if (d == NULL) {
        return;
    }
    p = d->root.pos;
    q = d->parent.obj;
    if (live(q) && q->dobj != NULL && q->dobj->nodeMtx != 0) {
        const float (*m)[4] =
            (const float (*)[4])((const char *)q->dobj->nodeMtx + (d->parent.node << 6));
        int i;

        for (i = 0; i < 3; i++) {
            out[i] = m[0][i] * p[0] + m[1][i] * p[1] + m[2][i] * p[2] + m[3][i] * p[3];
        }
    } else {
        out[0] = p[0];
        out[1] = p[1];
        out[2] = p[2];
    }
    out[1] += d->root.height;
}

static void sample(IcoJnSample *s)
{
    GObj *g;
    int n;

    memset(s, 0, sizeof *s);
    s->valid = 1;
    s->tick = ico_host_main_ticks();
    s->stage = stage_no;
    s->stage_name = ico_gs_stage_name();
    s->tick_hz = ico_gs_tick_hz();
    s->gameover = gameover_flag;
    s->c_mother = -1;
    if (stageManagerFreeResourceFlag != 0 || mpegPlay != 0 || !live(boyGObj) ||
        GOBJ_ACT(boyGObj) == NULL) {
        return;
    }
    s->actors = 1;
    s->boy_mode = GOBJ_ACT(boyGObj)->actMode;
    root_pos(boyGObj, s->boy);
    if (live(girlGObj) && GOBJ_ACT(girlGObj) != NULL) {
        const Act *a = GOBJ_ACT(girlGObj);
        GObj *c = a->carrier;

        s->girl = 1;
        s->girl_mode = a->actMode;
        root_pos(girlGObj, s->girl_pos);
        /* carried: gamestate.c's test (her carried act and an enemy as her
           carrier; the game never clears `carrier`, so the act decides) */
        if (live(c) && GOBJ_ACT(c) != NULL &&
            ico_gs_girl_carried_by_enemy(a->actMode, c->kind == ENEMY_KIND)) {
            const Act *e = GOBJ_ACT(c);
            GObj *t = e->brainTarget;

            s->carried = 1;
            s->carrier = c;
            s->c_label = c->labelId;
            s->c_mother = live(e->mother) ? e->mother->labelId : -1;
            s->c_model = c->dobj != NULL ? c->dobj->modelId : -1;
            s->c_motion = c->dobj != NULL ? c->dobj->ctrl.motion : -1;
            s->c_brain = e->enemy != NULL ? e->enemy->mode : -1;
            s->c_way_mode = e->wayMode;
            s->c_act_mode = e->actMode;
            s->c_flags20 = e->flags20.ll;
            root_pos(c, s->c_pos);
            s->c_node[0] = e->wayNodeX;
            s->c_node[1] = e->wayNodeY;
            s->c_node[2] = e->wayNodeZ;
            if (live(t) && t->kind == GENERATOR_KIND) {
                s->portal = 1;
                s->portal_label = t->labelId;
                root_pos(t, s->portal_pos);
            }
        }
    }
    n = 0;
    for (g = isysGObjSearchFromObjKindID_begin(ENEMY_KIND); g != NULL && n < KIND_WALK_MAX;
         g = isysGObjSearchFromObjKindID_next(g), n++) {
        if (live(g) && g->active != 0 && g->act != 0 && s->n_shadows < ICO_JN_SHADOWS) {
            s->shadows[s->n_shadows].id = g;
            s->shadows[s->n_shadows].label = g->labelId;
            s->n_shadows++;
        }
    }
}

static char s_tables[256], s_enemy[256];

static size_t report_text(char *out, size_t cap)
{
    return ico_journal_report_text(out, cap);
}

static void values_in(IcoJnValuesIn *v)
{
    static const char *const kTough[] = {
        "the disc's own rows",
        "the disc's rows with the US life, scale and attributes (Shade toughness American)",
        "the disc's own rows, no tougher on later journeys (Shade toughness)",
        "the disc's own rows at a third journey's life (Shade toughness)"};
    const IcoTableSet *set = ico_table_sets[ico_region];
    const int t = ico_variant_shade_toughness();

    memset(v, 0, sizeof *v);
    v->tick_hz = ico_gs_tick_hz();
    v->video_hz = systemStatus[0] ? 50 : 60;
    v->video_setting = ico_sysconf_video_mode();
    v->fixed_60hz = ico_region_cur()->fixed_60hz;
    snprintf(s_tables, sizeof s_tables,
             "%u rows (%u records) read from %s on %s at the start (the disc's own)",
             (unsigned)ico_tables_loaded_rows(), (unsigned)ico_tables_loaded_records(),
             set->boot_elf, set->product);
    snprintf(
        s_enemy, sizeof s_enemy,
        "%s's own, %d rows built into the program (ico2/sugipon/src/enemyKind.c); read as %s%s",
        ico_region_cur()->disc_id, (int)enemyKindRows,
        t >= 0 && t < 4 ? kTough[t] : "the disc's own rows",
        ico_variant_aggression() != 0 ? ", battle type set by Shadow aggression" : "");
    v->tables = s_tables;
    v->enemy_table = s_enemy;
}

static void counts(int count[ICO_GS_EV_COUNT], int arg[ICO_GS_EV_COUNT])
{
    int e;

    for (e = 0; e < ICO_GS_EV_COUNT; e++) {
        count[e] = ico_gs_signaled((IcoGsEvent)e);
        arg[e] = ico_gs_signal_arg((IcoGsEvent)e);
    }
}

static int s_hooked, s_last_stage;

void ico_journal_live_tick(void)
{
    IcoJnSample s;
    IcoJnValuesIn v;
    int count[ICO_GS_EV_COUNT], arg[ICO_GS_EV_COUNT];
    int need;

    sample(&s);
    counts(count, arg);
    /* the values are read only where the block can be written: the first
       tick, a stage change, a new game, a card load */
    need = !s_hooked || s.stage != s_last_stage || count[ICO_GS_EV_NEW_GAME] != 0 ||
           count[ICO_GS_EV_LOAD] != 0;
    if (!s_hooked) {
        s_hooked = 1;
        ico_report_set_journal(report_text);
    }
    s_last_stage = s.stage;
    if (need) {
        values_in(&v);
    }
    ico_journal_feed(&s, count, arg, need ? &v : NULL);
}

void ico_journal_live_state_loaded(void)
{
    IcoJnSample s;
    IcoJnValuesIn v;

    sample(&s);
    values_in(&v);
    ico_journal_state_loaded(&s, &v);
}
