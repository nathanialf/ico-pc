#include "typedef.h"
#include "backStage.h"
#include "debug.h"
#include "boyact.h"
#include "generator.h"
#include "gv.h"
#include "lws_kyomi.h"
#include "gflag.h"
#include "itou_gflag.h"
#include "geometryManager.h"
#include "matrixDrive.h"
#include "motionManager2.h"
#include <libvu0.h>
#include <math.h>
#include "Matrix.h"
#include "gamesys.h"
#include <string.h>
#include "main.h"

typedef struct { /* field names derived */
    int start;
    int end;
    int no;
    int stage;
} GamesysObjInfoReq; /* derived name */

typedef union { /* field names derived */
    long long flag;
    GamesysObjInfo info;
} GamesysObjInfoFlag; /* derived name */

static void gamesysVersionLoad(GamesysMemCursor *self);
static void gamesysVersionSave(GamesysMemCursor *self);
void gamesysObjInfoLoad(GamesysMemCursor *h);
void gamesysObjInfoSave(GamesysMemCursor *h);
static void gamesysGeneratorInfoLoad(GamesysMemCursor *self);
static void gamesysGeneratorInfoSave(GamesysMemCursor *self);
static void gamesysHintInfoLoad(GamesysMemCursor *self);
static void gamesysHintInfoSave(GamesysMemCursor *self);
static void gamesysCharacterInfoLoad(GamesysMemCursor *self);
static void gamesysCharacterInfoSave(GamesysMemCursor *self);

/* .data: the build stamp written into the save area and compared against
   the one the card holds; the save area's handler table, a load and a save
   handler per record, which gamesysMemoryLoad and gamesysMemorySave walk to
   the zero pair; the per-stage exit times; the object-info records; the save
   image itself.  The buffers are zero-initialised, so they sit in .data. */

char stamp_str_kor[] = "10/23/01 17:47:13";

char stamp_str_jpn[] = "10/23/01 02:02:43";

char stamp_str_pal[] = "12/12/01 17:53:37";

/* each disc compares its own build stamp against the save area's */
char stamp_str_ntsc[] = "08/18/01 22:22:20";

char stamp_str_aug6[] = "08/07/01 14:51:53";

char stamp_str_jun26[] = "06/26/01 20:00:06";

/* Keep the new stamp out of the writable game data saved by earlier builds. */
#define stamp_str_chn "09/17/03 15:59:46"

#define stamp_str                                                                                  \
    PAL_JPN_KORCN_NTSC_AUG6_JUN26_CHN(stamp_str_pal, stamp_str_jpn, stamp_str_kor, stamp_str_ntsc, \
                                      stamp_str_aug6, stamp_str_jun26, stamp_str_chn)

void *gameSysMemoryFuncList[] = {
    gamesysVersionLoad,
    gamesysVersionSave,
    gflagLoad,
    gflagSave,
    gamesysObjInfoLoad,
    gamesysObjInfoSave,
    gamesysGeneratorInfoLoad,
    gamesysGeneratorInfoSave,
    gamesysHintInfoLoad,
    gamesysHintInfoSave,
    gamesysCharacterInfoLoad,
    gamesysCharacterInfoSave,
    backStageLoad,
    backStageSave,
    itouGflagLoad,
    itouGflagSave,
    0,
    0,
};

/* Sized for the European disc's 106 stages; the Japanese disc has 104 and saves
   0x1A0 bytes of it (gamesysObjInfoSave, gamesysObjInfoLoad). */
int gamesysStageExitTime[106] = {0};

/* the save records as gamesys keeps them, on quadword boundaries: pos and rot
   are vectors */
typedef GamesysObjInfo GamesysObjRec __attribute__((aligned(16))); /* derived name */

GamesysObjRec gameSysObjInfo[182] = {0};

char gameSysMainSaveBuff[25596] = {0};

static inline GamesysObjInfo *gamesysObjInfoSearch(GamesysObjInfoReq *req,
                                                   int no) /* derived name */
{
    int i;

    for (i = req->start; i < req->end; i++) {
        if (gameSysObjInfo[i].no == no) {
            break;
        }
    }
    if (i == req->end) {
        return 0;
    }
    return &gameSysObjInfo[i];
}

void gamesysObjInfoInit(void)
{
    int i;

    for (i = 0; i <= PAL_JUN26(181, 121); i++) {
        gameSysObjInfo[i].no = 0;
        gameSysObjInfo[i].stage = 0xFFFF;
    }

    memset((char *)gamesysStageExitTime, 0, PAL_JPNKORNTSCAUG6CNCHN_JUN26(0x1A8, 0x1A0, 412));
    backStageProcessInit();
}

/* .sdata: the frame clock the object records are stamped with, the
   stage the heroine's record was last seen in, the other-stage kidnap flag
   backStage keeps, the save-version mismatch flag and the object-buffer
   overflow flag (declared in gamesys.h, but the stage). */
int gamesysTimeCount = 0;

void gamesysObjInfoSave(GamesysMemCursor *h)
{
    char *p;
    int save;

    gamesysMemoryHandlerWrite(h, &gamesysTimeCount, 4);

    p = (char *)gameSysObjInfo;

    save = (int)(*(long long *)(p + 0x40) >> 1) & 1;
    *(long long *)(p + 0x40) = *(long long *)(p + 0x40) | 2;

    gamesysMemoryHandlerWrite(h, p, PAL_JUN26(0x2D80, 7808));

    *(long long *)(p + 0x40) = (*(long long *)(p + 0x40) & -3) | ((long long)save << 1);

    gamesysMemoryHandlerWrite(h, gamesysStageExitTime,
                              PAL_JPNKORNTSCAUG6CNCHN_JUN26(0x1A8, 0x1A0, 412));
}

void gamesysObjInfoLoad(GamesysMemCursor *h)
{
    gamesysMemoryHandlerRead(h, &gamesysTimeCount, 4);
    gamesysMemoryHandlerRead(h, gameSysObjInfo, PAL_JUN26(0x2D80, 7808));
    gamesysMemoryHandlerRead(h, gamesysStageExitTime,
                             PAL_JPNKORNTSCAUG6CNCHN_JUN26(0x1A8, 0x1A0, 412));
}

/* unsigned */
static unsigned short gamesysGirlStage = 0; /* derived name */

int gamesysAnotherStageTsuresari = 0;

static inline GamesysObjInfo *
gamesysObjInfoOldestSearch_jun26(GamesysObjInfoReq *req) /* derived name */
{
    GamesysObjInfo *p;
    int i;
    int k;
    unsigned int t;

    p = gamesysObjInfoSearch(req, 0);
    if (p == 0) {
        k = -1;
        t = 0xFFFFFFFF;
        for (i = req->start; i < req->end; i++) {
            p = &gameSysObjInfo[i];
            if ((unsigned int)p->time < t && req->stage != stage_no &&
                req->stage != gamesysGirlStage) {
                t = p->time;
                k = i;
            }
        }
        if (k < 0) {
            debug_StdPrintfDummy("gamesysObjInfoEmptyAreaSearch not area found");
            return 0;
        }
        p = &gameSysObjInfo[k];
    }
    ((GamesysObjInfoFlag *)p)->flag &= ~2;
    return p;
}

/* gamesysObjInfoEmptyAreaSearch's body: search for an empty record, else the
 * oldest one, clear flag bit 1, return it; called after a search by number. */
static inline GamesysObjInfo *gamesysObjInfoOldestSearch(GamesysObjInfoReq *req) /* derived name */
{
    if (ICO_JUN26) {
        return gamesysObjInfoOldestSearch_jun26(req);
    }
    GamesysObjInfo *p;
    int i;
    int k;
    unsigned int t;

    p = gamesysObjInfoSearch(req, 0);
    if (p == 0) {
        k = -1;
        t = 0xFFFFFFFF;
        for (i = req->start; i < req->end; i++) {
            p = &gameSysObjInfo[i];
            if ((unsigned int)p->time < t && p->stage != stage_no && p->stage != gamesysGirlStage) {
                t = p->time;
                k = i;
            }
        }
        if (k < 0) {
            debug_StdPrintfDummy("gamesysObjInfoEmptyAreaSearch not area found");
            return 0;
        }
        p = &gameSysObjInfo[k];
    }
    ((GamesysObjInfoFlag *)p)->flag &= ~2;
    return p;
}

static GamesysObjInfo *gamesysObjInfoEmptyAreaSearch(GamesysObjInfoReq *req)
{
    GamesysObjInfo *p;

    p = gamesysObjInfoSearch(req, req->no);
    if (p == 0) {
        p = gamesysObjInfoOldestSearch(req);
        if (p == 0) {
            return 0;
        }
        p->no = req->no;
        p->stage = req->stage;
        p->time = gamesysTimeCount;
    }
    return p;
}

GamesysObjInfo *gamesysObjInfoBaseSet(GObj *self, int stage)
{
    GamesysObjInfoReq req;
    float dir[4];
    float m[16];
    float v[4];
    GamesysObjInfo *p;
    /* the default arm writes the range through the record pointer, every other
       arm writes the record directly */
    GamesysObjInfoReq *r = &req;

    req.no = self->labelId;
    req.stage = stage;

    switch (self->kind) {
    case 1:
        req.start = 0;
        req.end = 1;
        break;
    case 2:
        req.start = 1;
        req.end = 2;
        break;
    case 4:
        req.start = 2;
        req.end = 22;
        break;
    case 15:
        req.start = 22;
        req.end = 42;
        break;
    default:
        r->start = 42;
        r->end = PAL_JUN26(182, 122);
        break;
    }

    p = gamesysObjInfoEmptyAreaSearch(&req);
    if (p != 0 && ((int)(((GamesysObjInfoFlag *)p)->flag >> 1) & 1) == 0) {
        GetRootPosition(p->pos, self);
        _GetMotionDirection(dir, self);
        p->rot[1] =
            -((float)(int)(_GetDirection(dir) / 3.14159274f * 180.0f) * 3.14159274f / 180.0f);
        p->rot[0] = p->rot[2] = 0.0f;
        if (!ICO_JUN26) {
            if (self->kind == 0x11 && stage_no == 0xB) {
                p->rot[1] =
                    (float)(int)(_GetDirection(dir) / 3.14159274f * 180.0f) * 3.14159274f / 180.0f;
            }
        }
        if (self->kind == 0xE) {
            memset((char *)v, 0, 0x10);
            v[2] = 1.0f;
            GetRootMatrix(m, self);
            v[3] = 0.0f;
            sceVu0ApplyMatrix(v, m, v);
            p->rot[1] =
                (float)(int)(_GetDirection(v) / 3.14159274f * 180.0f) * 3.14159274f / 180.0f;
            if (!ICO_JUN26) {
                p->rot[0] = -atan2f(v[1], _Sqrt(1.0f - v[1] * v[1]));
            }
        }
    } else {
        debug_StdPrintfDummy("gamesys: gamesysObjInfoPosSet:%d - %d \n", req.start, req.end);
    }
    return p;
}

static void gamesysBackStageProcess_jun26(void)
{
    gamesysTimeCount++;
    backStageProcessMain();
}

void gamesysBackStageProcess(void)
{
    if (ICO_JUN26) {
        gamesysBackStageProcess_jun26();
        return;
    }
    if (gameSysObjInfo[1].no == PAL_NTSC_AUG6JUN26(148, 131, 130)) {
        gamesysGirlStage = gameSysObjInfo[1].stage;
    }
    gamesysTimeCount++;
    backStageProcessMain();
}

void gamesysMemoryHandlerWrite(GamesysMemCursor *self, void *src, int size)
{
    if (src != 0) {
        memcpy(self->base + self->offset, src, size);
    }
    self->offset += size;
    debug_StdPrintfDummy("write size %d\n", self->offset);
}

static void gamesysGeneratorInfoSave(GamesysMemCursor *self)
{
    int *buf;
    int size;

    MakeGeneratorPacket();
    buf = GetbufpGeneratorPacket();
    size = GetsizeGeneratorPacket();
    gamesysMemoryHandlerWrite(self, buf, size);
}

static void gamesysGeneratorInfoLoad(GamesysMemCursor *self)
{
    int *s1 = GetbufpGeneratorPacket();
    int s2 = GetsizeGeneratorPacket();
    if (s1 != 0) {
        memcpy(s1, self->base + self->offset, s2);
    }
    self->offset += s2;
    return ReadGeneratorPacket();
}

static void gamesysHintInfoSave(GamesysMemCursor *self)
{
    char *buf;
    int size;

    /* PC port: the USA disc and the August 2001 preview have no hint system and no
       hint section in the save (their gameSysMemoryFuncList has no hint pair) */
    if (ICO_NTSCAUG6JUN26) {
        return;
    }

    MakeHintSaveInfo();
    buf = GetBuffHintSaveInfo();
    size = GetSizeHintSaveInfo();
    gamesysMemoryHandlerWrite(self, buf, size);
}

static void gamesysHintInfoLoad(GamesysMemCursor *self)
{
    char *s1 = GetBuffHintSaveInfo();
    int s2 = GetSizeHintSaveInfo();

    /* PC port: no hint section on the USA disc and the August 2001 preview (above) */
    if (ICO_NTSCAUG6JUN26) {
        return;
    }
    if (s1 != 0) {
        memcpy(s1, self->base + self->offset, s2);
    }
    self->offset += s2;
    return ReadHintSaveInfo();
}

static void gamesysCharacterInfoSave(GamesysMemCursor *self)
{
    int *buf;
    int size;

    MakeCharacterPacket();
    buf = GetbufpCharacterPacket();
    size = GetsizeCharacterPacket();
    gamesysMemoryHandlerWrite(self, buf, size);
}

static void gamesysCharacterInfoLoad(GamesysMemCursor *self)
{
    int *s1 = GetbufpCharacterPacket();
    int s2 = GetsizeCharacterPacket();
    if (s1 != 0) {
        memcpy(s1, self->base + self->offset, s2);
    }
    self->offset += s2;
    return ReadCharacterPacket();
}

void gamesysNObjInfoInit(void)
{
    int mask = 0xFFFF;
    char *p = (char *)gameSysObjInfo;
    int i = 0x8B;
    p += 0xA80;
    do {
        *(short *)(p + 2) = 0;
        *(short *)(p + 4) = (short)mask;
        p += 0x40;
        i--;
    } while (i >= 0);
}

void gamesysObjInfoStageInitFlagCls(void)
{
    long long mask = -2LL;
    long long *p = (long long *)gameSysObjInfo;
    int i = PAL_JUN26(0xB5, 121);
    do {
        *p &= mask;
        p = (long long *)((char *)p + 0x40);
        i--;
    } while (i >= 0);
}

void gamesysObjInfoStageInitPosSaveUnlock(void)
{
    long long mask = -3LL;
    long long *p = (long long *)gameSysObjInfo;
    int i = PAL_JUN26(0xB5, 121);
    do {
        *p &= mask;
        p = (long long *)((char *)p + 0x40);
        i--;
    } while (i >= 0);
}

GamesysObjInfo *gamesysObjInfoPosSetStage(GObj *self, int infoPos, int work1, int stage)
{
    GamesysObjInfo *p = gamesysObjInfoBaseSet(self, stage);
    p->work[0] = infoPos;
    p->work[1] = work1;
    return p;
}

GamesysObjInfo *gamesysObjInfoUniqDataSet(GObj *self)
{
    GamesysObjInfo *p;
    void (*fn)(int *, GObj *);
    ObjKindEnt *elem;
    int idx;

    p = gamesysObjInfoBaseSet(self, stage_no);
    idx = self->kind;
    elem = &objKindData[idx];
    fn = elem->uniqDataSet;
    if (fn != 0) {
        fn(p->work, self);
    }
    return p;
}

/* inlined into the ObjInfo functions, as gamesysObjInfoSearch is */
static inline void gamesysObjInfoReqSet(GamesysObjInfoReq *req, int no, int kind) /* derived name */
{
    req->no = no;
    req->stage = stage_no;
    switch (kind) {
    case 1:
        req->end = 1;
        req->start = 0;
        break;
    case 2:
        req->end = 2;
        req->start = 1;
        break;
    case 4:
        req->start = 2;
        req->end = 0x16;
        break;
    case 15:
        req->start = 0x16;
        req->end = 0x2A;
        break;
    default:
        req->start = 0x2A;
        req->end = PAL_JUN26(0xB6, 122);
        break;
    }
}

GamesysObjInfo *gamesysObjInfoPosNewStageSet(int no, int kind, int stage, float *pos, float *rot)
{
    GamesysObjInfoReq req;
    GamesysObjInfo *p;

    gamesysObjInfoReqSet(&req, no, kind);
    p = gamesysObjInfoEmptyAreaSearch(&req);
    if (p != 0) {
        p->pos[0] = pos[0];
        p->pos[1] = pos[1];
        p->pos[2] = pos[2];
        p->rot[0] = rot[0];
        p->rot[1] = rot[1];
        p->rot[2] = rot[2];
        p->stage = stage;
        ((GamesysObjInfoFlag *)p)->flag |= 2;
    }
    return p;
}

GamesysObjInfo *gamesysObjInfoGet(int kind, int no)
{
    GamesysObjInfoReq req;

    gamesysObjInfoReqSet(&req, no, kind);
    return gamesysObjInfoSearch(&req, no);
}

void gamesysObjInfoCls(int kind, int no)
{
    GamesysObjInfoReq req;
    GamesysObjInfo *p;

    gamesysObjInfoReqSet(&req, no, kind);
    p = gamesysObjInfoSearch(&req, no);
    if (p != 0) {
        p->no = 0;
    }
}

int gamesysGirlStageGet(void)
{
    GamesysObjInfo *girl = &gameSysObjInfo[1];

    if (girl->no)
        return girl->stage;
    return 4;
}

int gamesysGetGirlStageIDAndPosition(float *pos)
{
    GamesysObjInfo *girl = &gameSysObjInfo[1];

    if (girl->no != 0) {
        CopyVector(pos, girl->pos);
        return girl->stage;
    }
    CopyVector(pos, ZeroPoint);
    return 4;
}

void gamesysStageExitTimeSet(int stage)
{
    gamesysStageExitTime[stage] = gamesysTimeCount;
}

void gamesysMemoryHandlerRead(GamesysMemCursor *self, void *dst, int size)
{
    if (dst != 0) {
        memcpy(dst, self->base + self->offset, size);
    }
    self->offset = self->offset + size;
}

/* The same table gamesysMemoryLoad walks (both are called with gameSysMemoryFuncList):
   each entry is a load handler and a save handler. */
void gamesysMemorySave(void **tbl, void *mem, void *arg)
{
    GamesysMemCursor cur;
    cur.base = mem;
    cur.offset = 0;
    while (tbl[1] != 0) {
        ((void (*)(void *, void *))tbl[1])(&cur, arg);
        tbl += 2;
    }
}

void gamesysMemoryLoad(void **tbl, void *mem, void *arg)
{
    GamesysMemCursor cur;
    cur.base = mem;
    cur.offset = 0;
    while (tbl[0] != 0) {
        ((void (*)(void *, void *))tbl[0])(&cur, arg);
        tbl += 2;
    }
    gflagOn(PAL_NTSC_AUG6_JUN26(394, 361, 360, 343));
}

int gamesysVersionDiff = 0;

int gamesysObjBuffOver = 0;

static void gamesysVersionLoad(GamesysMemCursor *self)
{
    char buf[32];
    gamesysMemoryHandlerRead(self, buf, 18);
    if (strcmp(stamp_str, buf) != 0) {
        gamesysVersionDiff = 1;
    } else {
        gamesysVersionDiff = 0;
    }
}

static void gamesysVersionSave(GamesysMemCursor *self)
{
    if (gamesysVersionDiff == 0) {
        gamesysMemoryHandlerWrite(self, stamp_str, 18);
        return;
    }
    {
        char buf[32];
        memset(buf, 0, 18);
        gamesysMemoryHandlerWrite(self, buf, 18);
    }
}
