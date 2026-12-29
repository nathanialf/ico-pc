#include "typedef.h"
#include "ee_view.h"
#include "debug.h"
#include <libvu0.h>
#include "act-game.h"
#include "torch.h"
#include "gobj.h"
#include "camera-editor.h"
#include "commonact.h"
#include "motionManager2.h"
#include "debug_exception.h"
#include <assert.h>
#include "chain.h"
#include "geometryManager.h"
#include "cage.h"
#include "box.h"
#include "switch.h"
#include "queen.h"
#include "weapon.h"
#include "item.h"

union ENVIF { /* field names derived */
    int i;
    float f;
}; /* derived name */

/* the per-stage ditch-distance tables getDitchDistTbl selects between (the
   first six are ranges terminated by -1.0f, the rest position/orientation
   vectors) */
static float ditchDistTbl[4] = {150.0f, 215.0f, 315.0f, -1.0f}; /* derived name */

static float ditchDistTblStage26[4] = {150.0f, 235.0f, 315.0f, -1.0f}; /* derived name */

static float ditchDistTblStage8[4] = {315.0f, 330.0f, 350.0f, -1.0f}; /* derived name */

static float ditchDistTblCarry[4] = {150.0f, 215.0f, 315.0f, -1.0f}; /* derived name */

static float ditchDistTblSofa[4] = {150.0f, 215.0f, 315.0f, -1.0f}; /* derived name */

static float ditchDistTblNone[4] = {-1.0f, 0.0f, 0.0f, 0.0f}; /* derived name */

static float ditchCheckBase[4] = {226.0f, -2328.0f, 343.0f, 1.0f}; /* derived name */

static float ditchCheckDir[4] = {0.642799f, 0.0f, -0.765893f, 0.0f}; /* derived name */

/* the Japanese disc's spot where the first carrier stands in the stage 8 ditch below the
   -3000 line, a .data array 20 units off the European .rodata vector (ditchCarryPos) */
static float ditchCarryPos_jpn[4] = {747.0f, -3775.0f, 2601.0f, 1.0f}; /* derived name */

static float ditchCarryTarget[4] = {602.0f, -3775.0f, 2480.0f, 1.0f}; /* derived name */

static float ditchSofaTarget[4] = {749.0f, -3775.0f, 2650.0f, 1.0f}; /* derived name */

static float ditchSofaPos[4] = {559.0f, -3775.0f, 2503.0f, 1.0f}; /* derived name */

/* The sofa seat offset in the room's local space, the first object of the
   TU's .rodata. */
static const VECTOR sofaSeatOffset = {30.0f, 0.0f, -50.0f, 0.0f}; /* derived name */

#include "main.h"
#include "act-env.h"
#include "enemy_act.h"
#include "gv.h"
#include "fieldCollision.h"
#include "motionOrientManager.h"

inline void GetSofaPosition(GObj *self, GObj *sofa)
{
    Act *w = GOBJ_ACT(self);
    VECTOR v = sofaSeatOffset;
    w->env.sofaOrient[0] = w->env.wallOrient[0];
    w->env.sofaOrient[1] = w->env.wallOrient[1];
    w->env.sofaOrient[2] = w->env.wallOrient[2];
    if (self == boyGObj) {
        v.x = -v.x;
    }
    v.w = 1.0f;
    sceVu0ApplyMatrix(w->env.sofaPos,
                      ICO_RAW(void *, ((union ENVIF *)&((struct GObj *)sofa)->dobj)->i, 0xC,
                              (void *)GOBJ_SUB(sofa)->nodeMtx),
                      &v);
}

/* Where the first carrier stands in the stage 8 ditch below the -3000 line
   (the .rodata's second object); the Japanese disc's is ditchCarryPos_jpn. */
static const VECTOR ditchCarryPos = {767.0f, -3775.0f, 2621.0f, 1.0f}; /* derived name */

static inline int getDitchCarryMode(void) /* derived name */
{
    void *a;
    void *b;

    if (boyGObj != 0 && girlGObj != 0) {
        a = GOBJ_SUB(boyGObj)->parent.obj;
        b = GOBJ_SUB(girlGObj)->parent.obj;

        if (a != 0 && ((GObj *)a)->kind == 0x2C)
            return 1;
        if (b != 0 && ((GObj *)b)->kind == 0x2C)
            return 2;
    }
    return 0;
}

static inline int getDitchCarryModeStage8_jun26(void) /* derived name */
{
    if (stage_no == 8) {
        return getDitchCarryMode();
    }
    return 0;
}

static inline int getDitchCarryModeStage8_ntscaug6(void) /* derived name */
{
    void *a;
    void *b;

    if (boyGObj != 0 && girlGObj != 0 && stage_no == 8) {
        /* PC port: the host records' fields (the parent link, the object's kind) */
        a = GOBJ_SUB(boyGObj)->parent.obj;
        b = GOBJ_SUB(girlGObj)->parent.obj;

        if (a != 0 && ((GObj *)a)->kind == 43)
            return 1;
        if (b != 0 && ((GObj *)b)->kind == 43)
            return 2;
    }
    return 0;
}

static inline int getDitchCarryModeStage8(void) /* derived name */
{
    if (ICO_JUN26) {
        return getDitchCarryModeStage8_jun26();
    }
    if (ICO_NTSCAUG6) {
        return getDitchCarryModeStage8_ntscaug6();
    }
    if (stage_no == 8) {
        return getDitchCarryMode();
    }
    return 0;
}

static void getDitchDistTbl_ntsc(float **tbl, float *range, int *sofa, float *pos, void *obj,
                                 int *carry)
{
    (void)range; /* PC port: the European parameter; the 2001 builds have no range */
    int mode;

    *tbl = ditchDistTbl;

    *sofa = 0;
    *carry = 0;
    if (stage_no == 26) {
        *tbl = ditchDistTblStage26;
    }
    mode = getDitchCarryModeStage8();
    if (mode) {
        if (-3000.0f < test_CURRENTROOT(boyGObj)[1]) {
            *tbl = ditchDistTblStage8;
        } else {
            if (mode == 1) {
                *tbl = ditchDistTblCarry;
                pos[0] = ditchCarryPos_jpn[0];
                pos[1] = ditchCarryPos_jpn[1];
                pos[2] = ditchCarryPos_jpn[2];
                _OrientXZGV(obj, ditchCarryTarget, ditchCarryPos_jpn);

                *carry = mode;
            } else {
                *tbl = ditchDistTblSofa;
                pos[0] = ditchSofaPos[0];
                pos[1] = ditchSofaPos[1];
                pos[2] = ditchSofaPos[2];
                _OrientXZGV(obj, ditchSofaTarget, ditchSofaPos);
            }
            *sofa = 1;
        }
    }
}

static inline void getDitchDistTbl_aug6jun26(float **tbl, float *range, int *sofa, float *pos,
                                             void *obj, int *carry)
{
    (void)range; /* PC port: the European parameter; the 2001 builds have no range */
    int mode;

    *tbl = ditchDistTbl;

    *sofa = 0;
    *carry = 0;
    mode = getDitchCarryModeStage8();
    if (mode) {
        if (-3000.0f < test_CURRENTROOT(boyGObj)[1]) {
            *tbl = ditchDistTblStage8;
        } else {
            if (mode == 1) {
                *tbl = ditchDistTblCarry;
                pos[0] = ditchCarryPos_jpn[0];
                pos[1] = ditchCarryPos_jpn[1];
                pos[2] = ditchCarryPos_jpn[2];
                _OrientXZGV(obj, ditchCarryTarget, ditchCarryPos_jpn);

                *carry = mode;
            } else {
                *tbl = ditchDistTblSofa;
                pos[0] = ditchSofaPos[0];
                pos[1] = ditchSofaPos[1];
                pos[2] = ditchSofaPos[2];
                _OrientXZGV(obj, ditchSofaTarget, ditchSofaPos);
            }
            *sofa = 1;
        }
    }
}

static void getDitchDistTbl(float **tbl, float *range, int *sofa, float *pos, void *obj, int *carry)
{
    if (ICO_NTSC) {
        getDitchDistTbl_ntsc(tbl, range, sofa, pos, obj, carry);
        return;
    }
    if (ICO_AUG6JUN26) {
        getDitchDistTbl_aug6jun26(tbl, range, sofa, pos, obj, carry);
        return;
    }
    VECTOR v;
    int mode;

    *tbl = ditchDistTbl;

    *sofa = 0;
    *carry = 0;
    *range = 0.0f;
    if (stage_no == 26) {
        *tbl = ditchDistTblStage26;
        if (getDitchCarryMode()) {
            *range = 50.0f;
        }
    }
    mode = getDitchCarryModeStage8();
    if (mode) {
        if (-3000.0f < test_CURRENTROOT(boyGObj)[1]) {
            *tbl = ditchDistTblStage8;
            if (mode == 1) {
                v.x = test_CURRENTROOT(boyGObj)[0];
                v.y = test_CURRENTROOT(boyGObj)[1];
                v.z = test_CURRENTROOT(boyGObj)[2];
                sceVu0SubVector(&v, &v, ditchCheckBase);
                _ApplyRyGV(&v.x, (float)(int)(_GetDirection(ditchCheckDir) / 3.1415927f * 180.0f) *
                                     3.1415927f / 180.0f);
                if (v.z < -150.0f) {
                    *tbl = ditchDistTblNone;
                }
            }
            if (mode == 2) {
                v.x = test_CURRENTROOT(boyGObj)[0];
                v.y = test_CURRENTROOT(boyGObj)[1];
                v.z = test_CURRENTROOT(boyGObj)[2];

                if (520.0f < v.x) {
                    *tbl = ditchDistTblNone;
                }
            }
        } else {
            if (mode == 1) {
                if (!ICO_JPNKORCNCHN) {
                    v = ditchCarryPos;
                }

                *tbl = ditchDistTblCarry;
                if (ICO_JPNKORCNCHN) {
                    pos[0] = ditchCarryPos_jpn[0];
                    pos[1] = ditchCarryPos_jpn[1];
                    pos[2] = ditchCarryPos_jpn[2];
                    _OrientXZGV(obj, ditchCarryTarget, ditchCarryPos_jpn);
                } else {
                    pos[0] = v.x;
                    pos[1] = v.y;
                    pos[2] = v.z;
                    _OrientXZGV(obj, ditchCarryTarget, &v.x);
                }

                *carry = mode;
            } else {
                *tbl = ditchDistTblSofa;
                pos[0] = ditchSofaPos[0];
                pos[1] = ditchSofaPos[1];
                pos[2] = ditchSofaPos[2];
                _OrientXZGV(obj, ditchSofaTarget, ditchSofaPos);
            }
            *sofa = 1;
        }
    }
}

static inline unsigned char GetDitchPosition_jun26(float *out, float *org, float *dir, float d0,
                                                   float d1, float h)
{
    (void)h; /* PC port: the European parameter, unused here */
    ClipWork work;
    float tmp[4];

    sceVu0ScaleVector(tmp, dir, d0 + d1);
    sceVu0AddVector(work.pt[0], org, tmp);
    work.pt[1][0] = work.pt[0][0];
    work.pt[1][1] = work.pt[0][1];
    work.pt[1][2] = work.pt[0][2];
    work.pt[0][1] -= 100.0f;
    work.pt[1][1] += 100.0f;
    ClipFloor(&work);
    if (work.floor.elem != 0) {
        out[0] = work.pt[2][0];
        out[1] = work.pt[2][1];
        out[2] = work.pt[2][2];
        return 1;
    }
    return 0;
}

static int GetDitchPosition_ntscaug6(float *out, float *org, float *dir, float d0, float d1,
                                     float h)
{
    (void)h; /* PC port: the European parameter, unused here */
    ClipWork work;
    float tmp[4];
    /* work2 and tmp2 are read only by the DEBUG build's second probe in the
       hit branch */
    ClipWork work2;
    float tmp2[4];

    sceVu0ScaleVector(tmp, dir, d0 + d1);
    sceVu0AddVector(work.pt[0], org, tmp);
    work.pt[1][0] = work.pt[0][0];
    work.pt[1][1] = work.pt[0][1];
    work.pt[1][2] = work.pt[0][2];
    work.pt[0][1] -= 100.0f;
    work.pt[1][1] += 100.0f;
    ClipFloor(&work);
    if (work.floor.elem != 0) {
#ifdef DEBUG
        sceVu0ScaleVector(tmp2, dir, d0);
        sceVu0AddVector(work2.pt[0], org, tmp2);
        work2.pt[1][0] = work2.pt[0][0];
        work2.pt[1][1] = work2.pt[0][1];
        work2.pt[1][2] = work2.pt[0][2];
        work2.pt[0][1] -= 100.0f;
        work2.pt[1][1] += 100.0f;
        ClipFloor(&work2);
        if (work2.floor.elem == 0) {
            scePrintf("env: ditch without floor at its near edge\n");
        }
#endif
        out[0] = work.pt[2][0];
        out[1] = work.pt[2][1];
        out[2] = work.pt[2][2];
        return 1;
    }
    return 0;
}

static int GetDitchPosition(float *out, float *org, float *dir, float d0, float d1, float h)
{
    if (ICO_JUN26) {
        return GetDitchPosition_jun26(out, org, dir, d0, d1, h);
    }
    if (ICO_NTSCAUG6) {
        return GetDitchPosition_ntscaug6(out, org, dir, d0, d1, h);
    }
    ClipWork work;
    float tmp[4];
    /* work2 and tmp2 are read only by the DEBUG build's second probe in the
       hit branch */
    ClipWork work2;
    float tmp2[4];

    sceVu0ScaleVector(tmp, dir, d0 + d1);
    sceVu0AddVector(work.pt[0], org, tmp);
    work.pt[1][0] = work.pt[0][0];
    work.pt[1][1] = work.pt[0][1];
    work.pt[1][2] = work.pt[0][2];
    work.pt[0][1] -= 100.0f;
    work.pt[1][1] += h + 100.0f;
    ClipFloor(&work);
    if (work.floor.elem != 0) {
#ifdef DEBUG
        sceVu0ScaleVector(tmp2, dir, d0);
        sceVu0AddVector(work2.pt[0], org, tmp2);
        work2.pt[1][0] = work2.pt[0][0];
        work2.pt[1][1] = work2.pt[0][1];
        work2.pt[1][2] = work2.pt[0][2];
        work2.pt[0][1] -= 100.0f;
        work2.pt[1][1] += h + 100.0f;
        ClipFloor(&work2);
        if (work2.floor.elem == 0) {
            scePrintf("env: ditch without floor at its near edge\n");
        }
#endif
        out[0] = work.pt[2][0];
        out[1] = work.pt[2][1];
        out[2] = work.pt[2][2];
        return 1;
    }
    return 0;
}

inline void GetCollisCenterPositionSimple(void *out, void *obj, void *corners)
{
    sceVu0FVECTOR acc;
    char *w;
    int i;
    ((int *)acc)[0] = 0;
    ((int *)acc)[1] = 0;
    ((int *)acc)[2] = 0;
    for (i = 0, w = (char *)corners; i < 4; i++) {
        sceVu0AddVector(acc, acc, (float *)w);
        w += 0x10;
    }
    sceVu0ScaleVector((float *)out, acc, 0.25f);
    if (obj != 0) {
        ((union ENVIF *)((char *)out + 0xC))->f = 1.0f;
        sceVu0ApplyMatrix(out, (void *)GOBJ_SUB(obj)->nodeMtx, out);
    }
}

typedef struct { /* field names derived */
    int on;
    char *name;
} OrientFlagRow; /* derived name */

static void DebugActOrientFlag_ntsc(unsigned int *f)
{
    OrientFlagRow tbl[16] = {
        {(f[1] >> 11) & 1, "climb_50  "},   {(f[1] >> 12) & 1, "climb_100 "},
        {(f[1] >> 13) & 1, "climb_200 "},   {(f[1] >> 14) & 1, "climb_300 "},
        {(f[1] >> 29) & 1, "hold_box  "},   {(f[2] >> 6) & 1, "hang_hand "},
        {(f[2] >> 7) & 1, "hang_breas"},    {(f[2] >> 16) & 1, "ladder_up "},
        {(f[2] >> 17) & 1, "ladder_dow"},   {(f[2] >> 25) & 1, "down_cliff"},
        {(f[2] >> 27) & 1, "walk_wall"},    {(f[2] >> 29) & 1, "walk_stair"},
        {(f[2] >> 30) & 1, "pulledup_50 "}, {(f[2] >> 31) & 1, "pulledup_100"},
        {f[3] & 1, "pulledup_200"},         {-1},
    };
    int y = 40;
    int i;

    for (i = 0; tbl[i].on != -1; i++) {
        if (tbl[i].on) {
            if (debug_font_flag & 1) {
                debug_Printf(10, y += 8, 0x0FFFFFFF, "%s=on\n", tbl[i].name);
            }
        } else {
            if (debug_font_flag & 1) {
                debug_Printf(10, y += 8, 0x0FFFFFFF, "%s=off\n", tbl[i].name);
            }
        }
    }
}

static void DebugActOrientFlag_jun26(unsigned int *f)
{
    OrientFlagRow tbl[16] = {
        {(f[1] >> 8) & 1, "climb_50  "},    {(f[1] >> 9) & 1, "climb_100 "},
        {(f[1] >> 10) & 1, "climb_200 "},   {(f[1] >> 11) & 1, "climb_300 "},
        {(f[1] >> 26) & 1, "hold_box  "},   {(f[2] >> 3) & 1, "hang_hand "},
        {(f[2] >> 4) & 1, "hang_breas"},    {(f[2] >> 12) & 1, "ladder_up "},
        {(f[2] >> 13) & 1, "ladder_dow"},   {(f[2] >> 19) & 1, "down_cliff"},
        {(f[2] >> 20) & 1, "walk_wall"},    {(f[2] >> 22) & 1, "walk_stair"},
        {(f[2] >> 23) & 1, "pulledup_50 "}, {(f[2] >> 24) & 1, "pulledup_100"},
        {(f[2] >> 25) & 1, "pulledup_200"}, {-1},
    };
    int y = 40;
    int i;

    for (i = 0; tbl[i].on != -1; i++) {
        if (tbl[i].on) {
            if (debug_font_flag & 1) {
                debug_Printf(10, y += 8, 0x0FFFFFFF, "%s=on\n", tbl[i].name);
            }
        } else {
            if (debug_font_flag & 1) {
                debug_Printf(10, y += 8, 0x0FFFFFFF, "%s=off\n", tbl[i].name);
            }
        }
    }
}

static void DebugActOrientFlag_aug6(unsigned int *f)
{
    OrientFlagRow tbl[16] = {
        {(f[1] >> 11) & 1, "climb_50  "},   {(f[1] >> 12) & 1, "climb_100 "},
        {(f[1] >> 13) & 1, "climb_200 "},   {(f[1] >> 14) & 1, "climb_300 "},
        {(f[1] >> 29) & 1, "hold_box  "},   {(f[2] >> 6) & 1, "hang_hand "},
        {(f[2] >> 7) & 1, "hang_breas"},    {(f[2] >> 15) & 1, "ladder_up "},
        {(f[2] >> 16) & 1, "ladder_dow"},   {(f[2] >> 24) & 1, "down_cliff"},
        {(f[2] >> 26) & 1, "walk_wall"},    {(f[2] >> 28) & 1, "walk_stair"},
        {(f[2] >> 29) & 1, "pulledup_50 "}, {(f[2] >> 30) & 1, "pulledup_100"},
        {(f[2] >> 31) & 1, "pulledup_200"}, {-1},
    };
    int y = 40;
    int i;

    for (i = 0; tbl[i].on != -1; i++) {
        if (tbl[i].on) {
            if (debug_font_flag & 1) {
                debug_Printf(10, y += 8, 0x0FFFFFFF, "%s=on\n", tbl[i].name);
            }
        } else {
            if (debug_font_flag & 1) {
                debug_Printf(10, y += 8, 0x0FFFFFFF, "%s=off\n", tbl[i].name);
            }
        }
    }
}

void DebugActOrientFlag(unsigned int *f)
{
    if (ICO_JUN26) {
        DebugActOrientFlag_jun26(f);
        return;
    }
    if (ICO_NTSC) {
        DebugActOrientFlag_ntsc(f);
        return;
    }
    if (ICO_AUG6) {
        DebugActOrientFlag_aug6(f);
        return;
    }
    OrientFlagRow tbl[16] = {
        {(f[1] >> 18) & 1, "climb_50  "},  {(f[1] >> 19) & 1, "climb_100 "},
        {(f[1] >> 20) & 1, "climb_200 "},  {(f[1] >> 21) & 1, "climb_300 "},
        {(f[2] >> 4) & 1, "hold_box  "},   {(f[2] >> 13) & 1, "hang_hand "},
        {(f[2] >> 14) & 1, "hang_breas"},  {(f[2] >> 24) & 1, "ladder_up "},
        {(f[2] >> 25) & 1, "ladder_dow"},  {(f[3] >> 1) & 1, "down_cliff"},
        {(f[3] >> 3) & 1, "walk_wall"},    {(f[3] >> 5) & 1, "walk_stair"},
        {(f[3] >> 6) & 1, "pulledup_50 "}, {(f[3] >> 7) & 1, "pulledup_100"},
        {(f[3] >> 8) & 1, "pulledup_200"}, {-1},
    };
    int y = 40;
    int i;

    for (i = 0; tbl[i].on != -1; i++) {
        if (tbl[i].on) {
            if (debug_font_flag & 1) {
                debug_Printf(10, y += 8, 0x0FFFFFFF, "%s=on\n", tbl[i].name);
            }
        } else {
            if (debug_font_flag & 1) {
                debug_Printf(10, y += 8, 0x0FFFFFFF, "%s=off\n", tbl[i].name);
            }
        }
    }
}

static inline void ACTSetEnvAllmighty_jun26(GObj *self)
{
    Act *s = GOBJ_ACT(self);
    s->wish0.ll |= (1ULL << 37);
    s->wish0.ll |= (1ULL << 38);
    s->wish0.ll |= (1ULL << 39);
    s->wish0.ll |= (1ULL << 40);
    s->wish0.ll |= (1ULL << 42);
    s->wish0.ll |= (1ULL << 43);
    if (ACTGame_FLAG_TETSUNAGI()) {
        s->flags18.ll &= ~(1ULL << 37);
        s->handFreeFrame = 0;
    } else {
        if ((int)(s->flags18.ll >> 37) & 1)
            s->wish0.ll |= (1ULL << 44);
        s->handFreeFrame += 1;
    }
    s->wish0.ll |= (1ULL << 47);
    s->wish0.ll |= (1ULL << 48);
    s->wish0.ll |= (1ULL << 49);
    s->wish0.ll |= (1ULL << 50);
    s->wish0.ll |= (1ULL << 46);
    s->wish1.ll |= (1ULL << 33);
}

inline void ACTSetEnvAllmighty(GObj *self)
{
    if (ICO_JUN26) {
        ACTSetEnvAllmighty_jun26(self);
        return;
    }
    Act *s = GOBJ_ACT(self);
    if (ICO_NTSCAUG6JUN26) {
        s->wish0.ll |= (1ULL << 37);
    }
    s->wish0.ll |= (1ULL << 38);
    s->wish0.ll |= (1ULL << 39);
    s->wish0.ll |= (1ULL << 40);
    if (ICO_NTSCAUG6JUN26) {
        s->wish0.ll |= (1ULL << 42);
        s->wish0.ll |= (1ULL << 43);
        if (ACTGame_FLAG_TETSUNAGI()) {
            s->flags18.ll &= ~(1ULL << 38);
            s->handFreeFrame = 0;
        } else {
            if ((int)(s->flags18.ll >> 38) & 1)
                s->wish0.ll |= (1ULL << 44);
            s->handFreeFrame += 1;
        }
        s->wish0.ll |= (1ULL << 47);
        s->wish0.ll |= (1ULL << 48);
        s->wish0.ll |= (1ULL << 49);
        s->wish0.ll |= (1ULL << 50);
        s->wish0.ll |= (1ULL << 46);
        s->wish1.ll |= (1ULL << 36);
    } else {
        s->wish0.ll |= (1ULL << 41);
        s->wish0.ll |= (1ULL << 44);
        s->wish0.ll |= (1ULL << 45);
        if (ACTGame_FLAG_TETSUNAGI()) {
            s->flags18.ll &= ~(1ULL << 43);
            s->handFreeFrame = 0;
        } else {
            if ((int)(s->flags18.ll >> 43) & 1)
                s->wish0.ll |= (1ULL << 46);
            s->handFreeFrame += 1;
        }
        s->wish0.ll |= (1ULL << 50);
        s->wish0.ll |= (1ULL << 51);
        s->wish0.ll |= (1ULL << 52);
        s->wish0.ll |= (1ULL << 53);
        s->wish0.ll |= (1ULL << 49);
        s->wish1.ll |= (1ULL << 43);
    }
}

inline int CheckWallAttributeEdegWall(GObj *obj)
{
    if (stage_no == 4) {
        return (unsigned char)CheckPureWallAttribute(obj, 0x1000);
    }
    return (unsigned char)CheckWallAttribute(obj, 0x1000);
}

/* The motion record at actor + 0x130 and the two sub-object words
   ACTGetEnvironment's head reads that Sub15C does not name yet (the wall
   record at 0x574, the wall height at 0x5A4). */
typedef struct { /* field names derived */
    char pad000[272];
    float cliffDepth; /* 0x110 */
    float cliffDist;  /* 0x114 */
    char pad118[24];
    float height; /* 0x130 */
    char pad134[4];
    float wallDist; /* 0x138 */
} EnvMotion;        /* derived name */

typedef struct { /* field names derived */
    char pad000[1396];
    char *wallRec; /* 0x574 */
    char pad578[44];
    float wallTop; /* 0x5A4 */
} EnvSub;          /* derived name */

/* motionOrientManager.h declares none of the motion tables */
extern MotionDef motionKind[];

/* the negated-orient angle, eight call sites */
static inline int rotyFromBack(void *o, float *v) /* derived name */
{
    float t[4];

    sceVu0ScaleVector(t, v, -1.0f);
    return _RotyGV(o, t);
}

/* the same with the scale as a parameter, two sites */
static inline int rotyFromScaled(void *o, float *v, float s) /* derived name */
{
    float t[4];

    sceVu0ScaleVector(t, v, s);
    return _RotyGV(o, t);
}

/* the absolute values of the two above */
static inline int absRotyFromBack(void *o, float *v) /* derived name */
{
    int r = rotyFromBack(o, v);

    return (r < 0) ? -r : r;
}

static inline int absRotyFromScaled(void *o, float *v, float s) /* derived name */
{
    int r = rotyFromScaled(o, v, s);

    return (r < 0) ? -r : r;
}

/* the ditch-height probe, one site */
static inline unsigned char ditchProbe(GObj *o, float h) /* derived name */
{
    ClipWork work;
    Act *s;
    float y, d;

    s = GOBJ_ACT(o);
    if (o == boyGObj && stageData[stage_no].flag2 && (s->actMode == 4 || s->actMode == 5)) {
        memset(&work, 0, ICO_MAX_SIZE(ClipWork, 0xC0));
        GetSkeltonPosition(work.pt[0], o, PAL_NTSCAUG6(0x2C, 44));
        work.pt[1][0] = work.pt[0][0];
        work.pt[1][2] = work.pt[0][2];
        work.pt[1][1] = work.pt[0][1] + 200.0f;
        ClipFloor(&work);
        if (work.floor.elem) {
            y = work.pt[2][1] - work.pt[0][1];
            d = h + y;
            if (d < 250.0f)
                return 0;
        }
    }
    return 1;
}

/* The collision-centre wrapper and the scaled offset around it, four sites
   with scales 5, 45, 30, 30.  It reads the wall record (+0x188) or the cliff
   record (+0x198) of the object's collision data, as `cliff` selects. */
static inline void collisCenter(float *out, void *ref, void *o, int cliff) /* derived name */
{
    float *p;

    if (!cliff)
        p = ICO_RAW(float *, ((union ENVIF *)&((struct GObj *)o)->dobj)->i, 0x188,
                    (float *)GOBJ_SUB(o)->root.wall.elem);
    else
        p = ICO_RAW(float *, ((union ENVIF *)&((struct GObj *)o)->dobj)->i, 0x198,
                    (float *)GOBJ_SUB(o)->root.cliffWall.elem);
    GetCollisCenterPositionSimple(out, 0, p);
    if (ref != 0) {
        ((union ENVIF *)((char *)out + 0xC))->f = 1.0f;
        sceVu0ApplyMatrix(out, (void *)GOBJ_SUB(ref)->nodeMtx, out);
    }
}

/* the wrapper with no reference object, two sites (the wall and the cliff
   collision centres) */
static inline void collisCenterOwn(float *out, void *o, int cliff) /* derived name */
{
    collisCenter(out, 0, o, cliff);
}

static inline void pullPosition(float *out, void *o, void *ref, float k) /* derived name */
{
    char *s = ((struct GObj *)o)->act;
    float t[4];
    collisCenter(out, ref, o, 0);
    sceVu0ScaleVector(t, (float *)((char *)((Act *)s)->env.wallOrient), k);
    sceVu0AddVector(out, out, t);
}

/* the actor's position moved back from the wall by the wall distance less
   a margin: -20 for an enemy (kind 4), 5 for the others */
static inline void wallContactPosEnemy(void *o, float *v, float top, float *out) /* derived name */
{
    float p[4], t[4];
    float d = -20.0f;

    GetRootPosition(p, o);
    sceVu0ScaleVector(t, v, -(top - d));
    sceVu0AddVector(out, p, t);
}

static inline void wallContactPos(void *o, float *v, float top, float *out) /* derived name */
{
    float p[4], t[4];
    float d = 5.0f;

    GetRootPosition(p, o);
    sceVu0ScaleVector(t, v, -(top - d));
    sceVu0AddVector(out, p, t);
}

/* The environment check's TTY trace, built only when DEBUG is defined; the
   retail build leaves the helper without a body. */
static __inline__ void envDebugPrint(void) /* derived name */
{
#ifdef DEBUG
    scePrintf("env: girl climb height over 195\n");
#endif
}

/* ACTGetEnvironment keeps its line breaks as written: under -g a moved line
   changes the code, so the formatter leaves it alone. */
/* clang-format off */
/* the box loop's four sides */
#define BOX_DY ((p100[1] - prj[1]) < 0.0f ? -(p100[1] - prj[1]) : (p100[1] - prj[1])) /* derived name */
#define BOX_SIDE(lo, hi, ofs, ang, cond, to) /* derived name */ \
    if ((lo) < p120[0] && p120[0] <= (hi)) {                                                     \
        sceVu0ScaleVector(GOBJ_WORK(self)->boxSidePos, env->cliffOrient,                       \
                          (p120[0] < 0.0f ? -p120[0] : p120[0]) - (ofs));                       \
        _ApplyRyGV(GOBJ_WORK(self)->boxSidePos, (ang));                                          \
        sceVu0AddVector(GOBJ_WORK(self)->boxSidePos, pos, GOBJ_WORK(self)->boxSidePos);           \
        GOBJ_WORK(self)->boxSideSet = 1;                                                         \
        if (cond)                                                                                \
            sel = (to);                                                                          \
        break;                                                                                   \
    }

static float PosOrFar(float hgt) /* derived name */
{
    if (hgt < 0.0f)
        return 3.40282347e+38f /* FLT_MAX */;
    return hgt;
}

static int CheckWallAttributeNotYorda(void *self, int attr, int notYorda) /* derived name */
{
    GObj *o = self;

    if (notYorda && o == girlGObj)
        return 0;
    return CheckWallAttribute(o, attr);
}

static void ACTGetEnvironment_ntsc(void *self, void *dir, float *orient, EnvFlag *flags, ActEnv *env)
{
    float prj[4];
    float pos[4];
    float ori[4];
    Act *sub = GOBJ_ACT(self);
    GObj *obj = GOBJ_SUB(self)->root.wall.o.obj;
    GObj *parent = GOBJ_SUB(self)->parent.obj;
    float dist = ICO_RAW(float, sub->motReq, 0x138, ((struct MotCtrl *)sub->motReq)->wallDist);
    float hgt =
        -ICO_RAW(float, sub->motReq, 0x130, ((struct MotCtrl *)sub->motReq)->wallFloorHeight);
    float wallh = -GOBJ_SUB(self)->ctrl.wallTopHeight;
    float hh = ICO_RAW(float, sub->motReq, 0x114, ((struct MotCtrl *)sub->motReq)->cliffDist);
    float f26 = ICO_RAW(float, sub->motReq, 0x110, ((struct MotCtrl *)sub->motReq)->cliffHeight);
    int v1D8 = 1;
    int v1DC = 1;
    int v1E0;
    int v1E4 = 0;
    int v1E8 = 0;
    int wallHit = GOBJ_SUB(self)->ctrl.wallHit;
    int fieldWallHit = GOBJ_SUB(self)->ctrl.fieldWallHit;
    GObj *v1EC = 0;
    float k;
    float kk;
    float kd;
    int g;

    GObj *o;

    memset(prj, 0, 16);
    if ((char *)GOBJ_SUB(self)->root.wall.elem == 0) {
        fieldWallHit = 0;
        wallHit = 0;
    }
    if (fieldWallHit == 0 && wallHit == 0)
        dist = 3.40282347e+38f /* FLT_MAX */;
    if (GOBJ_SUB(self)->ctrl.cliffEdge == 0)
        hh = 3.40282347e+38f /* FLT_MAX */;
    if ((int)(sub->flags18.ll >> 47) & 1)
        v1D8 = 0;
    if (GOBJ_SUB(self)->ctrl.groundHeight > _ACTGame_GetParamF(2)) {
        v1D8 = 0;
        v1DC = 0;
    }
    GetRootProjectionPosOfGObj(prj, self);
    GetRootPosition(pos, self);
    GetSkeltonOrient(ori, self, 44);
    env->motOriReq = *(MotOriReq *)&GOBJ_SUB(self)->root.wall;
    sub->flags18.ll &= ~(1ULL << 39);
    sub->flags18.ll &= ~(1ULL << 40);
    sub->flags18.ll &= ~(1ULL << 62);
    if ((int)(sub->flags20.ll >> 5) & 1) {
        k = 0.0f;
        v1E0 = 0;
    } else if ((int)(sub->flags20.ll >> 4) & 1) {
        k = 100.0f;
        v1E0 = 0;
    } else {
        k = 300.0f;
        v1E0 = 1;
    }
    if (self == girlGObj)
        v1E0 = 0;
    {
        float p40[4], p50[4], p60[4], p70[4], p80[4];

        for (o = isysGObjSearchFromObjKindID_begin(43); o != 0;
             o = isysGObjSearchFromObjKindID_next(o)) {
            if (o->active) {
                if (GetCageChainPoint(p40, p50, o)) {
                    if (_DistxzSqGV(test_CURRENTROOT(self), p40) < 4900.0f && p50[1] > pos[1]) {
                        v1EC = o;
                        env->cageObj.obj = o;
                        break;
                    }
                }
            }
        }
        if (v1EC != 0) {
            GetRootPositionHandExtra(self, p60);
            GetCageChainPoint(p70, p80, v1EC);
            if (p70[1] + 50.0f < p60[1])
                flags[0].w |= 0x800000;
            if (((p60[1] - p70[1]) < 0.0f ? -(p60[1] - p70[1]) : (p60[1] - p70[1])) < 100.0f)
                flags[0].w |= 0x1000000;
            debug_NMarker(p80, 0, 0xFF, 0, 100.0f);
            debug_NMarker(p70, 0, 0, 0xFF, 100.0f);
        }
    }
    if (wallHit != 0) {
        if (CheckPureWallAttribute(self, 0x300) || CheckPureWallAttribute(self, 0x500) ||
            CheckPureWallAttribute(self, 0x600))
            hgt = wallh = 3.40282347e+38f /* FLT_MAX */;
    }
    if (GOBJ_SUB(self)->ctrl.cliffEdge) {
        if (CheckPureCliffAttribute(self, 0x300) || CheckPureCliffAttribute(self, 0x500) ||
            CheckPureCliffAttribute(self, 0x600))
            hh = 3.40282347e+38f /* FLT_MAX */;
    }
    if ((fieldWallHit != 0 || wallHit != 0) && (char *)GOBJ_SUB(self)->root.wall.elem != 0) {
        GetOrientOfWall(env->wallOrient, GOBJ_SUB(self)->root.wall.elem, &GOBJ_SUB(self)->root.wall.o);
        env->wallOrient[3] = 1.0f;
        if (wallHit != 0) {
            float p60[4];
            int c1 = 1;
            int c2 = 1;
            int r;

            if (ACTGame_FLAG_TETSUNAGI()) {
                if (self == boyGObj)
                    c2 = 0;
                if (self == girlGObj)
                    c1 = 0;
            }
            GetSkeltonOrient(p60, self, 44);
            r = rotyFromBack(p60, env->wallOrient);
            if (c2 && 30 < r)
                flags[0].w |= 0x10;
            if (c1 && r < -30)
                flags[0].w |= 8;
        }
        if (fieldWallHit != 0) {
            if (dist < k) {
                int ry = absRotyFromBack(dir, env->wallOrient);

                sub->flags18.ll |= (1ULL << 51);
                if (dist < 60.0f && ry < 30)
                    sub->flags18.ll |= (1ULL << 50);
            }
        }
    }
    if (wallHit == 0 && GOBJ_SUB(self)->ctrl.sideWall) {
        if (GOBJ_SUB(self)->ctrl.sideWallDist < 100.0f) {
            if (absRotyFromBack(dir, (float *)GOBJ_SUB(self) ->ctrl.sideWallNormal) < 40) {
                sub->flags18.ll |= (1ULL << 39);
                sub->flags18.ll |= (1ULL << 40);
            }
        }
    }
    if (dist != 3.40282347e+38f /* FLT_MAX */ && wallHit != 0 && v1D8) {
        void *ori2 = test_CURRENTORIENT(self);
        int wallDeg;

        wallDeg = absRotyFromBack(ori2, env->wallOrient);
        env->wallWord = ((FcWallEnt *)env->motOriReq.a.wall.elem)->attr;
        wallHit = CheckPureWallAttribute(self, 0x1000) & 0xFF;
        env->wallObj = obj;
        flags[0].w |= 1;
        if (hgt < wallh && hgt != -3.40282347e+38f /* -FLT_MAX */)
            hgt = wallh;
        if (dist < k && 40.0f <= PosOrFar(hgt))
            sub->flags18.ll |= (1ULL << 51);
        if (dist < 300.0f && PosOrFar(hgt) <= 250.0f)
            flags[0].w |= 2;
        if (self == girlGObj && dist < 300.0f && obj->kind == 17 &&
            IsThisBoxTruck(obj) == 7 && absRotyFromBack(dir, env->wallOrient) < 45 &&
            absRotyFromBack(orient, env->wallOrient) < 45 && _AbsRotyGV(dir, orient) < 45)
            sub->flags20.ll |= (1ULL << 22);
        if (CheckWallAttributeNotYorda(self,0xB000, 1) || CheckWallAttributeNotYorda(self,0xE000, 1) ||
            CheckWallAttributeNotYorda(self,0xC000, 0) || CheckWallAttributeNotYorda(self,0xD000, 1) ||
            CheckWallAttributeEdegWall(self) || CheckWallAttributeNotYorda(self,0x3000, 0))
            hgt = wallh;
        if (self == girlGObj && CheckPureWallAttribute(self, 0x7000)) {
            wallh = 3.40282347e+38f /* FLT_MAX */;
            hgt = wallh;
            if (ACTGame_FLAG_TETSUNAGI() &&
                test_CURRENTROOT((girlGObj))[1] >
                    test_CURRENTROOT(boyGObj)[1] + 50.0f) {
                float p60[4], p70[4], p80[4];
                float p90[4][4];

                sceVu0ScaleVector(p60, env->wallOrient, -1.0f);
                GetMatrixDirectionToZ(p90[0], p60);
                sceVu0SubVector(p70, test_CURRENTROOT(boyGObj),
                                test_CURRENTROOT((girlGObj)));
                p70[3] = 0.0f;
                sceVu0ApplyMatrix(p80, p90, p70);
                if (dist < p80[2])
                    sub->flags20.ll |= (1ULL << 8);
            }
        }
        if (dist < 40.0f) {
            sub->flags18.ll |= (1ULL << 39);
            if (136 <= _AbsRotyGV(test_CURRENTORIENT(self), env))
                sub->flags18.ll |= (1ULL << 40);
        }
        {
            float p60[4];
            int t7 = 90.0f < hgt && hgt < 110.0f && wallHit == 0;
            int t3;
            char t16;
            char t17;
            MotionDef *row;

            if (190.0f < hgt && hgt < 210.0f && hgt < 40.0f) {
            }
            row = &motionKind[GOBJ_SUB(self)->ctrl.motion];
            g = 1;
            if ((row->modeBits.word >> 19) & 7) {
                kk = 60.0f;
            } else if ((row->flags.word >> 28) & 1) {
                kk = 50.0f;
            } else {
                kk = 40.0f;
            }
            if (dist < 120.0f && t7) {
                sceVu0ScaleVector(p60, env->wallOrient, dist);
                sceVu0AddVector((float *)GOBJ_WORK(self)->effRec[1].pos,
                                pos, p60);
                sceVu0ScaleVector((float *)GOBJ_WORK(self)->effRec[1].dir,
                                  env->wallOrient, -1.0f);
                GOBJ_WORK(self)->effRec[1].power = 40.0f;
                GOBJ_WORK(self)->effRec[1].frames = 20;
                GOBJ_WORK(self)->effRec[1].kind = 1;
                flags[0].w |= 0x40000000;
            }
            if (self == girlGObj && _ACTCharStatus_Check(self, 26)) {
                sceVu0SubVector(p60, test_CURRENTROOT((girlGObj)),
                                test_CURRENTROOT(boyGObj));
                p60[1] = 0.0f;
                if (sceVu0InnerProduct(p60, test_CURRENTORIENT(boyGObj)) < 100.0f) {
                    int t = 0;

                    if (obj->kind == 17)
                        t = (GOBJ_SUB(boyGObj)->parent.obj != 0 &&
                             obj != GOBJ_SUB(boyGObj)->parent.obj);
                    else
                        t = 0;
                    if (!t)
                        g = 0;
                }
            }
            t3 = 10.0f < hgt && hgt < 75.0f && wallHit == 0;
            t17 = 75.0f < hgt && hgt < 150.0f && wallHit == 0;
            t16 = 150.0f < hgt && hgt < 250.0f;
            if (self != boyGObj) {
                if (wallHit != 0)
                    t16 = 0;
            }
            if (dist < kk && g) {
                if (t3) {
                    if (CheckPureWallAttribute(self, 0xA00))
                        flags[1].w |= 0x1000;
                    else
                        flags[1].w |= 0x800;
                }
                if (t17)
                    flags[1].w |= 0x1000;
                if (t16)
                    flags[1].w |= 0x2000;
                if (sub->wish1.ll & 0x7800) {
                    if (((int)(sub->wish1.ll >> 13) & 1) &&
                        ((struct GObj *)self)->kind == 4)
                        wallContactPosEnemy(self, env->wallOrient, dist, sub->env.wallPos);
                    else
                        wallContactPos(self, env->wallOrient, dist, sub->env.wallPos);
                }
                if (80.0f < hgt && hgt < 180.0f) {
                    if (obj->kind == 17)
                        flags[1].w |= 0x10000;
                    else
                        flags[1].w |= 0x8000;
                }
                if (CheckPureWallAttribute(self, 0x2000) && 80.0f < wallh && wallh < 180.0f)
                    flags[1].w |= 2;
            }
            if (dist < 50.0f) {
                if (!((int)(sub->flags20.ll >> 3) & 1) &&
                    obj->kind == 16) {
                    float rad = (self == boyGObj) ? 30.0f : 10.0f;

                    GetSofaPosition(self, obj);
                    debug_NMarker(sub->env.sofaPos, 0, 0xFF, 0, 100.0f);
                    if (_DistxzSqGV(prj, sub->env.sofaPos) < rad * rad) {
                        flags[1].w |= 1;
                        env->sofaObj.i = (ICO_WORD)obj;
                    }
                }
        if (obj->kind == 17 && !CheckPureWallAttribute(self, 0xB00)) {
            float p70[4];

            flags[1].w |= 0x40000000;
            env->boxObj = obj;
            if (CanHoldBox(obj) && GetBoxHoldPoint(p70, obj, self)) {
                flags[1].w |= 0x20000000;
                env->holdBoxObj = obj;
            }
        }
        if (obj->kind == 18 && CheckWallAttribute(self, 0x700)) {
            flags[1].w |= 0x80000000;
            env->barObj = obj;
        }
        if (obj->kind == 23 && CheckPureWallAttribute(self, 0x500)) {
            flags[2].w |= 1;
            env->pullParent = parent;
            env->pullObj = obj;
            pullPosition(env->pullPos, self, obj, 5.0f);
        }
        if (obj->kind == 22 && CheckWallAttribute(self, 0x500) &&
            CanFloorLeverPull(obj)) {
            flags[2].w |= 2;
            env->pullObj = obj;
            pullPosition(env->pullPos, self, obj, 45.0f);
            {
                float p70[4];

                sceVu0ScaleVector(p70, env->wallOrient, -10.0f);
                _ApplyRyGV(p70, 1.5707964f);
                sceVu0AddVector(env->pullPos, env->pullPos, p70);
            }
        }
        if (obj->kind == 24 && CheckWallAttribute(self, 0x600) &&
            CanWallLeverPull(obj)) {
            flags[2].w |= 4;
            env->pullObj = obj;
            pullPosition(env->pullPos, self, obj, 30.0f);
        }
        if (obj->kind == 25 && CheckWallAttribute(self, 0x600) &&
            CanWallLeverPull(obj)) {
            flags[2].w |= 8;
            env->pullObj = obj;
            pullPosition(env->pullPos, self, obj, 30.0f);
        }
    }
    if (dist < 200.0f) {
        int b = (dist < 40.0f) ? 1 : 0;

        if (!((stage_no == 84 || stage_no == 3 || stage_no == 46) && ((struct GObj *)self)->kind == 4) &&
            CheckPureWallAttribute(self, 0x400)) {
            flags[2].bit.b16 = b;
            flags[2].w |= 0x8000;
            env->edgeOrient[0] = env->wallOrient[0];
            env->edgeOrient[1] = env->wallOrient[1];
            env->edgeOrient[2] = env->wallOrient[2];
            collisCenterOwn(env->edgePos, self, 0);
            {
                float p70[4];

                sceVu0ScaleVector(p70, env->wallOrient, 30.0f);
                sceVu0AddVector(env->edgePos, env->edgePos, p70);
            }
            env->edgePos[3] = 1.0f;
        }
        if (CheckPureWallAttribute(self, 0xC000)) {
            flags[2].bit.b10 = b;
        }
    }
    switch (((int)(&motionKind[GOBJ_SUB(self)->ctrl.motion])->modeBits.word << 6) >> 30) {
    default:
        kd = 60.0f;
        break;
    case -1:
        if (CheckWallAttributeEdegWall(self)) {
            kd = 30.0f;
        } else {
            kd = GetCorrectDistance(wallDeg, motionKind[GOBJ_SUB(self)->ctrl.motion].clipRadius + 2.0f);
        }
        kd = (kd < 0.0f) ? 0.0f : ((30.0f < kd) ? 30.0f : kd);
        break;
    case 1:
        kd = 150.0f;
        break;
    }
    if (dist < kd) {
        int c130 = (130.0f <= hgt && hgt < 170.0f);
        char c60a = (60.0f < hgt && hgt < 100.0f);
        int c60b = (60.0f < hgt && hgt < 150.0f);
        int c60c = (60.0f < hgt && hgt < 230.0f);

        if (CheckWallAttribute(self, 0xB000))
            flags[2].bit.b8 = c60b;
        else if (CheckWallAttribute(self, 0xE000))
            flags[2].bit.b9 = c60b;
        else if (CheckWallAttribute(self, 0xD000))
            flags[2].bit.b12 = c60b;
        else if (CheckWallAttributeEdegWall(self)) {
            flags[2].bit.b13 = c60b;
            if (((unsigned int)flags[2].w >> 13) & 1) {
                if (ditchProbe(self, hgt) == 0)
                    flags[2].w &= ~0x2000;
            }
        }
        else if (CheckWallAttribute(self, 0x3000))
            flags[2].bit.b14 = c60b;
        else if (GOBJ_SUB(self)->root.cliffFloor) {
            flags[2].bit.b7 = c60a;
            flags[2].bit.b6 = c130;
            if (obj->kind == 43)
                flags[2].bit.b6 = c60c;
        }
    }
    if (dist < 50.0f && absRotyFromBack(orient, env->wallOrient) < 40 &&
        (self == boyGObj || (130.0f < hgt && obj->kind != 16)))
        ((Act *)sub )->wish1.ll |= (1ULL << 59);
    if (((int)(((Act *)sub )->wish1.ll >> 59) & 1) && 65.0f < PosOrFar(hgt) &&
        (float)wallDeg < 30.0f)
        ((Act *)sub )->wish0.ll |= (1ULL << 41);
    if (dist < 60.0f) {
        int e = ((float)wallDeg < 30.0f) ? 1 : 0;

        if (obj->kind == 53) {
            if (!QueenBarrierInqBreakable())
                ((Act *)sub )->wish0.ll |= (1ULL << 58);
        } else
            ((Act *)sub )->wish0.ll |= (1ULL << 57);
        if (230.0f < PosOrFar(hgt) && !CheckWallAttribute(self, 0x400) &&
            !CheckWallAttribute(self, 0x8000) && obj->kind != 43 &&
            obj->kind != 53) {
            if (e) {
                if (CheckWallAttribute(self, 0xE000))
                    ((Act *)sub )->wish0.ll |= (1ULL << 59);
                else
                    ((Act *)sub )->wish0.ll |= (1ULL << 60);
            }
        }
    }
    if (((struct GObj *)self)->kind == 4 && GOBJ_ACT(self)->enemy->liftKind == 3 &&
        dist < 180.0f && GOBJ_SUB(self)->root.cliffFloor) {
        if (40.0f <= hgt && hgt < 300.0f)
            flags[1].w |= 0x100000;
        else if (300.0f <= hgt && hgt < 500.0f)
            flags[1].w |= 0x200000;
        else if (500.0f <= hgt && hgt < 700.0f)
            flags[1].w |= 0x400000;
    }
        }
    }
    if (hh != 3.40282347e+38f /* FLT_MAX */ && GOBJ_SUB(self)->ctrl.cliffEdge && v1DC) {
        int r;

        GetOrientOfCliffOfGObj(env->cliffOrient, self);
        env->cliffOrient[3] = 1.0f;
        r = absRotyFromScaled(test_CURRENTORIENT(self), env->cliffOrient, 1.0f);
        if (self == boyGObj && girlGObj != 0) {
            float p60[4];

            p60[0] = test_CURRENTROOT((girlGObj))[0];
            p60[1] = test_CURRENTROOT((girlGObj))[1];
            p60[2] = test_CURRENTROOT((girlGObj))[2];
            if (_DistSqGV(pos, p60) < stageData[stage_no].ledgeRange * stageData[stage_no].ledgeRange) {
                float p70[4][4];
                float pB0[4], pC0[4];

                sceVu0SubVector(pB0, p60, pos);
                GetMatrixDirectionToZ(p70[0], env->cliffOrient);
                pB0[3] = 0.0f;
                sceVu0ApplyMatrix(pC0, p70, pB0);
                if (0.0f < pC0[2])
                    v1E4 = 1;
            }
        }
        if (hh < 20.0f && 45 < r) {
            if ((int)(sub->flags20.ll >> 25) & 1) {
                SetMotionDirection(self, env->cliffOrient);
                sub->flags20.ll &= ~(1ULL << 25);
            }
        }
        if (sub->actMode == 41)
            flags[1].w |= 4;
        if (hh < k && 40.0f <= f26)
            sub->flags18.ll |= (1ULL << 52);
        if (hh < 300.0f && 100.0f <= f26) {
            flags[0].w |= 4;
            env->cliffHeight = hh;
        }
        switch ((unsigned int)sub->actMode) {
        case 2:
            if (hh < 20.0f && 180.0f < f26) {
                if (self == boyGObj && 900.0f < f26)
                    flags[2].bit.b25 = v1E0;
                else if (self == boyGObj)
                    flags[2].bit.b26 = v1E0;
                else
                    flags[2].bit.b25 = v1E0;
                if (1000.0f < f26)
                    flags[2].w |= 0x1000000;
                {
                    float p60[4], p70[4];

                    p60[0] = ((float *)orient)[0];
                    p60[1] = ((float *)orient)[1];
                    p60[2] = ((float *)orient)[2];
                    sceVu0ScaleVector(p60, p60, hh);
                    GetRootPosition(p70, self);
                    sceVu0AddVector(env->cliffEdgePos, p70, p60);
                    if (5.0f < hh && CheckFloorAttribute(self, 0xF000) && 20.0f < (float)r) {
                        float d = (15.0f - hh) * 5.0f / 15.0f;
                        float s;
                        float p80[4], p90[4];

                        s = (d < 0.0f) ? 0.0f : ((5.0f < d) ? 5.0f : d);
                        sceVu0ScaleVector(p90, env->cliffOrient, -s);
                        sceVu0AddVector(p80, test_CURRENTROOT(self), p90);
                        env->cliffBackPos[0] = p80[0];
                        env->cliffBackPos[1] = p80[1];
                        env->cliffBackPos[2] = p80[2];
                        flags[3].w |= 0x40;
                        flags[2].w &= ~0x2000000;
                        flags[2].w &= ~0x4000000;
                    }
                }
            }
            break;
        case 112:
            if (hh < 20.0f && 1000.0f < f26)
                flags[2].w |= 0x800000;
            break;
        case 1:
        case 42:
        case 15:
            if (hh < 40.0f && 1000.0f < f26)
                flags[2].w |= 0x800000;
            break;
        case 3:
            if (hh < 40.0f && 1000.0f < f26) {
                flags[2].bit.b25 = v1E0;
                flags[2].w |= 0x800000;
                {
                    float p60[4], p70[4];

                    p60[0] = ((float *)orient)[0];
                    p60[1] = ((float *)orient)[1];
                    p60[2] = ((float *)orient)[2];
                    sceVu0ScaleVector(p60, p60, hh + 10.0f);
                    GetRootPosition(p70, self);
                    sceVu0AddVector(env->cliffEdgePos, p70, p60);
                    if (5.0f < hh && CheckFloorAttribute(self, 0xF000) && 20.0f < (float)r) {
                        float d = (25.0f - hh) * 5.0f / 25.0f;
                        float s;
                        float p80[4], p90[4];

                        s = (d < 0.0f) ? 0.0f : ((5.0f < d) ? 5.0f : d);
                        sceVu0ScaleVector(p90, env->cliffOrient, -s);
                        sceVu0AddVector(p80, test_CURRENTROOT(self), p90);
                        env->cliffBackPos[0] = p80[0];
                        env->cliffBackPos[1] = p80[1];
                        env->cliffBackPos[2] = p80[2];
                        flags[3].w |= 0x40;
                        flags[2].w &= ~0x2000000;
                        flags[2].w &= ~0x800000;
                    }
                }
            }
            break;
        }
        if (ACTGame_FLAG_TETSUNAGI() && hh < 40.0f && 1000.0f < f26) {
            env->cliffContact = *(MotOriReq *)&GOBJ_SUB(self)->root.wall;
            flags[0].w |= 0x400000;
        }
        if (hh < 40.0f) {
            if (!((stage_no == 84 || stage_no == 3 || stage_no == 46) && ((struct GObj *)self)->kind == 4) &&
                CheckPureCliffAttribute(self, 0x400) && 60.0f < f26) {
                env->edgeOrient[0] = env->cliffOrient[0];
                env->edgeOrient[1] = env->cliffOrient[1];
                env->edgeOrient[2] = env->cliffOrient[2];
                flags[2].w |= 0x20000;
                if (hh < 10.0f && absRotyFromScaled(ori, env->cliffOrient, 1.0f) < 60)
                    flags[2].w |= 0x40000;
                collisCenterOwn(env->edgePos, self, 1);
                env->edgePos[3] = 1.0f;
            }
            if (CheckPureCliffAttribute(self, 0xC000))
                flags[2].w |= 0x800;
        }
        if (hh < 25.0f && v1E0 &&
            !(girlGObj != 0 && GOBJ_ACT(girlGObj)->actMode == 107 &&
              GOBJ_ACT(girlGObj)->carrier == self)) {
            if (f26 < 55.0f)
                sub->wish1.ll |= (1ULL << 17);
            else if (f26 < 105.0f)
                sub->wish1.ll |= (1ULL << 18);
            else if (f26 < 205.0f)
                sub->wish1.ll |= (1ULL << 19);
        }

        {
        float p60[4], p70[4], p80[4], p90[4], pA0[4], pB0[4];
        float pC0[4][4];
        float p100[4], p110[4], p120[4], p130[4], p140[4], p150[4], p160[4], p170[4];
        float p180[4], p190[4], p1A0[4];
        int sel;
        int v200;
        int v204;
        int v208;
        float lim;
        float hdif;

        if (self == boyGObj && girlGObj != 0 &&
            GOBJ_ACT(girlGObj)->actMode != 38 && hh < 200.0f &&
            !ACTGame_FLAG_TETSUNAGI() && !CheckPureCliffAttribute(self, 0x7000) &&
            !CheckPureCliffAttribute(self, 0x400) &&
            _AbsRotyGV(env->cliffOrient, ori) < 60) {
            v200 = 1;
            hdif = -GetHeightOfFieldPlaneDifference(boyGObj, girlGObj);
            if (!(hh < 60.0f))
                v200 = 0;
            v204 = 1;
            sel = 0;
            lim = 3.40282347e+38f /* FLT_MAX */;
            GetRootPosition(p60, boyGObj);
            GetRootPosition(p70, girlGObj);
            if (f26 < 55.0f) {
            } else if (f26 < 155.0f) {
                lim = 80.0f;
                sel = 100;
            } else if (f26 < 255.0f) {
                lim = 160.0f;
                sel = 200;
            } else if (f26 < 355.0f) {
                sel = 300;
                lim = 160.0f;
            }
            if (girlGObj != 0 && boyGObj != 0 &&
                test_CURRENTROOT((girlGObj))[1] >
                    test_CURRENTROOT(boyGObj)[1] + 800.0f)
                v204 = 0;
            if (stage_no == 7) {
                GetRootProjectionPosOfGObj(p80, girlGObj);
                if (sel == 200) {
                    if (!(180.0f < p80[1] - prj[1]))
                        v204 = 0;
                    if (prj[0] * p80[0] < 0.0f)
                        v204 = 0;
                }
            }
            if (((int)(GOBJ_ACT(boyGObj)->flags20.ll >> 26) &
                 1) &&
                1600.0f < pos[1] && 200 <= sel)
                sel = 0;
            v208 = (sel < 200);
            if (!v208) {
                pA0[0] = prj[0];
                pA0[1] = prj[1];
                pA0[2] = prj[2];
                sceVu0ScaleVector(p90, env->cliffOrient, hh + 50.0f);
                sceVu0AddVector(pB0, pA0, p90);
                pB0[1] = pB0[1] + f26;
                GetMatrixDirectionToZ(pC0[0], env->cliffOrient);
                for (o = isysGObjSearchFromObjKindID_begin(0x11); o != 0;
                     o = isysGObjSearchFromObjKindID_next(o)) {
                    if (o->active && IsThisBoxTruck(o) != 7) {
                        p100[0] = test_CURRENTROOT(o)[0];
                        p100[1] = test_CURRENTROOT(o)[1];
                        p100[2] = test_CURRENTROOT(o)[2];
                        if (_DistxzSqGV(pB0, p100) < 10000.0f &&
                            !(100.0f < ((pB0[1] - p100[1]) < 0.0f ? -(pB0[1] - p100[1])
                                                                  : (pB0[1] - p100[1])))) {
                            sceVu0SubVector(p110, pos, p100);
                            p110[3] = 0.0f;
                            sceVu0ApplyMatrix(p120, pC0, p110);
                            if (p120[0] < -30.0f || 40.0f < p120[0]) {
                                v204 = 0;
                                break;
                            }
                        }
                    }
                }
            }
            if (v1E4 == 0)
                v204 = 0;
            if (sel != 0 && lim < hdif && v204) {
                GetRootPosition(p140, self);
                sceVu0ScaleVector(p130, env->cliffOrient, hh);
                sceVu0AddVector(env->cliffStepPos, p140, p130);
                GetRootPosition(p160, self);
                sceVu0ScaleVector(p150, env->cliffOrient, hh - 30.0f);
                sceVu0AddVector((float *)GOBJ_WORK(self)->effRec[0].pos, p160, p150);
                ((float *)GOBJ_WORK(self)->effRec[0].dir)[0] = env->cliffOrient[0];
                ((float *)GOBJ_WORK(self)->effRec[0].dir)[1] = env->cliffOrient[1];
                ((float *)GOBJ_WORK(self)->effRec[0].dir)[2] = env->cliffOrient[2];
                GOBJ_WORK(self)->effRec[0].power = 30.0f;
                GOBJ_WORK(self)->effRec[0].frames = 20;
                GOBJ_WORK(self)->effRec[0].kind = 0;
                sub->wish0.ll |= (1ULL << 61);
                if (v200) {
                    if (stage_no == 98) {
                        GObj *box = isysGObjSearchFromObjKindID_begin(17);

                        if (box != 0 &&
                            _DistxzSqGV(test_CURRENTROOT(box), test_CURRENTROOT(self)) < 22500.0f &&
                            !v208 && sel <= 300 &&
                            test_CURRENTROOT(box)[1] > test_CURRENTROOT(self)[1] &&
                            100.0f < ((test_CURRENTROOT(box)[1] - test_CURRENTROOT(self)[1]) < 0.0f
                                          ? -(test_CURRENTROOT(box)[1] - test_CURRENTROOT(self)[1])
                                          : (test_CURRENTROOT(box)[1] - test_CURRENTROOT(self)[1]))) {
                            sceVu0ScaleVector(p170, env->cliffOrient, -50.0f);
                            sel = 200;
                            sceVu0AddVector(env->cliffStepPos, test_CURRENTROOT(box), p170);
                        }
                    }
                    env->cliffSel = sel;
                    switch (sel) {
                    case 100:
                        sub->wish1.ll |= (1ULL << 63);
                        break;
                    case 200:
                        sub->wish2.ll |= 1;
                        break;
                    case 300:
                        sub->wish2.ll |= 2;
                        break;
                    default:
                        debug_assert("src/act-env.c", 2424);
                        __assert("src/act-env.c", 2424, "0");
                        break;
                    }
                }
            }
        }
        if (girlGObj != 0 && self == boyGObj && hh < 200.0f && 350.0f < f26 &&
            v1E4 && !ACTGame_FLAG_TETSUNAGI() &&
            !(_DistSqGV(test_CURRENTROOT(boyGObj), test_CURRENTROOT((girlGObj))) <
              10000.0f) &&
            !(girlGObj != 0 && boyGObj != 0 &&
              test_CURRENTROOT((girlGObj))[1] >
                  test_CURRENTROOT(boyGObj)[1] + 800.0f) &&
            (GOBJ_ACT(girlGObj)->actMode == 4 ||
             !(_DistxzSqGV(test_CURRENTROOT(boyGObj), test_CURRENTROOT((girlGObj))) <
               (hh + 100.0f) * (hh + 100.0f))) &&
            !(_DistxzSqGV(test_CURRENTROOT(boyGObj), test_CURRENTROOT((girlGObj))) < 40000.0f &&
              300.0f < GetHeightOfFieldPlaneDifference(girlGObj, boyGObj))) {
            _OrientXZGV(p130, test_CURRENTROOT((girlGObj)), test_CURRENTROOT(boyGObj));
            if (_AbsRotyGV(p130, env->cliffOrient) < 80) {
                float *tbl;
                int sofa = 0;
                int carry = 0;
                int i;

                getDitchDistTbl(&tbl, 0, &sofa, p160, p170, &carry);
                for (i = 0; 0.0f <= tbl[i]; i++) {
                    if (GetDitchPosition(p140, pos, env->cliffOrient, hh, tbl[i], 0.0f)) {
                        sceVu0ScaleVector(p150, env->cliffOrient, -1.0f);
                        if (sofa) {
                            p140[0] = p160[0];
                            p140[1] = p160[1];
                            p140[2] = p160[2];
                            p150[0] = p170[0];
                            p150[1] = p170[1];
                            p150[2] = p170[2];
                        }
                        if (hh < 60.0f) {
                            sub->env.ditchCarry = carry;
                            env->ditchPos[0] = p140[0];
                            env->ditchPos[1] = p140[1];
                            env->ditchPos[2] = p140[2];
                            env->ditchDir[0] = p150[0];
                            env->ditchDir[1] = p150[1];
                            env->ditchDir[2] = p150[2];
                            sub->wish2.ll |= 0x20;
                        } else {
                            sceVu0ScaleVector(p180, env->cliffOrient, hh - 30.0f);
                            sceVu0AddVector((float *)GOBJ_WORK(self)->effRec[2].pos, pos,
                                            p180);
                            ((float *)GOBJ_WORK(self)->effRec[2].dir)[0] =
                                env->cliffOrient[0];
                            ((float *)GOBJ_WORK(self)->effRec[2].dir)[1] =
                                env->cliffOrient[1];
                            ((float *)GOBJ_WORK(self)->effRec[2].dir)[2] =
                                env->cliffOrient[2];
                            GOBJ_WORK(self)->effRec[2].power = 30.0f;
                            GOBJ_WORK(self)->effRec[2].frames = 20;
                            GOBJ_WORK(self)->effRec[2].kind = 0;
                            sub->wish0.ll |= (1ULL << 63);
                        }
                        break;
                    }
                }
            }
        }
        if (((unsigned int)flags[2].w >> 23) & 1 ? hh < 40.0f : hh < 30.0f) {
            GObj *found = 0;

            p140[0] = env->cliffOrient[0];
            p140[1] = env->cliffOrient[1];
            p140[2] = env->cliffOrient[2];
            _ApplyRyGV(p140, 1.5707964f);
            for (o = isysGObjSearchFromObjKindID_begin(0x15); o != 0;
                 o = isysGObjSearchFromObjKindID_next(o)) {
                if (o->active) {
                    float d;

                    if (CheckChainClimbablePos(o)) {
                        GetChainClimbOrient(p170, o);
                        if (46 <= _AbsRotyGV(p170, env->cliffOrient))
                            continue;
                    }
                    GetRootPosition(p160, o);
                    sceVu0SubVector(p150, p160, prj);
                    d = sceVu0InnerProduct(p150, p140);
                    if (_DistxzSqGV(prj, p160) < 4900.0f &&
                        ((prj[1] - p160[1]) < 0.0f ? -(prj[1] - p160[1])
                                                   : (prj[1] - p160[1])) < 70.0f &&
                        (d < 0.0f ? -d : d) < 100.0f) {
                        found = o;
                        break;
                    }
                }
            }
            if (v1EC != 0) {
                sceVu0SubVector(p180, test_CURRENTROOT(v1EC), pos);
                p180[1] = 0.0f;
                if (0.0f < sceVu0InnerProduct(p180, env->cliffOrient))
                    found = v1EC;
            }
            if (found != 0) {
                sub->wish1.ll |= (1ULL << 54);
                env->frontObj = found;
                p1A0[0] = test_CURRENTROOT(found)[0];
                p1A0[1] = test_CURRENTROOT(found)[1];
                p1A0[2] = test_CURRENTROOT(found)[2];
                sceVu0ScaleVector(p190, env->cliffOrient, -20.0f);
                sceVu0AddVector((float *)&GOBJ_ACT(self)->enemy->ropeCliffX, p1A0, p190);
                GOBJ_ACT(self)->enemy->ropeCliffY = pos[1];
            }
        }
        }
    }
    CheckFloorAttribute(self, 0x200);
    if (self == girlGObj && sub->actMode == 69) {
        float hd = -GetHeightOfFieldPlaneDifference(boyGObj, self);

        if (((int)(((Act *)sub )->wish1.ll >> 11) & 1) && 5.0f < hd) {
            ((Act *)sub )->wish1.ll |= (1ULL << 62);
            ((Act *)sub )->wish2.ll |= 4;
        }
        if (((int)(((Act *)sub )->wish1.ll >> 12) & 1) && 60.0f < hd) {
            if (GOBJ_ACT(boyGObj)->actMode == 55)
                ((Act *)sub )->wish2.ll |= 8;
            ((Act *)sub )->wish2.ll |= 0x10;
        }
        if (((int)(((Act *)sub )->wish1.ll >> 13) & 1) && 195.0f < hd)
            envDebugPrint();
    }
    /* the loop cursor starts at the actor */
    o = self;
    if (girlGObj != 0) {
        sub->wish0.ll |= (1ULL << 45);
    }
    if (sub->heldItem.p != 0)
        sub->wish1.ll |= (1ULL << 37);
    if (self == boyGObj && sub->actMode != 14) {
        GObj *w;

        if (sub->weapon != 0)
            w = CheckSwapableWeapon(sub->weapon, 150.0f);
        else
            w = CheckSwapableWeapon(self, 150.0f);
        if (w != 0) {
            float p60[4], p70[4];

            env->swapWeapon = w;
            sub->wish0.ll |= (1ULL << 52);
            p60[0] = test_CURRENTROOT(w)[0];
            p60[1] = test_CURRENTROOT(w)[1];
            p60[2] = test_CURRENTROOT(w)[2];
            _OrientXZGV(p70, p60, pos);
            if ((_AbsRotyGV(p70, orient) < 45 && _DistxzSqGV(p60, pos) < 6400.0f) ||
                (45 <= _AbsRotyGV(p70, orient) && _DistxzSqGV(p60, pos) < 900.0f)) {
                sub->wish0.ll |= (1ULL << 51);
                env->swapWeapon = w;
            }
        }
    }
    if ((unsigned int)sub->actMode < 0x3B) {
        if (0x39 <= (unsigned int)sub->actMode) {
        float c0, c4, c8;

        GetChainPendulum(sub->chain, &c0, &c4, &c8);
        if (0.0f < c0)
            ((Act *)sub )->wish1.ll |= (1ULL << 52);
        else
            ((Act *)sub )->wish1.ll |= (1ULL << 53);
        }
    }
    if (self == boyGObj && girlGObj != 0 &&
        GOBJ_ACT(girlGObj)->actMode == 107) {
        GObj *h = GOBJ_ACT(girlGObj)->carrier;

        if (GOBJ_ACT(h)->actMode == 100 && GetMotionFrameFlag1(h)) {
            float p60[4];

            if (_ACTGame_SearchGObj(self, (girlGObj), 200.0f, 400.0f, 0x78, p60)) {
                GObj *n = ACTGame_GetNearestGObj(test_CURRENTROOT(h), 0x21);

                if (_DistxzSqGV(pos, test_CURRENTROOT(n)) < 22500.0f) {
                    sub->wish0.ll |= (1ULL << 53);
                    GOBJ_ACT(self)->enemy ->rescueObj = n;
                }
            }
        }
    }
    if (CheckFloorAttribute(self, 0x800) || CheckFloorAttribute(self, 0x900))
        ((Act *)sub )->wish1.ll |= 0x100;
    if (CheckFloorAttribute(self, 0x800000)) {
        float p60[4];

        sceVu0Normalize(p60,(char *)&GOBJ_SUB(self)->root.plane);
        GOBJ_ACT(self)->enemy->slipDirX = p60[0];
        GOBJ_ACT(self)->enemy->slipDirY = p60[1];
        GOBJ_ACT(self)->enemy->slipDirZ = p60[2];
        if (0.0f < sceVu0InnerProduct(test_CURRENTORIENT(self), p60)) {
            sub->wish1.ll |= 0x200;
            GOBJ_ACT(self)->enemy ->slipFront = 0;
        } else {
            sub->wish1.ll |= 0x400;
            GOBJ_ACT(self)->enemy ->slipFront = 1;
        }
    }
    if (CheckFloorAttribute(self, 0x40)) {
        sub->wish1.ll |= 0x10;
        debug_StdPrintfDummy("water\n");
    }
    if (CheckFloorAttribute(self, 0x50)) {
        sub->wish1.ll |= 0x20;
        if (GOBJ_SUB(self)->ctrl.waterDepth > (self == boyGObj ? 110.0f : 135.0f)) {
            ((Act *)sub)->wish1.ll |= 0x40;
            debug_StdPrintfDummy("enter water\n");
        }
        if (GOBJ_SUB(self)->ctrl.waterDepth < (self == boyGObj ? 105.0f : 130.0f)) {
            ((Act *)sub)->wish1.ll |= 0x80;
            debug_StdPrintfDummy("exit water\n");
        }
    }
    if (self == boyGObj) {
        float p70[4];
        GObj *t30 = 0;
        GObj *t19 = 0;
        GObj *t23 = 0;
        GObj *c;
        ICO_WORD_PTR(GObj *) x;
        int n;
        float rad;
        MotionDef *row = &motionKind[GOBJ_SUB(self)->ctrl.motion];

        rad = ((row->modeBits.word >> 19) & 7) ? 100.0f : 90.0f;
        c = CheckTorchChainReaction(self, 200.0f);
        if (c != 0) {
            GetRootPosition(p70, c);
            if (_DistxzSqGV(prj, p70) < rad * rad && p70[1] < prj[1] &&
                _FrontGV(p70, prj, test_CURRENTORIENT(self), 45)) {
                if (((p70[1] - prj[1]) < 0.0f ? -(p70[1] - prj[1]) : (p70[1] - prj[1])) <
                        200.0f &&
                    p70[1] < prj[1]) {
                    _OrientXZGV(env->torchOrient, p70, prj);
                    t23 = c;
                    t30 = t23;
                }
            }
        }
        c = CheckTorchChainReactionReverse(self, 200.0f);
        if (c != 0) {
            int skip = (GOBJ_SUB(c)->parent.obj != 0 && GOBJ_SUB(c)->parent.obj->kind == 0x13);

            GetRootPosition(p70, c);
            if (!skip && _DistxzSqGV(prj, p70) < 12100.0f && p70[1] < prj[1] &&
                _FrontGV(p70, prj, test_CURRENTORIENT(self), 45)) {
                if (((p70[1] - prj[1]) < 0.0f ? -(p70[1] - prj[1]) : (p70[1] - prj[1])) <
                        200.0f &&
                    p70[1] < prj[1]) {
                    _OrientXZGV(env->torchRevOrient, p70, prj);
                    t19 = c;
                    env->torchRevObj = t19;
                }
            }
        }
        if (!ACTGame_NoWeapon(self)) {
            x = ACTGame_isWeaponEnableCatchfire(sub->weapon);
            if (x != 0) {
                if (!IsTorchLightOn((GObj *)x)) {
                    if (t30 != 0)
                        ((Act *)sub )->wish1.ll |= 0x4000000;
                } else {
                    if (t19 != 0)
                        ((Act *)sub )->wish1.ll |= 0x10000000;
                }
            }
        }
        if (sub->heldItem.p != 0) {
            GObj *b = GetBombTorchGObj(sub->heldItem.p);

            if (t23 != 0 && b != 0 && !IsTorchLightOn(b)) {
                env->bombObj = b;
                sub->wish1.ll |= 0x8000000;
            }
        }
        n = 0;
        if (GOBJ_SUB(self)->ctrl.upperWall) {
            if (GOBJ_SUB(self)->ctrl.upperWallDist < 50.0f)
                n = 1;
        }
        if (!n)
            sub->wish1.ll |= 8;
    }
    if (((unsigned int)flags[1].w >> 30) & 1) {
        ICO_RAW(int,*(char **)(ICO_RAW(char *, self, 0x164, ((struct GObj *)self)->act) + 0x670) , 0x2C4,GOBJ_ACT(self)->enemy ->holdObj) = (ICO_WORD_PTR(GObj *))obj;
        GetBoxHoldPoint(ICO_RAWP(float *, GOBJ_ACT(self)->enemy, 0x2D0, GOBJ_ACT(self)->enemy->holdPoint), obj, self);
    }
}

/* PC port: port/platform/diag_host.h (a line the first time each case of the
   June 2001 demo's wall-reach field is taken in a run: the field read at the
   host's bits 24-25, review finding 12) */
void ico_host_env_wall_reach(int field_case, int motion);

static void ACTGetEnvironment_jun26(void *self, void *dir, float *orient, EnvFlag *flags, ActEnv *env)
{
    float prj[4];
    float pos[4];

    Act *sub = GOBJ_ACT(self);
    GObj *obj = GOBJ_SUB(self)->root.wall.o.obj;
    GObj *parent = GOBJ_SUB(self)->parent.obj;
    float dist = ICO_RAW(float, sub->motReq, 0x138, ((struct MotCtrl *)sub->motReq)->wallDist);
    float hgt =
        -ICO_RAW(float, sub->motReq, 0x130, ((struct MotCtrl *)sub->motReq)->wallFloorHeight);
    float wallh = -GOBJ_SUB(self)->ctrl.wallTopHeight;
    float hh = ICO_RAW(float, sub->motReq, 0x114, ((struct MotCtrl *)sub->motReq)->cliffDist);
    float f26 = ICO_RAW(float, sub->motReq, 0x110, ((struct MotCtrl *)sub->motReq)->cliffHeight);
    int v1D8 = 1;
    int v1DC = 1;
    int v1E0;
    int v1E4 = 0;
    int v1E8 = 0;
    int wallHit = GOBJ_SUB(self)->ctrl.wallHit;
    int fieldWallHit = GOBJ_SUB(self)->ctrl.fieldWallHit;
    GObj *v1EC = 0;
    float k;
    float kk;
    float kd;
    int g;

    GObj *o;

    memset(prj, 0, 16);
    if ((char *)GOBJ_SUB(self)->root.wall.elem == 0) {
        fieldWallHit = 0;
        wallHit = 0;
    }
    if (fieldWallHit == 0 && wallHit == 0)
        dist = 3.40282347e+38f /* FLT_MAX */;
    if (GOBJ_SUB(self)->ctrl.cliffEdge == 0)
        hh = 3.40282347e+38f /* FLT_MAX */;
    if ((int)(sub->flags18.ll >> 46) & 1)
        v1D8 = 0;
    if (GOBJ_SUB(self)->ctrl.groundHeight > _ACTGame_GetParamF(1)) {
        v1D8 = 0;
        v1DC = 0;
    }
    GetRootProjectionPosOfGObj(prj, self);
    GetRootPosition(pos, self);
    env->motOriReq = *(MotOriReq *)&GOBJ_SUB(self)->root.wall;
    sub->flags18.ll &= ~(1ULL << 38);
    sub->flags18.ll &= ~(1ULL << 39);
    sub->flags18.ll &= ~(1ULL << 59);
    if ((int)sub->flags20.ll & 1) {
        k = 100.0f;
        v1E0 = 0;
    } else {
        k = 300.0f;
        v1E0 = 1;
    }
    if (self == girlGObj)
        v1E0 = 0;
    {
        float p40[4], p50[4], p60[4], p70[4], p80[4];

        for (o = isysGObjSearchFromObjKindID_begin(42); o != 0;
             o = isysGObjSearchFromObjKindID_next(o)) {
            if (o->active) {
                GetCageChainPoint(p40, p50, o);
                if (_DistxzSqGV(test_CURRENTROOT(self), p40) < 4900.0f && p50[1] > pos[1]) {
                    v1EC = o;
                    env->cageObj.obj = o;
                    break;
                }
            }
        }
        if (v1EC != 0) {
            GetRootPositionHandExtra(self, p60);
            GetCageChainPoint(p70, p80, v1EC);
            if (p70[1] + 50.0f < p60[1])
                flags[0].w |= 0x800000;
            if (((p60[1] - p70[1]) < 0.0f ? -(p60[1] - p70[1]) : (p60[1] - p70[1])) < 100.0f)
                flags[0].w |= 0x1000000;
            debug_NMarker(p80, 0, 0xFF, 0, 100.0f);
            debug_NMarker(p70, 0, 0, 0xFF, 100.0f);
        }
    }
    if (wallHit != 0) {
        if (CheckPureWallAttribute(self, 0x300))
            hgt = wallh = 3.40282347e+38f /* FLT_MAX */;
    }
    if (GOBJ_SUB(self)->ctrl.cliffEdge) {
        if (CheckPureCliffAttribute(self, 0x300))
            hh = 3.40282347e+38f /* FLT_MAX */;
    }
    if ((fieldWallHit != 0 || wallHit != 0) && (char *)GOBJ_SUB(self)->root.wall.elem != 0) {
        GetOrientOfWall(env->wallOrient, GOBJ_SUB(self)->root.wall.elem, &GOBJ_SUB(self)->root.wall.o);
        env->wallOrient[3] = 1.0f;
        if (wallHit != 0) {
            float p60[4];
            int c1 = 1;
            int c2 = 1;
            int r;

            if (ACTGame_FLAG_TETSUNAGI()) {
                if (self == boyGObj)
                    c2 = 0;
                if (self == girlGObj)
                    c1 = 0;
            }
            GetSkeltonOrient(p60, self, 44);
            r = rotyFromBack(p60, env->wallOrient);
            if (c2 && 30 < r)
                flags[0].w |= 0x10;
            if (c1 && r < -30)
                flags[0].w |= 8;
        }
        if (fieldWallHit != 0) {
            if (dist < k) {
                int ry = absRotyFromBack(dir, env->wallOrient);

                sub->flags18.ll |= (1ULL << 49);
                if (dist < 60.0f && ry < 30)
                    sub->flags18.ll |= (1ULL << 48);
            }
        }
    }
    if (wallHit == 0 && GOBJ_SUB(self)->ctrl.sideWall) {
        if (GOBJ_SUB(self)->ctrl.sideWallDist < 100.0f) {
            if (absRotyFromBack(dir, GOBJ_SUB(self)->ctrl.sideWallNormal) < 40) {
                sub->flags18.ll |= (1ULL << 38);
                sub->flags18.ll |= (1ULL << 39);
            }
        }
    }
    if (dist != 3.40282347e+38f /* FLT_MAX */ && wallHit != 0 && v1D8) {
        void *ori2 = test_CURRENTORIENT(self);
        int wallDeg;

        wallDeg = absRotyFromBack(ori2, env->wallOrient);
        env->wallWord = ((FcWallEnt *)env->motOriReq.a.wall.elem)->attr;
        env->wallObj = obj;
        flags[0].w |= 1;
        if (hgt < wallh && hgt != -3.40282347e+38f /* -FLT_MAX */)
            hgt = wallh;
        if (dist < k && 40.0f <= PosOrFar(hgt))
            sub->flags18.ll |= (1ULL << 49);
        if (dist < 300.0f && PosOrFar(hgt) <= 250.0f)
            flags[0].w |= 2;
        if (CheckWallAttributeNotYorda(self,0xB000, 1) || CheckWallAttributeNotYorda(self,0xE000, 1) ||
            CheckWallAttributeNotYorda(self,0xC000, 0) || CheckWallAttributeNotYorda(self,0xD000, 1) ||
            CheckWallAttributeNotYorda(self, 0x1000, 1) || CheckWallAttributeNotYorda(self,0x3000, 0))
            hgt = wallh;
        if (self == girlGObj && CheckPureWallAttribute(self, 0x7000)) {
            wallh = 3.40282347e+38f /* FLT_MAX */;
            hgt = wallh;
            if (ACTGame_FLAG_TETSUNAGI() &&
                test_CURRENTROOT((girlGObj))[1] >
                    test_CURRENTROOT(boyGObj)[1] + 50.0f) {
                float p60[4], p70[4], p80[4];
                float p90[4][4];

                sceVu0ScaleVector(p60, env->wallOrient, -1.0f);
                GetMatrixDirectionToZ(p90[0], p60);
                sceVu0SubVector(p70, test_CURRENTROOT(boyGObj),
                                test_CURRENTROOT((girlGObj)));
                p70[3] = 0.0f;
                sceVu0ApplyMatrix(p80, p90, p70);
                if (dist < p80[2])
                    sub->flags20.ll |= (1ULL << 3);
            }
        }
        /* the August 2001 preview also stores the wall's height and attribute in two Act
           words no code reads (envWallHeight, envWallAttr): not carried */
        if (dist < 40.0f) {
            sub->flags18.ll |= (1ULL << 38);
            if (136 <= _AbsRotyGV(test_CURRENTORIENT(self), env))
                sub->flags18.ll |= (1ULL << 39);
        }
        {
            float p60[4];
            int t7 = 90.0f < hgt && hgt < 110.0f;
            int t3;
            char t16;
            char t17;
            MotionDef *row;

            row = &motionKind[GOBJ_SUB(self)->ctrl.motion];
            g = 1;
            if ((row->modeBits.word >> 19) & 7) {
                kk = 60.0f;
            } else if ((row->flags.word >> 28) & 1) {
                kk = 50.0f;
            } else {
                kk = 40.0f;
            }
            if (dist < 120.0f && t7) {
                sceVu0ScaleVector(p60, env->wallOrient, dist);
                sceVu0AddVector((float *)GOBJ_WORK(self)->effRec[1].pos,
                                pos, p60);
                sceVu0ScaleVector((float *)GOBJ_WORK(self)->effRec[1].dir,
                                  env->wallOrient, -1.0f);
                GOBJ_WORK(self)->effRec[1].power = 40.0f;
                GOBJ_WORK(self)->effRec[1].frames = 20;
                GOBJ_WORK(self)->effRec[1].kind = 1;
                flags[0].w |= 0x20000000;
            }
            if (self == girlGObj && _ACTCharStatus_Check(self, 24)) {
                sceVu0SubVector(p60, test_CURRENTROOT((girlGObj)),
                                test_CURRENTROOT(boyGObj));
                p60[1] = 0.0f;
                if (sceVu0InnerProduct(p60, test_CURRENTORIENT(boyGObj)) < 100.0f) {
                    int t = 0;

                    if (obj->kind == 17)
                        t = (GOBJ_SUB(boyGObj)->parent.obj != 0 &&
                             obj != GOBJ_SUB(boyGObj)->parent.obj);
                    else
                        t = 0;
                    if (!t)
                        g = 0;
                }
            }
            t3 = 10.0f < hgt && hgt < 75.0f;
            t17 = 75.0f < hgt && hgt < 150.0f;
            t16 = 150.0f < hgt && hgt < 250.0f;
            if (dist < kk && g) {
                if (t3) {
                    if (CheckPureWallAttribute(self, 0xA00))
                        flags[1].w |= 0x200;
                    else
                        flags[1].w |= 0x100;
                }
                if (t17)
                    flags[1].w |= 0x200;
                if (t16)
                    flags[1].w |= 0x400;
                if (sub->wish1.ll & 0xF00) {
                    if (((int)(sub->wish1.ll >> 10) & 1) &&
                        ((struct GObj *)self)->kind == 4)
                        wallContactPosEnemy(self, env->wallOrient, dist, sub->env.wallPos);
                    else
                        wallContactPos(self, env->wallOrient, dist, sub->env.wallPos);
                }
                if (80.0f < hgt && hgt < 180.0f) {
                    if (obj->kind == 17)
                        flags[1].w |= 0x2000;
                    else
                        flags[1].w |= 0x1000;
                }
                if (CheckPureWallAttribute(self, 0x2000) && 80.0f < wallh && wallh < 180.0f)
                    flags[0].w |= 0x80000000;
            }
            if (dist < 50.0f) {
                if (obj->kind == 16) {
                    GetSofaPosition(self, obj);
                    debug_NMarker(sub->env.sofaPos, 0, 0xFF, 0, 100.0f);
                    if (_DistxzSqGV(prj, sub->env.sofaPos) < 900.0f) {
                        flags[0].w |= 0x40000000;
                        env->sofaObj.i = (ICO_WORD)obj;
                    }
                }
        if (obj->kind == 17 && IsThisBoxTruck(obj) != 7 && !CheckWallAttribute(self, 0xB00)) {
            float p70[4];

            flags[1].w |= 0x8000000;
            env->boxObj = obj;
            if (CanHoldBox(obj) && GetBoxHoldPoint(p70, obj, self)) {
                flags[1].w |= 0x4000000;
                env->holdBoxObj = obj;
            }
        }
        if (obj->kind == 18 && CheckWallAttribute(self, 0x700)) {
            flags[1].w |= 0x10000000;
            env->barObj = obj;
        }
        if (obj->kind == 23 && CheckPureWallAttribute(self, 0x500)) {
            flags[1].w |= 0x20000000;
            env->pullParent = parent;
            env->pullObj = obj;
            pullPosition(env->pullPos, self, obj, 5.0f);
        }
        if (obj->kind == 22 && CheckWallAttribute(self, 0x500) &&
            CanFloorLeverPull(obj)) {
            flags[1].w |= 0x40000000;
            env->pullObj = obj;
            pullPosition(env->pullPos, self, obj, 5.0f);
        }
        if (obj->kind == 24 && CheckWallAttribute(self, 0x600) &&
            CanWallLeverPull(obj)) {
            flags[1].w |= 0x80000000;
            env->pullObj = obj;
            pullPosition(env->pullPos, self, obj, 30.0f);
        }
        if (obj->kind == 25 && CheckWallAttribute(self, 0x600) &&
            CanWallLeverPull(obj)) {
            flags[2].w |= 1;
            env->pullObj = obj;
            pullPosition(env->pullPos, self, obj, 30.0f);
        }
    }
    if (dist < 40.0f) {
        if (CheckWallAttribute(self, 0x400) || CheckPureWallAttribute(self, 0x400)) {
            flags[2].w |= 0x1000;
            env->edgeOrient[0] = env->wallOrient[0];
            env->edgeOrient[1] = env->wallOrient[1];
            env->edgeOrient[2] = env->wallOrient[2];
            collisCenterOwn(env->edgePos, self, 0);
            {
                float p70[4];

                sceVu0ScaleVector(p70, env->wallOrient, 30.0f);
                sceVu0AddVector(env->edgePos, env->edgePos, p70);
            }
            env->edgePos[3] = 1.0f;
        }
        if (CheckWallAttribute(self, 0xC000)) {
            flags[2].w |= 0x80;
        }
    }
    /* PC port: the host's motion records hold the demo's bits 19-20 at 24-25 (config/motion_bits.jun26.txt,
       MotionDef modeBits pal=24 width=2 jun26=modeBits:19), where the other discs' twins read them;
       the decomp's `<< 11 >> 30` is the raw disc layout, and on the host bits 19-20 are the item mode */
    switch (((int)(&motionKind[GOBJ_SUB(self)->ctrl.motion])->modeBits.word << 6) >> 30) {
    default:
        kd = 60.0f;
        ico_host_env_wall_reach(0, GOBJ_SUB(self)->ctrl.motion); /* PC port: once per case */
        break;
    case -1:
        ico_host_env_wall_reach(-1, GOBJ_SUB(self)->ctrl.motion); /* PC port: once per case */
        if (CheckWallAttributeNotYorda(self, 0x1000, 1)) {
            kd = 30.0f;
        } else {
            kd = GetCorrectDistance(wallDeg, motionKind[GOBJ_SUB(self)->ctrl.motion].clipRadius + 2.0f);
        }
        kd = (kd < 0.0f) ? 0.0f : ((30.0f < kd) ? 30.0f : kd);
        break;
    case 1:
        kd = 150.0f;
        ico_host_env_wall_reach(1, GOBJ_SUB(self)->ctrl.motion); /* PC port: once per case */
        break;
    }
    if (dist < kd) {
        int c130 = (130.0f <= hgt && hgt < 170.0f);
        char c60a = (60.0f < hgt && hgt < 100.0f);
        int c60b = (60.0f < hgt && hgt < 150.0f);
        int c60c = (60.0f < hgt && hgt < 230.0f);

        if (CheckWallAttribute(self, 0xB000))
            flags[2].bit.b5 = c60b;
        else if (CheckWallAttribute(self, 0xE000))
            flags[2].bit.b6 = c60b;
        else if (CheckWallAttribute(self, 0xD000))
            flags[2].bit.b9 = c60b;
        else if (CheckWallAttribute(self, 0x1000))
            flags[2].bit.b10 = c60b;
        else if (CheckWallAttribute(self, 0x3000))
            flags[2].bit.b11 = c60b;
        else if (GOBJ_SUB(self)->root.cliffFloor) {
            flags[2].bit.b4 = c60a;
            flags[2].bit.b3 = c130;
            if (obj->kind == 42)
                flags[2].bit.b3 = c60c;
        }
    }
    if (dist < 50.0f && absRotyFromBack(orient, env->wallOrient) < 40 &&
        (self == boyGObj || (130.0f < hgt && obj->kind != 16)))
        ((Act *)sub )->wish1.ll |= (1ULL << 52);
    if (((int)(((Act *)sub )->wish1.ll >> 52) & 1) && 65.0f < PosOrFar(hgt) &&
        (float)wallDeg < 30.0f)
        ((Act *)sub )->wish0.ll |= (1ULL << 41);
    if (dist < 60.0f) {
        int e = ((float)wallDeg < 30.0f) ? 1 : 0;

        if (obj->kind == 52) {
            if (!QueenBarrierInqBreakable())
                ((Act *)sub )->wish0.ll |= (1ULL << 58);
        } else
            ((Act *)sub)->wish0.ll |= (1ULL << 57);
        if (230.0f < PosOrFar(hgt) && !CheckWallAttribute(self, 0x400)) {
            if (e)
                ((Act *)sub)->wish0.ll |= (1ULL << 59);
        }
    }
    if (((struct GObj *)self)->kind == 4 && GOBJ_ACT(self)->enemy->liftKind == 3 &&
        dist < 180.0f && GOBJ_SUB(self)->root.cliffFloor) {
        if (40.0f <= hgt && hgt < 300.0f)
            flags[1].w |= 0x20000;
        else if (300.0f <= hgt && hgt < 500.0f)
            flags[1].w |= 0x40000;
        else if (500.0f <= hgt && hgt < 700.0f)
            flags[1].w |= 0x80000;
    }
        }
    }
    if (hh != 3.40282347e+38f /* FLT_MAX */ && GOBJ_SUB(self)->ctrl.cliffEdge && v1DC) {
        int r;

        GetOrientOfCliffOfGObj(env->cliffOrient, self);
        env->cliffOrient[3] = 1.0f;
        r = absRotyFromScaled(test_CURRENTORIENT(self), env->cliffOrient, 1.0f);
        if (sub->actMode == 41)
            flags[1].w |= 1;
        if (hh < k && 40.0f <= f26)
            sub->flags18.ll |= (1ULL << 50);
        if (hh < 300.0f && 100.0f <= f26) {
            flags[0].w |= 4;
            env->cliffHeight = hh;
        }
        switch ((unsigned int)sub->actMode) {
        case 2:
            if (hh < 20.0f && 180.0f < f26) {
                flags[2].bit.b19 = v1E0;
                {
                    float p60[4], p70[4];

                    p60[0] = ((float *)orient)[0];
                    p60[1] = ((float *)orient)[1];
                    p60[2] = ((float *)orient)[2];
                    sceVu0ScaleVector(p60, p60, hh);
                    GetRootPosition(p70, self);
                    sceVu0AddVector(env->cliffEdgePos, p70, p60);
                    if (5.0f < hh && CheckFloorAttribute(self, 0xF000) && 20.0f < (float)r) {
                        float d = (15.0f - hh) * 5.0f / 15.0f;
                        float s;
                        float p80[4], p90[4];

                        s = (d < 0.0f) ? 0.0f : ((5.0f < d) ? 5.0f : d);
                        sceVu0ScaleVector(p90, env->cliffOrient, -s);
                        sceVu0AddVector(p80, test_CURRENTROOT(self), p90);
                        env->cliffBackPos[0] = p80[0];
                        env->cliffBackPos[1] = p80[1];
                        env->cliffBackPos[2] = p80[2];
                        flags[2].w |= 0x40000000;
                        flags[2].w &= ~0x80000;
                    }
                }
            }
            break;
        case 1:
        case 42:
        case 15:
            if (hh < 40.0f && 1000.0f < f26)
                flags[2].w |= 0x40000;
            break;
        case 3:
            if (hh < 40.0f && 1000.0f < f26) {
                flags[2].bit.b19 = v1E0;
                flags[2].w |= 0x40000;
                {
                    float p60[4], p70[4];

                    p60[0] = ((float *)orient)[0];
                    p60[1] = ((float *)orient)[1];
                    p60[2] = ((float *)orient)[2];
                    sceVu0ScaleVector(p60, p60, hh + 10.0f);
                    GetRootPosition(p70, self);
                    sceVu0AddVector(env->cliffEdgePos, p70, p60);
                    if (5.0f < hh && CheckFloorAttribute(self, 0xF000) && 20.0f < (float)r) {
                        float d = (25.0f - hh) * 5.0f / 25.0f;
                        float s;
                        float p80[4], p90[4];

                        s = (d < 0.0f) ? 0.0f : ((5.0f < d) ? 5.0f : d);
                        sceVu0ScaleVector(p90, env->cliffOrient, -s);
                        sceVu0AddVector(p80, test_CURRENTROOT(self), p90);
                        env->cliffBackPos[0] = p80[0];
                        env->cliffBackPos[1] = p80[1];
                        env->cliffBackPos[2] = p80[2];
                        flags[2].w |= 0x40000000;
                        flags[2].w &= ~0x80000;
                        flags[2].w &= ~0x40000;
                    }
                }
            }
            break;
        }
        if (ACTGame_FLAG_TETSUNAGI() && hh < 40.0f && 1000.0f < f26) {
            env->cliffContact = *(MotOriReq *)&GOBJ_SUB(self)->root.wall;
            flags[0].w |= 0x400000;
        }
        if (hh < 40.0f) {
            if (CheckPureCliffAttribute(self, 0x400) && 60.0f < f26) {
                env->edgeOrient[0] = env->cliffOrient[0];
                env->edgeOrient[1] = env->cliffOrient[1];
                env->edgeOrient[2] = env->cliffOrient[2];
                flags[2].w |= 0x2000;
                collisCenterOwn(env->edgePos, self, 1);
                env->edgePos[3] = 1.0f;
            }
            if (CheckPureCliffAttribute(self, 0xC000))
                flags[2].w |= 0x100;
        }
        if (hh < 25.0f && v1E0) {
            if (f26 < 55.0f)
                sub->wish1.ll |= (1ULL << 14);
            else if (f26 < 105.0f)
                sub->wish1.ll |= (1ULL << 15);
            else if (f26 < 205.0f)
                sub->wish1.ll |= (1ULL << 16);
        }

        {
        float p60[4], p70[4], p80[4], p90[4];
        int sel;
        int v200;
        int v204;
        float lim;
        float hdif;

        if (girlGObj != 0 && self == boyGObj && hh < 200.0f &&
            !ACTGame_FLAG_TETSUNAGI() && !CheckPureCliffAttribute(self, 0x7000) &&
            !CheckPureCliffAttribute(self, 0x400)) {
            float pA0[4], pB0[4];
            float pC0[4][4];
            float p100[4], p110[4], p120[4], p130[4], p140[4], p150[4], p160[4], p170[4];

            v200 = 1;
            hdif = -GetHeightOfFieldPlaneDifference(boyGObj, girlGObj);
            if (!(hh < 60.0f))
                v200 = 0;
            v204 = 1;
            sel = 0;
            lim = 3.40282347e+38f /* FLT_MAX */;
            GetRootPosition(p60, boyGObj);
            GetRootPosition(p70, girlGObj);
            if (f26 < 55.0f) {
            } else if (f26 < 155.0f) {
                lim = 80.0f;
                sel = 100;
            } else if (f26 < 255.0f) {
                lim = 160.0f;
                sel = 200;
            } else if (f26 < 355.0f) {
                sel = 300;
                lim = 160.0f;
            }
            if (stage_no == 7) {
                GetRootProjectionPosOfGObj(p80, girlGObj);
                if (sel == 200) {
                    if (!(180.0f < p80[1] - prj[1]))
                        v204 = 0;
                    if (prj[0] * p80[0] < 0.0f)
                        v204 = 0;
                }
            }
            /* the low-step flag is declared once the root positions are
               taken: the demo's spill slots run v200, v204, &p60, v208 (aug6
               keeps the same order), so v208's register is numbered after
               the &p60 argument's; the block's spelling is not pinned */
            {
            int v208 = (sel < 200);

            if (!v208) {
                pA0[0] = prj[0];
                pA0[1] = prj[1];
                pA0[2] = prj[2];
                sceVu0ScaleVector(p90, env->cliffOrient, hh + 50.0f);
                sceVu0AddVector(pB0, pA0, p90);
                pB0[1] = pB0[1] + f26;
                GetMatrixDirectionToZ(pC0[0], env->cliffOrient);
                for (o = isysGObjSearchFromObjKindID_begin(0x11); o != 0;
                     o = isysGObjSearchFromObjKindID_next(o)) {
                    if (o->active && IsThisBoxTruck(o) != 7) {
                        p100[0] = test_CURRENTROOT(o)[0];
                        p100[1] = test_CURRENTROOT(o)[1];
                        p100[2] = test_CURRENTROOT(o)[2];
                        if (_DistxzSqGV(pB0, p100) < 10000.0f &&
                            !(100.0f < ((pB0[1] - p100[1]) < 0.0f ? -(pB0[1] - p100[1])
                                                                  : (pB0[1] - p100[1])))) {
                            sceVu0SubVector(p110, pos, p100);
                            p110[3] = 0.0f;
                            sceVu0ApplyMatrix(p120, pC0, p110);
                            if (p120[0] < -30.0f || 40.0f < p120[0]) {
                                v204 = 0;
                                break;
                            }
                        }
                    }
                }
            }
            if (sel != 0 && lim < hdif && _DistxzSqGV(p60, p70) < 2250000.0f && v204) {
                GetRootPosition(p140, self);
                sceVu0ScaleVector(p130, env->cliffOrient, hh);
                sceVu0AddVector(env->cliffStepPos, p140, p130);
                GetRootPosition(p160, self);
                sceVu0ScaleVector(p150, env->cliffOrient, hh - 30.0f);
                sceVu0AddVector((float *)GOBJ_WORK(self)->effRec[0].pos, p160, p150);
                ((float *)GOBJ_WORK(self)->effRec[0].dir)[0] = env->cliffOrient[0];
                ((float *)GOBJ_WORK(self)->effRec[0].dir)[1] = env->cliffOrient[1];
                ((float *)GOBJ_WORK(self)->effRec[0].dir)[2] = env->cliffOrient[2];
                GOBJ_WORK(self)->effRec[0].power = 30.0f;
                GOBJ_WORK(self)->effRec[0].frames = 20;
                GOBJ_WORK(self)->effRec[0].kind = 0;
                sub->wish0.ll |= (1ULL << 60);
                if (v200) {
                    if (stage_no == 97) {
                        GObj *box = isysGObjSearchFromObjKindID_begin(17);

                        if (box != 0 &&
                            _DistxzSqGV(test_CURRENTROOT(box), test_CURRENTROOT(self)) < 22500.0f &&
                            !v208 && sel <= 300 &&
                            test_CURRENTROOT(box)[1] > test_CURRENTROOT(self)[1] &&
                            100.0f < ((test_CURRENTROOT(box)[1] - test_CURRENTROOT(self)[1]) < 0.0f
                                          ? -(test_CURRENTROOT(box)[1] - test_CURRENTROOT(self)[1])
                                          : (test_CURRENTROOT(box)[1] - test_CURRENTROOT(self)[1]))) {
                            sceVu0ScaleVector(p170, env->cliffOrient, -50.0f);
                            sel = 200;
                            sceVu0AddVector(env->cliffStepPos, test_CURRENTROOT(box), p170);
                        }
                        env->cliffSel = sel;
                    } else
                        env->cliffSel = sel; /* stored on both paths: the words keep
                                                one store (jump2 cross-jumps them),
                                                the allocator counts both and sorts
                                                env ahead of the front search's
                                                &p90; spelling not pinned */
                    switch (sel) {
                    case 100:
                        sub->wish1.ll |= (1ULL << 56);
                        break;
                    case 200:
                        sub->wish1.ll |= (1ULL << 57);
                        break;
                    case 300:
                        sub->wish1.ll |= (1ULL << 58);
                        break;
                    default:
                        debug_assert("src/act-env.c", 1972);
                        __assert("src/act-env.c", 1972, "0");
                        break;
                    }
                }
            }
            }
        }
        if (girlGObj != 0 && self == boyGObj && hh < 80.0f && 350.0f < f26 &&
            !ACTGame_FLAG_TETSUNAGI() &&
            !(_DistSqGV(test_CURRENTROOT(boyGObj), test_CURRENTROOT((girlGObj))) <
              10000.0f) &&
            (GOBJ_ACT(girlGObj)->actMode == 4 ||
             !(_DistxzSqGV(test_CURRENTROOT(boyGObj), test_CURRENTROOT((girlGObj))) <
               (hh + 100.0f) * (hh + 100.0f))) &&
            !(_DistxzSqGV(test_CURRENTROOT(boyGObj), test_CURRENTROOT((girlGObj))) < 40000.0f &&
              300.0f < GetHeightOfFieldPlaneDifference(girlGObj, boyGObj))) {
            _OrientXZGV(p80, test_CURRENTROOT((girlGObj)), test_CURRENTROOT(boyGObj));
            if (_AbsRotyGV(p80, env->cliffOrient) < 80) {
                if (GetDitchPosition(p90, pos, env->cliffOrient, hh, 150.0f, 0.0f) ||
                    GetDitchPosition(p90, pos, env->cliffOrient, hh, 215.0f, 0.0f) ||
                    GetDitchPosition(p90, pos, env->cliffOrient, hh, 315.0f, 0.0f)) {
                    env->ditchPos[0] = p90[0];
                    env->ditchPos[1] = p90[1];
                    env->ditchPos[2] = p90[2];
                    sub->wish1.ll |= (1ULL << 61);
                }
            }
        }
        if (hh < 30.0f) {
            GObj *found = 0;
            float p150[4], p160[4], p180[4], p190[4], p1A0[4];

            p90[0] = env->cliffOrient[0];
            p90[1] = env->cliffOrient[1];
            p90[2] = env->cliffOrient[2];
            _ApplyRyGV(p90, 1.5707964f);
            for (o = isysGObjSearchFromObjKindID_begin(0x15); o != 0;
                 o = isysGObjSearchFromObjKindID_next(o)) {
                float d;

                GetRootPosition(p160, o);
                sceVu0SubVector(p150, p160, prj);
                d = sceVu0InnerProduct(p150, p90);
                if (_DistSqGV(prj, p160) < 4900.0f && (d < 0.0f ? -d : d) < 30.0f) {
                    found = o;
                    break;
                }
            }
            if (v1EC != 0) {
                sceVu0SubVector(p180, test_CURRENTROOT(v1EC), pos);
                p180[1] = 0.0f;
                if (0.0f < sceVu0InnerProduct(p180, env->cliffOrient))
                    found = v1EC;
            }
            if (found != 0) {
                sub->wish1.ll |= (1ULL << 49);
                env->frontObj = found;
                p1A0[0] = test_CURRENTROOT(found)[0];
                p1A0[1] = test_CURRENTROOT(found)[1];
                p1A0[2] = test_CURRENTROOT(found)[2];
                sceVu0ScaleVector(p190, env->cliffOrient, -20.0f);
                sceVu0AddVector((float *)&GOBJ_ACT(self)->enemy->ropeCliffX, p1A0, p190);
                GOBJ_ACT(self)->enemy->ropeCliffY = pos[1];
            }
        }
        }
    }
    CheckFloorAttribute(self, 0x200);
    if (self == girlGObj && sub->actMode == 68) {
        float hd = -GetHeightOfFieldPlaneDifference(boyGObj, self);

        if (((int)(((Act *)sub )->wish1.ll >> 8) & 1) && 5.0f < hd) {
            ((Act *)sub )->wish1.ll |= (1ULL << 55);
            ((Act *)sub )->wish1.ll |= (1ULL << 59);
        }
        if (((int)(((Act *)sub )->wish1.ll >> 9) & 1) && 60.0f < hd) {
            if (GOBJ_ACT(boyGObj)->actMode == 55)
                ((Act *)sub )->wish1.ll |= (1ULL << 60);
        }
        if (((int)(((Act *)sub )->wish1.ll >> 10) & 1) && 195.0f < hd)
            envDebugPrint();
    }
    /* the loop cursor starts at the actor */
    o = self;
    if (girlGObj != 0) {
        sub->wish0.ll |= (1ULL << 45);
    }
    if (sub->heldItem.p != 0)
        sub->wish1.ll |= (1ULL << 34);
    if (self == boyGObj && sub->actMode != 14) {
        GObj *w;

        if (sub->weapon != 0)
            w = CheckSwapableWeapon(sub->weapon, 150.0f);
        else
            w = CheckSwapableWeapon(self, 150.0f);
        if (w != 0) {
            float p60[4], p70[4];

            env->swapWeapon = w;
            sub->wish0.ll |= (1ULL << 52);
            p60[0] = test_CURRENTROOT(w)[0];
            p60[1] = test_CURRENTROOT(w)[1];
            p60[2] = test_CURRENTROOT(w)[2];
            _OrientXZGV(p70, p60, pos);
            if ((_AbsRotyGV(p70, orient) < 45 && _DistxzSqGV(p60, pos) < 6400.0f) ||
                (45 <= _AbsRotyGV(p70, orient) && _DistxzSqGV(p60, pos) < 900.0f)) {
                sub->wish0.ll |= (1ULL << 51);
                env->swapWeapon = w;
            }
        }
    }
    if ((unsigned int)sub->actMode < 0x3B) {
        if (0x39 <= (unsigned int)sub->actMode) {
        float c0, c4, c8;

        GetChainPendulum(sub->chain, &c0, &c4, &c8);
        if (0.0f < c0)
            ((Act *)sub )->wish1.ll |= (1ULL << 47);
        else
            ((Act *)sub )->wish1.ll |= (1ULL << 48);
        }
    }
    if (self == boyGObj && girlGObj != 0 &&
        GOBJ_ACT(girlGObj)->actMode == 106) {
        GObj *h = GOBJ_ACT(girlGObj)->carrier;

        if (GOBJ_ACT(h)->actMode == 99 && GetMotionFrameFlag1(h)) {
            float p60[4];

            if (_ACTGame_SearchGObj(self, (girlGObj), 200.0f, 400.0f, 0x78, p60)) {
                GObj *n = ACTGame_GetNearestGObj(pos, 0x21);

                if (_DistxzSqGV(pos, test_CURRENTROOT(n)) < 22500.0f) {
                    sub->wish0.ll |= (1ULL << 53);
                    GOBJ_ACT(self)->enemy ->rescueObj = n;
                }
            }
        }
    }
    if (CheckFloorAttribute(self, 0x800) || CheckFloorAttribute(self, 0x900))
        ((Act *)sub )->wish1.ll |= 0x20;
    if (CheckFloorAttribute(self, 0x800000)) {
        float p60[4];

        sceVu0Normalize(p60,(char *)&GOBJ_SUB(self)->root.plane);
        GOBJ_ACT(self)->enemy->slipDirX = p60[0];
        GOBJ_ACT(self)->enemy->slipDirY = p60[1];
        GOBJ_ACT(self)->enemy->slipDirZ = p60[2];
        if (0.0f < sceVu0InnerProduct(test_CURRENTORIENT(self), p60)) {
            sub->wish1.ll |= 0x40;
            GOBJ_ACT(self)->enemy ->slipFront = 0;
        } else {
            sub->wish1.ll |= 0x80;
            GOBJ_ACT(self)->enemy ->slipFront = 1;
        }
    }
    if (CheckFloorAttribute(self, 0x40)) {
        sub->wish1.ll |= 4;
        debug_StdPrintfDummy("water\n");
    }
    if (CheckFloorAttribute(self, 0x50)) {
        if (GOBJ_SUB(self)->ctrl.waterDepth > 135.0f) {
            ((Act *)sub )->wish1.ll |= 8;
            debug_StdPrintfDummy("enter water\n");
        }
        if (GOBJ_SUB(self)->ctrl.waterDepth < 130.0f) {
            ((Act *)sub )->wish1.ll |= 0x10;
            debug_StdPrintfDummy("exit water\n");
        }
    }
    if (self == boyGObj) {
        float p70[4];
        GObj *t30 = 0;
        GObj *t19 = 0;
        GObj *t23 = 0;
        GObj *c;
        ICO_WORD_PTR(GObj *) x;
        int n;
        float rad;
        MotionDef *row = &motionKind[GOBJ_SUB(self)->ctrl.motion];

        rad = ((row->modeBits.word >> 19) & 7) ? 100.0f : 90.0f;
        c = CheckTorchChainReaction(self, 200.0f);
        if (c != 0) {
            GetRootPosition(p70, c);
            if (_DistxzSqGV(prj, p70) < rad * rad && p70[1] < prj[1] &&
                _FrontGV(p70, prj, test_CURRENTORIENT(self), 45)) {
                if (((p70[1] - prj[1]) < 0.0f ? -(p70[1] - prj[1]) : (p70[1] - prj[1])) <
                        200.0f &&
                    p70[1] < prj[1]) {
                    _OrientXZGV(env->torchOrient, p70, prj);
                    t23 = c;
                    t30 = t23;
                }
            }
        }
        c = CheckTorchChainReactionReverse(self, 200.0f);
        if (c != 0) {
            GetRootPosition(p70, c);
            if (_DistxzSqGV(prj, p70) < 12100.0f && p70[1] < prj[1] &&
                _FrontGV(p70, prj, test_CURRENTORIENT(self), 45)) {
                if (((p70[1] - prj[1]) < 0.0f ? -(p70[1] - prj[1]) : (p70[1] - prj[1])) <
                        200.0f &&
                    p70[1] < prj[1]) {
                    _OrientXZGV(env->torchRevOrient, p70, prj);
                    t19 = c;
                    env->torchRevObj = t19;
                }
            }
        }
        if (!ACTGame_NoWeapon(self)) {
            x = ACTGame_isWeaponEnableCatchfire(sub->weapon);
            if (x != 0) {
                if (!IsTorchLightOn((GObj *)x)) {
                    if (t30 != 0)
                        ((Act *)sub )->wish1.ll |= 0x800000;
                } else {
                    if (t19 != 0)
                        ((Act *)sub )->wish1.ll |= 0x2000000;
                }
            }
        }
        if (sub->heldItem.p != 0) {
            GObj *b = GetBombTorchGObj(sub->heldItem.p);

            if (t23 != 0 && b != 0 && !IsTorchLightOn(b)) {
                env->bombObj = b;
                sub->wish1.ll |= 0x1000000;
            }
        }
        n = 0;
        if (GOBJ_SUB(self)->ctrl.upperWall) {
            if (GOBJ_SUB(self)->ctrl.upperWallDist < 50.0f)
                n = 1;
        }
        if (!n)
            sub->wish1.ll |= 2;
    }
    if (((unsigned int)flags[1].w >> 27) & 1) {
        ICO_RAW(int,*(char **)(ICO_RAW(char *, self, 0x164, ((struct GObj *)self)->act) + 0x650) , 0x2C4,GOBJ_ACT(self)->enemy ->holdObj) = (ICO_WORD_PTR(GObj *))obj;
        GetBoxHoldPoint(ICO_RAWP(float *, GOBJ_ACT(self)->enemy, 0x2D0, GOBJ_ACT(self)->enemy->holdPoint), obj, self);
    }
}

static void ACTGetEnvironment_aug6(void *self, void *dir, float *orient, EnvFlag *flags, ActEnv *env)
{
    float prj[4];
    float pos[4];
    float ori[4];
    Act *sub = GOBJ_ACT(self);
    GObj *obj = GOBJ_SUB(self)->root.wall.o.obj;
    GObj *parent = GOBJ_SUB(self)->parent.obj;
    float dist = ICO_RAW(float, sub->motReq, 0x138, ((struct MotCtrl *)sub->motReq)->wallDist);
    float hgt =
        -ICO_RAW(float, sub->motReq, 0x130, ((struct MotCtrl *)sub->motReq)->wallFloorHeight);
    float wallh = -GOBJ_SUB(self)->ctrl.wallTopHeight;
    float hh = ICO_RAW(float, sub->motReq, 0x114, ((struct MotCtrl *)sub->motReq)->cliffDist);
    float f26 = ICO_RAW(float, sub->motReq, 0x110, ((struct MotCtrl *)sub->motReq)->cliffHeight);
    int v1D8 = 1;
    int v1DC = 1;
    int v1E0;
    int v1E4 = 0;
    int v1E8 = 0;
    int wallHit = GOBJ_SUB(self)->ctrl.wallHit;
    int fieldWallHit = GOBJ_SUB(self)->ctrl.fieldWallHit;
    GObj *v1EC = 0;
    float k;
    float kk;
    float kd;
    int g;

    GObj *o;

    memset(prj, 0, 16);
    if ((char *)GOBJ_SUB(self)->root.wall.elem == 0) {
        fieldWallHit = 0;
        wallHit = 0;
    }
    if (fieldWallHit == 0 && wallHit == 0)
        dist = 3.40282347e+38f /* FLT_MAX */;
    if (GOBJ_SUB(self)->ctrl.cliffEdge == 0)
        hh = 3.40282347e+38f /* FLT_MAX */;
    if ((int)(sub->flags18.ll >> 47) & 1)
        v1D8 = 0;
    if (GOBJ_SUB(self)->ctrl.groundHeight > _ACTGame_GetParamF(2)) {
        v1D8 = 0;
        v1DC = 0;
    }
    GetRootProjectionPosOfGObj(prj, self);
    GetRootPosition(pos, self);
    GetSkeltonOrient(ori, self, 44);
    env->motOriReq = *(MotOriReq *)&GOBJ_SUB(self)->root.wall;
    sub->flags18.ll &= ~(1ULL << 39);
    sub->flags18.ll &= ~(1ULL << 40);
    sub->flags18.ll &= ~(1ULL << 61);
    if ((int)(sub->flags20.ll >> 2) & 1) {
        k = 100.0f;
        v1E0 = 0;
    } else {
        v1E0 = 1;
        k = 300.0f;
    }
    if (self == girlGObj)
        v1E0 = 0;
    {
        float p40[4], p50[4], p60[4], p70[4], p80[4];

        for (o = isysGObjSearchFromObjKindID_begin(43); o != 0;
             o = isysGObjSearchFromObjKindID_next(o)) {
            if (o->active) {
                GetCageChainPoint(p40, p50, o);
                if (_DistxzSqGV(test_CURRENTROOT(self), p40) < 4900.0f && p50[1] > pos[1]) {
                    v1EC = o;
                    env->cageObj.obj = o;
                    break;
                }
            }
        }
        if (v1EC != 0) {
            GetRootPositionHandExtra(self, p60);
            GetCageChainPoint(p70, p80, v1EC);
            if (p70[1] + 50.0f < p60[1])
                flags[0].w |= 0x800000;
            if (((p60[1] - p70[1]) < 0.0f ? -(p60[1] - p70[1]) : (p60[1] - p70[1])) < 100.0f)
                flags[0].w |= 0x1000000;
            debug_NMarker(p80, 0, 0xFF, 0, 100.0f);
            debug_NMarker(p70, 0, 0, 0xFF, 100.0f);
        }
    }
    if (wallHit != 0) {
        if (CheckPureWallAttribute(self, 0x300) || CheckPureWallAttribute(self, 0x500) ||
            CheckPureWallAttribute(self, 0x600))
            hgt = wallh = 3.40282347e+38f /* FLT_MAX */;
    }
    if (GOBJ_SUB(self)->ctrl.cliffEdge) {
        if (CheckPureCliffAttribute(self, 0x300) || CheckPureCliffAttribute(self, 0x500) ||
            CheckPureCliffAttribute(self, 0x600))
            hh = 3.40282347e+38f /* FLT_MAX */;
    }
    if ((fieldWallHit != 0 || wallHit != 0) && (char *)GOBJ_SUB(self)->root.wall.elem != 0) {
        GetOrientOfWall(env->wallOrient, GOBJ_SUB(self)->root.wall.elem, &GOBJ_SUB(self)->root.wall.o);
        env->wallOrient[3] = 1.0f;
        if (wallHit != 0) {
            float p60[4];
            int c1 = 1;
            int c2 = 1;
            int r;

            if (ACTGame_FLAG_TETSUNAGI()) {
                if (self == boyGObj)
                    c2 = 0;
                if (self == girlGObj)
                    c1 = 0;
            }
            GetSkeltonOrient(p60, self, 44);
            r = rotyFromBack(p60, env->wallOrient);
            if (c2 && 30 < r)
                flags[0].w |= 0x10;
            if (c1 && r < -30)
                flags[0].w |= 8;
        }
        if (fieldWallHit != 0) {
            if (dist < k) {
                int ry = absRotyFromBack(dir, env->wallOrient);

                sub->flags18.ll |= (1ULL << 50);
                if (dist < 60.0f && ry < 30)
                    sub->flags18.ll |= (1ULL << 49);
            }
        }
    }
    if (wallHit == 0 && GOBJ_SUB(self)->ctrl.sideWall) {
        if (GOBJ_SUB(self)->ctrl.sideWallDist < 100.0f) {
            if (absRotyFromBack(dir, (float *)GOBJ_SUB(self) ->ctrl.sideWallNormal) < 40) {
                sub->flags18.ll |= (1ULL << 39);
                sub->flags18.ll |= (1ULL << 40);
            }
        }
    }
    if (dist != 3.40282347e+38f /* FLT_MAX */ && wallHit != 0 && v1D8) {
        void *ori2 = test_CURRENTORIENT(self);
        int wallDeg;

        wallDeg = absRotyFromBack(ori2, env->wallOrient);
        env->wallWord = ((FcWallEnt *)env->motOriReq.a.wall.elem)->attr;
        wallHit = CheckPureWallAttribute(self, 0x1000) & 0xFF;
        env->wallObj = obj;
        flags[0].w |= 1;
        if (hgt < wallh && hgt != -3.40282347e+38f /* -FLT_MAX */)
            hgt = wallh;
        if (dist < k && 40.0f <= PosOrFar(hgt))
            sub->flags18.ll |= (1ULL << 50);
        if (dist < 300.0f && PosOrFar(hgt) <= 250.0f)
            flags[0].w |= 2;
        if (self == girlGObj && dist < 300.0f && obj->kind == 17 &&
            IsThisBoxTruck(obj) == 7 && absRotyFromBack(dir, env->wallOrient) < 45 &&
            absRotyFromBack(orient, env->wallOrient) < 45 && _AbsRotyGV(dir, orient) < 45)
            sub->flags20.ll |= (1ULL << 15);
        if (CheckWallAttributeNotYorda(self,0xB000, 1) || CheckWallAttributeNotYorda(self,0xE000, 1) ||
            CheckWallAttributeNotYorda(self,0xC000, 0) || CheckWallAttributeNotYorda(self,0xD000, 1) ||
            CheckWallAttributeEdegWall(self) || CheckWallAttributeNotYorda(self,0x3000, 0))
            hgt = wallh;
        if (self == girlGObj && CheckPureWallAttribute(self, 0x7000)) {
            wallh = 3.40282347e+38f /* FLT_MAX */;
            hgt = wallh;
            if (ACTGame_FLAG_TETSUNAGI() &&
                test_CURRENTROOT((girlGObj))[1] >
                    test_CURRENTROOT(boyGObj)[1] + 50.0f) {
                float p60[4], p70[4], p80[4];
                float p90[4][4];

                sceVu0ScaleVector(p60, env->wallOrient, -1.0f);
                GetMatrixDirectionToZ(p90[0], p60);
                sceVu0SubVector(p70, test_CURRENTROOT(boyGObj),
                                test_CURRENTROOT((girlGObj)));
                p70[3] = 0.0f;
                sceVu0ApplyMatrix(p80, p90, p70);
                if (dist < p80[2])
                    sub->flags20.ll |= (1ULL << 5);
            }
        }
        /* the August 2001 preview also stores the wall's height and attribute in two Act
           words no code reads (envWallHeight, envWallAttr): not carried */
        if (dist < 40.0f) {
            sub->flags18.ll |= (1ULL << 39);
            if (136 <= _AbsRotyGV(test_CURRENTORIENT(self), env))
                sub->flags18.ll |= (1ULL << 40);
        }
        {
            float p60[4];
            int t7 = 90.0f < hgt && hgt < 110.0f && wallHit == 0;
            int t3;
            char t16;
            char t17;
            MotionDef *row;

            if (190.0f < hgt && hgt < 210.0f && hgt < 40.0f) {
            }
            row = &motionKind[GOBJ_SUB(self)->ctrl.motion];
            g = 1;
            if ((row->modeBits.word >> 19) & 7) {
                kk = 60.0f;
            } else if ((row->flags.word >> 28) & 1) {
                kk = 50.0f;
            } else {
                kk = 40.0f;
            }
            if (dist < 120.0f && t7) {
                sceVu0ScaleVector(p60, env->wallOrient, dist);
                sceVu0AddVector((float *)GOBJ_WORK(self)->effRec[1].pos,
                                pos, p60);
                sceVu0ScaleVector((float *)GOBJ_WORK(self)->effRec[1].dir,
                                  env->wallOrient, -1.0f);
                GOBJ_WORK(self)->effRec[1].power = 40.0f;
                GOBJ_WORK(self)->effRec[1].frames = 20;
                GOBJ_WORK(self)->effRec[1].kind = 1;
                flags[0].w |= 0x40000000;
            }
            if (self == girlGObj && _ACTCharStatus_Check(self, 26)) {
                sceVu0SubVector(p60, test_CURRENTROOT((girlGObj)),
                                test_CURRENTROOT(boyGObj));
                p60[1] = 0.0f;
                if (sceVu0InnerProduct(p60, test_CURRENTORIENT(boyGObj)) < 100.0f) {
                    int t = 0;

                    if (obj->kind == 17)
                        t = (GOBJ_SUB(boyGObj)->parent.obj != 0 &&
                             obj != GOBJ_SUB(boyGObj)->parent.obj);
                    else
                        t = 0;
                    if (!t)
                        g = 0;
                }
            }
            t3 = 10.0f < hgt && hgt < 75.0f && wallHit == 0;
            t17 = 75.0f < hgt && hgt < 150.0f && wallHit == 0;
            t16 = 150.0f < hgt && hgt < 250.0f;
            if (self != boyGObj) {
                if (wallHit != 0)
                    t16 = 0;
            }
            if (dist < kk && g) {
                if (t3) {
                    if (CheckPureWallAttribute(self, 0xA00))
                        flags[1].w |= 0x1000;
                    else
                        flags[1].w |= 0x800;
                }
                if (t17)
                    flags[1].w |= 0x1000;
                if (t16)
                    flags[1].w |= 0x2000;
                if (sub->wish1.ll & 0x7800) {
                    if (((int)(sub->wish1.ll >> 13) & 1) &&
                        ((struct GObj *)self)->kind == 4)
                        wallContactPosEnemy(self, env->wallOrient, dist, sub->env.wallPos);
                    else
                        wallContactPos(self, env->wallOrient, dist, sub->env.wallPos);
                }
                if (80.0f < hgt && hgt < 180.0f) {
                    if (obj->kind == 17)
                        flags[1].w |= 0x10000;
                    else
                        flags[1].w |= 0x8000;
                }
                if (CheckPureWallAttribute(self, 0x2000) && 80.0f < wallh && wallh < 180.0f)
                    flags[1].w |= 2;
            }
            if (dist < 50.0f) {
                if (obj->kind == 16) {
                    float rad = (self == boyGObj) ? 30.0f : 10.0f;

                    GetSofaPosition(self, obj);
                    debug_NMarker(sub->env.sofaPos, 0, 0xFF, 0, 100.0f);
                    if (_DistxzSqGV(prj, sub->env.sofaPos) < rad * rad) {
                        flags[1].w |= 1;
                        env->sofaObj.i = (ICO_WORD)obj;
                    }
                }
        if (obj->kind == 17 && !CheckPureWallAttribute(self, 0xB00)) {
            float p70[4];

            flags[1].w |= 0x40000000;
            env->boxObj = obj;
            if (CanHoldBox(obj) && GetBoxHoldPoint(p70, obj, self)) {
                flags[1].w |= 0x20000000;
                env->holdBoxObj = obj;
            }
        }
        if (obj->kind == 18 && CheckWallAttribute(self, 0x700)) {
            flags[1].w |= 0x80000000;
            env->barObj = obj;
        }
        if (obj->kind == 23 && CheckPureWallAttribute(self, 0x500)) {
            flags[2].w |= 1;
            env->pullParent = parent;
            env->pullObj = obj;
            pullPosition(env->pullPos, self, obj, 5.0f);
        }
        if (obj->kind == 22 && CheckWallAttribute(self, 0x500) &&
            CanFloorLeverPull(obj)) {
            flags[2].w |= 2;
            env->pullObj = obj;
            pullPosition(env->pullPos, self, obj, 5.0f);
        }
        if (obj->kind == 24 && CheckWallAttribute(self, 0x600) &&
            CanWallLeverPull(obj)) {
            flags[2].w |= 4;
            env->pullObj = obj;
            pullPosition(env->pullPos, self, obj, 30.0f);
        }
        if (obj->kind == 25 && CheckWallAttribute(self, 0x600) &&
            CanWallLeverPull(obj)) {
            flags[2].w |= 8;
            env->pullObj = obj;
            pullPosition(env->pullPos, self, obj, 30.0f);
        }
    }
    if (dist < 40.0f) {
        if (CheckPureWallAttribute(self, 0x400)) {
            flags[2].w |= 0x8000;
            env->edgeOrient[0] = env->wallOrient[0];
            env->edgeOrient[1] = env->wallOrient[1];
            env->edgeOrient[2] = env->wallOrient[2];
            collisCenterOwn(env->edgePos, self, 0);
            {
                float p70[4];

                sceVu0ScaleVector(p70, env->wallOrient, 30.0f);
                sceVu0AddVector(env->edgePos, env->edgePos, p70);
            }
            env->edgePos[3] = 1.0f;
        }
        if (CheckPureWallAttribute(self, 0xC000)) {
            flags[2].w |= 0x400;
        }
    }
    switch (((int)(&motionKind[GOBJ_SUB(self)->ctrl.motion])->modeBits.word << 6) >> 30) {
    default:
        kd = 60.0f;
        break;
    case -1:
        if (CheckWallAttributeEdegWall(self)) {
            kd = 30.0f;
        } else {
            kd = GetCorrectDistance(wallDeg, motionKind[GOBJ_SUB(self)->ctrl.motion].clipRadius + 2.0f);
        }
        kd = (kd < 0.0f) ? 0.0f : ((30.0f < kd) ? 30.0f : kd);
        break;
    case 1:
        kd = 150.0f;
        break;
    }
    if (dist < kd) {
        int c130 = (130.0f <= hgt && hgt < 170.0f);
        char c60a = (60.0f < hgt && hgt < 100.0f);
        int c60b = (60.0f < hgt && hgt < 150.0f);
        int c60c = (60.0f < hgt && hgt < 230.0f);

        if (CheckWallAttribute(self, 0xB000))
            flags[2].bit.b8 = c60b;
        else if (CheckWallAttribute(self, 0xE000))
            flags[2].bit.b9 = c60b;
        else if (CheckWallAttribute(self, 0xD000))
            flags[2].bit.b12 = c60b;
        else if (CheckWallAttributeEdegWall(self)) {
            flags[2].bit.b13 = c60b;
            if (((unsigned int)flags[2].w >> 13) & 1) {
                if (ditchProbe(self, hgt) == 0)
                    flags[2].w &= ~0x2000;
            }
        }
        else if (CheckWallAttribute(self, 0x3000))
            flags[2].bit.b14 = c60b;
        else if (GOBJ_SUB(self)->root.cliffFloor) {
            flags[2].bit.b7 = c60a;
            flags[2].bit.b6 = c130;
            if (obj->kind == 43)
                flags[2].bit.b6 = c60c;
        }
    }
    if (dist < 50.0f && absRotyFromBack(orient, env->wallOrient) < 40 &&
        (self == boyGObj || (130.0f < hgt && obj->kind != 16)))
        ((Act *)sub )->wish1.ll |= (1ULL << 58);
    if (((int)(((Act *)sub )->wish1.ll >> 58) & 1) && 65.0f < PosOrFar(hgt) &&
        (float)wallDeg < 30.0f)
        ((Act *)sub )->wish0.ll |= (1ULL << 41);
    if (dist < 60.0f) {
        int e = ((float)wallDeg < 30.0f) ? 1 : 0;

        if (obj->kind == 53) {
            if (!QueenBarrierInqBreakable())
                ((Act *)sub )->wish0.ll |= (1ULL << 58);
        } else
            ((Act *)sub )->wish0.ll |= (1ULL << 57);
        if (230.0f < PosOrFar(hgt) && !CheckWallAttribute(self, 0x400) &&
            !CheckWallAttribute(self, 0x8000) && obj->kind != 43 &&
            obj->kind != 53) {
            if (e) {
                if (CheckWallAttribute(self, 0xE000))
                    ((Act *)sub )->wish0.ll |= (1ULL << 59);
                else
                    ((Act *)sub )->wish0.ll |= (1ULL << 60);
            }
        }
    }
    if (((struct GObj *)self)->kind == 4 && GOBJ_ACT(self)->enemy->liftKind == 3 &&
        dist < 180.0f && GOBJ_SUB(self)->root.cliffFloor) {
        if (40.0f <= hgt && hgt < 300.0f)
            flags[1].w |= 0x100000;
        else if (300.0f <= hgt && hgt < 500.0f)
            flags[1].w |= 0x200000;
        else if (500.0f <= hgt && hgt < 700.0f)
            flags[1].w |= 0x400000;
    }
        }
    }
    if (hh != 3.40282347e+38f /* FLT_MAX */ && GOBJ_SUB(self)->ctrl.cliffEdge && v1DC) {
        int r;

        GetOrientOfCliffOfGObj(env->cliffOrient, self);
        env->cliffOrient[3] = 1.0f;
        r = absRotyFromScaled(test_CURRENTORIENT(self), env->cliffOrient, 1.0f);
        if (hh < 20.0f && 45 < r) {
            if ((int)(sub->flags20.ll >> 18) & 1) {
                SetMotionDirection(self, env->cliffOrient);
                sub->flags20.ll &= ~(1ULL << 18);
            }
        }
        if (sub->actMode == 41)
            flags[1].w |= 4;
        if (hh < k && 40.0f <= f26)
            sub->flags18.ll |= (1ULL << 51);
        if (hh < 300.0f && 100.0f <= f26) {
            flags[0].w |= 4;
            env->cliffHeight = hh;
        }
        switch ((unsigned int)sub->actMode) {
        case 2:
            if (hh < 20.0f && 180.0f < f26) {
                if (self == boyGObj && 900.0f < f26)
                    flags[2].bit.b24 = v1E0;
                else if (self == boyGObj)
                    flags[2].bit.b25 = v1E0;
                else
                    flags[2].bit.b24 = v1E0;
                if (1000.0f < f26)
                    flags[2].w |= 0x800000;
                {
                    float p60[4], p70[4];

                    p60[0] = ((float *)orient)[0];
                    p60[1] = ((float *)orient)[1];
                    p60[2] = ((float *)orient)[2];
                    sceVu0ScaleVector(p60, p60, hh);
                    GetRootPosition(p70, self);
                    sceVu0AddVector(env->cliffEdgePos, p70, p60);
                    if (5.0f < hh && CheckFloorAttribute(self, 0xF000) && 20.0f < (float)r) {
                        float d = (15.0f - hh) * 5.0f / 15.0f;
                        float s;
                        float p80[4], p90[4];

                        s = (d < 0.0f) ? 0.0f : ((5.0f < d) ? 5.0f : d);
                        sceVu0ScaleVector(p90, env->cliffOrient, -s);
                        sceVu0AddVector(p80, test_CURRENTROOT(self), p90);
                        env->cliffBackPos[0] = p80[0];
                        env->cliffBackPos[1] = p80[1];
                        env->cliffBackPos[2] = p80[2];
                        flags[3].w |= 0x10;
                        flags[2].w &= ~0x1000000;
                        flags[2].w &= ~0x2000000;
                    }
                }
            }
            break;
        case 112:
            if (hh < 20.0f && 1000.0f < f26)
                flags[2].w |= 0x400000;
            break;
        case 1:
        case 42:
        case 15:
            if (hh < 40.0f && 1000.0f < f26)
                flags[2].w |= 0x400000;
            break;
        case 3:
            if (hh < 40.0f && 1000.0f < f26) {
                flags[2].bit.b24 = v1E0;
                flags[2].w |= 0x400000;
                {
                    float p60[4], p70[4];

                    p60[0] = ((float *)orient)[0];
                    p60[1] = ((float *)orient)[1];
                    p60[2] = ((float *)orient)[2];
                    sceVu0ScaleVector(p60, p60, hh + 10.0f);
                    GetRootPosition(p70, self);
                    sceVu0AddVector(env->cliffEdgePos, p70, p60);
                    if (5.0f < hh && CheckFloorAttribute(self, 0xF000) && 20.0f < (float)r) {
                        float d = (25.0f - hh) * 5.0f / 25.0f;
                        float s;
                        float p80[4], p90[4];

                        s = (d < 0.0f) ? 0.0f : ((5.0f < d) ? 5.0f : d);
                        sceVu0ScaleVector(p90, env->cliffOrient, -s);
                        sceVu0AddVector(p80, test_CURRENTROOT(self), p90);
                        env->cliffBackPos[0] = p80[0];
                        env->cliffBackPos[1] = p80[1];
                        env->cliffBackPos[2] = p80[2];
                        flags[3].w |= 0x10;
                        flags[2].w &= ~0x1000000;
                        flags[2].w &= ~0x400000;
                    }
                }
            }
            break;
        }
        if (ACTGame_FLAG_TETSUNAGI() && hh < 40.0f && 1000.0f < f26) {
            env->cliffContact = *(MotOriReq *)&GOBJ_SUB(self)->root.wall;
            flags[0].w |= 0x400000;
        }
        if (hh < 40.0f) {
            if (CheckPureCliffAttribute(self, 0x400) && 60.0f < f26) {
                env->edgeOrient[0] = env->cliffOrient[0];
                env->edgeOrient[1] = env->cliffOrient[1];
                env->edgeOrient[2] = env->cliffOrient[2];
                flags[2].w |= 0x10000;
                if (hh < 10.0f && absRotyFromScaled(ori, env->cliffOrient, 1.0f) < 60)
                    flags[2].w |= 0x20000;
                collisCenterOwn(env->edgePos, self, 1);
                env->edgePos[3] = 1.0f;
            }
            if (CheckPureCliffAttribute(self, 0xC000))
                flags[2].w |= 0x800;
        }
        if (hh < 25.0f && v1E0) {
            if (f26 < 55.0f)
                sub->wish1.ll |= (1ULL << 17);
            else if (f26 < 105.0f)
                sub->wish1.ll |= (1ULL << 18);
            else if (f26 < 205.0f)
                sub->wish1.ll |= (1ULL << 19);
        }

        {
        float p60[4], p70[4], p80[4], p90[4];
        int sel;
        int v200;
        int v204;
        float lim;
        float hdif;

        if (self == boyGObj && girlGObj != 0 &&
            GOBJ_ACT(girlGObj)->actMode != 38 && hh < 200.0f &&
            !ACTGame_FLAG_TETSUNAGI() && !CheckPureCliffAttribute(self, 0x7000) &&
            !CheckPureCliffAttribute(self, 0x400)) {
            float pA0[4], pB0[4];
            float pC0[4][4];
            float p100[4], p110[4], p120[4], p130[4], p140[4], p150[4], p160[4], p170[4];

            v200 = 1;
            hdif = -GetHeightOfFieldPlaneDifference(boyGObj, girlGObj);
            if (!(hh < 60.0f))
                v200 = 0;
            v204 = 1;
            sel = 0;
            lim = 3.40282347e+38f /* FLT_MAX */;
            GetRootPosition(p60, boyGObj);
            GetRootPosition(p70, girlGObj);
            if (f26 < 55.0f) {
            } else if (f26 < 155.0f) {
                lim = 80.0f;
                sel = 100;
            } else if (f26 < 255.0f) {
                lim = 160.0f;
                sel = 200;
            } else if (f26 < 355.0f) {
                sel = 300;
                lim = 160.0f;
            }
            if (girlGObj != 0 && boyGObj != 0 &&
                test_CURRENTROOT((girlGObj))[1] >
                    test_CURRENTROOT(boyGObj)[1] + 800.0f)
                v204 = 0;
            if (stage_no == 7) {
                GetRootProjectionPosOfGObj(p80, girlGObj);
                if (sel == 200) {
                    if (!(180.0f < p80[1] - prj[1]))
                        v204 = 0;
                    if (prj[0] * p80[0] < 0.0f)
                        v204 = 0;
                }
            }
            if (((int)(GOBJ_ACT(boyGObj)->flags20.ll >> 19) &
                 1) &&
                1600.0f < pos[1] && 200 <= sel)
                sel = 0;
            /* the low-step flag is declared once the root positions are
               taken: the spill slots run v200, v204, &p60, v208 (the June
               demo's order), so v208's register is numbered after the &p60
               argument's; the block's spelling is not pinned */
            {
            int v208 = (sel < 200);

            if (!v208) {
                pA0[0] = prj[0];
                pA0[1] = prj[1];
                pA0[2] = prj[2];
                sceVu0ScaleVector(p90, env->cliffOrient, hh + 50.0f);
                sceVu0AddVector(pB0, pA0, p90);
                pB0[1] = pB0[1] + f26;
                GetMatrixDirectionToZ(pC0[0], env->cliffOrient);
                for (o = isysGObjSearchFromObjKindID_begin(0x11); o != 0;
                     o = isysGObjSearchFromObjKindID_next(o)) {
                    if (o->active && IsThisBoxTruck(o) != 7) {
                        p100[0] = test_CURRENTROOT(o)[0];
                        p100[1] = test_CURRENTROOT(o)[1];
                        p100[2] = test_CURRENTROOT(o)[2];
                        if (_DistxzSqGV(pB0, p100) < 10000.0f &&
                            !(100.0f < ((pB0[1] - p100[1]) < 0.0f ? -(pB0[1] - p100[1])
                                                                  : (pB0[1] - p100[1])))) {
                            sceVu0SubVector(p110, pos, p100);
                            p110[3] = 0.0f;
                            sceVu0ApplyMatrix(p120, pC0, p110);
                            if (p120[0] < -30.0f || 40.0f < p120[0]) {
                                v204 = 0;
                                break;
                            }
                        }
                    }
                }
            }
            if (sel != 0 && lim < hdif && _DistxzSqGV(p60, p70) < 2250000.0f && v204) {
                GetRootPosition(p140, self);
                sceVu0ScaleVector(p130, env->cliffOrient, hh);
                sceVu0AddVector(env->cliffStepPos, p140, p130);
                GetRootPosition(p160, self);
                sceVu0ScaleVector(p150, env->cliffOrient, hh - 30.0f);
                sceVu0AddVector((float *)GOBJ_WORK(self)->effRec[0].pos, p160, p150);
                ((float *)GOBJ_WORK(self)->effRec[0].dir)[0] = env->cliffOrient[0];
                ((float *)GOBJ_WORK(self)->effRec[0].dir)[1] = env->cliffOrient[1];
                ((float *)GOBJ_WORK(self)->effRec[0].dir)[2] = env->cliffOrient[2];
                GOBJ_WORK(self)->effRec[0].power = 30.0f;
                GOBJ_WORK(self)->effRec[0].frames = 20;
                GOBJ_WORK(self)->effRec[0].kind = 0;
                sub->wish0.ll |= (1ULL << 61);
                if (v200) {
                    if (stage_no == 98) {
                        GObj *box = isysGObjSearchFromObjKindID_begin(17);

                        if (box != 0 &&
                            _DistxzSqGV(test_CURRENTROOT(box), test_CURRENTROOT(self)) < 22500.0f &&
                            !v208 && sel <= 300 &&
                            test_CURRENTROOT(box)[1] > test_CURRENTROOT(self)[1] &&
                            100.0f < ((test_CURRENTROOT(box)[1] - test_CURRENTROOT(self)[1]) < 0.0f
                                          ? -(test_CURRENTROOT(box)[1] - test_CURRENTROOT(self)[1])
                                          : (test_CURRENTROOT(box)[1] - test_CURRENTROOT(self)[1]))) {
                            sceVu0ScaleVector(p170, env->cliffOrient, -50.0f);
                            sel = 200;
                            sceVu0AddVector(env->cliffStepPos, test_CURRENTROOT(box), p170);
                        }
                    }
                    env->cliffSel = sel;
                    switch (sel) {
                    case 100:
                        sub->wish1.ll |= (1ULL << 62);
                        break;
                    case 200:
                        sub->wish1.ll |= (1ULL << 63);
                        break;
                    case 300:
                        sub->wish2.ll |= 1;
                        break;
                    default:
                        debug_assert("src/act-env.c", 2327);
                        __assert("src/act-env.c", 2327, "0");
                        break;
                    }
                }
            }
            }
        }
        if (girlGObj != 0 && self == boyGObj && hh < 200.0f && 350.0f < f26 &&
            !ACTGame_FLAG_TETSUNAGI() &&
            !(_DistSqGV(test_CURRENTROOT(boyGObj), test_CURRENTROOT((girlGObj))) <
              10000.0f) &&
            !(girlGObj != 0 && boyGObj != 0 &&
              test_CURRENTROOT((girlGObj))[1] >
                  test_CURRENTROOT(boyGObj)[1] + 800.0f) &&
            (GOBJ_ACT(girlGObj)->actMode == 4 ||
             !(_DistxzSqGV(test_CURRENTROOT(boyGObj), test_CURRENTROOT((girlGObj))) <
               (hh + 100.0f) * (hh + 100.0f))) &&
            !(_DistxzSqGV(test_CURRENTROOT(boyGObj), test_CURRENTROOT((girlGObj))) < 40000.0f &&
              300.0f < GetHeightOfFieldPlaneDifference(girlGObj, boyGObj))) {
            _OrientXZGV(p80, test_CURRENTROOT((girlGObj)), test_CURRENTROOT(boyGObj));
            if (_AbsRotyGV(p80, env->cliffOrient) < 80) {
                float p150[4], p160[4], p170[4], p180[4];
                float *tbl;
                int sofa = 0;
                int carry = 0;
                int i;

                getDitchDistTbl(&tbl, 0, &sofa, p160, p170, &carry);
                for (i = 0; 0.0f <= tbl[i]; i++) {
                    if (GetDitchPosition(p90, pos, env->cliffOrient, hh, tbl[i], 0.0f)) {
                        sceVu0ScaleVector(p150, env->cliffOrient, -1.0f);
                        if (sofa) {
                            p90[0] = p160[0];
                            p90[1] = p160[1];
                            p90[2] = p160[2];
                            p150[0] = p170[0];
                            p150[1] = p170[1];
                            p150[2] = p170[2];
                        }
                        if (hh < 60.0f) {
                            sub->env.ditchCarry = carry;
                            env->ditchPos[0] = p90[0];
                            env->ditchPos[1] = p90[1];
                            env->ditchPos[2] = p90[2];
                            env->ditchDir[0] = p150[0];
                            env->ditchDir[1] = p150[1];
                            env->ditchDir[2] = p150[2];
                            sub->wish2.ll |= 8;
                        } else {
                            sceVu0ScaleVector(p180, env->cliffOrient, hh - 30.0f);
                            sceVu0AddVector((float *)GOBJ_WORK(self)->effRec[2].pos, pos,
                                            p180);
                            ((float *)GOBJ_WORK(self)->effRec[2].dir)[0] =
                                env->cliffOrient[0];
                            ((float *)GOBJ_WORK(self)->effRec[2].dir)[1] =
                                env->cliffOrient[1];
                            ((float *)GOBJ_WORK(self)->effRec[2].dir)[2] =
                                env->cliffOrient[2];
                            GOBJ_WORK(self)->effRec[2].power = 30.0f;
                            GOBJ_WORK(self)->effRec[2].frames = 20;
                            GOBJ_WORK(self)->effRec[2].kind = 0;
                            sub->wish0.ll |= (1ULL << 63);
                        }
                        break;
                    }
                }
            }
        }
        if (((unsigned int)flags[2].w >> 22) & 1 ? hh < 40.0f : hh < 30.0f) {
            GObj *found = 0;
            float p150[4], p160[4], p180[4], p190[4], p1A0[4];

            p90[0] = env->cliffOrient[0];
            p90[1] = env->cliffOrient[1];
            p90[2] = env->cliffOrient[2];
            _ApplyRyGV(p90, 1.5707964f);
            for (o = isysGObjSearchFromObjKindID_begin(0x15); o != 0;
                 o = isysGObjSearchFromObjKindID_next(o)) {
                if (o->active) {
                    float d;

                    GetRootPosition(p160, o);
                    sceVu0SubVector(p150, p160, prj);
                    d = sceVu0InnerProduct(p150, p90);
                    if (_DistxzSqGV(prj, p160) < 4900.0f &&
                        ((prj[1] - p160[1]) < 0.0f ? -(prj[1] - p160[1])
                                                   : (prj[1] - p160[1])) < 70.0f &&
                        (d < 0.0f ? -d : d) < 100.0f) {
                        found = o;
                        break;
                    }
                }
            }
            if (v1EC != 0) {
                sceVu0SubVector(p180, test_CURRENTROOT(v1EC), pos);
                p180[1] = 0.0f;
                if (0.0f < sceVu0InnerProduct(p180, env->cliffOrient))
                    found = v1EC;
            }
            if (found != 0) {
                sub->wish1.ll |= (1ULL << 53);
                env->frontObj = found;
                p1A0[0] = test_CURRENTROOT(found)[0];
                p1A0[1] = test_CURRENTROOT(found)[1];
                p1A0[2] = test_CURRENTROOT(found)[2];
                sceVu0ScaleVector(p190, env->cliffOrient, -20.0f);
                sceVu0AddVector((float *)&GOBJ_ACT(self)->enemy->ropeCliffX, p1A0, p190);
                GOBJ_ACT(self)->enemy->ropeCliffY = pos[1];
            }
        }
        }
    }
    CheckFloorAttribute(self, 0x200);
    if (self == girlGObj && sub->actMode == 69) {
        float hd = -GetHeightOfFieldPlaneDifference(boyGObj, self);

        if (((int)(((Act *)sub )->wish1.ll >> 11) & 1) && 5.0f < hd) {
            ((Act *)sub )->wish1.ll |= (1ULL << 61);
            ((Act *)sub )->wish2.ll |= 2;
        }
        if (((int)(((Act *)sub)->wish1.ll >> 12) & 1) && 60.0f < hd) {
            if (GOBJ_ACT(boyGObj)->actMode == 55)
                ((Act *)sub)->wish2.ll |= 4;
        }
        if (((int)(((Act *)sub )->wish1.ll >> 13) & 1) && 195.0f < hd)
            envDebugPrint();
    }
    /* the loop cursor starts at the actor */
    o = self;
    if (girlGObj != 0) {
        sub->wish0.ll |= (1ULL << 45);
    }
    if (sub->heldItem.p != 0)
        sub->wish1.ll |= (1ULL << 37);
    if (self == boyGObj && sub->actMode != 14) {
        GObj *w;

        if (sub->weapon != 0)
            w = CheckSwapableWeapon(sub->weapon, 150.0f);
        else
            w = CheckSwapableWeapon(self, 150.0f);
        if (w != 0) {
            float p60[4], p70[4];

            env->swapWeapon = w;
            sub->wish0.ll |= (1ULL << 52);
            p60[0] = test_CURRENTROOT(w)[0];
            p60[1] = test_CURRENTROOT(w)[1];
            p60[2] = test_CURRENTROOT(w)[2];
            _OrientXZGV(p70, p60, pos);
            if ((_AbsRotyGV(p70, orient) < 45 && _DistxzSqGV(p60, pos) < 6400.0f) ||
                (45 <= _AbsRotyGV(p70, orient) && _DistxzSqGV(p60, pos) < 900.0f)) {
                sub->wish0.ll |= (1ULL << 51);
                env->swapWeapon = w;
            }
        }
    }
    if ((unsigned int)sub->actMode < 0x3B) {
        if (0x39 <= (unsigned int)sub->actMode) {
        float c0, c4, c8;

        GetChainPendulum(sub->chain, &c0, &c4, &c8);
        if (0.0f < c0)
            ((Act *)sub )->wish1.ll |= (1ULL << 51);
        else
            ((Act *)sub )->wish1.ll |= (1ULL << 52);
        }
    }
    if (self == boyGObj && girlGObj != 0 &&
        GOBJ_ACT(girlGObj)->actMode == 107) {
        GObj *h = GOBJ_ACT(girlGObj)->carrier;

        if (GOBJ_ACT(h)->actMode == 100 && GetMotionFrameFlag1(h)) {
            float p60[4];

            if (_ACTGame_SearchGObj(self, (girlGObj), 200.0f, 400.0f, 0x78, p60)) {
                GObj *n = ACTGame_GetNearestGObj(pos, 0x21);

                if (_DistxzSqGV(pos, test_CURRENTROOT(n)) < 22500.0f) {
                    sub->wish0.ll |= (1ULL << 53);
                    GOBJ_ACT(self)->enemy ->rescueObj = n;
                }
            }
        }
    }
    if (CheckFloorAttribute(self, 0x800) || CheckFloorAttribute(self, 0x900))
        ((Act *)sub )->wish1.ll |= 0x100;
    if (CheckFloorAttribute(self, 0x800000)) {
        float p60[4];

        sceVu0Normalize(p60,(char *)&GOBJ_SUB(self)->root.plane);
        GOBJ_ACT(self)->enemy->slipDirX = p60[0];
        GOBJ_ACT(self)->enemy->slipDirY = p60[1];
        GOBJ_ACT(self)->enemy->slipDirZ = p60[2];
        if (0.0f < sceVu0InnerProduct(test_CURRENTORIENT(self), p60)) {
            sub->wish1.ll |= 0x200;
            GOBJ_ACT(self)->enemy ->slipFront = 0;
        } else {
            sub->wish1.ll |= 0x400;
            GOBJ_ACT(self)->enemy ->slipFront = 1;
        }
    }
    if (CheckFloorAttribute(self, 0x40)) {
        sub->wish1.ll |= 0x10;
        debug_StdPrintfDummy("water\n");
    }
    if (CheckFloorAttribute(self, 0x50)) {
        sub->wish1.ll |= 0x20;
        if (GOBJ_SUB(self)->ctrl.waterDepth > (self == boyGObj ? 110.0f : 135.0f)) {
            ((Act *)sub)->wish1.ll |= 0x40;
            debug_StdPrintfDummy("enter water\n");
        }
        if (GOBJ_SUB(self)->ctrl.waterDepth < (self == boyGObj ? 105.0f : 130.0f)) {
            ((Act *)sub)->wish1.ll |= 0x80;
            debug_StdPrintfDummy("exit water\n");
        }
    }
    if (self == boyGObj) {
        float p70[4];
        GObj *t30 = 0;
        GObj *t19 = 0;
        GObj *t23 = 0;
        GObj *c;
        ICO_WORD_PTR(GObj *) x;
        int n;
        float rad;
        MotionDef *row = &motionKind[GOBJ_SUB(self)->ctrl.motion];

        rad = ((row->modeBits.word >> 19) & 7) ? 100.0f : 90.0f;
        c = CheckTorchChainReaction(self, 200.0f);
        if (c != 0) {
            GetRootPosition(p70, c);
            if (_DistxzSqGV(prj, p70) < rad * rad && p70[1] < prj[1] &&
                _FrontGV(p70, prj, test_CURRENTORIENT(self), 45)) {
                if (((p70[1] - prj[1]) < 0.0f ? -(p70[1] - prj[1]) : (p70[1] - prj[1])) <
                        200.0f &&
                    p70[1] < prj[1]) {
                    _OrientXZGV(env->torchOrient, p70, prj);
                    t23 = c;
                    t30 = t23;
                }
            }
        }
        c = CheckTorchChainReactionReverse(self, 200.0f);
        if (c != 0) {
            int skip = (GOBJ_SUB(c)->parent.obj != 0 && GOBJ_SUB(c)->parent.obj->kind == 0x13);

            GetRootPosition(p70, c);
            if (!skip && _DistxzSqGV(prj, p70) < 12100.0f && p70[1] < prj[1] &&
                _FrontGV(p70, prj, test_CURRENTORIENT(self), 45)) {
                if (((p70[1] - prj[1]) < 0.0f ? -(p70[1] - prj[1]) : (p70[1] - prj[1])) <
                        200.0f &&
                    p70[1] < prj[1]) {
                    _OrientXZGV(env->torchRevOrient, p70, prj);
                    t19 = c;
                    env->torchRevObj = t19;
                }
            }
        }
        if (!ACTGame_NoWeapon(self)) {
            x = ACTGame_isWeaponEnableCatchfire(sub->weapon);
            if (x != 0) {
                if (!IsTorchLightOn((GObj *)x)) {
                    if (t30 != 0)
                        ((Act *)sub )->wish1.ll |= 0x4000000;
                } else {
                    if (t19 != 0)
                        ((Act *)sub )->wish1.ll |= 0x10000000;
                }
            }
        }
        if (sub->heldItem.p != 0) {
            GObj *b = GetBombTorchGObj(sub->heldItem.p);

            if (t23 != 0 && b != 0 && !IsTorchLightOn(b)) {
                env->bombObj = b;
                sub->wish1.ll |= 0x8000000;
            }
        }
        n = 0;
        if (GOBJ_SUB(self)->ctrl.upperWall) {
            if (GOBJ_SUB(self)->ctrl.upperWallDist < 50.0f)
                n = 1;
        }
        if (!n)
            sub->wish1.ll |= 8;
    }
    if (((unsigned int)flags[1].w >> 30) & 1) {
        ICO_RAW(int,*(char **)(ICO_RAW(char *, self, 0x164, ((struct GObj *)self)->act) + 0x670) , 0x2C4,GOBJ_ACT(self)->enemy ->holdObj) = (ICO_WORD_PTR(GObj *))obj;
        GetBoxHoldPoint(ICO_RAWP(float *, GOBJ_ACT(self)->enemy, 0x2D0, GOBJ_ACT(self)->enemy->holdPoint), obj, self);
    }
    /* disabled in retail: the way-begin-position (WBP) report.  Pinned: the
       string follows "exit water" in this TU's .rodata (0x613A00, inside the
       function's literal range) and TRFILE leaves lines 2745-2789 at the end of
       the function without code; Aug 20 has the same report in act-way.c.  Its
       exact text and place within those lines are not pinned. */
    if (0) {
        debug_StdPrintfDummy("WBP <<begin>>\n");
    }
}

void ACTGetEnvironment(void *self, void *dir, float *orient, EnvFlag *flags, ActEnv *env)
{
    if (ICO_JUN26) {
        ACTGetEnvironment_jun26(self, dir, orient, flags, env);
        return;
    }
    if (ICO_NTSC) {
        ACTGetEnvironment_ntsc(self, dir, orient, flags, env);
        return;
    }
    if (ICO_AUG6) {
        ACTGetEnvironment_aug6(self, dir, orient, flags, env);
        return;
    }
    float prj[4];
    float pos[4];
    float ori[4];
    Act *sub = GOBJ_ACT(self);
    GObj *obj = GOBJ_SUB(self)->root.wall.o.obj;
    GObj *parent = GOBJ_SUB(self)->parent.obj;
    float dist = ICO_RAW(float, sub->motReq, 0x138, ((struct MotCtrl *)sub->motReq)->wallDist);
    float hgt =
        -ICO_RAW(float, sub->motReq, 0x130, ((struct MotCtrl *)sub->motReq)->wallFloorHeight);
    float wallh = -GOBJ_SUB(self)->ctrl.wallTopHeight;
    float hh = ICO_RAW(float, sub->motReq, 0x114, ((struct MotCtrl *)sub->motReq)->cliffDist);
    float f26 = ICO_RAW(float, sub->motReq, 0x110, ((struct MotCtrl *)sub->motReq)->cliffHeight);
    int v1D8 = 1;
    int v1DC = 1;
    int v1E0;
    int v1E4 = 0;
    int v1E8 = 0;
    int wallHit = GOBJ_SUB(self)->ctrl.wallHit;
    int fieldWallHit = GOBJ_SUB(self)->ctrl.fieldWallHit;
    GObj *v1EC = 0;
    float k;
    float kk;
    float kd;
    int g;

    GObj *o;

    memset(prj, 0, 16);
    if ((char *)GOBJ_SUB(self)->root.wall.elem == 0) {
        fieldWallHit = 0;
        wallHit = 0;
    }
    if (fieldWallHit == 0 && wallHit == 0)
        dist = 3.40282347e+38f /* FLT_MAX */;
    if (GOBJ_SUB(self)->ctrl.cliffEdge == 0)
        hh = 3.40282347e+38f /* FLT_MAX */;
    if ((int)(sub->flags18.ll >> 52) & 1)
        v1D8 = 0;
    if (GOBJ_SUB(self)->ctrl.groundHeight > _ACTGame_GetParamF(2)) {
        v1D8 = 0;
        v1DC = 0;
    }
    GetRootProjectionPosOfGObj(prj, self);
    GetRootPosition(pos, self);
    GetSkeltonOrient(ori, self, 0x2C);
    env->motOriReq = *(MotOriReq *)&GOBJ_SUB(self)->root.wall;
    sub->flags18.ll &= ~(1ULL << 44);
    sub->flags18.ll &= ~(1ULL << 45);
    sub->flags20.ll &= ~(1ULL << 7);
    sub->flags20.ll &= ~(1ULL << 36);
    GOBJ_WORK(self)->boxSideSet = 0;
    if ((int)(sub->flags20.ll >> 15) & 1) {
        k = 0.0f;
        v1E0 = 0;
    } else if ((int)(sub->flags20.ll >> 14) & 1) {
        k = 100.0f;
        v1E0 = 0;
    } else {
        k = 300.0f;
        v1E0 = 1;
    }
    if (self == girlGObj)
        v1E0 = 0;
    {
        float p40[4], p50[4], p60[4], p70[4], p80[4];

        for (o = isysGObjSearchFromObjKindID_begin(0x2C); o != 0;
             o = isysGObjSearchFromObjKindID_next(o)) {
            if (o->active) {
                if (GetCageChainPoint(p40, p50, o)) {
                    if (_DistxzSqGV(test_CURRENTROOT(self), p40) < 4900.0f && p50[1] > pos[1]) {
                        v1EC = o;
                        env->cageObj.obj = o;
                        break;
                    }
                }
            }
        }
        if (v1EC != 0) {
            GetRootPositionHandExtra(self, p60);
            GetCageChainPoint(p70, p80, v1EC);
            if (p70[1] + 50.0f < p60[1])
                flags[0].w |= 0x10000000;
            if (((p60[1] - p70[1]) < 0.0f ? -(p60[1] - p70[1]) : (p60[1] - p70[1])) < 100.0f)
                flags[0].w |= 0x20000000;
            debug_NMarker(p80, 0, 0xFF, 0, 100.0f);
            debug_NMarker(p70, 0, 0, 0xFF, 100.0f);
        }
    }
    if (wallHit != 0) {
        if (CheckPureWallAttribute(self, 0x300) || CheckPureWallAttribute(self, 0x500) ||
            CheckPureWallAttribute(self, 0x600))
            hgt = wallh = 3.40282347e+38f /* FLT_MAX */;
    }
    if (GOBJ_SUB(self)->ctrl.cliffEdge) {
        if (CheckPureCliffAttribute(self, 0x300) || CheckPureCliffAttribute(self, 0x500) ||
            CheckPureCliffAttribute(self, 0x600))
            hh = 3.40282347e+38f /* FLT_MAX */;
    }
    if ((fieldWallHit != 0 || wallHit != 0) && (char *)GOBJ_SUB(self)->root.wall.elem != 0) {
        GetOrientOfWall(env->wallOrient, GOBJ_SUB(self)->root.wall.elem, &GOBJ_SUB(self)->root.wall.o);
        env->wallOrient[3] = 1.0f;
        if (wallHit != 0) {
            float p60[4];
            int c1 = 1;
            int c2 = 1;
            int r;

            if (ACTGame_FLAG_TETSUNAGI()) {
                if (self == boyGObj)
                    c2 = 0;
                if (self == girlGObj)
                    c1 = 0;
            }
            GetSkeltonOrient(p60, self, 0x2C);
            r = rotyFromBack(p60, env->wallOrient);
            if (c2 && 30 < r)
                flags[0].w |= 0x20;
            if (c1 && r < -30)
                flags[0].w |= 0x10;
        }
        if (fieldWallHit != 0) {
            if (dist < 40.0f && absRotyFromBack(dir, env->wallOrient) < 75)
                flags[0].w |= 2;
            if (dist < k) {
                int ry = absRotyFromBack(dir, env->wallOrient);

                sub->flags18.ll |= (1ULL << 60);
                if (dist < 60.0f && ry < 30)
                    sub->flags18.ll |= (1ULL << 59);
            }
        }
    }
    if (wallHit == 0 && GOBJ_SUB(self)->ctrl.sideWall) {
        if (GOBJ_SUB(self)->ctrl.sideWallDist < 100.0f) {
            if (absRotyFromBack(dir, (float *)GOBJ_SUB(self)->ctrl.sideWallNormal) < 40) {
                sub->flags18.ll |= (1ULL << 44);
                sub->flags18.ll |= (1ULL << 45);
            }
        }
    }
    if (dist != 3.40282347e+38f /* FLT_MAX */ && wallHit != 0 && v1D8) {
        void *ori2 = test_CURRENTORIENT(self);
        int wallDeg;

        wallDeg = absRotyFromBack(ori2, env->wallOrient);
        env->wallWord = ((FcWallEnt *)env->motOriReq.a.wall.elem)->attr;
        wallHit = CheckPureWallAttribute(self, 0x1000) & 0xFF;
        env->wallObj = obj;
        flags[0].w |= 1;
        if (hgt < wallh && hgt != -3.40282347e+38f /* -FLT_MAX */)
            hgt = wallh;
        if (dist < k && 40.0f <= PosOrFar(hgt))
            sub->flags18.ll |= (1ULL << 60);
        if (dist < 300.0f && PosOrFar(hgt) <= 250.0f)
            flags[0].w |= 4;
        if (self == girlGObj && dist < 300.0f && obj->kind == 17 &&
            IsThisBoxTruck(obj) == 7 && absRotyFromBack(dir, env->wallOrient) < 45 &&
            absRotyFromBack(orient, env->wallOrient) < 45 && _AbsRotyGV(dir, orient) < 45)
            sub->flags20.ll |= (1ULL << 38);
        if (CheckWallAttributeNotYorda(self, 0xB000, 1) || CheckWallAttributeNotYorda(self, 0xE000, 1) ||
            CheckWallAttributeNotYorda(self, 0xC000, 0) || CheckWallAttributeNotYorda(self, 0xD000, 1) ||
            CheckWallAttributeEdegWall(self) || CheckWallAttributeNotYorda(self, 0x3000, 0))
            hgt = wallh;
        if (self == girlGObj && CheckPureWallAttribute(self, 0x7000)) {
            wallh = 3.40282347e+38f /* FLT_MAX */;
            hgt = wallh;
            if (ACTGame_FLAG_TETSUNAGI() &&
                test_CURRENTROOT((girlGObj))[1] >
                    test_CURRENTROOT(boyGObj)[1] + 50.0f) {
                float p60[4], p70[4], p80[4];
                float p90[4][4];

                sceVu0ScaleVector(p60, env->wallOrient, -1.0f);
                GetMatrixDirectionToZ(p90[0], p60);
                sceVu0SubVector(p70, test_CURRENTROOT(boyGObj),
                                test_CURRENTROOT((girlGObj)));
                p70[3] = 0.0f;
                sceVu0ApplyMatrix(p80, p90, p70);
                if (dist < p80[2])
                    sub->flags20.ll |= (1ULL << 19);
            }
        }
        if (stage_no == 16 && dist < 40.0f && 150.0f < (hgt < 0.0f ? -hgt : hgt) &&
            wallDeg < 45 && obj->kind == 17)
            sub->flags20.ll |= (1ULL << 39);
        if (dist < 40.0f) {
            sub->flags18.ll |= (1ULL << 44);
            if (136 <= _AbsRotyGV(test_CURRENTORIENT(self), env))
                sub->flags18.ll |= (1ULL << 45);
        }
        {
            float p60[4];
            int t7 = 90.0f < hgt && hgt < 110.0f && wallHit == 0;
            int t3;
            char t16;
            char t17;
            MotionDef *row;

            if (190.0f < hgt && hgt < 210.0f && hgt < 40.0f) {
            }
            row = &motionKind[GOBJ_SUB(self)->ctrl.motion];
            g = 1;
            if ((row->modeBits.word >> 19) & 7) {
                kk = 60.0f;
            } else if ((row->flags.word >> 28) & 1) {
                kk = 50.0f;
            } else {
                kk = 40.0f;
            }
            if (dist < 120.0f && t7) {
                sceVu0ScaleVector(p60, env->wallOrient, dist);
                sceVu0AddVector((float *)GOBJ_WORK(self)->effRec[1].pos,
                                pos, p60);
                sceVu0ScaleVector((float *)GOBJ_WORK(self)->effRec[1].dir,
                                  env->wallOrient, -1.0f);
                GOBJ_WORK(self)->effRec[1].power = 40.0f;
                GOBJ_WORK(self)->effRec[1].frames = 20;
                GOBJ_WORK(self)->effRec[1].kind = 1;
                flags[1].w |= 8;
            }
            if (self == girlGObj && _ACTCharStatus_Check(self, 0x1C)) {
                sceVu0SubVector(p60, test_CURRENTROOT((girlGObj)),
                                test_CURRENTROOT(boyGObj));
                p60[1] = 0.0f;
                if (sceVu0InnerProduct(p60, test_CURRENTORIENT(boyGObj)) < 100.0f) {
                    int t = 0;

                    if (obj->kind == 17)
                        t = (GOBJ_SUB(boyGObj)->parent.obj != 0 &&
                             obj != GOBJ_SUB(boyGObj)->parent.obj);
                    else
                        t = 0;
                    if (!t)
                        g = 0;
                }
            }
            t3 = 10.0f < hgt && hgt < 75.0f && wallHit == 0;
            t17 = 75.0f < hgt && hgt < 150.0f && wallHit == 0;
            t16 = 150.0f < hgt && hgt < 250.0f;
            if (self != boyGObj) {
                if (wallHit != 0)
                    t16 = 0;
            } else {
                t17 = 75.0f < hgt && hgt < 120.0f && wallHit == 0;
            }
            if (dist < kk && g) {
                if (t3) {
                    if (CheckPureWallAttribute(self, 0xA00))
                        flags[1].w |= 0x80000;
                    else
                        flags[1].w |= 0x40000;
                }
                if (t17)
                    flags[1].w |= 0x80000;
                if (t16)
                    flags[1].w |= 0x100000;
                if (sub->wish1.ll & 0x3C0000) {
                    if (((int)(sub->wish1.ll >> 20) & 1) &&
                        ((struct GObj *)self)->kind == 4)
                        wallContactPosEnemy(self, env->wallOrient, dist, sub->env.wallPos);
                    else
                        wallContactPos(self, env->wallOrient, dist, sub->env.wallPos);
                }
                if (80.0f < hgt && hgt < 180.0f) {
                    if (obj->kind == 17)
                        flags[1].w |= 0x800000;
                    else
                        flags[1].w |= 0x400000;
                }
                if (CheckPureWallAttribute(self, 0x2000) && 80.0f < wallh && wallh < 180.0f)
                    flags[1].w |= 0x40;
            }
            if (dist < 50.0f) {
                if (!((int)(sub->flags20.ll >> 12) & 1) &&
                    obj->kind == 16) {
                    float rad = (self == boyGObj) ? 30.0f : 10.0f;

                    GetSofaPosition(self, obj);
                    debug_NMarker(sub->env.sofaPos, 0, 0xFF, 0, 100.0f);
                    if (_DistxzSqGV(prj, sub->env.sofaPos) < rad * rad) {
                        flags[1].w |= 0x20;
                        env->sofaObj.i = (ICO_WORD)obj;
                    }
                }
            }
    if (self == boyGObj && dist < 50.0f) {
        if (obj->kind == 17 && !CheckPureWallAttribute(self, 0xB00)) {
            float p70[4];

            flags[2].w |= 0x20;
            env->boxObj = obj;
            if (CanHoldBox(obj) && GetBoxHoldPoint(p70, obj, self)) {
                flags[2].w |= 0x10;
                env->holdBoxObj = obj;
            }
        }
        if (obj->kind == 18 && CheckWallAttribute(self, 0x700)) {
            flags[2].w |= 0x40;
            env->barObj = obj;
        }
        if (obj->kind == 23 && CheckPureWallAttribute(self, 0x500)) {
            flags[2].w |= 0x80;
            env->pullObj = obj;
            env->pullParent = parent;
            pullPosition(env->pullPos, self, obj, 5.0f);
        }
        if (obj->kind == 22 && CheckWallAttribute(self, 0x500) &&
            CanFloorLeverPull(obj)) {
            flags[2].w |= 0x100;
            env->pullObj = obj;
            pullPosition(env->pullPos, self, obj, 45.0f);
            {
                float p70[4];

                sceVu0ScaleVector(p70, env->wallOrient, -10.0f);
                _ApplyRyGV(p70, 1.5707964f);
                sceVu0AddVector(env->pullPos, env->pullPos, p70);
            }
        }
        if (obj->kind == 24 && CheckWallAttribute(self, 0x600) &&
            CanWallLeverPull(obj)) {
            flags[2].w |= 0x200;
            env->pullObj = obj;
            pullPosition(env->pullPos, self, obj, 30.0f);
        }
        if (obj->kind == 25 && CheckWallAttribute(self, 0x600) &&
            CanWallLeverPull(obj)) {
            flags[2].w |= 0x400;
            env->pullObj = obj;
            pullPosition(env->pullPos, self, obj, 30.0f);
        }
    }
    if (dist < 200.0f) {
        int b = (dist < 40.0f) ? 1 : 0;

        if (!((stage_no == PAL_JPNKORCNCHN(86, 84) || stage_no == 3 || stage_no == 46) && ((struct GObj *)self)->kind == 4) &&
            CheckPureWallAttribute(self, 0x400)) {
            flags[2].bit.b24 = b;
            flags[2].w |= 0x800000;
            env->edgeOrient[0] = env->wallOrient[0];
            env->edgeOrient[1] = env->wallOrient[1];
            env->edgeOrient[2] = env->wallOrient[2];
            collisCenterOwn(env->edgePos, self, 0);
            {
                float p70[4];

                sceVu0ScaleVector(p70, env->wallOrient, 30.0f);
                sceVu0AddVector(env->edgePos, env->edgePos, p70);
            }
            env->edgePos[3] = 1.0f;
        }
        if (CheckPureWallAttribute(self, 0xC000)) {
            flags[2].bit.b18 = b;
            flags[2].w |= 0x20000;
        }
    }
    switch (((int)(&motionKind[GOBJ_SUB(self)->ctrl.motion])->modeBits.word << 6) >> 30) {
    default:
        kd = 60.0f;
        break;
    case -1:
        if (CheckWallAttributeEdegWall(self)) {
            kd = 30.0f;
        } else {
            kd = GetCorrectDistance(wallDeg, motionKind[GOBJ_SUB(self)->ctrl.motion].clipRadius + 2.0f);
        }
        kd = (kd < 0.0f) ? 0.0f : ((30.0f < kd) ? 30.0f : kd);
        break;
    case 1:
        kd = 150.0f;
        break;
    }
    if (dist < kd) {
        int c130 = (130.0f <= hgt && hgt < 170.0f);
        char c60a = (60.0f < hgt && hgt < 100.0f);
        int c60b = (60.0f < hgt && hgt < 150.0f);
        int c60c = (60.0f < hgt && hgt < 230.0f);

        if (self == girlGObj)
            c60a = (60.0f < hgt && hgt < 130.0f);
        if (CheckWallAttribute(self, 0xB000))
            flags[2].bit.b15 = c60b;
        else if (CheckWallAttribute(self, 0xE000))
            flags[2].bit.b16 = c60b;
        else if (CheckWallAttribute(self, 0xD000))
            flags[2].bit.b20 = c60b;
        else if (CheckWallAttributeEdegWall(self)) {
            flags[2].bit.b21 = c60b;
            if (((unsigned int)flags[2].w >> 21) & 1) {
                if (ditchProbe(self, hgt) == 0)
                    flags[2].w &= ~0x200000;
            }
        }
        else if (CheckWallAttribute(self, 0x3000))
            flags[2].bit.b22 = c60b;
        else if (GOBJ_SUB(self)->root.cliffFloor) {
            flags[2].bit.b14 = c60a;
            flags[2].bit.b13 = c130;
            if (debug_no_breast_hang)
                flags[2].bit.b14 = 0;
            if (self == boyGObj && obj->kind == 44)
                flags[2].bit.b13 = c60c;
        }
    }
    if (dist < 50.0f && absRotyFromBack(orient, env->wallOrient) < 40 &&
        (self == boyGObj || self == girlGObj || (130.0f < hgt && obj->kind != 16)))
        ((Act *)sub)->wish2.ll |= 8;
    if (((int)(((Act *)sub)->wish2.ll >> 3) & 1) && 65.0f < PosOrFar(hgt) &&
        (float)wallDeg < 30.0f)
        ((Act *)sub)->wish0.ll |= (1ULL << 42);
    if (dist < 60.0f) {
        int e = ((float)wallDeg < 30.0f) ? 1 : 0;

        if (obj->kind == 54) {
            if (!QueenBarrierInqBreakable())
                ((Act *)sub)->wish0.ll |= (1ULL << 63);
        } else
            ((Act *)sub)->wish0.ll |= (1ULL << 62);
        if (230.0f < PosOrFar(hgt) && !CheckWallAttribute(self, 0x400) &&
            !CheckWallAttribute(self, 0x8000) && obj->kind != 44 &&
            obj->kind != 54) {
            if (e) {
                if (CheckWallAttribute(self, 0xE000))
                    ((Act *)sub)->wish1.ll |= 1;
                else
                    ((Act *)sub)->wish1.ll |= 2;
            }
        }
    }
    if (((struct GObj *)self)->kind == 4 && GOBJ_ACT(self)->enemy->liftKind == 3 &&
        dist < 180.0f && GOBJ_SUB(self)->root.cliffFloor) {
        if (40.0f <= hgt && hgt < 300.0f)
            flags[1].w |= 0x8000000;
        else if (300.0f <= hgt && hgt < 500.0f)
            flags[1].w |= 0x10000000;
        else if (500.0f <= hgt && hgt < 700.0f)
            flags[1].w |= 0x20000000;
    }
        }
    }
    if (hh != 3.40282347e+38f /* FLT_MAX */ && GOBJ_SUB(self)->ctrl.cliffEdge && v1DC) {
        float rr;
        int r;

        GetOrientOfCliffOfGObj(env->cliffOrient, self);
        env->cliffOrient[3] = 1.0f;
        r = absRotyFromScaled(test_CURRENTORIENT(self), env->cliffOrient, 1.0f);
        if (self == boyGObj && girlGObj != 0) {
            float p60[4];

            p60[0] = test_CURRENTROOT((girlGObj))[0];
            p60[1] = test_CURRENTROOT((girlGObj))[1];
            p60[2] = test_CURRENTROOT((girlGObj))[2];
            if (_DistSqGV(pos, p60) < stageData[stage_no].ledgeRange * stageData[stage_no].ledgeRange) {
                float p70[4][4];
                float pB0[4], pC0[4];

                sceVu0SubVector(pB0, p60, pos);
                GetMatrixDirectionToZ(p70[0], env->cliffOrient);
                pB0[3] = 0.0f;
                sceVu0ApplyMatrix(pC0, p70, pB0);
                if (0.0f < pC0[2])
                    v1E4 = 1;
                if (stage_no == 16)
                    v1E4 = 1;
            }
        }
        if (self == boyGObj && hh < 80.0f && girlGObj != 0 &&
            171 <= _AbsRotyGV(test_CURRENTORIENT((girlGObj)), env->cliffOrient)) {
            if (GOBJ_ACT(girlGObj)->actMode == 0x1D &&
                _DistSqGV(pos, test_CURRENTROOT((girlGObj))) < 14400.0f)
                flags[0].w |= 0x4000000;
            if (GOBJ_ACT(girlGObj)->actMode == 0x1C &&
                _DistSqGV(pos, test_CURRENTROOT((girlGObj))) < 40000.0f)
                flags[0].w |= 0x2000000;
        }
        if (hh < 20.0f && 45 < r) {
            if ((int)(sub->flags20.ll >> 42) & 1) {
                SetMotionDirection(self, env->cliffOrient);
                sub->flags20.ll &= ~(1ULL << 42);
            }
        }
        if (girlControlMode != 0 && stage_no == 26 && 3000.0f < pos[2])
            v1E8 = 1;
        if ((v1E8 ? hh < 35.0f : hh < 50.0f) && self == girlGObj && boyGObj != 0 &&
            GOBJ_ACT(boyGObj)->actMode == 0x58) {
            float p60[4];

            rr = 400.0f;
            p60[0] = test_CURRENTROOT(boyGObj)[0];
            p60[1] = test_CURRENTROOT(boyGObj)[1];
            p60[2] = test_CURRENTROOT(boyGObj)[2];
            if (_ACTCharStatus_Check(boyGObj, 0x1D))
                rr = 300.0f;
            if (stage_no == 26 && 3000.0f < pos[2] &&
                150.0f < (pos[0] < 0.0f ? -pos[0] : pos[0]))
                rr = 0.0f;
            if (_DistSqGV(p60, pos) < rr * rr &&
                _FrontGV(p60, pos, test_CURRENTORIENT(self), 45)) {
                _OrientXZGV(GOBJ_WORK(self)->boyOrient, p60, pos);
                flags[0].w |= 0x800;
            }
        }
        if (sub->actMode == 0x29) {
            if (900.0f < f26)
                flags[1].w |= 0x180;
            else
                flags[1].w |= 0x200;
        }
        if (hh < k && 40.0f <= f26)
            sub->flags18.ll |= (1ULL << 61);
        if (hh < 300.0f && 100.0f <= f26) {
            flags[0].w |= 8;
            env->cliffHeight = hh;
        }
        switch ((unsigned int)sub->actMode) {
        case 2:
            if (hh < 20.0f && 180.0f < f26) {
                if (self == boyGObj && 900.0f < f26)
                    flags[3].bit.b1 = v1E0;
                else if (self == boyGObj)
                    flags[3].bit.b2 = v1E0;
                else
                    flags[3].bit.b1 = v1E0;
                if (1000.0f < f26)
                    flags[3].w |= 1;
                {
                    float p60[4], p70[4];

                    p60[0] = ((float *)orient)[0];
                    p60[1] = ((float *)orient)[1];
                    p60[2] = ((float *)orient)[2];
                    sceVu0ScaleVector(p60, p60, hh);
                    GetRootPosition(p70, self);
                    sceVu0AddVector(env->cliffEdgePos, p70, p60);
                    if (5.0f < hh && CheckFloorAttribute(self, 0xF000) && 20.0f < (float)r) {
                        float d = (15.0f - hh) * 5.0f / 15.0f;
                        float s;
                        float p80[4], p90[4];

                        s = (d < 0.0f) ? 0.0f : ((5.0f < d) ? 5.0f : d);
                        sceVu0ScaleVector(p90, env->cliffOrient, -s);
                        sceVu0AddVector(p80, test_CURRENTROOT(self), p90);
                        env->cliffBackPos[0] = p80[0];
                        env->cliffBackPos[1] = p80[1];
                        env->cliffBackPos[2] = p80[2];
                        flags[3].w |= 0x4000;
                        flags[3].w &= ~2;
                        flags[3].w &= ~4;
                    }
                }
            }
            break;
        case 116:
            if (hh < 20.0f && 1000.0f < f26)
                flags[2].w |= 0x80000000;
            break;
        /* two identical arms */
        case 1:
            if (hh < 40.0f && 1000.0f < f26)
                flags[2].w |= 0x80000000;
            break;
        case 42:
        case 15:
            if (hh < 40.0f && 1000.0f < f26)
                flags[2].w |= 0x80000000;
            break;
        case 3:
            if (hh < 40.0f && 1000.0f < f26) {
                flags[3].bit.b1 = v1E0;
                flags[2].w |= 0x80000000;
                {
                    float p60[4], p70[4];

                    p60[0] = ((float *)orient)[0];
                    p60[1] = ((float *)orient)[1];
                    p60[2] = ((float *)orient)[2];
                    sceVu0ScaleVector(p60, p60, hh + 10.0f);
                    GetRootPosition(p70, self);
                    sceVu0AddVector(env->cliffEdgePos, p70, p60);
                    if (5.0f < hh && CheckFloorAttribute(self, 0xF000) && 20.0f < (float)r) {
                        float d = (25.0f - hh) * 5.0f / 25.0f;
                        float s;
                        float p80[4], p90[4];

                        s = (d < 0.0f) ? 0.0f : ((5.0f < d) ? 5.0f : d);
                        sceVu0ScaleVector(p90, env->cliffOrient, -s);
                        sceVu0AddVector(p80, test_CURRENTROOT(self), p90);
                        env->cliffBackPos[0] = p80[0];
                        env->cliffBackPos[1] = p80[1];
                        env->cliffBackPos[2] = p80[2];
                        flags[3].w |= 0x4000;
                        flags[3].w &= ~2;
                        flags[2].w &= 0x7FFFFFFF;
                    }
                }
            }
            break;
        }
        if (ACTGame_FLAG_TETSUNAGI() && hh < 40.0f && 1000.0f < f26) {
            env->cliffContact = *(MotOriReq *)&GOBJ_SUB(self)->root.wall;
            flags[0].w |= 0x8000000;
        }
        if (hh < 40.0f) {
            if (!((stage_no == PAL_JPNKORCNCHN(86, 84) || stage_no == 3 || stage_no == 46) && ((struct GObj *)self)->kind == 4) &&
                CheckPureCliffAttribute(self, 0x400) && 60.0f < f26) {
                env->edgeOrient[0] = env->cliffOrient[0];
                env->edgeOrient[1] = env->cliffOrient[1];
                env->edgeOrient[2] = env->cliffOrient[2];
                flags[2].w |= 0x2000000;
                if (hh < 10.0f && absRotyFromScaled(ori, env->cliffOrient, 1.0f) < 60)
                    flags[2].w |= 0x4000000;
                collisCenterOwn(env->edgePos, self, 1);
                env->edgePos[3] = 1.0f;
            }
            if (CheckPureCliffAttribute(self, 0xC000))
                flags[2].w |= 0x80000;
        }
        if (hh < 25.0f && v1E0 &&
            !(girlGObj != 0 && GOBJ_ACT(girlGObj)->actMode == 0x6F &&
              GOBJ_ACT(girlGObj)->carrier == self)) {
            if (f26 < 55.0f)
                sub->wish1.ll |= (1ULL << 24);
            else if (f26 < 105.0f)
                sub->wish1.ll |= (1ULL << 25);
            else if (f26 < 205.0f)
                sub->wish1.ll |= (1ULL << 26);
        }
        {
        float p60[4], p70[4], p80[4], p90[4], pA0[4], pB0[4];
        float pC0[4][4];
        float p100[4], p110[4], p120[4], p130[4], p140[4], p150[4], p160[4], p170[4];
        float p180[4], p190[4], p1A0[4];
        int sel;
        int v200;
        int v204;
        int v208;
        float lim;
        float hdif;

        if (self == boyGObj && girlGObj != 0 &&
            GOBJ_ACT(girlGObj)->actMode != 0x26 && hh < 200.0f &&
            !ACTGame_FLAG_TETSUNAGI() && !CheckPureCliffAttribute(self, 0x7000) &&
            !CheckPureCliffAttribute(self, 0x400) &&
            _AbsRotyGV(env->cliffOrient, ori) < 60) {
            v200 = 1;
            hdif = -GetHeightOfFieldPlaneDifference(boyGObj, girlGObj);
            if (!(hh < 60.0f))
                v200 = 0;
            v204 = 1;
            sel = 0;
            lim = 3.40282347e+38f /* FLT_MAX */;
            GetRootPosition(p60, boyGObj);
            GetRootPosition(p70, girlGObj);
            if (f26 < 55.0f) {
            } else if (f26 < 155.0f) {
                lim = 80.0f;
                sel = 100;
            } else if (f26 < 255.0f) {
                lim = 160.0f;
                sel = 200;
            } else if (f26 < 355.0f) {
                sel = 300;
                lim = 160.0f;
            } else if (f26 < 455.0f) {
                lim = 160.0f;
                sel = 300;
            }
            if (girlGObj != 0 && boyGObj != 0 &&
                test_CURRENTROOT((girlGObj))[1] >
                    test_CURRENTROOT(boyGObj)[1] + 800.0f)
                v204 = 0;
            if (stage_no == 7) {
                GetRootProjectionPosOfGObj(p80, girlGObj);
                if (sel == 200) {
                    if (!(180.0f < p80[1] - prj[1]))
                        v204 = 0;
                    if (prj[0] * p80[0] < 0.0f)
                        v204 = 0;
                }
            }
            if (((int)(GOBJ_ACT(boyGObj)->flags20.ll >> 43) &
                 1) &&
                1600.0f < pos[1] && 200 <= sel)
                sel = 0;
            v208 = (sel < 200);
            if (!v208) {
                pA0[0] = prj[0];
                pA0[1] = prj[1];
                pA0[2] = prj[2];
                sceVu0ScaleVector(p90, env->cliffOrient, hh + 50.0f);
                sceVu0AddVector(pB0, pA0, p90);
                pB0[1] = pB0[1] + f26;
                GetMatrixDirectionToZ(pC0[0], env->cliffOrient);
                for (o = isysGObjSearchFromObjKindID_begin(0x11); o != 0;
                     o = isysGObjSearchFromObjKindID_next(o)) {
                    if (o->active && IsThisBoxTruck(o) != 7) {
                        p100[0] = test_CURRENTROOT(o)[0];
                        p100[1] = test_CURRENTROOT(o)[1];
                        p100[2] = test_CURRENTROOT(o)[2];
                        if (_DistxzSqGV(pB0, p100) < 10000.0f &&
                            !(100.0f < ((pB0[1] - p100[1]) < 0.0f ? -(pB0[1] - p100[1])
                                                                  : (pB0[1] - p100[1])))) {
                            sceVu0SubVector(p110, pos, p100);
                            p110[1] = 0.0f;
                            p110[3] = 0.0f;
                            sceVu0ApplyMatrix(p120, pC0, p110);
                            if (!v208) {
                                BOX_SIDE(-70.0f, -60.0f, 40.0f, -1.5707964f, sel == 200 && 200.0f < BOX_DY, 300)
                                else BOX_SIDE(-60.0f, -40.0f, 20.0f, 1.5707964f, sel == 300 && BOX_DY < 300.0f, 200)
                                else BOX_SIDE(40.0f, 60.0f, 35.0f, -1.5707964f, sel == 300 && BOX_DY < 300.0f, 200)
                                else BOX_SIDE(60.0f, 80.0f, 40.0f, 1.5707964f, sel == 200 && 200.0f < BOX_DY, 300)
                            } else if (p120[0] < -30.0f || 40.0f < p120[0]) {
                                v204 = 0;
                                break;
                            }
                        }
                    }
                }
            }
            if (v1E4 == 0)
                v204 = 0;
            if (sel != 0 && lim < hdif && v204) {
                GetRootPosition(p140, self);
                sceVu0ScaleVector(p130, env->cliffOrient, hh);
                sceVu0AddVector(env->cliffStepPos, p140, p130);
                if (GOBJ_WORK(self)->boxSideSet)
                    sceVu0AddVector(env->cliffStepPos,
                                    GOBJ_WORK(self)->boxSidePos, p130);
                GetRootPosition(p160, self);
                sceVu0ScaleVector(p150, env->cliffOrient, hh - 30.0f);
                sceVu0AddVector((float *)GOBJ_WORK(self)->effRec[0].pos, p160, p150);
                ((float *)GOBJ_WORK(self)->effRec[0].dir)[0] = env->cliffOrient[0];
                ((float *)GOBJ_WORK(self)->effRec[0].dir)[1] = env->cliffOrient[1];
                ((float *)GOBJ_WORK(self)->effRec[0].dir)[2] = env->cliffOrient[2];
                GOBJ_WORK(self)->effRec[0].power = 30.0f;
                GOBJ_WORK(self)->effRec[0].frames = 20;
                GOBJ_WORK(self)->effRec[0].kind = 0;
                sub->wish1.ll |= 4;
                if (v200) {
                    env->cliffSel = sel;
                    switch (sel) {
                    case 100:
                        sub->wish2.ll |= 0x80;
                        break;
                    case 200:
                        sub->wish2.ll |= 0x100;
                        break;
                    case 300:
                        sub->wish2.ll |= 0x200;
                        break;
                    default:
                        debug_assert("src/act-env.c", LN(2633, 2623, 2623, 2633, 2633, 2633, 2623, 2623));
                        __assert("src/act-env.c", LN(2633, 2623, 2623, 2633, 2633, 2633, 2623, 2623), "0");
                        break;
                    }
                }
            }
        }
        if (girlGObj != 0 && self == boyGObj && hh < 200.0f && 350.0f < f26 &&
            v1E4 && !ACTGame_FLAG_TETSUNAGI() &&
            !(_DistSqGV(test_CURRENTROOT(boyGObj), test_CURRENTROOT((girlGObj))) <
              10000.0f) &&
            !(girlGObj != 0 && boyGObj != 0 &&
              test_CURRENTROOT((girlGObj))[1] >
                  test_CURRENTROOT(boyGObj)[1] + 800.0f) &&
            (GOBJ_ACT(girlGObj)->actMode == 4 ||
             !(_DistxzSqGV(test_CURRENTROOT(boyGObj), test_CURRENTROOT((girlGObj))) <
               (hh + 100.0f) * (hh + 100.0f))) &&
            !(_DistxzSqGV(test_CURRENTROOT(boyGObj), test_CURRENTROOT((girlGObj))) < 40000.0f &&
              300.0f < GetHeightOfFieldPlaneDifference(girlGObj, boyGObj))) {
            _OrientXZGV(p130, test_CURRENTROOT((girlGObj)), test_CURRENTROOT(boyGObj));
            if (_AbsRotyGV(p130, env->cliffOrient) < 80) {
                float *tbl;
                float range;
                int sofa = 0;
                int carry = 0;
                int i;

                getDitchDistTbl(&tbl, &range, &sofa, p160, p170, &carry);
                for (i = 0; 0.0f <= tbl[i]; i++) {
                    if (GetDitchPosition(p140, pos, env->cliffOrient, hh, tbl[i],
                                         range)) {
                        sceVu0ScaleVector(p150, env->cliffOrient, -1.0f);
                        if (sofa) {
                            p140[0] = p160[0];
                            p140[1] = p160[1];
                            p140[2] = p160[2];
                            p150[0] = p170[0];
                            p150[1] = p170[1];
                            p150[2] = p170[2];
                        }
                        if (hh < 60.0f) {
                            sub->env.ditchCarry = carry;
                            env->ditchPos[0] = p140[0];
                            env->ditchPos[1] = p140[1];
                            env->ditchPos[2] = p140[2];
                            env->ditchDir[0] = p150[0];
                            env->ditchDir[1] = p150[1];
                            env->ditchDir[2] = p150[2];
                            sub->wish2.ll |= 0x2000;
                        } else {
                            sceVu0ScaleVector(p180, env->cliffOrient, hh - 30.0f);
                            sceVu0AddVector((float *)GOBJ_WORK(self)->effRec[2].pos, pos,
                                            p180);
                            ((float *)GOBJ_WORK(self)->effRec[2].dir)[0] =
                                env->cliffOrient[0];
                            ((float *)GOBJ_WORK(self)->effRec[2].dir)[1] =
                                env->cliffOrient[1];
                            ((float *)GOBJ_WORK(self)->effRec[2].dir)[2] =
                                env->cliffOrient[2];
                            GOBJ_WORK(self)->effRec[2].power = 30.0f;
                            GOBJ_WORK(self)->effRec[2].frames = 20;
                            GOBJ_WORK(self)->effRec[2].kind = 0;
                            sub->wish1.ll |= 0x10;
                        }
                        break;
                    }
                }
            }
        }
        if (flags[2].w < 0 ? hh < 40.0f : hh < 30.0f) {
            GObj *found = 0;

            p140[0] = env->cliffOrient[0];
            p140[1] = env->cliffOrient[1];
            p140[2] = env->cliffOrient[2];
            _ApplyRyGV(p140, 1.5707964f);
            for (o = isysGObjSearchFromObjKindID_begin(0x15); o != 0;
                 o = isysGObjSearchFromObjKindID_next(o)) {
                if (o->active) {
                    float d;

                    if (CheckChainClimbablePos(o)) {
                        GetChainClimbOrient(p170, o);
                        if (46 <= _AbsRotyGV(p170, env->cliffOrient))
                            continue;
                    }
                    GetRootPosition(p160, o);
                    sceVu0SubVector(p150, p160, prj);
                    d = sceVu0InnerProduct(p150, p140);
                    if (_DistxzSqGV(prj, p160) < 4900.0f &&
                        ((prj[1] - p160[1]) < 0.0f ? -(prj[1] - p160[1])
                                                   : (prj[1] - p160[1])) < 70.0f &&
                        (d < 0.0f ? -d : d) < 100.0f) {
                        found = o;
                        break;
                    }
                }
            }
            if (v1EC != 0) {
                sceVu0SubVector(p180, test_CURRENTROOT(v1EC), pos);
                p180[1] = 0.0f;
                if (0.0f < sceVu0InnerProduct(p180, env->cliffOrient))
                    found = v1EC;
            }
            if (found != 0) {
                sub->wish1.ll |= (1ULL << 62);
                env->frontObj = found;
                p1A0[0] = test_CURRENTROOT(found)[0];
                p1A0[1] = test_CURRENTROOT(found)[1];
                p1A0[2] = test_CURRENTROOT(found)[2];
                sceVu0ScaleVector(p190, env->cliffOrient, -20.0f);
                GOBJ_ACT(self)->enemy->frontPosX = p1A0[0];
                GOBJ_ACT(self)->enemy->frontPosY = p1A0[1];
                GOBJ_ACT(self)->enemy->frontPosZ = p1A0[2];
                sceVu0AddVector((float *)&GOBJ_ACT(self)->enemy->ropeCliffX, p1A0, p190);
                GOBJ_ACT(self)->enemy->ropeCliffY = pos[1];
            }
        }
        }
    }
    CheckFloorAttribute(self, 0x200);
    if (self == girlGObj && sub->actMode == 0x45) {
        float hd = -GetHeightOfFieldPlaneDifference(boyGObj, self);

        if (((int)(((Act *)sub)->wish1.ll >> 18) & 1) && 5.0f < hd) {
            ((Act *)sub)->wish2.ll |= 0x40;
            ((Act *)sub)->wish2.ll |= 0x400;
        }
        if (((int)(((Act *)sub)->wish1.ll >> 19) & 1) && 60.0f < hd) {
            if (dist < 40.0f)
                sub->flags20.ll |= (1ULL << 36);
            if (GOBJ_ACT(boyGObj)->actMode == 0x37)
                ((Act *)sub)->wish2.ll |= 0x800;
            ((Act *)sub)->wish2.ll |= 0x1000;
        }
        if (((int)(((Act *)sub)->wish1.ll >> 20) & 1) && 195.0f < hd)
            envDebugPrint();
    }
    /* the loop cursor starts at the actor */
    o = self;
    if (girlGObj != 0) {
        sub->wish0.ll |= (1ULL << 47);
        sub->wish0.ll |= (1ULL << 48);
    }
    if (sub->heldItem.p != 0)
        sub->wish1.ll |= (1ULL << 44);
    if (self == boyGObj && sub->actMode != 14) {
        GObj *w;

        if (sub->weapon != 0)
            w = CheckSwapableWeapon(sub->weapon, 150.0f);
        else
            w = CheckSwapableWeapon(self, 150.0f);
        if (w != 0) {
            float p60[4], p70[4];

            env->swapWeapon = w;
            sub->wish0.ll |= (1ULL << 55);
            p60[0] = test_CURRENTROOT(w)[0];
            p60[1] = test_CURRENTROOT(w)[1];
            p60[2] = test_CURRENTROOT(w)[2];
            _OrientXZGV(p70, p60, pos);
            if ((_AbsRotyGV(p70, orient) < 45 && _DistxzSqGV(p60, pos) < 6400.0f) ||
                (45 <= _AbsRotyGV(p70, orient) && _DistxzSqGV(p60, pos) < 900.0f)) {
                sub->wish0.ll |= (1ULL << 54);
                env->swapWeapon = w;
            }
        }
    }
    if ((unsigned int)sub->actMode < 0x3B) {
        if (0x39 <= (unsigned int)sub->actMode) {
        float c0, c4, c8;

        GetChainPendulum(sub->chain, &c0, &c4, &c8);
        if (0.0f < c0)
            ((Act *)sub)->wish1.ll |= (1ULL << 60);
        else
            ((Act *)sub)->wish1.ll |= (1ULL << 61);
        }
    }
    if (self == boyGObj && girlGObj != 0 &&
        GOBJ_ACT(girlGObj)->actMode == 0x6F) {
        GObj *h = GOBJ_ACT(girlGObj)->carrier;

        if (GOBJ_ACT(h)->actMode == 0x67 && GetMotionFrameFlag1(h)) {
            float p60[4], p70[4];

            if (_ACTGame_SearchGObj(self, (girlGObj), 200.0f, 400.0f, 0x78, p60)) {
                GObj *n = ACTGame_GetNearestGObj(test_CURRENTROOT(h), 0x21);

                p70[0] = test_CURRENTROOT(n)[0];
                p70[1] = test_CURRENTROOT(n)[1];
                p70[2] = test_CURRENTROOT(n)[2];
                if (_DistxzSqGV(pos, p70) < 22500.0f &&
                    ((prj[1] - p70[1]) < 0.0f ? -(prj[1] - p70[1]) : (prj[1] - p70[1])) <
                        50.0f) {
                    sub->wish0.ll |= (1ULL << 56);
                    GOBJ_ACT(self)->enemy->rescueObj = n;
                }
            }
        }
    }
    if (CheckFloorAttribute(self, 0x800) || CheckFloorAttribute(self, 0x900))
        ((Act *)sub)->wish1.ll |= (1ULL << 15);
    if (CheckFloorAttribute(self, 0x800000)) {
        float p60[4];

        sceVu0Normalize(p60,(char *)&GOBJ_SUB(self)->root.plane);
        GOBJ_ACT(self)->enemy->slipDirX = p60[0];
        GOBJ_ACT(self)->enemy->slipDirY = p60[1];
        GOBJ_ACT(self)->enemy->slipDirZ = p60[2];
        if (0.0f < sceVu0InnerProduct(test_CURRENTORIENT(self), p60)) {
            sub->wish1.ll |= (1ULL << 16);
            GOBJ_ACT(self)->enemy->slipFront = 0;
        } else {
            sub->wish1.ll |= (1ULL << 17);
            GOBJ_ACT(self)->enemy->slipFront = 1;
        }
    }
    if (CheckFloorAttribute(self, 0x50)) {
        sub->wish1.ll |= 0x1000;
        if (GOBJ_SUB(self)->ctrl.waterDepth > (self == boyGObj ? 110.0f : 135.0f)) {
            ((Act *)sub)->wish1.ll |= 0x2000;
            debug_StdPrintfDummy("enter water\n");
        }
        if (GOBJ_SUB(self)->ctrl.waterDepth < (self == boyGObj ? 105.0f : 130.0f)) {
            ((Act *)sub)->wish1.ll |= 0x4000;
            debug_StdPrintfDummy("exit water\n");
        }
    }
    if (self == boyGObj) {
        float p70[4];
        GObj *t30 = 0;
        GObj *t19 = 0;
        GObj *t23 = 0;
        GObj *c;
        ICO_WORD_PTR(GObj *) x;
        int n;
        float rad;
        MotionDef *row = &motionKind[GOBJ_SUB(self)->ctrl.motion];

        rad = ((row->modeBits.word >> 19) & 7) ? 100.0f : 90.0f;
        c = CheckTorchChainReaction(self, 200.0f);
        if (c != 0) {
            GetRootPosition(p70, c);
            if (_DistxzSqGV(prj, p70) < rad * rad && p70[1] < prj[1] &&
                _FrontGV(p70, prj, test_CURRENTORIENT(self), 45)) {
                if (((p70[1] - prj[1]) < 0.0f ? -(p70[1] - prj[1]) : (p70[1] - prj[1])) <
                        200.0f &&
                    p70[1] < prj[1]) {
                    _OrientXZGV(env->torchOrient, p70, prj);
                    t23 = c;
                    t30 = t23;
                }
            }
        }
        c = CheckTorchChainReactionReverse(self, 200.0f);
        if (c != 0) {
            int skip = (GOBJ_SUB(c)->parent.obj != 0 && GOBJ_SUB(c)->parent.obj->kind == 0x13);

            GetRootPosition(p70, c);
            if (!skip && _DistxzSqGV(prj, p70) < 12100.0f && p70[1] < prj[1] &&
                _FrontGV(p70, prj, test_CURRENTORIENT(self), 45)) {
                if (((p70[1] - prj[1]) < 0.0f ? -(p70[1] - prj[1]) : (p70[1] - prj[1])) <
                        200.0f &&
                    p70[1] < prj[1]) {
                    _OrientXZGV(env->torchRevOrient, p70, prj);
                    t19 = c;
                    env->torchRevObj = t19;
                }
            }
        }
        if (!ACTGame_NoWeapon(self)) {
            x = ACTGame_isWeaponEnableCatchfire(sub->weapon);
            if (x != 0) {
                if (!IsTorchLightOn((GObj *)x)) {
                    if (t30 != 0)
                        ((Act *)sub)->wish1.ll |= (1ULL << 33);
                } else {
                    if (t19 != 0)
                        ((Act *)sub)->wish1.ll |= (1ULL << 35);
                }
            }
        }
        if (sub->heldItem.p != 0) {
            GObj *b = GetBombTorchGObj(sub->heldItem.p);

            if (t23 != 0 && b != 0 && !IsTorchLightOn(b)) {
                env->bombObj = b;
                sub->wish1.ll |= (1ULL << 34);
            }
        }
        n = 0;
        if (GOBJ_SUB(self)->ctrl.upperWall) {
            if (GOBJ_SUB(self)->ctrl.upperWallDist < 50.0f)
                n = 1;
        }
        if (!n)
            sub->wish1.ll |= 0x400;
    }
    if (((unsigned int)flags[2].w >> 5) & 1) {
        ICO_RAW(int, *(char **)(ICO_RAW(char *, self, 0x164, ((struct GObj *)self)->act) + 0x680), 0x2C4, GOBJ_ACT(self)->enemy->holdObj) = (ICO_WORD_PTR(GObj *))obj;
        GetBoxHoldPoint(ICO_RAWP(float *, GOBJ_ACT(self)->enemy, 0x2D0, GOBJ_ACT(self)->enemy->holdPoint), obj, self);
    }
}

/* clang-format on */
