/*
 * port/game/test/motion_viewer_test.c
 *
 * The Debug menu's Motion Viewer (ico2/sugipon/src/motionViewer.c) over the
 * game's allocator (fumi/ios/memory.c, over the EE RAM arena) and the menu's
 * gate (port/game/debug_menu_gate.c), all three compiled in; the motion
 * code, the object table, the list window and the drawing stubbed below.
 * The tables are the test's own (a few orient rows per object row of the
 * selected disc's objMenu); nothing is read from a disc.
 *
 * The viewer's third level lists the orient rows of a motion in a block it
 * allocates from ios_partition_sugipon: one {name pointer, kind} record a
 * row, 8 bytes on the PS2 and 16 on a 64-bit host.  Sized n * 8, the block
 * was half of what the rows take there: two rows or more ran over the
 * header of the free area behind it, and the next allocation from the
 * partition (the game's own, some ticks later) stopped at the allocator's
 * check 598.  A Pixel 4 XL showed it after a tool opened behind a load
 * (Circle on an object, a motion, an orient row, then the stop); the load
 * had no part in it.
 *
 *   order      on every disc and every object row: the tool chosen while an
 *              area loads does not run (Circle three times), opens once the
 *              area is up, then Circle on the object, the motion and the
 *              orient row: the list's rows read back whole through the
 *              window's host stride, the request carries the first row's
 *              kind, the game's next allocations from the partition and the
 *              frees pass with no assert, and Triangle frees the list
 *     sizes    the same for lists of 0, 1, 2 and 69 rows (the largest list
 *              of the European disc)
 *     switch   the viewer at its third level when an area change begins:
 *              the partition is reset and filled by the new area, whose
 *              object of the kind stands where the old one did; once the
 *              area is up the gate closes the tool, and chosen again it
 *              starts at its object list: nothing is written to the object
 *              before the list's first tick, the old list is not freed
 *              (the new area's block there stays whole) and Triangle leaves;
 *              after a wait that freed nothing, the viewer's own object
 *              gets its function back
 *     note     the allocator's line at check 598 names the partition and
 *              the block in front of the overwritten header (a block
 *              written past its end by hand here)
 *
 * CPU only; under a second.
 */
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>

#include "typedef.h"
#include "main.h"
#include "memory.h"
#include "motionFileManager.h"
#include "motionOrientManager.h"
#include "motionViewer.h"
#include "StageManager.h"

#include "../stage_tool_keep.h"
#include "../../test/ico_check.h"
#include "../../core/region.h"
#include "arena.h"

/* port/game/debug_menu_gate.c */
int ico_debug_tool_gate(int row, int first);

/* motionViewer.c's object rows (its MvMenuEnt) */
typedef struct {
    char *name;
    int kind;
    int motFirst;
    int motLast;
    int oriFrom;
    int oriTo;
} MenuEnt;

extern MenuEnt objMenu_pal[], objMenu_ntsc[], objMenu_aug6[], objMenu_jun26[];

/* a list row as the viewer and the list window hold it on the host */
typedef struct {
    const char *name;
    int kind;
} Row;

/* -------------------------------------------------- the game's neighbours */
struct IosMemPart *ios_partition_sugipon;
PadState pad[16];
int systemStatus[12];
int stage_no;
int lock_execIcoMisc;
int graphics_ready;
int mpegPlay;
int stageManagerFreeResourceFlag;
int debug_font_flag;
int debug_now_motion_viewer;
int ScreenWidth = 512, ScreenHeight = 448;
GObj *CurrentTargetGObj;
char *matrixptr;
float ZeroPoint[4];
MotionOrientEntry motionOrient[2468];
MotionDef motionKind[1300];
MotOriName motionOriKind[128];
int *motionTable[1300];

static int s_asserts;
static char s_lastAssert[256];

void debug_StdPrintfDummy(const char *fmt, ...)
{
    (void)fmt;
}

void debug_PrintfDummy(int x, int y, unsigned int col, const char *fmt, ...)
{
    (void)x;
    (void)y;
    (void)col;
    (void)fmt;
}

void debug_assert(const char *file, int line)
{
    snprintf(s_lastAssert, sizeof(s_lastAssert), "%s:%d", file, line);
    s_asserts++;
}

void debug_assertMessage(const char *file, int line, const char *mes)
{
    snprintf(s_lastAssert, sizeof(s_lastAssert), "%s:%d: %.200s", file, line, mes);
    s_asserts++;
}

void ico_assert(const char *file, int line, const char *failedexpr)
{
    (void)file;
    (void)line;
    (void)failedexpr;
}

void FlushCache(int operation)
{
    (void)operation;
}

/* the menu's gate */
static unsigned int s_ticks;
static int s_cameraMode = 3;

unsigned int ico_host_main_ticks(void);
const char *debug_MenuRowLabel(int row);
int CameraGetMode(void);

unsigned int ico_host_main_ticks(void)
{
    return s_ticks;
}

const char *debug_MenuRowLabel(int row)
{
    (void)row;
    return "Motion Viewer";
}

/* the gate's call for a Stage Setting tick, which this menu never opens */
void ico_stage_tool_before(void) {}

void CameraSetMode(int mode)
{
    s_cameraMode = mode;
}

int CameraGetMode(void)
{
    return s_cameraMode;
}

/* the objects: one of the row's kind */
static GObj *s_obj;

void *isysGObjSearchFromObjKindID_begin(int kind)
{
    return s_obj != NULL && s_obj->kind == kind ? s_obj : NULL;
}

void *isysGObjSearchFromObjKindID_next(struct GObj *g)
{
    (void)g;
    return NULL;
}

void *isysGObjGetExist_begin(void)
{
    return s_obj;
}

void *isysGObjGetExist_next(struct GObj *start)
{
    (void)start;
    return NULL;
}

int isEnemyActive(GObj *self);

int isEnemyActive(GObj *self)
{
    (void)self;
    return 1;
}

/* the list window: the key the test presses, the rows it was handed */
static int s_key;       /* 1 Circle, -1 Triangle, 0 none */
static int s_wantRow;   /* the object row the cursor is put on */
static int s_level;     /* the level of the last window drawn: 0, 1, 2 */
static int s_windows;   /* windows drawn */
static int s_listN;     /* the third level's rows */
static int s_listBad;   /* rows whose name or kind is not the table's */
static int s_listKind0; /* its first row's kind */

int debug_SelectCsvWindow(char *title, int x, int y, int rows, void *tbl, int stride, int off,
                          int deref, int count, int *cur);
int debug_SelectCsvWindowWithLine(char *title, int x, int y, int rows, void *tbl, int stride,
                                  int off, int deref, int count, int *cur, int extra);

int debug_SelectCsvWindow(char *title, int x, int y, int rows, void *tbl, int stride, int off,
                          int deref, int count, int *cur)
{
    (void)x;
    (void)y;
    (void)rows;
    (void)off;
    s_windows++;
    if (strcmp(title, "Motion Viewer") == 0) {
        s_level = 0;
        *cur = s_wantRow;
        return s_key;
    }
    /* the orient list, read as debug.c's window reads a deref 1 table on
       the host: the PS2 stride plus 4, rounded up to 8 */
    s_level = 2;
    s_listN = count;
    s_listBad = 0;
    CHECK(deref == 1 && ((stride + 4 + 7) & ~7) == (int)sizeof(Row), "the list's stride %d",
          stride);
    for (int i = 0; i < count; i++) {
        const Row *r = (const Row *)((const char *)tbl + sizeof(Row) * (size_t)i);

        if (r->kind < 0 || r->kind >= 128 || r->name != motionOriKind[r->kind].s) {
            s_listBad++;
        }
    }
    s_listKind0 = count > 0 ? ((const Row *)tbl)->kind : -1;
    return s_key;
}

int debug_SelectCsvWindowWithLine(char *title, int x, int y, int rows, void *tbl, int stride,
                                  int off, int deref, int count, int *cur, int extra)
{
    (void)title;
    (void)x;
    (void)y;
    (void)rows;
    (void)tbl;
    (void)stride;
    (void)off;
    (void)deref;
    (void)count;
    (void)extra;
    s_windows++;
    s_level = 1;
    *cur = 0;
    return s_key;
}

/* the motion code */
static int s_requests, s_requestKind, s_objWrites;

char *SetMotionRequest(void *self, int mot, MotOriReq req)
{
    (void)self;
    (void)req;
    s_requests++;
    s_requestKind = mot;
    return NULL;
}

void SetParallelMotionTableWithNoRequest(void *self, int *next, int *req)
{
    (void)self;
    (void)next;
    (void)req;
    s_objWrites++;
}

void InitMotionOrient(void *self, int oriFrom, int oriTo, int limitFrom, int limitTo, int motion)
{
    (void)self;
    (void)oriFrom;
    (void)oriTo;
    (void)limitFrom;
    (void)limitTo;
    (void)motion;
}

MotionOrientEntry *GetMotionOrient(int i, int n, int id, int kind)
{
    (void)i;
    (void)n;
    (void)id;
    (void)kind;
    return NULL;
}

float GetMotionPlaySpeedRatio(int id)
{
    (void)id;
    return 1.0f;
}

int GetNbMotionFrames(int id)
{
    (void)id;
    return 11;
}

#define OBJ_FN(name)                                                                               \
    void name(GObj *self);                                                                         \
    void name(GObj *self)                                                                          \
    {                                                                                              \
        (void)self;                                                                                \
    }
OBJ_FN(DisableChangeRootUpdateMode)
OBJ_FN(DisableMotionOrientUpdate)
OBJ_FN(EnableChangeRootUpdateMode)
OBJ_FN(EnableMotionOrientUpdate)

float ForMotionViewer_GetCurrentAnimationFrame(GObj *self);
int ForMotionViewer_GetCurrentMotion(GObj *self);
int GetSkeltonFocusNode(GObj *self, int focus);
void SetMotionDirection(GObj *self, float *dir);
void SetMotionPlaySpeedRatio(GObj *self, float val);
void SetRootUpdateMode(GObj *self, int val);
void dispPlane(Vec4 *plane, float *pos);
void GetRootPosition(void *pos, struct GObj *obj);
void Camctrl_SetTarget(struct GObj *gobj, struct GObj *subGObj, int pri);

float ForMotionViewer_GetCurrentAnimationFrame(GObj *self)
{
    (void)self;
    return 0.0f;
}

int ForMotionViewer_GetCurrentMotion(GObj *self)
{
    (void)self;
    return 0;
}

int GetSkeltonFocusNode(GObj *self, int focus)
{
    (void)self;
    (void)focus;
    return 0;
}

void SetMotionDirection(GObj *self, float *dir)
{
    (void)self;
    (void)dir;
}

void SetMotionPlaySpeedRatio(GObj *self, float val)
{
    (void)self;
    (void)val;
}

void SetRootUpdateMode(GObj *self, int val)
{
    (void)self;
    (void)val;
}

void dispPlane(Vec4 *plane, float *pos)
{
    (void)plane;
    (void)pos;
}

void GetRootPosition(void *pos, struct GObj *obj)
{
    (void)obj;
    memset(pos, 0, 16);
}

void Camctrl_SetTarget(struct GObj *gobj, struct GObj *subGObj, int pri)
{
    (void)gobj;
    (void)subGObj;
    (void)pri;
}

/* the drawing, the tables and the pad's raw read */
void CopyVector(void *dst, void *src);
float FSqrt(float x);
float (*MatrixDrive_GetMatrix(void))[4];
void MatrixDrive_RotMatrixX(short angle);
void MatrixDrive_RotMatrixY(short angle);
void MatrixDrive_RotMatrixZ(short angle);
void MatrixDrive_ScaleMatrix(float x, float y, float z);
void MatrixDrive_TransMatrixV(void *v);
float GetTableSin(short angle);
float GetTableCos(short angle);
float _GetRandom(void);
void DrawLineG(void *from, void *fromColor, void *to, void *toColor, int z);
void gif_EndPacket(void);
void gif_SetAlpha(long long alpha, long long mode, long long fix);
void gif_SetZTest(int on);
void gif_SetZWrite(int on);
void gif_SpriteSensitiveOrg(void *r, long long z, void *uv, void *col, int prim);
void gif_StartPacketPri(int pri);
int scePadRead(int port, int slot, void *data);
void sceVu0ApplyMatrix(void *dst, void *m, void *v);
float sceVu0InnerProduct(void *a, void *b);
void sceVu0TransposeMatrix(void *dst, void *src);
void sceVu0UnitMatrix(void *m);

static float s_matrix[4][4];

void CopyVector(void *dst, void *src)
{
    memcpy(dst, src, 16);
}

float FSqrt(float x)
{
    (void)x;
    return 0.0f;
}

float (*MatrixDrive_GetMatrix(void))[4]
{
    return s_matrix;
}

void MatrixDrive_RotMatrixX(short angle)
{
    (void)angle;
}

void MatrixDrive_RotMatrixY(short angle)
{
    (void)angle;
}

void MatrixDrive_RotMatrixZ(short angle)
{
    (void)angle;
}

void MatrixDrive_ScaleMatrix(float x, float y, float z)
{
    (void)x;
    (void)y;
    (void)z;
}

void MatrixDrive_TransMatrixV(void *v)
{
    (void)v;
}

float GetTableSin(short angle)
{
    (void)angle;
    return 0.0f;
}

float GetTableCos(short angle)
{
    (void)angle;
    return 1.0f;
}

float _GetRandom(void)
{
    return 0.5f;
}

void DrawLineG(void *from, void *fromColor, void *to, void *toColor, int z)
{
    (void)from;
    (void)fromColor;
    (void)to;
    (void)toColor;
    (void)z;
}

void gif_EndPacket(void) {}

void gif_SetAlpha(long long alpha, long long mode, long long fix)
{
    (void)alpha;
    (void)mode;
    (void)fix;
}

void gif_SetZTest(int on)
{
    (void)on;
}

void gif_SetZWrite(int on)
{
    (void)on;
}

void gif_SpriteSensitiveOrg(void *r, long long z, void *uv, void *col, int prim)
{
    (void)r;
    (void)z;
    (void)uv;
    (void)col;
    (void)prim;
}

void gif_StartPacketPri(int pri)
{
    (void)pri;
}

int scePadRead(int port, int slot, void *data)
{
    (void)port;
    (void)slot;
    memset(data, 0, 32);
    return 32;
}

void sceVu0ApplyMatrix(void *dst, void *m, void *v)
{
    (void)m;
    memcpy(dst, v, 16);
}

float sceVu0InnerProduct(void *a, void *b)
{
    (void)a;
    (void)b;
    return 0.0f;
}

void sceVu0TransposeMatrix(void *dst, void *src)
{
    (void)dst;
    (void)src;
}

void sceVu0UnitMatrix(void *m)
{
    (void)m;
}

/* ------------------------------------------------------------- the test */

/* a failed check ends the run at the end of its case: the heap or the
   viewer is then not what the next case starts from */
static void stopOnFailure(void)
{
    if (ico_check_failures != 0) {
        exit(ico_check_summary("motion_viewer_test"));
    }
}

static const char *s_slug;
static const MenuEnt *s_menu;
static IosMemPart *s_root;
static int s_menuArg; /* debug_Menu's menuArg: 1 at a tool's first tick */
static int s_closed;  /* the gate sent the tool back to the menu's list */

static void areaLoading(int on)
{
    lock_execIcoMisc = graphics_ready = on;
    systemStatus[6] = on;
}

static void chooseTool(void)
{
    s_menuArg = 1;
    s_closed = 0;
}

/* one Main tick with the tool open, as debug_Menu's state 2 runs it: the
   gate, then the tool.  2: the gate held or closed it; else the tool's
   return */
static int tick(int key)
{
    int r;

    s_ticks++;
    s_key = key;
    memset(&pad[0], 0, sizeof(pad[0]));
    pad[0].flags = key > 0 ? 0x20 : key < 0 ? 0x40 : 0;
    pad[1].ana[0] = pad[1].ana[1] = pad[1].ana[2] = pad[1].ana[3] = 128;
    if ((r = ico_debug_tool_gate(7, s_menuArg)) != 0) {
        if (r < 0) {
            s_closed = 1;
        }
        return 2;
    }
    r = MotionViewer();
    s_menuArg = 0;
    return r;
}

/* the orient table: n rows of the object row's first motion (the last of
   them of the any-motion id when there are three or more), kinds 3, 5, 7,
   ..., among rows of other motions */
static void orientRows(const MenuEnt *e, int n)
{
    const int any = ico_region == ICO_REGION_NTSC    ? 1085
                    : ico_region == ICO_REGION_AUG6  ? 1087
                    : ico_region == ICO_REGION_JUN26 ? 1166
                                                     : 1146;

    for (int i = 0; i < 2468; i++) {
        motionOrient[i].id = -1;
        motionOrient[i].kind = 0;
        motionOrient[i].nextId = any - 1;
    }
    CHECK(e->oriTo - e->oriFrom >= 2 * n || n > 3, "%s %s: %d orient rows", s_slug, e->name,
          e->oriTo - e->oriFrom);
    for (int k = 0; k < n; k++) {
        /* every other row while the range has room, else packed */
        const int at = e->oriFrom + (e->oriTo - e->oriFrom >= 2 * n ? 2 * k : k);

        motionOrient[at].id = k == n - 1 && n >= 3 ? any : e->motFirst;
        motionOrient[at].kind = (3 + 2 * k) % 128;
    }
}

/* the game's own blocks in the partition, through the wrapper that hands a
   failed search back (iosMallocDebug traps after it; both run the same
   search and its check 598) */
static void *gameAlloc(int size, int line)
{
    return iosMallocDebugNoAssert(ios_partition_sugipon, size, "src/lws_kyomi.c", line);
}

/* an object's own function, which the viewer takes while it holds it */
static void objFn(GObj *self)
{
    (void)self;
}

static void newObject(int kind)
{
    Sub15C *d = s_obj->dobj;
    SkelNode *sk = d->skel;

    memset(d, 0, sizeof(*d));
    memset(sk, 0, sizeof(*sk));
    d->skel = sk;
    memset(s_obj, 0, sizeof(*s_obj));
    s_obj->dobj = d;
    s_obj->kind = kind;
    s_obj->fn = objFn;
}

/* the tool chosen while the area loads, opened once it is up, taken to its
   third level with a list of n rows on the object row `row` */
static void openToLists(int row, int n)
{
    const MenuEnt *e = &s_menu[row];

    iosMallocResetPartition(ios_partition_sugipon);
    orientRows(e, n);
    newObject(e->kind);
    s_wantRow = row;
    s_requests = s_windows = 0;
    (void)gameAlloc(64, 1);
    (void)gameAlloc(200, 2);

    areaLoading(1);
    chooseTool();
    for (int i = 0; i < 3; i++) {
        CHECK(tick(1) == 2, "%s %s: the tool ran while the area loads", s_slug, e->name);
    }
    CHECK(s_windows == 0, "%s %s: %d windows drawn while the area loads", s_slug, e->name,
          s_windows);
    areaLoading(0);
    CHECK(tick(0) == 0 && s_level == 0 && CurrentTargetGObj == s_obj,
          "%s %s: the area up: level %d, target %p", s_slug, e->name, s_level,
          (void *)CurrentTargetGObj);
    CHECK(tick(1) == 0, "%s %s: Circle on the object", s_slug, e->name);
    CHECK(tick(1) == 0 && s_level == 1, "%s %s: Circle on the motion at level %d", s_slug, e->name,
          s_level);
}

static void checkOrder(int row, int n)
{
    const MenuEnt *e = &s_menu[row];
    void *a, *b;

    s_asserts = 0;
    openToLists(row, n);
    /* Circle on the orient row */
    CHECK(tick(1) == 0 && s_level == (n > 0 ? 2 : 1), "%s %s n %d: the third level", s_slug,
          e->name, n);
    if (n > 0) {
        CHECK(s_listN == n && s_listBad == 0,
              "%s %s: the list has %d rows (%d not the table's), "
              "want %d",
              s_slug, e->name, s_listN, s_listBad, n);
        CHECK(s_requests == 1 && s_requestKind == 3 && s_listKind0 == 3,
              "%s %s n %d: %d requests, kind %d (the list's first %d)", s_slug, e->name, n,
              s_requests, s_requestKind, s_listKind0);
    } else {
        CHECK(s_requests == 0, "%s %s: %d requests with no orient row", s_slug, e->name,
              s_requests);
    }
    /* the game's own allocations some ticks later */
    a = gameAlloc(16, 101);
    b = gameAlloc(4096, 102);
    CHECK(a != NULL && b != NULL && s_asserts == 0,
          "%s %s n %d: the game's next allocations: %p %p, %d asserts (%s)", s_slug, e->name, n, a,
          b, s_asserts, s_lastAssert);
    stopOnFailure(); /* a broken heap: the rest would walk it */
    /* the rows again after them, then out: the list is freed */
    CHECK(tick(0) == 0 && (n == 0 || s_listBad == 0),
          "%s %s: %d rows changed by the game's "
          "blocks",
          s_slug, e->name, s_listBad);
    CHECK(tick(-1) == 0, "%s %s: Triangle on the list", s_slug, e->name);
    CHECK(tick(-1) == 0, "%s %s: Triangle on the motions", s_slug, e->name);
    CHECK(tick(-1) == -1 && debug_now_motion_viewer == 0, "%s %s: Triangle on the objects", s_slug,
          e->name);
    iosFree(a);
    iosFree(b);
    CHECK(s_asserts == 0, "%s %s n %d: %d asserts at the frees (%s)", s_slug, e->name, n, s_asserts,
          s_lastAssert);
    CHECK(s_obj->fn == objFn && s_obj->dobj->ctrl.shiftStop == 0, "%s %s: the object not let go",
          s_slug, e->name);
}

static void checkSwitch(void)
{
    const MenuEnt *e = &s_menu[0];
    char *fill;

    s_asserts = 0;
    openToLists(0, 7);
    CHECK(tick(1) == 0 && s_level == 2, "%s switch: the third level", s_slug);

    /* the switch: the old area freed, the new one made in its memory, its
       object of the kind where the old one stood */
    areaLoading(1);
    CHECK(tick(0) == 2 && !s_closed, "%s switch: the tool ran or closed while the area loads",
          s_slug);
    iosMallocResetPartition(ios_partition_sugipon);
    fill = gameAlloc(8192, 201);
    memset(fill, 0x5A, 8192);
    newObject(e->kind);
    CHECK(tick(-1) == 2, "%s switch: the tool ran while the area loads", s_slug);
    areaLoading(0);
    CHECK(tick(0) == 2 && s_closed, "%s switch: the gate did not close the tool", s_slug);

    /* chosen again */
    chooseTool();
    s_windows = s_requests = s_objWrites = 0;
    s_level = -1;
    CHECK(tick(0) == 0 && s_level == 0 && s_windows == 1,
          "%s switch: chosen again the viewer is at level %d (%d windows)", s_slug, s_level,
          s_windows);
    CHECK(s_objWrites == 1 && s_obj->dobj->ctrl.shiftStop == 1,
          "%s switch: the new object taken %d times", s_slug, s_objWrites);
    stopOnFailure(); /* the old list still up: Triangle would free it */
    CHECK(tick(-1) == -1 && s_obj->fn == objFn, "%s switch: Triangle does not leave", s_slug);
    for (int i = 0; i < 8192; i++) {
        if (fill[i] != 0x5A) {
            CHECK(0, "%s switch: the new area's block changed at byte %d", s_slug, i);
            break;
        }
    }
    iosFree(fill);
    CHECK(s_asserts == 0 && s_requests == 0, "%s switch: %d asserts (%s), %d requests", s_slug,
          s_asserts, s_lastAssert, s_requests);
    stopOnFailure();

    /* a wait that frees nothing: the viewer's own object, still live with
       its function taken, gets it back when the viewer starts over */
    openToLists(0, 7);
    CHECK(tick(1) == 0 && s_level == 2, "%s wait: the third level", s_slug);
    areaLoading(1);
    CHECK(tick(0) == 2, "%s wait: the tool ran while the area loads", s_slug);
    areaLoading(0);
    CHECK(tick(0) == 2 && s_closed && s_obj->fn == 0, "%s wait: the gate did not close the tool",
          s_slug);
    chooseTool();
    s_level = -1;
    CHECK(tick(0) == 0 && s_level == 0, "%s wait: chosen again the viewer is at level %d", s_slug,
          s_level);
    CHECK(tick(-1) == -1 && s_obj->fn == objFn && s_obj->dobj->ctrl.shiftStop == 0,
          "%s wait: the object did not get its function back", s_slug);
    CHECK(s_asserts == 0, "%s wait: %d asserts (%s)", s_slug, s_asserts, s_lastAssert);
}

/* the allocator's line: a block written past its end, then an allocation */
static void checkNote(const char *dir)
{
    char path[512], line[1024], all[4096] = "";
    char *p;
    FILE *f;
    int saved, fd;

    snprintf(path, sizeof(path), "%s/motion_viewer_note.txt", dir);
    iosMallocResetPartition(ios_partition_sugipon);
    p = iosMallocDebug(ios_partition_sugipon, 32, "src/motionViewer.c", 93);
    memset(p, 0x11, 48);
    s_asserts = 0;
    /* stderr into a file for the one allocation, then back */
    fflush(stderr);
    saved = dup(2);
    fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (saved < 0 || fd < 0 || dup2(fd, 2) < 0) {
        printf("FAIL: cannot write %s\n", path);
        exit(1);
    }
    p = gameAlloc(16, 101);
    fflush(stderr);
    dup2(saved, 2);
    close(saved);
    close(fd);
    CHECK(p == NULL && s_asserts == 1 && strstr(s_lastAssert, ":598") != NULL,
          "note: %d asserts (%s)", s_asserts, s_lastAssert);
    f = fopen(path, "r");
    while (f != NULL && fgets(line, sizeof(line), f) != NULL) {
        strncat(all, line, sizeof(all) - strlen(all) - 1);
    }
    if (f != NULL) {
        fclose(f);
    }
    remove(path);
    CHECK(strstr(all, "ios: MALLOC: partition \"") != NULL &&
              strstr(all, "has no free area header (written over), found for src/lws_kyomi.c "
                          "line 101 asking 16 bytes") != NULL &&
              strstr(all, "(32 bytes, allocated by src/motionV line 93) ends 0 bytes before "
                          "it") != NULL,
          "note: the line is \"%s\"", all);
    iosMallocResetPartition(ios_partition_sugipon);
}

int main(int argc, char **argv)
{
    static const char *const slugs[] = {"pal", "jpn", "kor", "cn", "chn", "ntsc", "aug6", "jun26"};
    static const int sizes[] = {0, 1, 2, 69};
    const char *dir = argc > 1 ? argv[1] : ".";
    Sub15C *d = calloc(1, sizeof(*d));
    SkelNode *sk = calloc(1, sizeof(*sk));

    s_obj = calloc(1, sizeof(*s_obj));
    if (d == NULL || sk == NULL || s_obj == NULL || ico_arena_init() != 0) {
        fprintf(stderr, "FAIL: no memory\n");
        return 1;
    }
    d->skel = sk;
    s_obj->dobj = d;
    s_root = iosMallocInitPartition(ico_arena_ee_addr(0x760000), ico_arena_ee_addr(0x1FEFFF0));
    ios_partition_sugipon = iosMallocSetPartition(s_root, 1 << 20, 16);
    if (ios_partition_sugipon == NULL) {
        fprintf(stderr, "FAIL: no partition\n");
        return 1;
    }
    for (int k = 0; k < 128; k++) {
        snprintf(motionOriKind[k].s, sizeof(motionOriKind[k].s), "kind%03d", k);
    }
    for (size_t s = 0; s < sizeof(slugs) / sizeof(slugs[0]); s++) {
        s_slug = slugs[s];
        if (ico_region_select(s_slug) != 0) {
            fprintf(stderr, "FAIL: no disc \"%s\"\n", s_slug);
            return 1;
        }
        s_menu = ico_region == ICO_REGION_NTSC    ? objMenu_ntsc
                 : ico_region == ICO_REGION_AUG6  ? objMenu_aug6
                 : ico_region == ICO_REGION_JUN26 ? objMenu_jun26
                                                  : objMenu_pal;
        for (int row = 0; row < 5; row++) {
            checkOrder(row, 7);
            stopOnFailure();
        }
        for (size_t k = 0; k < sizeof(sizes) / sizeof(sizes[0]); k++) {
            checkOrder(0, sizes[k]);
            stopOnFailure();
        }
        checkSwitch();
        stopOnFailure();
    }
    checkNote(dir);
    return ico_check_summary("motion_viewer_test");
}
