#include "debug.h"
#include "enemy_act.h"
#include "itou_boss.h"
#include "camera-root.h"
#include "ebrain.h"
#include "gflag.h"
#include "matrixDrive.h"
#include "motionManager2.h"
#include <string.h>
#include "warpGirl.h"
/* header prototypes (order fixes the inline tail) */
#include "backStage.h"
#include <libvu0.h>
#include <stdlib.h>
#include "boyact.h"
#include "geometryManager.h"
#include "layout_texture.h"
#include "Matrix.h"
#include "gobj.h"
#include "way_kidnap.h"
#include "main.h"
#include "gamesys.h"

/* the enemy the heroine is carried off by */
GObj *backStageGirlTargetEnemyGop = 0;

/* .sbss: the off-stage kidnap state, in the order backStageSave writes it to
   the memory card. */
static int kidnapState; /* derived name */ /* 0 idle, 1 counting down to the grab, 2 carrying */

static int kidnapTime; /* derived name */ /* frames left before the heroine is taken */

static int carryTime; /* derived name */ /* frames left before the nest is reached */

/* index of the carrier in the gamesys object-info table */
static int kidnapObjIdx; /* derived name */

static float enemyDist; /* derived name */ /* distance from the heroine to the nearest enemy */

static float nestDist; /* derived name */ /* route length from the carrier to the nest */

static float enemySec; /* derived name */ /* enemyDist scaled to seconds */

static float nestSec; /* derived name */ /* nestDist scaled to seconds */

/* the boy has already been told the heroine is in trouble */
static int pinchTold; /* derived name */

/* .bss: the nest position the carrier walks to */
static float nestPos[4]; /* derived name */

/* the carrier walks the waypoint route instead of a generator */
static int wayKidnap; /* derived name */

/* generator.h, which this TU does not include, declares both with a
   short *; this TU passes the int * work words of a GamesysObjInfo */
extern void SetInfoSpKidnapGenerator(int *info);
extern void SetInfoSpKidnapEnemy(int *work);
/* port/game/options.c: [gameplay] yorda_safe */
extern int ico_opt_yorda_safe(void);
/* PC port: port/game/no_shadows.h: No Shadows (the journey's Customize row): 1 while it is on;
   called every tick, it also prints the room's Shadows-held-back line */
extern int ico_no_shadows_tick(int stage);

#include "eeword.h"
#include "ios.h"
#include "memory.h"
#include <stdio.h>

/* Port.  backStageSave
 * writes the carrier, a GObj *, into the save image as 4 bytes: on the PS2
 * the EE address of its entry in the GObj table (gobj.c), 0x174 bytes an
 * entry.  The table is the first block allocated in the stage partition
 * after each stage's reset (StageManager.c's stop_free_resources, then
 * stage_initialize's iosOmInit), so on the PS2 it always sits at 0x810230.
 * The host writes the same number, from the entry's index, and maps a
 * loaded number back to the entry with the same index, so the save holds
 * the PS2's bytes on every host. */
#define BS_EE_GOBJ_TABLE 0x810230 /* port */
#define BS_EE_GOBJ_SIZE 0x174     /* port: sizeof(GObj) on the EE */
#define BS_GOBJ_MAX 320           /* port: iosOmInit's isysGObjInit(320) */

/* the GObj table: the stage partition's first block, which gobj.c
   allocated at line 174 */
static GObj *bsGObjTable(void) /* port */
{
    static int warned;
    IosMemNode *node = (IosMemNode *)ios_partition_isys->start;

    if (node->line != 174 && warned == 0) {
        fprintf(stderr,
                "backStage: the stage partition's first block is not the GObj table "
                "(line %d); the save word may not match the PS2's\n",
                node->line);
        warned = 1;
    }
    return (GObj *)(node + 1);
}

/* the save word for g: 0, or the PS2 address of its table entry */
static int bsGObjToSaveWord(GObj *g) /* port */
{
    GObj *tbl;

    if (g == 0) {
        return 0;
    }
    tbl = bsGObjTable();
    if (g < tbl || g >= tbl + BS_GOBJ_MAX) {
        return ICO_EEW(g);
    }
    return BS_EE_GOBJ_TABLE + (int)(g - tbl) * BS_EE_GOBJ_SIZE;
}

/* the object for save word w: the table entry its PS2 address names; a word
   that names no entry is read back as the PS2 would, as an address */
static GObj *bsSaveWordToGObj(int w) /* port */
{
    unsigned int off = (unsigned int)w - BS_EE_GOBJ_TABLE;

    if (w == 0) {
        return 0;
    }
    if (off % BS_EE_GOBJ_SIZE == 0 && off / BS_EE_GOBJ_SIZE < BS_GOBJ_MAX) {
        return bsGObjTable() + off / BS_EE_GOBJ_SIZE;
    }
    return ICO_EEPTR(GObj *, w);
}

inline void backStageProcessInit(void)
{
    backStageGirlTargetEnemyGop = 0;
    kidnapObjIdx = -1;
    kidnapState = 0;
    pinchTold = 0;
}

inline void backStageDebugTimeZero(void)
{
    kidnapTime = 0;
}

static void backStageProcessOutStage_ntsc(void)
{
    Vec16 a;
    Vec16 b;
    int done;
    int i;
    int gen;
    void *p;
    GObj *o;

    done = 0;
    if (gflagChk(361) != 0) {
        kidnapState = 0;
        done = 1;
    }
    if (gameSysObjInfo[1].stage == stage_no && done == 0) {
        debug_StdPrintfDummy("girl nokori");
        pinchTold = 0;
        kidnapObjIdx = -1;
        for (i = 2; i < 22; i++) {
            if (gameSysObjInfo[i].no == 0) {
                continue;
            }
            if (gameSysObjInfo[i].stage != stage_no) {
                continue;
            }
            if (gameSysObjInfo[i].work[0] == 4) {
                kidnapObjIdx = i;
                break;
            }
        }
        kidnapState = 0;
        wayKidnap = 0;
        if (kidnapObjIdx < 0) {
            GObj *e = NearestEnemyFromGirl(&enemyDist);

            if (e != 0) {
                Act *m;

                kidnapState = 1;
                enemySec = enemyDist / 160.0f;
                kidnapTime =
                    (int)(enemySec * (float)((60 - systemStatus[0] * 10) / systemStatus[1]));
                m = GOBJ_ACT(e);
                kidnapObjIdx =
                    (unsigned int)((char *)gamesysObjInfoPosSetStage(e, m->infoPos, 0, stage_no) -
                                   (char *)gameSysObjInfo) >>
                    6;
            }
        } else {
            kidnapState = 2;
            pinchTold = 1;
        }
        if (kidnapState == 1 || kidnapState == 2) {
            gen = eBrainGetTargetGeneratorFromLabel(gameSysObjInfo[kidnapObjIdx].no);
            p = isysGObjSearchFromObjLayoutID(gen);
            if (p == 0) {
                kidnapState = 0;
            } else {
                GetRootPosition(a.f, p);
                GetRootPosition(b.f, girlGObj);
                nestDist = WayLengthOfPos_Pos(a.f, b.f);
                nestSec = nestDist / 100.0f;
                carryTime = (int)(nestSec * (float)((60 - systemStatus[0] * 10) / systemStatus[1]));
            }
        } else if (stageData[stage_no].kidnapSeconds != 0) {
            GetRootProjectionPosOfGObj(a.f, girlGObj);
            wayKidnap = 1;
            kidnapState = 1;
            enemySec = (float)stageData[stage_no].kidnapSeconds;
            kidnapTime = (int)(enemySec * (float)((60 - systemStatus[0] * 10) / systemStatus[1]));
            if (WayPointWithRangeFromPos2(a.f, &GOBJ_ACT(girlGObj)->way, nestPos, 1) == 0) {
                /* no ACTIVE connection was found */
                debug_StdPrintfDummy("繋がりACTIVEでみつからなかった");
                if (WayPointWithRangeFromPos2(a.f, &GOBJ_ACT(girlGObj)->way, nestPos, 0) == 0) {
                    /* no connection was found, so the nest is placed at the heroine */
                    debug_StdPrintfDummy("繋がりみつからなかったのでヒロインの位置に巣を配置");
                    sceVu0CopyVector(nestPos, a.f);
                }
            }
            nestDist = WayLengthOfPos_Pos(nestPos, a.f);
            nestSec = nestDist / 100.0f;
            carryTime = (int)(nestSec * (float)((60 - systemStatus[0] * 10) / systemStatus[1]));
            if ((float)carryTime < (float)((60 - systemStatus[0] * 10) / systemStatus[1]) * 30.0f) {
                carryTime = (int)((float)((60 - systemStatus[0] * 10) / systemStatus[1]) * 30.0f);
            }
        }
        if ((float)carryTime < (float)((60 - systemStatus[0] * 10) / systemStatus[1]) * 10.0f) {
            carryTime = (int)((float)((60 - systemStatus[0] * 10) / systemStatus[1]) * 10.0f);
        }
    } else {
        o = isysGObjSearchFromObjKindID_begin(4);
        while (o != 0) {
            if (o->labelId == 3453) {
                gamesysObjInfoCls(4, 3453);
            }
            o = isysGObjSearchFromObjKindID_next(o);
        }
        o = isysGObjSearchFromObjKindID_begin(33);
        while (o != 0) {
            if (o->labelId == 3454) {
                gamesysObjInfoCls(33, 3454);
            }
            o = isysGObjSearchFromObjKindID_next(o);
        }
    }
}

static void backStageProcessOutStage_jun26(void)
{
    Vec16 a;
    Vec16 b;
    int i;
    int gen;
    void *p;
    GamesysObjInfo *g;

    if (gflagChk(343) != 0) {
        return;
    }
    if (gameSysObjInfo[1].stage == stage_no) {
        debug_StdPrintfDummy("girl nokori");
        pinchTold = 0;
        kidnapObjIdx = -1;
        for (i = 2; i < 22; i++) {
            g = gameSysObjInfo;
            if (g[i].no == 0) {
                continue;
            }
            if (g[i].work[0] == 4) {
                kidnapObjIdx = i;
                break;
            }
        }
        kidnapState = 0;
        if (kidnapObjIdx < 0) {
            GObj *e = NearestEnemyFromGirl(&enemyDist);

            if (e != 0) {
                Act *m;

                kidnapState = 1;
                enemySec = enemyDist / 160.0f;
                kidnapTime =
                    (int)(enemySec * (float)((60 - systemStatus[0] * 10) / systemStatus[1]));
                m = GOBJ_ACT(e);
                kidnapObjIdx =
                    (unsigned int)((char *)gamesysObjInfoPosSetStage(e, m->infoPos, 0, stage_no) -
                                   (char *)gameSysObjInfo) >>
                    6;
            }
        } else {
            kidnapState = 2;
            pinchTold = 1;
        }
        if (kidnapState == 1 || kidnapState == 2) {
            gen = eBrainGetTargetGeneratorFromLabel(gameSysObjInfo[kidnapObjIdx].no);
            p = isysGObjSearchFromObjLayoutID(gen);
            if (p == 0) {
                kidnapState = 0;
            } else {
                GetRootPosition(a.f, p);
                GetRootPosition(b.f, girlGObj);
                nestDist = WayLengthOfPos_Pos(a.f, b.f);
                nestSec = nestDist / 100.0f;
                carryTime = (int)(nestSec * (float)((60 - systemStatus[0] * 10) / systemStatus[1]));
            }
        }
    }
}

static void backStageProcessOutStage_aug6(void)
{
    Vec16 a;
    Vec16 b;
    int i;
    int gen;
    void *p;
    GObj *o;

    if (gflagChk(360) != 0) {
        kidnapState = 0;
        return;
    }
    if (gameSysObjInfo[1].stage == stage_no) {
        debug_StdPrintfDummy("girl nokori");
        pinchTold = 0;
        kidnapObjIdx = -1;
        for (i = 2; i < 22; i++) {
            if (gameSysObjInfo[i].no == 0) {
                continue;
            }
            if (gameSysObjInfo[i].stage != stage_no) {
                continue;
            }
            if (gameSysObjInfo[i].work[0] == 4) {
                kidnapObjIdx = i;
                break;
            }
        }
        kidnapState = 0;
        wayKidnap = 0;
        if (kidnapObjIdx < 0) {
            GObj *e = NearestEnemyFromGirl(&enemyDist);

            if (e != 0) {
                Act *m;

                kidnapState = 1;
                enemySec = enemyDist / 160.0f;
                kidnapTime =
                    (int)(enemySec * (float)((60 - systemStatus[0] * 10) / systemStatus[1]));
                m = GOBJ_ACT(e);
                kidnapObjIdx =
                    (unsigned int)((char *)gamesysObjInfoPosSetStage(e, m->infoPos, 0, stage_no) -
                                   (char *)gameSysObjInfo) >>
                    6;
            }
        } else {
            kidnapState = 2;
            pinchTold = 1;
        }
        if (kidnapState == 1 || kidnapState == 2) {
            gen = eBrainGetTargetGeneratorFromLabel(gameSysObjInfo[kidnapObjIdx].no);
            p = isysGObjSearchFromObjLayoutID(gen);
            if (p == 0) {
                kidnapState = 0;
            } else {
                GetRootPosition(a.f, p);
                GetRootPosition(b.f, girlGObj);
                nestDist = WayLengthOfPos_Pos(a.f, b.f);
                nestSec = nestDist / 100.0f;
                carryTime = (int)(nestSec * (float)((60 - systemStatus[0] * 10) / systemStatus[1]));
            }
        } else if (stageData[stage_no].kidnapSeconds != 0) {
            GetRootProjectionPosOfGObj(a.f, girlGObj);
            wayKidnap = 1;
            kidnapState = 1;
            enemySec = (float)stageData[stage_no].kidnapSeconds;
            kidnapTime = (int)(enemySec * (float)((60 - systemStatus[0] * 10) / systemStatus[1]));
            if (WayPointWithRangeFromPos2(a.f, &GOBJ_ACT(girlGObj)->way, nestPos, 1) == 0) {
                /* no ACTIVE connection was found */
                debug_StdPrintfDummy("繋がりACTIVEでみつからなかった");
                if (WayPointWithRangeFromPos2(a.f, &GOBJ_ACT(girlGObj)->way, nestPos, 0) == 0) {
                    /* no connection was found, so the nest is placed at the heroine */
                    debug_StdPrintfDummy("繋がりみつからなかったのでヒロインの位置に巣を配置");
                    sceVu0CopyVector(nestPos, a.f);
                }
            }
            nestDist = WayLengthOfPos_Pos(nestPos, a.f);
            nestSec = nestDist / 100.0f;
            carryTime = (int)(nestSec * (float)((60 - systemStatus[0] * 10) / systemStatus[1]));
            if ((float)carryTime < (float)((60 - systemStatus[0] * 10) / systemStatus[1]) * 30.0f) {
                carryTime = (int)((float)((60 - systemStatus[0] * 10) / systemStatus[1]) * 30.0f);
            }
        }
        if ((float)carryTime < (float)((60 - systemStatus[0] * 10) / systemStatus[1]) * 10.0f) {
            carryTime = (int)((float)((60 - systemStatus[0] * 10) / systemStatus[1]) * 10.0f);
        }
    } else {
        o = isysGObjSearchFromObjKindID_begin(4);
        while (o != 0) {
            if (o->labelId == 3415) {
                gamesysObjInfoCls(4, 3415);
            }
            o = isysGObjSearchFromObjKindID_next(o);
        }
        o = isysGObjSearchFromObjKindID_begin(33);
        while (o != 0) {
            if (o->labelId == 3416) {
                gamesysObjInfoCls(33, 3416);
            }
            o = isysGObjSearchFromObjKindID_next(o);
        }
    }
}

void backStageProcessOutStage(void)
{
    if (ICO_JUN26) {
        backStageProcessOutStage_jun26();
        return;
    }
    if (ICO_NTSC) {
        backStageProcessOutStage_ntsc();
        return;
    }
    if (ICO_AUG6) {
        backStageProcessOutStage_aug6();
        return;
    }
    Vec16 a;
    Vec16 b;
    int done;
    int i;
    int gen;
    void *p;
    GObj *o;

    done = 0;
    if (gflagChk(394) != 0) {
        kidnapState = 0;
        done = 1;
    }
    if (gameSysObjInfo[1].stage == stage_no && done == 0) {
        debug_StdPrintfDummy("girl nokori");
        pinchTold = 0;
        kidnapObjIdx = -1;
        for (i = 2; i < 22; i++) {
            if (gameSysObjInfo[i].no == 0) {
                continue;
            }
            if (gameSysObjInfo[i].stage != stage_no) {
                continue;
            }
            if (gameSysObjInfo[i].work[0] == 4) {
                kidnapObjIdx = i;
                break;
            }
        }
        kidnapState = 0;
        wayKidnap = 0;
        if (kidnapObjIdx < 0) {
            GObj *e = NearestEnemyFromGirl(&enemyDist);

            if (e != 0) {
                Act *m;

                kidnapState = 1;
                enemySec = enemyDist / 160.0f;
                kidnapTime =
                    (int)(enemySec * (float)((60 - systemStatus[0] * 10) / systemStatus[1]));
                m = GOBJ_ACT(e);
                kidnapObjIdx =
                    (unsigned int)((char *)gamesysObjInfoPosSetStage(e, m->infoPos, 0, stage_no) -
                                   (char *)gameSysObjInfo) >>
                    6;
            }
        } else {
            kidnapState = 2;
            pinchTold = 1;
        }
        if (kidnapState == 1 || kidnapState == 2) {
            gen = eBrainGetTargetGeneratorFromLabel(gameSysObjInfo[kidnapObjIdx].no);
            p = isysGObjSearchFromObjLayoutID(gen);
            if (p == 0) {
                kidnapState = 0;
            } else {
                GetRootPosition(a.f, p);
                GetRootPosition(b.f, girlGObj);
                nestDist = WayLengthOfPos_Pos(a.f, b.f);
                nestSec = nestDist / 100.0f;
                carryTime = (int)(nestSec * (float)((60 - systemStatus[0] * 10) / systemStatus[1]));
            }
        } else if (stageData[stage_no].kidnapSeconds != 0) {
            GetRootProjectionPosOfGObj(a.f, girlGObj);
            wayKidnap = 1;
            kidnapState = 1;
            enemySec = (float)stageData[stage_no].kidnapSeconds;
            kidnapTime = (int)(enemySec * (float)((60 - systemStatus[0] * 10) / systemStatus[1]));
            if (WayPointWithRangeFromPos2(a.f, &GOBJ_ACT(girlGObj)->way, nestPos, 1) == 0) {
                /* no ACTIVE connection was found */
                debug_StdPrintfDummy("繋がりACTIVEでみつからなかった");
                if (WayPointWithRangeFromPos2(a.f, &GOBJ_ACT(girlGObj)->way, nestPos, 0) == 0) {
                    /* no connection was found, so the nest is placed at the heroine */
                    debug_StdPrintfDummy("繋がりみつからなかったのでヒロインの位置に巣を配置");
                    sceVu0CopyVector(nestPos, a.f);
                }
            }
            nestDist = WayLengthOfPos_Pos(nestPos, a.f);
            nestSec = nestDist / 100.0f;
            carryTime = (int)(nestSec * (float)((60 - systemStatus[0] * 10) / systemStatus[1]));
            if ((float)carryTime < (float)((60 - systemStatus[0] * 10) / systemStatus[1]) * 30.0f) {
                carryTime = (int)((float)((60 - systemStatus[0] * 10) / systemStatus[1]) * 30.0f);
            }
        }
        if ((float)carryTime < (float)((60 - systemStatus[0] * 10) / systemStatus[1]) * 10.0f) {
            carryTime = (int)((float)((60 - systemStatus[0] * 10) / systemStatus[1]) * 10.0f);
        }
    } else {
        o = isysGObjSearchFromObjKindID_begin(4);
        while (o != 0) {
            if (o->labelId == PAL_JPNKORCNCHN(3757, 3734)) {
                gamesysObjInfoCls(4, PAL_JPNKORCNCHN(3757, 3734));
            }
            o = isysGObjSearchFromObjKindID_next(o);
        }
        o = isysGObjSearchFromObjKindID_begin(33);
        while (o != 0) {
            if (o->labelId == PAL_JPNKORCNCHN(3758, 3735)) {
                gamesysObjInfoCls(33, PAL_JPNKORCNCHN(3758, 3735));
            }
            o = isysGObjSearchFromObjKindID_next(o);
        }
    }
}

static void backStageProcessMain_ntsc(void)
{
    Vec16 pos;
    Vec16 rot;
    Vec16 tmp;
    GamesysObjInfo *g1;
    GamesysObjInfo *g2;

    gamesysAnotherStageTsuresari = 0;
    /* yorda_safe: the off-screen kidnap and carry timers do not run, so the
       shadows never take her while the boy is in another room.  PC port: No Shadows
       (first, so its tick runs every frame) stops them too: no Shadow comes for her */
    if (ico_no_shadows_tick(stage_no) || ico_opt_yorda_safe()) {
        return;
    }
    if (gflagChk(357) != 0) {
        return;
    }
    if (current_layout_id != 50) {
        return;
    }
    if (stage_no == gameSysObjInfo[1].stage) {
        return;
    }
    switch (kidnapState) {
    case 1:
        if (kidnapTime-- < 0) {
            kidnapState = 2;
            if (wayKidnap == 0) {
                GamesysObjInfo *s = &gameSysObjInfo[kidnapObjIdx];
                sceVu0CopyVector(s->pos, gameSysObjInfo[1].pos);
                s->work[0] = 4;
            } else {
                memset(&tmp, 0, sizeof(tmp));
                tmp.f[0] = objLayout[3454].rot[0];
                tmp.f[1] = objLayout[3454].rot[1];
                tmp.f[2] = objLayout[3454].rot[2];
                rot = tmp;
                g1 = gamesysObjInfoPosNewStageSet(3453, 4, gameSysObjInfo[1].stage,
                                                  gameSysObjInfo[1].pos, gameSysObjInfo[1].rot);
                kidnapObjIdx = (unsigned int)((char *)g1 - (char *)gameSysObjInfo) >> 6;
                pos.f[0] = nestPos[0];
                pos.f[2] = nestPos[2];
                pos.f[1] = nestPos[1] - 10.0f;
                g2 = gamesysObjInfoPosNewStageSet(3454, 33, gameSysObjInfo[1].stage, pos.f, rot.f);
                SetInfoSpKidnapGenerator(g2->work);
                SetInfoSpKidnapEnemy(g1->work);
                if (g1 != 0 && g2 != 0) {
                    g1->work[0] = 4;
                } else {
                    debug_StdPrintfDummy("backstage timeLimit gamesys area error\n");
                    kidnapState = 1;
                }
            }
        }
        break;
    case 2:
        if (CameraGetMode() != 4) {
            if (pinchTold == 0) {
                SetStatusBoy_OtherStageGirlPinch();
                pinchTold = 1;
            }
            gamesysAnotherStageTsuresari = 1;
            if (carryTime-- < 0) {
                int st = gameSysObjInfo[1].stage;
                RequestStageChangeKidnapEnd(
                    st, eBrainGetTargetGeneratorFromLabel(gameSysObjInfo[kidnapObjIdx].no));
            }
        }
        break;
    }
}

static void backStageProcessMain_jun26(void)
{
    gamesysAnotherStageTsuresari = 0;
    /* yorda_safe: the off-screen kidnap and carry timers do not run, so the
       shadows never take her while the boy is in another room.  PC port: No Shadows
       (first, so its tick runs every frame) stops them too: no Shadow comes for her */
    if (ico_no_shadows_tick(stage_no) || ico_opt_yorda_safe()) {
        return;
    }
    if (gflagChk(340) != 0) {
        return;
    }
    if (current_layout_id != 50) {
        return;
    }
    if (stage_no == gameSysObjInfo[1].stage) {
        return;
    }
    switch (kidnapState) {
    case 1:
        debug_PrintfDummy(350, 100, 0xFFFF00FF, "TSUKAMARI TIME %d",
                          kidnapTime / ((60 - systemStatus[0] * 10) / systemStatus[1]));
        if (kidnapTime-- < 0) {
            GamesysObjInfo *s = &gameSysObjInfo[kidnapObjIdx];

            kidnapState = 2;
            sceVu0CopyVector(s->pos, gameSysObjInfo[1].pos);
            s->work[0] = 4;
        }
        break;
    case 2:
        debug_PrintfDummy(350, 100, 0xFF000000, "TSURESARI %d",
                          carryTime / ((60 - systemStatus[0] * 10) / systemStatus[1]));
        gamesysAnotherStageTsuresari = 1;
        if (carryTime-- < 0) {
            int st = gameSysObjInfo[1].stage;

            if (gflagChk(342) == 0) {
                gflagOn(342);
                RequestStageChangeKidnapEnd(
                    st, eBrainGetTargetGeneratorFromLabel(gameSysObjInfo[kidnapObjIdx].no));
            }
        }
        break;
    }
}

static void backStageProcessMain_aug6(void)
{
    Vec16 pos;
    Vec16 rot;
    Vec16 tmp;
    GamesysObjInfo *g1;
    GamesysObjInfo *g2;

    gamesysAnotherStageTsuresari = 0;
    /* yorda_safe: the off-screen kidnap and carry timers do not run, so the
       shadows never take her while the boy is in another room.  PC port: No Shadows
       (first, so its tick runs every frame) stops them too: no Shadow comes for her */
    if (ico_no_shadows_tick(stage_no) || ico_opt_yorda_safe()) {
        return;
    }
    if (gflagChk(356) != 0) {
        return;
    }
    if (current_layout_id != 50) {
        return;
    }
    if (stage_no == gameSysObjInfo[1].stage) {
        return;
    }
    switch (kidnapState) {
    case 1:
        if (kidnapTime-- < 0) {
            kidnapState = 2;
            if (wayKidnap == 0) {
                GamesysObjInfo *s = &gameSysObjInfo[kidnapObjIdx];
                sceVu0CopyVector(s->pos, gameSysObjInfo[1].pos);
                s->work[0] = 4;
            } else {
                memset(&tmp, 0, sizeof(tmp));
                tmp.f[0] = objLayout[3416].rot[0];
                tmp.f[1] = objLayout[3416].rot[1];
                tmp.f[2] = objLayout[3416].rot[2];
                rot = tmp;
                g1 = gamesysObjInfoPosNewStageSet(3415, 4, gameSysObjInfo[1].stage,
                                                  gameSysObjInfo[1].pos, gameSysObjInfo[1].rot);
                kidnapObjIdx = (unsigned int)((char *)g1 - (char *)gameSysObjInfo) >> 6;
                pos.f[0] = nestPos[0];
                pos.f[2] = nestPos[2];
                pos.f[1] = nestPos[1] - 10.0f;
                g2 = gamesysObjInfoPosNewStageSet(3416, 33, gameSysObjInfo[1].stage, pos.f, rot.f);
                SetInfoSpKidnapGenerator(g2->work);
                SetInfoSpKidnapEnemy(g1->work);
                if (g1 != 0 && g2 != 0) {
                    g1->work[0] = 4;
                } else {
                    debug_StdPrintfDummy("backstage timeLimit gamesys area error\n");
                    kidnapState = 1;
                }
            }
        }
        break;
    case 2:
        if (CameraGetMode() != 4) {
            if (pinchTold == 0) {
                SetStatusBoy_OtherStageGirlPinch();
                pinchTold = 1;
            }
            gamesysAnotherStageTsuresari = 1;
            if (carryTime-- < 0) {
                int st = gameSysObjInfo[1].stage;
                RequestStageChangeKidnapEnd(
                    st, eBrainGetTargetGeneratorFromLabel(gameSysObjInfo[kidnapObjIdx].no));
            }
        }
        break;
    }
}

void backStageProcessMain(void)
{
    if (ICO_JUN26) {
        backStageProcessMain_jun26();
        return;
    }
    if (ICO_NTSC) {
        backStageProcessMain_ntsc();
        return;
    }
    if (ICO_AUG6) {
        backStageProcessMain_aug6();
        return;
    }
    Vec16 pos;
    Vec16 rot;
    Vec16 tmp;
    GamesysObjInfo *g1;
    GamesysObjInfo *g2;

    gamesysAnotherStageTsuresari = 0;
    /* yorda_safe: the off-screen kidnap and carry timers do not run, so the
       shadows never take her while the boy is in another room.  PC port: No Shadows
       (first, so its tick runs every frame) stops them too: no Shadow comes for her */
    if (ico_no_shadows_tick(stage_no) || ico_opt_yorda_safe()) {
        return;
    }
    if (gflagChk(390) != 0) {
        return;
    }
    if (current_layout_id != PAL_JPNKORCNCHN(54, 51)) {
        return;
    }
    if (stage_no == gameSysObjInfo[1].stage) {
        return;
    }
    switch (kidnapState) {
    case 1:
        if (kidnapTime-- < 0) {
            kidnapState = 2;
            if (wayKidnap == 0) {
                GamesysObjInfo *s = &gameSysObjInfo[kidnapObjIdx];
                sceVu0CopyVector(s->pos, gameSysObjInfo[1].pos);
                s->work[0] = 4;
            } else {
                memset(&tmp, 0, sizeof(tmp));
                tmp.f[0] = objLayout[PAL_JPNKORCNCHN(3758, 3735)].rot[0];
                tmp.f[1] = objLayout[PAL_JPNKORCNCHN(3758, 3735)].rot[1];
                tmp.f[2] = objLayout[PAL_JPNKORCNCHN(3758, 3735)].rot[2];
                rot = tmp;
                g1 = gamesysObjInfoPosNewStageSet(PAL_JPNKORCNCHN(0xEAD, 3734), 4,
                                                  gameSysObjInfo[1].stage, gameSysObjInfo[1].pos,
                                                  gameSysObjInfo[1].rot);
                kidnapObjIdx = (unsigned int)((char *)g1 - (char *)gameSysObjInfo) >> 6;
                pos.f[0] = nestPos[0];
                pos.f[2] = nestPos[2];
                pos.f[1] = nestPos[1] - 10.0f;
                g2 = gamesysObjInfoPosNewStageSet(PAL_JPNKORCNCHN(0xEAE, 3735),
                                                  PAL_JPNKORCNCHN(0x21, 33),
                                                  gameSysObjInfo[1].stage, pos.f, rot.f);
                SetInfoSpKidnapGenerator(g2->work);
                SetInfoSpKidnapEnemy(g1->work);
                if (g1 != 0 && g2 != 0) {
                    g1->work[0] = 4;
                } else {
                    debug_StdPrintfDummy("backstage timeLimit gamesys area error\n");
                    kidnapState = 1;
                }
            }
        }
        break;
    case 2:
        if (CameraGetMode() != 4) {
            if (pinchTold == 0) {
                SetStatusBoy_OtherStageGirlPinch();
                pinchTold = 1;
            }
            gamesysAnotherStageTsuresari = 1;
            if (carryTime-- < 0) {
                int st = gameSysObjInfo[1].stage;
                RequestStageChangeKidnapEnd(
                    st, eBrainGetTargetGeneratorFromLabel(gameSysObjInfo[kidnapObjIdx].no));
            }
        }
        break;
    }
}

static void routeSetPos(GObj *gobj0, GObj *gobj1, float *out, float ratio)
{
    Vec16 p0;
    Vec16 cur;
    Vec16 prev;
    Vec16 d;
    float len;
    float target;
    float sum;
    int i;
    int n;

    len = WayLengthOfGObj_GObj(gobj0, gobj1);
    GetRootPosition(p0.f, gobj0);
    if (!ICO_JUN26) {
        if (1.0f <= ratio) {
            GetRootPosition(out, gobj1);
            return;
        }
    }
    n = NumOfWpPos();
    if (n != 0) {
        sum = 0.0f;
        memset(&prev, 0, sizeof(prev));
        target = len * ratio;
        if (!ICO_JUN26) {
            debug_StdPrintfDummy("way num %d\n", n);
        }
        for (i = 0; i < n; i++) {
            CopyWpPos(&cur.f, i, i);
            if (i == 0) {
                sum = 0.0f;
            } else {
                sceVu0SubVector(d.f, prev.f, cur.f);
                sum += FSqrt(_InnerProduct(d.f, d.f));
            }
            if (!ICO_JUN26) {
                debug_StdPrintfDummy("%d %d:dist %f calcdist %f\n", i, n, target, sum);
            }
            if (target < sum) {
                break;
            }
            sceVu0CopyVector(prev.f, cur.f);
        }
        if (i != 0) {
            i--;
        }
        CopyWpPos(&cur.f, i, i);
        sceVu0CopyVector(out, cur.f);
        if (!ICO_JUN26) {
            debug_StdPrintfDummy("set pos_table %f %f %f\n", out[0], out[1], out[2]);
        }
    } else {
        if (!ICO_JUN26) {
            /* no WAY candidate */
            debug_StdPrintfDummy("WAY候補無し");
        }
        sceVu0CopyVector(out, p0.f);
    }
}

/* inlined at both of its call sites */
static inline void kidnapWarpToWaypoint(GObj *gobj, float range) /* derived name */
{
    Vec16 p;
    Vec16 wp;
    int n;
    int k;

    GetRootPosition(p.f, gobj);
    WayPointWithRangeFromPos(p.f, range, 0);
    n = NumOfWpPos();
    if (n == 0) {
        return;
    }
    k = (n * (rand() & 0xFFFF)) >> 16;
    CopyWpPos(&wp.f, k, k);
    wp.f[1] = wp.f[1] - GOBJ_SUB(gobj)->skel->pos[1];
    SetDirectRootPosition(gobj, wp.f);
}

static void backStageProcessInStage_jun26(float arg)
{
    float range;
    float limit;
    float rest;
    GObj *gobj;
    GObj *t;

    range = (float)((unsigned int)(gamesysTimeCount - gamesysStageExitTime[stage_no]) /
                    ((60 - systemStatus[0] * 10) / systemStatus[1])) *
            40.0f;
    if (arg != 0.0f) {
        range = arg;
        debug_StdPrintfDummy("%d\n", (int)(*(long long *)&gameSysObjInfo[1] >> 1) & 1);
    } else {
        if (gamesysStageExitTime[stage_no] == 0) {
            return;
        }
        if (gflagChk(340) != 0) {
            return;
        }
    }
    limit = 10000000.0f;
    if (limit < range) {
        range = limit;
    }
    if (backStageGirlTargetEnemyGop == 0 && IsGirlEscortedInCurrentStage() == 0 &&
        gflagChk(343) == 0 && gameSysObjInfo[1].stage == stage_no) {
        kidnapWarpToWaypoint(girlGObj, range);
    }
    gobj = isysGObjSearchFromObjKindID_begin(4);
    while (gobj != 0) {
        if (isEnemyKidnapEnable(gobj) != 0) {
            if (backStageGirlTargetEnemyGop != gobj) {
                kidnapWarpToWaypoint(gobj, range);
            } else {
                t = isysGObjSearchFromObjLayoutID(eBrainGetTargetGeneratorFromLabel(gobj->labelId));
                if (t != 0) {
                    Vec16 pos;
                    float ratio;

                    ratio = (float)carryTime /
                            (float)((60 - systemStatus[0] * 10) / systemStatus[1]) * 100.0f;
                    rest = nestDist - ratio;
                    if (rest < 0.0f) {
                        rest = nestDist;
                    }
                    routeSetPos(backStageGirlTargetEnemyGop, t, pos.f, rest / nestDist);
                    pos.f[1] = pos.f[1] - GOBJ_SUB(backStageGirlTargetEnemyGop)->skel->pos[1];
                    SetDirectRootPosition(backStageGirlTargetEnemyGop, pos.f);
                }
            }
        }
        gobj = isysGObjSearchFromObjKindID_next(gobj);
    }
}

void backStageProcessInStage(float arg)
{
    if (ICO_JUN26) {
        backStageProcessInStage_jun26(arg);
        return;
    }
    float range;
    float limit;
    float rest;
    GObj *gobj;
    GObj *t;

    range = (float)((unsigned int)(gamesysTimeCount - gamesysStageExitTime[stage_no]) /
                    ((60 - systemStatus[0] * 10) / systemStatus[1])) *
            40.0f;
    if (arg != 0.0f) {
        range = arg;
        debug_StdPrintfDummy("%d\n", (int)(*(long long *)&gameSysObjInfo[1] >> 1) & 1);
    } else {
        if (gamesysStageExitTime[stage_no] == 0) {
            return;
        }
        if (gflagChk(PAL_NTSC_AUG6JUN26(390, 357, 356)) != 0) {
            return;
        }
    }
    limit = 10000000.0f;
    if (limit < range) {
        range = limit;
    }
    if (backStageGirlTargetEnemyGop == 0 && IsGirlEscortedInCurrentStage() == 0 &&
        gflagChk(PAL_NTSC_AUG6JUN26(394, 361, 360)) == 0 && gameSysObjInfo[1].stage == stage_no &&
        warpGirlInStageSet == 0) {
        /* the heroine is not held, so the position is changed at random */
        debug_StdPrintfDummy("ヒロイン捕まっていないのでランダムで位置変更");
        if (gflagChk(PAL_NTSC_AUG6JUN26(391, 358, 357)) == 0) {
            kidnapWarpToWaypoint(girlGObj, range);
        }
    }
    gobj = isysGObjSearchFromObjKindID_begin(4);
    while (gobj != 0) {
        if (isEnemyKidnapEnable(gobj) != 0) {
            if (backStageGirlTargetEnemyGop != gobj) {
                /* the heroine is not held */
                debug_StdPrintfDummy("ヒロイン捕まってない");
                if (gflagChk(PAL_NTSC_AUG6JUN26(391, 358, 357)) == 0 &&
                    InqCapsuleGhostBossStage() == 0) {
                    kidnapWarpToWaypoint(gobj, range);
                }
            } else {
                t = isysGObjSearchFromObjLayoutID(eBrainGetTargetGeneratorFromLabel(gobj->labelId));
                if (t != 0) {
                    Vec16 pos;
                    Vec16 root;
                    float ratio;

                    if (carryTime > 0) {
                        ratio = (float)carryTime /
                                (float)((60 - systemStatus[0] * 10) / systemStatus[1]) * 100.0f;
                    } else {
                        ratio = 0.0f;
                    }
                    rest = 0.0f;
                    if (ratio <= nestDist) {
                        rest = nestDist - ratio;
                    }
                    GetRootPosition(root.f, girlGObj);
                    SetDirectRootPosition(backStageGirlTargetEnemyGop, root.f);
                    if (0.0f < nestDist) {
                        routeSetPos(backStageGirlTargetEnemyGop, t, pos.f, rest / nestDist);
                    } else {
                        /* no route to the nest was found, so it is placed at the nest directly */
                        debug_StdPrintfDummy("巣までの経路がみつからないので直接巣に配置");
                        routeSetPos(backStageGirlTargetEnemyGop, t, pos.f, 1.0f);
                    }
                    debug_StdPrintfDummy("set pos %f %f %f\n", pos.f[0], pos.f[1], pos.f[2]);
                    pos.f[1] = pos.f[1] - GOBJ_SUB(backStageGirlTargetEnemyGop)->skel->pos[1];
                    SetDirectRootPosition(backStageGirlTargetEnemyGop, pos.f);
                }
            }
        }
        gobj = isysGObjSearchFromObjKindID_next(gobj);
    }
}

void backStageSave(GamesysMemCursor *h)
{
    int word = bsGObjToSaveWord(backStageGirlTargetEnemyGop);

    gamesysMemoryHandlerWrite(h, &word, 4);
    gamesysMemoryHandlerWrite(h, &kidnapState, 4);
    gamesysMemoryHandlerWrite(h, &kidnapTime, 4);
    gamesysMemoryHandlerWrite(h, &carryTime, 4);
    gamesysMemoryHandlerWrite(h, &kidnapObjIdx, 4);
    gamesysMemoryHandlerWrite(h, &enemyDist, 4);
    gamesysMemoryHandlerWrite(h, &nestDist, 4);
    gamesysMemoryHandlerWrite(h, &enemySec, 4);
    gamesysMemoryHandlerWrite(h, &nestSec, 4);
}

void backStageLoad(GamesysMemCursor *h)
{
    int word;

    gamesysMemoryHandlerRead(h, &word, 4);
    backStageGirlTargetEnemyGop = bsSaveWordToGObj(word);
    gamesysMemoryHandlerRead(h, &kidnapState, 4);
    gamesysMemoryHandlerRead(h, &kidnapTime, 4);
    gamesysMemoryHandlerRead(h, &carryTime, 4);
    gamesysMemoryHandlerRead(h, &kidnapObjIdx, 4);
    gamesysMemoryHandlerRead(h, &enemyDist, 4);
    gamesysMemoryHandlerRead(h, &nestDist, 4);
    gamesysMemoryHandlerRead(h, &enemySec, 4);
    gamesysMemoryHandlerRead(h, &nestSec, 4);
}

inline void backStageTsuresariReturn(void) {}
