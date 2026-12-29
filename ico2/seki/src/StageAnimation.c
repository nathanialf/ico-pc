#include "DObj.h"
#include "debug.h"
#include "debug_exception.h"
#include "memory.h"
#include "gobj.h"
#include "gobj_dl.h"
#include "gobj_process.h"
#include "Basic.h"
#include "BgAnimation.h"
#include "StageAnimation.h"
#include "Light.h"
#include "Matrix.h"
#include "RegistPacket.h"
#include "quaternion.h"
#include "GsBase.h"
#include "main.h"
#include "gamesys.h"
#include <string.h>
#include <assert.h>

#ifdef ICO_RD

#include "DisplayP2O.h" /* the model name */
#include "rd.h"

/* PC port: the scene ledger (rd.h rd_note_game_hide, port/render/rd_ledger.h):
   a stage animation object the game has in the scene and does not draw this
   tick, its display flag off or its row not playing; a macro (no static:
   the layout rule) */
#define STAGE_HOST_HIDE(d, why) rd_note_game_hide((d)->model != 0 ? (d)->model->name : 0, (why))
#define STAGE_HOST_ROW_IDLE(e)                                                                     \
    do {                                                                                           \
        int k_;                                                                                    \
        for (k_ = 0; k_ < (e)->flags.b.count; k_++) {                                              \
            if ((e)->obj[k_] != 0 && (e)->obj[k_]->dobj != 0) {                                    \
                STAGE_HOST_HIDE((e)->obj[k_]->dobj, RD_GAME_HIDE_IDLE);                            \
            }                                                                                      \
        }                                                                                          \
    } while (0)
#else
#define STAGE_HOST_HIDE(d, why) ((void)0)
#define STAGE_HOST_ROW_IDLE(e) ((void)0)
#endif

typedef union { /* field names derived */
    int i;
    float f;
} AnimWord; /* derived name */

typedef union { /* field names derived */
    long long l;
    short h;
} PlayWord; /* derived name */

typedef struct { /* field names derived */
    char bytes[8];
} Blob8; /* derived name */

/* the animation record's packed word: its object count, node count, play
   count and mode, read as the shifted word */
typedef union { /* field names derived */
    int i;

    struct {
        int count : 10;
        int nodes : 10;
        int play : 10;
        int mode : 2;
    } b;
} StageFlags; /* derived name */

typedef struct AnimNode { /* field names derived */
    long long bits;       /* 0x00 */
    char pad08[12];
    struct AnimNode *next; /* 0x14 */
} AnimNode;                /* derived name */

/* The 0x290-byte animation record stageAnimTable holds: the kind, object and
   data tables, the three entry pointers and the packed count/mode word. */
typedef struct {          /* field names derived */
    short kind[64];       /* 0x000 */
    GObj *obj[64];        /* 0x080 */
    int *data[64];        /* 0x180 */
    StageAnimDef *entry1; /* 0x280 */
    BgaHeader *entry2;    /* 0x284 */
    char *entry3;         /* 0x288 */
    StageFlags flags;     /* 0x28C */
} StageAnim;              /* derived name */

/* The number of loaded animation records, the head of the play-node list,
   and the record table stage_Init fills, 87 records of 0x290 bytes. */
static int stageAnimCount; /* derived name */

static BgaPlayNode *bgaPlayList; /* derived name */

/* the number of play nodes stage_MakePlayBgAnimation has linked and
   stage_KillPlayBgAnimation has not yet freed */
static int bgaPlayCount; /* derived name */

/* the objects stage_PlayBgAnimation and stage_DispAnimation count in a
   frame, printed as "O:%d" and cleared at the end of stage_DispAnimation */
static int stageAnimObjCount; /* derived name */

static StageAnim stageAnimTable[87]; /* derived name */

#include "ios.h"
#include <stdio.h>

/* objAction's row as this file reads it: the two stage animations the
   object plays (typedef.h's OaRecB carries them as baseMode and anim2) */
typedef struct { /* field names derived */
    int anim[2]; /* 0x00 */
    char pad8[12];
} StgBgaSet; /* derived name */

extern StgBgaSet objAction[];
extern StageAnimDef stageTable[];

static void stage_MakeGObj_jun26(int *dat, int no)
{
    SObjSimpleSetting init = {{0.0f, 0.0f, 0.0f, 1.0f}, {0.0f}, {1.0f, 1.0f, 1.0f, 1.0f}};
    int i;
    GObj *g;
    Sub15C *d;
    int kind = dat[0];
    int aux = dat[1];
    StageAnim *e = &stageAnimTable[no];

    for (i = 0; i < e->flags.b.count; i++) {
        if (e->kind[i] == kind) {
            debug_StdPrintfDummy("Bga Object Already %d %d %d\n", kind, kind, no);
            return;
        }
    }
    g = isysGObjAdd(0, 0, 0);
    if (g == 0) {
        debug_StdPrintfDummy("stage_MakeGObj:can't alloc gobj %d\n", no);
        debug_assert(__FILE__, 404);
        __assert(__FILE__, 404, "0");
    }
    e->kind[e->flags.b.count] = kind;
    g->labelType = 1;
    g->labelId = 0;
    isysGObjKindTableAdd(g, aux);
    isysGObjProcAdd(g, 0, 1, 0x16);
    isysGObjProcAdd(g, 0, 1, 0x17);
    isysGObjProcAdd(g, 0, 1, 0x18);
    isysGObjLinkObjDL(g, 0, 0, 7, 0xFFFFFFFF);
    g->word24 = 0;
    e->obj[e->flags.b.count] = g;
    d = CSVSYSTEM_InitDObj(kind, &init);
    g->dobj = d;
    d->colPerNode = 1;
    e->data[e->flags.b.count] = dat;
    e->flags.b.count++;
    if (e->flags.b.count >= 64) {
        debug_Assert("Too much Stage Animation Objects.\n");
        debug_assert(__FILE__, 425);
        __assert(__FILE__, 425, "0");
    }
}

static void stage_MakeGObj(int *dat, int no)
{
    if (ICO_JUN26) {
        stage_MakeGObj_jun26(dat, no);
        return;
    }
    SObjSimpleSetting init = {{0.0f, 0.0f, 0.0f, 1.0f}, {0.0f}, {1.0f, 1.0f, 1.0f, 1.0f}};
    int i;
    GObj *g;
    Sub15C *d;
    int w;
    int kind = dat[0];
    int aux = dat[1];
    StageAnim *e = &stageAnimTable[no];

    for (i = 0; i < e->flags.b.count; i++) {
        if (e->kind[i] == kind) {
            debug_StdPrintfDummy("Bga Object Already %d %d %d\n", kind, kind, no);
            return;
        }
    }
    g = isysGObjAdd(0, 0, 0);
    if (g == 0) {
        debug_StdPrintfDummy("stage_MakeGObj:can't alloc gobj %d\n", no);
        debug_assert(__FILE__, LN(541, 525, 525, 501, 475, 475, 525, 525));
        __assert(__FILE__, LN(541, 525, 525, 501, 475, 475, 525, 525), "0");
    }
    e->kind[e->flags.b.count] = kind;
    g->labelType = 1;
    g->labelId = 0;
    isysGObjKindTableAdd(g, aux);
    isysGObjProcAdd(g, 0, 1, 0x16);
    isysGObjProcAdd(g, 0, 1, 0x17);
    isysGObjProcAdd(g, 0, 1, 0x18);
    isysGObjLinkObjDL(g, 0, 0, 7, 0xFFFFFFFF);
    g->word24 = 0;
    e->obj[e->flags.b.count] = g;
    d = CSVSYSTEM_InitDObj(kind, &init);
    g->dobj = d;
    d->colPerNode = 1;
    e->data[e->flags.b.count] = dat;
    w = (e->flags.i & ~0x3FF) | ((e->flags.b.count + 1) & 0x3FF);
    e->flags.i = w;
    if (((w << 22) >> 22) >= 64) {
        debug_Assert("Too much Stage Animation Objects.\n");
        debug_assert(__FILE__, LN(562, 546, 546, 522, 496, 496, 546, 546));
        __assert(__FILE__, LN(562, 546, 546, 522, 496, 496, 546, 546), "0");
    }
}

static void stage_ApplyData_jun26(char *name, char *data)
{
    const int *tbl[2] = {&stageData[stage_no].animLayoutFirst, &stageData[stage_no].labelTop};
    int m;
    int i;
    int j;
    int n;
    int id;
    GenGeo *rec;
    StgBgaSet *ent;
    StageAnimDef *obj;

    for (m = 0; m < 2; m++) {
        for (i = tbl[m][0]; i < tbl[m][1]; i++) {
            rec = &objLayout[i];
            n = rec->action;
            if (n != 0) {
                ent = &objAction[n];
                for (j = 0; j < 2; j++) {
                    id = ent->anim[j];
                    obj = &stageTable[id];
                    if (id != 763) {
                        if (strcmp(name, obj->path) == 0) {
                            if (strncmp(data, "BGA", 3) == 0) {
                                obj->data = bga_InitData(data);
                            } else {
                                obj->data = data;
                            }
                            return;
                        }
                    }
                }
            }
        }
    }
    debug_StdPrintfDummy("stage_ApplyData:Data is not registered. %s\n", name);
    debug_assert(__FILE__, 474);
    __assert(__FILE__, 474, "0");
}

void stage_ApplyData(char *name, char *data)
{
    if (ICO_JUN26) {
        stage_ApplyData_jun26(name, data);
        return;
    }
    const int *tbl[2] = {&stageData[stage_no].animLayoutFirst, &stageData[stage_no].labelTop};
    char buf[1024];
    int m;
    int i;
    int j;
    int n;
    int id;
    GenGeo *rec;
    StgBgaSet *ent;
    StageAnimDef *obj;

    for (m = 0; m < 2; m++) {
        for (i = tbl[m][0]; i < tbl[m][1]; i++) {
            rec = &objLayout[i];
            n = rec->action;
            if (n != 0) {
                ent = &objAction[n];
                for (j = 0; j < 2; j++) {
                    id = ent->anim[j];
                    obj = &stageTable[id];
                    if (id != PAL_JPNKORCNCHN_NTSC_AUG6JUN26(972, 949, 815, 814)) {
                        if (strcmp(name, obj->path) == 0) {
                            if (strncmp(data, "BGA", 3) == 0) {
                                obj->data = bga_InitData(data);
                            } else {
                                obj->data = data;
                            }
                            return;
                        }
                    }
                }
            }
        }
    }
    sprintf(buf, "stage_ApplyData:Data is not registered. \n\n%s\n", name);
    debug_assertMessage(__FILE__, LN(617, 601, 601, 577, 551, 551, 601, 601), buf);
    __assert(__FILE__, LN(617, 601, 601, 577, 551, 551, 601, 601), "e");
}

/* stage_Init reaches the table's records through a pointer */
#define STG ((StageAnim *)stageAnimTable) /* derived name */
/* an animated object's DObj, its 0x15C word read through AnimWord */
#define STG_SUB(o) (((GObj *)(o))->dobj)

/* The stage animation TTY trace, built only when DEBUG is defined; the
   retail build leaves the helper without a body. */
static __inline__ void stageAnimDebugHook(void) /* derived name */
{
#ifdef DEBUG
    scePrintf("stage anim %d\n", stageAnimCount);
#endif
}

static int stage_Init_ntsc(void)
{
    const StgObjDat *p = 0;
    const int *tbl[2] = {&stageData[stage_no].animLayoutFirst, &stageData[stage_no].labelTop};
    SObjSimpleSetting arg;
    int max = 0;
    int m;
    int i;
    int k;
    int t;
    int u;
    int n;
    int id;
    const StgObjDat *q;
    GenGeo *rec;
    ObjKindEnt *kind;
    StageAnimDef *obj;
    GObj *g;
    struct BgaDObjEnt *a;
    void *(*fn)(GObj *, void *);
    StageAnim *e;

    bga_InitBGA();
    for (i = 0; i < 82; i++) {
        for (k = 0; k < 64; k++) {
            STG[i].kind[k] = -1;
        }
    }
    stageAnimCount = 0;
    for (i = 0; i < 82; i++) {
        STG[i].flags.b.count = 0;
    }
    /* the DEBUG-build trace (see stageAnimDebugHook) */
    stageAnimDebugHook();
    bgaPlayList = 0;
    bga_ResetCamera();
    stageAnimDebugHook();
    for (m = 0; m < 2; m++) {
        stageAnimDebugHook();
        for (i = tbl[m][0]; i < tbl[m][1]; i++) {
            rec = &objLayout[i];
            n = rec->action;
            if (n != 0) {
                StgBgaSet *ent = &objAction[n];

                for (k = 0; k < 2; k++) {
                    id = ent->anim[k];
                    obj = &stageTable[id];
                    if (id != 815) {
                        if (strncmp(obj->data, "BGA", 3) == 0) {
                            /* the DEBUG-build trace */
                            stageAnimDebugHook();
                            STG[stageAnimCount].flags.i &= 0x3FFFFFFF;
                            stageAnimTable[stageAnimCount].entry2 = obj->data;
                            ((BgaHeader *)obj->data)->group = obj->group;
                            ((BgaHeader *)obj->data)->cut = obj->cut;
                            stageAnimTable[stageAnimCount].entry2->mode = -1;
                            stageAnimTable[stageAnimCount].entry1 = obj;
                            STG[stageAnimCount].flags.b.play = 0;
                            p = &objTableScene[obj->objFirst];
                            q = &objTableScene[obj->objLast];
                            for (; p != q; p++) {
                                stage_MakeGObj((int *)p, stageAnimCount);
                            }
                        } else {
                            /* the DEBUG-build trace */
                            stageAnimDebugHook();
                            STG[stageAnimCount].flags.i =
                                (STG[stageAnimCount].flags.i & 0x3FFFFFFF) | 0x40000000;
                            stageAnimTable[stageAnimCount].entry3 = obj->data;
                            stageAnimTable[stageAnimCount].entry1 = obj;
                        }
                        /* the DEBUG-build trace */
                        stageAnimDebugHook();
                        stageAnimCount++;
                        if (stageAnimCount >= 83) {
                            /* "stgBgas has %d, over MAX_ANIM_KIND %d" */
                            debug_StdPrintfDummy("stgBgas が%d有り MAX_ANIM_KIND %dを越えました\n",
                                                 stageAnimCount, 82);
                            /* "too many BgAnimation kinds in one stage" */
                            debug_StdPrintfDummy("1ステージ中の BgAnimation の種類が多すぎます\n");
                            debug_assert(__FILE__, 662);
                            __assert(__FILE__, 662, "0");
                        }
                    }
                }
            }
        }
    }
    for (i = 0; i < stageAnimCount; i++) {
        if (STG[i].flags.b.count >= 64) {
            /* "stgBgas has %d, over MAX_ANIM_GOBJ %d" */
            debug_StdPrintfDummy("stgBgas が%d有り MAX_ANIM_GOBJ %dを越えました\n",
                                 STG[i].flags.b.count, 64);
            debug_assert(__FILE__, 672);
            __assert(__FILE__, 672, "0");
        }
        max = max < STG[i].flags.b.count ? STG[i].flags.b.count : max;
    }
    debug_StdPrintfDummy("Max Bga = %d // Max DObj %d\n", stageAnimCount, max);
    if (p != 0) {
        e = stageAnimTable;
        for (i = 0; i < stageAnimCount; i++, e++) {
            if ((e->flags.i >> 30) == 1) {
                continue;
            }
            for (k = 0; k < e->flags.b.count; k++) {
                if (STG_SUB(e->obj[k]) != 0) {
                    STG_SUB(e->obj[k])->nodeNum = 0;
                }
            }
            k = 0;
            for (;;) {
                a = BGA_ROOT(e->entry2, k++);
                if (a == 0) {
                    break;
                }
                bga_ApplyDObject(a, e->obj, e->flags.b.count,
                                 0); /* PC port: the 2001 builds pass no table index */
            }
            e->flags.b.nodes = 0;
            for (k = 0; k < e->flags.b.count; k++) {
                if (STG_SUB(e->obj[k])->nodeMtx != 0) {
                    iosFree((void *)ICO_PHYS(STG_SUB(e->obj[k])->nodeMtx));
                }
                if (STG_SUB(e->obj[k])->nodeQuat != 0) {
                    iosFree((void *)ICO_PHYS(STG_SUB(e->obj[k])->nodeQuat));
                }
                STG_SUB(e->obj[k])->nodeMtx = 0;
                STG_SUB(e->obj[k])->nodeQuat = 0;
                STG_SUB(e->obj[k])->nodeMtx = (ICO_WORD)iosMallocDebug(
                    ios_partition_seki, STG_SUB(e->obj[k])->nodeNum << 6, __FILE__, 716);
                STG_SUB(e->obj[k])->nodeQuat = (ICO_WORD)iosMallocDebug(
                    ios_partition_seki, STG_SUB(e->obj[k])->nodeNum << 4, __FILE__, 716);
                /* the reallocation block's count line, as chain.c, boy.c and
                   box.c spell the same block, here passed the count field
                   itself: a store of the field to itself */
                STG_SUB(e->obj[k])->nodeNum = STG_SUB(e->obj[k])->nodeNum;
                if ((ICO_WORD)STG_SUB(e->obj[k])->nodes != 0) {
                    iosFree((void *)ICO_PHYS(ICO_ADDR(STG_SUB(e->obj[k])->nodes)));
                }
                STG_SUB(e->obj[k])->nodes = iosMallocDebug(
                    ios_partition_seki, STG_SUB(e->obj[k])->nodeNum * 80, __FILE__, 716);
                for (t = 0; t < STG_SUB(e->obj[k])->nodeNum; t++) {
                    STG_SUB(e->obj[k])->nodes[t].flags.ll &= ~1;
                    STG_SUB(e->obj[k])->nodes[t].flags.ll &= ~2;
                    STG_SUB(e->obj[k])->nodes[t].pos[0] = 0;
                    STG_SUB(e->obj[k])->nodes[t].pos[1] = 0;
                    STG_SUB(e->obj[k])->nodes[t].pos[2] = 0;
                    STG_SUB(e->obj[k])->nodes[t].pos[3] = 1.0f;
                    STG_SUB(e->obj[k])->nodes[t].flags.ll &= ~4;
                    STG_SUB(e->obj[k])->nodes[t].fade = 0;
                    STG_SUB(e->obj[k])->nodes[t].alpha = 1.0f;
                    *(short *)((char *)&STG_SUB(e->obj[k])->nodes[t] + 0x3A) = 0;
                    STG_SUB(e->obj[k])->nodes[t].scale[0] = 1.0f;
                    STG_SUB(e->obj[k])->nodes[t].scale[1] = 1.0f;
                    STG_SUB(e->obj[k])->nodes[t].scale[2] = 1.0f;
                }
                STG_SUB(e->obj[k])->dispType = 2;
                e->flags.i = (e->flags.i & 0xFFF003FF) |
                             ((e->flags.b.nodes + STG_SUB(e->obj[k])->nodeNum) & 0x3FF) << 10;
                for (u = 0; u < STG_SUB(e->obj[k])->nodeNum; u++) {
                    _UnitMatrix((void *)(STG_SUB(e->obj[k])->nodeMtx + u * 64));
                    SetIdentityQuaternion((void *)(STG_SUB(e->obj[k])->nodeQuat + u * 16));
                }
            }
        }
        e = stageAnimTable;
        for (i = 0; i < stageAnimCount; i++, e++) {
            if ((e->flags.i >> 30) == 1) {
                continue;
            }
            for (k = 0; k < e->flags.b.count; k++) {
                static const SObjSimpleSetting stageGObjArg = /* derived name */
                    {{0.0f, 0.0f, 0.0f, 1.0f}, {0.0f}, {1.0f, 1.0f, 1.0f, 1.0f}, 1};

                g = e->obj[k];
                arg = stageGObjArg;
                kind = &objKindData[e->data[k][1]];
                fn = kind->create;
                if (fn != 0) {
                    STG_SUB(e->obj[k])->work = fn(g, &arg);
                }
                isysGObjProcAdd(g, kind->ai, 1, 0x16);
                isysGObjProcAdd(g, kind->geo, 1, 0x17);
                isysGObjProcAdd(g, kind->afterGeo, 1, 0x18);
                isysGObjLinkObjDL(g, 0, 0, 7, 0xFFFFFFFF);
                g->active = 1;
                STG_SUB(e->obj[k])->disp = 0;
            }
        }
    }
    e = stageAnimTable;
    for (i = 0; i < stageAnimCount; i++, e++) {
        if (e->entry1->loop != 0) {
            stage_SetAnimation(e->entry1->no, 1, 0);
        }
    }
    return stageAnimCount;
}

static int stage_Init_jun26(void)
{
    const StgObjDat *p = 0;
    const int *tbl[2] = {&stageData[stage_no].animLayoutFirst, &stageData[stage_no].labelTop};
    SObjSimpleSetting arg;
    int max = 0;
    int m;
    int i;
    int k;
    int t;
    int u;
    int n;
    int id;
    const StgObjDat *q = 0;
    GenGeo *rec = 0;
    ObjKindEnt *kind = 0;
    StageAnimDef *obj = 0;
    GObj *g = 0;
    struct BgaDObjEnt *a = 0;
    void *(*fn)(GObj *, void *) = 0;
    StageAnim *e = 0;

    bga_InitBGA();
    for (i = 0; i < 80; i++) {
        for (k = 0; k < 64; k++) {
            STG[i].kind[k] = -1;
        }
    }
    stageAnimCount = 0;
    for (i = 0; i < 80; i++) {
        STG[i].flags.b.count = 0;
    }
    bgaPlayList = 0;
    bgaPlayCount = 0;
    bga_ResetCamera();
    for (m = 0; m < 2; m++) {
        for (i = tbl[m][0]; i < tbl[m][1]; i++) {
            rec = &objLayout[i];
            n = rec->action;
            if (n != 0) {
                StgBgaSet *ent = &objAction[n];

                for (k = 0; k < 2; k++) {
                    id = ent->anim[k];
                    obj = &stageTable[id];
                    if (id != 763) {
                        if (strncmp(obj->data, "BGA", 3) == 0) {
                            STG[stageAnimCount].flags.b.mode = 0;
                            stageAnimTable[stageAnimCount].entry2 = obj->data;
                            ((BgaHeader *)obj->data)->group = obj->group;
                            ((BgaHeader *)obj->data)->cut = obj->cut;
                            stageAnimTable[stageAnimCount].entry1 = obj;
                            STG[stageAnimCount].flags.b.play = 0;
                            p = &objTableScene[obj->objFirst];
                            q = &objTableScene[obj->objLast];
                            for (; p != q; p++) {
                                stage_MakeGObj((int *)p, stageAnimCount);
                            }
                        } else {
                            STG[stageAnimCount].flags.b.mode = 1;
                            stageAnimTable[stageAnimCount].entry3 = obj->data;
                            stageAnimTable[stageAnimCount].entry1 = obj;
                        }
                        stageAnimCount++;
                        if (stageAnimCount >= 81) {
                            /* "stgBgas has %d, over MAX_ANIM_KIND %d" */
                            debug_StdPrintfDummy("stgBgas が%d有り MAX_ANIM_KIND %dを越えました\n",
                                                 stageAnimCount, 80);
                            /* "too many BgAnimation kinds in one stage" */
                            debug_StdPrintfDummy("1ステージ中の BgAnimation の種類が多すぎます\n");
                            debug_assert(__FILE__, 556);
                            __assert(__FILE__, 556, "0");
                        }
                    }
                }
            }
        }
    }
    for (i = 0; i < stageAnimCount; i++) {
        if (STG[i].flags.b.count >= 64) {
            /* "stgBgas has %d, over MAX_ANIM_GOBJ %d" */
            debug_StdPrintfDummy("stgBgas が%d有り MAX_ANIM_GOBJ %dを越えました\n",
                                 STG[i].flags.b.count, 64);
            debug_assert(__FILE__, 566);
            __assert(__FILE__, 566, "0");
        }
        max = max < STG[i].flags.b.count ? STG[i].flags.b.count : max;
    }
    debug_StdPrintfDummy("Max Bga = %d // Max DObj %d\n", stageAnimCount, max);
    if (p != 0) {
        e = stageAnimTable;
        for (i = 0; i < stageAnimCount; i++, e++) {
            if (e->flags.b.mode == 1) {
                continue;
            }
            for (k = 0; k < e->flags.b.count; k++) {
                if (STG_SUB(e->obj[k]) != 0) {
                    STG_SUB(e->obj[k])->nodeNum = 0;
                }
            }
            k = 0;
            for (;;) {
                a = BGA_ROOT(e->entry2, k++);
                if (a == 0) {
                    break;
                }
                bga_ApplyDObject(a, e->obj, e->flags.b.count,
                                 0); /* PC port: the 2001 builds pass no table index */
            }
            e->flags.b.nodes = 0;
            for (k = 0; k < e->flags.b.count; k++) {
                if (STG_SUB(e->obj[k])->nodeMtx != 0) {
                    iosFree((void *)ICO_PHYS(STG_SUB(e->obj[k])->nodeMtx));
                }
                if (STG_SUB(e->obj[k])->nodeQuat != 0) {
                    iosFree((void *)ICO_PHYS(STG_SUB(e->obj[k])->nodeQuat));
                }
                STG_SUB(e->obj[k])->nodeMtx = 0;
                STG_SUB(e->obj[k])->nodeQuat = 0;
                STG_SUB(e->obj[k])->nodeMtx = (ICO_WORD)iosMallocDebug(
                    ios_partition_seki, STG_SUB(e->obj[k])->nodeNum << 6, __FILE__, 610);
                STG_SUB(e->obj[k])->nodeQuat = (ICO_WORD)iosMallocDebug(
                    ios_partition_seki, STG_SUB(e->obj[k])->nodeNum << 4, __FILE__, 610);
                /* the reallocation block's count line, as chain.c, boy.c and
                   box.c spell the same block, here passed the count field
                   itself: a store of the field to itself */
                STG_SUB(e->obj[k])->nodeNum = STG_SUB(e->obj[k])->nodeNum;
                if ((ICO_WORD)STG_SUB(e->obj[k])->nodes != 0) {
                    iosFree((void *)ICO_PHYS(ICO_ADDR(STG_SUB(e->obj[k])->nodes)));
                }
                STG_SUB(e->obj[k])->nodes = iosMallocDebug(
                    ios_partition_seki, STG_SUB(e->obj[k])->nodeNum * 80, __FILE__, 610);
                for (t = 0; t < STG_SUB(e->obj[k])->nodeNum; t++) {
                    STG_SUB(e->obj[k])->nodes[t].flags.ll &= ~1;
                    STG_SUB(e->obj[k])->nodes[t].flags.ll &= ~2;
                    STG_SUB(e->obj[k])->nodes[t].pos[0] = 0;
                    STG_SUB(e->obj[k])->nodes[t].pos[1] = 0;
                    STG_SUB(e->obj[k])->nodes[t].pos[2] = 0;
                    STG_SUB(e->obj[k])->nodes[t].pos[3] = 1.0f;
                    STG_SUB(e->obj[k])->nodes[t].flags.ll &= ~4;
                    STG_SUB(e->obj[k])->nodes[t].fade = 0;
                    STG_SUB(e->obj[k])->nodes[t].alpha = 1.0f;
                    *(short *)((char *)&STG_SUB(e->obj[k])->nodes[t] + 0x3A) = 0;
                    STG_SUB(e->obj[k])->nodes[t].scale[0] = 1.0f;
                    STG_SUB(e->obj[k])->nodes[t].scale[1] = 1.0f;
                    STG_SUB(e->obj[k])->nodes[t].scale[2] = 1.0f;
                }
                STG_SUB(e->obj[k])->dispType = 2;
                e->flags.b.nodes += STG_SUB(e->obj[k])->nodeNum;
                for (u = 0; u < STG_SUB(e->obj[k])->nodeNum; u++) {
                    _UnitMatrix((void *)(STG_SUB(e->obj[k])->nodeMtx + u * 64));
                    SetIdentityQuaternion((void *)(STG_SUB(e->obj[k])->nodeQuat + u * 16));
                }
            }
        }
        e = stageAnimTable;
        for (i = 0; i < stageAnimCount; i++, e++) {
            if (e->flags.b.mode == 1) {
                continue;
            }
            for (k = 0; k < e->flags.b.count; k++) {
                static const SObjSimpleSetting stageGObjArg = /* derived name */
                    {{0.0f, 0.0f, 0.0f, 1.0f}, {0.0f}, {1.0f, 1.0f, 1.0f, 1.0f}, 1};

                g = e->obj[k];
                arg = stageGObjArg;
                kind = &objKindData[e->data[k][1]];
                fn = kind->create;
                if (fn != 0) {
                    STG_SUB(e->obj[k])->work = fn(g, &arg);
                }
                isysGObjProcAdd(g, kind->ai, 1, 0x16);
                isysGObjProcAdd(g, kind->geo, 1, 0x17);
                isysGObjProcAdd(g, kind->afterGeo, 1, 0x18);
                isysGObjLinkObjDL(g, 0, 0, 7, 0xFFFFFFFF);
                g->active = 1;
                STG_SUB(e->obj[k])->disp = 0;
            }
        }
    }
    e = stageAnimTable;
    for (i = 0; i < stageAnimCount; i++, e++) {
        if (e->entry1->loop != 0) {
            stage_SetAnimation(e->entry1->no, 1, 0);
        }
    }
    return stageAnimCount;
}

static int stage_Init_aug6(void)
{
    const StgObjDat *p = 0;
    const int *tbl[2] = {&stageData[stage_no].animLayoutFirst, &stageData[stage_no].labelTop};
    SObjSimpleSetting arg;
    int max = 0;
    int m;
    int i;
    int k;
    int t;
    int u;
    int n;
    int id;
    const StgObjDat *q;
    GenGeo *rec;
    ObjKindEnt *kind;
    StageAnimDef *obj;
    GObj *g;
    struct BgaDObjEnt *a;
    void *(*fn)(GObj *, void *);
    StageAnim *e;

    bga_InitBGA();
    for (i = 0; i < 82; i++) {
        for (k = 0; k < 64; k++) {
            STG[i].kind[k] = -1;
        }
    }
    stageAnimCount = 0;
    for (i = 0; i < 82; i++) {
        STG[i].flags.b.count = 0;
    }
    /* the DEBUG-build trace (see stageAnimDebugHook) */
    stageAnimDebugHook();
    bgaPlayList = 0;
    bgaPlayCount = 0;
    bga_ResetCamera();
    stageAnimDebugHook();
    for (m = 0; m < 2; m++) {
        stageAnimDebugHook();
        for (i = tbl[m][0]; i < tbl[m][1]; i++) {
            rec = &objLayout[i];
            n = rec->action;
            if (n != 0) {
                StgBgaSet *ent = &objAction[n];

                for (k = 0; k < 2; k++) {
                    id = ent->anim[k];
                    obj = &stageTable[id];
                    if (id != 814) {
                        if (strncmp(obj->data, "BGA", 3) == 0) {
                            /* the DEBUG-build trace */
                            stageAnimDebugHook();
                            STG[stageAnimCount].flags.i &= 0x3FFFFFFF;
                            stageAnimTable[stageAnimCount].entry2 = obj->data;
                            ((BgaHeader *)obj->data)->group = obj->group;
                            ((BgaHeader *)obj->data)->cut = obj->cut;
                            stageAnimTable[stageAnimCount].entry2->mode = -1;
                            stageAnimTable[stageAnimCount].entry1 = obj;
                            STG[stageAnimCount].flags.b.play = 0;
                            p = &objTableScene[obj->objFirst];
                            q = &objTableScene[obj->objLast];
                            for (; p != q; p++) {
                                stage_MakeGObj((int *)p, stageAnimCount);
                            }
                        } else {
                            /* the DEBUG-build trace */
                            stageAnimDebugHook();
                            STG[stageAnimCount].flags.i =
                                (STG[stageAnimCount].flags.i & 0x3FFFFFFF) | 0x40000000;
                            stageAnimTable[stageAnimCount].entry3 = obj->data;
                            stageAnimTable[stageAnimCount].entry1 = obj;
                        }
                        /* the DEBUG-build trace */
                        stageAnimDebugHook();
                        stageAnimCount++;
                        if (stageAnimCount >= 83) {
                            /* "stgBgas has %d, over MAX_ANIM_KIND %d" */
                            debug_StdPrintfDummy("stgBgas が%d有り MAX_ANIM_KIND %dを越えました\n",
                                                 stageAnimCount, 82);
                            /* "too many BgAnimation kinds in one stage" */
                            debug_StdPrintfDummy("1ステージ中の BgAnimation の種類が多すぎます\n");
                            debug_assert(__FILE__, 634);
                            __assert(__FILE__, 634, "0");
                        }
                    }
                }
            }
        }
    }
    for (i = 0; i < stageAnimCount; i++) {
        if (STG[i].flags.b.count >= 64) {
            /* "stgBgas has %d, over MAX_ANIM_GOBJ %d" */
            debug_StdPrintfDummy("stgBgas が%d有り MAX_ANIM_GOBJ %dを越えました\n",
                                 STG[i].flags.b.count, 64);
            debug_assert(__FILE__, 644);
            __assert(__FILE__, 644, "0");
        }
        max = max < STG[i].flags.b.count ? STG[i].flags.b.count : max;
    }
    debug_StdPrintfDummy("Max Bga = %d // Max DObj %d\n", stageAnimCount, max);
    if (p != 0) {
        e = stageAnimTable;
        for (i = 0; i < stageAnimCount; i++, e++) {
            if ((e->flags.i >> 30) == 1) {
                continue;
            }
            for (k = 0; k < e->flags.b.count; k++) {
                if (STG_SUB(e->obj[k]) != 0) {
                    STG_SUB(e->obj[k])->nodeNum = 0;
                }
            }
            k = 0;
            for (;;) {
                a = BGA_ROOT(e->entry2, k++);
                if (a == 0) {
                    break;
                }
                bga_ApplyDObject(a, e->obj, e->flags.b.count,
                                 0); /* PC port: the 2001 builds pass no table index */
            }
            e->flags.b.nodes = 0;
            for (k = 0; k < e->flags.b.count; k++) {
                if (STG_SUB(e->obj[k])->nodeMtx != 0) {
                    iosFree((void *)ICO_PHYS(STG_SUB(e->obj[k])->nodeMtx));
                }
                if (STG_SUB(e->obj[k])->nodeQuat != 0) {
                    iosFree((void *)ICO_PHYS(STG_SUB(e->obj[k])->nodeQuat));
                }
                STG_SUB(e->obj[k])->nodeMtx = 0;
                STG_SUB(e->obj[k])->nodeQuat = 0;
                STG_SUB(e->obj[k])->nodeMtx = (ICO_WORD)iosMallocDebug(
                    ios_partition_seki, STG_SUB(e->obj[k])->nodeNum << 6, __FILE__, 688);
                STG_SUB(e->obj[k])->nodeQuat = (ICO_WORD)iosMallocDebug(
                    ios_partition_seki, STG_SUB(e->obj[k])->nodeNum << 4, __FILE__, 688);
                /* the reallocation block's count line, as chain.c, boy.c and
                   box.c spell the same block, here passed the count field
                   itself: a store of the field to itself */
                STG_SUB(e->obj[k])->nodeNum = STG_SUB(e->obj[k])->nodeNum;
                if ((ICO_WORD)STG_SUB(e->obj[k])->nodes != 0) {
                    iosFree((void *)ICO_PHYS(ICO_ADDR(STG_SUB(e->obj[k])->nodes)));
                }
                STG_SUB(e->obj[k])->nodes = iosMallocDebug(
                    ios_partition_seki, STG_SUB(e->obj[k])->nodeNum * 80, __FILE__, 688);
                for (t = 0; t < STG_SUB(e->obj[k])->nodeNum; t++) {
                    STG_SUB(e->obj[k])->nodes[t].flags.ll &= ~1;
                    STG_SUB(e->obj[k])->nodes[t].flags.ll &= ~2;
                    STG_SUB(e->obj[k])->nodes[t].pos[0] = 0;
                    STG_SUB(e->obj[k])->nodes[t].pos[1] = 0;
                    STG_SUB(e->obj[k])->nodes[t].pos[2] = 0;
                    STG_SUB(e->obj[k])->nodes[t].pos[3] = 1.0f;
                    STG_SUB(e->obj[k])->nodes[t].flags.ll &= ~4;
                    STG_SUB(e->obj[k])->nodes[t].fade = 0;
                    STG_SUB(e->obj[k])->nodes[t].alpha = 1.0f;
                    *(short *)((char *)&STG_SUB(e->obj[k])->nodes[t] + 0x3A) = 0;
                    STG_SUB(e->obj[k])->nodes[t].scale[0] = 1.0f;
                    STG_SUB(e->obj[k])->nodes[t].scale[1] = 1.0f;
                    STG_SUB(e->obj[k])->nodes[t].scale[2] = 1.0f;
                }
                STG_SUB(e->obj[k])->dispType = 2;
                e->flags.i = (e->flags.i & 0xFFF003FF) |
                             ((e->flags.b.nodes + STG_SUB(e->obj[k])->nodeNum) & 0x3FF) << 10;
                for (u = 0; u < STG_SUB(e->obj[k])->nodeNum; u++) {
                    _UnitMatrix((void *)(STG_SUB(e->obj[k])->nodeMtx + u * 64));
                    SetIdentityQuaternion((void *)(STG_SUB(e->obj[k])->nodeQuat + u * 16));
                }
            }
        }
        e = stageAnimTable;
        for (i = 0; i < stageAnimCount; i++, e++) {
            if ((e->flags.i >> 30) == 1) {
                continue;
            }
            for (k = 0; k < e->flags.b.count; k++) {
                static const SObjSimpleSetting stageGObjArg = /* derived name */
                    {{0.0f, 0.0f, 0.0f, 1.0f}, {0.0f}, {1.0f, 1.0f, 1.0f, 1.0f}, 1};

                g = e->obj[k];
                arg = stageGObjArg;
                kind = &objKindData[e->data[k][1]];
                fn = kind->create;
                if (fn != 0) {
                    STG_SUB(e->obj[k])->work = fn(g, &arg);
                }
                isysGObjProcAdd(g, kind->ai, 1, 0x16);
                isysGObjProcAdd(g, kind->geo, 1, 0x17);
                isysGObjProcAdd(g, kind->afterGeo, 1, 0x18);
                isysGObjLinkObjDL(g, 0, 0, 7, 0xFFFFFFFF);
                g->active = 1;
                STG_SUB(e->obj[k])->disp = 0;
            }
        }
    }
    e = stageAnimTable;
    for (i = 0; i < stageAnimCount; i++, e++) {
        if (e->entry1->loop != 0) {
            stage_SetAnimation(e->entry1->no, 1, 0);
        }
    }
    return stageAnimCount;
}

int stage_Init(void)
{
    if (ICO_JUN26) {
        return stage_Init_jun26();
    }
    if (ICO_NTSC) {
        return stage_Init_ntsc();
    }
    if (ICO_AUG6) {
        return stage_Init_aug6();
    }
    const StgObjDat *p = 0;
    const int *tbl[2] = {&stageData[stage_no].animLayoutFirst, &stageData[stage_no].labelTop};
    SObjSimpleSetting arg;
    int max = 0;
    int m;
    int i;
    int k;
    int t;
    int u;
    int n;
    int id;
    int no;
    const StgObjDat *q;
    GenGeo *rec;
    ObjKindEnt *kind;
    StageAnimDef *obj;
    GObj *g;
    struct BgaDObjEnt *a;
    char *r;
    void *(*fn)(GObj *, void *);
    StageAnim *e;

    bga_InitBGA();
    for (i = 0; i < 87; i++) {
        for (k = 0; k < 64; k++) {
            STG[i].kind[k] = -1;
        }
    }
    stageAnimCount = 0;
    for (i = 0; i < 87; i++) {
        STG[i].flags.b.count = 0;
    }
    /* the DEBUG-build trace (see stageAnimDebugHook) */
    stageAnimDebugHook();
    bgaPlayList = 0;
    bga_ResetCamera();
    stageAnimDebugHook();
    for (m = 0; m < 2; m++) {
        stageAnimDebugHook();
        for (i = tbl[m][0]; i < tbl[m][1]; i++) {
            rec = &objLayout[i];
            n = rec->action;
            if (n != 0) {
                StgBgaSet *ent = &objAction[n];

                for (k = 0; k < 2; k++) {
                    id = ent->anim[k];
                    obj = &stageTable[id];
                    if (id != PAL_JPNKORCNCHN(972, 949)) {
                        if (strncmp(obj->data, "BGA", 3) == 0) {
                            /* the DEBUG-build trace */
                            stageAnimDebugHook();
                            STG[stageAnimCount].flags.i &= 0x3FFFFFFF;
                            stageAnimTable[stageAnimCount].entry2 = obj->data;
                            ((BgaHeader *)obj->data)->group = obj->group;
                            ((BgaHeader *)obj->data)->cut = obj->cut;
                            stageAnimTable[stageAnimCount].entry2->mode = -1;
                            stageAnimTable[stageAnimCount].entry1 = obj;
                            STG[stageAnimCount].flags.b.play = 0;
                            p = &objTableScene[obj->objFirst];
                            q = &objTableScene[obj->objLast];
                            for (; p != q; p++) {
                                stage_MakeGObj((int *)p, stageAnimCount);
                            }
                        } else {
                            /* the DEBUG-build trace */
                            stageAnimDebugHook();
                            STG[stageAnimCount].flags.i =
                                (STG[stageAnimCount].flags.i & 0x3FFFFFFF) | 0x40000000;
                            stageAnimTable[stageAnimCount].entry3 = obj->data;
                            stageAnimTable[stageAnimCount].entry1 = obj;
                        }
                        /* the DEBUG-build trace */
                        stageAnimDebugHook();
                        stageAnimCount++;
                        if (stageAnimCount >= 88) {
                            /* "stgBgas has %d, over MAX_ANIM_KIND %d" */
                            debug_StdPrintfDummy("stgBgas が%d有り MAX_ANIM_KIND %dを越えました\n",
                                                 stageAnimCount, 87);
                            /* "too many BgAnimation kinds in one stage" */
                            debug_StdPrintfDummy("1ステージ中の BgAnimation の種類が多すぎます\n");
                            debug_assert(__FILE__, LN(702, 686, 686, 702, 702, 702, 686, 686));
                            __assert(__FILE__, LN(702, 686, 686, 702, 702, 702, 686, 686), "0");
                        }
                    }
                }
            }
        }
    }
    for (i = 0; i < stageAnimCount; i++) {
        if (STG[i].flags.b.count >= 64) {
            /* "stgBgas has %d, over MAX_ANIM_GOBJ %d" */
            debug_StdPrintfDummy("stgBgas が%d有り MAX_ANIM_GOBJ %dを越えました\n",
                                 STG[i].flags.b.count, 64);
            debug_assert(__FILE__, LN(712, 696, 696, 712, 712, 712, 696, 696));
            __assert(__FILE__, LN(712, 696, 696, 712, 712, 712, 696, 696), "0");
        }
        max = max < STG[i].flags.b.count ? STG[i].flags.b.count : max;
    }
    debug_StdPrintfDummy("Max Bga = %d // Max DObj %d\n", stageAnimCount, max);
    if (p != 0) {
        e = stageAnimTable;
        for (i = 0; i < stageAnimCount; i++, e++) {
            if ((e->flags.i >> 30) == 1) {
                continue;
            }
            for (k = 0; k < e->flags.b.count; k++) {
                if (STG_SUB(e->obj[k]) != 0) {
                    STG_SUB(e->obj[k])->nodeNum = 0;
                }
            }
            k = 0;
            for (;;) {
                a = BGA_ROOT(e->entry2, k++);
                if (a == 0) {
                    break;
                }
                r = (char *)e->entry1;
                no = -1;
                if (r != 0) {
                    no = (r - (char *)stageTable) / sizeof(StageAnimDef);
                }
                bga_ApplyDObject(a, e->obj, e->flags.b.count, no);
            }
            e->flags.b.nodes = 0;
            for (k = 0; k < e->flags.b.count; k++) {
                if (STG_SUB(e->obj[k])->nodeMtx != 0) {
                    iosFree((void *)ICO_PHYS(STG_SUB(e->obj[k])->nodeMtx));
                }
                if (STG_SUB(e->obj[k])->nodeQuat != 0) {
                    iosFree((void *)ICO_PHYS(STG_SUB(e->obj[k])->nodeQuat));
                }
                STG_SUB(e->obj[k])->nodeMtx = 0;
                STG_SUB(e->obj[k])->nodeQuat = 0;
                STG_SUB(e->obj[k])->nodeMtx =
                    (ICO_WORD)iosMallocDebug(ios_partition_seki, STG_SUB(e->obj[k])->nodeNum << 6,
                                             __FILE__, LN(761, 745, 745, 761, 761, 761, 745, 745));
                STG_SUB(e->obj[k])->nodeQuat =
                    (ICO_WORD)iosMallocDebug(ios_partition_seki, STG_SUB(e->obj[k])->nodeNum << 4,
                                             __FILE__, LN(761, 745, 745, 761, 761, 761, 745, 745));
                /* the reallocation block's count line, as chain.c, boy.c and
                   box.c spell the same block, here passed the count field
                   itself: a store of the field to itself */
                STG_SUB(e->obj[k])->nodeNum = STG_SUB(e->obj[k])->nodeNum;
                if ((ICO_WORD)STG_SUB(e->obj[k])->nodes != 0) {
                    iosFree((void *)ICO_PHYS(ICO_ADDR(STG_SUB(e->obj[k])->nodes)));
                }
                STG_SUB(e->obj[k])->nodes =
                    iosMallocDebug(ios_partition_seki, STG_SUB(e->obj[k])->nodeNum * 80, __FILE__,
                                   LN(761, 745, 745, 761, 761, 761, 745, 745));
                for (t = 0; t < STG_SUB(e->obj[k])->nodeNum; t++) {
                    STG_SUB(e->obj[k])->nodes[t].flags.ll &= ~1;
                    STG_SUB(e->obj[k])->nodes[t].flags.ll &= ~2;
                    STG_SUB(e->obj[k])->nodes[t].pos[0] = 0;
                    STG_SUB(e->obj[k])->nodes[t].pos[1] = 0;
                    STG_SUB(e->obj[k])->nodes[t].pos[2] = 0;
                    STG_SUB(e->obj[k])->nodes[t].pos[3] = 1.0f;
                    STG_SUB(e->obj[k])->nodes[t].flags.ll &= ~4;
                    STG_SUB(e->obj[k])->nodes[t].fade = 0;
                    STG_SUB(e->obj[k])->nodes[t].alpha = 1.0f;
                    *(short *)((char *)&STG_SUB(e->obj[k])->nodes[t] + 0x3A) = 0;
                    STG_SUB(e->obj[k])->nodes[t].scale[0] = 1.0f;
                    STG_SUB(e->obj[k])->nodes[t].scale[1] = 1.0f;
                    STG_SUB(e->obj[k])->nodes[t].scale[2] = 1.0f;
                }
                STG_SUB(e->obj[k])->dispType = 2;
                e->flags.i = (e->flags.i & 0xFFF003FF) |
                             ((e->flags.b.nodes + STG_SUB(e->obj[k])->nodeNum) & 0x3FF) << 10;
                for (u = 0; u < STG_SUB(e->obj[k])->nodeNum; u++) {
                    _UnitMatrix((void *)(STG_SUB(e->obj[k])->nodeMtx + u * 64));
                    SetIdentityQuaternion((void *)(STG_SUB(e->obj[k])->nodeQuat + u * 16));
                }
            }
        }
        e = stageAnimTable;
        for (i = 0; i < stageAnimCount; i++, e++) {
            if ((e->flags.i >> 30) == 1) {
                continue;
            }
            for (k = 0; k < e->flags.b.count; k++) {
                static const SObjSimpleSetting stageGObjArg = /* derived name */
                    {{0.0f, 0.0f, 0.0f, 1.0f}, {0.0f}, {1.0f, 1.0f, 1.0f, 1.0f}, 1};

                g = e->obj[k];
                arg = stageGObjArg;
                kind = &objKindData[e->data[k][1]];
                fn = kind->create;
                if (fn != 0) {
                    STG_SUB(e->obj[k])->work = fn(g, &arg);
                }
                isysGObjProcAdd(g, kind->ai, 1, 0x16);
                isysGObjProcAdd(g, kind->geo, 1, 0x17);
                isysGObjProcAdd(g, kind->afterGeo, 1, 0x18);
                isysGObjLinkObjDL(g, 0, 0, 7, 0xFFFFFFFF);
                g->active = 1;
                STG_SUB(e->obj[k])->disp = 0;
            }
        }
    }
    e = stageAnimTable;
    for (i = 0; i < stageAnimCount; i++, e++) {
        if (e->entry1->loop != 0) {
            stage_SetAnimation(e->entry1->no, 1, 0);
        }
    }
    return stageAnimCount;
}

static void stage_SetAnimation_jun26(int key, int mode, int frame)
{
    int uid = -1;
    int i;
    int k;
    int dbg = 0; /* local debug switch, see the test in case 0 below */
    StageAnim *e;

    debug_StdPrintfDummy("stage_SetAnimation:%d %d\n", key, mode);
    for (i = 0, e = stageAnimTable; i < stageAnimCount; i++, e++) {
        if (key != e->entry1->no) {
            continue;
        }
        switch (e->flags.b.mode) {
        case 0:
            uid = e->entry2->group;
            /* a local debug switch, off: report a bad group number */
            if (dbg) {
                debug_StdPrintfDummy("Illegal Group No. %d\n", uid);
            }
            bga_SetFrame(e->entry2, frame, mode, e->entry1->loop);
            for (k = 0; k < e->flags.b.count; k++) {
                e->obj[k]->dobj->disp = 1;
            }
            break;
        case 1:
            bga_SetCamFrame(e->entry3, frame, mode, e->entry1->loop);
            break;
        }
        break;
    }

    if (uid != -1) {
        for (i = 0, e = stageAnimTable; i < stageAnimCount; i++, e++) {
            if (e->flags.b.mode != 0) {
                continue;
            }
            if (uid != e->entry2->group || key == e->entry1->no) {
                continue;
            }
            for (k = 0; k < e->flags.b.count; k++) {
                if (*(char **)&e->obj[k]->dobj != 0) {
                    e->obj[k]->dobj->disp = 0;
                }
            }
        }
    }
}

void stage_SetAnimation(int key, int mode, int frame)
{
    if (ICO_JUN26) {
        stage_SetAnimation_jun26(key, mode, frame);
        return;
    }
    int uid = -1;
    int i;
    int k;
    int dbg = 0; /* local debug switch, see the test in case 0 below */
    StageAnim *e;

    for (i = 0, e = stageAnimTable; i < stageAnimCount; i++, e++) {
        if (key != e->entry1->no) {
            continue;
        }
        switch (e->flags.i >> 30) {
        case 0:
            uid = e->entry2->group;
            /* a local debug switch, off: report a bad group number */
            if (dbg) {
                debug_StdPrintfDummy("Illegal Group No. %d\n", uid);
            }
            bga_SetFrame(e->entry2, frame, mode, e->entry1->loop);
            for (k = 0; k < ((e->flags.i << 22) >> 22); k++) {
                e->obj[k]->dobj->disp = 1;
            }
            break;
        case 1:
            bga_SetCamFrame(e->entry3, frame, mode, e->entry1->loop);
            break;
        }
        break;
    }

    if (uid != -1) {
        for (i = 0, e = stageAnimTable; i < stageAnimCount; i++, e++) {
            if ((e->flags.i >> 30) != 0) {
                continue;
            }
            if (uid != e->entry2->group || key == e->entry1->no) {
                continue;
            }
            for (k = 0; k < ((e->flags.i << 22) >> 22); k++) {
                if (*(char **)&e->obj[k]->dobj != 0) {
                    e->obj[k]->dobj->disp = 0;
                }
            }
        }
    }
}

static inline int stage_CheckAnimationFinish_jun26(int key)
{
    int i;
    StageAnim *e = stageAnimTable;
    for (i = 0; i < stageAnimCount; i++, e++) {
        StageAnimDef *entry1 = e->entry1;
        if (key == entry1->no) {
            switch (e->flags.b.mode) {
            case 0:
                return bga_CheckAnimationFinish(e->entry2);
            case 1:
                return bga_CheckSdfCameraFinish(e->entry3);
            }
        }
    }
    debug_StdPrintfDummy("stage_CheckAnimationFinish:illegal Animation No.\n");
    debug_assert(__FILE__, 768);
    __assert(__FILE__, 768, "0");
    return 0;
}

inline int stage_CheckAnimationFinish(int key)
{
    if (ICO_JUN26) {
        return stage_CheckAnimationFinish_jun26(key);
    }
    int i;
    StageAnim *e = stageAnimTable;
    for (i = 0; i < stageAnimCount; i++, e++) {
        StageAnimDef *entry1 = e->entry1;
        if (key == entry1->no) {
            int mode = e->flags.i >> 30;
            switch (mode) {
            case 0:
                return bga_CheckAnimationFinish(e->entry2);
            case 1:
                return bga_CheckSdfCameraFinish(e->entry3);
            }
        }
    }
    debug_StdPrintfDummy("stage_CheckAnimationFinish:illegal Animation No.\n");
    debug_assert(__FILE__, LN(909, 893, 893, 864, 837, 837, 893, 893));
    __assert(__FILE__, LN(909, 893, 893, 864, 837, 837, 893, 893), "0");
    return 0;
}

static int stage_ContinueAnimation_jun26(int key, int next)
{
    int i;
    StageAnim *e = stageAnimTable;
    for (i = 0; i < stageAnimCount; i++, e++) {
        StageAnimDef *entry1 = e->entry1;
        if (key == entry1->no) {
            switch (e->flags.b.mode) {
            case 0:
                if (bga_CheckAnimationFinish(e->entry2) != 0) {
                    stage_SetAnimation(key, 0, 0);
                    stage_SetAnimation(next, 1, 0);
                    return 1;
                }
                return 0;
            case 1:
                if (bga_CheckSdfCameraFinish(e->entry3) == 0) {
                    return 0;
                }
                stage_SetAnimation(key, 0, 0);
                stage_SetAnimation(next, 1, 0);
                return 1;
            }
        }
    }
    debug_StdPrintfDummy("stage_ContinueAnimation:illegal Animation No.\n");
    debug_assert(__FILE__, 808);
    __assert(__FILE__, 808, "0");
    return 0;
}

int stage_ContinueAnimation(int key, int next)
{
    if (ICO_JUN26) {
        return stage_ContinueAnimation_jun26(key, next);
    }
    int i;
    StageAnim *e = stageAnimTable;
    for (i = 0; i < stageAnimCount; i++, e++) {
        StageAnimDef *entry1 = e->entry1;
        if (key == entry1->no) {
            int mode = e->flags.i >> 30;
            switch (mode) {
            case 0:
                if (bga_CheckAnimationFinish(e->entry2) != 0) {
                    stage_SetAnimation(key, 0, -1);
                    stage_SetAnimation(next, 1, 0);
                    return 1;
                }
                return 0;
            case 1:
                if (bga_CheckSdfCameraFinish(e->entry3) == 0) {
                    return 0;
                }
                stage_SetAnimation(key, 0, -1);
                stage_SetAnimation(next, 1, 0);
                return 1;
            }
        }
    }
    debug_StdPrintfDummy("stage_ContinueAnimation:illegal Animation No.\n");
    debug_assert(__FILE__, LN(954, 938, 938, 909, 882, 882, 938, 938));
    __assert(__FILE__, LN(954, 938, 938, 909, 882, 882, 938, 938), "0");
    return 0;
}

static inline int stage_CheckAnimationFrame_jun26(int key, int frame, int reset)
{
    int i;
    StageAnim *e = stageAnimTable;
    for (i = 0; i < stageAnimCount; i++, e++) {
        StageAnimDef *entry1 = e->entry1;
        if (key == entry1->no) {
            switch (e->flags.b.mode) {
            case 0:
                return bga_CheckAnimationFrame(e->entry2, frame, reset);
            case 1:
                return bga_CheckSdfCameraFrame(e->entry3, frame, reset);
            }
        }
    }
    return -1;
}

inline int stage_CheckAnimationFrame(int key, int frame, int reset)
{
    if (ICO_JUN26) {
        return stage_CheckAnimationFrame_jun26(key, frame, reset);
    }
    int i;
    StageAnim *e = stageAnimTable;
    for (i = 0; i < stageAnimCount; i++, e++) {
        StageAnimDef *entry1 = e->entry1;
        if (key == entry1->no) {
            int mode = e->flags.i >> 30;
            switch (mode) {
            case 0:
                return bga_CheckAnimationFrame(e->entry2, frame, reset);
            case 1:
                return bga_CheckSdfCameraFrame(e->entry3, frame, reset);
            }
        }
    }
    return -1;
}

static inline int stage_CheckAnimationFrameIn_jun26(int key, int in, int out)
{
    int i;
    StageAnim *e = stageAnimTable;
    for (i = 0; i < stageAnimCount; i++, e++) {
        StageAnimDef *entry1 = e->entry1;
        if (key == entry1->no) {
            switch (e->flags.b.mode) {
            case 0:
                return bga_CheckAnimationFrameIn(e->entry2, in, out);
            case 1:
                return bga_CheckSdfCameraFrameIn(e->entry3, in, out);
            }
        }
    }
    return -1;
}

inline int stage_CheckAnimationFrameIn(int key, int in, int out)
{
    if (ICO_JUN26) {
        return stage_CheckAnimationFrameIn_jun26(key, in, out);
    }
    int i;
    StageAnim *e = stageAnimTable;
    for (i = 0; i < stageAnimCount; i++, e++) {
        StageAnimDef *entry1 = e->entry1;
        if (key == entry1->no) {
            int mode = e->flags.i >> 30;
            switch (mode) {
            case 0:
                return bga_CheckAnimationFrameIn(e->entry2, in, out);
            case 1:
                return bga_CheckSdfCameraFrameIn(e->entry3, in, out);
            }
        }
    }
    return -1;
}

void stage_ResetAnimation(void)
{
    bga_ResetAnimation();
    if (!ICO_AUG6JUN26) {
        if (systemStatus[5] != 0)
            return;
        light_KillAllFixLight();
    }
}

static void stage_CalcAnimationNoParent_jun26(void)
{
    int i;
    StageAnim *e;

    if (lock_execIcoMisc != 0) {
        return;
    }
    if (stageAnimCount == 0) {
        return;
    }
    bga_SetUniqAnimationFlag(1);
    _InitCurrentMatrix();
    e = stageAnimTable;
    for (i = 0; i < stageAnimCount; i++, e++) {
        switch (e->flags.b.mode) {
        case 0: {
            BgaHeader *entry2 = e->entry2;

            if (BGA_ANIM(entry2)->obj != 0) {
                continue;
            }
            if (systemStatus[0x14 / 4] != 0) {
                continue;
            }
            switch (entry2->mode) {
            case -1: {
                int k;

                for (k = 0; k < e->flags.b.count; k++) {
                    char *o = (char *)e->obj[k];

                    GOBJ_SUB(o)->disp = 0;
                }
                break;
            }
            case 1:
                _InitCurrentMatrix();
                bga_CalcAnimation(e->entry2, e->entry1->loop, 0);
                break;
            case 0:
                _InitCurrentMatrix();
                bga_CalcAnimation(e->entry2, e->entry1->loop, 1);
                break;
            }
            break;
        }
        case 1:
            if (systemStatus[0x14 / 4] != 0) {
                continue;
            }
            if (*(int *)(e->entry3 + 0xC) != 1) {
                continue;
            }
            _InitCurrentMatrix();
            bga_CalcSdfCamera(e->entry3, e->entry1->loop);
            break;
        }
    }
    bga_SetUniqAnimationFlag(0);
}

void stage_CalcAnimationNoParent(void)
{
    if (ICO_JUN26) {
        stage_CalcAnimationNoParent_jun26();
        return;
    }
    int i;
    StageAnim *e;

    if (PAL_AUG6JUN26(graphics_ready, lock_execIcoMisc) != 0) {
        return;
    }
    if (stageAnimCount == 0) {
        return;
    }
    bga_SetUniqAnimationFlag(1);
    _InitCurrentMatrix();
    e = stageAnimTable;
    for (i = 0; i < stageAnimCount; i++, e++) {
        switch (e->flags.i >> 30) {
        case 0: {
            BgaHeader *entry2 = e->entry2;
            signed char lock = entry2->cut;

            if (lock == 0) {
                if (BGA_ANIM(entry2)->obj != 0) {
                    continue;
                }
            }
            if (systemStatus[0x14 / 4] != 0) {
                continue;
            }
            switch (entry2->mode) {
            case -1: {
                int k;

                for (k = 0; k < e->flags.b.count; k++) {
                    char *o = (char *)e->obj[k];

                    GOBJ_SUB(o)->disp = 0;
                    if (!ICO_JPNKORNTSCAUG6JUN26CNCHN) {
                        if (GOBJ_SUB(o)->nodeNum != 0) {
                            *(int *)GOBJ_SUB(o)->nodeMtx = 0;
                        }
                    }
                }
                break;
            }
            case 0:
                break;
            case 1:
                if (!ICO_NTSCAUG6JUN26) {
                    if (!ICO_JPNKORCNCHN) {
                        if (lock != 0) {
                            if (debug_font_flag & 1) {
                                debug_Printf(0, ScreenHeight / 2 - 28, 0xCCCCCC00,
                                             "\033[32mCamera LWS : %s\033[0m\n", e->entry1->path);
                            }
                        }
                    }
                }
                _InitCurrentMatrix();
                bga_CalcAnimation(e->entry2, e->entry1->loop, 0);
                break;
            }
            break;
        }
        case 1:
            if (systemStatus[0x14 / 4] != 0) {
                continue;
            }
            if (*(int *)(e->entry3 + 0xC) != 1) {
                continue;
            }
            _InitCurrentMatrix();
            bga_CalcSdfCamera(e->entry3, e->entry1->loop);
            break;
        }
    }
    bga_SetUniqAnimationFlag(0);
}

static void stage_CalcAnimationParent_jun26(void)
{
    int i;
    StageAnim *e;
    BgaHeader *entry2;

    if (lock_execIcoMisc != 0) {
        return;
    }
    if (stageAnimCount == 0) {
        return;
    }
    bga_SetUniqAnimationFlag(1);
    e = stageAnimTable;
    for (i = 0; i < stageAnimCount; i++, e++) {
        if (e->flags.b.mode != 0) {
            continue;
        }
        entry2 = e->entry2;
        if (BGA_ANIM(entry2)->obj == 0) {
            continue;
        }
        if (systemStatus[0x14 / 4] != 0) {
            continue;
        }
        switch (entry2->mode) {
        case -1: {
            int k;

            for (k = 0; k < e->flags.b.count; k++) {
                char *o = (char *)e->obj[k];
                GOBJ_SUB(o)->disp = 0;
            }
            break;
        }
        case 1:
            _InitCurrentMatrix();
            bga_CalcAnimation(e->entry2, e->entry1->loop, 0);
            break;
        case 0:
            _InitCurrentMatrix();
            bga_CalcAnimation(e->entry2, e->entry1->loop, 1);
            break;
        }
    }
    bga_SetUniqAnimationFlag(0);
}

void stage_CalcAnimationParent(void)
{
    if (ICO_JUN26) {
        stage_CalcAnimationParent_jun26();
        return;
    }
    int i;
    StageAnim *e;
    BgaHeader *entry2;

    if (PAL_AUG6JUN26(graphics_ready, lock_execIcoMisc) != 0) {
        return;
    }
    if (stageAnimCount == 0) {
        return;
    }
    bga_SetUniqAnimationFlag(1);
    e = stageAnimTable;
    for (i = 0; i < stageAnimCount; i++, e++) {
        if ((e->flags.i >> 30) != 0) {
            continue;
        }
        entry2 = e->entry2;
        if (entry2->cut != 0) {
            continue;
        }
        if (BGA_ANIM(entry2)->obj == 0) {
            continue;
        }
        if (systemStatus[0x14 / 4] != 0) {
            continue;
        }
        switch (entry2->mode) {
        case -1: {
            int k;

            for (k = 0; k < e->flags.b.count; k++) {
                char *o = (char *)e->obj[k];
                GOBJ_SUB(o)->disp = 0;
                if (!ICO_JPNKORNTSCAUG6JUN26CNCHN) {
                    if (GOBJ_SUB(o)->nodeNum != 0) {
                        *(int *)GOBJ_SUB(o)->nodeMtx = 0;
                    }
                }
            }
            break;
        }
        case 1:
            _InitCurrentMatrix();
            bga_CalcAnimation(e->entry2, e->entry1->loop, 0);
            break;
        case 0:
            _InitCurrentMatrix();
            bga_CalcAnimation(e->entry2, e->entry1->loop, 1);
            break;
        }
    }
    bga_SetUniqAnimationFlag(0);
}

static void stage_DispAnimation_jun26(void)
{
    int i;
    StageAnim *e;

    if (stageAnimCount == 0) {
        return;
    }

    e = stageAnimTable;
    for (i = 0; i < stageAnimCount; i++, e++) {
        signed char lv;
        int k;

        if (e->flags.b.mode != 0) {
            continue;
        }
        lv = e->entry2->mode;
        if (lv < 0 || lv >= 2) {
            STAGE_HOST_ROW_IDLE(e); /* PC port: not playing, its objects not drawn */
        }
        if (lv == -1) {
            continue;
        }
        if (lv < -1) {
            continue;
        }
        if (lv >= 2) {
            continue;
        }
        for (k = 0; k < e->flags.b.count; k++) {
            Sub15C *d = e->obj[k]->dobj;

            if (d->disp != 0) {
                reg_DispObj(d);
            } else {
                STAGE_HOST_HIDE(d, RD_GAME_HIDE_FLAG); /* PC port: its display flag off */
            }
        }
    }
    bga_DispLightning();
    if (debug_font_flag2 != 0 || (debug_font_flag & 1) != 0) {
        debug_Printf(400, 20, 0xCCCCCC00u, "O:%d", stageAnimObjCount);
    }
    stageAnimObjCount = 0;
}

static void stage_DispAnimation_aug6(void)
{
    int i;
    StageAnim *e;

    if (stageAnimCount == 0) {
        return;
    }

    e = stageAnimTable;
    for (i = 0; i < stageAnimCount; i++, e++) {
        signed char lv;
        int k;

        if ((e->flags.i >> 30) != 0) {
            continue;
        }
        lv = e->entry2->mode;
        if (lv < 0 || lv >= 2) {
            STAGE_HOST_ROW_IDLE(e); /* PC port: not playing, its objects not drawn */
        }
        if (lv == -1) {
            continue;
        }
        if (lv < -1) {
            continue;
        }
        if (lv >= 2) {
            continue;
        }
        for (k = 0; k < e->flags.b.count; k++) {
            Sub15C *d = e->obj[k]->dobj;

            if (d->disp != 0) {
                reg_DispObj(d);
            } else {
                STAGE_HOST_HIDE(d, RD_GAME_HIDE_FLAG); /* PC port: its display flag off */
            }
        }
    }
    bga_DispLightning();
    if (debug_font_flag2 != 0 || (debug_font_flag & 1) != 0) {
        debug_Printf(400, 20, 0xCCCCCC00u, "O:%d", stageAnimObjCount);
    }
    stageAnimObjCount = 0;
}

void stage_DispAnimation(void)
{
    if (ICO_JUN26) {
        stage_DispAnimation_jun26();
        return;
    }
    if (ICO_AUG6) {
        stage_DispAnimation_aug6();
        return;
    }
    int i;
    StageAnim *e;

    if (stageAnimCount == 0) {
        return;
    }

    e = stageAnimTable;
    for (i = 0; i < stageAnimCount; i++, e++) {
        StageAnimDef *entry1 = e->entry1;
        signed char lv;
        int k;

        /* upstream's block leaves out the North American disc (and the
           August 2001 build, a twin above): that disc draws every row,
           and its row 66 is deja_lightning.bga, the dream's room */
        if (!ICO_NTSCAUG6 && entry1->no == PAL_JPNKORCNCHN(0x42, 62)) {
            continue;
        }
        if ((e->flags.i >> 30) != 0) {
            continue;
        }
        lv = e->entry2->mode;
        if (lv < 0 || lv >= 2) {
            STAGE_HOST_ROW_IDLE(e); /* PC port: not playing, its objects not drawn */
        }
        if (lv == -1) {
            continue;
        }
        if (lv < -1) {
            continue;
        }
        if (lv >= 2) {
            continue;
        }
        for (k = 0; k < e->flags.b.count; k++) {
            Sub15C *d = e->obj[k]->dobj;

            if (d->disp != 0) {
                reg_DispObj(d);
            } else {
                STAGE_HOST_HIDE(d, RD_GAME_HIDE_FLAG); /* PC port: its display flag off */
            }
        }
    }
    bga_DispLightning();
}

inline void stage_SetLoopFlag(int key, int loop)
{
    int count = *(volatile int *)&stageAnimCount;
    int i;
    StageAnim *e = stageAnimTable;
    for (i = 0; i < count; i++, e++) {
        /* one int pointer reads the record and then the count; with a record
           pointer and a direct count read the key test becomes a
           branch-likely (measured) */
        /* the row's no and loop by name (StageAnimDef is a host record the
           table loader fills from the ELF table, port/data/tables.c) */
        if (key == e->entry1->no) {
            e->entry1->loop = loop;
            count = *(volatile int *)&stageAnimCount;
        }
    }
}

static inline void stage_SetFrameStep_jun26(int target, int val)
{
    int i;
    StageAnim *e = stageAnimTable;
    for (i = 0; i < stageAnimCount; i++, e++) {
        if (target == e->entry1->no) {
            e->entry2->step = (float)val;
        }
    }
}

inline void stage_SetFrameStep(int target, int val)
{
    if (ICO_JUN26) {
        stage_SetFrameStep_jun26(target, val);
        return;
    }
    int n = stageAnimCount;
    StageAnim *p = stageAnimTable;
    int i;
    if (n <= 0)
        return;
    i = n;
    do {
        StageAnimDef *entry1 = p->entry1;
        if (target == entry1->no) {
            BgaHeader *entry2 = p->entry2;
            entry2->step = (float)val;
        }
        p++;
    } while (--i);
}

static inline void stage_SetParentOfGObj_jun26(int key, void *parent)
{
    int i;
    StageAnim *e = stageAnimTable;
    for (i = 0; i < stageAnimCount; i++, e++) {
        if (key == e->entry1->no) {
            BGA_ANIM(e->entry2)->obj = (struct BgaAnimObj *)((ObjNode *)parent)->obj;
            BGA_ANIM(e->entry2)->idx = ((ObjNode *)parent)->node;
        }
    }
}

inline void stage_SetParentOfGObj(int key, void *parent)
{
    if (ICO_JUN26) {
        stage_SetParentOfGObj_jun26(key, parent);
        return;
    }
    int i;
    int one = 1;
    StageAnim *e = stageAnimTable;
    for (i = 0; i < stageAnimCount; i++) {
        if (key == e->entry1->no) {
            /* the parent link is an object and its node (script.c's
               ParentLink), which the EE moves as one doubleword */
            BGA_ANIM(e->entry2)->obj = (struct BgaAnimObj *)((ObjNode *)parent)->obj;
            BGA_ANIM(e->entry2)->idx = ((ObjNode *)parent)->node;
            BGA_ANIM(e->entry2)->root = one;
        }
        e++;
    }
}

inline void stage_SetParentOfGObjWithLocalRotationFlag(int key, void *parent, int localRotation)
{
    int i;
    StageAnim *e = stageAnimTable;
    for (i = 0; i < stageAnimCount; i++) {
        if (key == e->entry1->no) {
            /* the parent link is an object and its node (script.c's
               ParentLink), which the EE moves as one doubleword */
            BGA_ANIM(e->entry2)->obj = (struct BgaAnimObj *)((ObjNode *)parent)->obj;
            BGA_ANIM(e->entry2)->idx = ((ObjNode *)parent)->node;
            BGA_ANIM(e->entry2)->root = localRotation;
        }
        e++;
    }
}

inline void stage_SetLocalizeGeometry(int key, float *pos, float *rot)
{
    int count = *(volatile int *)&stageAnimCount;
    int i = 0;
    StageAnim *e = stageAnimTable;
    if (count <= 0)
        return;
    do {
        StageAnimDef *entry1 = e->entry1;
        if (key == entry1->no) {
            BgaHeader *entry2;
            BgaAnim *target;
            entry2 = e->entry2;
            target = BGA_ANIM(entry2);
            _CopyVector(target->pos, pos);
            entry2 = e->entry2;
            target = BGA_ANIM(entry2);
            CopyQuaternion(target->quat, rot);
            count = *(volatile int *)&stageAnimCount;
        }
        i++;
        e++;
    } while (i < count);
}

static inline void stage_SetScale_jun26(int key, float scale)
{
    int i;
    int j;
    int k;
    StageAnim *e = stageAnimTable;

    for (i = 0; i < stageAnimCount; i++, e++) {
        if (key == e->entry1->no) {
            if (e->flags.b.mode == 0) {
                for (j = 0; j < e->flags.b.count; j++) {
                    for (k = 0; k < STG_SUB(e->obj[j])->nodeNum; k++) {
                        STG_SUB(e->obj[j])->nodes[k].scale[0] =
                            STG_SUB(e->obj[j])->nodes[k].scale[1] =
                                STG_SUB(e->obj[j])->nodes[k].scale[2] = scale;
                    }
                }
            }
        }
    }
}

void stage_SetScale(int key, float scale)
{
    if (ICO_JUN26) {
        stage_SetScale_jun26(key, scale);
        return;
    }
    int i;
    int j;
    int k;
    StageAnim *e = stageAnimTable;

    for (i = 0; i < stageAnimCount; i++, e++) {
        if (key == e->entry1->no) {
            if ((e->flags.i >> 30) == 0) {
                for (j = 0; j < e->flags.b.count; j++) {
                    for (k = 0; k < STG_SUB(e->obj[j])->nodeNum; k++) {
                        STG_SUB(e->obj[j])->nodes[k].scale[0] =
                            STG_SUB(e->obj[j])->nodes[k].scale[1] =
                                STG_SUB(e->obj[j])->nodes[k].scale[2] = scale;
                    }
                }
            }
        }
    }
}

static float stage_PlayBgAnimation_jun26(int key, float t, void *v, void *q)
{
    int i;
    int k;
    int n = stageAnimCount;
    float r = t;
    StageAnim *e;

    if (n == 0) {
        return 0.0f;
    }
    e = stageAnimTable;
    for (i = 0; i < n; i++, e++) {
        if (key != e->entry1->no) {
            continue;
        }
        if (e->flags.b.mode != 0) {
            continue;
        }
        _CopyVector(BGA_ANIM(e->entry2)->pos, v);
        CopyQuaternion(BGA_ANIM(e->entry2)->quat, q);
        bga_SetFrame(e->entry2, (int)r, 1, e->entry1->loop);
        for (k = 0; k < e->flags.b.count; k++) {
            GOBJ_SUB(e->obj[k])->disp = 1;
        }
        e->entry2->mode = 1;
        _InitCurrentMatrix();
        if (systemStatus[0x14 / 4] != 0) {
            break;
        }
        bga_CalcAnimation(e->entry2, e->entry1->loop, 0);
        r = t + e->entry2->step * (30.0f / ((60 - systemStatus[0] * 10) / systemStatus[1]));
        if (e->entry2->end <= r) {
            r = e->entry1->loop != 0 ? e->entry2->start : -1.0f;
        }
        break;
    }
    e = stageAnimTable;
    for (i = 0; i < stageAnimCount; i++, e++) {
        if (key != e->entry1->no) {
            continue;
        }
        if (e->flags.b.mode != 0) {
            continue;
        }
        for (k = 0; k < e->flags.b.count; k++) {
            Sub15C *d = e->obj[k]->dobj;

            stageAnimObjCount += d->nodeNum;
            reg_DispObj(d);
            d->disp = 0;
        }
        e->entry2->mode = -1;
    }
    return r;
}

static float stage_PlayBgAnimation_aug6(int key, float t, void *v, void *q)
{
    int i;
    int k;
    int n = stageAnimCount;
    float r = t;
    StageAnim *e;

    if (n == 0) {
        return 0.0f;
    }
    e = stageAnimTable;
    for (i = 0; i < n; i++, e++) {
        if (key != e->entry1->no) {
            continue;
        }
        if ((e->flags.i >> 30) != 0) {
            continue;
        }
        _CopyVector(BGA_ANIM(e->entry2)->pos, v);
        CopyQuaternion(BGA_ANIM(e->entry2)->quat, q);
        bga_SetFrame(e->entry2, (int)r, 1, e->entry1->loop);
        for (k = 0; k < e->flags.b.count; k++) {
            GOBJ_SUB(e->obj[k])->disp = 1;
        }
        e->entry2->mode = 1;
        _InitCurrentMatrix();
        if (systemStatus[0x14 / 4] != 0) {
            break;
        }
        bga_CalcAnimation(e->entry2, e->entry1->loop, 0);
        r = t + e->entry2->step * (30.0f / ((60 - systemStatus[0] * 10) / systemStatus[1]));
        if (e->entry2->end <= r) {
            r = e->entry1->loop != 0 ? e->entry2->start : -1.0f;
        }
        break;
    }
    e = stageAnimTable;
    for (i = 0; i < stageAnimCount; i++, e++) {
        if (key != e->entry1->no) {
            continue;
        }
        if ((e->flags.i >> 30) != 0) {
            continue;
        }
        for (k = 0; k < e->flags.b.count; k++) {
            Sub15C *d = e->obj[k]->dobj;

            stageAnimObjCount += d->nodeNum;
            reg_DispObj(d);
            d->disp = 0;
        }
        e->entry2->mode = -1;
    }
    return r;
}

float stage_PlayBgAnimation(int key, float t, void *v, void *q)
{
    if (ICO_JUN26) {
        return stage_PlayBgAnimation_jun26(key, t, v, q);
    }
    if (ICO_AUG6) {
        return stage_PlayBgAnimation_aug6(key, t, v, q);
    }
    int i;
    int k;
    int n = stageAnimCount;
    float r = t;
    float f;
    StageAnim *e;

    if (n == 0) {
        return 0.0f;
    }
    e = stageAnimTable;
    for (i = 0; i < n; i++, e++) {
        if (key != e->entry1->no) {
            continue;
        }
        if ((e->flags.i >> 30) != 0) {
            continue;
        }
        _CopyVector(BGA_ANIM(e->entry2)->pos, v);
        CopyQuaternion(BGA_ANIM(e->entry2)->quat, q);
        bga_SetFrame(e->entry2, (int)r, 1, e->entry1->loop);
        for (k = 0; k < e->flags.b.count; k++) {
            GOBJ_SUB(e->obj[k])->disp = 1;
        }
        if (systemStatus[0x14 / 4] != 0) {
            break;
        }
        /* upstream's block names the North American disc with these:
           its step is the frame-rate formula, not the 50 Hz factor */
        if (ICO_JPNKORNTSCCNCHN) {
            r = t + e->entry2->step * (30.0f / ((60 - systemStatus[0] * 10) / systemStatus[1]));
        } else {
            f = e->entry2->step;
            if (systemStatus[0] != 0) {
                r = t + f * 1.2075409f;
            } else {
                r = t + f;
            }
        }
        if (e->entry2->end <= r) {
            r = e->entry1->loop != 0 ? e->entry2->start : -1.0f;
        }
        break;
    }
    e = stageAnimTable;
    for (i = 0; i < stageAnimCount; i++, e++) {
        if (key != e->entry1->no) {
            continue;
        }
        if ((e->flags.i >> 30) != 0) {
            continue;
        }
        for (k = 0; k < e->flags.b.count; k++) {
            Sub15C *d = e->obj[k]->dobj;

            reg_DispObj(d);
            d->disp = 0;
        }
        e->entry2->mode = -1;
    }
    return r;
}

static float stage_PlayBgAnimationDissolve_ntsc(int key, void *v, void *q, float t, float dv)
{
    int i;
    int k;
    int m;
    float r = t;
    StageAnim *e;

    if (stageAnimCount == 0) {
        return 0.0f;
    }
    for (i = 0, e = stageAnimTable; i < stageAnimCount; i++, e++) {
        if (key != e->entry1->no) {
            continue;
        }
        if ((e->flags.i >> 30) != 0) {
            continue;
        }
        _CopyVector(BGA_ANIM(e->entry2)->pos, v);
        CopyQuaternion(BGA_ANIM(e->entry2)->quat, q);
        bga_SetFrame(e->entry2, (int)r, 1, e->entry1->loop);
        for (k = 0; k < e->flags.b.count; k++) {
            e->obj[k]->dobj->disp = 1;
        }
        if (systemStatus[0x14 / 4] != 0) {
            break;
        }
        r = t + e->entry2->step * (30.0f / ((60 - systemStatus[0] * 10) / systemStatus[1]));
        if (e->entry2->end <= r) {
            r = e->entry1->loop != 0 ? e->entry2->start : -1.0f;
        }
        break;
    }
    for (i = 0, e = stageAnimTable; i < stageAnimCount; i++, e++) {
        if (key != e->entry1->no) {
            continue;
        }
        if ((e->flags.i >> 30) != 0) {
            continue;
        }
        stageAnimDebugHook();
        for (k = 0; k < e->flags.b.count; k++) {
            Sub15C *d = e->obj[k]->dobj;

            for (m = 0; m < d->nodeNum; m++) {
                d->nodes[m].alpha = dv;
            }
            reg_DispObj(d);
            d->disp = 0;
            stageAnimDebugHook();
        }
        stageAnimDebugHook();
        e->entry2->mode = -1;
    }
    return r;
}

static float stage_PlayBgAnimationDissolve_jun26(int key, void *v, void *q, float t, float dv)
{
    int i;
    int k;
    int m;
    int n = stageAnimCount;
    float r = t;
    StageAnim *e;

    if (n == 0) {
        return 0.0f;
    }
    e = stageAnimTable;
    for (i = 0; i < n; i++, e++) {
        if (key != e->entry1->no) {
            continue;
        }
        if (e->flags.b.mode != 0) {
            continue;
        }
        _CopyVector(BGA_ANIM(e->entry2)->pos, v);
        CopyQuaternion(BGA_ANIM(e->entry2)->quat, q);
        bga_SetFrame(e->entry2, (int)r, 1, e->entry1->loop);
        for (k = 0; k < e->flags.b.count; k++) {
            e->obj[k]->dobj->disp = 1;
        }
        e->entry2->mode = 1;
        _InitCurrentMatrix();
        if (systemStatus[0x14 / 4] != 0) {
            break;
        }
        bga_CalcAnimation(e->entry2, e->entry1->loop, 0);
        r = t + e->entry2->step * (30.0f / ((60 - systemStatus[0] * 10) / systemStatus[1]));
        if (e->entry2->end <= r) {
            r = e->entry1->loop != 0 ? e->entry2->start : -1.0f;
        }
        break;
    }
    e = stageAnimTable;
    for (i = 0; i < stageAnimCount; i++, e++) {
        if (key != e->entry1->no) {
            continue;
        }
        if (e->flags.b.mode != 0) {
            continue;
        }
        for (k = 0; k < e->flags.b.count; k++) {
            Sub15C *d = e->obj[k]->dobj;

            for (m = 0; m < d->nodeNum; m++) {
                d->nodes[m].alpha = dv;
            }
            stageAnimObjCount += d->nodeNum;
            reg_DispObj(d);
            d->disp = 0;
        }
        e->entry2->mode = -1;
    }
    return r;
}

static float stage_PlayBgAnimationDissolve_aug6(int key, void *v, void *q, float t, float dv)
{
    int i;
    int k;
    int m;
    int n = stageAnimCount;
    float r = t;
    StageAnim *e;

    if (n == 0) {
        return 0.0f;
    }
    e = stageAnimTable;
    for (i = 0; i < n; i++, e++) {
        if (key != e->entry1->no) {
            continue;
        }
        if ((e->flags.i >> 30) != 0) {
            continue;
        }
        _CopyVector(BGA_ANIM(e->entry2)->pos, v);
        CopyQuaternion(BGA_ANIM(e->entry2)->quat, q);
        bga_SetFrame(e->entry2, (int)r, 1, e->entry1->loop);
        for (k = 0; k < e->flags.b.count; k++) {
            e->obj[k]->dobj->disp = 1;
        }
        e->entry2->mode = 1;
        _InitCurrentMatrix();
        if (systemStatus[0x14 / 4] != 0) {
            break;
        }
        bga_CalcAnimation(e->entry2, e->entry1->loop, 0);
        r = t + e->entry2->step * (30.0f / ((60 - systemStatus[0] * 10) / systemStatus[1]));
        if (e->entry2->end <= r) {
            r = e->entry1->loop != 0 ? e->entry2->start : -1.0f;
        }
        break;
    }
    e = stageAnimTable;
    for (i = 0; i < stageAnimCount; i++, e++) {
        if (key != e->entry1->no) {
            continue;
        }
        if ((e->flags.i >> 30) != 0) {
            continue;
        }
        for (k = 0; k < e->flags.b.count; k++) {
            Sub15C *d = e->obj[k]->dobj;

            for (m = 0; m < d->nodeNum; m++) {
                d->nodes[m].alpha = dv;
            }
            stageAnimObjCount += d->nodeNum;
            reg_DispObj(d);
            d->disp = 0;
        }
        e->entry2->mode = -1;
    }
    return r;
}

float stage_PlayBgAnimationDissolve(int key, void *v, void *q, float t, float dv)
{
    if (ICO_JUN26) {
        return stage_PlayBgAnimationDissolve_jun26(key, v, q, t, dv);
    }
    if (ICO_NTSC) {
        return stage_PlayBgAnimationDissolve_ntsc(key, v, q, t, dv);
    }
    if (ICO_AUG6) {
        return stage_PlayBgAnimationDissolve_aug6(key, v, q, t, dv);
    }
    int i;
    int k;
    int m;
    float r = t;
    float f;
    StageAnim *e;

    if (stageAnimCount == 0) {
        return 0.0f;
    }
    for (i = 0, e = stageAnimTable; i < stageAnimCount; i++, e++) {
        if (key != e->entry1->no) {
            continue;
        }
        if ((e->flags.i >> 30) != 0) {
            continue;
        }
        _CopyVector(BGA_ANIM(e->entry2)->pos, v);
        CopyQuaternion(BGA_ANIM(e->entry2)->quat, q);
        bga_SetFrame(e->entry2, (int)r, 1, e->entry1->loop);
        for (k = 0; k < e->flags.b.count; k++) {
            e->obj[k]->dobj->disp = 1;
        }
        if (systemStatus[0x14 / 4] != 0) {
            break;
        }
        if (ICO_JPNKORCNCHN) {
            r = t + e->entry2->step * (30.0f / ((60 - systemStatus[0] * 10) / systemStatus[1]));
        } else {
            f = e->entry2->step;
            if (systemStatus[0] != 0) {
                r = t + f * 1.2075409f;
            } else {
                r = t + f;
            }
        }
        if (e->entry2->end <= r) {
            r = e->entry1->loop != 0 ? e->entry2->start : -1.0f;
        }
        break;
    }
    for (i = 0, e = stageAnimTable; i < stageAnimCount; i++, e++) {
        if (key != e->entry1->no) {
            continue;
        }
        if ((e->flags.i >> 30) != 0) {
            continue;
        }
        stageAnimDebugHook();
        for (k = 0; k < e->flags.b.count; k++) {
            Sub15C *d = e->obj[k]->dobj;

            for (m = 0; m < d->nodeNum; m++) {
                d->nodes[m].alpha = dv;
            }
            reg_DispObj(d);
            d->disp = 0;
            stageAnimDebugHook();
        }
        stageAnimDebugHook();
        e->entry2->mode = -1;
    }
    return r;
}

static BgaPlayNode *stage_MakePlayBgAnimation_jun26(int key)
{
    int i;
    int found = -1;
    float f = 1.0f;
    unsigned short num = 0;
    StageAnim *e = stageAnimTable;
    BgaPlayNode *p;

    for (i = 0; i < stageAnimCount; i++, e++) {
        if (key == e->entry1->no) {
            found = i;
            num = e->flags.b.play++;
            f = e->entry2->start;
            break;
        }
    }

    if (found == -1) {
        /* "the given ID does not exist, or its animation is not loaded" */
        debug_StdPrintfDummy("指定したIDが存在しないか、アニメーションが読み込まれていません.\n");
        return 0;
    }

    /* BgaPlayNode is 64 bytes on the EE and 80 on a 64-bit host (its list
       links are pointers): the BgAnimation.c idiom keeps the EE's 64 */
    p = iosMallocDebug(ios_partition_seki, sizeof(BgaPlayNode) > 64 ? sizeof(BgaPlayNode) : 64,
                       __FILE__, 1312);
    if (p == 0) {
        /* "cannot allocate memory for the stage segment (heap exhausted)" */
        debug_StdPrintfDummy("ステージセグメントにメモリが確保できません.(ヒープメモリ不足)\n");
        return 0;
    }

    p->no = key;
    p->play = 1;
    p->num = num;
    p->frame = f;
    p->speed = 1.0f;
    p->scale = 1.0f;
    if (bgaPlayList != 0) {
        bgaPlayList->prev = p;
    }
    p->prev = 0;
    p->next = bgaPlayList;
    bgaPlayCount++;
    bgaPlayList = p;
    return p;
}

static BgaPlayNode *stage_MakePlayBgAnimation_aug6(int key)
{
    int i;
    int found = -1;
    float f = 1.0f;
    short num = 0;
    StageAnim *e = stageAnimTable;
    BgaPlayNode *p;

    for (i = 0; i < stageAnimCount; i++, e++) {
        StageAnimDef *entry1 = e->entry1;

        if (key == entry1->no) {
            found = i;
            {
                int w = e->flags.i;

                int t = (w << 2) >> 22;

                e->flags.i = (w & 0xC00FFFFF) | (((t + 1) & 0x3FF) << 20);
                num = (short)t;
            }
            f = e->entry2->start;
            break;
        }
    }

    if (found == -1) {
        /* "the given ID does not exist, or its animation is not loaded" */
        debug_StdPrintfDummy("指定したIDが存在しないか、アニメーションが読み込まれていません.\n");
        return 0;
    }

    /* BgaPlayNode is 64 bytes on the EE and 80 on a 64-bit host (its list
       links are pointers): the BgAnimation.c idiom keeps the EE's 64 */
    p = iosMallocDebug(ios_partition_seki, sizeof(BgaPlayNode) > 64 ? sizeof(BgaPlayNode) : 64,
                       __FILE__, 1429);
    if (p == 0) {
        /* "cannot allocate memory for the stage segment (heap exhausted)" */
        debug_StdPrintfDummy("ステージセグメントにメモリが確保できません.(ヒープメモリ不足)\n");
        return 0;
    }

    ((PlayWord *)p)->l = ((((PlayWord *)p)->l & ~0x3FFF) | (key & 0x3FFF) | 0x4000) & ~0x8000;
    p->num = num;
    p->frame = f;
    p->speed = 1.0f;
    p->scale = 1.0f;
    if (bgaPlayList != 0) {
        bgaPlayList->prev = p;
    }
    p->prev = 0;
    p->next = bgaPlayList;
    bgaPlayCount++;
    bgaPlayList = p;
    return p;
}

BgaPlayNode *stage_MakePlayBgAnimation(int key)
{
    if (ICO_JUN26) {
        return stage_MakePlayBgAnimation_jun26(key);
    }
    if (ICO_AUG6) {
        return stage_MakePlayBgAnimation_aug6(key);
    }
    int i;
    int found = -1;
    float f = 1.0f;
    short num = 0;
    StageAnim *e = stageAnimTable;
    BgaPlayNode *p;

    for (i = 0; i < stageAnimCount; i++, e++) {
        StageAnimDef *entry1 = e->entry1;

        if (key == entry1->no) {
            found = i;
            {
                int w = e->flags.i;

                int t = (w << 2) >> 22;

                e->flags.i = (w & 0xC00FFFFF) | (((t + 1) & 0x3FF) << 20);
                num = (short)t;
            }
            f = e->entry2->start;
            break;
        }
    }

    if (found == -1) {
        /* "the given ID does not exist, or its animation is not loaded" */
        debug_StdPrintfDummy("指定したIDが存在しないか、アニメーションが読み込まれていません.\n");
        return 0;
    }

    /* BgaPlayNode is 64 bytes on the EE and 80 on a 64-bit host (its list
       links are pointers): the BgAnimation.c idiom keeps the EE's 64 */
    p = iosMallocDebug(ios_partition_seki, sizeof(BgaPlayNode) > 64 ? sizeof(BgaPlayNode) : 64,
                       __FILE__, LN(1494, 1481, 1481, 1450, 1429, 1429, 1481, 1481));
    if (p == 0) {
        /* "cannot allocate memory for the stage segment (heap exhausted)" */
        debug_StdPrintfDummy("ステージセグメントにメモリが確保できません.(ヒープメモリ不足)\n");
        return 0;
    }

    ((PlayWord *)p)->l = ((((PlayWord *)p)->l & ~0x3FFF) | (key & 0x3FFF) | 0x4000) & ~0x8000;
    p->num = num;
    p->frame = f;
    p->speed = 1.0f;
    p->scale = 1.0f;
    if (bgaPlayList != 0) {
        bgaPlayList->prev = p;
    }
    p->prev = 0;
    p->next = bgaPlayList;
    bgaPlayList = p;
    return p;
}

void stage_KillPlayBgAnimation(BgaPlayNode **self)
{
    BgaPlayNode *node = *self;
    BgaPlayNode *next;
    BgaPlayNode *prev;
    if (node == 0)
        return;
    next = node->prev;
    if (next != 0) {
        next->next = node->next;
    } else {
        bgaPlayList = node->next;
        node = *self;
    }
    prev = node->next;
    if (prev != 0) {
        prev->prev = node->prev;
    }
    if (bgaPlayList != 0) {
        bgaPlayList->prev = 0;
    }
    if (ICO_AUG6JUN26) {
        bgaPlayCount--;
    }
    freeseki(*self);
}

inline void stage_KillPlayBgAnimationIfOverMaxCount(int key, int maxCount)
{
    AnimNode *p = (AnimNode *)bgaPlayList;
    int count = 0;
    while (p != 0) {
        long long v = p->bits;
        if ((((unsigned short)v << 18) >> 18) == key) {
            if (!(v & 0x8000)) {
                count++;
                if (maxCount < count) {
                    p->bits = v | 0x8000;
                }
            }
        }
        p = p->next;
    }
}

/* Inlined twice in stage_DispBgAnimation and twice in
 * stage_DispBgAnimationNoFinish. */
static inline void stage_SetBgAnimationPlayNode(BgaPlayNode *node, int key) /* derived name */
{
    int i;
    int k;
    StageAnim *e;

    for (i = 0, e = stageAnimTable; i < stageAnimCount; i++, e++) {
        if (key == e->entry1->no) {
            if ((e->flags.i >> 30) == 0) {
                for (k = 0; k < e->flags.b.count; k++) {
                    *(void **)(*(char **)&e->obj[k]->dobj + 0x850) = node;
                }
            }
        }
    }
}

static int stage_DispBgAnimation_jun26(BgaPlayNode **self)
{
    if (*self == 0) {
        return -1;
    }
    if ((*self)->no == -1) {
        return 0;
    }
    if ((*self)->scale != 1.0f) {
        stage_SetScale((*self)->no, (*self)->scale);
    }
    if ((*self)->speed == 1.0f) {
        stage_SetBgAnimationPlayNode(*self, (*self)->no);
        (*self)->frame =
            stage_PlayBgAnimation((*self)->no, (*self)->frame, (*self)->pos, (*self)->rot);
    } else {
        stage_SetBgAnimationPlayNode(*self, (*self)->no);
        (*self)->frame = stage_PlayBgAnimationDissolve((*self)->no, (*self)->pos, (*self)->rot,
                                                       (*self)->frame, (*self)->speed);
    }
    (*self)->play = 0;
    if ((*self)->frame == -1.0f) {
        stage_KillPlayBgAnimation(self);
        *self = 0;
        return -1;
    }
    return 0;
}

int stage_DispBgAnimation(BgaPlayNode **self)
{
    if (ICO_JUN26) {
        return stage_DispBgAnimation_jun26(self);
    }
    if (*self == 0) {
        return -1;
    }
    if ((*self)->kill) {
        stage_KillPlayBgAnimation(self);
        *self = 0;
        return -1;
    }
    if ((*self)->scale != 1.0f) {
        stage_SetScale((*self)->no, (*self)->scale);
    }
    if ((*self)->speed == 1.0f) {
        stage_SetBgAnimationPlayNode(*self, (*self)->no);
        (*self)->frame =
            stage_PlayBgAnimation((*self)->no, (*self)->frame, (*self)->pos, (*self)->rot);
    } else {
        stage_SetBgAnimationPlayNode(*self, (*self)->no);
        (*self)->frame = stage_PlayBgAnimationDissolve((*self)->no, (*self)->pos, (*self)->rot,
                                                       (*self)->frame, (*self)->speed);
    }
    (*self)->play = 0;
    if ((*self)->frame == -1.0f) {
        stage_KillPlayBgAnimation(self);
        *self = 0;
        return -1;
    }
    return 0;
}

int stage_DispBgAnimationNoFinish(BgaPlayNode **self)
{
    int i;
    StageAnim *e;

    if (*self == 0) {
        return -1;
    }
    if ((*self)->kill) {
        stage_KillPlayBgAnimation(self);
        *self = 0;
        return -1;
    }
    if ((*self)->scale != 1.0f) {
        stage_SetScale((*self)->no, (*self)->scale);
    }
    if ((*self)->speed == 1.0f) {
        stage_SetBgAnimationPlayNode(*self, (*self)->no);
        (*self)->frame =
            stage_PlayBgAnimation((*self)->no, (*self)->frame, (*self)->pos, (*self)->rot);
    } else {
        stage_SetBgAnimationPlayNode(*self, (*self)->no);
        (*self)->frame = stage_PlayBgAnimationDissolve((*self)->no, (*self)->pos, (*self)->rot,
                                                       (*self)->frame, (*self)->speed);
    }
    (*self)->play = 0;
    if ((*self)->frame == -1.0f) {
        for (i = 0, e = stageAnimTable; i < stageAnimCount; i++, e++) {
            if ((*self)->no == e->entry1->no) {
                if ((e->flags.i >> 30) == 0) {
                    /* a jump to the function's exit, the way Light.c leaves
                       its loops (goto found) */
                    (*self)->frame = e->entry2->end;
                    goto end;
                }
            }
        }
    }
end:
    return 0;
}

static void stage_SetCameraForceOff(void)
{
    bga_SetCameraForceOff();
}

#ifdef ICO_RD

/* PC port: the BGA header of stage animation row key when this stage set the
   row up (stage_Init: a row the stage's layout plays whose data is a BGA),
   else NULL; the record lookup of stage_SetLoopFlag.  Photo mode's Deja vu
   evaluates the Film effect's noise animation through it
   (port/game/photo_view.c) */
struct BgaHeader *stage_HostBgaHeader(int key)
{
    int i;
    StageAnim *e = stageAnimTable;

    for (i = 0; i < stageAnimCount; i++, e++) {
        if (key == e->entry1->no && (e->flags.i >> 30) == 0) {
            return e->entry2;
        }
    }
    return 0;
}

#endif
