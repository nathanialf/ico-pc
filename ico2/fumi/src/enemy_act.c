#include "enemy_act.h"
#include "debug.h"
#include "gamesys.h"
#include "gobj.h"
#include "obj_manager.h"
#include "gobj_process.h"
#include "act-game.h"
#include "act.h"
#include "boyact.h"
#include "gather_effect.h"
#include "camera-editor.h"
#include "ebrain.h"
#include "generator.h"
#include "enemy.h"
#include "geometryManager.h"
#include "motionOrientManager.h"
#include "quaternion.h"
#include <string.h>
#include "commonact.h"
#include "gflag.h"
#include "StageManager.h"
#include "backStage.h"
#include "matrixDrive.h"
#include "StageAnimation.h"
#include "darkVolume.h"
#include "sugiCommon.h"
#include <libvu0.h>
#include "act-way.h"
#include "isys.h"
#include "Matrix.h"

/* port/game/options.c: [gameplay] yorda_safe */
extern int ico_opt_yorda_safe(void);
/* PC port: port/game/options.c: [gameplay] pit_time.  The time factor (the seconds set
   over the disc's own pull-in time, 1 for Original) and the dive's play-speed ratio with
   it applied (2x under a stage camera effect, else 1x, divided by the factor);
   actEnemyKidnapEnd uses both. */
extern float ico_opt_pit_time_factor(void);
extern float ico_opt_pit_dive_ratio(int camera);
/* PC port: port/game/options.c: [gameplay] shadows_together.  1: the Shadow waits its
   turn (another Shadow is attacking and the option is off), 0: it may go; counts and
   logs each time the option lets one go (EnemyUtil_isOtherStatus) */
extern int ico_opt_shadow_waits(int other_attacking);
/* PC port: port/game/no_shadows.h: No Shadows (the journey's Customize row).  ico_no_shadows:
   1 while it is on.  ico_no_shadows_hold: the same answer for actEnemyStart, counting one Shadow
   held back (was_dead: it began in its pit).  ico_no_shadows_forced: the log line of a forced
   condition (0: a forced grab of Yorda skipped). */
extern int ico_no_shadows(void);
extern int ico_no_shadows_hold(int label, int was_dead);
extern void ico_no_shadows_forced(int what, int a);

/* port/game/gamestate.c: achievement signals */
#include "ico_gamestate.h"
#include "GifPacket.h"
#include "debug_exception.h"
#include "enemy-control.h"
#include "Primitive.h"
#include "multiBgaManager.h"
#include "gv.h"
#include "main.h"
#include <assert.h>
#include "motionManager2.h"
#include "attackhit.h"
#include "pad.h"
#include "flyManager.h"
#include "ee_view.h"

int entesty;

/* The brain-mode table, one 28-byte record per mode: its name, its priority
   against the running mode, the brain function and four parameters
   (subEnemyBrainMain and BrainMode_Requset read them). */
typedef struct { /* field names derived */
    char *name;
    int pri;
    void (*brain)(GObj *);
    int aim;       /* 0x0C, copied to the actor's brainAim: 1 the girl, 2 the boy */
    int word10;    /* 0x10, read by nothing in the retail build */
    int stoppable; /* 0x14, nonzero: mail 0x20 stops the brain until mail 0x1F */
    int infoPos;   /* 0x18, copied to the actor's infoPos */
} EnemyBrainMode;  /* derived name */

void subEnemyBrain_ToBoy(GObj *volatile self);
void subEnemyBrain_ToGirl(GObj *volatile self);
void subEnemyBrain_ToGenerator(GObj *self);
void subEnemyBrain_Cling(GObj *volatile self);
void subEnemyBrain_Attack(GObj *volatile self);

EnemyBrainMode brainModeTable[] = {
    {"START", 0, subEnemyBrain_Idle, 0, 0, 1, 0},
    {"IDLE", 1, subEnemyBrain_Idle, 0, 0, 1, 0},
    {"AWAIT", 2, subEnemyBrain_Await, 2, 2, 1, 1},
    {"TO_BOY", 2, subEnemyBrain_ToBoy, 2, 2, 1, 1},
    {"TO_GIRL", 2, subEnemyBrain_ToGirl, 1, 3, 1, 2},
    {"TO_GENE", 2, subEnemyBrain_ToGenerator, 0, 1, 1, 4},
    {"FIND_GIRL", 2, subEnemyBrain_FindGirl, 0, 0, 1, 0},
    {"BODYGUARD", 2, subEnemyBrain_BodyGuard, 0, 4, 1, 5},
    {"CLING", 3, subEnemyBrain_Cling, 0, 0, 1, 0},
    {"ATTACK", 3, subEnemyBrain_Attack, 0, 0, 1, 0},
    {"SHOULDER", 3, subEnemyBrain_Shoulder, 0, 3, 1, 2},
    {"PICKUP", 3, subEnemyBrain_Pickup, 0, 1, 1, 4},
    {"BODYSLAM", 3, subEnemyBrain_Bodyslam, 0, 0, 1, 0},
    {"IRREGULAR", 4, subEnemyBrain_Irregular, 0, 0, 1, 0},
}; /* derived name */

/* The default target, read when a mode is set with no target:
   _BrainMode_SetDirect's else arm and the two nested brain-change children
   start from it. */
static const BrainModeTarget brainTargetNone = {0}; /* derived name */

#define BOSS_EFFECT_PARTS(self, i) (&GOBJ_ACT(self)->enemy->boss[i]) /* derived name */

/* motionOrientManager.h declares none of the motion tables */
extern MotionDef motionKind[];

/* this TU's uses of _GetMotionDirection do not fit the prototype in
   motionManager2.h */

/* The DEBUG build holds the enemy's stick poll while the debug flag word's
   hold bit is set, a frame at a time, the way boyact.c's subBoyControl repeats
   its stick loop with _ACTWait; retail builds it as 0. */
#ifdef DEBUG
#define ENEMY_DEBUG_HOLD (debug_font_flag & 0x200) /* derived name */
#else
#define ENEMY_DEBUG_HOLD 0 /* derived name */
#endif

/* The boss's throw position, which the lifting enemy turns to, and two look
   positions, the first equal to the throw position; only the throw position
   is addressed. */
sceVu0FVECTOR boss_throw_position = {-311.0f, -89.0f, -147.0f, 0.0f};

sceVu0FVECTOR boss_look_position1 = {-311.0f, -89.0f, -147.0f, 0.0f};

sceVu0FVECTOR boss_look_position2 = {-770.0f, -1445.0f, -749.0f, 0.0f};

/* enemy.c's; no header declares it */
extern float GetEnemyDefParaIndex(void *self);

/* The point the lifting enemy turns to: three vectors (the first two equal),
   of which only the first is addressed. */
static sceVu0FVECTOR bodyliftTarget[3] = {
    {-311.0f, -89.0f, -147.0f, 0.0f},
    {-311.0f, -89.0f, -147.0f, 0.0f},
    {-770.0f, -1445.0f, -749.0f, 0.0f},
}; /* derived name */

/* FLT_MAX word in .sdata, declared as an incomplete array */
extern void SetEnemyStonizedVisual(void *self);
extern void BossEnemyFunc(void *self);

/* the TU's flag-test shape, a 64-bit shift-and-mask of a 32-bit word, as a
   function-like macro */
#define EA_CHKBIT(f, n) (((int)((long long)(f) >> (n))) & 1) /* derived name */

/* GetFlyPosition's points: the four the enemy measures against, the four it
   flies to (paired by index, 200 below), and the one it escapes to. */
static sceVu0FVECTOR flyCheckPos_pal[4] = {
    {760.0f, 0.0f, 766.0f, 1.0f},
    {708.0f, 0.0f, -806.0f, 1.0f},
    {-1394.0f, 0.0f, -858.0f, 1.0f},
    {-1383.0f, 0.0f, 645.0f, 1.0f},
}; /* derived name */

static sceVu0FVECTOR flyCheckPos_ntscaug6jun26[4] = {
    {760.0f, -71.0f, 766.0f, 1.0f},
    {708.0f, -71.0f, -806.0f, 1.0f},
    {-1394.0f, -71.0f, -858.0f, 1.0f},
    {-1383.0f, -71.0f, 645.0f, 1.0f},
}; /* derived name */

#define flyCheckPos PAL_NTSCAUG6JUN26(flyCheckPos_pal, flyCheckPos_ntscaug6jun26)

static sceVu0FVECTOR flyDestPos_pal[4] = {
    {842.0f, -200.0f, 1278.0f, 1.0f},
    {734.0f, -200.0f, -1273.0f, 1.0f},
    {-1394.0f, -200.0f, -1291.0f, 1.0f},
    {-1383.0f, -200.0f, 1291.0f, 1.0f},
}; /* derived name */

static sceVu0FVECTOR flyDestPos_ntscaug6jun26[4] = {
    {842.0f, -271.0f, 1278.0f, 1.0f},
    {734.0f, -271.0f, -1273.0f, 1.0f},
    {-1394.0f, -271.0f, -1291.0f, 1.0f},
    {-1383.0f, -271.0f, 1291.0f, 1.0f},
}; /* derived name */

#define flyDestPos PAL_NTSCAUG6JUN26(flyDestPos_pal, flyDestPos_ntscaug6jun26)

static sceVu0FVECTOR flyEscapePos_pal = {1712.0f, -600.0f, 0.0f, 1.0f}; /* derived name */

static sceVu0FVECTOR flyEscapePos_ntscaug6jun26 = {1712.0f, -690.0f, 0.0f, 1.0f}; /* derived name */

#define flyEscapePos (*PAL_NTSCAUG6JUN26(&flyEscapePos_pal, &flyEscapePos_ntscaug6jun26))

/* The brain-mode target the ChangeBrain_ToAttack and ChangeBrain_ToKidnap
   children fill in from the default and hand to _BrainMode_SetDirect: one
   record shared by the nested functions of two parents, so file scope (the
   TU's whole .sbss). */
static BrainModeTarget brainTarget; /* derived name */

/* One start record per motion phase; the four of them are the actor's whole
   start parameter block. */
typedef struct { /* field names derived */
    int sizeClass;
    int paraStatus;
    int clingNode;
    int attackChance;
    int attackChance2;
    float maxLife;
    float bodyslamMail;
    unsigned int noGuard; /* the status word's bit 51, which turns away the guard mail */
} EnemyStartRec;          /* derived name */

/* The gobj's sub-object slot at +0x15C, an int handle the engine also reads
   as the sub record's address (see GOBJ_SUB in typedef.h), as a union of the
   two views. */
typedef union { /* field names derived */
    int handle;
    char *p;
} EnemySubSlot; /* derived name */

/* The actor's character kind at act+0x48, the index act.c's after_func_exec
   and BeforeFunc read into the status table's six-entry rows; actInitialize
   sets it to -1, actGirlStart to 1 and actEnemyStart to 2. */
typedef enum { ACT_KIND_NONE = -1, ACT_KIND_GIRL = 1, ACT_KIND_ENEMY = 2 } ActKind;

#define ENEMY_START_WORK(self) ((int)GOBJ_ACT(self)->enemy) /* derived name */

static inline int IsEnemyBrainToGenerator_jun26(GObj *self, GObj **out)
{
    Act *b = GOBJ_ACT(self);
    if (b->enemy->mode != 5)
        return 0;
    *out = ((ActWork *)b->work)->genTarget;
    if (*out == 0) {
        debug_assert("src/enemy_act.c", 600);
        __assert("src/enemy_act.c", 600, "*generator_gop!=NULL");
    }
    return 1;
}

inline int IsEnemyBrainToGenerator(GObj *self, GObj **out)
{
    if (ICO_JUN26) {
        return IsEnemyBrainToGenerator_jun26(self, out);
    }
    Act *b = GOBJ_ACT(self);
    if (b->enemy->mode != 5)
        return 0;
    *out = ((ActWork *)b->work)->genTarget;
    if (*out == 0) {
        if (ICO_JPNKORCNCHN) {
            debug_assert("src/enemy_act.c", LN(830, 830, 830, 830, 830, 830, 830, 830));
            __assert("src/enemy_act.c", LN(830, 830, 830, 830, 830, 830, 830, 830),
                     "*generator_gop!=NULL");
        } else if (ICO_NTSC) {
            debug_assert("src/enemy_act.c", LN(762, 762, 762, 762, 762, 762, 762, 762));
            __assert("src/enemy_act.c", LN(762, 762, 762, 762, 762, 762, 762, 762),
                     "*generator_gop!=NULL");
        } else if (ICO_AUG6JUN26) {
            debug_assert("src/enemy_act.c", LN(2161, 2158, 2158, 2161, 744, 744, 2158, 2158));
            __assert("src/enemy_act.c", LN(744, 744, 744, 744, 744, 744, 744, 744),
                     "*generator_gop!=NULL");
        } else {
            debug_assert("src/enemy_act.c", 0x341);
            __assert("src/enemy_act.c", 0x341, "*generator_gop!=NULL");
        }
    }
    return 1;
}

inline int IsEnemyBrainToBoy(GObj *self)
{
    Act *sub;
    EnemyBattleWork *sub2;
    if ((char *)girlGObj != 0) {
        Act *sub_d = GOBJ_ACT(girlGObj);
        if (sub_d->actMode != PAL_NTSCAUG6_JUN26(0x6F, 107, 106))
            return 0;
    }
    sub = GOBJ_ACT(self);
    sub2 = sub->enemy;
    return sub2->mode == 3;
}

static void setBattleStatus(GObj *self)
{
    switch (GOBJ_ACT(self)->enemy->battleType) {
    case 0:
        GOBJ_ACT(self)->enemy->flags.ll &= ~1LL;
        GOBJ_ACT(self)->enemy->flags.ll &= ~2LL;
        break;
    case 1:
        GOBJ_ACT(self)->enemy->flags.ll &= ~1LL;
        GOBJ_ACT(self)->enemy->flags.ll |= 2LL;
        break;
    case 2:
        GOBJ_ACT(self)->enemy->flags.ll |= 1LL;
        GOBJ_ACT(self)->enemy->flags.ll &= ~2LL;
        break;
    case 3:
        GOBJ_ACT(self)->enemy->flags.ll |= 1LL;
        GOBJ_ACT(self)->enemy->flags.ll |= 2LL;
        break;
    default:
        debug_assert("src/enemy_act.c", PAL_JPNKORCNCHN_NTSC_AUG6_JUN26(0x36B, 872, 804, 786, 642));
        __assert("src/enemy_act.c", PAL_JPNKORCNCHN_NTSC_AUG6_JUN26(0x36B, 872, 804, 786, 642),
                 "0");
    }
}

inline void boss_effect_callback(int id)
{
    GObj *g;
    int i;
    BossPart *p;
    for (g = isysGObjSearchFromObjKindID_begin(4); g != 0;
         g = isysGObjSearchFromObjKindID_next(g)) {
        if (GOBJ_ACT(g)->enemy->liftKind == 3) {
            for (i = 0; i < 5; i++) {
                p = &GOBJ_ACT(g)->enemy->boss[i];
                if (p->alive != 0 && p->effect == id) {
                    p->busy = 0;
                    return;
                }
            }
        }
    }
}

/* a static inline, inlined by both boss_effect_start and
   boss_effect_process */
static inline void bossEffectSetNodePos(GObj *self, float *dst, int idx) /* derived name */
{
    Sub15C *g = GOBJ_SUB(self);

    sceVu0CopyVector(dst, (float *)((char *)g->nodeMtx + idx * 0x40 + 0x30));
    dst[3] = 1.0f;
}

static void boss_effect_start(GObj *self, int id)
{
    int i;

    for (i = 0; i < 5; i++) {
        if (GOBJ_ACT(self)->enemy->boss[i].alive == 0) {
            float buf[4] = {0.0f, 0.0f, 0.0f, 1.0f};

            bossEffectSetNodePos(self, GOBJ_ACT(self)->enemy->boss[i].pos, id);
            GOBJ_ACT(self)->enemy->boss[i].effect = GatherEffect_Set(
                12, GOBJ_ACT(self)->enemy->boss[i].pos, buf, GOBJ_ACT(self)->enemy->boss[i].pos,
                1.0f, (void *)boss_effect_callback);
            GOBJ_ACT(self)->enemy->boss[i].id = id;
            GOBJ_ACT(self)->enemy->boss[i].timer = (60 - systemStatus[0] * 10) / systemStatus[1];
            GOBJ_ACT(self)->enemy->boss[i].busy = 1;
            GOBJ_ACT(self)->enemy->boss[i].alive = 1;
            return;
        }
    }
    ReviveEnemyParticle(self, id);
}

static void boss_effect_check_parts(GObj *self, int id)
{
    BossPart *p = GOBJ_ACT(self)->enemy->boss;
    int i;
    for (i = 0; i < 5; i++, p++) {
        if (p->alive != 0 && p->id == id) {
            return;
        }
    }
    boss_effect_start(self, id);
}

static void boss_effect_process(GObj *self)
{
    float tmp[4];
    int n;
    int i;

    n = GOBJ_SUB(self)->skelNodeNum;
    for (i = 0; i < n; i++) {
        if (isExistEnemyParticle(self, i) == 0) {
            boss_effect_check_parts(self, i);
        }
    }
    for (i = 0; i < 5; i++) {
        if (BOSS_EFFECT_PARTS(self, i)->alive == 0) {
            continue;
        }
        if (BOSS_EFFECT_PARTS(self, i)->busy != 0) {
            bossEffectSetNodePos(self, tmp, BOSS_EFFECT_PARTS(self, i)->id);
            GatherEffect_SetGoal(BOSS_EFFECT_PARTS(self, i)->effect, tmp);
        }
        if (BOSS_EFFECT_PARTS(self, i)->timer == 0) {
            ReviveEnemyParticle(self, BOSS_EFFECT_PARTS(self, i)->id);
        }
        if (BOSS_EFFECT_PARTS(self, i)->busy == 0 && BOSS_EFFECT_PARTS(self, i)->timer < 0) {
            BOSS_EFFECT_PARTS(self, i)->alive = 0;
        }
        BOSS_EFFECT_PARTS(self, i)->timer -= 1;
    }
}

static void _DoAwait(GObj *self)
{
    MotionDef *row;
    if (boyGObj != 0) {
        _ACTParaStatus_Set(self, PAL_NTSCAUG6JUN26(0x1C, 27));
        row = &motionKind[GOBJ_SUB(self)->ctrl.motion];
        if ((row->flags.word >> 3) & 1) {
            EnemyUtil_TurnToBoy(self, boyGObj, 5);
        }
    }
}

static void _DoAwaitGirl(GObj *self)
{
    MotionDef *row;
    if ((char *)girlGObj != 0) {
        _ACTParaStatus_Set(self, PAL_NTSCAUG6JUN26(0x1C, 27));
        row = &motionKind[GOBJ_SUB(self)->ctrl.motion];
        if ((row->flags.word >> 3) & 1) {
            EnemyUtil_TurnToBoy(self, girlGObj, 5);
        }
    }
}

static int _MustChase(GObj *self)
{
    float v1[4];
    float v2[4];
    float angle;
    float diff;
    int rv;
    if ((void *)boyGObj == 0) {
        goto zero;
    }
    v1[0] = test_CURRENTROOT(((void *)boyGObj))[0];
    v1[1] = test_CURRENTROOT(((void *)boyGObj))[1];
    v1[2] = test_CURRENTROOT(((void *)boyGObj))[2];
    v2[0] = test_CURRENTROOT(self)[0];
    v2[1] = test_CURRENTROOT(self)[1];
    v2[2] = test_CURRENTROOT(self)[2];
    angle = _DistxzSqGV(v1, v2);
    if (angle < 90000.0f) {
        diff = v1[1] - v2[1];
        if (diff < 0.0f) {
            if (200.0f < -diff) {
                return 1;
            }
            return 0;
        }
        rv = 0;
        if (!(200.0f < diff)) {
            return rv;
        }
    }
    rv = 1;
    goto end;
zero:
    rv = 0;
end:
    return rv;
}

/* A static inline between setBattleStatus and boss_effect_callback, expanded
   only in subEnemyControl. */
static inline void enemyPollHitNodes(GObj *self) /* derived name */
{
    int n = GOBJ_SUB(self)->skelNodeNum;
    int i;

    for (i = 0; i < n; i++) {
        GetEnemyHitNodeFlag(self);
    }
}

static void subEnemyControl_jun26(GObj *volatile self)
{
    Act *sub = GOBJ_ACT(self);
    float pos[4];
    float dir[4];
    int runCnt = 0;
    int walkCnt = 0;
    int stopCnt = 0;

    iosPadConnect(&sub->pad, 0, 1, &sub->padConf);
    while (1) {
        enemyPollHitNodes(self);
        /* the stick poll loop, subBoyControl's shape, repeating only under the
           DEBUG hold (retail breaks after one pass) */
        for (;;) {
            if (((int)((sub->flags18.ll >> 42))) & 1) {
                if (self == CurrentTargetGObj) {
                    iosPadConnect(&sub->pad, 0, 0, &sub->padConf);
                    iosPadRead(&sub->pad);
                    iosPadGetStick(&sub->pad, &sub->stick, 0, 2, 2, 0);
                    _GetMotionDirection(dir, self);
                    sub->stick.angle = CorrectStickInfo(dir, &sub->stick);
                    if (0.001f < sub->stick.mag) {
                        ConvertStickToAbsCoord(pos, &sub->stick);
                        sub->dir[0] = pos[0];
                        sub->dir[1] = pos[1];
                        sub->dir[2] = pos[2];
                    }
                } else if (self == CurrentTargetGObjSub) {
                    iosPadConnect(&sub->pad, 0, 1, &sub->padConf);
                } else {
                    iosPadConnect(&sub->pad, 0, 1, &sub->padConf);
                }
            }
            if (!ENEMY_DEBUG_HOLD) {
                break;
            }
            _ACTWait(1);
        }
        /* the whole counter update */
        stopCnt++;
        if (0.1f < sub->stick.mag) {
            stopCnt = 0;
        }
        if (0.1f < sub->stick.mag && (sub->stick.mag < 0.99f || (sub->pad.now & 0x20))) {
            walkCnt++;
        } else {
            walkCnt = 0;
        }
        /* moving and not walking, with the walking predicate repeated whole
           inside the negation, as commonact.c's _ACTCommonMailTest writes
           it */
        if (0.1f < sub->stick.mag &&
            !(0.1f < sub->stick.mag && (sub->stick.mag < 0.99f || (sub->pad.now & 0x20)))) {
            runCnt++;
        } else {
            runCnt = 0;
        }
        pos[0] = sub->dir[0];
        pos[1] = sub->dir[1];
        pos[2] = sub->dir[2];
        _ACTCommonMailTest(self, stopCnt, walkCnt, runCnt);
        switch (sub->actMode) {
        case 1:
            ACTSendMailCorrect((void *)self, 177);
            break;
        case 2:
            if (0.1f < sub->stick.mag && (sub->stick.mag < 0.99f || (sub->pad.now & 0x20)) &&
                !(walkCnt < 4)) {
                if (CheckFloorAttribute(self, 0x200)) {
                    ACTSendMailCorrect((void *)self, 164);
                } else {
                    ACTSendMailCorrect((void *)self, 163);
                }
            }
            break;
        case 3:
            ACTSendMailCorrect((void *)self, 168);
            break;
        /* a fifth case label, its value unknown: every index from 4 to 37 of
           the jump table goes to the break */
        case 4:
            break;
        case 38:
            if (100 < sub->stick.y - 128) {
                ACTSendMailCorrect((void *)self, 296);
            } else if (sub->stick.y - 128 < -100) {
                ACTSendMailCorrect((void *)self, 295);
            } else {
                ACTSendMailCorrect((void *)self, 301);
            }
            break;
        }
        _ACTWait(1);
    }
}

void subEnemyControl(GObj *volatile self)
{
    if (ICO_JUN26) {
        subEnemyControl_jun26(self);
        return;
    }
    Act *sub = GOBJ_ACT(self);
    float pos[4];
    float dir[4];
    int runCnt = 0;
    int walkCnt = 0;
    int stopCnt = 0;

    iosPadConnect(&sub->pad, 0, 1, &sub->padConf);
    while (1) {
        enemyPollHitNodes(self);
        /* the stick poll loop, subBoyControl's shape, repeating only under the
           DEBUG hold (retail breaks after one pass) */
        for (;;) {
            if (((int)(PAL_NTSCAUG6JUN26(sub->flags18.ll >> 48, sub->flags18.ll >> 43))) & 1) {
                if (self == CurrentTargetGObj) {
                    iosPadConnect(&sub->pad, 0, 0, &sub->padConf);
                    iosPadRead(&sub->pad);
                    iosPadGetStick(&sub->pad, &sub->stick, 0, 2, 2, 0);
                    _GetMotionDirection(dir, self);
                    sub->stick.angle = CorrectStickInfo(dir, &sub->stick);
                    if (0.001f < sub->stick.mag) {
                        ConvertStickToAbsCoord(pos, &sub->stick);
                        sub->dir[0] = pos[0];
                        sub->dir[1] = pos[1];
                        sub->dir[2] = pos[2];
                    }
                } else if (self == CurrentTargetGObjSub) {
                    iosPadConnect(&sub->pad, 0, 1, &sub->padConf);
                } else {
                    iosPadConnect(&sub->pad, 0, 1, &sub->padConf);
                }
            }
            if (!ENEMY_DEBUG_HOLD) {
                break;
            }
            _ACTWait(1);
        }
        /* the whole counter update */
        stopCnt++;
        if (0.1f < sub->stick.mag) {
            stopCnt = 0;
        }
        if (0.1f < sub->stick.mag && (sub->stick.mag < 0.99f || (sub->pad.now & 0x20))) {
            walkCnt++;
        } else {
            walkCnt = 0;
        }
        /* moving and not walking, with the walking predicate repeated whole
           inside the negation, as commonact.c's _ACTCommonMailTest writes
           it */
        if (0.1f < sub->stick.mag &&
            !(0.1f < sub->stick.mag && (sub->stick.mag < 0.99f || (sub->pad.now & 0x20)))) {
            runCnt++;
        } else {
            runCnt = 0;
        }
        pos[0] = sub->dir[0];
        pos[1] = sub->dir[1];
        pos[2] = sub->dir[2];
        _ACTCommonMailTest(self, stopCnt, walkCnt, runCnt);
        switch (sub->actMode) {
        case 1:
            ACTSendMailCorrect((void *)self, PAL_NTSC_AUG6JUN26(0xC7, 183, 180));
            break;
        case 2:
            if (0.1f < sub->stick.mag && (sub->stick.mag < 0.99f || (sub->pad.now & 0x20)) &&
                !(walkCnt < 4)) {
                if (CheckFloorAttribute(self, 0x200)) {
                    ACTSendMailCorrect((void *)self, PAL_NTSC_AUG6JUN26(0xB6, 169, 167));
                } else {
                    ACTSendMailCorrect((void *)self, PAL_NTSC_AUG6JUN26(0xB5, 168, 166));
                }
            }
            break;
        case 3:
            ACTSendMailCorrect((void *)self, PAL_NTSC_AUG6JUN26(0xBA, 173, 171));
            break;
        /* a fifth case label, its value unknown: every index from 4 to 37 of
           the jump table goes to the break */
        case 4:
            break;
        case 38:
            if (100 < sub->stick.y - 128) {
                ACTSendMailCorrect((void *)self, PAL_NTSC_AUG6JUN26(0x14B, 309, 305));
            } else if (sub->stick.y - 128 < -100) {
                ACTSendMailCorrect((void *)self, PAL_NTSC_AUG6JUN26(0x14A, 308, 304));
            } else {
                ACTSendMailCorrect((void *)self, PAL_NTSC_AUG6JUN26(0x150, 314, 310));
            }
            break;
        }
        _ACTWait(1);
    }
}

/* A static inline, a helper defined above EnemyUtil_TurnToBoy,
   _ApproachTarget_Boss and subEnemyCollision and inlined at each call. */
static inline unsigned char enemyCheckTurnAngle(GObj *self) /* derived name */
{
    float mot[4];
    float cur[4];
    Act *s = GOBJ_ACT(self);
    int limit = (s->actMode == 3) ? 0x5A : 0x69;
    int ang;
    int aang;

    cur[0] = s->dir[0];
    cur[1] = s->dir[1];
    cur[2] = s->dir[2];
    GetRootMotionOrient(mot, self);
    ang = _RotyGV(mot, cur);
    aang = ang < 0 ? -ang : ang;
    if (limit < aang) {
        s->env.turnDir.f[0] = cur[0];
        s->env.turnDir.f[1] = cur[1];
        s->env.turnDir.f[2] = cur[2];
        if (ang > 0) {
            ACTSendMailCorrect(self, PAL_NTSC_AUG6_JUN26(0xE8, 216, 213, 208));
        } else {
            ACTSendMailCorrect(self, PAL_NTSC_AUG6_JUN26(0xE7, 215, 212, 207));
        }
        return 1;
    } else if (aang < 0xF) {
        ACTSendMailCorrect(self, PAL_NTSC_AUG6_JUN26(0xF1, 225, 222, 217));
    }
    return 0;
}

/* a static inline helper, inlined here and in subEnemyBrain_Irregular */
static inline unsigned char isEnemyCarriedByGirl(GObj *self) /* derived name */
{
    Act *gsub;
    if (GOBJ_ACT(self)->carried == 0 || (char *)girlGObj == 0) {
        return 0;
    }
    gsub = GOBJ_ACT(girlGObj);
    if ((char *)gsub == 0 || gsub->actMode != PAL_NTSCAUG6_JUN26(0x6F, 107, 106)) {
        return 0;
    }
    if (gsub->carrier == self) {
        return 1;
    }
    return 0;
}

static void subEnemyCollision_ntsc(GObj *volatile self)
{
    Act *sub = GOBJ_ACT(self);

    while (sub->motReq == 0) {
        _ACTWait(1);
    }
    while (1) {
        float *dir = (float *)sub->dir;
        if (actEnemyFlagCheckActive(self) != 0) {
            sub->flags18.ll = (long long)sub->flags18.ll | (1LL << 32);
        } else {
            sub->flags18.ll = (long long)sub->flags18.ll & ~(1LL << 32);
        }
        if ((((int)((long long)sub->flags18.ll >> 32)) & 1) == 0 && sub->actMode != 22) {
            sub->flags18.ll = (long long)sub->flags18.ll & ~(1LL << 33);
        } else {
            sub->flags18.ll = (long long)sub->flags18.ll | (1LL << 33);
        }
        if (GOBJ_ACT(self)->enemy->paraStatus != 0) {
            _ACTParaStatus_Set(self, GOBJ_ACT(self)->enemy->paraStatus);
        }
        if (GOBJ_ACT(self)->enemy->liftKind == 3) {
            GOBJ_ACT(self)->enemy->slowTimer -= 1;
            if (0 < GOBJ_ACT(self)->enemy->slowTimer) {
                float rate = (60 - GOBJ_ACT(self)->enemy->slowTimer) / 60.0f;
                float speed = (rate < 0.1f) ? 0.1f : ((1.0f < rate) ? 1.0f : rate);
                ACTGame_SetMotionPlaySpeedRatio_Reserve(self, speed, 8);
            }
        }
        ACTGame_CommonLoop((void *)self);
        CommonAttackCenter(self);
        if (GOBJ_ACT(self)->enemy->liftKind == 3) {
            boss_effect_process(self);
        }
        if (sub->actMode == 5 && 400.0f < GOBJ_SUB(self)->ctrl.groundHeight) {
            FlyMail((void *)self);
        }
        if (sub->stick.mag != 0.0f) {
            enemyCheckTurnAngle(self);
        }
        if (0.1f < sub->stick.mag && sub->actMode != 111) {
            SetMotionDirectionSmooze(self, dir,
                                     (float)motionKind[GOBJ_SUB(self)->ctrl.motion].dirFrames);
        }
        if (actEnemyFlagCheckDead(self) == 0) {
            ACTGame_SaveActorInformation(self);
        }
        if (sub->actMode != 108) {
            /* the actor-entry parameter, reloaded for the DEBUG build's state
               report */
            GObj *obj = self;
#ifdef DEBUG
            scePrintf("enemy %08x state %x\n", obj, sub->actMode);
#endif
        }
        if (sub->actMode != 22) {
            if (0x16 < (unsigned int)sub->actMode) {
                if (sub->actMode == 28) {
                    if (0.1f < sub->stick.mag &&
                        (sub->stick.angle < -134 || 134 < sub->stick.angle)) {
                        ACTSendMailCorrect((void *)self, 210);
                    } else if (0.1f < sub->stick.mag &&
                               (-45 <= sub->stick.angle && sub->stick.angle <= 45)) {
                        if ((pad[0].now & 4) == 0) {
                            ACTSendMailCorrect((void *)self, 183);
                        }
                    }
                    ACTSendMailCorrect((void *)self, 314);
                }
            }
        }
        DispMultiBgaManagerWithKind(435, GOBJ_WORK(self)->bga, 1);
        ACTParaStatus_Exec((void *)self);
        if (isEnemyActive(self) == 0 && isEnemyCarriedByGirl(self)) {
            afterCommonCarry(self);
        }
        _ACTWait(1);
    }
}

static void subEnemyCollision_jun26(GObj *volatile self)
{
    Act *sub = GOBJ_ACT(self);

    while (sub->motReq == 0) {
        _ACTWait(1);
    }
    while (1) {
        float *dir = sub->dir;
        if (actEnemyFlagCheckActive(self) != 0) {
            sub->flags18.ll = (long long)sub->flags18.ll | (1LL << 32);
        } else {
            sub->flags18.ll = (long long)sub->flags18.ll & ~(1LL << 32);
        }
        if (GOBJ_ACT(self)->enemy->paraStatus != 0) {
            _ACTParaStatus_Set(self, GOBJ_ACT(self)->enemy->paraStatus);
        }
        if (GOBJ_ACT(self)->enemy->liftKind == 3) {
            GOBJ_ACT(self)->enemy->slowTimer -= 1;
            if (0 < GOBJ_ACT(self)->enemy->slowTimer) {
                float rate = (60 - GOBJ_ACT(self)->enemy->slowTimer) / 60.0f;
                float speed = (rate < 0.1f) ? 0.1f : ((1.0f < rate) ? 1.0f : rate);
                ACTGame_SetMotionPlaySpeedRatio_Reserve(self, speed, 8);
            }
        }
        ACTGame_CommonLoop((void *)self);
        CommonAttackCenter(self);
        if (GOBJ_ACT(self)->enemy->liftKind == 3) {
            boss_effect_process(self);
        }
        if (sub->actMode == 5 && 300.0f < GOBJ_SUB(self)->ctrl.groundHeight) {
            FlyMail((void *)self);
        }
        if (sub->stick.mag != 0.0f) {
            enemyCheckTurnAngle(self);
        }
        if (0.1f < sub->stick.mag && sub->actMode != 110) {
            SetMotionDirectionSmooze(self, dir,
                                     (float)motionKind[GOBJ_SUB(self)->ctrl.motion].dirFrames);
        }
        if (actEnemyFlagCheckDead(self) == 0) {
            ACTGame_SaveActorInformation(self);
        }
        if (sub->actMode != 107) {
            /* the actor-entry parameter, reloaded for the DEBUG build's state
               report */
            GObj *obj = self;
#ifdef DEBUG
            scePrintf("enemy %08x state %x\n", obj, sub->actMode);
#endif
        }
        if (sub->actMode != 22) {
            if (0x16 < (unsigned int)sub->actMode) {
                if (sub->actMode == 28) {
                    if (0.1f < sub->stick.mag &&
                        (sub->stick.angle < -134 || 134 < sub->stick.angle)) {
                        ACTSendMailCorrect((void *)self, 202);
                    } else if (0.1f < sub->stick.mag &&
                               (-45 <= sub->stick.angle && sub->stick.angle <= 45)) {
                        if ((pad[0].now & 4) == 0) {
                            ACTSendMailCorrect((void *)self, 177);
                        }
                    }
                    ACTSendMailCorrect((void *)self, 301);
                }
            }
        }
        DispMultiBgaManagerWithKind(398, GOBJ_WORK(self)->bga, 1);
        ACTParaStatus_Exec((void *)self);
        if (isEnemyActive(self) == 0 && isEnemyCarriedByGirl(self)) {
            afterCommonCarry(self);
        }
        _ACTWait(1);
    }
}

static void subEnemyCollision_aug6(GObj *volatile self)
{
    Act *sub = GOBJ_ACT(self);

    while (sub->motReq == 0) {
        _ACTWait(1);
    }
    while (1) {
        float *dir = (float *)sub->dir;
        if (actEnemyFlagCheckActive(self) != 0) {
            sub->flags18.ll = (long long)sub->flags18.ll | (1LL << 32);
        } else {
            sub->flags18.ll = (long long)sub->flags18.ll & ~(1LL << 32);
        }
        if ((((int)((long long)sub->flags18.ll >> 32)) & 1) == 0 && sub->actMode != 22) {
            sub->flags18.ll = (long long)sub->flags18.ll & ~(1LL << 33);
        } else {
            sub->flags18.ll = (long long)sub->flags18.ll | (1LL << 33);
        }
        if (GOBJ_ACT(self)->enemy->paraStatus != 0) {
            _ACTParaStatus_Set(self, GOBJ_ACT(self)->enemy->paraStatus);
        }
        if (GOBJ_ACT(self)->enemy->liftKind == 3) {
            GOBJ_ACT(self)->enemy->slowTimer -= 1;
            if (0 < GOBJ_ACT(self)->enemy->slowTimer) {
                float rate = (60 - GOBJ_ACT(self)->enemy->slowTimer) / 60.0f;
                float speed = (rate < 0.1f) ? 0.1f : ((1.0f < rate) ? 1.0f : rate);
                ACTGame_SetMotionPlaySpeedRatio_Reserve(self, speed, 8);
            }
        }
        ACTGame_CommonLoop((void *)self);
        CommonAttackCenter(self);
        if (GOBJ_ACT(self)->enemy->liftKind == 3) {
            boss_effect_process(self);
        }
        if (sub->actMode == 5 && 300.0f < GOBJ_SUB(self)->ctrl.groundHeight) {
            FlyMail((void *)self);
        }
        if (sub->stick.mag != 0.0f) {
            enemyCheckTurnAngle(self);
        }
        if (0.1f < sub->stick.mag && sub->actMode != 111) {
            SetMotionDirectionSmooze(self, dir,
                                     (float)motionKind[GOBJ_SUB(self)->ctrl.motion].dirFrames);
        }
        if (actEnemyFlagCheckDead(self) == 0) {
            ACTGame_SaveActorInformation(self);
        }
        if (sub->actMode != 108) {
            /* the actor-entry parameter, reloaded for the DEBUG build's state
               report */
            GObj *obj = self;
#ifdef DEBUG
            scePrintf("enemy %08x state %x\n", obj, sub->actMode);
#endif
        }
        if (sub->actMode != 22) {
            if (0x16 < (unsigned int)sub->actMode) {
                if (sub->actMode == 28) {
                    if (0.1f < sub->stick.mag &&
                        (sub->stick.angle < -134 || 134 < sub->stick.angle)) {
                        ACTSendMailCorrect((void *)self, 207);
                    } else if (0.1f < sub->stick.mag &&
                               (-45 <= sub->stick.angle && sub->stick.angle <= 45)) {
                        if ((pad[0].now & 4) == 0) {
                            ACTSendMailCorrect((void *)self, 180);
                        }
                    }
                    ACTSendMailCorrect((void *)self, 310);
                }
            }
        }
        DispMultiBgaManagerWithKind(434, GOBJ_WORK(self)->bga, 1);
        ACTParaStatus_Exec((void *)self);
        if (isEnemyActive(self) == 0 && isEnemyCarriedByGirl(self)) {
            afterCommonCarry(self);
        }
        _ACTWait(1);
    }
}

void subEnemyCollision(GObj *volatile self)
{
    if (ICO_JUN26) {
        subEnemyCollision_jun26(self);
        return;
    }
    if (ICO_NTSC) {
        subEnemyCollision_ntsc(self);
        return;
    }
    if (ICO_AUG6) {
        subEnemyCollision_aug6(self);
        return;
    }
    Act *sub = GOBJ_ACT(self);
    int idx;

    while (sub->motReq == 0) {
        _ACTWait(1);
    }
    while (1) {
        float *dir = (float *)sub->dir;
        if (actEnemyFlagCheckActive(self) != 0) {
            sub->flags18.ll = (long long)sub->flags18.ll | (1LL << 32);
        } else {
            sub->flags18.ll = (long long)sub->flags18.ll & ~(1LL << 32);
        }
        if ((((int)((long long)sub->flags18.ll >> 32)) & 1) == 0 && sub->actMode != 0x16) {
            sub->flags18.ll = (long long)sub->flags18.ll & ~(1LL << 33);
        } else {
            sub->flags18.ll = (long long)sub->flags18.ll | (1LL << 33);
        }
        if (GOBJ_ACT(self)->enemy->paraStatus != 0) {
            _ACTParaStatus_Set(self, GOBJ_ACT(self)->enemy->paraStatus);
        }
        if (GOBJ_ACT(self)->enemy->liftKind == 3) {
            GOBJ_ACT(self)->enemy->slowTimer -= 1;
            if (0 < GOBJ_ACT(self)->enemy->slowTimer) {
                float rate = (60 - GOBJ_ACT(self)->enemy->slowTimer) / 60.0f;
                float speed = (rate < 0.1f) ? 0.1f : ((1.0f < rate) ? 1.0f : rate);
                ACTGame_SetMotionPlaySpeedRatio_Reserve(self, speed, 8);
            }
        }
        ACTGame_CommonLoop((void *)self);
        CommonAttackCenter(self);
        if (GOBJ_ACT(self)->enemy->liftKind == 3) {
            boss_effect_process(self);
        }
        if (sub->actMode == 5 && 400.0f < GOBJ_SUB(self)->ctrl.groundHeight) {
            FlyMail((void *)self);
        }
        if (sub->stick.mag != 0.0f) {
            enemyCheckTurnAngle(self);
        }
        if ((stage_no == 19 || stage_no == 28) && sub->actMode == 6) {
        } else if (0.1f < sub->stick.mag && sub->actMode != 0x73) {
            SetMotionDirectionSmooze(
                self, dir,
                (float)((self == girlGObj && girlControlMode != 0)
                            ? motionKind[GOBJ_SUB(self)->ctrl.motion].girlDirFrames
                            : motionKind[GOBJ_SUB(self)->ctrl.motion].dirFrames));
        }
        if (actEnemyFlagCheckDead(self) == 0) {
            ACTGame_SaveActorInformation(self);
        }
        if (sub->actMode != 0x70) {
            /* the actor-entry parameter, reloaded for the DEBUG build's state
               report */
            GObj *obj = self;
#ifdef DEBUG
            scePrintf("enemy %08x state %x\n", obj, sub->actMode);
#endif
        }
        if (sub->actMode != 0x16) {
            if (0x16 < (unsigned int)sub->actMode) {
                if (sub->actMode == 0x1C) {
                    if (0.1f < sub->stick.mag &&
                        (sub->stick.angle < -134 || 134 < sub->stick.angle)) {
                        ACTSendMailCorrect((void *)self, 0xE2);
                    } else if (0.1f < sub->stick.mag &&
                               (-45 <= sub->stick.angle && sub->stick.angle <= 45)) {
                        if ((pad[0].now & 4) == 0) {
                            ACTSendMailCorrect((void *)self, 0xC7);
                        }
                    }
                    ACTSendMailCorrect((void *)self, 0x150);
                }
            }
        }
        DispMultiBgaManagerWithKind(PAL_JPNKORCNCHN(0x1FA, 502), GOBJ_WORK(self)->bga, 1);
        idx = (int)GetEnemyDefParaIndex((void *)self);
        if ((unsigned int)(idx - 1) < 4) {
            _ACTParaStatus_Set(self, idx + 0x1C);
        }
        ACTParaStatus_Exec((void *)self);
        if (isEnemyActive(self) == 0 && isEnemyCarriedByGirl(self)) {
            afterCommonCarry(self);
        }
        _ACTWait(1);
    }
}

inline void actEnemyStand(GObj *volatile self)
{
    Act *sub = GOBJ_ACT(self);
    debug_StdPrintfDummy("enter actEnemyStand\n");
    sub->actMode = 1;
    _ACTWait(0);
}

inline void motEnemyStand(GObj *volatile self)
{
    Act *sub = GOBJ_ACT(self);
    debug_StdPrintfDummy("enter motEnemyStand\n");
    sub->motReq = SetMotionRequest(self, 1, sub->env.motOriReq);
    while (1) {
        _ACTWait(1);
    }
}

inline void actEnemyWalk(GObj *volatile self)
{
    Act *sub = GOBJ_ACT(self);
    debug_StdPrintfDummy("enter actEnemyWalk\n");
    sub->actMode = 2;
    _ACTWait(0);
}

inline void motEnemyWalk(GObj *volatile self)
{
    Act *sub = GOBJ_ACT(self);
    char *mot;
    debug_StdPrintfDummy("enter motEnemyWalk\n");
    mot = SetMotionRequest(self, PAL_NTSCAUG6JUN26(8, 7), sub->env.motOriReq);
    sub->motReq = mot;
    ICO_RAW(int, mot, 0x114, *(int *)&((struct MotCtrl *)mot)->cliffDist) = 0;
    _ACTWait(0);
}

inline void actEnemyRun(GObj *volatile self)
{
    Act *sub = GOBJ_ACT(self);
    debug_StdPrintfDummy("enter actEnemyRun\n");
    sub->actMode = 3;
    _ACTWait(0);
}

inline void motEnemyRun(GObj *volatile self)
{
    Act *sub = GOBJ_ACT(self);
    char *mot;
    debug_StdPrintfDummy("enter motEnemyRun\n");
    mot = SetMotionRequest(self, PAL_NTSCAUG6JUN26(0xD, 12), sub->env.motOriReq);
    sub->motReq = mot;
    ICO_RAW(int, mot, 0x114, *(int *)&((struct MotCtrl *)mot)->cliffDist) = 0;
    _ACTWait(0);
}

inline void actEnemyJump(GObj *volatile self)
{
    Act *sub = GOBJ_ACT(self);
    debug_StdPrintfDummy("enter actEnemyJump\n");
    sub->actMode = 4;
    _ACTWait(0);
}

void actEnemyAttack(GObj *volatile self)
{
    Act *sub = GOBJ_ACT(self);
    int hit = 0;
    float buf[4];
    float v[4];

    _ACTWait(2);
    ACTSearchEnemy((void *)self, &sub->attackTurn, buf);
    _OrientXZGV(v, test_CURRENTROOT(((void *)boyGObj)), test_CURRENTROOT(self));
    sub->dir[0] = v[0];
    sub->dir[1] = v[1];
    sub->dir[2] = v[2];
    SetMotionDirection((void *)self, v);
    while (1) {
        if (GetMotionFrameFlag2((void *)self) != 0 && sub->attackTurn != 0) {
            SetMotionDirectionWithLimit((void *)self, buf, 10.0f, 90.0f);
        }
        if (sub->pad.trg & 0x80) {
            hit = 1;
        }
        if (hit != 0) {
            ACTSendMailCorrect((void *)self, PAL_NTSC_AUG6_JUN26(0xCD, 189, 186, 183));
        }
        ACTSendMailCorrect((void *)self, PAL_NTSC_AUG6_JUN26(0xC7, 183, 180, 177));
        EnemyAttackCenter(self);
        _ACTWait(1);
    }
}

inline void actEnemyHang(GObj *volatile self)
{
    Act *sub = GOBJ_ACT(self);
    debug_StdPrintfDummy("enter actEnemyHang\n");
    sub->actMode = 0x1C;
    _ACTWait(0);
}

inline void funcEnemyAiGetGirl(GObj *self)
{
    Act *sub = GOBJ_ACT(self);
    if (sub->wayMode == 0) {
        sub->wayMode = 1;
    }
}

inline void actEnemyHyde(GObj *self)
{
    sceVu0FVECTOR hide = {0.0f, 0.0f, -1000000.0f};
    if (ICO_JUN26) {
        SetDirectRootPosition(self, hide);
    } else {
        SetDirectRootPositionNoFitting(self, hide);
    }
    ResetEnemyPositionInfo(self);
    actEnemyFlagOnFree(self);
}

inline int isEnemyHyde(GObj *self)
{
    GenGeo *g = &objLayout[self->labelId];
    return ((g->flags >> 21) & 1) ^ 1;
}

inline void actEnemyFlagOnFree(GObj *self)
{
    GenGeo *g = &objLayout[self->labelId];
    g->flags &= ~0x200000;
}

inline void actEnemyFlagOnDead(GObj *self)
{
    GenGeo *g = &objLayout[self->labelId];
    g->flags |= 0x40000;
}

inline int actEnemyFlagCheckDead(GObj *self)
{
    GenGeo *g = &objLayout[self->labelId];
    return (g->flags >> 18) & 1;
}

static inline int isEnemyActive_jun26(GObj *self)
{
    if (self == 0 || self->kind != 4) {
        debug_assert("src/enemy_act.c", 1835);
        __assert("src/enemy_act.c", 1835, "ASSERTMSG__GOP_IS_NOT_ENEMY(gop)");
    }
    return actEnemyFlagCheckActive(self);
}

inline int isEnemyActive(GObj *self)
{
    if (ICO_JUN26) {
        return isEnemyActive_jun26(self);
    }
    if (self == 0 || self->kind != 4) {
        if (ICO_JPNKORCNCHN) {
            debug_assert("src/enemy_act.c", LN(2084, 2084, 2084, 2084, 2084, 2084, 2084, 2084));
            __assert("src/enemy_act.c", LN(2084, 2084, 2084, 2084, 2084, 2084, 2084, 2084),
                     "ASSERTMSG__GOP_IS_NOT_ENEMY(gop)");
        } else if (ICO_NTSC) {
            debug_assert("src/enemy_act.c", LN(2002, 2002, 2002, 2002, 2002, 2002, 2002, 2002));
            __assert("src/enemy_act.c", LN(2002, 2002, 2002, 2002, 2002, 2002, 2002, 2002),
                     "ASSERTMSG__GOP_IS_NOT_ENEMY(gop)");
        } else if (ICO_AUG6JUN26) {
            debug_assert("src/enemy_act.c", LN(2161, 2158, 2158, 2161, 1984, 1984, 2158, 2158));
            __assert("src/enemy_act.c", LN(1984, 1984, 1984, 1984, 1984, 1984, 1984, 1984),
                     "ASSERTMSG__GOP_IS_NOT_ENEMY(gop)");
        } else {
            debug_assert("src/enemy_act.c", 0x827);
            __assert("src/enemy_act.c", 0x827, "ASSERTMSG__GOP_IS_NOT_ENEMY(gop)");
        }
    }
    return actEnemyFlagCheckActive(self);
}

inline int actEnemyFlagCheckActive(GObj *self)
{
    GenGeo *g = &objLayout[self->labelId];
    unsigned int field = g->flags;
    unsigned int v0 = (field >> 18) & 1;
    if (v0 != 0)
        goto zero;
    v0 = (field >> 21) & 1;
    v0 = v0 ^ 1;
    if (v0 == 0)
        goto one;
zero:
    return 0;
one:
    return 1;
}

inline int actEnemy_isSmallEnemy(GObj *self)
{
    return GOBJ_ACT(self)->enemy->sizeClass == 0;
}

inline int actEnemy_isLargeEnemy(GObj *self)
{
    return GOBJ_ACT(self)->enemy->sizeClass == 2;
}

inline int actEnemy_isNormalEnemy(GObj *self)
{
    return GOBJ_ACT(self)->enemy->sizeClass == 1;
}

inline ICO_WORD_PTR(GObj *) actEnemy_GetClingTarget(GObj *self)
{
    Act *b = GOBJ_ACT(self);
    EnemyBattleWork *e = b->enemy;
    if (e->sizeClass == 0 && b->actMode == PAL_NTSCAUG6JUN26(0x10, 16)) {
        return (GObj *)e->clingTarget;
    }
    return 0;
}

/* PC port: port/game/variants.h: Shadow toughness (0 Original, 1 American,
   2 not tougher later, 3 third journey) */
extern int ico_variant_shade_toughness(void);
/* PC port: port/game/variants.h: 0 with Peaceful shadows on (a Shadow is
   started without its brain thread; Yorda's own, girl_act.c, is not asked) */
extern int ico_variant_shadow_brain(void);

/* A static inline shared by actEnemyRestart and actEnemyStart.  `max` is a
   local holding 43. */
static inline float getEnemyRestartLife(GObj *self) /* derived name */
{
    int max = 43;
    int idx = gFlagGameClear + 38;

    /* PC port: Shadow toughness American or Not tougher later: the factor of
       the first playthrough on every playthrough (the USA disc's has none) */
    if (ico_variant_shade_toughness() != 0) {
        idx = 38;
    }
    /* Third journey: the table's own entry for a third playthrough (x2 on
       the PAL-family discs), which the clear count (at most 1) never reaches */
    if (ico_variant_shade_toughness() == 3) {
        idx = 40;
    }
    idx = (idx < 38) ? 38 : ((idx <= max) ? idx : max);
    return GetEnemyDefLife(self) * _ACTGame_GetParamF(idx);
}

static void actEnemyRestart_ntsc(GObj *self, float *pos, float *dir, int kind, GObj *mother)
{
    float v[4];
    Act *sub;
    int mail;
    int idx;
    float life;

    sub = GOBJ_ACT(self);
    mail = 50;
    v[0] = pos[0];
    v[2] = pos[2];
    v[1] = pos[1] - 100.0f;
    SetDirectRootPositionNoFitting(self, (char *)v);
    gamesysObjInfoPosSetStage(self, sub->infoPos, 0, stage_no);
    switch (kind) {
    case 0:
        pos[1] = pos[1] + GOBJ_ACT(self)->enemy->bodySize * 100.0f;
        break;
    case 1:
        mail = 51;
        break;
    case 2:
        mail = 52;
        break;
    }
    if (((int)((long long)sub->flags20.ll >> 16)) & 1) {
        sub->flags20.ll = (long long)sub->flags20.ll & ~0x10000;
    } else {
        RandomizeEnemy(self);
    }
    idx = 0;
    switch (GetEnemyBattleType(self)) {
    case 0:
        break;
    case 1:
        idx = 1;
        break;
    case 2:
        idx = 2;
        break;
    case 3:
        idx = 3;
        break;
    default:
        debug_assert("src/enemy_act.c", 2066);
        __assert("src/enemy_act.c", 2066, "0");
    }
    GOBJ_ACT(self)->enemy->battleType = idx;
    setBattleStatus(self);
    life = GetEnemyDefLife(self);
    sub->maxLife = life;
    sub->life = life;
    sub->wayMode = 0;
    if (mother != 0) {
        sub->mother = mother;
    } else {
        sub->mother = 0;
    }
    sub->mail = (ActMail *)&actIntrList[72];
    ACTSendMailCorrect(self, mail);
    InitMotionGeoInfo(&GOBJ_SUB(self)->root, pos[0], pos[1], pos[2], 0.0f, 0.0f, 0.0f);
    ResetEnemyPositionInfo(self);
    SetEnemyDissolve(self, 0.0f);
    sub->restartPosX = pos[0];
    sub->restartPosY = pos[1];
    sub->restartPosZ = pos[2];
    SetMotionDirection(self, dir);
    eBrainSendMes(self, 4);
}

static void actEnemyRestart_jun26(GObj *self, float *pos, float *dir, int kind, GObj *mother)
{
    Act *sub;
    int mail;
    int idx;
    float life;

    sub = GOBJ_ACT(self);
    mail = 48;
    switch (kind) {
    case 0:
        pos[1] = pos[1] + GOBJ_ACT(self)->enemy->bodySize * 100.0f;
        break;
    case 1:
        mail = 49;
        break;
    case 2:
        mail = 50;
        break;
    }
    RandomizeEnemy(self);
    idx = 0;
    switch (GetEnemyBattleType(self)) {
    case 0:
        break;
    case 1:
        idx = 1;
        break;
    case 2:
        idx = 2;
        break;
    case 3:
        idx = 3;
        break;
    default:
        debug_assert("src/enemy_act.c", 1899);
        __assert("src/enemy_act.c", 1899, "0");
    }
    GOBJ_ACT(self)->enemy->battleType = idx;
    setBattleStatus(self);
    life = GetEnemyDefLife(self);
    sub->maxLife = life;
    sub->life = life;
    sub->wayMode = 0;
    if (mother != 0) {
        sub->mother = mother;
    } else {
        sub->mother = 0;
    }
    sub->mail = (ActMail *)&actIntrList[70];
    ACTSendMailCorrect(self, mail);
    InitMotionGeoInfo(&GOBJ_SUB(self)->root, pos[0], pos[1], pos[2], 0.0f, 0.0f, 0.0f);
    ResetEnemyPositionInfo(self);
    sub->restartPosX = pos[0];
    sub->restartPosY = pos[1];
    sub->restartPosZ = pos[2];
    SetMotionDirection(self, dir);
    eBrainSendMes(self, 4);
}

static void actEnemyRestart_aug6(GObj *self, float *pos, float *dir, int kind, GObj *mother)
{
    Act *sub;
    int mail;
    int idx;
    float life;

    sub = GOBJ_ACT(self);
    mail = 49;
    switch (kind) {
    case 0:
        pos[1] = pos[1] + GOBJ_ACT(self)->enemy->bodySize * 100.0f;
        break;
    case 1:
        mail = 50;
        break;
    case 2:
        mail = 51;
        break;
    }
    if (((int)((long long)sub->flags20.ll >> 13)) & 1) {
        sub->flags20.ll = (long long)sub->flags20.ll & ~0x2000;
    } else {
        RandomizeEnemy(self);
    }
    idx = 0;
    switch (GetEnemyBattleType(self)) {
    case 0:
        break;
    case 1:
        idx = 1;
        break;
    case 2:
        idx = 2;
        break;
    case 3:
        idx = 3;
        break;
    default:
        debug_assert("src/enemy_act.c", LN(2161, 2158, 2158, 2161, 2048, 2048, 2158, 2158));
        __assert("src/enemy_act.c", LN(2161, 2158, 2158, 2161, 2048, 2048, 2158, 2158), "0");
    }
    GOBJ_ACT(self)->enemy->battleType = idx;
    setBattleStatus(self);
    life = GetEnemyDefLife(self);
    sub->maxLife = life;
    sub->life = life;
    sub->wayMode = 0;
    if (mother != 0) {
        sub->mother = mother;
    } else {
        sub->mother = 0;
    }
    sub->mail = (ActMail *)&actIntrList[72];
    ACTSendMailCorrect(self, mail);
    InitMotionGeoInfo(&GOBJ_SUB(self)->root, pos[0], pos[1], pos[2], 0.0f, 0.0f, 0.0f);
    ResetEnemyPositionInfo(self);
    SetEnemyDissolve(self, 0.0f);
    sub->restartPosX = pos[0];
    sub->restartPosY = pos[1];
    sub->restartPosZ = pos[2];
    SetMotionDirection(self, dir);
    eBrainSendMes(self, 4);
}

void actEnemyRestart(GObj *self, float *pos, float *dir, int kind, GObj *mother)
{
    if (ICO_JUN26) {
        actEnemyRestart_jun26(self, pos, dir, kind, mother);
        return;
    }
    if (ICO_NTSC) {
        actEnemyRestart_ntsc(self, pos, dir, kind, mother);
        return;
    }
    if (ICO_AUG6) {
        actEnemyRestart_aug6(self, pos, dir, kind, mother);
        return;
    }
    float v[4];
    Act *sub;
    int mail;
    int idx;
    float life;

    sub = GOBJ_ACT(self);
    mail = 50;
    v[0] = pos[0];
    v[2] = pos[2];
    v[1] = pos[1] - 100.0f;
    SetDirectRootPositionNoFitting(self, (char *)v);
    gamesysObjInfoPosSetStage(self, sub->infoPos, 0, stage_no);
    switch (kind) {
    case 0:
        pos[1] = pos[1] + GOBJ_ACT(self)->enemy->bodySize * 100.0f;
        break;
    case 1:
        mail = 51;
        break;
    case 2:
        mail = 52;
        break;
    }
    if (((int)((long long)sub->flags20.ll >> 29)) & 1) {
        sub->flags20.ll = (long long)sub->flags20.ll & ~0x20000000;
    } else {
        RandomizeEnemy(self);
    }
    idx = 0;
    switch (GetEnemyBattleType(self)) {
    case 0:
        break;
    case 1:
        idx = 1;
        break;
    case 2:
        idx = 2;
        break;
    case 3:
        idx = 3;
        break;
    default:
        debug_assert("src/enemy_act.c", LN(2161, 2158, 2158, 2161, 2048, 2048, 2158, 2158));
        __assert("src/enemy_act.c", LN(2161, 2158, 2158, 2161, 2048, 2048, 2158, 2158), "0");
    }
    GOBJ_ACT(self)->enemy->battleType = idx;
    setBattleStatus(self);
    life = getEnemyRestartLife(self);
    sub->maxLife = life;
    sub->life = life;
    sub->wayMode = 0;
    if (mother != 0) {
        sub->mother = mother;
    } else {
        sub->mother = 0;
    }
    sub->mail = (ActMail *)&actIntrList[79];
    ACTSendMailCorrect(self, mail);
    InitMotionGeoInfo(&GOBJ_SUB(self)->root, pos[0], pos[1], pos[2], 0.0f, 0.0f, 0.0f);
    ResetEnemyPositionInfo(self);
    SetEnemyDissolve(self, 0.0f);
    sub->restartPosX = pos[0];
    sub->restartPosY = pos[1];
    sub->restartPosZ = pos[2];
    SetMotionDirection(self, dir);
    eBrainSendMes(self, 4);
    _BrainMode_SetDirect(self, 0, 0);
}

static void PairSetGeometry(void *me, void *pair, float dist)
{
    float p0[4];
    float p1[4];
    float dir[4];
    float ofs[4];

    p0[0] = test_CURRENTROOT(me)[0];
    p0[1] = test_CURRENTROOT(me)[1];
    p0[2] = test_CURRENTROOT(me)[2];
    p1[0] = test_CURRENTROOT(pair)[0];
    p1[1] = test_CURRENTROOT(pair)[1];
    p1[2] = test_CURRENTROOT(pair)[2];
    _OrientXZGV(dir, p1, p0);
    sceVu0ScaleVector(ofs, dir, dist);
    sceVu0AddVector(p1, p0, ofs);
    if (ICO_JUN26) {
        SetDirectRootPosition(pair, p1);
    } else {
        SetDirectRootPositionNoFitting(pair, (char *)p1);
    }
    GOBJ_ACT(me)->dir[0] = dir[0];
    GOBJ_ACT(me)->dir[1] = dir[1];
    GOBJ_ACT(me)->dir[2] = dir[2];
    sceVu0ScaleVector((float *)GOBJ_ACT(pair)->dir, dir, -1.0f);
    SetMotionDirection(me, (float *)GOBJ_ACT(me)->dir);
    SetMotionDirection(pair, (float *)GOBJ_ACT(pair)->dir);
}

static int actEnemyForceSwitchToCarry_jun26(void *self)
{
    float q[4];
    Act *sub = GOBJ_ACT(self);

    if ((char *)girlGObj == 0) {
        return 0;
    }
    if (ACTReserveTarget(girlGObj, self, 231) == 0) {
        return 0;
    }
    if (GOBJ_ACT(girlGObj)->actMode == 106) {
        return 0;
    }
    PairSetGeometry(self, (char *)girlGObj, 50.0f);
    memset(q, 0, 0x10);
    q[3] = 1.0f;
    RotQuaternionY(q, -0x8000);
    SetMotionNodeFixModeParameter(girlGObj, self, 2, GOBJ_ACT(self)->enemy->clingNode, q, 18.0f,
                                  0.0f, 0.0f, 1.0f);
    sub->carried = girlGObj;
    GOBJ_ACT(girlGObj)->carrier = self;
    ico_gs_signal(ICO_GS_EV_YORDA_GRABBED, ((GObj *)self)->labelId);
    eBrainSendMes(self, 9);
    eBrainSendMes(self, 7);
    return 1;
}

static int actEnemyForceSwitchToCarry(void *self)
{
    /* PC port: No Shadows: the Shadow is not there (actEnemyStart hid it as a killed one), so
       Yorda is not moved to it nor fixed to its hand: 0, as when the carry cannot start.  The
       cage room (st13c's CageFallChk twins) then goes on as after the Shadow's death: its
       GirlCarryChk sees her not carried, HandChk its dead bit, SekizoChk the hand flag */
    if (ico_no_shadows()) {
        ico_no_shadows_forced(0, ((GObj *)self)->labelId);
        return 0;
    }
    if (ICO_JUN26) {
        return actEnemyForceSwitchToCarry_jun26(self);
    }
    float q[4];
    Act *sub = GOBJ_ACT(self);

    if ((char *)girlGObj == 0) {
        return 0;
    }
    if (ACTReserveTarget(girlGObj, self, PAL_NTSC_AUG6JUN26(0xFF, 239, 236)) == 0) {
        return 0;
    }
    if (GOBJ_ACT(girlGObj)->actMode == PAL_NTSCAUG6JUN26(0x6F, 107)) {
        return 0;
    }
    PairSetGeometry(self, (char *)girlGObj, 50.0f);
    memset(q, 0, 0x10);
    q[3] = 1.0f;
    RotQuaternionY(q, -0x8000);
    SetMotionNodeFixModeParameter(girlGObj, self, 2, GOBJ_ACT(self)->enemy->clingNode, q, 18.0f,
                                  0.0f, 0.0f, 1.0f);
    sub->carried = girlGObj;
    GOBJ_ACT(girlGObj)->carrier = self;
    ico_gs_signal(ICO_GS_EV_YORDA_GRABBED, ((GObj *)self)->labelId);
    eBrainSendMes(self, 9);
    eBrainSendMes(self, 7);
    if (!ICO_NTSCAUG6JUN26) {
        if ((60 - systemStatus[0] * 10) / systemStatus[1] * 2 < sub->frame &&
            debug_enemy_kidnap_timer != 0) {
            GOBJ_WORK(self)->basePosSet = 1;
            if ((void *)boyGObj != 0) {
                GOBJ_WORK(self)->basePos[0] = test_CURRENTROOT(((void *)boyGObj))[0];
                GOBJ_WORK(self)->basePos[1] = test_CURRENTROOT(((void *)boyGObj))[1];
                GOBJ_WORK(self)->basePos[2] = test_CURRENTROOT(((void *)boyGObj))[2];
            } else {
                GOBJ_WORK(self)->basePos[0] = test_CURRENTROOT(self)[0];
                GOBJ_WORK(self)->basePos[1] = test_CURRENTROOT(self)[1];
                GOBJ_WORK(self)->basePos[2] = test_CURRENTROOT(self)[2];
            }
        }
    }
    return 1;
}

inline int ACTEnemyForceSwitchToCarry(GObj *self)
{
    int r = actEnemyForceSwitchToCarry(self);
    if (r != 0) {
        _BrainMode_SetDirect(self, 0, 0);
    }
    /* PC port: No Shadows: no carry act for a Shadow that is not there */
    if (ico_no_shadows()) {
        return r;
    }
    ACTSendMailCorrect(self, PAL_NTSC_AUG6_JUN26(0x104, 244, 241, 235));
    return r;
}

static inline void actEnemyNest_ntscaug6jun26(GObj *volatile self)
{
    Act *sub = GOBJ_ACT(self);
    int stg;
    GObj *x2;

    sub->carried = 0;
    actChangeActBrain(isysCurrentGObj, (void *)subEnemyBrain_Idle, &sub->brainProc);
    actEnemyHyde(self);
    eBrainSendMes(self, 10);
    stg = stage_no;
    ICO_RAW(int, sub, 0x440, sub->brainAim) = 0;
    x2 = self;
    sub->infoPos = 7;
    gamesysObjInfoPosSetStage(x2, 7, 0, stg);
    _ACTWait(0);
}

inline void actEnemyNest(GObj *volatile self)
{
    if (ICO_NTSCAUG6JUN26) {
        actEnemyNest_ntscaug6jun26(self);
        return;
    }
    Act *sub = GOBJ_ACT(self);
    int stg;
    GObj *x2;

    GObj *x = self;
    sub->carried = 0;
    RestoreReviveCount(x);
    actChangeActBrain(isysCurrentGObj, (void *)subEnemyBrain_Idle, &sub->brainProc);
    actEnemyHyde(self);
    eBrainSendMes(self, 0xA);
    stg = stage_no;
    ICO_RAW(int, sub, 0x440, sub->brainAim) = 0;
    x2 = self;
    sub->infoPos = 7;
    gamesysObjInfoPosSetStage(x2, 7, 0, stg);
    _ACTWait(0);
}

static int kidnapEndCount = 0; /* derived name: cleared as actEnemyKidnapEnd starts its wait */

/* PC port: layout_texture.c's */
void lt_switch_layout(int no);

static void actEnemyKidnapEnd_jun26(GObj *volatile self)
{
    Act *sub = GOBJ_ACT(self);
    float mypos[4];
    float gpos[4];

    union { /* field names derived */
        float f[4];
        ICO_WORD i[4];
    } q;

    int revived = 0;
    GObj *target = 0;
    GObj *g;
    float best;
    float d;

    if (gflagChk(342) == 0) {
        ACTGame_InsertCamera_GirlIsPinch();
    }
    g = isysGObjSearchFromObjKindID_begin(33);
    best = 10000.0f;
    mypos[0] = test_CURRENTROOT((void *)self)[0];
    mypos[1] = test_CURRENTROOT((void *)self)[1];
    mypos[2] = test_CURRENTROOT((void *)self)[2];
    while (g != 0) {
        GetRootPosition(gpos, g);
        d = _DistGV(mypos, gpos);
        if (d < best) {
            best = d;
            target = g;
        }
        g = isysGObjSearchFromObjKindID_next(g);
    }
    if (target != 0) {
        memset(&q, 0, 0x10);
        q.f[3] = 1.0f;
        EntryMultiBgaManager(GOBJ_WORK(self)->bga, 0, -1, test_CURRENTROOT(target), q.f);
    }
    gflagOn(342);
    while (1) {
        if (((int)((long long)sub->flags20.ll >> 5)) & 1) {
            ACTGame_SetMotionPlaySpeedRatio_Reserve(self, 0.0001f, 9);
        }
        if (gflagChk(341) != 0) {
            stgmgrNextStagePreLoadForceStageSet(gFlagSaveStage);
            if ((60 - systemStatus[0] * 10) / systemStatus[1] * 3 < sub->modeFrame) {
                backStageTsuresariReturn();
                _ACTWait(0);
            }
        }
        if (5 <= sub->modeFrame) {
            if (GOBJ_ACT(girlGObj)->actMode != 106 || GOBJ_ACT(girlGObj)->carrier != self) {
                if (revived == 0) {
                    revived = 1;
                    RestoreReviveCount(self);
                }
                sub->infoPos = 0;
                gamesysObjInfoPosSetStage(self, 0, 0, stage_no);
            }
        }
        /* PC port: [gameplay] pit_time slows or speeds the dive (the shadow pulling Yorda
           into the pit: the five SINK motions A to E, one after the other, all of them in
           this action) by reserving the play speed over the game's own at the same priority;
           a frozen shadow keeps the freeze above */
        if (GOBJ_SUB(self)->ctrl.motion >= 934 && GOBJ_SUB(self)->ctrl.motion <= 938 &&
            ico_opt_pit_time_factor() != 1.0f &&
            (((int)((long long)sub->flags20.ll >> 5)) & 1) == 0) {
            ACTGame_SetMotionPlaySpeedRatio_Reserve(self, ico_opt_pit_dive_ratio(0), 0);
        }
        if (GOBJ_SUB(self)->ctrl.motion == 938) {
            /* the girl's record and her action are read before the tests,
               with the carried action's id in a local (as the USA build) */
            Act *gsub = GOBJ_ACT(girlGObj);
            int act = gsub->actMode;
            int carriedAct = 106;

            if (50.0f < GOBJ_SUB(self)->ctrl.animFrame) {
                if ((((int)((long long)sub->flags20.ll >> 5)) & 1) == 0) {
                    if (act == carriedAct && gsub->carrier == self) {
                        if (target != 0) {
                            /* q, the identity quaternion above, is
                               reused as stage_SetParentOfGObj's parent
                               record (the target object, then 0); the
                               flag and the record's first word are stored
                               through volatile views, the object only
                               after the flag */
                            *(volatile int *)&gameover_flag = 1;
                            *(volatile ICO_WORD *)&q.i[0] = (ICO_WORD)target;
                            q.i[1] = 0;
                            stage_SetParentOfGObj(394, &q);
                            stage_SetAnimation(394, 1, 0);
                            while (stage_CheckAnimationFinish(394) == 0) {
                                _ACTWait(1);
                            }
                            _ACTWait(1);
                        }
                        ico_gs_signal_game_over_once(); /* PC port: this death path skips ACT_LAYOUT_GAMEOVER */
                        lt_switch_layout(58);
                    } else {
                        ACTSendMailCorrect(self, 310);
                    }
                }
            }
        }
        _ACTWait(1);
    }
}

static void actEnemyKidnapEnd_aug6(GObj *volatile self)
{
    Act *sub = GOBJ_ACT(self);
    float mypos[4];
    float gpos[4];

    union { /* field names derived */
        float f[4];
        ICO_WORD i[4];
    } q;

    float pos[4];
    float tmp[4];
    int revived = 0;
    GObj *target = 0;
    GObj *g;
    float best;
    float d;

    if (gflagChk(359) == 0) {
        ACTGame_InsertCamera_GirlIsPinch();
    }
    g = isysGObjSearchFromObjKindID_begin(33);
    best = 10000.0f;
    mypos[0] = test_CURRENTROOT((void *)self)[0];
    mypos[1] = test_CURRENTROOT((void *)self)[1];
    mypos[2] = test_CURRENTROOT((void *)self)[2];
    while (g != 0) {
        GetRootPosition(gpos, g);
        d = _DistGV(mypos, gpos);
        if (d < best) {
            best = d;
            target = g;
        }
        g = isysGObjSearchFromObjKindID_next(g);
    }
    if (target != 0) {
        memset(&q, 0, 0x10);
        q.f[3] = 1.0f;
        EntryMultiBgaManager(GOBJ_WORK(self)->bga, 0, -1, test_CURRENTROOT(target), q.f);
    }
    gflagOn(359);
    kidnapEndCount = 0;
    while (1) {
        if (((int)((long long)sub->flags20.ll >> 7)) & 1) {
            ACTGame_SetMotionPlaySpeedRatio_Reserve(self, 0.0001f, 9);
        }
        if (gflagChk(358) != 0) {
            stgmgrNextStagePreLoadForceStageSet(gFlagSaveStage);
            if ((60 - systemStatus[0] * 10) / systemStatus[1] * 3 < sub->modeFrame) {
                backStageTsuresariReturn();
                _ACTWait(0);
            }
        }
        if (5 <= sub->modeFrame) {
            if (GOBJ_ACT(girlGObj)->actMode != 107 || GOBJ_ACT(girlGObj)->carrier != self) {
                if (revived == 0) {
                    revived = 1;
                    RestoreReviveCount(self);
                }
                sub->infoPos = 0;
                gamesysObjInfoPosSetStage(self, 0, 0, stage_no);
            }
        }
        if (GetEfStageCameraTargetID() != 0) {
            ACTGame_SetMotionPlaySpeedRatio_Reserve(self, 2.0f, 0);
            if ((60 - systemStatus[0] * 10) / systemStatus[1] * 5 * ico_opt_pit_time_factor() <
                sub->modeFrame) {
                goto gameover;
            }
        }
        /* PC port: [gameplay] pit_time slows or speeds the dive (the shadow pulling Yorda
           into the pit: the five SINK motions A to E, one after the other, all of them in
           this action) by reserving the play speed over the game's own at the same priority;
           a frozen shadow keeps the freeze above */
        if (GOBJ_SUB(self)->ctrl.motion >= 901 && GOBJ_SUB(self)->ctrl.motion <= 905 &&
            ico_opt_pit_time_factor() != 1.0f &&
            (((int)((long long)sub->flags20.ll >> 7)) & 1) == 0) {
            ACTGame_SetMotionPlaySpeedRatio_Reserve(
                self, ico_opt_pit_dive_ratio(GetEfStageCameraTargetID() != 0), 0);
        }
        if (GOBJ_SUB(self)->ctrl.motion == 905) {
            if (50.0f < GOBJ_SUB(self)->ctrl.animFrame) {
                if ((((int)((long long)sub->flags20.ll >> 7)) & 1) == 0) {
                gameover:
                    if (GOBJ_ACT(girlGObj)->actMode == 107 && GOBJ_ACT(girlGObj)->carrier == self) {
                        if (target != 0) {
                            q.i[0] = (ICO_WORD)target;
                            q.i[1] = 0;
                            gameover_flag = 1;
                            if ((char *)girlGObj != 0) {
                                girlGObj->active = 0;
                            }
                            stage_SetParentOfGObj(430, &q);
                            StartGameOverEffect(test_CURRENTROOT(target), 50.0f);
                            if (GetEfStageCameraTargetID() != 0) {
                                _ACTWait(120);
                            } else {
                                _ACTWait(300);
                            }
                        }
                        ACT_LAYOUT_GAMEOVER();
                        _ACTWait(0);
                    } else {
                        ACTSendMailCorrect(self, 321);
                    }
                }
            }
        }
        if ((void *)boyGObj != 0) {
            if (GOBJ_ACT(boyGObj)->actMode == 105) {
                _OrientXZGV(q.f, test_CURRENTROOT((void *)boyGObj), test_CURRENTROOT((void *)self));
                sceVu0ScaleVector(q.f, q.f, -1.0f);
                SetMotionDirectionSmooze(self, q.f, 3.0f);
                ACTSendMailCorrect(self, 327);
                ACTSendMailCorrect(self, 328);
                ACTSendMailCorrect(self, 329);
                ACTSendMailCorrect(self, 330);
            }
        }
        if (target != 0) {
            pos[0] = test_CURRENTROOT(target)[0];
            pos[1] = test_CURRENTROOT(target)[1];
            pos[2] = test_CURRENTROOT(target)[2];
            pos[1] = test_CURRENTROOT((void *)self)[1];
            _InterGV(tmp, pos, test_CURRENTROOT((void *)self), 5.0f, 1.0f);
            SetRootPosition(self, tmp);
        }
        ACTSendMailCorrect(self, 331);
        _ACTWait(1);
    }
}

static void actEnemyKidnapEnd_ntsc(GObj *volatile self)
{
    Act *sub = GOBJ_ACT(self);
    float mypos[4];
    float gpos[4];

    union { /* field names derived */
        float f[4];
        ICO_WORD i[4];
    } q;

    float pos[4];
    float tmp[4];
    int revived = 0;
    GObj *target = 0;
    GObj *g;
    float best;
    float d;
    float dist = 0.0f;
    float ratio;

    if (gflagChk(360) == 0) {
        ACTGame_InsertCamera_GirlIsPinch();
    }
    g = isysGObjSearchFromObjKindID_begin(33);
    best = 10000.0f;
    mypos[0] = test_CURRENTROOT((void *)self)[0];
    mypos[1] = test_CURRENTROOT((void *)self)[1];
    mypos[2] = test_CURRENTROOT((void *)self)[2];
    while (g != 0) {
        GetRootPosition(gpos, g);
        d = _DistGV(mypos, gpos);
        if (d < best) {
            best = d;
            target = g;
        }
        g = isysGObjSearchFromObjKindID_next(g);
    }
    if (target != 0) {
        memset(&q, 0, 0x10);
        q.f[3] = 1.0f;
        EntryMultiBgaManager(GOBJ_WORK(self)->bga, 0, -1, test_CURRENTROOT(target), q.f);
    }
    gflagOn(360);
    kidnapEndCount = 0;
    while (1) {
        if (((int)((long long)sub->flags20.ll >> 10)) & 1) {
            ACTGame_SetMotionPlaySpeedRatio_Reserve(self, 0.0001f, 9);
        }
        if (gflagChk(359) != 0) {
            stgmgrNextStagePreLoadForceStageSet(gFlagSaveStage);
            if ((60 - systemStatus[0] * 10) / systemStatus[1] * 3 < sub->modeFrame) {
                backStageTsuresariReturn();
                _ACTWait(0);
            }
        }
        if (5 <= sub->modeFrame) {
            if (GOBJ_ACT(girlGObj)->actMode != 107 || GOBJ_ACT(girlGObj)->carrier != self) {
                if (revived == 0) {
                    revived = 1;
                    RestoreReviveCount(self);
                }
                sub->infoPos = 0;
                gamesysObjInfoPosSetStage(self, 0, 0, stage_no);
            }
        }
        if (GetEfStageCameraTargetID() != 0) {
            ACTGame_SetMotionPlaySpeedRatio_Reserve(self, 2.0f, 0);
            if ((60 - systemStatus[0] * 10) / systemStatus[1] * 5 * ico_opt_pit_time_factor() <
                sub->modeFrame) {
                goto gameover;
            }
        }
        /* PC port: [gameplay] pit_time slows or speeds the dive (the shadow pulling Yorda
           into the pit: the five SINK motions A to E, one after the other, all of them in
           this action) by reserving the play speed over the game's own at the same priority;
           a frozen shadow keeps the freeze above */
        if (GOBJ_SUB(self)->ctrl.motion >= 899 && GOBJ_SUB(self)->ctrl.motion <= 903 &&
            ico_opt_pit_time_factor() != 1.0f &&
            (((int)((long long)sub->flags20.ll >> 10)) & 1) == 0) {
            ACTGame_SetMotionPlaySpeedRatio_Reserve(
                self, ico_opt_pit_dive_ratio(GetEfStageCameraTargetID() != 0), 0);
        }
        if (GOBJ_SUB(self)->ctrl.motion == 903) {
            /* the girl's record and her action are read before the null test,
               with the carried action's id in a local */
            Act *gsub = GOBJ_ACT(girlGObj);
            int act = gsub->actMode;
            int carriedAct = 107;

            if ((char *)girlGObj == 0 || act != carriedAct || gsub->carrier != self) {
                ratio = dist / (float)((60 - systemStatus[0] * 10) / systemStatus[1]);
                SetEnemyDissolve(self, (ico_dcmp(ico_f2d(ratio), ICO_D(0.01)) < 0)
                                           ? 0.01f
                                           : ((1.0f < ratio) ? 1.0f : ratio));
                dist = dist + 1.0f;
            }
            if (50.0f < GOBJ_SUB(self)->ctrl.animFrame) {
                if ((((int)((long long)sub->flags20.ll >> 10)) & 1) == 0) {
                gameover:
                    if (GOBJ_ACT(girlGObj)->actMode == 107 && GOBJ_ACT(girlGObj)->carrier == self) {
                        if (target != 0) {
                            q.i[0] = (ICO_WORD)target;
                            q.i[1] = 0;
                            gameover_flag = 1;
                            if ((char *)girlGObj != 0) {
                                girlGObj->active = 0;
                            }
                            stage_SetParentOfGObj(431, &q);
                            StartGameOverEffect(test_CURRENTROOT(target), 50.0f);
                            if (GetEfStageCameraTargetID() != 0) {
                                _ACTWait(120);
                            } else {
                                _ACTWait(300);
                            }
                        }
                        ACT_LAYOUT_GAMEOVER();
                        _ACTWait(0);
                    } else {
                        ACTSendMailCorrect(self, 325);
                    }
                }
            }
        }
        if ((void *)boyGObj != 0) {
            if (GOBJ_ACT(boyGObj)->actMode == 105) {
                _OrientXZGV(q.f, test_CURRENTROOT((void *)boyGObj), test_CURRENTROOT((void *)self));
                sceVu0ScaleVector(q.f, q.f, -1.0f);
                SetMotionDirectionSmooze(self, q.f, 3.0f);
                ACTSendMailCorrect(self, 331);
                ACTSendMailCorrect(self, 332);
                ACTSendMailCorrect(self, 333);
                ACTSendMailCorrect(self, 334);
            }
        }
        if (target != 0) {
            pos[0] = test_CURRENTROOT(target)[0];
            pos[1] = test_CURRENTROOT(target)[1];
            pos[2] = test_CURRENTROOT(target)[2];
            pos[1] = test_CURRENTROOT((void *)self)[1];
            _InterGV(tmp, pos, test_CURRENTROOT((void *)self), 5.0f, 1.0f);
            SetRootPosition(self, tmp);
        }
        ACTSendMailCorrect(self, 335);
        _ACTWait(1);
    }
}

void actEnemyKidnapEnd(GObj *volatile self)
{
    if (ICO_JUN26) {
        actEnemyKidnapEnd_jun26(self);
        return;
    }
    if (ICO_NTSC) {
        actEnemyKidnapEnd_ntsc(self);
        return;
    }
    if (ICO_AUG6) {
        actEnemyKidnapEnd_aug6(self);
        return;
    }
    Act *sub = GOBJ_ACT(self);
    float mypos[4];
    float gpos[4];

    union { /* field names derived */
        float f[4];
        ICO_WORD i[4];
    } q;

    float pos[4];
    float tmp[4];
    int sent = 0;
    float *p;
    int cnt = 0;
    GObj *target = 0;
    GObj *g;
    float best;
    float d;
    float dist = 0.0f;
    float ratio;
    int n;
    int r;

    if (gflagChk(393) == 0) {
        ACTGame_InsertCamera_GirlIsPinch();
    }
    g = isysGObjSearchFromObjKindID_begin(33);
    best = 10000.0f;
    mypos[0] = test_CURRENTROOT((void *)self)[0];
    mypos[1] = test_CURRENTROOT((void *)self)[1];
    mypos[2] = test_CURRENTROOT((void *)self)[2];
    while (g != 0) {
        GetRootPosition(gpos, g);
        d = _DistGV(mypos, gpos);
        if (d < best) {
            best = d;
            target = g;
        }
        g = isysGObjSearchFromObjKindID_next(g);
    }
    p = pos;
    if (target != 0) {
        memset(&q, 0, 0x10);
        q.f[3] = 1.0f;
        EntryMultiBgaManager(GOBJ_WORK(self)->bga, 0, -1, test_CURRENTROOT(target), q.f);
    }
    gflagOn(393);
    kidnapEndCount = 0;
    while (1) {
        if (((int)((long long)sub->flags20.ll >> 21)) & 1) {
            ACTGame_SetMotionPlaySpeedRatio_Reserve(self, 0.0001f, 9);
        }
        if (gflagChk(392) != 0) {
            stgmgrNextStagePreLoadForceStageSet(gFlagSaveStage);
            if ((60 - systemStatus[0] * 10) / systemStatus[1] * 3 < sub->modeFrame) {
                backStageTsuresariReturn();
                _ACTWait(0);
            }
        }
        if (5 <= sub->modeFrame) {
            if (GOBJ_ACT(girlGObj)->actMode != 0x6F || GOBJ_ACT(girlGObj)->carrier != self) {
                sub->infoPos = 0;
                gamesysObjInfoPosSetStage(self, 0, 0, stage_no);
            }
        }
        if (GetEfStageCameraTargetID() != 0) {
            ACTGame_SetMotionPlaySpeedRatio_Reserve(self, 2.0f, 0);
            if ((60 - systemStatus[0] * 10) / systemStatus[1] * 5 * ico_opt_pit_time_factor() <
                sub->modeFrame) {
                goto gameover;
            }
        }
        /* PC port: [gameplay] pit_time slows or speeds the dive (the shadow pulling Yorda
           into the pit: the five SINK motions A to E, one after the other, all of them in
           this action) by reserving the play speed over the game's own at the same priority;
           a frozen shadow keeps the freeze above */
        if (GOBJ_SUB(self)->ctrl.motion >= 948 && GOBJ_SUB(self)->ctrl.motion <= 952 &&
            ico_opt_pit_time_factor() != 1.0f &&
            (((int)((long long)sub->flags20.ll >> 21)) & 1) == 0) {
            ACTGame_SetMotionPlaySpeedRatio_Reserve(
                self, ico_opt_pit_dive_ratio(GetEfStageCameraTargetID() != 0), 0);
        }
        if (GOBJ_SUB(self)->ctrl.motion == 952) {
            /* the girl's record and her action are read before the null test,
               with the carried action's id in a local */
            Act *gsub = GOBJ_ACT(girlGObj);
            int act = gsub->actMode;
            int carriedAct = 0x6F;

            if ((char *)girlGObj == 0 || act != carriedAct || gsub->carrier != self) {
                ratio = dist / (float)((60 - systemStatus[0] * 10) / systemStatus[1]);
                SetEnemyDissolve(self, (ico_dcmp(ico_f2d(ratio), ICO_D(0.01)) < 0)
                                           ? 0.01f
                                           : ((1.0f < ratio) ? 1.0f : ratio));
                dist = dist + 1.0f;
            }
            if (50.0f < GOBJ_SUB(self)->ctrl.animFrame) {
                if ((((int)((long long)sub->flags20.ll >> 21)) & 1) == 0) {
                gameover:
                    if (GOBJ_ACT(girlGObj)->actMode == 0x6F &&
                        GOBJ_ACT(girlGObj)->carrier == self) {
                        if (target != 0) {
                            q.i[0] = (ICO_WORD)target;
                            best = 0.0f;
                            q.i[1] = 0;
                            if ((void *)boyGObj != 0 && (char *)girlGObj != 0) {
                                GetRootPosition(pos, (void *)boyGObj);
                                GetRootPosition(tmp, girlGObj);
                                best = GetPointDistance(pos, tmp) + 1000.0f;
                                debug_StdPrintfDummy("radius: %f\n", ico_dval(ico_f2d(best)));
                            }
                            gameover_flag = 1;
                            if ((char *)girlGObj != 0) {
                                girlGObj->active = 0;
                            }
                            stage_SetParentOfGObj(PAL_JPNKORCNCHN(502, 498), &q);
                            n = (GetEfStageCameraTargetID() != 0) ? 120 : 300;
                            r = n * ((60 - systemStatus[0] * 10) / systemStatus[1]) / 60;
                            StartGameOverEffect(test_CURRENTROOT(target),
                                                (best < (float)(r * 50)) ? 50.0f : best / (float)r);
                            _ACTRun(r);
                        }
                        ACT_LAYOUT_GAMEOVER();
                        _ACTWait(0);
                    } else {
                        ACTSendMailCorrect(self, 353);
                    }
                }
            }
        }
        if ((void *)boyGObj != 0) {
            if (GOBJ_ACT(boyGObj)->actMode == 0x6D) {
                _OrientXZGV(q.f, test_CURRENTROOT((void *)boyGObj), test_CURRENTROOT((void *)self));
                sceVu0ScaleVector(q.f, q.f, -1.0f);
                SetMotionDirectionSmooze(self, q.f, 3.0f);
                ACTSendMailCorrect(self, 0x167);
                ACTSendMailCorrect(self, 0x168);
                ACTSendMailCorrect(self, 0x169);
                ACTSendMailCorrect(self, 0x16A);
            }
        }
        if (target != 0) {
            pos[0] = test_CURRENTROOT(target)[0];
            pos[1] = test_CURRENTROOT(target)[1];
            pos[2] = test_CURRENTROOT(target)[2];
            pos[1] = test_CURRENTROOT((void *)self)[1];
            _InterGV(tmp, p, test_CURRENTROOT((void *)self), 5.0f, 1.0f);
            SetRootPosition(self, tmp);
        }
        ACTSendMailCorrect(self, 0x16B);
        if ((char *)girlGObj == 0 || GOBJ_ACT(girlGObj)->actMode != 0x6F ||
            GOBJ_ACT(girlGObj)->carrier != self) {
            if ((60 - systemStatus[0] * 10) / systemStatus[1] / 6 < ++cnt && sent == 0) {
                eBrainSendMes(self, 10);
                sent = 1;
            }
        }
        _ACTWait(1);
    }
}

/* A static inline inside actEnemyKidnapBegin, the same construction as
   enemyPickupCheckGirl above.  pos, declared ahead of buf, is read only by
   the DEBUG build's report of the girl's position. */
static inline int enemyKidnapCheckGirl(GObj *self) /* derived name */
{
    float pos[4];
    float buf[4];
    int ang;
    int mode;

    /* yorda_safe: a shadow never grabs her */
    if (ico_opt_yorda_safe()) {
        return 0;
    }
    if (_ACTGame_SearchGObj(self, girlGObj, 60.0f, 100.0f, 45, buf) != 0) {
        ang = _RotyGV(buf, test_CURRENTORIENT((girlGObj)));
        ang = (ang < 0) ? -ang : ang;
        mode = 2;
        if (ang <= 89) {
            mode = 1;
        }
    } else {
        mode = 0;
    }
#ifdef DEBUG
    GetRootProjectionPosOfGObj(pos, (char *)((char *)girlGObj));
    scePrintf("kidnap check %d girl %f %f %f\n", mode, pos[0], pos[1], pos[2]);
#endif
    return mode;
}

static void actEnemyKidnapBegin_ntsc(GObj *volatile self)
{
    Act *sub = GOBJ_ACT(self);
    float *dir = (float *)sub->dir;
    int mail = 327;
    int mode;

    while (1) {
        if (GOBJ_SUB(self)->ctrl.motion == 896) {
            _OrientXZGV(dir, test_CURRENTROOT((girlGObj)), test_CURRENTROOT(self));
            if (0.1f < sub->stick.mag && sub->actMode != 111) {
                SetMotionDirectionSmooze((void *)self, dir,
                                         (float)motionKind[GOBJ_SUB(self)->ctrl.motion].dirFrames);
            }
            mode = enemyKidnapCheckGirl(self);
            switch (mode) {
            case 1:
                mail = 328;
                /* fallthrough */
            case 2:
                if (actEnemyForceSwitchToCarry((void *)self) != 0) {
                    if (mode == 1) {
                        sceVu0ScaleVector((float *)GOBJ_ACT(girlGObj)->dir,
                                          (float *)GOBJ_ACT(girlGObj)->dir, -1.0f);
                        SetMotionDirection((void *)((char *)girlGObj),
                                           (float *)GOBJ_ACT(girlGObj)->dir);
                    }
                    ACTGame_InsertCamera_GirlIsPinch();
                    while (1) {
                        ACTSendMailCorrect((void *)self, mail);
                        _ACTWait(1);
                    }
                }
                break;
            }
            ACTSendMailCorrect((void *)self, 329);
        }
        _ACTWait(1);
    }
}

static void actEnemyKidnapBegin_jun26(GObj *volatile self)
{
    Act *sub = GOBJ_ACT(self);
    float *dir = sub->dir;
    int mail = 312;
    int mode;

    while (1) {
        if (GOBJ_SUB(self)->ctrl.motion == 931) {
            _OrientXZGV(dir, test_CURRENTROOT((girlGObj)), test_CURRENTROOT(self));
            if (0.1f < sub->stick.mag && sub->actMode != 110) {
                SetMotionDirectionSmooze((void *)self, dir,
                                         (float)motionKind[GOBJ_SUB(self)->ctrl.motion].dirFrames);
            }
            mode = enemyKidnapCheckGirl(self);
            switch (mode) {
            case 1:
                mail = 313;
                /* fallthrough */
            case 2:
                if (actEnemyForceSwitchToCarry((void *)self) != 0) {
                    if (mode == 1) {
                        sceVu0ScaleVector(GOBJ_ACT(girlGObj)->dir, GOBJ_ACT(girlGObj)->dir, -1.0f);
                        SetMotionDirection((void *)((char *)girlGObj), GOBJ_ACT(girlGObj)->dir);
                    }
                    ACTGame_InsertCamera_GirlIsPinch();
                    while (1) {
                        ACTSendMailCorrect((void *)self, mail);
                        _ACTWait(1);
                    }
                }
                break;
            }
            ACTSendMailCorrect((void *)self, 314);
        }
        _ACTWait(1);
    }
}

static void actEnemyKidnapBegin_aug6(GObj *volatile self)
{
    Act *sub = GOBJ_ACT(self);
    float *dir = (float *)sub->dir;
    int mail = 323;
    int mode;

    while (1) {
        if (GOBJ_SUB(self)->ctrl.motion == 898) {
            _OrientXZGV(dir, test_CURRENTROOT((girlGObj)), test_CURRENTROOT(self));
            if (0.1f < sub->stick.mag && sub->actMode != 111) {
                SetMotionDirectionSmooze((void *)self, dir,
                                         (float)motionKind[GOBJ_SUB(self)->ctrl.motion].dirFrames);
            }
            mode = enemyKidnapCheckGirl(self);
            switch (mode) {
            case 1:
                mail = 324;
                /* fallthrough */
            case 2:
                if (actEnemyForceSwitchToCarry((void *)self) != 0) {
                    if (mode == 1) {
                        sceVu0ScaleVector((float *)GOBJ_ACT(girlGObj)->dir,
                                          (float *)GOBJ_ACT(girlGObj)->dir, -1.0f);
                        SetMotionDirection((void *)((char *)girlGObj),
                                           (float *)GOBJ_ACT(girlGObj)->dir);
                    }
                    ACTGame_InsertCamera_GirlIsPinch();
                    while (1) {
                        ACTSendMailCorrect((void *)self, mail);
                        _ACTWait(1);
                    }
                }
                break;
            }
            ACTSendMailCorrect((void *)self, 325);
        }
        _ACTWait(1);
    }
}

void actEnemyKidnapBegin(GObj *volatile self)
{
    if (ICO_JUN26) {
        actEnemyKidnapBegin_jun26(self);
        return;
    }
    if (ICO_NTSC) {
        actEnemyKidnapBegin_ntsc(self);
        return;
    }
    if (ICO_AUG6) {
        actEnemyKidnapBegin_aug6(self);
        return;
    }
    Act *sub = GOBJ_ACT(self);
    float *dir = (float *)sub->dir;
    int mail = 0x163;
    int mode;

    while (1) {
        if (GOBJ_SUB(self)->ctrl.motion == 0x3AA) {
            _OrientXZGV(dir, test_CURRENTROOT((girlGObj)), test_CURRENTROOT(self));
            if (0.1f < sub->stick.mag && sub->actMode != 0x73) {
                SetMotionDirectionSmooze(
                    (void *)self, dir,
                    (float)((self == girlGObj && girlControlMode != 0)
                                ? motionKind[GOBJ_SUB(self)->ctrl.motion].girlDirFrames
                                : motionKind[GOBJ_SUB(self)->ctrl.motion].dirFrames));
            }
            mode = enemyKidnapCheckGirl(self);
            switch (mode) {
            case 1:
                mail = 0x164;
                /* fallthrough */
            case 2:
                if (actEnemyForceSwitchToCarry((void *)self) != 0) {
                    if (mode == 1) {
                        sceVu0ScaleVector((float *)GOBJ_ACT(girlGObj)->dir,
                                          (float *)GOBJ_ACT(girlGObj)->dir, -1.0f);
                        SetMotionDirection((void *)((char *)girlGObj),
                                           (float *)GOBJ_ACT(girlGObj)->dir);
                    }
                    ACTGame_InsertCamera_GirlIsPinch();
                    while (1) {
                        ACTSendMailCorrect((void *)self, mail);
                        _ACTWait(1);
                    }
                }
                break;
            }
            ACTSendMailCorrect((void *)self, 0x165);
        }
        _ACTWait(1);
    }
}

static void MoveChestForCatchBoy(GObj *self)
{
    float p0[4];
    float p1[4];
    float sk[4];
    float ori[4];
    float d[4];
    float sc[4];
    float t;
    float b;
    float a;
    int ang;
    int ang2;

    GOBJ_SUB(self)->ctrl.catchBoy = 1;
    GOBJ_SUB(self)->root.lookMode = 2;
    GetRootProjectionPosOfGObj(p0, self);
    GetRootProjectionPosOfGObj(p1, ((void *)boyGObj));
    GetSkeltonPosition(sk, self, 1);
    t = (p0[1] - p1[1]) / 600.0f;
    t = (t < 0.0f) ? 0.0f : ((1.0f < t) ? 1.0f : t);
    a = t * 1000.0f + -200.0f;
    b = t * -400.0f;
    ori[0] = test_CURRENTORIENT(self)[0];
    ori[1] = test_CURRENTORIENT(self)[1];
    ori[2] = test_CURRENTORIENT(self)[2];
    _OrientXZGV(d, p1, p0);
    ang = _RotyGV(ori, (void *)d);
    if (-45 <= ang) {
        if (45 < ang) {
            ang2 = 45;
        } else {
            ang2 = ang;
        }
    } else {
        ang2 = -45;
    }
    _ApplyRyGV(ori, (float)ang2 * 3.1415927f / 180.0f);
    sceVu0ScaleVector(sc, ori, a);
    sc[1] = b;
    sceVu0AddVector(ICO_RAWP(float *, &GOBJ_SUB(self)->root, 752, GOBJ_SUB(self)->root.lookPos), p0,
                    sc);
    debug_NMarker(ICO_RAWP(float *, &GOBJ_SUB(self)->root, 752, GOBJ_SUB(self)->root.lookPos), 255,
                  0, 0, 200.0f);
}

inline void afterEnemyBodylift(GObj *volatile self)
{
    GObj *x = self;
    GOBJ_SUB(x)->ctrl.catchBoy = 0;
    GOBJ_SUB(x)->root.lookMode = 0;
}

/* a `static inline` defined outside this function */
static inline void enemyBodyliftClearBoy(char *self) /* derived name */
{
    GOBJ_SUB(self)->ctrl.catchBoy = 0;
    GOBJ_SUB(self)->root.lookMode = 0;
}

static void actEnemyBodylift_jun26(GObj *volatile self)
{
    float dir[4];
    float pos[4];
    float bpos[4];
    float mtx[16];
    float lv[4];
    Act *sub;
    int hit;

    sub = GOBJ_ACT(self);
    hit = 0;
    GOBJ_ACT(self)->enemy->flags.ll &= ~4LL;
    _OrientXZGV(dir, bodyliftTarget[0], test_CURRENTROOT(self));
    sub->after = (void *)afterEnemyBodylift;
    if (GOBJ_ACT(self)->enemy->liftKind != 3) {
        _OrientXZGV(sub->dir, test_CURRENTROOT(((void *)boyGObj)), test_CURRENTROOT(self));
        SetMotionDirection((void *)self, sub->dir);
    }
    for (;;) {
        GOBJ_ACT(self)->enemy->flags.ll &= ~4LL;
        if (GOBJ_ACT(self)->enemy->liftKind == 3) {
            if (GOBJ_ACT(boyGObj)->actMode == 90) {
                enemyBodyliftClearBoy((char *)self);
            } else {
                MoveChestForCatchBoy(self);
            }
        }
        GetSkeltonPosition(pos, self, 22);
        bpos[0] = test_CURRENTROOT(((void *)boyGObj))[0];
        bpos[1] = test_CURRENTROOT(((void *)boyGObj))[1];
        bpos[2] = test_CURRENTROOT(((void *)boyGObj))[2];
        if (GOBJ_ACT(self)->enemy->liftKind == 3) {
            sceVu0SubVector(lv, test_CURRENTROOT(((void *)boyGObj)), pos);
            GetMatrixDirectionToZ(mtx, test_CURRENTORIENT(self));
            lv[3] = 0.0f;
            sceVu0ApplyMatrix(lv, mtx, lv);
            if (((lv[0] < 0.0f) ? -lv[0] : lv[0]) < 100.0f &&
                ((lv[1] < 0.0f) ? -lv[1] : lv[1]) < 100.0f && -300.0f < lv[2] && lv[2] < 200.0f) {
                hit = 1;
            }
        } else {
            if (_DistSqGV(pos, bpos) < GOBJ_ACT(self)->enemy->bodySize * 45.0f *
                                           (GOBJ_ACT(self)->enemy->bodySize * 45.0f)) {
                hit = 1;
            }
        }
        if (GOBJ_SUB(self)->ctrl.motion == 972) {
            if (GOBJ_ACT(boyGObj)->actMode == 90 &&
                GOBJ_ACT(boyGObj)->enemy->liftedObj == (ICO_WORD)self &&
                GOBJ_ACT(self)->enemy->liftKind == 3 &&
                !(0 < GOBJ_ACT(boyGObj)->enemy->liftLevel)) {
                if (GetMotionFrameFlag1((void *)self) != 0) {
                    ACTSendMailCorrect((void *)self, 328);
                    iosOmSendMail(((void *)boyGObj), 202, self);
                }
                if (GetMotionFrameFlag2((void *)self) != 0) {
                    ACTSendMailCorrect((void *)self, 329);
                    iosOmSendMail(((void *)boyGObj), 202, self);
                }
            }
        } else {
            if (GetMotionFrameFlag1((void *)self) != 0 && hit != 0) {
                iosOmSendMail(((void *)boyGObj), 320, self);
            }
            if (GetMotionFrameFlag2((void *)self) != 0) {
                _OrientXZGV(bpos, test_CURRENTROOT(((void *)boyGObj)), test_CURRENTROOT(self));
                _ACTMotDirSmzDirect((void *)self, bpos);
            }
        }
        if (GOBJ_ACT(boyGObj)->actMode == 90 &&
            GOBJ_ACT(boyGObj)->enemy->liftedObj == ICO_ADDR(self)) {
            if (GOBJ_ACT(self)->enemy->liftKind == 3) {
                if (GOBJ_SUB(self)->ctrl.motion == 972) {
                    _ACTMotDirSmzDirect((void *)self, dir);
                    if (_AbsRotyGV(test_CURRENTORIENT(self), dir) < 5) {
                        GOBJ_ACT(self)->enemy->flags.ll |= 4LL;
                    }
                    if ((((int)(GOBJ_ACT(self)->enemy->flags.ll >> 2)) & 1) == 0) {
                        ACTGame_SetMotionPlaySpeedRatio_Reserve(self, 0.1f, 8);
                    }
                }
                if (0 < GOBJ_ACT(boyGObj)->enemy->liftLevel) {
                    ACTSendMailCorrect((void *)self, 326);
                } else {
                    ACTSendMailCorrect((void *)self, 327);
                }
            } else {
                ACTSendMailCorrect((void *)self, 324);
            }
        } else {
            ACTSendMailCorrect((void *)self, 177);
        }
        _ACTWait(1);
    }
}

void actEnemyBodylift(GObj *volatile self)
{
    if (ICO_JUN26) {
        actEnemyBodylift_jun26(self);
        return;
    }
    float dir[4];
    float pos[4];
    float bpos[4];
    float mtx[16];
    float lv[4];
    Act *sub;
    int hit;

    sub = GOBJ_ACT(self);
    hit = 0;
    GOBJ_ACT(self)->enemy->flags.ll &= ~4LL;
    _OrientXZGV(dir, PAL_NTSCAUG6JUN26(bodyliftTarget[0], boss_throw_position),
                test_CURRENTROOT(self));
    sub->after = (void *)afterEnemyBodylift;
    if (GOBJ_ACT(self)->enemy->liftKind != 3) {
        _OrientXZGV(sub->dir, test_CURRENTROOT(((void *)boyGObj)), test_CURRENTROOT(self));
        SetMotionDirection((void *)self, sub->dir);
    }
    for (;;) {
        GOBJ_ACT(self)->enemy->flags.ll &= ~4LL;
        if (GOBJ_ACT(self)->enemy->liftKind == 3) {
            if (GOBJ_ACT(boyGObj)->actMode == PAL_NTSCAUG6JUN26(94, 91)) {
                enemyBodyliftClearBoy((char *)self);
            } else {
                MoveChestForCatchBoy(self);
            }
        }
        GetSkeltonPosition(pos, self, 22);
        bpos[0] = test_CURRENTROOT(((void *)boyGObj))[0];
        bpos[1] = test_CURRENTROOT(((void *)boyGObj))[1];
        bpos[2] = test_CURRENTROOT(((void *)boyGObj))[2];
        if (GOBJ_ACT(self)->enemy->liftKind == 3) {
            sceVu0SubVector(lv, test_CURRENTROOT(((void *)boyGObj)), pos);
            GetMatrixDirectionToZ(mtx, test_CURRENTORIENT(self));
            lv[3] = 0.0f;
            sceVu0ApplyMatrix(lv, mtx, lv);
            if (((lv[0] < 0.0f) ? -lv[0] : lv[0]) < 100.0f &&
                ((lv[1] < 0.0f) ? -lv[1] : lv[1]) < 100.0f && -300.0f < lv[2] && lv[2] < 200.0f) {
                hit = 1;
            }
        } else {
            if (_DistSqGV(pos, bpos) < GOBJ_ACT(self)->enemy->bodySize * 45.0f *
                                           (GOBJ_ACT(self)->enemy->bodySize * 45.0f)) {
                hit = 1;
            }
        }
        /* a volatile read of the actor-entry home whose value nothing
           consumes: what is left of a compiled-out statement */
        (void)self;
        if (GetMotionFrameFlag1((void *)self) != 0 && hit != 0) {
            iosOmSendMail(((void *)boyGObj), PAL_NTSC_AUG6JUN26(0x170, 340, 336), self);
        }
        if (GetMotionFrameFlag2((void *)self) != 0) {
            _OrientXZGV(bpos, test_CURRENTROOT(((void *)boyGObj)), test_CURRENTROOT(self));
            _ACTMotDirSmzDirect((void *)self, bpos);
        }
        if (GOBJ_ACT(boyGObj)->actMode == PAL_NTSCAUG6JUN26(94, 91) &&
            GOBJ_ACT(boyGObj)->enemy->liftedObj == ICO_ADDR(self)) {
            if (GOBJ_ACT(self)->enemy->liftKind == 3) {
                if (0 < GOBJ_ACT(boyGObj)->enemy->liftLevel) {
                    ACTSendMailCorrect((void *)self, PAL_NTSC_AUG6JUN26(0x176, 346, 342));
                } else {
                    ACTSendMailCorrect((void *)self, PAL_NTSC_AUG6JUN26(0x177, 347, 343));
                }
            } else {
                ACTSendMailCorrect((void *)self, PAL_NTSC_AUG6JUN26(0x174, 344, 340));
            }
        } else {
            ACTSendMailCorrect((void *)self, PAL_NTSC_AUG6JUN26(0xC7, 183, 180));
        }
        _ACTWait(1);
    }
}

inline void actEnemyBodyslamFail(GObj *volatile self)
{
    iosOmSendMail(((void *)boyGObj), PAL_NTSC_AUG6_JUN26(0xE2, 210, 207, 202), self);
    while (1) {
        ACTSendMailCorrect((void *)self, PAL_NTSC_AUG6_JUN26(0xC7, 183, 180, 177));
        _ACTWait(1);
    }
}

inline void actEnemyBodyslam(GObj *volatile self)
{
    iosOmSendMail(((void *)boyGObj), GOBJ_ACT(self)->enemy->bodyslamMail, self);
    while (1) {
        ACTSendMailCorrect((void *)self, PAL_NTSC_AUG6_JUN26(0xC7, 183, 180, 177));
        _ACTWait(1);
    }
}

/* A static inline inside actEnemyPickupBegin.  A second 16-byte vector is
   declared ahead of buf; its reader is the DEBUG build's report of the girl's
   position, as in enemyKidnapCheckGirl. */
static inline int enemyPickupCheckGirl(GObj *self) /* derived name */
{
    float pos[4];
    float buf[4];
    int ang;
    int mode;

    /* yorda_safe: a shadow never grabs her */
    if (ico_opt_yorda_safe()) {
        return 0;
    }
    if (_ACTGame_SearchGObj(self, girlGObj, 170.0f, 100.0f, 45, buf) != 0) {
        ang = _RotyGV(buf, test_CURRENTORIENT((girlGObj)));
        ang = (ang < 0) ? -ang : ang;
        mode = 2;
        if (ang <= 89) {
            mode = 1;
        }
    } else {
        mode = 0;
    }
#ifdef DEBUG
    GetRootProjectionPosOfGObj(pos, (char *)((char *)girlGObj));
    scePrintf("pickup check %d girl %f %f %f\n", mode, pos[0], pos[1], pos[2]);
#endif
    return mode;
}

static void actEnemyPickupBegin_ntsc(GObj *volatile self)
{
    float *dir = (float *)GOBJ_ACT(self)->dir;
    float *girl = test_CURRENTROOT((girlGObj));
    float *me = test_CURRENTROOT(self);
    int mode;

    _OrientXZGV(dir, girl, me);
    SetMotionDirection((void *)self, dir);
    while (1) {
        /* PC port: the file-scope helper, the 2001 builds' nested one's body (clang has no
           nested functions) */
        mode = enemyPickupCheckGirl(self);
        if (mode < 3 && mode != 0) {
            if (actEnemyForceSwitchToCarry((void *)self) != 0) {
                ACTGame_InsertCamera_GirlIsPinch();
                while (1) {
                    ACTSendMailCorrect((void *)self, 337);
                    _ACTWait(1);
                }
            }
        }
        ACTSendMailCorrect((void *)self, 338);
        _ACTWait(1);
    }
}

static void actEnemyPickupBegin_aug6jun26(GObj *volatile self)
{
    float *dir = (float *)GOBJ_ACT(self)->dir;
    float *girl = test_CURRENTROOT((girlGObj));
    float *me = test_CURRENTROOT(self);
    int mode;

    _OrientXZGV(dir, girl, me);
    SetMotionDirection((void *)self, dir);
    while (1) {
        /* PC port: the file-scope helper, the 2001 builds' nested one's body (clang has no
           nested functions) */
        mode = enemyPickupCheckGirl(self);
        if (mode < 3 && mode != 0) {
            if (actEnemyForceSwitchToCarry((void *)self) != 0) {
                ACTGame_InsertCamera_GirlIsPinch();
                while (1) {
                    ACTSendMailCorrect((void *)self, PAL_JUN26(333, 317));
                    _ACTWait(1);
                }
            }
        }
        ACTSendMailCorrect((void *)self, PAL_JUN26(334, 318));
        _ACTWait(1);
    }
}

void actEnemyPickupBegin(GObj *volatile self)
{
    if (ICO_NTSC) {
        actEnemyPickupBegin_ntsc(self);
        return;
    }
    if (ICO_AUG6JUN26) {
        actEnemyPickupBegin_aug6jun26(self);
        return;
    }
    float *dir = (float *)GOBJ_ACT(self)->dir;
    float *girl = test_CURRENTROOT((girlGObj));
    float *me = test_CURRENTROOT(self);
    int mode;

    _OrientXZGV(dir, girl, me);
    SetMotionDirection((void *)self, dir);
    while (1) {
        mode = enemyPickupCheckGirl(self);
        if (mode < 3 && mode != 0) {
            if (actEnemyForceSwitchToCarry((void *)self) != 0) {
                ACTGame_InsertCamera_GirlIsPinch();
                while (1) {
                    ACTSendMailCorrect((void *)self, 0x16D);
                    _ACTWait(1);
                }
            }
        }
        ACTSendMailCorrect((void *)self, 0x16E);
        _ACTWait(1);
    }
}

inline void actEnemyCarry(GObj *volatile self)
{
    debug_assert("src/enemy_act.c", PAL_JPNKORCNCHN_NTSC_AUG6_JUN26(0xB75, 2930, 2803, 2763, 2542));
    __assert("src/enemy_act.c", PAL_JPNKORCNCHN_NTSC_AUG6_JUN26(0xB75, 2930, 2803, 2763, 2542),
             "0");
}

inline int EnemyBrainStatus_Boy(GObj *self)
{
    return GOBJ_ACT(self)->brainAim == 2;
}

inline int EnemyBrainStatus_Girl(GObj *self)
{
    return GOBJ_ACT(self)->brainAim == 1;
}

/* a static inline */
static inline int getEnemyBrainMes(char *self, ICO_WORD_PTR(GObj *) * data) /* derived name */
{
    EBSlot *t = eBrainGetTarget((GObj *)self);

    if (t == 0) {
        *data = 0;
        return 0;
    }
    *data = ICO_ADDR(t->target);
    return t->status;
}

static void CheckEnemyBrainMode_jun26(char *self, int *outMode, ICO_WORD_PTR(GObj *) * outData)
{
    char *sub = ICO_RAW(char *, self, 0x164, (char *)GOBJ_ACT(self));
    int mode;

    *outData = 0;
    if (((Act *)sub)->carried != 0 && motionKind[GOBJ_SUB(self)->ctrl.motion].word100 == 0) {
        *outMode = -1;
        return;
    }
    if (((((Act *)sub)->flags18.ll >> 43) & 1) == 0) {
        *outMode = -1;
        return;
    }
    if (actEnemyFlagCheckActive((GObj *)self) == 0) {
        *outMode = -1;
        return;
    }
    switch (*(unsigned int *)&((Act *)sub)->actMode) {
    case 19:
    case 20:
    case 21:
    case 22:
    case 109:
    case 110:
        *outMode = -1;
        return;
    }
    if (((((Act *)sub)->flags20.ll >> 32) & 1) == 0) {
        goto no_bit;
    }
    ((Act *)sub)->flags20.ll &= ~(1ULL << 32);
    mode = -2;
    goto store;
no_bit:
    mode = getEnemyBrainMes(self, outData);
store:
    *outMode = mode;
}

static void CheckEnemyBrainMode_ntscaug6(char *self, int *outMode, ICO_WORD_PTR(GObj *) * outData)
{
    char *sub = ICO_RAW(char *, self, 0x164, (char *)GOBJ_ACT(self));
    int mode;

    *outData = 0;
    if (((Act *)sub)->carried != 0 && motionKind[GOBJ_SUB(self)->ctrl.motion].word100 == 0) {
        *outMode = -1;
        return;
    }
    if (((((Act *)sub)->flags18.ll >> 44) & 1) == 0) {
        *outMode = -1;
        return;
    }
    if (actEnemyFlagCheckActive((GObj *)self) == 0) {
        *outMode = -1;
        return;
    }
    switch (*(unsigned int *)&((Act *)sub)->actMode) {
    case 7:
    case 19:
    case 20:
    case 21:
    case 22:
    case 110:
    case 111:
        *outMode = -1;
        return;
    }
    if (((((Act *)sub)->flags20.ll >> 32) & 1) == 0) {
        goto no_bit;
    }
    ((Act *)sub)->flags20.ll &= ~(1ULL << 32);
    mode = -2;
    goto store;
no_bit:
    mode = getEnemyBrainMes(self, outData);
store:
    *outMode = mode;
}

static void CheckEnemyBrainMode(char *self, int *outMode, ICO_WORD_PTR(GObj *) * outData)
{
    if (ICO_JUN26) {
        CheckEnemyBrainMode_jun26(self, outMode, outData);
        return;
    }
    if (ICO_NTSCAUG6) {
        CheckEnemyBrainMode_ntscaug6(self, outMode, outData);
        return;
    }
    char *sub = ICO_RAW(char *, self, 0x164, (char *)GOBJ_ACT(self));
    int mode;

    *outData = 0;
    if (((Act *)sub)->carried != 0 && motionKind[GOBJ_SUB(self)->ctrl.motion].word100 == 0) {
        *outMode = -1;
        return;
    }
    if (((((Act *)sub)->flags18.ll >> 49) & 1) == 0) {
        *outMode = -1;
        return;
    }
    if (actEnemyFlagCheckActive((GObj *)self) == 0) {
        *outMode = -1;
        return;
    }
    switch (*(unsigned int *)&((Act *)sub)->actMode) {
    case 7:
    case 19:
    case 20:
    case 21:
    case 22:
    case 114:
    case 115:
        *outMode = -1;
        return;
    case 103:
        if ((char *)girlGObj == 0) {
            *outMode = -1;
            return;
        }
        if (GOBJ_ACT(girlGObj)->actMode != 0x6F) {
            *outMode = -1;
            return;
        }
        if ((char *)GOBJ_ACT(girlGObj)->carrier != self) {
            *outMode = -1;
            return;
        }
        break;
    }
    if (((((Act *)sub)->flags20.ll >> 34) & 1) == 0) {
        goto no_bit;
    }
    ((Act *)sub)->flags20.ll &= ~(1ULL << 34);
    mode = -2;
    goto store;
no_bit:
    mode = getEnemyBrainMes(self, outData);
store:
    *outMode = mode;
}

inline void _BrainMode_SetDirect(GObj *self, int mode, BrainModeTarget *tgt)
{
    GOBJ_ACT(self)->enemy->reqMode = mode;
    if (tgt != 0) {
        GOBJ_ACT(self)->enemy->flags.w.reqTarget = *tgt;
    } else {
        GOBJ_ACT(self)->enemy->flags.w.reqTarget = brainTargetNone;
    }
}

/* A static inline between _BrainMode_SetDirect and subEnemyBrainMain. */
static inline void _BrainMode_Set(GObj *self, int mode, BrainModeTarget *tgt) /* derived name */
{
    if (brainModeTable[mode].pri < brainModeTable[GOBJ_ACT(self)->enemy->reqMode].pri) {
        return;
    }
    _BrainMode_SetDirect(self, mode, tgt);
}

static void BrainMode_Requset(void *self, int req, ICO_WORD_PTR(GObj *) arg)
{
    switch (req) {
    case 0:
        _BrainMode_Set(self, 1, 0);
        break;
    case -2:
        _BrainMode_Set(self, 1, 0);
        break;
    case 1:
        _BrainMode_Set(self, 3, 0);
        break;
    case 2:
        _BrainMode_Set(self, 4, 0);
        break;
    case 3:
        _BrainMode_Set(self, 6, 0);
        break;
    case -3:
    case -1:
    case 7:
        _BrainMode_Set(self, 13, 0);
        break;
    case 5:
        _BrainMode_Set(self, 7, (BrainModeTarget *)&arg);
        break;
    case 4:
    case 6:
        _BrainMode_Set(self, 5, (BrainModeTarget *)&arg);
        break;
    case 8:
        _BrainMode_SetDirect(self, 2, (BrainModeTarget *)&arg);
        break;
    default:
        debug_StdPrintfDummy("undefined mode [%d]\n", req);
        debug_assert("src/enemy_act.c", LN(3102, 3099, 3099, 3102, 3102, 3102, 3099, 3099));
        __assert("src/enemy_act.c", LN(3102, 3099, 3099, 3102, 3102, 3102, 3099, 3099), "0");
        break;
    }
}

static void subEnemyBrainMain_ntsc(GObj *volatile self)
{
    Act *sub = GOBJ_ACT(self);
    int mode;
    ICO_WORD_PTR(GObj *) data;
    int i;

    GOBJ_ACT(self)->enemy->reqMode = GOBJ_ACT(self)->enemy->mode = 0;
    GOBJ_ACT(self)->enemy->waitCount = 2;
    _ACTWait(1);
    _ACTWait(1);
    _ACTWait(1);
    switch (sub->brainStatus) {
    case 4:
        if ((char *)girlGObj != 0) {
            eBrainSendMes(self, 9);
            i = 0;
            eBrainSendMes(self, 7);
            actEnemyForceSwitchToCarry((void *)self);
            for (; i < 5; i++) {
                if (sub->actMode == 5) {
                    sub->motReq = SetMotionRequest(self, 233, sub->env.motOriReq);
                } else {
                    sub->motReq = SetMotionRequest(self, 231, sub->env.motOriReq);
                }
                if (((struct MotCtrl *)sub->motReq)->shifted != 0) {
                    break;
                }
                _ACTWait(1);
            }
            if (gflagChk(360) != 0) {
                sub->motReq = SetMotionRequest(self, 232, sub->env.motOriReq);
            }
        }
        break;
    case 1:
        if ((char *)girlGObj != 0 &&
            ACTCheckViewCl((void *)self, (char *)girlGObj, test_CURRENTROOT((girlGObj)), 0x168,
                           3.40282347e+38f /* FLT_MAX */) != 0) {
            eBrainSendMes(self, 2);
        } else {
            eBrainSendMes(self, 1);
        }
        break;
    case 2:
        if ((char *)girlGObj != 0) {
            eBrainSendMes(self, 2);
        }
        break;
    case 5:
        eBrainSendMes(self, 3);
        break;
    }
    while (1) {
        if ((char *)girlGObj != 0 && GOBJ_ACT(girlGObj)->actMode == 107 &&
            GOBJ_ACT(girlGObj)->carrier == self && EA_CHKBIT(GOBJ_WORK(self)->enemyFlags, 0)) {
            ACTSendMailCorrect((void *)self, 30);
            ACTSendMailCorrect((void *)self, 29);
        }
        CheckEnemyBrainMode((char *)self, &mode, &data);
        BrainMode_Requset(self, mode, data);
        if (GOBJ_ACT(self)->enemy->reqMode != GOBJ_ACT(self)->enemy->mode ||
            (((int)(sub->flags20.ll >> 0)) & 1) != 0) {
            sub->flags20.ll &= ~1LL;
            GOBJ_ACT(self)->enemy->mode = GOBJ_ACT(self)->enemy->reqMode;
            GOBJ_ACT(self)->enemy->target = GOBJ_ACT(self)->enemy->flags.w.reqTarget.gobj;
            sub->brainTarget = (GObj *)GOBJ_ACT(self)->enemy->target;
            sub->brainAim = brainModeTable[GOBJ_ACT(self)->enemy->mode].aim;
            sub->infoPos = brainModeTable[GOBJ_ACT(self)->enemy->mode].infoPos;
            if (sub->infoPos == 4) {
                gamesysObjInfoPosSetStage(self, 4, 0, stage_no);
            }
            actChangeActBrain(isysCurrentGObj,
                              (void *)brainModeTable[GOBJ_ACT(self)->enemy->mode].brain,
                              &sub->brainProc);
        }
        if (sub->carried != 0) {
            _ACTCharStatus_Set((void *)self, 14, -1.0f, 0);
        }
        if (GOBJ_ACT(self)->enemy->waitCount != 0) {
            GOBJ_ACT(self)->enemy->waitCount -= 1;
        }
        if (((int)(sub->flags18.ll >> 61)) & 1) {
            char *g = *(char **)(char *)sub;

            if (sub->actMode != 100) {
                SetEnemyStonizedVisual((void *)self);
            }
            sub->flags20.ll |= 0x400LL;
            sub->stick.mag = 0;
            ((int *)sub->dir)[0] = 0;
            ((int *)sub->dir)[1] = 0;
            ((int *)sub->dir)[2] = 0;
            sub->stick.y = 127;
            sub->stick.x = 127;
            isysGObjProcPause(g);
            while (1) {
                _ACTWait(1);
            }
        }
        if (brainModeTable[GOBJ_ACT(self)->enemy->mode].stoppable != 0 &&
            (((int)(sub->flags18.ll >> 60)) & 1)) {
            char *g = *(char **)(char *)sub;

            isysGObjProcPause(g);
            sub->flags20.ll |= 0x400LL;
            sub->stick.mag = 0;
            ((int *)sub->dir)[0] = 0;
            ((int *)sub->dir)[1] = 0;
            ((int *)sub->dir)[2] = 0;
            sub->stick.y = 127;
            sub->stick.x = 127;
            while (1) {
                if ((char *)girlGObj == 0 || GOBJ_ACT(girlGObj)->actMode != 107 ||
                    GOBJ_ACT(girlGObj)->carrier != self) {
                    if (actModeTbl[GOBJ_ACT(self)->actMode].stopMail) {
                        ACTSendMailCorrect((void *)self, 242);
                    }
                }
                if (((int)(sub->flags18.ll >> 59)) & 1) {
                    isysGObjProcActive(g);
                    sub->flags20.ll &= ~0x400LL;
                    break;
                }
                _ACTWait(1);
            }
        }
        BossEnemyFunc((void *)self);
        _ACTWait(1);
    }
}

static void subEnemyBrainMain_jun26(GObj *volatile self)
{
    Act *sub = GOBJ_ACT(self);
    int mode;
    ICO_WORD_PTR(GObj *) data;

    GOBJ_ACT(self)->enemy->reqMode = GOBJ_ACT(self)->enemy->mode = 0;
    GOBJ_ACT(self)->enemy->waitCount = 2;
    _ACTWait(1);
    _ACTWait(1);
    _ACTWait(1);
    switch (sub->brainStatus) {
    case 4:
        if ((char *)girlGObj != 0) {
            eBrainSendMes(self, 9);
            eBrainSendMes(self, 7);
            sub->motReq = SetMotionRequest(self, 219, sub->env.motOriReq);
            actEnemyForceSwitchToCarry((void *)self);
            if (gflagChk(342) != 0) {
                sub->motReq = SetMotionRequest(self, 220, sub->env.motOriReq);
            }
        }
        break;
    case 1:
        if ((char *)girlGObj != 0 &&
            ACTCheckViewCl((void *)self, (char *)girlGObj, test_CURRENTROOT((girlGObj)), 360,
                           3.40282347e+38f /* FLT_MAX */) != 0) {
            eBrainSendMes(self, 2);
        } else {
            eBrainSendMes(self, 1);
        }
        break;
    case 2:
        if ((char *)girlGObj != 0) {
            eBrainSendMes(self, 2);
        }
        break;
    case 5:
        eBrainSendMes(self, 3);
        break;
    }
    while (1) {
        CheckEnemyBrainMode((char *)self, &mode, &data);
        BrainMode_Requset(self, mode, data);
        if (GOBJ_ACT(self)->enemy->reqMode != GOBJ_ACT(self)->enemy->mode ||
            (((int)(sub->flags18.ll >> 61)) & 1) != 0) {
            sub->flags18.ll &= ~(1LL << 61);
            GOBJ_ACT(self)->enemy->mode = GOBJ_ACT(self)->enemy->reqMode;
            GOBJ_ACT(self)->enemy->target = GOBJ_ACT(self)->enemy->flags.w.reqTarget.gobj;
            sub->brainTarget = (GObj *)GOBJ_ACT(self)->enemy->target;
            sub->brainAim = brainModeTable[GOBJ_ACT(self)->enemy->mode].aim;
            sub->infoPos = brainModeTable[GOBJ_ACT(self)->enemy->mode].infoPos;
            if (sub->infoPos == 4) {
                gamesysObjInfoPosSetStage(self, 4, 0, stage_no);
            }
            actChangeActBrain(isysCurrentGObj,
                              (void *)brainModeTable[GOBJ_ACT(self)->enemy->mode].brain,
                              &sub->brainProc);
        }
        if (sub->carried != 0) {
            _ACTCharStatus_Set((void *)self, 12, -1.0f, 0);
        }
        if (GOBJ_ACT(self)->enemy->waitCount != 0) {
            GOBJ_ACT(self)->enemy->waitCount -= 1;
        }
        if (brainModeTable[GOBJ_ACT(self)->enemy->mode].stoppable != 0 &&
            (((int)(sub->flags18.ll >> 58)) & 1)) {
            char *g = *(char **)(char *)sub;

            isysGObjProcPause(g);
            sub->flags20.ll |= 32LL;
            sub->stick.mag = 0;
            ((int *)sub->dir)[0] = 0;
            ((int *)sub->dir)[1] = 0;
            ((int *)sub->dir)[2] = 0;
            sub->stick.y = 127;
            sub->stick.x = 127;
            while (1) {
                if (((int)(sub->flags18.ll >> 57)) & 1) {
                    isysGObjProcActive(g);
                    sub->flags20.ll &= ~32LL;
                    break;
                }
                _ACTWait(1);
            }
        }
        _ACTWait(1);
    }
}

static void subEnemyBrainMain_aug6(GObj *volatile self)
{
    Act *sub = GOBJ_ACT(self);
    int mode;
    ICO_WORD_PTR(GObj *) data;
    int i;

    GOBJ_ACT(self)->enemy->reqMode = GOBJ_ACT(self)->enemy->mode = 0;
    GOBJ_ACT(self)->enemy->waitCount = 2;
    _ACTWait(1);
    _ACTWait(1);
    _ACTWait(1);
    switch (sub->brainStatus) {
    case 4:
        if ((char *)girlGObj != 0) {
            eBrainSendMes(self, 9);
            i = 0;
            eBrainSendMes(self, 7);
            actEnemyForceSwitchToCarry((void *)self);
            for (; i < 5; i++) {
                if (sub->actMode == 5) {
                    sub->motReq = SetMotionRequest(self, 231, sub->env.motOriReq);
                } else {
                    sub->motReq = SetMotionRequest(self, 229, sub->env.motOriReq);
                }
                if (((struct MotCtrl *)sub->motReq)->shifted != 0) {
                    break;
                }
                _ACTWait(1);
            }
            if (gflagChk(359) != 0) {
                sub->motReq = SetMotionRequest(self, 230, sub->env.motOriReq);
            }
        }
        break;
    case 1:
        if ((char *)girlGObj != 0 &&
            ACTCheckViewCl((void *)self, (char *)girlGObj, test_CURRENTROOT((girlGObj)), 0x168,
                           3.40282347e+38f /* FLT_MAX */) != 0) {
            eBrainSendMes(self, 2);
        } else {
            eBrainSendMes(self, 1);
        }
        break;
    case 2:
        if ((char *)girlGObj != 0) {
            eBrainSendMes(self, 2);
        }
        break;
    case 5:
        eBrainSendMes(self, 3);
        break;
    }
    while (1) {
        if ((char *)girlGObj != 0 && GOBJ_ACT(girlGObj)->actMode == 107 &&
            GOBJ_ACT(girlGObj)->carrier == self && EA_CHKBIT(GOBJ_WORK(self)->enemyFlags, 0)) {
            ACTSendMailCorrect((void *)self, 30);
            ACTSendMailCorrect((void *)self, 29);
        }
        CheckEnemyBrainMode((char *)self, &mode, &data);
        BrainMode_Requset(self, mode, data);
        if (GOBJ_ACT(self)->enemy->reqMode != GOBJ_ACT(self)->enemy->mode ||
            (((int)(sub->flags18.ll >> 63)) & 1) != 0) {
            sub->flags18.ll &= ~(1LL << 63);
            GOBJ_ACT(self)->enemy->mode = GOBJ_ACT(self)->enemy->reqMode;
            GOBJ_ACT(self)->enemy->target = GOBJ_ACT(self)->enemy->flags.w.reqTarget.gobj;
            sub->brainTarget = (GObj *)GOBJ_ACT(self)->enemy->target;
            sub->brainAim = brainModeTable[GOBJ_ACT(self)->enemy->mode].aim;
            sub->infoPos = brainModeTable[GOBJ_ACT(self)->enemy->mode].infoPos;
            if (sub->infoPos == 4) {
                gamesysObjInfoPosSetStage(self, 4, 0, stage_no);
            }
            actChangeActBrain(isysCurrentGObj,
                              (void *)brainModeTable[GOBJ_ACT(self)->enemy->mode].brain,
                              &sub->brainProc);
        }
        if (sub->carried != 0) {
            _ACTCharStatus_Set((void *)self, 14, -1.0f, 0);
        }
        if (GOBJ_ACT(self)->enemy->waitCount != 0) {
            GOBJ_ACT(self)->enemy->waitCount -= 1;
        }
        if (((int)(sub->flags18.ll >> 60)) & 1) {
            char *g = *(char **)(char *)sub;

            if (sub->actMode != 100) {
                SetEnemyStonizedVisual((void *)self);
            }
            sub->flags20.ll |= 128LL;
            sub->stick.mag = 0;
            ((int *)sub->dir)[0] = 0;
            ((int *)sub->dir)[1] = 0;
            ((int *)sub->dir)[2] = 0;
            sub->stick.y = 127;
            sub->stick.x = 127;
            isysGObjProcPause(g);
            while (1) {
                _ACTWait(1);
            }
        }
        if (brainModeTable[GOBJ_ACT(self)->enemy->mode].stoppable != 0 &&
            (((int)(sub->flags18.ll >> 59)) & 1)) {
            char *g = *(char **)(char *)sub;

            isysGObjProcPause(g);
            sub->flags20.ll |= 128LL;
            sub->stick.mag = 0;
            ((int *)sub->dir)[0] = 0;
            ((int *)sub->dir)[1] = 0;
            ((int *)sub->dir)[2] = 0;
            sub->stick.y = 127;
            sub->stick.x = 127;
            while (1) {
                if (((int)(sub->flags18.ll >> 58)) & 1) {
                    isysGObjProcActive(g);
                    sub->flags20.ll &= ~128LL;
                    break;
                }
                _ACTWait(1);
            }
        }
        BossEnemyFunc((void *)self);
        _ACTWait(1);
    }
}

void subEnemyBrainMain(GObj *volatile self)
{
    if (ICO_JUN26) {
        subEnemyBrainMain_jun26(self);
        return;
    }
    if (ICO_NTSC) {
        subEnemyBrainMain_ntsc(self);
        return;
    }
    if (ICO_AUG6) {
        subEnemyBrainMain_aug6(self);
        return;
    }
    Act *sub = GOBJ_ACT(self);
    int mode;
    ICO_WORD_PTR(GObj *) data;
    int i;

    GOBJ_ACT(self)->enemy->reqMode = GOBJ_ACT(self)->enemy->mode = 0;
    GOBJ_ACT(self)->enemy->waitCount = 2;
    _ACTWait(1);
    _ACTWait(1);
    _ACTWait(1);
    switch (sub->brainStatus) {
    case 4:
        if ((char *)girlGObj != 0) {
            eBrainSendMes(self, 9);
            i = 0;
            eBrainSendMes(self, 7);
            actEnemyForceSwitchToCarry((void *)self);
            for (; i < 5; i++) {
                if (sub->actMode == 5) {
                    ACTReserveTarget(girlGObj, (void *)self, 0xFF);
                    sub->motReq = SetMotionRequest(self, 0x109, sub->env.motOriReq);
                } else {
                    sub->motReq = SetMotionRequest(self, 0x107, sub->env.motOriReq);
                }
                if (((struct MotCtrl *)sub->motReq)->shifted != 0) {
                    break;
                }
                _ACTWait(1);
            }
            if (gflagChk(0x189) != 0) {
                sub->motReq = SetMotionRequest(self, 0x108, sub->env.motOriReq);
            }
        }
        break;
    case 1:
        if ((char *)girlGObj != 0 &&
            ACTCheckViewCl((void *)self, (char *)girlGObj, test_CURRENTROOT((girlGObj)), 0x168,
                           3.40282347e+38f /* FLT_MAX */) != 0) {
            eBrainSendMes(self, 2);
        } else {
            eBrainSendMes(self, 1);
        }
        break;
    case 2:
        if ((char *)girlGObj != 0) {
            eBrainSendMes(self, 2);
        }
        break;
    case 5:
        eBrainSendMes(self, 3);
        break;
    }
    while (1) {
        if ((char *)girlGObj != 0 && GOBJ_ACT(girlGObj)->actMode == 0x6F &&
            GOBJ_ACT(girlGObj)->carrier == self && EA_CHKBIT(GOBJ_WORK(self)->enemyFlags, 0)) {
            ACTSendMailCorrect((void *)self, 0x1E);
            ACTSendMailCorrect((void *)self, 0x1D);
        }
        CheckEnemyBrainMode((char *)self, &mode, &data);
        BrainMode_Requset(self, mode, data);
        if (GOBJ_ACT(self)->enemy->reqMode != GOBJ_ACT(self)->enemy->mode ||
            (((int)(sub->flags20.ll >> 9)) & 1) != 0) {
            sub->flags20.ll &= ~0x200LL;
            GOBJ_ACT(self)->enemy->mode = GOBJ_ACT(self)->enemy->reqMode;
            GOBJ_ACT(self)->enemy->target = GOBJ_ACT(self)->enemy->flags.w.reqTarget.gobj;
            sub->brainTarget = (GObj *)GOBJ_ACT(self)->enemy->target;
            sub->brainAim = brainModeTable[GOBJ_ACT(self)->enemy->mode].aim;
            sub->infoPos = brainModeTable[GOBJ_ACT(self)->enemy->mode].infoPos;
            if (sub->infoPos == 4) {
                gamesysObjInfoPosSetStage(self, 4, 0, stage_no);
            }
            actChangeActBrain(isysCurrentGObj,
                              (void *)brainModeTable[GOBJ_ACT(self)->enemy->mode].brain,
                              &sub->brainProc);
        }
        if (sub->carried != 0) {
            _ACTCharStatus_Set((void *)self, 0x10, -1.0f, 0);
        }
        if (GOBJ_ACT(self)->enemy->waitCount != 0) {
            GOBJ_ACT(self)->enemy->waitCount -= 1;
        }
        if ((((int)((long long)sub->flags20.ll >> 6)) & 1) != 0) {
            char *g = *(char **)(char *)sub;

            if (sub->actMode != 0x67) {
                SetEnemyStonizedVisual((void *)self);
            }
            sub->flags20.ll |= 0x200000LL;
            sub->stick.mag = 0;
            ((int *)sub->dir)[0] = 0;
            ((int *)sub->dir)[1] = 0;
            ((int *)sub->dir)[2] = 0;
            sub->stick.y = 127;
            sub->stick.x = 127;
            isysGObjProcPause(g);
            while (1) {
                _ACTWait(1);
            }
        }
        if (brainModeTable[GOBJ_ACT(self)->enemy->mode].stoppable != 0 &&
            (((int)((long long)sub->flags20.ll >> 5)) & 1) != 0) {
            char *g = *(char **)(char *)sub;

            isysGObjProcPause(g);
            sub->flags20.ll |= 0x200000LL;
            sub->stick.mag = 0;
            ((int *)sub->dir)[0] = 0;
            ((int *)sub->dir)[1] = 0;
            ((int *)sub->dir)[2] = 0;
            sub->stick.y = 127;
            sub->stick.x = 127;
            while (1) {
                if ((char *)girlGObj == 0 || GOBJ_ACT(girlGObj)->actMode != 0x6F ||
                    GOBJ_ACT(girlGObj)->carrier != self) {
                    if (actModeTbl[GOBJ_ACT(self)->actMode].bit5) {
                        ACTSendMailCorrect((void *)self, 0x102);
                    }
                }
                if ((((int)((long long)sub->flags20.ll >> 4)) & 1) != 0) {
                    isysGObjProcActive(g);
                    sub->flags20.ll &= ~0x200000LL;
                    break;
                }
                _ACTWait(1);
            }
        }
        BossEnemyFunc((void *)self);
        _ACTWait(1);
    }
}

static inline void afterCommonCarry_jun26(GObj *volatile self)
{
    Act *sub = GOBJ_ACT(self);
    iosOmSendMail(sub->carried, 46, self);
    GOBJ_SUB(sub->carried)->disp = 1;
    ACTGameCollisionOn((void *)sub->carried);
    gflagOff(342);
    sub->carried = 0;
    if (sub->actMode == 5) {
        eBrainSendMes(self, 4);
    }
}

inline void afterCommonCarry(GObj *volatile self)
{
    if (ICO_JUN26) {
        afterCommonCarry_jun26(self);
        return;
    }
    Act *sub = GOBJ_ACT(self);
    GObj *girl = girlGObj;
    GObj *obj = self;
    sub->carried = girl;
    if (ICO_NTSC) {
        iosOmSendMail(girl, 48, obj);
        GOBJ_SUB(sub->carried)->disp = 1;
        ACTGameCollisionOn((void *)sub->carried);
        gflagOff(360);
    } else if (ICO_AUG6JUN26) {
        iosOmSendMail(girl, 47, obj);
        GOBJ_SUB(sub->carried)->disp = 1;
        ACTGameCollisionOn((void *)sub->carried);
        gflagOff(359);
    } else {
        iosOmSendMail(girl, 0x30, obj);
    }
    sub->carried = 0;
    if (sub->actMode == 5) {
        eBrainSendMes(self, 4);
    }
}

inline void funcEnemyCarryFail(GObj *self)
{
    GOBJ_ACT(self)->flags20.ll |= (PAL_NTSCAUG6JUN26(1ULL << 34, 1ULL << 32));
}

inline void subEnemyBrain_Idle(GObj *volatile self)
{
    Act *sub = GOBJ_ACT(self);
    sub->stick.mag = 0;
    ((int *)sub->dir)[0] = 0;
    ((int *)sub->dir)[1] = 0;
    ((int *)sub->dir)[2] = 0;
    while (1) {
        if (GOBJ_ACT(self)->enemy->target == ICO_ADDR(boyGObj)) {
            _DoAwait(self);
        }
        _ACTWait(1);
    }
}

inline void subEnemyBrain_Await(GObj *volatile self)
{
    Act *sub = GOBJ_ACT(self);
    sub->stick.mag = 0;
    ((int *)sub->dir)[0] = 0;
    ((int *)sub->dir)[1] = 0;
    ((int *)sub->dir)[2] = 0;
    if ((void *)boyGObj != 0) {
        _ApproachTarget(self, (void *)boyGObj, (char *)sub->dir, 0,
                        (float)((int)(_GetRandom() * 10.0f) % 200 + 300), 0);
    }
    sub->stick.mag = 0;
    ((int *)sub->dir)[0] = 0;
    ((int *)sub->dir)[1] = 0;
    ((int *)sub->dir)[2] = 0;
    while (1) {
        _DoAwait(self);
        _ACTWait(1);
    }
}

static inline void subEnemyBrain_FindGirl_jun26(GObj *volatile self)
{
    Act *sub = GOBJ_ACT(self);
    int i;

    for (i = 0; i < (60 - systemStatus[0] * 10) / systemStatus[1] / 2; i++) {
        ICO_RAW(int, sub, 0x34C, ((int *)&sub->stick)[5]) = 0;
        ((int *)sub->dir)[0] = 0;
        ICO_RAW(int, sub, 0x124, ((int *)sub->dir)[1]) = 0;
        ((int *)sub->dir)[2] = 0;
        ACTSendMailCorrect((void *)self, 206);
        if (sub->actMode == 70) {
            break;
        }
        _ACTWait(1);
    }
    for (i = 0; i < (60 - systemStatus[0] * 10) / systemStatus[1] * 250 / 60; i++) {
        _DoAwait(self);
        _ACTWait(1);
    }
    eBrainSendMes(self, 1);
    _ACTWait(0);
}

inline void subEnemyBrain_FindGirl(GObj *volatile self)
{
    if (ICO_JUN26) {
        subEnemyBrain_FindGirl_jun26(self);
        return;
    }
    Act *sub = GOBJ_ACT(self);
    int i;

    for (i = 0; i < (60 - systemStatus[0] * 10) / systemStatus[1] / 2; i++) {
        ICO_RAW(int, sub, 0x34C, ((int *)&sub->stick)[5]) = 0;
        ((int *)sub->dir)[0] = 0;
        ICO_RAW(int, sub, 0x124, ((int *)sub->dir)[1]) = 0;
        ((int *)sub->dir)[2] = 0;
        ACTSendMailCorrect((void *)self, PAL_NTSC_AUG6JUN26(0xE6, 214, 211));
        if (sub->actMode == PAL_NTSCAUG6JUN26(0x47, 71)) {
            break;
        }
        _ACTWait(1);
    }
    for (i = 0; i < (60 - systemStatus[0] * 10) / systemStatus[1] * 250 / 60; i++) {
        _DoAwait(self);
        _ACTWait(1);
    }
    eBrainSendMes(self, 1);
    _ACTWait(0);
}

static inline void subEnemyBrain_ToGenerator_ntsc(GObj *self)
{
    /* The actor handle is kept in a `volatile` local: this brain thread is
       resumed by the actor scheduler at every _ACTWait, so the frame slot,
       not a register, is the live copy of the handle. */
    GObj *volatile gobj = self;
    Act *sub = GOBJ_ACT(gobj);
    GObj *target = sub->brainTarget;

    GOBJ_WORK(gobj)->genTarget = target;
    if ((unsigned char)_ApproachTarget(gobj, target, (char *)sub->dir, 0, 50.0f,
                                       *(unsigned char *)&GOBJ_ACT(gobj)->enemy->waitCount) == 0) {
        debug_StdPrintfDummy("to generator way error!");
        sub->stick.mag = 0;
        ((int *)sub->dir)[0] = 0;
        ((int *)sub->dir)[1] = 0;
        ((int *)sub->dir)[2] = 0;
        _ACTWait(30);
        ACTSendMailCorrect((void *)gobj, 240);
        _ACTWait(0);
    }
    while (1) {
        ACTSendMailCorrect((void *)gobj, 330);
        _ACTWait(1);
    }
}

static inline void subEnemyBrain_ToGenerator_aug6jun26(GObj *self)
{
    /* The actor handle is kept in a `volatile` local: this brain thread is
       resumed by the actor scheduler at every _ACTWait, so the frame slot,
       not a register, is the live copy of the handle. */
    GObj *volatile gobj = self;
    Act *sub = GOBJ_ACT(gobj);
    GObj *target = sub->brainTarget;

    GOBJ_WORK(gobj)->genTarget = target;
    if ((unsigned char)_ApproachTarget(gobj, target, (char *)sub->dir, 0, 50.0f,
                                       *(unsigned char *)&GOBJ_ACT(gobj)->enemy->waitCount) == 0) {
        debug_StdPrintfDummy("to generator way error!");
        sub->stick.mag = 0;
        ((int *)sub->dir)[0] = 0;
        ((int *)sub->dir)[1] = 0;
        ((int *)sub->dir)[2] = 0;
        _ACTWait(30);
        ACTSendMailCorrect((void *)gobj, PAL_JUN26(237, 232));
        _ACTWait(0);
    }
    while (1) {
        ACTSendMailCorrect((void *)gobj, PAL_JUN26(326, 315));
        _ACTWait(1);
    }
}

void subEnemyBrain_ToGenerator(GObj *self)
{
    if (ICO_NTSC) {
        subEnemyBrain_ToGenerator_ntsc(self);
        return;
    }
    if (ICO_AUG6JUN26) {
        subEnemyBrain_ToGenerator_aug6jun26(self);
        return;
    }
    /* The actor handle is kept in a `volatile` local: this brain thread is
       resumed by the actor scheduler at every _ACTWait, so the frame slot,
       not a register, is the live copy of the handle. */
    GObj *volatile gobj = self;
    Act *sub = GOBJ_ACT(gobj);
    GObj *target = sub->brainTarget;

    GOBJ_WORK(gobj)->genTarget = target;
    SetKidnapInfo(-1, -1);
    if (GOBJ_WORK(gobj)->basePosSet != 0) {
        float best = 0.0f;
        GObj *g;

        for (g = isysGObjSearchFromObjKindID_begin(33); g != 0;
             g = isysGObjSearchFromObjKindID_next(g)) {
            if (IsOpenGenerator(g) != 0) {
                float d;

                d = _DistSqGV(GOBJ_WORK(gobj)->basePos, test_CURRENTROOT(g));
                if (best < d) {
                    best = d;
                    GOBJ_WORK(gobj)->genTarget = g;
                    sub->brainTarget = g;
                    target = g;
                    SetKidnapInfo(gobj->labelId, target->labelId);
                }
            }
        }
    }
    if ((unsigned char)_ApproachTarget(gobj, target, (char *)sub->dir, 0, 50.0f,
                                       *(unsigned char *)&GOBJ_ACT(gobj)->enemy->waitCount) == 0) {
        debug_StdPrintfDummy("to generator way error!");
        sub->stick.mag = 0;
        ((int *)sub->dir)[0] = 0;
        ((int *)sub->dir)[1] = 0;
        ((int *)sub->dir)[2] = 0;
        _ACTWait(30);
        ACTSendMailCorrect((void *)gobj, 0x100);
        _ACTWait(0);
    }
    while (1) {
        ACTSendMailCorrect((void *)gobj, 0x166);
        _ACTWait(1);
    }
}

/* The boy is down or in one of the actMode 20..22 states: no dodge then.  A
   static inline of this file (expanded in enemy_dodge and subEnemyBrain_ToBoy). */
static inline unsigned char IsBoyStatus_NotDanger_ntscaug6jun26(void)
{
    unsigned int st = (unsigned int)GOBJ_ACT(boyGObj)->actMode;
    if (st < 23) {
        if (st >= 20) {
            return 1;
        }
    }
    if (GOBJ_WORK(boyGObj)->downTimer > 0) {
        return 1;
    }
    return 0;
}

static inline void enemyDodgeSendMail_jun26(GObj *self) /* derived name */
{
    Act *sub = GOBJ_ACT(self);

    if (EnemyUtil_isOtherStatus(self, 0) != 0) {
        return;
    }
    if (((int)(_GetRandom() * 10.0f)) & 1) {
        ACTSendMailCorrect(self, 185);
    }
    ACTSendMailCorrect(self, 183);
    sub->flags18.ll |= 1LL << 62;
}

/* A static inline.  `sub` is computed inside the helper; in enemy_dodge the
   caller already holds it. */
static inline void enemyDodgeSendMail(GObj *self) /* derived name */
{
    if (ICO_JUN26) {
        enemyDodgeSendMail_jun26(self);
        return;
    }
    Act *sub = GOBJ_ACT(self);

    if (EnemyUtil_isOtherStatus(self, 0) != 0) {
        return;
    }
    if (((int)(_GetRandom() * 10.0f)) & 1) {
        ACTSendMailCorrect(self, PAL_NTSC_AUG6JUN26(0xCF, 191, 188));
    }
    ACTSendMailCorrect(self, PAL_NTSC_AUG6JUN26(0xCD, 189, 186));
    sub->flags20.ll |= PAL_NTSC_AUG6JUN26(0x400, 2, 1);
}

static void enemy_dodge_ntsc(GObj *self)
{
    float a[4];
    float b[4];
    float c[4];
    GObj *boy = boyGObj;
    Act *sub;
    int ang;

    if (boy == 0) {
        return;
    }
    if (_DistGV(test_CURRENTROOT(boy), test_CURRENTROOT(self)) < 200.0f) {
        GetRootPosition(a, self);
        GetRootPosition(b, boy);
        sceVu0SubVector(c, b, a);
        sceVu0Normalize(c, c);
        ang = _RotyGV(c, test_CURRENTORIENT(boy));
        ang = (ang < 0) ? -ang : ang;
        if (ang < 114) {
            return;
        }
        ang = _RotyGV(c, test_CURRENTORIENT(self));
        ang = (ang < 0) ? -ang : ang;
        if ((float)ang < 45.0f) {
            if (IsBoyStatus_NotDanger_ntscaug6jun26() != 0) {
                return;
            }
            sub = GOBJ_ACT(self);
            if (sub->enemy->sizeClass != 0 && (((int)(sub->enemy->flags.ll >> 1)) & 1) == 0) {
                enemyDodgeSendMail(self);
            } else if (debug_ignore_dodge == 0) {
                ACTSendMailCorrect(self, 259);
            }
        }
    }
}

static void enemy_dodge_aug6jun26(GObj *self)
{
    float a[4];
    float b[4];
    float c[4];
    GObj *boy = boyGObj;
    Act *sub;
    int ang;

    if (boy == 0) {
        return;
    }
    if (_DistGV(test_CURRENTROOT(boy), test_CURRENTROOT(self)) < 200.0f) {
        GetRootPosition(a, self);
        GetRootPosition(b, boy);
        sceVu0SubVector(c, b, a);
        sceVu0Normalize(c, c);
        ang = _RotyGV(c, test_CURRENTORIENT(boy));
        ang = (ang < 0) ? -ang : ang;
        if (ang < 114) {
            return;
        }
        ang = _RotyGV(c, test_CURRENTORIENT(self));
        ang = (ang < 0) ? -ang : ang;
        if ((float)ang < 45.0f) {
            if (IsBoyStatus_NotDanger_ntscaug6jun26() != 0) {
                return;
            }
            sub = GOBJ_ACT(self);
            if (sub->enemy->sizeClass != 0 && (((int)(sub->enemy->flags.ll >> 1)) & 1) == 0) {
                enemyDodgeSendMail(self);
            } else {
                ACTSendMailCorrect(self, PAL_JUN26(256, 249));
            }
        }
    }
}

static void enemy_dodge(GObj *self)
{
    if (ICO_NTSC) {
        enemy_dodge_ntsc(self);
        return;
    }
    if (ICO_AUG6JUN26) {
        enemy_dodge_aug6jun26(self);
        return;
    }
    float a[4];
    float b[4];
    float c[4];
    GObj *boy = boyGObj;
    Act *sub;
    float d;
    int ang;

    if (boy == 0) {
        return;
    }
    d = _DistGV(test_CURRENTROOT(boy), test_CURRENTROOT(self));
    if (d < GetEnemyDefDodgeRange(self)) {
        GetRootPosition(a, self);
        GetRootPosition(b, boy);
        sceVu0SubVector(c, b, a);
        sceVu0Normalize(c, c);
        ang = _RotyGV(c, test_CURRENTORIENT(boy));
        ang = (ang < 0) ? -ang : ang;
        if (ang < 114) {
            return;
        }
        ang = _RotyGV(c, test_CURRENTORIENT(self));
        ang = (ang < 0) ? -ang : ang;
        if ((float)ang < 45.0f) {
            if (IsBoyStatus_NotDanger() != 0) {
                return;
            }
            sub = GOBJ_ACT(self);
            if ((((int)(sub->enemy->flags.ll >> 1)) & 1) == 0) {
                if (d < 200.0f) {
                    enemyDodgeSendMail(self);
                }
            } else if (debug_ignore_dodge == 0) {
                ACTSendMailCorrect(self, 0x113);
            }
        }
    }
}

static void enemy_dodge_to_boy(GObj *self)
{
    float boy[4];
    float me[4];
    float v[4];
    int ang;

    if ((void *)boyGObj == 0) {
        return;
    }
    if (((int)(GOBJ_ACT(self)->enemy->flags.ll >> 1)) & 1) {
        boy[0] = test_CURRENTROOT(((void *)boyGObj))[0];
        boy[1] = test_CURRENTROOT(((void *)boyGObj))[1];
        boy[2] = test_CURRENTROOT(((void *)boyGObj))[2];
        me[0] = test_CURRENTROOT(self)[0];
        me[1] = test_CURRENTROOT(self)[1];
        me[2] = test_CURRENTROOT(self)[2];
        if (_DistSqGV(boy, me) < GetEnemyDefDodgeRange(self) * GetEnemyDefDodgeRange(self)) {
            _OrientXZGV(v, boy, me);
            ang = _RotyGV(v, test_CURRENTORIENT(((void *)boyGObj)));
            ang = (ang < 0) ? -ang : ang;
            if (ang < 114) {
                return;
            }
            ang = _RotyGV(v, test_CURRENTORIENT(self));
            ang = (ang < 0) ? -ang : ang;
            if ((float)ang < 45.0f) {
                if (IsBoyStatus_NotDanger() != 0) {
                    return;
                }
                if (debug_ignore_dodge != 0) {
                    return;
                }
                ACTSendMailCorrect(self, 0x113);
            }
        }
    }
}

/* a `static inline` defined outside this function, expanded twice here */
static inline float battleRangeScale_ntscaug6jun26(GObj *self, float v,
                                                   float grow) /* derived name */
{
    EnemyBattleWork *work = GOBJ_ACT(self)->enemy;

    switch (work->sizeClass) {
    case 0:
    case 1:
        v = work->bodySize * v;
        if ((((int)(work->flags.ll >> 1)) & 1) && grow != 0.0f) {
            v = ico_d2f(ico_dmul(ico_f2d(v), ICO_D(1.2)));
        }
        break;
    case 2:
        v = work->bodySize * 0.7f * v;
        break;
    }
    return v;
}

static inline float battleRangeScale(GObj *self, float v) /* derived name */
{
    EnemyBattleWork *work = GOBJ_ACT(self)->enemy;

    switch (work->sizeClass) {
    case 0:
    case 1:
        v = work->bodySize * v;
        if (((int)(work->flags.ll >> 1)) & 1) {
            v = ico_d2f(ico_dmul(ico_f2d(v), ICO_D(1.2)));
        }
        break;
    case 2:
        v = work->bodySize * 0.7f * v;
        break;
    }
    return v;
}

static int Battle_isCurrentStatus_ntscaug6jun26(GObj *self, GObj *tgt, float *pos)
{
    float ori[4];
    float dir[4];
    int ret;
    float xz;
    float dy;
    float vflag;
    float a;
    float b;
    int ang;
    int far;

    ret = 0;
    xz = _DistxzGV(pos, test_CURRENTROOT(tgt));
    dy = ((pos[1] - test_CURRENTROOT(tgt)[1]) < 0.0f) ? -(pos[1] - test_CURRENTROOT(tgt)[1])
                                                      : (pos[1] - test_CURRENTROOT(tgt)[1]);
    vflag = 0.0f;
    if (battleRangeScale_ntscaug6jun26(self, 270.0f, 1.0f) < xz ||
        battleRangeScale_ntscaug6jun26(self, 200.0f, 1.0f) < dy) {
        vflag = 1.0f;
    }
    if (xz < battleRangeScale_ntscaug6jun26(self, 120.0f, 0.0f) &&
        dy < battleRangeScale_ntscaug6jun26(self, 100.0f, 1.0f)) {
        vflag = -1.0f;
    }
    ori[0] = test_CURRENTORIENT(tgt)[0];
    ori[1] = test_CURRENTORIENT(tgt)[1];
    ori[2] = test_CURRENTORIENT(tgt)[2];
    _OrientXZGV(dir, test_CURRENTROOT(self), test_CURRENTROOT(tgt));
    ang = _AbsRotyGV(ori, dir);
    a = (ang < 75) ? 1.0f : 0.0f;
    far = (101 <= ang);
    b = (a != 0.0f && GOBJ_ACT(tgt)->actMode == 15) ? 1.0f : 0.0f;
    if (vflag < 0.0f) {
        ret = 1;
    }
    if (0.0f < vflag) {
        ret = 2;
    }
    if (b != 0.0f) {
        ret = 3;
    }
    if (vflag <= 0.0f) {
        ret = far ? 4 : ret;
    }
    return ret;
}

static int Battle_isCurrentStatus(GObj *self, GObj *tgt, float *pos)
{
    if (ICO_NTSCAUG6JUN26) {
        return Battle_isCurrentStatus_ntscaug6jun26(self, tgt, pos);
    }
    float ori[4];
    float dir[4];
    int ret;
    float xz;
    float dy;
    float range;
    float vflag;
    float a;
    float b;
    int ang;
    int far;

    ret = 0;
    xz = _DistxzGV(pos, test_CURRENTROOT(tgt));
    dy = ((pos[1] - test_CURRENTROOT(tgt)[1]) < 0.0f) ? -(pos[1] - test_CURRENTROOT(tgt)[1])
                                                      : (pos[1] - test_CURRENTROOT(tgt)[1]);
    vflag = 0.0f;
    range = GetEnemyDefDodgeRange(self);
    if (200.0f < xz || battleRangeScale(self, 200.0f) < dy) {
        vflag = 1.0f;
    }
    if (xz < range && dy < battleRangeScale(self, 150.0f)) {
        vflag = -1.0f;
    }
    ori[0] = test_CURRENTORIENT(tgt)[0];
    ori[1] = test_CURRENTORIENT(tgt)[1];
    ori[2] = test_CURRENTORIENT(tgt)[2];
    _OrientXZGV(dir, test_CURRENTROOT(self), test_CURRENTROOT(tgt));
    ang = _AbsRotyGV(ori, dir);
    a = (ang < 75) ? 1.0f : 0.0f;
    far = (101 <= ang);
    b = (a != 0.0f && GOBJ_ACT(tgt)->actMode == 15) ? 1.0f : 0.0f;
    if (vflag < 0.0f) {
        ret = 1;
    }
    if (0.0f < vflag) {
        ret = 2;
    }
    if (b != 0.0f) {
        ret = 3;
    }
    if (vflag <= 0.0f) {
        ret = far ? 4 : ret;
    }
    return ret;
}

inline void EnemyUtil_TurnToBoy(GObj *self, GObj *tgt, int smooze)
{
    float dir[4];
    Act *sub = GOBJ_ACT(self);

    _OrientXZGV(dir, test_CURRENTROOT(tgt), test_CURRENTROOT(self));
    sub->dir[0] = dir[0];
    sub->dir[1] = dir[1];
    sub->dir[2] = dir[2];
    enemyCheckTurnAngle(self);
    if (smooze == 0) {
        SetMotionDirection(self, dir);
    } else {
        SetMotionDirectionSmooze(self, dir, (float)smooze);
    }
}

static inline ICO_WORD_PTR(GObj *) EnemyUtil_isOtherStatus_jun26(GObj *self, int mode)
{
    GObj *g;
    for (g = isysGObjSearchFromObjKindID_begin(4); g != 0;
         g = isysGObjSearchFromObjKindID_next(g)) {
        if (g != self) {
            Act *sub = GOBJ_ACT(g);
            if (sub->actMode == 15) {
                return ICO_ADDR(g);
            }
            if (((int)((sub->flags18.ll >> 62))) & 1) {
                return ICO_ADDR(g);
            }
        }
    }
    return 0;
}

/* The game's turn rule: another Shadow (object kind 4) in its attack (act mode 15) or
   with its attack mail out (the flag enemyDodgeSendMail sets), else 0.  Every caller
   holds a Shadow back while it is non-zero: the change to the ATTACK brain
   (subEnemyBrain_ToBoy's three arms), the attack mails of the ATTACK brain and of the
   swipe on the way to Yorda (enemyDodgeSendMail) */
static inline ICO_WORD_PTR(GObj *) EnemyUtil_isOtherStatus_disc(GObj *self, int mode)
{
    if (ICO_JUN26) {
        return EnemyUtil_isOtherStatus_jun26(self, mode);
    }
    GObj *g;
    for (g = isysGObjSearchFromObjKindID_begin(4); g != 0;
         g = isysGObjSearchFromObjKindID_next(g)) {
        if (g != self) {
            Act *sub = GOBJ_ACT(g);
            if (sub->actMode == PAL_NTSCAUG6JUN26(0xF, 15)) {
                return ICO_ADDR(g);
            }
            if ((int)(PAL_NTSC_AUG6JUN26((long long)sub->flags20.ll >> 10,
                                         (long long)sub->flags20.ll >> 1,
                                         (long long)sub->flags20.ll >> 0)) &
                1) {
                return ICO_ADDR(g);
            }
        }
    }
    return 0;
}

/* PC port ([gameplay] shadows_together, Options > Gameplay > Shadows attack together):
   with the option on, no other Shadow's attack holds this one back, so every Shadow
   follows its own approach, wait and attack chance at once; the rule's scan still runs
   so the log can count the turns the option skipped.  Off: the game's value. */
inline ICO_WORD_PTR(GObj *) EnemyUtil_isOtherStatus(GObj *self, int mode)
{
    ICO_WORD_PTR(GObj *) other = EnemyUtil_isOtherStatus_disc(self, mode);

    return ico_opt_shadow_waits(other != 0) ? other : 0;
}

static int GetFlyPosition(float *out, float *me, float *tgt)
{
    int ret;

    ret = 0;
    if (tgt[1] < -500.0f && 1000.0f < ((tgt[2] < 0.0f) ? -tgt[2] : tgt[2]) && -500.0f < me[1]) {
        out[0] = flyEscapePos[0];
        out[1] = flyEscapePos[1];
        out[2] = flyEscapePos[2];
        return 2;
    }
    if (tgt[1] < -500.0f && 1000.0f < ((tgt[2] < 0.0f) ? -tgt[2] : tgt[2]) &&
        _DistSqGV(me, tgt) < 160000.0f) {
        out[0] = flyEscapePos[0];
        out[1] = flyEscapePos[1];
        out[2] = flyEscapePos[2];
        return 2;
    }
    if (-150.0f < me[1]) {
        float best = 3.40282347e+38f /* FLT_MAX */;
        int besti = -1;
        int i;

        for (i = 0; i < 4; i++) {
            float d = _DistSqGV(me, flyCheckPos[i]);

            if (d < best) {
                best = d;
                besti = i;
            }
        }
        if (besti != -1) {
            float *p = flyDestPos[besti];

            ret = 1;
            out[0] = p[0];
            out[1] = p[1];
            out[2] = p[2];
        }
    } else {
        float best = 0.0f;
        int besti = -1;
        int i;

        for (i = 0; i < 4; i++) {
            float d = _DistSqGV(tgt, flyCheckPos[i]);

            if (best < d) {
                best = d;
                besti = i;
            }
        }
        if (besti != -1) {
            ret = 1;
            if (((int)(_GetRandom() * 10.0f)) & 1) {
                out[0] = flyEscapePos[0];
                out[1] = flyEscapePos[1];
                out[2] = flyEscapePos[2];
            } else {
                /* the table base is its own statement */
                float *tbl = flyCheckPos[0];
                float *p = tbl + besti * 4;

                out[0] = p[0];
                out[1] = p[1];
                out[2] = p[2];
            }
        }
    }
    return ret;
}

/* An _ApproachTarget callback: _ApproachTarget_Way calls its `fn` through
   (void (*)(char *, void *, float)).  The float is unused here; the body
   measures its own `dist`. */
static void NakaBoss_ntsc(GObj *self, void *tgt, float distArg)
{
    float bpos[4];
    float mpos[4];
    float ori[4];
    float dir[4];
    GObj *boy = boyGObj;
    int inc = 0;
    int half = (60 - systemStatus[0] * 10) / systemStatus[1] / 4;
    float dist;
    Act *sub;

    if (stage_no != 84 && stage_no != 3 && stage_no != 46) {
        return;
    }
    {
        if (boy == 0) {
            return;
        }
        dist = _DistGV(test_CURRENTROOT(boy), test_CURRENTROOT(self));
        if (GetFlyPosition((float *)&GOBJ_WORK(self)->emgPosX, test_CURRENTROOT(self),
                           test_CURRENTROOT(boy)) == 2) {
            ACTSendMailCorrect(self, 29);
        }
        if (ico_dcmp(ico_f2d(dist), ICO_D(360.0)) < 0) {
            GetRootPosition(bpos, boy);
            GetRootPosition(mpos, self);
            _OrientXZGV(dir, mpos, bpos);
            ori[0] = test_CURRENTORIENT(boy)[0];
            ori[1] = test_CURRENTORIENT(boy)[1];
            ori[2] = test_CURRENTORIENT(boy)[2];
            if (_AbsRotyGV(ori, dir) < 60) {
                if (ico_dcmp(ico_f2d(dist), ICO_D(270.0)) < 0) {
                    if (GetFlyPosition((float *)&GOBJ_WORK(self)->emgPosX, mpos, bpos) == 0) {
                        debug_StdPrintfDummy("not found");
                    }
                    inc = 1;
                    if (half < GOBJ_WORK(self)->nakaBossCount) {
                        ACTSendMailCorrect(self, 29);
                    } else if (ico_dcmp(ico_f2d(dist), ICO_D(120.0)) < 0) {
                        ACTSendMailCorrect(self, 259);
                    }
                } else {
                    ACTSendMailCorrect(self, 259);
                }
            } else if (dist < 200.0f) {
                ACTSendMailCorrect(self, 259);
            }
        }
        sub = GOBJ_ACT(self);
        if (inc != 0) {
            ((ActWork *)sub->work)->nakaBossCount = ((ActWork *)sub->work)->nakaBossCount + 1;
        } else {
            ((ActWork *)sub->work)->nakaBossCount = 0;
        }
    }
}

static void NakaBoss_aug6jun26(GObj *self, void *tgt, float distArg)
{
    float bpos[4];
    float mpos[4];
    float ori[4];
    float dir[4];
    GObj *boy = boyGObj;
    int inc = 0;
    int half = (60 - systemStatus[0] * 10) / systemStatus[1] / 4;
    float dist;
    Act *sub;

    if (stage_no != 84 && stage_no != 3 && stage_no != 46) {
        return;
    }
    {
        if (boy == 0) {
            return;
        }
        dist = _DistGV(test_CURRENTROOT(boy), test_CURRENTROOT(self));
        if (GetFlyPosition((float *)&GOBJ_WORK(self)->emgPosX, test_CURRENTROOT(self),
                           test_CURRENTROOT(boy)) == 2) {
            ACTSendMailCorrect(self, 29);
        }
        if (ico_dcmp(ico_f2d(dist), ICO_D(360.0)) < 0) {
            GetRootPosition(bpos, boy);
            GetRootPosition(mpos, self);
            _OrientXZGV(dir, mpos, bpos);
            ori[0] = test_CURRENTORIENT(boy)[0];
            ori[1] = test_CURRENTORIENT(boy)[1];
            ori[2] = test_CURRENTORIENT(boy)[2];
            if (_AbsRotyGV(ori, dir) < 60) {
                if (ico_dcmp(ico_f2d(dist), ICO_D(270.0)) < 0) {
                    if (GetFlyPosition((float *)&GOBJ_WORK(self)->emgPosX, mpos, bpos) == 0) {
                        debug_StdPrintfDummy("not found");
                    }
                    inc = 1;
                    if (half < GOBJ_WORK(self)->nakaBossCount) {
                        ACTSendMailCorrect(self, 29);
                    } else if (ico_dcmp(ico_f2d(dist), ICO_D(120.0)) < 0) {
                        ACTSendMailCorrect(self, 256);
                    }
                } else {
                    ACTSendMailCorrect(self, 256);
                }
            } else if (dist < 200.0f) {
                ACTSendMailCorrect(self, 256);
            }
        }
        sub = GOBJ_ACT(self);
        if (inc != 0) {
            ((ActWork *)sub->work)->nakaBossCount = ((ActWork *)sub->work)->nakaBossCount + 1;
        } else {
            ((ActWork *)sub->work)->nakaBossCount = 0;
        }
    }
}

static void NakaBoss(GObj *self, void *tgt, float distArg)
{
    if (ICO_NTSC) {
        NakaBoss_ntsc(self, tgt, distArg);
        return;
    }
    if (ICO_AUG6JUN26) {
        NakaBoss_aug6jun26(self, tgt, distArg);
        return;
    }
    float bpos[4];
    float mpos[4];
    float ori[4];
    float dir[4];
    GObj *boy = boyGObj;
    int inc = 0;
    int half = (60 - systemStatus[0] * 10) / systemStatus[1] / 4;
    float dist;
    Act *sub;

    if (stage_no != PAL_JPNKORCNCHN(86, 84) && stage_no != 3 && stage_no != 46) {
        if (tgt != 0) {
            enemy_dodge_to_boy(self);
        }
        return;
    }
    {
        if (boy == 0) {
            return;
        }
        dist = _DistGV(test_CURRENTROOT(boy), test_CURRENTROOT(self));
        if (GetFlyPosition((float *)&GOBJ_WORK(self)->emgPosX, test_CURRENTROOT(self),
                           test_CURRENTROOT(boy)) == 2) {
            ACTSendMailCorrect(self, 0x1D);
        }
        if (ico_dcmp(ico_f2d(dist), ICO_D(360.0)) < 0) {
            GetRootPosition(bpos, boy);
            GetRootPosition(mpos, self);
            _OrientXZGV(dir, mpos, bpos);
            ori[0] = test_CURRENTORIENT(boy)[0];
            ori[1] = test_CURRENTORIENT(boy)[1];
            ori[2] = test_CURRENTORIENT(boy)[2];
            if (_AbsRotyGV(ori, dir) < 60) {
                if (ico_dcmp(ico_f2d(dist), ICO_D(270.0)) < 0) {
                    if (GetFlyPosition((float *)&GOBJ_WORK(self)->emgPosX, mpos, bpos) == 0) {
                        debug_StdPrintfDummy("not found");
                    }
                    inc = 1;
                    if (half < GOBJ_WORK(self)->nakaBossCount) {
                        ACTSendMailCorrect(self, 0x1D);
                    } else if (ico_dcmp(ico_f2d(dist), ICO_D(120.0)) < 0) {
                        ACTSendMailCorrect(self, 0x113);
                    }
                } else {
                    ACTSendMailCorrect(self, 0x113);
                }
            } else if (dist < 200.0f) {
                ACTSendMailCorrect(self, 0x113);
            }
        }
        sub = GOBJ_ACT(self);
        if (inc != 0) {
            ((ActWork *)sub->work)->nakaBossCount = ((ActWork *)sub->work)->nakaBossCount + 1;
        } else {
            ((ActWork *)sub->work)->nakaBossCount = 0;
        }
    }
}

/* a file-scope helper expanded once inside subEnemyBrain_ToBoy */
static inline int isNearestEnemyToBoy(GObj *self, GObj *boy, float *pos) /* derived name */
{
    GObj *found = 0;
    float best = 3.40282347e+38f /* FLT_MAX */;
    GObj *g;
    float d;

    pos[0] = test_CURRENTROOT(boy)[0];
    pos[1] = test_CURRENTROOT(boy)[1];
    pos[2] = test_CURRENTROOT(boy)[2];
    for (g = isysGObjSearchFromObjKindID_begin(4); g != 0;
         g = isysGObjSearchFromObjKindID_next(g)) {
        d = _DistSqGV(pos, test_CURRENTROOT(g));
        if (d < best) {
            best = d;
            found = g;
        }
    }
    return self == found;
}

static void ChangeBrain_ToAttack(GObj *self)
{
    if (isLiftBoyEnable() != 0) {
        if (GOBJ_ACT(self)->enemy->sizeClass == 2) {
            BrainModeTarget *tgt = &brainTarget;

            /* the default target, then the boy; the same shape sits in
               the other four arms (here and in ChangeBrain_ToKidnap) */
            brainTarget = brainTargetNone;
            brainTarget.gobj = boyGObj;
            if ((int)(random_unit() * 10.0f) % 100 < GOBJ_ACT(self)->enemy->attackChance2) {
                _BrainMode_SetDirect(self, 12, tgt);
            } else {
                _BrainMode_SetDirect(self, 9, tgt);
            }
        } else {
            /* the default target first, see the kind == 2 arm above */
            brainTarget = brainTargetNone;
            brainTarget.gobj = boyGObj;
            _BrainMode_SetDirect(self, 9, &brainTarget);
        }
    }
}

static void subEnemyBrain_ToBoy_ntsc(GObj *volatile self)
{
    float v[4];
    float w[4];
    Act *sub = GOBJ_ACT(self);
    GObj *boy = boyGObj;
    int cnt = 0;
    int i, j;
    int mode;
    int r;
    unsigned char ret;
    int dbg = 0; /* local debug switch, see case 1 of the status switch */

    while (1) {
        mode = 0;
        r = (int)(random_unit() * 10.0f) % 100;
        debug_StdPrintfDummy("**toboy function start :: count=[%d]\n", cnt++);
        ret = _ApproachTarget(self, boy, (char *)sub->dir, NakaBoss,
                              battleRangeScale_ntscaug6jun26(self, 220.0f, 1.0f), 0);
        v[0] = test_CURRENTROOT((void *)self)[0];
        v[1] = test_CURRENTROOT((void *)self)[1];
        v[2] = test_CURRENTROOT((void *)self)[2];
        if (ret != 0) {
            debug_StdPrintfDummy("await start\n");
            for (i = 0; i < (60 - systemStatus[0] * 10) / systemStatus[1] * 75 / 60; i++) {
                mode = 0;
                switch (Battle_isCurrentStatus(self, boy, v)) {
                case 0:
                    break;
                case 1:
                    mode = 4;
                    /* a local debug switch, off: mark the position the status
                       test was given; the August TRFILE (4037-4041) and the
                       PAL listing (4282-4293) have code-less lines here */
                    if (dbg) {
                        debug_NMarker(v, 255, 0, 0, 100.0f);
                    }
                    if (r < GOBJ_ACT(self)->enemy->attackChance) {
                        mode = 3;
                    }
                    if (((int)(GOBJ_ACT(self)->enemy->flags.ll >> 1)) & 1) {
                        mode = 3;
                    }
                    if (debug_ignore_dodge != 0) {
                        mode = 4;
                    }
                    break;
                case 2:
                    mode = 2;
                    break;
                case 3:
                    mode = 3;
                    if (GOBJ_ACT(self)->enemy->liftKind == 3) {
                        mode = 4;
                    }
                    if (debug_ignore_dodge != 0) {
                        mode = 4;
                    }
                    debug_StdPrintfDummy("!!! wwarning !!!\n");
                    break;
                case 4:
                    mode = 5;
                    break;
                default:
                    debug_StdPrintfDummy("return value error :: [Battle_isCurrentStatus]\n");
                    break;
                }
                if (mode != 0) {
                    goto result;
                }
                sub->stick.mag = 0.0f;
                sub->dir[0] = 0.0f;
                sub->dir[1] = 0.0f;
                sub->dir[2] = 0.0f;
                _DoAwait(self);
                NakaBoss(self, 0, 0.0f);
                _ACTWait(1);
            }
            debug_StdPrintfDummy("await end\n");
            if ((((int)(GOBJ_ACT(self)->enemy->flags.ll >> 1)) & 1) == 0) {
                mode = 4;
            }
        } else {
            mode = 1;
        }
    result:
        debug_StdPrintfDummy("toboy ra is [%d]\n", mode);
        if (stage_no == 84 || stage_no == 3 || stage_no == 46) {
            if (mode == 4 || mode == 5) {
                mode = 3;
            }
        }
        switch (mode - 1) {
        case 0:
            ACTSendMailCorrect(self, 240);
            break;
        case 1:
            break;
        case 2:
            if (IsBoyStatus_NotDanger_ntscaug6jun26() != 0) {
                if ((char *)girlGObj != 0) {
                    if (GOBJ_ACT(girlGObj)->actMode != 107) {
                        break;
                    }
                }
            }
            ACTSendMailCorrect(self, 259);
            break;
        case 3:
            if (isNearestEnemyToBoy(self, boyGObj, w) && EnemyUtil_isOtherStatus(self, 0) == 0) {
                ChangeBrain_ToAttack(self);
            }
            break;
        case 4:
            if (EnemyUtil_isOtherStatus(self, 0) == 0) {
                ChangeBrain_ToAttack(self);
            }
        }
        sub->stick.mag = 0.0f;
        sub->dir[0] = 0.0f;
        sub->dir[1] = 0.0f;
        sub->dir[2] = 0.0f;
        for (j = 0; j < 45; j++) {
            if (mode == 5) {
                if (EnemyUtil_isOtherStatus(self, 0) == 0) {
                    ChangeBrain_ToAttack(self);
                }
            }
            _DoAwait(self);
            NakaBoss(self, 0, 0.0f);
            _ACTWait(1);
        }
    }
}

static void subEnemyBrain_ToBoy_aug6jun26(GObj *volatile self)
{
    float v[4];
    float w[4];
    Act *sub = GOBJ_ACT(self);
    GObj *boy = boyGObj;
    int cnt = 0;
    int i, j;
    int mode;
    int r;
    unsigned char ret;
    int dbg = 0; /* local debug switch, see case 1 of the status switch */

    while (1) {
        mode = 0;
        r = (int)(random_unit() * 10.0f) % 100;
        debug_StdPrintfDummy("**toboy function start :: count=[%d]\n", cnt++);
        ret = _ApproachTarget(self, boy, (char *)sub->dir, PAL_JUN26(NakaBoss, 0),
                              battleRangeScale_ntscaug6jun26(self, 220.0f, 1.0f), 0);
        v[0] = test_CURRENTROOT((void *)self)[0];
        v[1] = test_CURRENTROOT((void *)self)[1];
        v[2] = test_CURRENTROOT((void *)self)[2];
        if (ret != 0) {
            debug_StdPrintfDummy("await start\n");
            for (i = 0; i < (60 - systemStatus[0] * 10) / systemStatus[1] * 75 / 60; i++) {
                mode = 0;
                switch (Battle_isCurrentStatus(self, boy, v)) {
                case 0:
                    break;
                case 1:
                    mode = 4;
                    /* a local debug switch, off: mark the position the status
                       test was given; the August TRFILE (4037-4041) and the
                       PAL listing (4282-4293) have code-less lines here */
                    if (dbg) {
                        debug_NMarker(v, 255, 0, 0, 100.0f);
                    }
                    if (r < GOBJ_ACT(self)->enemy->attackChance) {
                        mode = 3;
                    }
                    if (((int)(GOBJ_ACT(self)->enemy->flags.ll >> 1)) & 1) {
                        mode = 3;
                    }
                    break;
                case 2:
                    mode = 2;
                    break;
                case 3:
                    mode = 3;
                    if (GOBJ_ACT(self)->enemy->liftKind == 3) {
                        mode = 4;
                    }
                    debug_StdPrintfDummy("!!! wwarning !!!\n");
                    break;
                case 4:
                    mode = 5;
                    break;
                default:
                    debug_StdPrintfDummy("return value error :: [Battle_isCurrentStatus]\n");
                    break;
                }
                if (mode != 0) {
                    goto result;
                }
                sub->stick.mag = 0.0f;
                sub->dir[0] = 0.0f;
                sub->dir[1] = 0.0f;
                sub->dir[2] = 0.0f;
                _DoAwait(self);
                if (!ICO_JUN26) {
                    NakaBoss(self, 0, 0.0f);
                }
                _ACTWait(1);
            }
            debug_StdPrintfDummy("await end\n");
            if ((((int)(GOBJ_ACT(self)->enemy->flags.ll >> 1)) & 1) == 0) {
                mode = 4;
            }
        } else {
            mode = 1;
        }
    result:
        debug_StdPrintfDummy("toboy ra is [%d]\n", mode);
        if (!ICO_JUN26) {
            if (stage_no == 84 || stage_no == 3 || stage_no == 46) {
                if (mode == 4 || mode == 5) {
                    mode = 3;
                }
            }
        }
        switch (mode - 1) {
        case 0:
            ACTSendMailCorrect(self, PAL_JUN26(237, 232));
            break;
        case 1:
            break;
        case 2:
            if (IsBoyStatus_NotDanger_ntscaug6jun26() != 0) {
                if ((char *)girlGObj != 0) {
                    if (GOBJ_ACT(girlGObj)->actMode != PAL_JUN26(107, 106)) {
                        break;
                    }
                }
            }
            ACTSendMailCorrect(self, PAL_JUN26(256, 249));
            break;
        case 3:
            if (isNearestEnemyToBoy(self, boyGObj, w) && EnemyUtil_isOtherStatus(self, 0) == 0) {
                ChangeBrain_ToAttack(self);
            }
            break;
        case 4:
            if (EnemyUtil_isOtherStatus(self, 0) == 0) {
                ChangeBrain_ToAttack(self);
            }
        }
        sub->stick.mag = 0.0f;
        sub->dir[0] = 0.0f;
        sub->dir[1] = 0.0f;
        sub->dir[2] = 0.0f;
        for (j = 0; j < 45; j++) {
            if (mode == 5) {
                if (EnemyUtil_isOtherStatus(self, 0) == 0) {
                    ChangeBrain_ToAttack(self);
                }
            }
            _DoAwait(self);
            if (!ICO_JUN26) {
                NakaBoss(self, 0, 0.0f);
            }
            _ACTWait(1);
        }
    }
}

void subEnemyBrain_ToBoy(GObj *volatile self)
{
    if (ICO_NTSC) {
        subEnemyBrain_ToBoy_ntsc(self);
        return;
    }
    if (ICO_AUG6JUN26) {
        subEnemyBrain_ToBoy_aug6jun26(self);
        return;
    }
    float v[4];
    float w[4];
    Act *sub = GOBJ_ACT(self);
    GObj *boy = boyGObj;
    int cnt = 0;
    int i, j;
    int mode;
    int r;
    unsigned char ret;

    while (1) {
        mode = 0;
        r = (int)(random_unit() * 10.0f) % 100;
        debug_StdPrintfDummy("**toboy function start :: count=[%d]\n", cnt++);
        ret = _ApproachTarget(self, boy, (char *)sub->dir, NakaBoss, 200.0f, 0);
        v[0] = test_CURRENTROOT((void *)self)[0];
        v[1] = test_CURRENTROOT((void *)self)[1];
        v[2] = test_CURRENTROOT((void *)self)[2];
        if (ret != 0) {
            debug_StdPrintfDummy("await start\n");
            for (i = 0; i < (60 - systemStatus[0] * 10) / systemStatus[1] * 75 / 60; i++) {
                mode = 0;
                switch (Battle_isCurrentStatus(self, boy, v)) {
                case 0:
                    break;
                case 1:
                    mode = 4;
                    if (r < GOBJ_ACT(self)->enemy->attackChance) {
                        mode = 3;
                    }
                    if (((int)(GOBJ_ACT(self)->enemy->flags.ll >> 1)) & 1) {
                        mode = 3;
                    }
                    if (debug_ignore_dodge != 0) {
                        mode = 4;
                    }
                    if (mode != 3) {
                        if (!(_DistSqGV(test_CURRENTROOT((void *)self),
                                        test_CURRENTROOT((void *)boyGObj)) < 22500.0f)) {
                            mode = 0;
                        }
                    }
                    break;
                case 2:
                    mode = 2;
                    break;
                case 3:
                    mode = 3;
                    if (GOBJ_ACT(self)->enemy->liftKind == 3) {
                        mode = 4;
                    }
                    if (debug_ignore_dodge != 0) {
                        mode = 4;
                    }
                    debug_StdPrintfDummy("!!! wwarning !!!\n");
                    break;
                case 4:
                    mode = 5;
                    break;
                default:
                    debug_StdPrintfDummy("return value error :: [Battle_isCurrentStatus]\n");
                    break;
                }
                if (mode != 0) {
                    goto result;
                }
                sub->stick.mag = 0.0f;
                sub->dir[0] = 0.0f;
                sub->dir[1] = 0.0f;
                sub->dir[2] = 0.0f;
                _DoAwait(self);
                NakaBoss(self, 0, 0.0f);
                _ACTWait(1);
            }
            debug_StdPrintfDummy("await end\n");
            if ((((int)(GOBJ_ACT(self)->enemy->flags.ll >> 1)) & 1) == 0) {
                mode = 4;
            }
        } else {
            mode = 1;
        }
    result:
        debug_StdPrintfDummy("toboy ra is [%d]\n", mode);
        if (stage_no == PAL_JPNKORCNCHN(86, 84) || stage_no == 3 || stage_no == 46) {
            if (mode == 4 || mode == 5) {
                mode = 3;
            }
        }
        switch (mode - 1) {
        case 0:
            ACTSendMailCorrect(self, 0x100);
            break;
        case 1:
            break;
        case 2:
            if (IsBoyStatus_NotDanger() != 0) {
                if ((char *)girlGObj != 0) {
                    if (GOBJ_ACT(girlGObj)->actMode != 0x6F) {
                        break;
                    }
                }
            }
            ACTSendMailCorrect(self, 0x113);
            break;
        case 3:
            if (isNearestEnemyToBoy(self, boyGObj, w) && EnemyUtil_isOtherStatus(self, 0) == 0) {
                ChangeBrain_ToAttack(self);
            }
            break;
        case 4:
            if (EnemyUtil_isOtherStatus(self, 0) == 0) {
                ChangeBrain_ToAttack(self);
            }
        }
        sub->stick.mag = 0.0f;
        sub->dir[0] = 0.0f;
        sub->dir[1] = 0.0f;
        sub->dir[2] = 0.0f;
        for (j = 0;
             j < PAL_JPNKORCNCHN((60 - systemStatus[0] * 10) / systemStatus[1] * 90 / 60, 45);
             j++) {
            if (mode == 5) {
                if (EnemyUtil_isOtherStatus(self, 0) == 0) {
                    ChangeBrain_ToAttack(self);
                }
            }
            _DoAwait(self);
            NakaBoss(self, 0, 0.0f);
            _ACTWait(1);
        }
    }
}

inline void subEnemyBrain_BodyGuard(GObj *volatile self)
{
    Act *sub = GOBJ_ACT(self);
    GObj *tgt = sub->brainTarget;
    float *pos = (float *)sub->dir;

    while (1) {
        if (_DistGV(test_CURRENTROOT(self), test_CURRENTROOT(tgt)) < 200.0f) {
            _ACTWait(1);
        } else {
            if ((unsigned char)_ApproachTarget(self, tgt, pos, 0, 100.0f, 0) == 0) {
                sub->stick.mag = 0;
                ((int *)sub->dir)[0] = 0;
                ((int *)sub->dir)[1] = 0;
                ((int *)sub->dir)[2] = 0;
                _ACTWait(30);
            }
            sub->stick.mag = 0;
            ((int *)sub->dir)[0] = 0;
            ((int *)sub->dir)[1] = 0;
            ((int *)sub->dir)[2] = 0;
            _ACTWait(60);
        }
    }
}

static void ChangeBrain_ToKidnap(GObj *self)
{
    switch (GOBJ_ACT(self)->enemy->sizeClass) {
    case 0:
        /* the default target first, see ChangeBrain_ToAttack */
        brainTarget = brainTargetNone;
        brainTarget.gobj = girlGObj;
        _BrainMode_SetDirect(self, 8, &brainTarget);
        break;
    case 2:
        brainTarget = brainTargetNone;
        brainTarget.gobj = girlGObj;
        _BrainMode_SetDirect(self, 11, &brainTarget);
        break;
    default:
        brainTarget = brainTargetNone;
        brainTarget.gobj = girlGObj;
        _BrainMode_SetDirect(self, 10, &brainTarget);
        break;
    }
}

void subEnemyBrain_ToGirl(GObj *volatile self)
{
    Act *sub = GOBJ_ACT(self);
    float p0[4];
    float p1[4];
    int i;
    int found;

    GObj *girl = girlGObj;

    sub->stick.mag = 0.0f;
    sub->dir[0] = 0.0f;
    sub->dir[1] = 0.0f;
    sub->dir[2] = 0.0f;
    for (i = 0; i < (60 - systemStatus[0] * 10) / systemStatus[1]; i++) {
        _DoAwaitGirl(self);
        _ACTWait(1);
    }
    found = (unsigned char)_ApproachTarget(self, girl, (char *)sub->dir, (void *)enemy_dodge,
                                           130.0f, 0);
    GetRootProjectionPosOfGObj(p0, girl);
    GetRootProjectionPosOfGObj(p1, self);
    if (50.0f < (p0[1] - p1[1] < 0.0f ? -(p0[1] - p1[1]) : p0[1] - p1[1])) {
        found = 0;
    }
    if (found == 0) {
        sub->stick.mag = 0.0f;
        sub->dir[0] = 0.0f;
        sub->dir[1] = 0.0f;
        sub->dir[2] = 0.0f;
        _ACTWait(30);
        eBrainSendMes((void *)self, 5);
        ACTSendMailCorrect(self, PAL_NTSC_AUG6_JUN26(0x100, 240, 237, 232));
        _ACTWait(0);
    }
    while (1) {
        debug_StdPrintfDummy("change to kidnap");
        ChangeBrain_ToKidnap(self);
        _ACTWait(1);
    }
}

static int _ApproachTarget_Boss(GObj *self, void *tgt, void *pos, void *fn, float range,
                                unsigned char flag)
{
    float p0[4];
    float p1[4];
    Act *sub = GOBJ_ACT(self);

    for (;;) {
        GetRootProjectionPosOfGObj(p0, tgt);
        GetRootProjectionPosOfGObj(p1, self);
        if (fn != 0) {
            ((void (*)(GObj *, void *, float))fn)(
                self, tgt, _DistGV(test_CURRENTROOT(self), test_CURRENTROOT(tgt)));
        }
        sub->stick.mag = 1.0f;
        _OrientXZGV((float *)pos, p0, p1);
        if (_DistxzSqGV(p0, p1) < 160000.0f && -50.0f < -(p0[1] - p1[1]) &&
            p1[1] - p0[1] < 500.0f && enemyCheckTurnAngle(self) == 0 && sub->actMode != 10) {
            return 1;
        }
        _ACTWait(1);
    }
}

static int flyMailCore(void *self)
{
    int flyLow = 0;
    int flyHigh = 0;
    int ret = 0;
    GObj *gen;

    switch (CanThisEnemyFly(self)) {
    case 1:
        flyLow = 1;
        break;
    case 2:
        flyLow = 1;
        flyHigh = 1;
        break;
    }
    if (isEnemyActive(self) == 0) {
        goto end;
    }
    if (IsEnemyBrainToGenerator(self, &gen)) {
        if (flyHigh == 0 && debug_enemy_fly_with_girl == 0) {
            goto end;
        }
        ACTSendMailCorrect(self, PAL_NTSCAUG6JUN26(0x1E, 30));
        ret = 1;
    } else {
        if (flyLow == 0) {
            goto end;
        }
        ACTSendMailCorrect(self, PAL_NTSCAUG6JUN26(0x1D, 29));
        ret = 1;
    }
end:
    return ret;
}

static void FlyMail_jun26(void *self)
{
    int flyLow = 0;
    int flyHigh = 0;
    GObj *gen;

    if (GOBJ_ACT(self)->frame < 12) {
        return;
    }
    switch (CanThisEnemyFly(self)) {
    case 1:
        flyLow = 1;
        break;
    case 2:
        flyLow = 1;
        flyHigh = 1;
        break;
    }
    if (isEnemyActive(self) == 0) {
        return;
    }
    if (IsEnemyBrainToGenerator(self, &gen)) {
        if (flyHigh == 0 && debug_enemy_fly_with_girl == 0) {
            return;
        }
        ACTSendMailCorrect(self, 30);
    } else {
        if (flyLow == 0) {
            return;
        }
        ACTSendMailCorrect(self, 29);
    }
}

inline int FlyMail(void *self)
{
    if (ICO_JUN26) {
        FlyMail_jun26(self);
        return 0;
    }
    int x = GOBJ_ACT(self)->frame;
    if (x < 0xC) {
        return -1;
    }
    return flyMailCore(self);
}

static int _ApproachTarget_Way(GObj *self, void *tgt, void *pos, void *fn, float range,
                               unsigned char flag);

/* a static inline, expanded twice inside _ApproachTarget_Way */
static inline unsigned char waitEnemyFly(GObj *self) /* derived name */
{
    Act *sub = GOBJ_ACT(self);

    while (sub->actMode != 6) {
        if (FlyMail(self) == 0) {
            return 0;
        }
        _ACTWait(1);
    }
    return 1;
}

/* a static inline */
static inline int flyLimitMail(GObj *self, float *rp) /* derived name */
{
    Act *sub = GOBJ_ACT(self);

    if (sub->frame < 0xC) {
        return 0;
    }
    GetRootPosition(rp, self);
    if (GetFlyLimitClearance(rp) == 0) {
        return 0;
    }
    flyMailCore(self);
    return 1;
}

static int _ApproachTarget_Way_ntsc(GObj *self, void *tgt, void *pos, void *fn, float range,
                                    unsigned char flag)
{
    float p0[4];
    float p1[4];
    float rp[4];
    Act *sub = GOBJ_ACT(self);
    int i;
    int ret;

    GetRootProjectionPosOfGObj(p0, tgt);
    GetRootProjectionPosOfGObj(p1, self);
    for (i = 0; i < PAL_JPNKORCNCHN(20, 20); i++) {
        if (IsSelectID_EnemyCtrl(ICO_RAW(int, self, 8, ((GObj *)self)->labelId)) != 0) {
            break;
        }
        _ACTWait(1);
    }
    ret = ACTWayMove_BeginDetail(self, p1, p0, tgt, 0, 0);
    if (ret == 0) {
        ret = waitEnemyFly(self);
        if (ret == 0) {
            return 0;
        }
    }
    while (1) {
        GetRootProjectionPosOfGObj(p0, tgt);
        GetRootProjectionPosOfGObj(p1, self);
        if (!(_DistSqGV(p1, p0) < 1440000.0f) ||
            240.0f < ((p1[1] - p0[1] < 0.0f) ? -(p1[1] - p0[1]) : (p1[1] - p0[1]))) {
            flyLimitMail(self, rp);
        }
        if (fn != 0) {
            ((void (*)(GObj *, void *, float))fn)(
                self, tgt, _DistGV(test_CURRENTROOT(self), test_CURRENTROOT(tgt)));
        }
        if (sub->actMode == 6) {
            _ACTWait(1);
            continue;
        }
        if (ACTWayMove_NextDetail(self, pos, p0, 0, 0) == 0) {
            if (waitEnemyFly(self) == 0) {
                return 0;
            }
        }
        *(float *)((char *)pos + 0) = sub->wayNodeX;
        *(float *)((char *)pos + 4) = sub->wayNodeY;
        *(float *)((char *)pos + 8) = sub->wayNodeZ;
        if (((int)(((ActStatusWord *)&sub->wayFlags)->q >> 16)) & 1) {
            if (debug_fly_limit_test != 0) {
                static int col[4] = {255, 100, 0, 128}; /* derived name */

                MatrixDrive_PushMatrix();
                GetRootPosition(rp, self);
                _UnitMatrix(MatrixDrive_GetMatrix());
                MatrixDrive_TransMatrixV((char *)rp);
                gif_StartPacketPri(11);
                prim_DispWireSphere(100.0f, col, 4, 4);
                gif_EndPacket();
                MatrixDrive_PopMatrix();
            }
            FlyMail(self);
        }
        if (stage_no == 9 && CheckFloorAttribute(self, 0x100000) != 0 &&
            (tgt == (void *)boyGObj || tgt == (void *)((char *)girlGObj)) &&
            _DistxzSqGV(test_CURRENTROOT(self), test_CURRENTROOT(tgt)) < 40000.0f &&
            ((test_CURRENTROOT(self)[1] - test_CURRENTROOT(tgt)[1] < 0.0f)
                 ? -(test_CURRENTROOT(self)[1] - test_CURRENTROOT(tgt)[1])
                 : (test_CURRENTROOT(self)[1] - test_CURRENTROOT(tgt)[1])) < 150.0f) {
            return 1;
        }
        if ((((int)(((ActStatusWord *)&sub->wayFlags)->q >> 16)) & 1) == 0 &&
            sub->wayGoalDist < range && sub->wayGoalHeight < 100.0f &&
            ((sub->wayGoalHeight < 0.0f) ? -sub->wayGoalHeight : sub->wayGoalHeight) < 200.0f) {
            return 1;
        }
        if (sub->wayGoalDist < 200.0f) {
            sub->stick.mag = 0.5f;
        } else if (ACTWay_IsMustWalkFromWay(self) != 0) {
            sub->stick.mag = 0.5f;
        } else {
            sub->stick.mag = 1.0f;
        }
        if (flag != 0) {
            SetMotionDirection(self, (float *)sub->dir);
            flag = 0;
        }
        _ACTWait(1);
    }
    /* disabled in retail: the motion-request timer and mail reports */
    if (0) {
        debug_StdPrintfDummy("_ACTMotReqTimer wait\n");
        debug_StdPrintfDummy("_ACTMotReqTimer error loop\n");
        debug_StdPrintfDummy("\tmail[%d] can not accept\n");
    }
}

static int _ApproachTarget_Way_jun26(GObj *self, void *tgt, void *pos, void *fn, float range,
                                     unsigned char flag)
{
    float p0[4];
    float p1[4];
    Act *sub = GOBJ_ACT(self);
    int i;

    GetRootProjectionPosOfGObj(p0, tgt);
    GetRootProjectionPosOfGObj(p1, self);
    for (i = 0; i < 20; i++) {
        if (IsSelectID_EnemyCtrl(ICO_RAW(int, self, 8, ((GObj *)self)->labelId)) != 0) {
            break;
        }
        _ACTWait(1);
    }
    if (ACTWayMove_BeginDetail(self, p1, p0, tgt, 0, 0) == 0) {
        FlyMail(self);
        return 0;
    }
    while (1) {
        GetRootProjectionPosOfGObj(p0, tgt);
        GetRootProjectionPosOfGObj(p1, self);
        if (!(_DistSqGV(p1, p0) < 1440000.0f) ||
            240.0f < ((p1[1] - p0[1] < 0.0f) ? -(p1[1] - p0[1]) : (p1[1] - p0[1]))) {
            FlyMail(self);
        }
        if (fn != 0) {
            ((void (*)(GObj *, void *, float))fn)(
                self, tgt, _DistGV(test_CURRENTROOT(self), test_CURRENTROOT(tgt)));
        }
        if (sub->actMode == 6) {
            _ACTWait(1);
            continue;
        }
        if (ACTWayMove_NextDetail(self, pos, p0, 0, 0) == 0) {
            return 0;
        }
        *(float *)((char *)pos + 0) = sub->wayNodeX;
        *(float *)((char *)pos + 4) = sub->wayNodeY;
        *(float *)((char *)pos + 8) = sub->wayNodeZ;
        if (((int)(((ActStatusWord *)&sub->wayFlags)->q >> 16)) & 1) {
            FlyMail(self);
        }
        if ((((int)(((ActStatusWord *)&sub->wayFlags)->q >> 16)) & 1) == 0 &&
            sub->wayGoalDist < range && sub->wayGoalHeight < 100.0f &&
            ((sub->wayGoalHeight < 0.0f) ? -sub->wayGoalHeight : sub->wayGoalHeight) < 200.0f) {
            return 1;
        }
        if (sub->wayGoalDist < 200.0f) {
            sub->stick.mag = 0.5f;
        } else if (ACTWay_IsMustWalkFromWay(self) != 0) {
            sub->stick.mag = 0.5f;
        } else {
            sub->stick.mag = 1.0f;
        }
        if (flag != 0) {
            SetMotionDirection(self, (float *)sub->dir);
            flag = 0;
        }
        _ACTWait(1);
    }
    /* disabled in retail: the motion-request timer and mail reports */
}

static int _ApproachTarget_Way_aug6(GObj *self, void *tgt, void *pos, void *fn, float range,
                                    unsigned char flag)
{
    float p0[4];
    float p1[4];
    float rp[4];
    Act *sub = GOBJ_ACT(self);
    int i;
    int ret;

    GetRootProjectionPosOfGObj(p0, tgt);
    GetRootProjectionPosOfGObj(p1, self);
    for (i = 0; i < PAL_JPNKORCNCHN(20, 20); i++) {
        if (IsSelectID_EnemyCtrl(ICO_RAW(int, self, 8, ((GObj *)self)->labelId)) != 0) {
            break;
        }
        _ACTWait(1);
    }
    ret = ACTWayMove_BeginDetail(self, p1, p0, tgt, 0, 0);
    if (ret == 0) {
        ret = waitEnemyFly(self);
        if (ret == 0) {
            return 0;
        }
    }
    while (1) {
        GetRootProjectionPosOfGObj(p0, tgt);
        GetRootProjectionPosOfGObj(p1, self);
        if (!(_DistSqGV(p1, p0) < 1440000.0f) ||
            240.0f < ((p1[1] - p0[1] < 0.0f) ? -(p1[1] - p0[1]) : (p1[1] - p0[1]))) {
            flyLimitMail(self, rp);
        }
        if (fn != 0) {
            ((void (*)(GObj *, void *, float))fn)(
                self, tgt, _DistGV(test_CURRENTROOT(self), test_CURRENTROOT(tgt)));
        }
        if (sub->actMode == 6) {
            _ACTWait(1);
            continue;
        }
        if (ACTWayMove_NextDetail(self, pos, p0, 0, 0) == 0) {
            if (waitEnemyFly(self) == 0) {
                return 0;
            }
        }
        *(float *)((char *)pos + 0) = sub->wayNodeX;
        *(float *)((char *)pos + 4) = sub->wayNodeY;
        *(float *)((char *)pos + 8) = sub->wayNodeZ;
        if (((int)(((ActStatusWord *)&sub->wayFlags)->q >> 16)) & 1) {
            if (debug_fly_limit_test != 0) {
                static int col[4] = {255, 100, 0, 128};

                MatrixDrive_PushMatrix();
                GetRootPosition(rp, self);
                _UnitMatrix(MatrixDrive_GetMatrix());
                MatrixDrive_TransMatrixV((char *)rp);
                gif_StartPacketPri(11);
                prim_DispWireSphere(100.0f, col, 4, 4);
                gif_EndPacket();
                MatrixDrive_PopMatrix();
            }
            FlyMail(self);
        }
        if (stage_no == 9 && CheckFloorAttribute(self, 0x100000) != 0 &&
            (tgt == (void *)boyGObj || tgt == (void *)((char *)girlGObj)) &&
            _DistxzSqGV(test_CURRENTROOT(self), test_CURRENTROOT(tgt)) < 40000.0f &&
            ((test_CURRENTROOT(self)[1] - test_CURRENTROOT(tgt)[1] < 0.0f)
                 ? -(test_CURRENTROOT(self)[1] - test_CURRENTROOT(tgt)[1])
                 : (test_CURRENTROOT(self)[1] - test_CURRENTROOT(tgt)[1])) < 150.0f) {
            return 1;
        }
        if ((((int)(((ActStatusWord *)&sub->wayFlags)->q >> 16)) & 1) == 0 &&
            sub->wayGoalDist < range && sub->wayGoalHeight < 100.0f &&
            ((sub->wayGoalHeight < 0.0f) ? -sub->wayGoalHeight : sub->wayGoalHeight) < 200.0f) {
            return 1;
        }
        if (sub->wayGoalDist < 200.0f) {
            sub->stick.mag = 0.5f;
        } else if (ACTWay_IsMustWalkFromWay(self) != 0) {
            sub->stick.mag = 0.5f;
        } else {
            sub->stick.mag = 1.0f;
        }
        if (flag != 0) {
            SetMotionDirection(self, (float *)sub->dir);
            flag = 0;
        }
        _ACTWait(1);
    }
    /* disabled in retail: the motion-request timer and mail reports */
    if (0) {
        debug_StdPrintfDummy("_ACTMotReqTimer wait\n");
        debug_StdPrintfDummy("_ACTMotReqTimer error loop\n");
        debug_StdPrintfDummy("\tmail[%d] can not accept\n");
    }
}

static int _ApproachTarget_Way(GObj *self, void *tgt, void *pos, void *fn, float range,
                               unsigned char flag)
{
    if (ICO_JUN26) {
        return _ApproachTarget_Way_jun26(self, tgt, pos, fn, range, flag);
    }
    if (ICO_NTSC) {
        return _ApproachTarget_Way_ntsc(self, tgt, pos, fn, range, flag);
    }
    if (ICO_AUG6) {
        return _ApproachTarget_Way_aug6(self, tgt, pos, fn, range, flag);
    }
    float p0[4];
    float p1[4];
    float rp[4];
    Act *sub = GOBJ_ACT(self);
    int i;
    int ret;

    GetRootProjectionPosOfGObj(p0, tgt);
    GetRootProjectionPosOfGObj(p1, self);
    for (i = 0; i < PAL_JPNKORCNCHN((60 - systemStatus[0] * 10) / systemStatus[1] * 40 / 60, 20);
         i++) {
        if (IsSelectID_EnemyCtrl(ICO_RAW(int, self, 8, ((GObj *)self)->labelId)) != 0) {
            break;
        }
        _ACTWait(1);
    }
    ret = ACTWayMove_BeginDetail(self, p1, p0, tgt, 0, 0);
    if (ret == 0) {
        ret = waitEnemyFly(self);
        if (ret == 0) {
            return 0;
        }
    }
    while (1) {
        GetRootProjectionPosOfGObj(p0, tgt);
        GetRootProjectionPosOfGObj(p1, self);
        if (!(_DistSqGV(p1, p0) < 1440000.0f) ||
            140.0f < ((p1[1] - p0[1] < 0.0f) ? -(p1[1] - p0[1]) : (p1[1] - p0[1]))) {
            flyLimitMail(self, rp);
        }
        if (fn != 0) {
            ((void (*)(GObj *, void *, float))fn)(
                self, tgt, _DistGV(test_CURRENTROOT(self), test_CURRENTROOT(tgt)));
        }
        if (sub->actMode == 6) {
            _ACTWait(1);
            continue;
        }
        if (ACTWayMove_NextDetail(self, pos, p0, 0, 0) == 0) {
            if (waitEnemyFly(self) == 0) {
                return 0;
            }
        }
        *(float *)((char *)pos + 0) = sub->wayNodeX;
        *(float *)((char *)pos + 4) = sub->wayNodeY;
        *(float *)((char *)pos + 8) = sub->wayNodeZ;
        if (((int)(((ActStatusWord *)&sub->wayFlags)->q >> 17)) & 1) {
            if (debug_fly_limit_test != 0) {
                static int col[4] = {255, 100, 0, 128};

                MatrixDrive_PushMatrix();
                GetRootPosition(rp, self);
                _UnitMatrix(MatrixDrive_GetMatrix());
                MatrixDrive_TransMatrixV((char *)rp);
                gif_StartPacketPri(11);
                prim_DispWireSphere(100.0f, col, 4, 4);
                gif_EndPacket();
                MatrixDrive_PopMatrix();
            }
            FlyMail(self);
        }
        if (ICO_RAW(int, self, 8, ((GObj *)self)->labelId) == PAL_JPNKORCNCHN(0xEAD, 3734) &&
            (((int)(sub->flags20.ll >> 39)) & 1)) {
            FlyMail(self);
        }
        if (stage_no == 9 && CheckFloorAttribute(self, 0x100000) != 0 &&
            (tgt == (void *)boyGObj || tgt == (void *)((char *)girlGObj)) &&
            _DistxzSqGV(test_CURRENTROOT(self), test_CURRENTROOT(tgt)) < 40000.0f &&
            ((test_CURRENTROOT(self)[1] - test_CURRENTROOT(tgt)[1] < 0.0f)
                 ? -(test_CURRENTROOT(self)[1] - test_CURRENTROOT(tgt)[1])
                 : (test_CURRENTROOT(self)[1] - test_CURRENTROOT(tgt)[1])) < 150.0f) {
            return 1;
        }
        if (tgt == (void *)((char *)girlGObj) && _DistxzSqGV(p1, p0) < 10000.0f &&
            ((p1[1] - p0[1] < 0.0f) ? -(p1[1] - p0[1]) : (p1[1] - p0[1])) < 50.0f &&
            WayMove_CheckCollis(p1, p0, 0, 0) == 0) {
            return 1;
        }
        if ((((int)(((ActStatusWord *)&sub->wayFlags)->q >> 17)) & 1) == 0 &&
            sub->wayGoalDist < range && sub->wayGoalHeight < 100.0f &&
            ((sub->wayGoalHeight < 0.0f) ? -sub->wayGoalHeight : sub->wayGoalHeight) < 200.0f) {
            return 1;
        }
        if (sub->wayGoalDist < 200.0f) {
            sub->stick.mag = 0.5f;
        } else if (ACTWay_IsMustWalkFromWay(self) != 0) {
            sub->stick.mag = 0.5f;
        } else {
            sub->stick.mag = 1.0f;
        }
        if (flag != 0) {
            SetMotionDirection(self, (float *)sub->dir);
            flag = 0;
        }
        _ACTWait(1);
    }
    /* disabled in retail: the motion-request timer and mail reports */
    if (0) {
        debug_StdPrintfDummy("_ACTMotReqTimer wait\n");
        debug_StdPrintfDummy("_ACTMotReqTimer error loop\n");
        debug_StdPrintfDummy("\tmail[%d] can not accept\n");
    }
}

inline int _ApproachTarget(GObj *self, void *tgt, void *pos, void *fn, float range,
                           unsigned char flag)
{
    if (GOBJ_ACT(self)->enemy->liftKind != 3) {
        return _ApproachTarget_Way(self, tgt, pos, fn, range, flag);
    } else {
        return _ApproachTarget_Boss(self, tgt, pos, fn, range, flag);
    }
}

inline int isEnemyKidnapEnable(GObj *self)
{
    if (GOBJ_ACT(self)->enemy->liftKind == 0) {
        return 0;
    }
    return actEnemyFlagCheckActive(self);
}

static inline int GetEnemyType_jun26(float x, float y, float z)
{
    float size[5] = {0.6f, 1.1f, 2.2f, 9.9f, -1.0f};
    int i;

    for (i = 0; 0.0f < size[i]; i++) {
        if (x < size[i]) {
            return i;
        }
    }
    return 3;
}

inline int GetEnemyType(float x, float y, float z)
{
    if (ICO_JUN26) {
        return GetEnemyType_jun26(x, y, z);
    }
    return 1;
}

inline int GetEnemyTypeFromGObj(GObj *obj)
{
    return GOBJ_ACT(obj)->enemy->liftKind;
}

inline int GetMotherGeneratorLabelAskEnemy(GObj *enemy)
{
    return GOBJ_WORK(enemy)->motherLabel;
}

inline GObj *GetMotherGeneratorGObjAskEnemy(GObj *enemy)
{
    return GOBJ_WORK(enemy)->motherGObj;
}

/* the bit-51 store to the actor word is a union access, the four 0.05f
 * stores go through a union view of the gobj+0x15C slot, and each life pair
 * is one chained assignment */
static void actEnemyStart_ntsc(GObj *self)
{
    Act *act;
    int alive;
    float life;

    debug_StdPrintfDummy("actEnemyStart:%p\n", self);
    act = actInitialize(self);
    actInitialize_ext_charcter(self);
    actInitialize_only_charcter((char *)self);
    actInitialize_geo(self);
    if (ICO_RAW(int, self, 8, ((GObj *)self)->labelId) == 3453) {
        act->flags20.ll = act->flags20.ll | 0x20000;
    }
    ACTGame_LwsEffectInit(self);
    ACTParaStatus_Init(self);
    _ACTCharStatus_Init((int **)self);
    GOBJ_WORK(self)->bga = InitMultiBgaManager(1);
    {
        EnemyStartRec p[4] = {
            {0, 30, 18, 90, 0, _ACTGame_GetParamF(18), 341.0f, 1},
            {1, 0, 18, 50, 0, _ACTGame_GetParamF(19), 341.0f, 0},
            {2, 29, 22, 25, 50, _ACTGame_GetParamF(20), 341.0f, 0},
            {2, 28, 22, 0, 100, 3.40282347e+38f /* FLT_MAX */, 342.0f, 1},
        };
        unsigned long long bit;

        GOBJ_ACT(self)->enemy->bodySize = GOBJ_SUB(self)->nodes->scale[0];
        GOBJ_ACT(self)->enemy->liftKind = 1;
        GOBJ_ACT(self)->enemy->sizeClass = p[1].sizeClass;
        GOBJ_ACT(self)->enemy->paraStatus = p[1].paraStatus;
        GOBJ_ACT(self)->enemy->clingNode = p[1].clingNode;
        GOBJ_ACT(self)->enemy->attackChance = p[1].attackChance;
        GOBJ_ACT(self)->enemy->attackChance2 = p[1].attackChance2;
        act->maxLife = p[1].maxLife;
        GOBJ_ACT(self)->enemy->bodyslamMail = (int)p[1].bodyslamMail;
        GOBJ_ACT(self)->enemy->bossLife = 3;
        bit = p[1].noGuard;
        act->flags18.ll = (act->flags18.ll & ~(1ULL << 46)) | ((bit & 1) << 46);
    }
    if (GOBJ_ACT(self)->enemy->liftKind == 3) {
        ICO_RAW(float, (ICO_RAWP(EnemySubSlot *, self, 0x15C, (EnemySubSlot *)&self->dobj))->p,
                0x45C, GOBJ_SUB(self)->root.ikRate0) = 0.05f;
        ICO_RAW(float, (ICO_RAWP(EnemySubSlot *, self, 0x15C, (EnemySubSlot *)&self->dobj))->p,
                0x460, GOBJ_SUB(self)->root.handRate) = 0.05f;
        ICO_RAW(float, (ICO_RAWP(EnemySubSlot *, self, 0x15C, (EnemySubSlot *)&self->dobj))->p,
                0x464, GOBJ_SUB(self)->root.ikRate1) = 0.05f;
        ICO_RAW(float, (ICO_RAWP(EnemySubSlot *, self, 0x15C, (EnemySubSlot *)&self->dobj))->p,
                0x468, GOBJ_SUB(self)->root.ikRate2) = 0.05f;
    }
    GOBJ_ACT(self)->enemy->battleType = debug_enemy_battle_type;
    setBattleStatus(self);
    alive = 0;
    if (actEnemyFlagCheckDead(self) != 0) {
        alive = 1;
    }
    /* PC port: No Shadows: every Shadow of the room starts as a killed one does (actCommonDie:
       the dead bit 18, then actEnemyHyde below: out of sight with the display bit 21 clear,
       which EnemyDL and the pits' callers read): a script waiting for no live Shadow
       (scpCheckExistAliveEnemy, actEnemyFlagCheckDead) passes, nothing calls one out
       (generator.c), and the generator packet a save writes holds them as killed ones */
    if (ico_no_shadows_hold(((GObj *)self)->labelId, alive)) {
        actEnemyFlagOnDead(self);
        alive = 1;
    }
    if (alive != 0) {
        act->flags18.ll = act->flags18.ll & ~(1LL << 32);
        act->flags18.ll = act->flags18.ll & ~(1LL << 33);
    }
    _ACTWait(1);
    act->mainMail = (ActMail *)&actIntrList[67];
    if (debug_brain_flag != 0 && ico_variant_shadow_brain()) {
        actCreateSubThread((void *)subEnemyBrainMain, 20);
    }
    actCreateSubThread((void *)subEnemyControl, 21);
    actCreateSubThread((void *)subEnemyCollision, 21);
    actCreateSubThread((void *)subCommonIdle, 21);
    act->mail = (ActMail *)&actIntrList[72];
    *(ActKind *)&act->actKind = ACT_KIND_ENEMY;
    life = GetEnemyDefLife(self);
    act->life = act->maxLife = life;
    if (life < 10.0f) {
        act->life = act->maxLife = 10.0f;
    }
    act->wayMode = 0;
    ACTSendMailCorrect(self, 183);
    if (alive != 0) {
        actEnemyHyde(self);
    }
    _ACTWait(0);
}

static void actEnemyStart_jun26(GObj *self)
{
    Act *act;
    int alive;
    float life;

    debug_StdPrintfDummy("actEnemyStart:%p\n", self);
    act = actInitialize(self);
    actInitialize_ext_charcter(self);
    actInitialize_only_charcter((char *)self);
    actInitialize_geo(self);
    ACTGame_LwsEffectInit(self);
    ACTParaStatus_Init(self);
    _ACTCharStatus_Init((int **)self);
    GOBJ_WORK(self)->bga = InitMultiBgaManager(1);
    {
        EnemyStartRec p[4] = {
            {0, 30, 18, 90, 0, _ACTGame_GetParamF(15), 321.0f, 1},
            {1, 0, 18, 50, 0, _ACTGame_GetParamF(16), 321.0f, 0},
            {2, 29, 22, 25, 50, _ACTGame_GetParamF(17), 321.0f, 0},
            {2, 28, 22, 0, 100, 3.40282347e+38f /* FLT_MAX */, 322.0f, 1},
        };
        unsigned long long bit;
        float size = GOBJ_SUB(self)->nodes->scale[0];
        int kind = GetEnemyType(size, 0.0f, 0.0f); /* y and z are not read */

        GOBJ_ACT(self)->enemy->bodySize = size;
        GOBJ_ACT(self)->enemy->liftKind = kind;
        GOBJ_ACT(self)->enemy->sizeClass = p[kind].sizeClass;
        GOBJ_ACT(self)->enemy->paraStatus = p[kind].paraStatus;
        GOBJ_ACT(self)->enemy->clingNode = p[kind].clingNode;
        GOBJ_ACT(self)->enemy->attackChance = p[kind].attackChance;
        GOBJ_ACT(self)->enemy->attackChance2 = p[kind].attackChance2;
        act->maxLife = p[kind].maxLife;
        GOBJ_ACT(self)->enemy->bodyslamMail = (int)p[kind].bodyslamMail;
        GOBJ_ACT(self)->enemy->bossLife = 3;
        bit = p[kind].noGuard;
        act->flags18.ll = (act->flags18.ll & ~(1ULL << 45)) | ((bit & 1) << 45);
    }
    if (GOBJ_ACT(self)->enemy->liftKind == 3) {
        ICO_RAW(float, (ICO_RAWP(EnemySubSlot *, self, 0x15C, (EnemySubSlot *)&self->dobj))->p,
                0x45C, GOBJ_SUB(self)->root.ikRate0) = 0.05f;
        ICO_RAW(float, (ICO_RAWP(EnemySubSlot *, self, 0x15C, (EnemySubSlot *)&self->dobj))->p,
                0x460, GOBJ_SUB(self)->root.handRate) = 0.05f;
        ICO_RAW(float, (ICO_RAWP(EnemySubSlot *, self, 0x15C, (EnemySubSlot *)&self->dobj))->p,
                0x464, GOBJ_SUB(self)->root.ikRate1) = 0.05f;
        ICO_RAW(float, (ICO_RAWP(EnemySubSlot *, self, 0x15C, (EnemySubSlot *)&self->dobj))->p,
                0x468, GOBJ_SUB(self)->root.ikRate2) = 0.05f;
    }
    GOBJ_ACT(self)->enemy->battleType = debug_enemy_battle_type;
    setBattleStatus(self);
    alive = 0;
    if (actEnemyFlagCheckDead(self) != 0) {
        alive = 1;
    }
    /* PC port: No Shadows: every Shadow of the room starts as a killed one does (actCommonDie:
       the dead bit 18, then actEnemyHyde below: out of sight with the display bit 21 clear,
       which EnemyDL and the pits' callers read): a script waiting for no live Shadow
       (scpCheckExistAliveEnemy, actEnemyFlagCheckDead) passes, nothing calls one out
       (generator.c), and the generator packet a save writes holds them as killed ones */
    if (ico_no_shadows_hold(((GObj *)self)->labelId, alive)) {
        actEnemyFlagOnDead(self);
        alive = 1;
    }
    if (alive != 0) {
        act->flags18.ll = act->flags18.ll & ~(1LL << 32);
    }
    _ACTWait(1);
    act->mainMail = (ActMail *)&actIntrList[65];
    if (debug_brain_flag != 0 && ico_variant_shadow_brain()) {
        actCreateSubThread((void *)subEnemyBrainMain, 20);
    }
    actCreateSubThread((void *)subEnemyControl, 21);
    actCreateSubThread((void *)subEnemyCollision, 21);
    actCreateSubThread((void *)subCommonIdle, 21);
    act->mail = (ActMail *)&actIntrList[70];
    *(ActKind *)&act->actKind = ACT_KIND_ENEMY;
    life = GetEnemyDefLife(self);
    act->life = act->maxLife = life;
    if (life < 10.0f) {
        act->life = act->maxLife = 10.0f;
    }
    act->wayMode = 0;
    ACTSendMailCorrect(self, 177);
    if (alive != 0) {
        actEnemyHyde(self);
    }
    _ACTWait(0);
}

static void actEnemyStart_aug6(GObj *self)
{
    Act *act;
    int alive;
    float life;

    debug_StdPrintfDummy("actEnemyStart:%p\n", self);
    act = actInitialize(self);
    actInitialize_ext_charcter(self);
    actInitialize_only_charcter((char *)self);
    actInitialize_geo(self);
    ACTGame_LwsEffectInit(self);
    ACTParaStatus_Init(self);
    _ACTCharStatus_Init((int **)self);
    GOBJ_WORK(self)->bga = InitMultiBgaManager(1);
    {
        EnemyStartRec p[4] = {
            {0, 30, 18, 90, 0, _ACTGame_GetParamF(18), 337.0f, 1},
            {1, 0, 18, 50, 0, _ACTGame_GetParamF(19), 337.0f, 0},
            {2, 29, 22, 25, 50, _ACTGame_GetParamF(20), 337.0f, 0},
            {2, 28, 22, 0, 100, 3.40282347e+38f /* FLT_MAX */, 338.0f, 1},
        };
        unsigned long long bit;

        GOBJ_ACT(self)->enemy->bodySize = GOBJ_SUB(self)->nodes->scale[0];
        GOBJ_ACT(self)->enemy->liftKind = 1;
        GOBJ_ACT(self)->enemy->sizeClass = p[1].sizeClass;
        GOBJ_ACT(self)->enemy->paraStatus = p[1].paraStatus;
        GOBJ_ACT(self)->enemy->clingNode = p[1].clingNode;
        GOBJ_ACT(self)->enemy->attackChance = p[1].attackChance;
        GOBJ_ACT(self)->enemy->attackChance2 = p[1].attackChance2;
        act->maxLife = p[1].maxLife;
        GOBJ_ACT(self)->enemy->bodyslamMail = (int)p[1].bodyslamMail;
        GOBJ_ACT(self)->enemy->bossLife = 3;
        bit = p[1].noGuard;
        act->flags18.ll = (act->flags18.ll & ~(1ULL << 46)) | ((bit & 1) << 46);
    }
    if (GOBJ_ACT(self)->enemy->liftKind == 3) {
        ICO_RAW(float, (ICO_RAWP(EnemySubSlot *, self, 0x15C, (EnemySubSlot *)&self->dobj))->p,
                0x45C, GOBJ_SUB(self)->root.ikRate0) = 0.05f;
        ICO_RAW(float, (ICO_RAWP(EnemySubSlot *, self, 0x15C, (EnemySubSlot *)&self->dobj))->p,
                0x460, GOBJ_SUB(self)->root.handRate) = 0.05f;
        ICO_RAW(float, (ICO_RAWP(EnemySubSlot *, self, 0x15C, (EnemySubSlot *)&self->dobj))->p,
                0x464, GOBJ_SUB(self)->root.ikRate1) = 0.05f;
        ICO_RAW(float, (ICO_RAWP(EnemySubSlot *, self, 0x15C, (EnemySubSlot *)&self->dobj))->p,
                0x468, GOBJ_SUB(self)->root.ikRate2) = 0.05f;
    }
    GOBJ_ACT(self)->enemy->battleType = debug_enemy_battle_type;
    setBattleStatus(self);
    alive = 0;
    if (actEnemyFlagCheckDead(self) != 0) {
        alive = 1;
    }
    /* PC port: No Shadows: every Shadow of the room starts as a killed one does (actCommonDie:
       the dead bit 18, then actEnemyHyde below: out of sight with the display bit 21 clear,
       which EnemyDL and the pits' callers read): a script waiting for no live Shadow
       (scpCheckExistAliveEnemy, actEnemyFlagCheckDead) passes, nothing calls one out
       (generator.c), and the generator packet a save writes holds them as killed ones */
    if (ico_no_shadows_hold(((GObj *)self)->labelId, alive)) {
        actEnemyFlagOnDead(self);
        alive = 1;
    }
    if (alive != 0) {
        act->flags18.ll = act->flags18.ll & ~(1LL << 32);
        act->flags18.ll = act->flags18.ll & ~(1LL << 33);
    }
    _ACTWait(1);
    act->mainMail = (ActMail *)&actIntrList[67];
    if (debug_brain_flag != 0 && ico_variant_shadow_brain()) {
        actCreateSubThread((void *)subEnemyBrainMain, 20);
    }
    actCreateSubThread((void *)subEnemyControl, 21);
    actCreateSubThread((void *)subEnemyCollision, 21);
    actCreateSubThread((void *)subCommonIdle, 21);
    act->mail = (ActMail *)&actIntrList[72];
    *(ActKind *)&act->actKind = ACT_KIND_ENEMY;
    life = GetEnemyDefLife(self);
    act->life = act->maxLife = life;
    if (life < 10.0f) {
        act->life = act->maxLife = 10.0f;
    }
    act->wayMode = 0;
    ACTSendMailCorrect(self, 180);
    if (alive != 0) {
        actEnemyHyde(self);
    }
    _ACTWait(0);
}

void actEnemyStart(GObj *self)
{
    if (ICO_JUN26) {
        actEnemyStart_jun26(self);
        return;
    }
    if (ICO_NTSC) {
        actEnemyStart_ntsc(self);
        return;
    }
    if (ICO_AUG6) {
        actEnemyStart_aug6(self);
        return;
    }
    Act *act;
    int alive;
    float life;

    debug_StdPrintfDummy("actEnemyStart:%p\n", self);
    act = actInitialize(self);
    actInitialize_ext_charcter(self);
    actInitialize_only_charcter((char *)self);
    actInitialize_geo(self);
    if (ICO_RAW(int, self, 8, ((GObj *)self)->labelId) == PAL_JPNKORCNCHN(3757, 3734)) {
        act->flags20.ll = act->flags20.ll | 0x40000000;
    }
    ACTGame_LwsEffectInit(self);
    ACTParaStatus_Init(self);
    _ACTCharStatus_Init((int **)self);
    GOBJ_WORK(self)->bga = InitMultiBgaManager(1);
    {
        EnemyStartRec p[4] = {
            {0, 35, 18, 90, 0, _ACTGame_GetParamF(20), 369.0f, 1},
            {1, 0, 18, 50, 0, _ACTGame_GetParamF(21), 369.0f, 0},
            {2, 34, 22, 25, 50, _ACTGame_GetParamF(22), 369.0f, 0},
            {2, 33, 22, 0, 100, 3.40282347e+38f /* FLT_MAX */, 370.0f, 1},
        };
        unsigned long long bit;

        GOBJ_ACT(self)->enemy->bodySize = GOBJ_SUB(self)->nodes->scale[0];
        GOBJ_ACT(self)->enemy->liftKind = 1;
        GOBJ_ACT(self)->enemy->sizeClass = p[1].sizeClass;
        GOBJ_ACT(self)->enemy->paraStatus = p[1].paraStatus;
        GOBJ_ACT(self)->enemy->clingNode = p[1].clingNode;
        GOBJ_ACT(self)->enemy->attackChance = p[1].attackChance;
        GOBJ_ACT(self)->enemy->attackChance2 = p[1].attackChance2;
        act->maxLife = p[1].maxLife;
        GOBJ_ACT(self)->enemy->bodyslamMail = (int)p[1].bodyslamMail;
        GOBJ_ACT(self)->enemy->bossLife = 3;
        bit = p[1].noGuard;
        act->flags18.ll = (act->flags18.ll & ~(1ULL << 51)) | ((bit & 1) << 51);
    }
    if (GOBJ_ACT(self)->enemy->liftKind == 3) {
        ICO_RAW(float, (ICO_RAWP(EnemySubSlot *, self, 0x15C, (EnemySubSlot *)&self->dobj))->p,
                0x45C, GOBJ_SUB(self)->root.ikRate0) = 0.05f;
        ICO_RAW(float, (ICO_RAWP(EnemySubSlot *, self, 0x15C, (EnemySubSlot *)&self->dobj))->p,
                0x460, GOBJ_SUB(self)->root.handRate) = 0.05f;
        ICO_RAW(float, (ICO_RAWP(EnemySubSlot *, self, 0x15C, (EnemySubSlot *)&self->dobj))->p,
                0x464, GOBJ_SUB(self)->root.ikRate1) = 0.05f;
        ICO_RAW(float, (ICO_RAWP(EnemySubSlot *, self, 0x15C, (EnemySubSlot *)&self->dobj))->p,
                0x468, GOBJ_SUB(self)->root.ikRate2) = 0.05f;
    }
    GOBJ_ACT(self)->enemy->battleType = debug_enemy_battle_type;
    setBattleStatus(self);
    alive = 0;
    if (actEnemyFlagCheckDead(self) != 0) {
        alive = 1;
    }
    /* PC port: No Shadows: every Shadow of the room starts as a killed one does (actCommonDie:
       the dead bit 18, then actEnemyHyde below: out of sight with the display bit 21 clear,
       which EnemyDL and the pits' callers read): a script waiting for no live Shadow
       (scpCheckExistAliveEnemy, actEnemyFlagCheckDead) passes, nothing calls one out
       (generator.c), and the generator packet a save writes holds them as killed ones */
    if (ico_no_shadows_hold(((GObj *)self)->labelId, alive)) {
        actEnemyFlagOnDead(self);
        alive = 1;
    }
    if (alive != 0) {
        act->flags18.ll = act->flags18.ll & ~(1LL << 32);
        act->flags18.ll = act->flags18.ll & ~(1LL << 33);
    }
    _ACTWait(1);
    GOBJ_WORK(self)->motherLabel =
        GetMotherGenerator(ICO_RAW(int, self, 8, ((GObj *)self)->labelId));
    if (GOBJ_WORK(self)->motherLabel != -1) {
        GOBJ_WORK(self)->motherGObj = isysGObjSearchFromObjLayoutID(GOBJ_WORK(self)->motherLabel);
    }
    act->mainMail = (ActMail *)&actIntrList[74];
    if (debug_brain_flag != 0 && ico_variant_shadow_brain()) {
        actCreateSubThread((void *)subEnemyBrainMain, 20);
    }
    actCreateSubThread((void *)subEnemyControl, 21);
    actCreateSubThread((void *)subEnemyCollision, 21);
    actCreateSubThread((void *)subCommonIdle, 21);
    act->mail = (ActMail *)&actIntrList[79];
    *(ActKind *)&act->actKind = ACT_KIND_ENEMY;
    life = getEnemyRestartLife(self);
    act->life = act->maxLife = life;
    if (life < 10.0f) {
        act->life = act->maxLife = 10.0f;
    }
    act->wayMode = 0;
    ACTSendMailCorrect(self, 199);
    if (alive != 0) {
        actEnemyHyde(self);
    }
    _ACTWait(0);
}

static void subEnemyBrain_Irregular_ntscaug6jun26(GObj *volatile self)
{
    /* the EE read the doubleword at Act 0x20 through a view of the Act:
       Act.flags20 */
    GOBJ_ACT(self)->flags20.ll &= ~PAL_NTSCAUG6JUN26(
        1ULL << 34,
        1ULL
            << 32); /* PC port: the carry-failed bit (the 2001 builds keep it in bit 32 of the word at 0x150) */
    eBrainSendMes(self, 4);
    if (isEnemyCarriedByGirl(self)) {
        afterCommonCarry(self);
    }
    while (1) {
        _ACTWait(30);
        _BrainMode_SetDirect(self, 0, 0);
    }
}

inline void subEnemyBrain_Irregular(GObj *volatile self)
{
    if (ICO_NTSCAUG6JUN26) {
        subEnemyBrain_Irregular_ntscaug6jun26(self);
        return;
    }
    /* the EE read the doubleword at Act 0x20 through a view of the Act:
       Act.flags20 */
    GOBJ_ACT(self)->flags20.ll &= ~(1LL << 34);
    eBrainSendMes(self, 4);
    if (isEnemyCarriedByGirl(self)) {
        afterCommonCarry(self);
    }
    while (1) {
        _ACTWait(30);
        _BrainMode_SetDirect(self, 0, 0);
    }
}

void subEnemyBrain_Attack(GObj *volatile self)
{
    int i;

    for (i = 0; i < (60 - systemStatus[0] * 10) / systemStatus[1] / 6; i++) {
        enemyDodgeSendMail(self);
        _DoAwait(self);
        if (_MustChase(self) != 0) {
            break;
        }
        _ACTWait(1);
    }
    for (i = 0; i < (60 - systemStatus[0] * 10) / systemStatus[1] * 100 / 60; i++) {
        if (!ICO_JUN26) {
            if (i < (60 - systemStatus[0] * 10) / systemStatus[1] * 50 / 60) {
                enemyDodgeSendMail(self);
            }
        }
        _DoAwait(self);
        if ((60 - systemStatus[0] * 10) / systemStatus[1] * 80 / 60 < i) {
            if (_MustChase(self) != 0) {
                break;
            }
        }
        _ACTWait(1);
    }
    _BrainMode_SetDirect(self, 0, 0);
    _ACTWait(0);
}

void subEnemyBrain_Cling(GObj *volatile self)
{
    Act *sub = GOBJ_ACT(self);
    ICO_WORD_PTR(GObj *) tgt = GOBJ_ACT(self)->enemy->target;
    float v[4];

    GOBJ_ACT(self)->enemy->clingReq = tgt;
    _OrientXZGV(v, test_CURRENTROOT((GObj *)tgt), test_CURRENTROOT(self));
    sub->dir[0] = v[0];
    sub->dir[1] = v[1];
    sub->dir[2] = v[2];
    SetMotionDirection((void *)self, v);
    ACTSendMailCorrect((void *)self, PAL_NTSC_AUG6_JUN26(0xC2, 181, 178, 175));
    _ACTWait(1);
    _ACTWait(1);
    while (1) {
        if (sub->actMode == 4 || sub->actMode == PAL_NTSCAUG6JUN26(0x10, 16)) {
            if (_DistSqGV(test_CURRENTROOT((GObj *)tgt), test_CURRENTROOT(self)) < 3600.0f) {
                ACTSendMailCorrect((void *)self, PAL_NTSC_AUG6_JUN26(0xD0, 192, 189, 186));
            }
        } else {
            _ACTWait(30);
            _BrainMode_SetDirect(self, 0, 0);
        }
        _ACTWait(1);
    }
}

inline void subEnemyBrain_Shoulder(GObj *volatile self)
{
    float *dir = (float *)GOBJ_ACT(self)->dir;
    float *girl = test_CURRENTROOT((girlGObj));
    float *me = test_CURRENTROOT(self);
    _OrientXZGV(dir, girl, me);
    SetMotionDirection((void *)self, dir);
    ACTSendMailCorrect((void *)self, PAL_NTSC_AUG6_JUN26(0x162, 326, 322, 311));
    while (1) {
        _ACTWait(120);
        _BrainMode_SetDirect(self, 0, 0);
    }
}

inline void subEnemyBrain_Pickup(GObj *volatile self)
{
    ACTSendMailCorrect((void *)self, PAL_NTSC_AUG6_JUN26(0x16C, 336, 332, 316));
    while (1) {
        _ACTWait(120);
        _BrainMode_SetDirect(self, 0, 0);
    }
}

inline void subEnemyBrain_Bodyslam(GObj *volatile self)
{
    if (GOBJ_ACT(self)->enemy->liftKind == 3) {
        ACTSendMailCorrect((void *)self, PAL_NTSC_AUG6_JUN26(0x175, 345, 341, 325));
    } else {
        ACTSendMailCorrect((void *)self, PAL_NTSC_AUG6_JUN26(0x173, 343, 339, 323));
    }
    while (1) {
        _ACTWait(120);
        _BrainMode_SetDirect(self, 0, 0);
    }
}
