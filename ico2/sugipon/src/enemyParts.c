#include "DObj.h"
#include "memory.h"
#include "DisplayP2O.h"
#include "RegistPacket.h"
#include "quaternion.h"
#include <stdlib.h>
#include "sugiCommon.h"
#include "GsBase.h"
#include "sceneManager.h"
#include "enemyParts.h"
#include "GifPacket.h"
#include "main.h"
#include "matrixDrive.h"
#include "Matrix.h"
#include "ios.h"

#ifdef ICO_RD

#include "GifHost.h" /* PC port: gif_HostFrameProjected */

#endif

/* PC port: port/game/photo_view.h: 1 while photo mode's camera is not the
   game camera (moved or zoomed) */
int ico_photo_view_moved(void);
/* PC port: port/game/eye_trail.h: the trails' points in the world, for
   photo mode's camera */
void ico_eye_trail_init(const void *key, int num);
void ico_eye_trail_push(const void *key, const float *world, float f, int reset, const int *pair);

int ico_eye_trail_rebuild(const void *key, int num, const int *strip, const void *view,
                          const void *screen, int *out, int cap);

typedef struct PointBlur { /* field names derived */
    /* 0x00 */ int pri;
    /* 0x04 */ int num;
    /* 0x08 */ void *screenPos;
    /* 0x0C */ void *strip;
    /* 0x10 */ GifColor *stripCol;
    /* 0x14 */ GifColor col;
    /* 0x18 */ long long _pad18; /* gives the record 8-byte alignment */
    /* 0x20 */ float rate[4];    /* 1 1 1 1, the eye's 0.3 0.7 1 0; nothing reads it */
    /* 0x30 */ int dirty;
    /* 0x34 */ int alpha;
    /* 0x38 */ char _pad38[8];
} PointBlur; /* derived name */

static void moveDataElements(PointBlur *p);

typedef struct IVec { /* field names derived */
    float x, y, z, w;
} IVec; /* derived name */

static inline void resetPointBlurTrail(PointBlur *p) /* derived name */
{
    int i;
    GifColor *q;

    for (i = 1; i < p->num; i++) {
        _CopyVector(&((IVec *)p->screenPos)[i], p->screenPos);
        _CopyIVector(&((IVec *)p->strip)[i * 2], p->strip);
        _CopyIVector(&((IVec *)p->strip)[i * 2 + 1], &((IVec *)p->strip)[1]);
        q = (GifColor *)(i * 8 + (ICO_WORD)p->stripCol);
        q[1] = p->stripCol[0];
        q[0] = q[1];
    }
}

int UpdatePointBlur(PointBlur *p, void *mtx, void *tint, float f)
{
    float a[4];
    float b[4];
    float c[4];
    float scale;
    GifColor *t;

    if (PAL_AUG6JUN26(currentScreenWidth != 0 || GlobalTimer != 0, NonLinearCameraMove != 0)) {
        p->dirty = 1;
    }
    if (p->dirty == 0) {
        moveDataElements(p);
    }
    _ApplyMatrix(a, matrixptr + 0x80, mtx);
    _SetCurrentMatrix(matrixptr + 0xC0);
    _RotTransPersCurrentMatrix(p->screenPos, a);
    a[0] = a[0] + f;
    _RotTransPersCurrentMatrix(b, a);
    scale = b[0] - *(float *)p->screenPos;
    {
        /* On the first update after InitPointBlur (dirty) the trail's
           second entry has not been written: it holds whatever the stage
           partition held there (0xFFFFFFFF in the boot script's stage 40).
           VU0 reads an exponent-255 pattern as a number (about -2^128 for
           that one), so c, the normal and the strip saturate; on the host
           it is a NaN. Read it as the PS2 does (+-Fmax), which saturates
           the same way; the trail is reset to the first point below, so
           the strip is degenerate either way. */
        const float *s1 = (const float *)p->screenPos + 4;
        float t[4];
        int k;

        for (k = 0; k < 4; k++) {
            t[k] = ps2_operand(s1[k]);
        }
        _SubVector(c, t, p->screenPos);
    }
    c[2] = 0.0f;
    _OuterProduct(c, c, ZUnitVector);
    _NormalizeVector(c, c);
    _ScaleVector(c, c, scale);
    c[2] = 0.0f;
    _AddVectorXYZ(b, p->screenPos, c);
    _FTOI4Vector(p->strip, b);
    _SubVectorXYZ(b, p->screenPos, c);
    _FTOI4Vector((char *)p->strip + 0x10, b);
    t = p->stripCol;
    t[1] = p->col;
    t[0] = t[1];
    /* PC port: the point in the world beside the strip's newest pair
       (port/game/eye_trail.c), which DispEnemyEye draws from photo mode's
       camera; the strip is untouched */
    ico_eye_trail_push(p, mtx, f, p->dirty, p->strip);
    if (p->dirty != 0) {
        resetPointBlurTrail(p);
        p->dirty = 0;
    }
    return 1;
}

/* the templates the loops and struct assignments copy out of */

static PointBlur pointBlurTemplate = {2, 1, 0, 0, 0, {0, 0, 0, 0}, 0, {1.0f, 1.0f, 1.0f, 1.0f},
                                      1, 5}; /* derived name */

static EnemyEye enemyEyeTemplate = {0}; /* derived name */

static int enemyEyeBlurColor[4] = {0x32, 0x62, 0x80, 0x80}; /* derived name */

static float enemyEyeBlurRate[4] = {0.3f, 0.7f, 1.0f, 0.0f}; /* derived name */

static float enemyEyeScaleMatrix[4][4] = {{3.0f, 0.0f, 0.0f, 0.0f},
                                          {0.0f, 3.0f, 0.0f, 0.0f},
                                          {0.0f, 0.0f, 3.0f, 0.0f},
                                          {0.0f, 0.0f, 0.0f, 1.0f}}; /* derived name */

static int enemyEyeBlurTint[4] = {0x00, 0x80, 0xFF, 0x80}; /* derived name */

/* 0x10 bytes of zero at 4-byte alignment */
static EnemyFootPrintHead footPrintHeadTemplate = {0, 0, 0, 0}; /* derived name */

static EnemyFootPrint footPrintVtxTemplate = {-1, 1.0f}; /* derived name */

/* the body of InitPointBlur, which InitEnemyEye inlines and InitPointBlur
   calls */
static inline PointBlur *initPointBlurAt(int num, int pri, int *col, float *rate) /* derived name */
{
    PointBlur *p = (PointBlur *)iosMallocDebug(ios_partition_sugipon, ICO_MAX_SIZE(PointBlur, 64),
                                               "src/enemyParts.c", 16);
    *p = pointBlurTemplate;

    p->pri = pri;
    p->strip = iosMallocDebug(ios_partition_sugipon, num << 5, "src/enemyParts.c", 20);
    p->screenPos = iosMallocDebug(ios_partition_sugipon, num << 4, "src/enemyParts.c", 21);
    p->stripCol =
        (GifColor *)iosMallocDebug(ios_partition_sugipon, num << 3, "src/enemyParts.c", 22);
    p->num = num;
    p->col.r = col[0];
    p->col.g = col[1];
    p->col.b = col[2];
    p->col.a = col[3];
    _CopyVector(p->rate, rate);
    ico_eye_trail_init(p, num); /* PC port: the trail's world points (UpdatePointBlur) */
    return p;
}

EnemyEye *InitEnemyEye(int num, int mode, int pri)
{
    EnemyEye *p;

    p = iosMallocDebug(ios_partition_sugipon, ICO_MAX_SIZE(EnemyEye, 96), "src/enemyParts.c",
                       PAL_AUG6JUN26(137, 136));
    *p = enemyEyeTemplate;

    p->dobj[0] = CSVSYSTEM_InitDObj(PAL_JPNKORCNCHN_NTSC_AUG6_JUN26(1322, 1318, 1286, 1281, 1201),
                                    &InitialSObjSimpleSetting);
    p->dobj[0]->nodes->flags.ll |= 1;
    p->dobj[0]->nodes->fade = 1e-5f;
    p->dobj[0]->nodes->flags.ll |= 4;
    p->dobj[0]->nodes->scale[0] = p->dobj[0]->nodes->scale[1] = p->dobj[0]->nodes->scale[2] = 3.0f;
    p->dobj[0]->dispType = 2;

    p->dobj[1] = CSVSYSTEM_InitDObj(PAL_JPNKORCNCHN_NTSC_AUG6_JUN26(1323, 1319, 1287, 1282, 1202),
                                    &InitialSObjSimpleSetting);
    p->dobj[1]->nodes->flags.ll |= 1;
    p->dobj[1]->nodes->fade = 1e-5f;
    p->dobj[1]->nodes->flags.ll &= ~4;
    p->dobj[1]->nodes->scale[0] = p->dobj[0]->nodes->scale[1] = p->dobj[0]->nodes->scale[2] = 3.0f;
    p->dobj[1]->dispType = 2;

    p->dobj[2] = CSVSYSTEM_InitDObj(PAL_JPNKORCNCHN_NTSC_AUG6_JUN26(1324, 1320, 1288, 1283, 1203),
                                    &InitialSObjSimpleSetting);
    p->dobj[2]->nodes->flags.ll |= 1;
    p->dobj[2]->nodes->fade = 1e-5f;
    p->dobj[2]->nodes->flags.ll &= ~4;
    p->dobj[2]->nodes->scale[0] = p->dobj[0]->nodes->scale[1] = p->dobj[0]->nodes->scale[2] = 3.0f;
    p->dobj[2]->dispType = 2;

    if (num != 0) {
        p->blurOn = 1;
        p->blur = initPointBlurAt(num, pri, enemyEyeBlurColor, enemyEyeBlurRate);
    }
    return p;
}

static EnemyFootPrintHead *InitEnemyFootPrint_ntsc(int num)
{
    EnemyFootPrintHead *p;
    Sub15C *d;
    int i;
    int j;

    p = iosMallocDebug(ios_partition_sugipon, ICO_MAX_SIZE(EnemyFootPrintHead, 0x10),
                       "src/enemyParts.c", 226);
    *p = footPrintHeadTemplate;
    p->num = num;
    p->buf = iosMallocDebug(ios_partition_sugipon, num << 5, "src/enemyParts.c", 229);
    d = CSVSYSTEM_InitDObj(1259, &InitialSObjSimpleSetting);
    p->dobj = d;
    if (d->nodeMtx != 0) {
        iosFree((void *)ICO_PHYS(d->nodeMtx));
    }
    if (p->dobj->nodeQuat != 0) {
        iosFree((void *)ICO_PHYS(p->dobj->nodeQuat));
    }
    p->dobj->nodeMtx = 0;
    p->dobj->nodeQuat = 0;
    p->dobj->nodeMtx =
        (ICO_WORD)iosMallocDebug(ios_partition_seki, num << 6, "src/enemyParts.c", 232);
    p->dobj->nodeQuat =
        (ICO_WORD)iosMallocDebug(ios_partition_seki, num << 4, "src/enemyParts.c", 232);
    p->dobj->nodeNum = num;
    if ((ICO_WORD)p->dobj->nodes != 0) {
        iosFree((void *)ICO_PHYS(ICO_ADDR(p->dobj->nodes)));
    }
    p->dobj->nodes = iosMallocDebug(ios_partition_seki, num * 80, "src/enemyParts.c", 232);
    for (i = 0; i < num; i++) {
        p->dobj->nodes[i].flags.ll &= ~1;
        p->dobj->nodes[i].flags.ll &= ~2;
        p->dobj->nodes[i].pos[0] = 0.0f;
        p->dobj->nodes[i].pos[1] = 0.0f;
        p->dobj->nodes[i].pos[2] = 0.0f;
        p->dobj->nodes[i].pos[3] = 1.0f;
        p->dobj->nodes[i].flags.ll &= ~4;
        p->dobj->nodes[i].fade = 0;
        p->dobj->nodes[i].alpha = 1.0f;
        *(short *)((char *)&p->dobj->nodes[i].flags + 2) = 0;
        p->dobj->nodes[i].scale[0] = 1.0f;
        p->dobj->nodes[i].scale[1] = 1.0f;
        p->dobj->nodes[i].scale[2] = 1.0f;
    }
    p->dobj->dispType = 2;
    for (j = 0; j < num; j++) {
        p->buf[j] = footPrintVtxTemplate;
        p->dobj->nodes[j].flags.ll |= 1;
        p->dobj->nodes[j].fade = 1.0f;
        p->dobj->nodes[j].flags.ll &= ~4;
        p->dobj->nodes[j].scale[0] = p->dobj->nodes[j].scale[1] = p->dobj->nodes[j].scale[2] = 0.0f;
    }
    return p;
}

static EnemyFootPrintHead *InitEnemyFootPrint_jun26(int num)
{
    EnemyFootPrintHead *p;
    Sub15C *d;
    int i;
    int j;

    p = iosMallocDebug(ios_partition_sugipon, ICO_MAX_SIZE(EnemyFootPrintHead, 0x10),
                       "src/enemyParts.c", 224);
    *p = footPrintHeadTemplate;
    p->num = num;
    p->buf = iosMallocDebug(ios_partition_sugipon, num << 5, "src/enemyParts.c", 227);
    d = CSVSYSTEM_InitDObj(1174, &InitialSObjSimpleSetting);
    p->dobj = d;
    if (d->nodeMtx != 0) {
        iosFree((void *)ICO_PHYS(d->nodeMtx));
    }
    if (p->dobj->nodeQuat != 0) {
        iosFree((void *)ICO_PHYS(p->dobj->nodeQuat));
    }
    p->dobj->nodeMtx = 0;
    p->dobj->nodeQuat = 0;
    p->dobj->nodeMtx =
        (ICO_WORD)iosMallocDebug(ios_partition_seki, num << 6, "src/enemyParts.c", 230);
    p->dobj->nodeQuat =
        (ICO_WORD)iosMallocDebug(ios_partition_seki, num << 4, "src/enemyParts.c", 230);
    p->dobj->nodeNum = num;
    if ((ICO_WORD)p->dobj->nodes != 0) {
        iosFree((void *)ICO_PHYS(ICO_ADDR(p->dobj->nodes)));
    }
    p->dobj->nodes = iosMallocDebug(ios_partition_seki, num * 80, "src/enemyParts.c", 230);
    for (i = 0; i < num; i++) {
        p->dobj->nodes[i].flags.ll &= ~1;
        p->dobj->nodes[i].flags.ll &= ~2;
        p->dobj->nodes[i].pos[0] = 0.0f;
        p->dobj->nodes[i].pos[1] = 0.0f;
        p->dobj->nodes[i].pos[2] = 0.0f;
        p->dobj->nodes[i].pos[3] = 1.0f;
        p->dobj->nodes[i].flags.ll &= ~4;
        p->dobj->nodes[i].fade = 0;
        p->dobj->nodes[i].alpha = 1.0f;
        *(short *)((char *)&p->dobj->nodes[i].flags + 2) = 0;
        p->dobj->nodes[i].scale[0] = 1.0f;
        p->dobj->nodes[i].scale[1] = 1.0f;
        p->dobj->nodes[i].scale[2] = 1.0f;
    }
    p->dobj->dispType = 2;
    for (j = 0; j < num; j++) {
        p->buf[j] = footPrintVtxTemplate;
        p->dobj->nodes[j].flags.ll |= 1;
        p->dobj->nodes[j].fade = 1.0f;
        p->dobj->nodes[j].flags.ll &= ~4;
        p->dobj->nodes[j].scale[0] = p->dobj->nodes[j].scale[1] = p->dobj->nodes[j].scale[2] = 0.0f;
    }
    return p;
}

EnemyFootPrintHead *InitEnemyFootPrint(int num)
{
    if (ICO_JUN26) {
        return InitEnemyFootPrint_jun26(num);
    }
    if (ICO_NTSC) {
        return InitEnemyFootPrint_ntsc(num);
    }
    EnemyFootPrintHead *p;
    Sub15C *d;
    int i;
    int j;

    p = iosMallocDebug(ios_partition_sugipon, ICO_MAX_SIZE(EnemyFootPrintHead, 0x10),
                       "src/enemyParts.c", PAL_AUG6JUN26(226, 224));
    *p = footPrintHeadTemplate;
    p->num = num;
    p->buf = iosMallocDebug(ios_partition_sugipon, num << 5, "src/enemyParts.c",
                            PAL_AUG6JUN26(229, 227));
    d = CSVSYSTEM_InitDObj(PAL_JPNKORCNCHN_AUG6JUN26(1295, 1291, 1254), &InitialSObjSimpleSetting);
    p->dobj = d;
    if (d->nodeMtx != 0) {
        iosFree((void *)ICO_PHYS(d->nodeMtx));
    }
    if (p->dobj->nodeQuat != 0) {
        iosFree((void *)ICO_PHYS(p->dobj->nodeQuat));
    }
    p->dobj->nodeMtx = 0;
    p->dobj->nodeQuat = 0;
    p->dobj->nodeMtx = (ICO_WORD)iosMallocDebug(ios_partition_seki, num << 6, "src/enemyParts.c",
                                                PAL_AUG6JUN26(232, 230));
    p->dobj->nodeQuat = (ICO_WORD)iosMallocDebug(ios_partition_seki, num << 4, "src/enemyParts.c",
                                                 PAL_AUG6JUN26(232, 230));
    p->dobj->nodeNum = num;
    if ((ICO_WORD)p->dobj->nodes != 0) {
        iosFree((void *)ICO_PHYS(ICO_ADDR(p->dobj->nodes)));
    }
    p->dobj->nodes =
        iosMallocDebug(ios_partition_seki, num * 80, "src/enemyParts.c", PAL_AUG6JUN26(232, 230));
    for (i = 0; i < num; i++) {
        p->dobj->nodes[i].flags.ll &= ~1;
        p->dobj->nodes[i].flags.ll &= ~2;
        p->dobj->nodes[i].pos[0] = 0.0f;
        p->dobj->nodes[i].pos[1] = 0.0f;
        p->dobj->nodes[i].pos[2] = 0.0f;
        p->dobj->nodes[i].pos[3] = 1.0f;
        p->dobj->nodes[i].flags.ll &= ~4;
        p->dobj->nodes[i].fade = 0;
        p->dobj->nodes[i].alpha = 1.0f;
        *(short *)((char *)&p->dobj->nodes[i].flags + 2) = 0;
        p->dobj->nodes[i].scale[0] = 1.0f;
        p->dobj->nodes[i].scale[1] = 1.0f;
        p->dobj->nodes[i].scale[2] = 1.0f;
    }
    p->dobj->dispType = 2;
    for (j = 0; j < num; j++) {
        p->buf[j] = footPrintVtxTemplate;
        p->dobj->nodes[j].flags.ll |= 1;
        p->dobj->nodes[j].fade = 1.0f;
        p->dobj->nodes[j].flags.ll &= ~4;
        p->dobj->nodes[j].scale[0] = p->dobj->nodes[j].scale[1] = p->dobj->nodes[j].scale[2] = 0.0f;
    }
    return p;
}

int ExecEnemyFootPrints(EnemyFootPrintHead *self)
{
    float q[4];
    int i;
    EnemyFootPrint *base;

    base = self->buf;
    for (i = 0; i < self->num; i++) {
        EnemyFootPrint *fp = &base[i];
        struct DObjNode *dl; /* the node address as an int sum, as EntryEnemyFootPrint's slot */
        /* the free marker, set before the calls below and stored when the
           footprint runs out */
        int dead;

        if (fp->life < 0) {
            continue;
        }
        dl = (struct DObjNode *)(i * 80 + (ICO_WORD)self->dobj->nodes);
        dl->fade = -(float)(fp->life + 1) / 30.0f;
        dl->scale[0] = dl->scale[0] + fp->speed;
        fp->speed = fp->speed * 0.9f;
        dl->scale[1] = dl->scale[2] = dl->scale[0];
        dead = -1;
        SetQuaternionByAxisRotateVWithNoRegularize(q, rand(), YUnitVector);
        GetMatrixFromQuaternionPos((char *)(self->dobj->nodeMtx + i * 0x40), q, fp->pos);
        fp->life = fp->life + 1;
        if (fp->life == 30) {
            fp->life = dead;
            /* node 1's fade, whichever footprint ran out */
            self->dobj->nodes[1].fade = 1.0f;
        }
    }
    return 1;
}

int EntryEnemyFootPrint(EnemyFootPrintHead *self, void *pos)
{
    int i = self->idx;
    /* the slot address as an int sum */
    EnemyFootPrint *fp = (EnemyFootPrint *)(i * 32 + (ICO_WORD)self->buf);
    struct DObjNode *vt;

    fp->speed = 0.05f;
    fp->life = 0;
    _CopyVector(fp->pos, pos);

    self->buf[i].pos[1] += -5.0f;
    vt = (struct DObjNode *)(i * 80 + (ICO_WORD)self->dobj->nodes);
    vt->scale[0] = vt->scale[1] = vt->scale[2] = 0.0f;

    self->idx = self->idx + 1;
    if (self->idx == self->num) {
        self->idx = 0;
    }
    return 0;
}

int DispEnemyFootPrints(EnemyFootPrintHead *self)
{
    p2o_DispVU1DObj(self->dobj);
    return 1;
}

PointBlur *InitPointBlur(int num, int pri, int *col, float *rate)
{
    return initPointBlurAt(num, pri, col, rate);
}

int DispPointBlur(PointBlur *self)
{
    gif_StartPacketPri(self->pri);
    gif_SetAlpha(1, self->alpha, 128);
    gif_Draw2DStripG(self->strip, self->stripCol, self->num * 2, 1);
    gif_EndPacket();
    return 1;
}

int UpdateEnemyEye(EnemyEye *self, void *m, float rate)
{
    _MulMatrix(self->mtx, m, enemyEyeScaleMatrix);
    if (self->blurOn != 0) {
        UpdatePointBlur(self->blur, self->mtx[3], enemyEyeBlurTint, rate * 3.0f);
    }
    return 1;
}

int DispEnemyEye(EnemyEye *self)
{
    _CopyMatrix((void *)self->dobj[0]->nodeMtx, self->mtx);
    if (ICO_AUG6JUN26) {
        p2o_DispVU1DObj(self->dobj[0]);
    } else {
        reg_DispMultiPri(self->dobj[0], 10);
    }
    if (self->blurOn != 0) {
        PointBlur *fobj = self->blur;
        /* PC port: the strip holds the pixels the game camera gave the
           trail, which the paused game does not update; while photo
           mode's camera is not the game camera the trail is drawn from
           the points it was built from (port/game/eye_trail.c: the same
           arithmetic through the matrices now in +0x80 and +0xC0), so it
           stays on the eye the camera now shows.  The game's strip and
           colours stay as they are, so play goes on from them; with the
           game camera, or a trail the side table cannot rebuild, the
           game's strip is drawn */
        IVec own[20] __attribute__((aligned(16)));
        void *strip = fobj->strip;
        const int rebuilt = fobj->num * 2 <= 20 && ico_photo_view_moved() &&
                            ico_eye_trail_rebuild(fobj, fobj->num, fobj->strip, matrixptr + 0x80,
                                                  matrixptr + 0xC0, (int *)own, 20);

        if (rebuilt) {
            strip = own;
        }
        gif_StartPacketPri(fobj->pri);
        gif_SetAlpha(1, fobj->alpha, 128);
#ifdef ICO_RD
        /* PC port: projected on the CPU through the frame camera, with its
           real projected Z, as UpdatePointBlur's points are: the presenter
           may move it with its blended camera (GifHost.h) */
        if (rebuilt) {
            gif_HostFrameProjected(1);
        }
#endif
        gif_Draw2DStripG(strip, fobj->stripCol, fobj->num << 1, 1);
#ifdef ICO_RD
        if (rebuilt) {
            gif_HostFrameProjected(0);
        }
#endif
        gif_EndPacket();
    }
    return 1;
}

int ResetEnemyEye(EnemyEye *self)
{
    self->blur->dirty = 1;
    return 1;
}

/* Two strip vertices per footprint: strip holds the IVec positions (2 x 0x10),
 * stripCol the packed RGBA words (2 x 4). The alpha lives in byte 3 of the word,
 * so it is reached through a plain unsigned char * -- that char store is what
 * kills the cached p->stripCol load for the last statement. */

static void moveDataElements(PointBlur *p)
{
    int i;
    float step;
    unsigned char *n;
    float a;

    step = 255.0f / p->num;

    for (i = p->num - 2; i >= 0; i--) {
        _CopyIVector(&((IVec *)p->strip)[i * 2 + 2], &((IVec *)p->strip)[i * 2]);
        _CopyIVector(&((IVec *)p->strip)[i * 2 + 3], &((IVec *)p->strip)[i * 2 + 1]);

        n = (unsigned char *)((unsigned int *)(i * 8 + (ICO_WORD)p->stripCol) + 2);
        ((unsigned int *)(i * 8 + (ICO_WORD)p->stripCol))[2] =
            ((unsigned int *)(i * 8 + (ICO_WORD)p->stripCol))[0];
        a = (float)((unsigned char *)(i * 8 + (ICO_WORD)p->stripCol))[3] - step;
        n[3] = (a < 0.0f) ? 0 : (int)a;
        ((unsigned int *)(i * 8 + (ICO_WORD)p->stripCol))[3] =
            ((unsigned int *)(i * 8 + (ICO_WORD)p->stripCol))[2];
    }
    _CopyVector((char *)p->screenPos + 0x10, p->screenPos);
}
