/* rd_debug_test.c: common/src/debug.c on the host.
 *
 * debug.c, GifPacket.c, DisplayList.c and DmaPacket.c compiled as the window
 * build compiles them (ICO_HOST, ICO_RD), sifdev_host.c for host0:, the
 * rest of the game stubbed below (none of it runs on the paths tested).
 *
 * Checks, on the recording (no device needed):
 *   - the debug font: debug_Init builds the glyph packets; debug_Printf of
 *     "-" records, in list 12, UI space, the points the VU1 routine
 *     (START_DEBUG_FONT) makes of the packet: every glyph and outline pixel
 *     of the 8 x 8 bitmap row 0x7F (made here as debug_makeBackImage does),
 *     at the cursor plus (k, 2 j) in 12.4, Z 0x7FFFFFFF, the text colour with
 *     alpha 0x70 or black with 0x60; a second glyph one advance
 *     (12 x 512 / 640 px) to the right; a space adds no point;
 *   - the debug menu: developer mode on, SELECT opens it, and the frame 66
 *     frames later holds exactly the points of its strings (the title, the
 *     first eleven captions read through the 64-bit DbgMenuItem stride, the
 *     bug list), the first row in the cursor colour;
 *   - the option list: CIRCLE on "Debug Mode" and the next frame holds the
 *     points of "DEBUG MODE", its help line and the 13 option lines as
 *     debug_Mode formats them from the retail values (the European page's
 *     last four switches, the grey "------ other discs ------" line and
 *     DebugZoom added after them, then the page's first rows);
 *   - the font window: debug_PrintFontWindow then debug_FlushFont draws the
 *     line with debug_window_flag set and nothing without;
 *   - the option file ([dev] debug_option): TRIANGLE on the option page
 *     writes host0:thisIsYourDebugOption (a temporary folder here); with
 *     developer mode and debug_option 1 debug_VariableInit loads it back,
 *     with debug_option 0 or developer mode off it keeps the retail values;
 *   - the game variants' bind (port/game/variants.h): debug_VariableInit
 *     hands over the five switches the variants hold and debug_MenuOpen;
 *     the menu opened through that opener (as Options > Extras > Game
 *     variants > Debug menu does) is up on each of the next three ticks with
 *     no pad, its title and bug list drawn, and nothing drew while closed;
 *   - the rows on every disc: the European family's 27; the USA disc's and
 *     the August 2001 preview's own 26 (Tsuresari Time Zero after Collision
 *     Test, no Hint Start); the June 2001 demo's own 25, a separator line the
 *     cursor skips and Tsuresari Time Zero added from the other discs; Up
 *     from the first row then Circle runs Tsuresari Time Zero on each;
 *   - Debug Mode's switches on every disc (debug_ModeRowInfo): each disc's
 *     own names, in its order, with its ranges (SnapSize 0 to 3 on the 2001
 *     builds, the demo's Scissoring 0 to 2 and DebugZoom), then on all but
 *     the demo the separator and DebugZoom; on the page Right changes the
 *     first switch, Up from the first row reaches the last, Down skips the
 *     separator; TRIANGLE writes the disc's own names only, in order, which
 *     read back set the values; a file in the Japanese order on a disc with
 *     another list sets nothing; a value outside its switch's range is set
 *     to the nearer end;
 *   - nothing reached the decoder as an undecoded register.
 * Then on a Vulkan device (exit 77 without one): a printed glyph changes
 * SCENE where its points fall, and debug_SnapShot writes a PNG under
 * host0:screenshots/.
 *
 * Exit 0, 1 on a mismatch, 77 when there is no device (after the recording
 * checks passed).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rd_internal.h"
#include "vk/rhi_vk.h"
#include "GifHost.h"
#include <sifdev.h>
#include "../../core/region.h" /* ico_region_select */

static int failures;

#define CHECK(c, ...)                                                                              \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                            \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

/* ------------------------------------------------ debug.c's entry points */
void debug_Init(void);
void debug_VariableInit(void);
int debug_MenuIsUp(void);
void debug_Printf(int a, int b, unsigned int c, const char *fmt, ...);
void debug_PrintFontWindow(int col, const char *fmt, ...);
void debug_FlushFont(void);
void debug_Menu(void);
void debug_Menu_off(void);
void debug_MenuOpen(void);
int debug_MenuRowCount(void);
const char *debug_MenuRowLabel(int row);
int debug_ModeRowInfo(int row, const char **name, int *min, int *max, int *own);
extern int debug_one_hit_only, debug_ignore_dodge, debug_enemy_battle_type,
    debug_ignore_demo_camera, debug_hand_camera, debugBackGroundDisableFlag,
    debug_chain_cycle_speed, debug_chain_slow_speed;
int debug_SnapShot(int idx);
void dl_Init(void);
void dl_SetDLPriority(int pri);
void dl_Swap(void);
void dl_Clear(void);
extern int debug_window_flag;
extern int debug_font_flag;
extern void debug_ClearFontWindow(void);
extern int debug_hair_tight_level;
extern int debug_zoom_per;
extern int debug_snapshot_size;

/* ------------------------------------------ what the four files import */
int ScreenWidth = 512, ScreenHeight = 512;

float center_X = 2048.0f, center_Y = 2048.0f;

int screenOffsetX, screenOffsetY;

int fbKeep;

void *ios_partition_common, *ios_partition_seki, *ios_partition_sugipon, *ios_partition_smotion,
    *ios_partition_dmotion, *ios_partition_hara, *ios_partition_oomori, *ios_partition_horagai,
    *ios_partition_sound, *ios_partition_sound_semi;

void *dmaVif;

/* port/platform/hwregs.c: the EE timer registers debug_Init starts */
__attribute__((aligned(16))) volatile unsigned char ico_hw_eeio[0x10000];

/* the game's PadState (typedef.h), pad[16] (main.h) */
typedef struct {
    int now, flags, rel, rep, old;
    unsigned int hist[16];
    unsigned char ana[4];
} TestPad;

TestPad pad[16];

int systemStatus[12];

int frame_count, stage_no, game_pause, enable_game_pause, girlControlMode;

/* main.c's; debug_VariableInit clears it on the 2001 builds only */
int graphics_ready;

int gFlagGameClear, debugAdpcmOn, debugKindOld, seEnvForceClose, scpBoyControlReadDisable;

int mpegPlayReturnStage;

/* the stage manager's words port/game/debug_menu_gate.c reads (main.c,
   StageManager.c) */
int lock_execIcoMisc, stageManagerFreeResourceFlag, mpegPlay;

/* the gate's call before a Stage Setting tick (stage_tool_keep_test holds it) */
void ico_stage_tool_before(void);

void ico_stage_tool_before(void) {}

void *boyGObj, *CurrentTargetGObjSub;

/* the stage record as debug.c is built here: sizeof(StgPre) on a 64-bit
   host (the disc's record is 404 bytes; port/test/layout_asserts.c holds
   that size for the EE layout only) */
#define STG_SIZE 416

/* tables and records debug.c reaches only from the paths not tested */
_Alignas(64) unsigned char mc[16384];

unsigned char db[1024], stageData[106 * STG_SIZE], seDef[0x600 * 0x48], adpcmFile[0x70 * 0x40],
    initFunc[64 * 64], objKindData[256 * 64], brainGirl[8192], gameSysMainSaveBuff[32768],
    gameSysMemoryFuncList[256], seKind[256], iosPadConfDefault[256];

void *iosMallocDebug(void *part, int size, const char *file, int line)
{
    (void)part;
    (void)file;
    (void)line;
    return calloc(1, (size_t)size);
}

void iosFree(void *p)
{
    free(p);
}

void debug_assert(const char *file, int line)
{
    printf("debug_assert %s:%d\n", file, line);
    abort();
}

void debug_assertMessage(const char *file, int line, const char *mes)
{
    printf("debug_assertMessage %s:%d %s\n", file, line, mes);
    abort();
}

void ico_assert(const char *file, int line, const char *e)
{
    printf("assert %s:%d %s\n", file, line, e);
    abort();
}

void mc_Reset(void) {}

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

void FlushCache(int op)
{
    (void)op;
}

void sceDmaSend(void *ch, void *addr)
{
    (void)ch;
    (void)addr;
}

int sceGsSyncPath(int mode, int timeout)
{
    (void)mode;
    (void)timeout;
    return 0;
}

/* port/game/options.c, driven by the test */
static int s_dev, s_option;

int ico_opt_developer_mode(void)
{
    return s_dev;
}

int ico_opt_debug_option(void)
{
    return s_option;
}

/* port/platform/host_config.c: ico_host0_set_root replaces it here */
int ico_host_pref_dir(char *out, size_t size)
{
    snprintf(out, size, ".");
    return 0;
}

/* The rest: functions the debug menu's other entries and tools call.  None
   runs here; each fails the test if it does. */
#define UNUSED_FN(name)                                                                            \
    int name(void);                                                                                \
    int name(void)                                                                                 \
    {                                                                                              \
        printf("FAIL: %s called\n", #name);                                                        \
        failures++;                                                                                \
        return 0;                                                                                  \
    }

UNUSED_FN(ClipCollision)
UNUSED_FN(ClipWallDebug)
UNUSED_FN(CopyVector)
UNUSED_FN(DebugDisp1Collision)
UNUSED_FN(DebugDispBox)
UNUSED_FN(DebugHintStart)
UNUSED_FN(DrawCollision)
UNUSED_FN(DrawCollisionRay)
UNUSED_FN(EffectTool)
UNUSED_FN(GetRootPosition)
UNUSED_FN(GetWallAttribute)
UNUSED_FN(IsTopHint)
UNUSED_FN(MatrixDrive_GetMatrix)
UNUSED_FN(MatrixDrive_PopMatrix)
UNUSED_FN(MatrixDrive_PushMatrix)
UNUSED_FN(MatrixDrive_TransMatrixV)
UNUSED_FN(MotionViewer)
UNUSED_FN(SgGetSlotStatus)
UNUSED_FN(_ACTDebugPrint)
UNUSED_FN(_AddVector)
UNUSED_FN(backStageProcessInStage)
UNUSED_FN(brainCheckView)
UNUSED_FN(brainGetLevel)
UNUSED_FN(debug_CameraEditor)
UNUSED_FN(debug_TargetGObj)
UNUSED_FN(debug_WayTool)
UNUSED_FN(gamesysMemoryLoad)
UNUSED_FN(gamesysMemorySave)
UNUSED_FN(gsb_Init)
UNUSED_FN(gsb_StageSetting)
UNUSED_FN(iosMcChdirProduct)
UNUSED_FN(iosMcDelete)
UNUSED_FN(iosMcFormat)
UNUSED_FN(iosMcGetBlockSaveInfo)
UNUSED_FN(iosMcGetDir)
UNUSED_FN(iosMcGetInfo)
UNUSED_FN(iosMcLoadGameBlock)
UNUSED_FN(iosMcLoadProductBlock)
UNUSED_FN(iosMcSaveGameBlock)
UNUSED_FN(iosMcSaveIconBlock)
UNUSED_FN(iosMcSaveProductBlock)
UNUSED_FN(iosMcSync)
UNUSED_FN(iosMcTest)
UNUSED_FN(iosMcUnformat)
UNUSED_FN(iosPadConnect)
UNUSED_FN(iosPadGetStick)
UNUSED_FN(iosPadRead)
UNUSED_FN(iosPadStickCameraCoord)
UNUSED_FN(isysGObjGetExist_begin)
UNUSED_FN(isysGObjGetExist_next)
UNUSED_FN(prim_DispWireSphere)
UNUSED_FN(sceVu0UnitMatrix)
UNUSED_FN(scpTriggerPosBall)
UNUSED_FN(soundReverbDepthGet)
UNUSED_FN(soundReverbDepthSet)
UNUSED_FN(soundSeGroupStop)
UNUSED_FN(staffRollStart)
UNUSED_FN(stgmgrForceSwitchWithFade)
UNUSED_FN(tex_ListTool)

/* the calls ADPCM TEST, Stage Select and Free Camera make: counted, the
   last argument kept */
static int s_adpcmPlays, s_adpcmKind, s_stageSwitches, s_stageTo, s_cameraModes, s_pad2Claims;
static int s_stageCalls;

struct SqEntry;

void scpAdpcmPlayRequestFunc(int kind, struct SqEntry **id, int ch, int loopNum, int play)
{
    (void)id;
    (void)ch;
    (void)loopNum;
    (void)play;
    s_adpcmPlays++;
    s_adpcmKind = kind;
}

/* SE TEST's play: counted, the position kept */
static int s_sePlays;
static const float *s_sePos;

int soundSeDefPlay(int kind, unsigned int owner, float *pos, int playMode);

int soundSeDefPlay(int kind, unsigned int owner, float *pos, int playMode)
{
    (void)kind;
    (void)owner;
    (void)playMode;
    s_sePlays++;
    s_sePos = pos;
    return 0;
}

/* the camera's mode as the tools set it */
static int s_cameraMode = 3;

void CameraSetMode(int mode)
{
    s_cameraMode = mode;
    s_cameraModes++;
}

int CameraGetMode(void);

int CameraGetMode(void)
{
    return s_cameraMode;
}

/* port/platform/trace_host.h: the Main tick (the Camera Editor's open) */
static unsigned int s_mainTicks;

unsigned int ico_host_main_ticks(void);

unsigned int ico_host_main_ticks(void)
{
    return s_mainTicks;
}

void stgmgrForceSwitch(int stage)
{
    s_stageSwitches++;
    s_stageTo = stage;
}

/* the rest of Stage Select's way into a stage */
void ACTGame_SetActors_Debug(int stage, int on)
{
    (void)stage;
    (void)on;
    s_stageCalls++;
}

void gflagOn(int flag)
{
    (void)flag;
    s_stageCalls++;
}

void gflagOff(int flag)
{
    (void)flag;
    s_stageCalls++;
}

void kanbanInit(int a)
{
    (void)a;
    s_stageCalls++;
}

void soundDataSegAllClose(int a, int b)
{
    (void)a;
    (void)b;
    s_stageCalls++;
}

/* port/game/debug_menu_live.c and port/input/input.h, faked: the entries and
   stages the disc lacks are the ones marked here; the refusals counted */
static unsigned char s_adpcmMissing[128], s_stageMissing[128];
static int s_adpcmRefused, s_stageRefused;

int ico_debug_adpcm_on_disc(int no)
{
    return no <= 0 || no >= 128 || !s_adpcmMissing[no];
}

int ico_debug_adpcm_play_ok(int no)
{
    if (ico_debug_adpcm_on_disc(no)) {
        return 1;
    }
    s_adpcmRefused++;
    return 0;
}

int ico_debug_stage_on_disc(int stage)
{
    return stage <= 0 || stage >= 128 || !s_stageMissing[stage];
}

int ico_debug_stage_switch_ok(int stage)
{
    if (ico_debug_stage_on_disc(stage)) {
        return 1;
    }
    s_stageRefused++;
    return 0;
}

void ico_input_debug_pad2_claim(void)
{
    s_pad2Claims++;
}

/* Tsuresari Time Zero's call (backStage.c): counted */
static int s_timeZero;

void backStageDebugTimeZero(void)
{
    s_timeZero++;
}

/* GsBase.c: Stage Setting's rows, for the Debug menu's log line */
int gsb_StageSettingRowCount(int *added)
{
    if (added != NULL) {
        *added = 0;
    }
    return 11;
}

/* called by debug_VariableInit */
void ChangeFieldCollisionDebugMode(int on)
{
    (void)on;
}

/* port/game/variants.c, called by debug_VariableInit: what it was given */
static struct {
    int binds;
    int *oneHit, *dodge, *battle, *demoCam, *hand;
    int chainBinds;
    int *chainCycle, *chainSlow;
    void (*menuOpen)(void);
} s_bind;

void ico_variants_bind_debug(int *one_hit, int *ignore_dodge, int *battle_type,
                             int *ignore_demo_camera, int *hand_camera, void (*menu_open)(void))
{
    s_bind.binds++;
    s_bind.oneHit = one_hit;
    s_bind.dodge = ignore_dodge;
    s_bind.battle = battle_type;
    s_bind.demoCam = ignore_demo_camera;
    s_bind.hand = hand_camera;
    s_bind.menuOpen = menu_open;
}

void ico_variants_bind_debug_chain(int *cycle_speed, int *slow_speed)
{
    s_bind.chainBinds++;
    s_bind.chainCycle = cycle_speed;
    s_bind.chainSlow = slow_speed;
}

/* GsBase.h's sceVu0IVECTOR copy (debug_PrintCharacter) */
void _CopyIVector(int *d, const int *s)
{
    memcpy(d, s, 16);
}

/* ---------------------------------------------------- reading the frame */

typedef struct Pt {
    int x, y;
    uint32_t z;
    uint8_t rgba[4];
} Pt;

#define MAX_PTS 65536

typedef struct Pts {
    int n;
    int other; /* list 12 commands that are not point batches */
    Pt p[MAX_PTS];
} Pts;

static Pts s_pts;

static void collectPts(void *user, int list, uint32_t index, const RdCmd *c, const RdStateBlock *s)
{
    Pts *o = user;
    const RdFrame *f = rd__last_frame();
    (void)index;
    (void)s;
    if (list != 12 || c->type != RDC_SCREEN) {
        return;
    }
    if (c->b[0] != RD_PRIM_POINTS || c->b[1] != RD_SPACE_UI) {
        o->other++;
        return;
    }
    const RdScreenVtx *v = (const RdScreenVtx *)(f->payload + c->u[0]);
    for (uint32_t i = 0; i < c->u[1] && o->n < MAX_PTS; i++) {
        o->p[o->n].x = v[i].x;
        o->p[o->n].y = v[i].y;
        o->p[o->n].z = v[i].z;
        memcpy(o->p[o->n].rgba, v[i].rgba, 4);
        o->n++;
    }
}

/* closes the frame and reads list 12's points */
static const Pts *endFrame(void)
{
    dl_Swap();
    const RdFrame *f = rd__last_frame();
    s_pts.n = 0;
    s_pts.other = 0;
    if (f) {
        RdStateBlock st = f->startState;
        rd__walk(f, 0, &st, collectPts, &s_pts);
    }
    return &s_pts;
}

/* the points of one character: glyph (alpha 0x70) and outline (0x60) */
static int s_glyph[256], s_outline[256];

static void measureGlyphs(void)
{
    for (int c = 1; c < 256; c++) {
        char s[2] = {(char)c, 0};
        debug_Printf(0, 0, 0xFFFFFF00u, "%s", s);
        const Pts *p = endFrame();
        for (int i = 0; i < p->n; i++) {
            if (p->p[i].rgba[3] == 0x70) {
                s_glyph[c]++;
            } else if (p->p[i].rgba[3] == 0x60) {
                s_outline[c]++;
            }
        }
    }
}

static int strPts(const char *s)
{
    int n = 0;
    for (; *s; s++) {
        n += s_glyph[(unsigned char)*s] + s_outline[(unsigned char)*s];
    }
    return n;
}

static int strGlyphPts(const char *s)
{
    int n = 0;
    for (; *s; s++) {
        n += s_glyph[(unsigned char)*s];
    }
    return n;
}

/* --------------------------------------------------------- the checks */

/* '-' (glyph 0x2D, bitmap rows 00 00 00 7F 00 00 00 00) as
   debug_makeBackImage and debug_MakeFont turn it into points */
static int expectedDash(int px, int py, const uint8_t col[4], Pt *out)
{
    static const unsigned char rows[8] = {0, 0, 0, 0x7F, 0, 0, 0, 0};
    unsigned short a[16] = {0}, b[16] = {0};
    int n = 0;
    for (int j = 0; j < 8; j++) {
        b[j + 1] = (unsigned short)(rows[j] << 1);
    }
    a[0] = b[0] | (b[0] << 1) | (b[0] >> 1) | b[1] | (b[1] << 1) | (b[1] >> 1);
    for (int j = 1; j < 9; j++) {
        a[j] = b[j - 1] | (b[j - 1] << 1) | (b[j - 1] >> 1) | b[j] | (b[j] << 1) | (b[j] >> 1) |
               b[j + 1] | (b[j + 1] << 1) | (b[j + 1] >> 1);
    }
    for (int j = 0; j < 10; j++) {
        a[j] = (unsigned short)(a[j] << 1);
    }
    for (int j = 0; j < 10; j++) {
        a[j] = a[j] & (unsigned short)~b[j];
    }
    for (int j = 0; j < 9; j++) {
        unsigned short m0 = b[j], m1 = a[j];
        for (int k = 0; k < 10; k++, m0 >>= 1, m1 >>= 1) {
            if ((m0 & 1) || (m1 & 1)) {
                Pt *p = &out[n++];
                p->x = ((px + k) * 16) & 0xFFFF;
                p->y = ((py + j * 2) * 16) & 0xFFFF;
                p->z = 0x7FFFFFFFu;
                if (m0 & 1) {
                    memcpy(p->rgba, col, 4);
                } else {
                    static const uint8_t black[4] = {0, 0, 0, 0x60};
                    memcpy(p->rgba, black, 4);
                }
            }
        }
    }
    return n;
}

static void checkFont(void)
{
    const uint8_t col[4] = {0xFF, 0x80, 0x00, 0x70};
    Pt want[128];
    /* debug_PrintCharacter's cursor: x * W / 640 + 2048 - W / 2,
       y * H / 224 + 2048 - H / 2 - 1 */
    int px = 100 * 512 / 640 + 2048 - 256, py = 50 * 512 / 224 + 2048 - 256 - 1;
    int n = expectedDash(px, py, col, want);

    debug_Printf(100, 50, 0xFF800000u, "-");
    const Pts *p = endFrame();
    CHECK(n > 7 && p->n == n, "'-': %d points recorded, %d expected", p->n, n);
    CHECK(p->other == 0, "list 12 holds %d other screen commands", p->other);
    for (int i = 0; i < n && i < p->n; i++) {
        const Pt *a = &p->p[i], *b = &want[i];
        if (a->x != b->x || a->y != b->y || a->z != b->z || memcmp(a->rgba, b->rgba, 4) != 0) {
            CHECK(0, "'-' point %d: %d,%d z %08x rgba %u %u %u %u, expected %d,%d %08x %u %u %u %u",
                  i, a->x, a->y, a->z, a->rgba[0], a->rgba[1], a->rgba[2], a->rgba[3], b->x, b->y,
                  b->z, b->rgba[0], b->rgba[1], b->rgba[2], b->rgba[3]);
            break;
        }
    }

    /* "- -": the second dash two advances to the right (the space's MSCAL 12
       adds no point), the advance being ScreenWidth * 12 / 640 = 9.6 px */
    debug_Printf(100, 50, 0xFF800000u, "- -");
    p = endFrame();
    CHECK(p->n == 2 * n, "'- -': %d points, %d expected", p->n, 2 * n);
    if (p->n == 2 * n) {
        /* the cursor after two advances, in the VU's float arithmetic */
        float adv = (float)512 * 12.0f / 640.0f, cur = (float)px;
        int k0 = p->p[0].x / 16 - px;
        cur += adv;
        cur += adv;
        CHECK(p->p[n].x == (int)(((float)k0 + cur) * 16.0f) && p->p[n].y == p->p[0].y,
              "second dash at %d,%d, first at %d,%d", p->p[n].x, p->p[n].y, p->p[0].x, p->p[0].y);
    }
}

static const char *const kMenuCaptions[11] = {
    "Debug Mode",    "Free Camera",   "Stage Select", "Target Object", "Stage Setting", "Way Test",
    "Camera Editor", "Motion Viewer", "Effect Tool",  "TextureList",   "Snap Shot"};

static void checkMenu(void)
{
    char buf[128];
    const Pts *p;
    int want, frame;

    s_dev = 1;
    systemStatus[1] = 2;
    /* SELECT opens the menu: nothing drawn that tick */
    pad[0].flags = 0x100;
    debug_Menu();
    p = endFrame();
    CHECK(p->n == 0, "the opening tick draws %d points", p->n);
    pad[0].flags = 0;
    /* 66 ticks: the captions are whole (csvScroll 130) and the blink line
       is off on the 66th (menuBlink back at 0) */
    for (frame = 1; frame <= 66; frame++) {
        debug_Menu();
        p = endFrame();
    }
    want = strPts("DEBUG MENU");
    for (int i = 0; i < 11; i++) {
        snprintf(buf, sizeof(buf), "  %s", kMenuCaptions[i]);
        want += strPts(buf);
    }
    want += strPts("FIXED BUG ID LIST") + strPts("B2850   TOO HARD TO PICK UP LASER") +
            strPts("B2890   ILLEGAL CAGE CHAIN DYNAMICS");
    CHECK(p->n == want, "menu: %d points, %d for its strings", p->n, want);
    {
        int cursor = 0;
        for (int i = 0; i < p->n; i++) {
            if (p->p[i].rgba[0] == 0xFF && p->p[i].rgba[1] == 0x40 && p->p[i].rgba[2] == 0x40 &&
                p->p[i].rgba[3] == 0x70) {
                cursor++;
            }
        }
        CHECK(cursor == strGlyphPts("  Debug Mode"), "menu: %d cursor-colour points, %d expected",
              cursor, strGlyphPts("  Debug Mode"));
    }

    /* CIRCLE on "Debug Mode", then the option page */
    pad[0].flags = 0x20;
    debug_Menu();
    endFrame();
    pad[0].flags = 0;
    debug_Menu();
    p = endFrame();
    {
        /* the European disc's rows 72..77 (its own 72..75, the separator
           line, DebugZoom added from the June 2001 demo) and 0..6 (debug.c,
           debug_ModeRow) with their values after debug_VariableInit,
           systemStatus {1, 2}: "%c%s : %s(%d)" or "%c%s : %d", '>' on the
           cursor's (0), the separator " %s" in grey */
        static const struct {
            const char *name, *val;
            int n;
        } opt[13] = {{" IGNORE DODGE       ", "Off", 0},
                     {" GAME CLEAR COUNT   ", NULL, 0},
                     {" GIRL PAD CONTROL   ", "Off", 0},
                     {" NO BREAST HANG     ", "Off", 0},
                     {NULL, NULL, 0},
                     {" DebugZoom          ", NULL, 100},
                     {" FrameStep          ", "Double", 2},
                     {" NTSC/PAL           ", "PAL", 1},
                     {" IgnoreDemoCamera   ", "Off", 0},
                     {" DebugFrameStep     ", NULL, 15},
                     {" DebugFont          ", "Through-Low", 0},
                     {" DebugFont2         ", "Off", 0},
                     {" DebugFont3         ", "Off", 0}};

        int grey = 0;

        want = strPts("DEBUG MODE") + strPts("Push '\202' to save debug options.");
        for (int i = 0; i < 13; i++) {
            if (opt[i].name == NULL) {
                snprintf(buf, sizeof(buf), " %s", "------ other discs ------");
            } else if (opt[i].val != NULL) {
                snprintf(buf, sizeof(buf), "%c%s : %s(%d)", i == 6 ? '>' : ' ', opt[i].name,
                         opt[i].val, opt[i].n);
            } else {
                snprintf(buf, sizeof(buf), "%c%s : %d", ' ', opt[i].name, opt[i].n);
            }
            want += strPts(buf);
        }
        CHECK(p->n == want, "option page: %d points, %d for its strings", p->n, want);
        for (int i = 0; i < p->n; i++) {
            if (p->p[i].rgba[0] == 0x80 && p->p[i].rgba[1] == 0x80 && p->p[i].rgba[2] == 0x80 &&
                p->p[i].rgba[3] == 0x70) {
                grey++;
            }
        }
        CHECK(grey == strGlyphPts(" ------ other discs ------"),
              "option page: %d grey points, %d for the separator line", grey,
              strGlyphPts(" ------ other discs ------"));
    }
}

/* one Debug menu tick with these pad bits */
static void menuTick(int rep, int flags)
{
    pad[0].rep = rep;
    pad[0].flags = flags;
    pad[0].now = 0;
    debug_Menu();
    endFrame();
    pad[0].rep = pad[0].flags = 0;
}

/* The Debug menu's rows on every disc (debug_MenuRowCount, debug_MenuRowLabel,
   debug.c's end): the European family's 27; the USA disc's and the August
   2001 preview's own 26 (Collision Test then Tsuresari Time Zero, no Hint
   Start); the June 2001 demo's own 25, a separator line and Tsuresari Time
   Zero added from the other discs.  On each disc Up from the first row and
   Circle runs Tsuresari Time Zero (once, and the menu closes as its row
   says); on the demo Up from it skips the separator to Collision Test and
   Down from there back onto it. */
static void checkMenuRows(void)
{
    static const char *const shared[25] = {
        "Debug Mode",  "Free Camera",   "Stage Select",    "Target Object",  "Stage Setting",
        "Way Test",    "Camera Editor", "Motion Viewer",   "Effect Tool",    "TextureList",
        "Snap Shot",   "Memory Card",   "STAFF ROLL TEST", "ADPCM TEST",     "SE TEST",
        "REVERB TEST", "Game Over",     "Ending Demo",     "BackStage Test", "LoadINFO",
        "Chara Info",  "Pad2 Control",  "DispBox",         "DispBall",       "Collision Test"};

    static const struct {
        const char *slug;
        int n;
        const char *tail[2];
    } disc[7] = {{"pal", 27, {"Hint Start", "Tsuresari Time Zero"}},
                 {"jpn", 27, {"Hint Start", "Tsuresari Time Zero"}},
                 {"kor", 27, {"Hint Start", "Tsuresari Time Zero"}},
                 {"cn", 27, {"Hint Start", "Tsuresari Time Zero"}},
                 {"ntsc", 26, {"Tsuresari Time Zero", NULL}},
                 {"aug6", 26, {"Tsuresari Time Zero", NULL}},
                 {"jun26", 27, {"------ other discs ------", "Tsuresari Time Zero"}}};

    const int dev = s_dev;

    s_dev = 1;
    for (int d = 0; d < 7; d++) {
        const char *slug = disc[d].slug;
        ico_region_select(slug);
        CHECK(debug_MenuRowCount() == disc[d].n, "debug menu %s: %d rows, %d expected", slug,
              debug_MenuRowCount(), disc[d].n);
        for (int i = 0; i < disc[d].n; i++) {
            const char *want = i < 25 ? shared[i] : disc[d].tail[i - 25];
            const char *got = debug_MenuRowLabel(i);
            CHECK(got != NULL && want != NULL && strcmp(got, want) == 0,
                  "debug menu %s: row %d \"%s\", \"%s\"", slug, i, got ? got : "(null)",
                  want ? want : "(null)");
        }
        CHECK(debug_MenuRowLabel(disc[d].n) == NULL && debug_MenuRowLabel(-1) == NULL,
              "debug menu %s: no row past the list", slug);
        /* Up from the first row, Circle: Tsuresari Time Zero runs and closes it */
        debug_Menu_off();
        debug_MenuOpen();
        s_timeZero = 0;
        menuTick(0x1000, 0);
        menuTick(0, 0x20);
        menuTick(0, 0);
        CHECK(
            s_timeZero == 1 && debugBackGroundDisableFlag == 0,
            "debug menu %s: the last row ran Tsuresari Time Zero %d times and closed the menu (%d)",
            slug, s_timeZero, debugBackGroundDisableFlag);
        if (strcmp(slug, "jun26") == 0) {
            /* Up from Tsuresari Time Zero skips the separator; Down comes back */
            debug_MenuOpen();
            s_timeZero = 0;
            menuTick(0x1000, 0);
            menuTick(0x1000, 0);
            menuTick(0x4000, 0);
            menuTick(0, 0x20);
            menuTick(0, 0);
            CHECK(s_timeZero == 1,
                  "debug menu jun26: Up, Up, Down, Circle ran Tsuresari Time Zero %d times",
                  s_timeZero);
        }
        debug_Menu_off();
        debugBackGroundDisableFlag = 0;
    }
    ico_region_select("pal");
    s_dev = dev;
}

/* the points of "NOT ON THIS DISC" drawn in this tick's frame, grey */
static int greyNotOnDisc(const Pts *p)
{
    int grey = 0;
    for (int i = 0; i < p->n; i++) {
        grey += p->p[i].rgba[3] == 0x70 && p->p[i].rgba[0] == 0x80;
    }
    return grey;
}

/* one tick of the Debug menu with a row open; the frame's grey glyph points */
static int rowTick(int rep, int flags)
{
    pad[0].rep = rep;
    pad[0].flags = flags;
    pad[0].now = 0;
    debug_Menu();
    const int grey = greyNotOnDisc(endFrame());
    pad[0].rep = pad[0].flags = 0;
    return grey;
}

/* The Debug menu's rows against the disc (debug.c with port/game/
   debug_menu_live.c faked above), on the European disc:
   - ADPCM TEST: Circle plays an entry the disc holds (and returns to the
     menu's list, the game's own); on one it lacks the list says NOT ON
     THIS DISC (grey), Circle plays nothing and the list stays (the next
     entry plays);
   - Stage Select: Circle on a row whose pack the disc lacks enters nothing
     and the list stays; a NOCD_ row's Circle is the game's own (nothing
     entered, the menu closes); a row the disc holds is entered;
   - Free Camera claims the second controller each tick it runs and Select
     leaves it for the list;
   - SE TEST with no boy (the stage switch after the title's opening movie,
     where a Circle crashed reading his position): Circle plays the sound
     without a position;
   - debug_MenuIsUp (op.c's title countdown starts over while it is 1): 1
     from the opening to the close, with a tool open too. */
static void checkDiscLists(void)
{
    const int dev = s_dev;
    const int least = strGlyphPts("NOT ON THIS DISC");

    s_dev = 1;
    ico_region_select("pal");
    for (int i = 0; i < 0x70; i++) {
        snprintf((char *)&adpcmFile[i * 0x40], 0x40, "sound/ICO_ADPCM/s%d.int", i);
    }
    for (int i = 0; i < 106; i++) {
        snprintf((char *)&stageData[i * STG_SIZE + 0x20], 32, "st%02d", i);
        snprintf((char *)&stageData[i * STG_SIZE + 0x80], 32, "STG%02d", i);
    }
    snprintf((char *)&stageData[3 * STG_SIZE + 0x80], 32, "STGONLYSAMPLE_X");
    snprintf((char *)&stageData[4 * STG_SIZE + 0x80], 32, "STGNOCD_X");
    memset(s_adpcmMissing, 0, sizeof(s_adpcmMissing));
    memset(s_stageMissing, 0, sizeof(s_stageMissing));
    s_adpcmMissing[2] = 1;
    s_stageMissing[3] = s_stageMissing[4] = 1;
    systemStatus[6] = 0;

    /* ADPCM TEST: row 13 */
    debug_Menu_off();
    debug_MenuOpen();
    menuTick(0, 0);
    for (int i = 0; i < 13; i++) {
        menuTick(0x4000, 0);
    }
    s_adpcmPlays = s_adpcmRefused = 0;
    rowTick(0, 0x20);
    rowTick(0, 0);
    rowTick(0x4000, 0);
    rowTick(0, 0x20);
    CHECK(s_adpcmPlays == 1 && s_adpcmKind == 1, "ADPCM TEST: entry 1 played %d times (kind %d)",
          s_adpcmPlays, s_adpcmKind);
    /* a play returns to the menu's list (the game's own); Circle again */
    rowTick(0, 0x20);
    rowTick(0, 0);
    int grey = rowTick(0x4000, 0);
    CHECK(grey >= least, "ADPCM TEST: entry 2 (not on the disc): %d grey points, %d for the note",
          grey, least);
    rowTick(0, 0x20);
    CHECK(s_adpcmPlays == 1 && s_adpcmRefused == 1,
          "ADPCM TEST: Circle on entry 2 played (%d) or was not refused (%d)", s_adpcmPlays,
          s_adpcmRefused);
    grey = rowTick(0x4000, 0);
    CHECK(grey == 0, "ADPCM TEST: entry 3: %d grey points", grey);
    rowTick(0, 0x20);
    CHECK(s_adpcmPlays == 2 && s_adpcmKind == 3,
          "ADPCM TEST: the list stayed after the refusal: entry 3 played (%d, kind %d)",
          s_adpcmPlays, s_adpcmKind);
    debug_Menu_off();

    /* Stage Select: row 2 */
    debug_MenuOpen();
    menuTick(0, 0);
    menuTick(0x4000, 0);
    menuTick(0x4000, 0);
    s_stageSwitches = s_stageRefused = s_stageCalls = 0;
    rowTick(0, 0x20);
    rowTick(0, 0);
    {
        /* the list's names from the host's records (debug.c csvWindowHost):
           "stage select" and rows 00 to 10, nothing else */
        int want = strPts("stage select");
        char line[16];
        for (int i = 0; i <= 10; i++) {
            snprintf(line, sizeof(line), "%02d:st%02d", i, i);
            want += strPts(line);
        }
        /* the names whole: the list's scroll past their length */
        for (int i = 0; i < 10; i++) {
            rowTick(0, 0);
        }
        pad[0].rep = pad[0].flags = pad[0].now = 0;
        debug_Menu();
        const Pts *p = endFrame();
        CHECK(p->n == want, "Stage Select: %d points, %d for rows 00 to 10 named", p->n, want);
    }
    for (int i = 0; i < 3; i++) {
        rowTick(0x4000, 0);
    }
    /* the row's number is read before the list moves: the note a tick on */
    grey = rowTick(0, 0);
    CHECK(grey >= least, "Stage Select: row 3 (no pack): %d grey points, %d for the note", grey,
          least);
    rowTick(0, 0x20);
    CHECK(s_stageSwitches == 0 && s_stageCalls == 0 && s_stageRefused == 1 &&
              debugBackGroundDisableFlag != 0,
          "Stage Select: row 3 entered (%d, %d calls), refused %d, menu up %d", s_stageSwitches,
          s_stageCalls, s_stageRefused, debugBackGroundDisableFlag);
    rowTick(0x4000, 0);
    rowTick(0, 0);
    rowTick(0, 0x20);
    CHECK(s_stageSwitches == 0 && s_stageCalls == 0 && s_stageRefused == 1 &&
              debugBackGroundDisableFlag == 0,
          "Stage Select: the NOCD_ row entered (%d, %d calls), refused %d, menu up %d",
          s_stageSwitches, s_stageCalls, s_stageRefused, debugBackGroundDisableFlag);
    debug_Menu_off();
    debugBackGroundDisableFlag = 0;
    debug_MenuOpen();
    menuTick(0, 0);
    menuTick(0x4000, 0);
    menuTick(0x4000, 0);
    rowTick(0, 0x20);
    rowTick(0, 0);
    for (int i = 0; i < 3; i++) {
        rowTick(0x1000, 0);
    }
    rowTick(0, 0);
    rowTick(0, 0x20);
    CHECK(s_stageSwitches == 1 && s_stageTo == 1, "Stage Select: row 1 entered %d times (%d)",
          s_stageSwitches, s_stageTo);
    debug_Menu_off();
    debugBackGroundDisableFlag = 0;

    /* Free Camera: row 1 */
    debug_MenuOpen();
    menuTick(0, 0);
    menuTick(0x4000, 0);
    s_pad2Claims = s_cameraModes = 0;
    rowTick(0, 0x20);
    rowTick(0, 0);
    rowTick(0, 0);
    CHECK(s_pad2Claims >= 2 && s_cameraModes >= 2,
          "Free Camera: %d claims on the second controller, %d camera mode sets", s_pad2Claims,
          s_cameraModes);
    rowTick(0, 0x100);
    const int claims = s_pad2Claims;
    rowTick(0, 0);
    CHECK(s_pad2Claims == claims && debugBackGroundDisableFlag != 0,
          "Free Camera: Select left it for the list (claims %d to %d, menu up %d)", claims,
          s_pad2Claims, debugBackGroundDisableFlag);
    /* the menu's cursor back on its first row for the checks after */
    debug_MenuOpen();
    debug_Menu_off();
    debugBackGroundDisableFlag = 0;

    /* SE TEST: row 14, no boy */
    CHECK(!debug_MenuIsUp(), "the menu reads as up while closed");
    debug_MenuOpen();
    CHECK(debug_MenuIsUp(), "the menu opened does not read as up");
    menuTick(0, 0);
    for (int i = 0; i < 14; i++) {
        menuTick(0x4000, 0);
    }
    boyGObj = 0;
    s_sePlays = 0;
    s_sePos = (const float *)1;
    rowTick(0, 0x20);
    rowTick(0, 0);
    rowTick(0, 0x20);
    CHECK(s_sePlays == 1 && s_sePos == NULL,
          "SE TEST with no boy: %d plays, position %p (expected one, none)", s_sePlays,
          (const void *)s_sePos);
    CHECK(debug_MenuIsUp(), "the menu with SE TEST open does not read as up");
    debug_Menu_off();
    CHECK(!debug_MenuIsUp(), "the menu closed reads as up");
    debugBackGroundDisableFlag = 0;
    s_dev = dev;
}

/* The Japanese build's 76 Debug Mode switches in its order, as its program's
   option table names them; the other discs' own lists are made from it by
   the rows they lack (below) */
static const char *const kModeJpn[76] = {
    " FrameStep          ", " NTSC/PAL           ", " IgnoreDemoCamera   ", " DebugFrameStep     ",
    " DebugFont          ", " DebugFont2         ", " DebugFont3         ", " Printf             ",
    " MemPartition       ", " WireString         ", " KIND ROUTINE OLD   ", " DebugBar           ",
    " DebugBarProfileType", " DebugBarStartItem  ", " DebugBarScale      ", " DebugMemoryBar     ",
    " ADPCM PLAY         ", " SE SLOT DISP       ", " WallCheck          ", " WallHitColDisp     ",
    " FieldCollision     ", " CollisionRayDisp   ", " CollisionOldProc   ", " Skelton            ",
    " ClothInfo          ", " HairTightLevel     ", " HairGravityLevel   ", " HairBendAngle      ",
    " HairCollision      ", " FaceWInterpRatio   ", " CharaTarget        ", " MotionActNode      ",
    " MotionInterporate  ", " MotionDebugWin     ", " MotionDebugTgt     ", " MotionSlopeInterp  ",
    " Fly Limit Info     ", " BrainBar           ", " BrainOnOff         ", " GBrainInfo         ",
    " WayTool            ", " SnapShotNum        ", " SnapSize           ", " SnapForm           ",
    " Jimaku Test        ", " Camera             ", " RippleRoughness    ", " Bounding           ",
    " Specular           ", " LightVolume        ", " ShadowOff          ", " Scissoring         ",
    " FullScreenEffect   ", " DispClusterModel   ", " DispNormalModel    ", " DispLwsModel       ",
    " DispParticle       ", " DispMesh           ", " DISPLAY BRIGHTNESS ", " STICK INPUT        ",
    " STICK SIMULATE     ", " DEBUG SUB THREAD   ", " NEW QUEEN BATTLE   ", " CHAIN CYCLE SPEED  ",
    " CHAIN SLOW  SPEED  ", " DISP ENEMY STATE   ", " ENEMY BATTLE TYPE  ", " ENEMY FLY WITH GIRL",
    " DISP ESCORT BALL   ", " GIRL DETOUR        ", " LWSKYOMI LOOKONLY  ", " ONE HIT ONLY       ",
    " IGNORE DODGE       ", " GAME CLEAR COUNT   ", " GIRL PAD CONTROL   ", " NO BREAST HANG     "};

#define MODE_ZOOM " DebugZoom          "
#define MODE_SEPARATOR "------ other discs ------"

/* a disc's own Debug Mode list, as its program's table has it: the
   Japanese list without the rows named in gone, the European disc's
   SnapShotView for SnapShotNum, the June 2001 demo's DebugZoom after
   Jimaku Test; returns the count */
static int modeOwnList(const char *slug, const char **out)
{
    static const char *const ntscGone[] = {" HairTightLevel     ", " HairGravityLevel   ",
                                           " HairBendAngle      ", " HairCollision      ",
                                           " GAME CLEAR COUNT   ", " GIRL PAD CONTROL   ",
                                           " NO BREAST HANG     ", NULL};
    static const char *const aug6Gone[] = {" ONE HIT ONLY       ", " IGNORE DODGE       ", NULL};
    static const char *const jun26Gone[] = {" IgnoreDemoCamera   ",
                                            " DebugFont3         ",
                                            " CollisionOldProc   ",
                                            " Fly Limit Info     ",
                                            " GIRL DETOUR        ",
                                            " LWSKYOMI LOOKONLY  ",
                                            NULL};
    const int is2001 =
        strcmp(slug, "ntsc") == 0 || strcmp(slug, "aug6") == 0 || strcmp(slug, "jun26") == 0;
    const int isLate = strcmp(slug, "aug6") == 0 || strcmp(slug, "jun26") == 0;
    const int isJun = strcmp(slug, "jun26") == 0;
    int n = 0;

    for (int i = 0; i < 76; i++) {
        const char *name = kModeJpn[i];
        int gone = 0;

        for (int k = 0; is2001 && ntscGone[k] != NULL; k++) {
            gone |= strcmp(name, ntscGone[k]) == 0;
        }
        for (int k = 0; isLate && aug6Gone[k] != NULL; k++) {
            gone |= strcmp(name, aug6Gone[k]) == 0;
        }
        for (int k = 0; isJun && jun26Gone[k] != NULL; k++) {
            gone |= strcmp(name, jun26Gone[k]) == 0;
        }
        if (gone) {
            continue;
        }
        if (strcmp(slug, "pal") == 0 && strcmp(name, " SnapShotNum        ") == 0) {
            name = " SnapShotView       ";
        }
        out[n++] = name;
        if (isJun && strcmp(name, " Jimaku Test        ") == 0) {
            out[n++] = MODE_ZOOM;
        }
    }
    return n;
}

/* the option file as a disc's own build writes it: "#name" and the value,
   value(i) for row i */
static void writeModeFile(const char *const *names, int n, int (*value)(int))
{
    char path[1100];
    FILE *f;

    CHECK(ico_host0_path("host0:thisIsYourDebugOption", path, sizeof(path), 0) == 0, "path");
    f = fopen(path, "wb");
    CHECK(f != NULL, "%s not written", path);
    if (f != NULL) {
        for (int i = 0; i < n; i++) {
            fprintf(f, "#%s\n%d\n", names[i], value(i));
        }
        fclose(f);
    }
}

static const char *const *s_valueNames;

/* DebugFrameStep 7, SnapSize 5 (past the 2001 builds' 3), FrameStep 1,
   every other switch its range's low end or 0 */
static int modeFileValue(int i)
{
    const char *name = s_valueNames[i];

    if (strcmp(name, " DebugFrameStep     ") == 0) {
        return 7;
    }
    if (strcmp(name, " SnapSize           ") == 0) {
        return 5;
    }
    if (strcmp(name, " FrameStep          ") == 0) {
        return 1;
    }
    if (strcmp(name, MODE_ZOOM) == 0) {
        return 150;
    }
    if (strcmp(name, " SnapShotView       ") == 0) {
        return 20;
    }
    if (strcmp(name, " DebugBarScale      ") == 0) {
        return -9;
    }
    if (strcmp(name, " CHAIN CYCLE SPEED  ") == 0 || strcmp(name, " CHAIN SLOW  SPEED  ") == 0) {
        return 1;
    }
    return 0;
}

extern int debug_frame, debug_disp_escort_ball, debug_no_breast_hang, debug_lwskyomi_lookonly;

/* The Debug Mode page on every disc (debug.c, debug_ModeRow):
   - its rows: the disc's own switches in its program's order (76 on the
     European family, the USA disc's 69, the August 2001 preview's 67, the
     June 2001 demo's 62 with DebugZoom), then on the six discs without
     DebugZoom a separator line and DebugZoom; SnapSize's range (0 to 6
     Japanese, 0 to 4 European, 0 to 3 on the 2001 builds), Scissoring's
     (0 to 2 on the June demo, else 0 to 3), SnapShotView's 20 to 500;
   - the page: Up from the first switch goes to the last row, Up again skips
     the separator, Down skips it back; Right changes the switch the cursor
     is on;
   - the option file: TRIANGLE writes this disc's own switches only, in its
     order, and debug_option 1 reads them back (DebugZoom only where it is
     the disc's own); a file in the Japanese order (as v0.12.6 wrote on the
     USA disc and the 2001 builds) sets no switch; a file in this disc's
     order with SnapSize 5 sets it to the end of this disc's range (3 on the
     2001 builds, 4 European). */
static void checkModeRows(void)
{
    static const char *const slugs[7] = {"pal", "jpn", "kor", "cn", "ntsc", "aug6", "jun26"};
    char path[1100];
    const int dev = s_dev;

    CHECK(ico_host0_path("host0:thisIsYourDebugOption", path, sizeof(path), 0) == 0, "path");
    for (int d = 0; d < 7; d++) {
        const char *slug = slugs[d];
        const char *own[80];
        const int n = modeOwnList(slug, own);
        const int isJun = strcmp(slug, "jun26") == 0;
        const int is2001 = isJun || strcmp(slug, "ntsc") == 0 || strcmp(slug, "aug6") == 0;
        const int rows = isJun ? n : n + 2;
        int got = -1, min, max, retailFrame;
        const char *name;

        ico_region_select(slug);
        s_dev = 1;
        s_option = 0;
        debug_VariableInit();
        retailFrame = debug_frame;

        /* the rows */
        CHECK(n == (isJun                       ? 62
                    : strcmp(slug, "aug6") == 0 ? 67
                    : strcmp(slug, "ntsc") == 0 ? 69
                                                : 76),
              "debug mode %s: %d own switches", slug, n);
        for (int i = 0; i < rows; i++) {
            const int k = debug_ModeRowInfo(i, &name, &min, &max, &got);
            const char *want = i < n ? own[i] : i == n ? MODE_SEPARATOR : MODE_ZOOM;

            CHECK(k == (i == n && !isJun ? 0 : 1) && name != NULL && strcmp(name, want) == 0,
                  "debug mode %s: row %d \"%s\" (%d), \"%s\"", slug, i, name ? name : "(null)", k,
                  want);
            if (strcmp(want, " SnapSize           ") == 0) {
                const int top = is2001 ? 3 : strcmp(slug, "pal") == 0 ? 4 : 6;
                CHECK(min == 0 && max == top, "debug mode %s: SnapSize %d to %d, 0 to %d", slug,
                      min, max, top);
            }
            if (strcmp(want, " Scissoring         ") == 0) {
                CHECK(min == 0 && max == (isJun ? 2 : 3), "debug mode %s: Scissoring %d to %d",
                      slug, min, max);
            }
            if (strcmp(want, " SnapShotView       ") == 0) {
                CHECK(min == 20 && max == 500, "debug mode %s: SnapShotView %d to %d", slug, min,
                      max);
            }
            if (strcmp(want, MODE_ZOOM) == 0) {
                CHECK(min == 50 && max == 300, "debug mode %s: DebugZoom %d to %d", slug, min, max);
            }
        }
        CHECK(got == n, "debug mode %s: %d own switches reported, %d", slug, got, n);
        CHECK(debug_ModeRowInfo(rows, &name, &min, &max, NULL) == -1 &&
                  debug_ModeRowInfo(-1, &name, &min, &max, NULL) == -1,
              "debug mode %s: no row past the list", slug);

        /* the page: Circle on Debug Mode, Up to the last row and Right */
        debug_Menu_off();
        debug_MenuOpen();
        menuTick(0, 0x20);
        menuTick(0x1000, 0);
        menuTick(0x2000, 0);
        if (isJun) {
            CHECK(debug_disp_escort_ball == 1, "debug mode jun26: Up, Right: DISP ESCORT BALL %d",
                  debug_disp_escort_ball);
        } else {
            CHECK(debug_zoom_per == 101, "debug mode %s: Up, Right: DebugZoom %d", slug,
                  debug_zoom_per);
            /* Up skips the separator to the last own switch */
            menuTick(0x1000, 0);
            menuTick(0x2000, 0);
            if (strcmp(slug, "ntsc") == 0) {
                CHECK(debug_ignore_dodge == 1, "debug mode ntsc: IGNORE DODGE %d",
                      debug_ignore_dodge);
            } else if (strcmp(slug, "aug6") == 0) {
                CHECK(debug_lwskyomi_lookonly == 0, "debug mode aug6: LWSKYOMI LOOKONLY %d",
                      debug_lwskyomi_lookonly);
            } else {
                CHECK(debug_no_breast_hang == 1, "debug mode %s: NO BREAST HANG %d", slug,
                      debug_no_breast_hang);
            }
            /* Down skips it back to DebugZoom */
            menuTick(0x4000, 0);
            menuTick(0x2000, 0);
            CHECK(debug_zoom_per == 102, "debug mode %s: Down, Right: DebugZoom %d", slug,
                  debug_zoom_per);
        }

        /* the file: TRIANGLE writes this disc's own switches */
        debug_frame = 7;
        debug_zoom_per = 222;
        menuTick(0, 0x10);
        menuTick(0, 0x40);
        debug_Menu_off();
        debugBackGroundDisableFlag = 0;
        {
            FILE *f = fopen(path, "rb");
            char line[128];
            int names = 0, frame = -1;

            CHECK(f != NULL, "debug mode %s: %s not written", slug, path);
            while (f != NULL && fgets(line, sizeof(line), f) != NULL) {
                if (line[0] != '#') {
                    continue;
                }
                line[strcspn(line, "\n")] = 0;
                CHECK(names < n && strcmp(&line[1], own[names]) == 0,
                      "debug mode %s: file switch %d \"%s\", \"%s\"", slug, names, &line[1],
                      names < n ? own[names] : "(past the list)");
                if (strcmp(&line[1], " DebugFrameStep     ") == 0 &&
                    fgets(line, sizeof(line), f) != NULL) {
                    frame = atoi(line);
                }
                names++;
            }
            if (f != NULL) {
                fclose(f);
            }
            CHECK(names == n && frame == 7,
                  "debug mode %s: the file holds %d switches (%d), "
                  "DebugFrameStep %d",
                  slug, names, n, frame);
        }
        /* debug_option 1 reads it back */
        debug_frame = 0;
        s_option = 1;
        debug_VariableInit();
        CHECK(debug_frame == 7 && debug_zoom_per == (isJun ? 222 : 100),
              "debug mode %s: read back DebugFrameStep %d, DebugZoom %d", slug, debug_frame,
              debug_zoom_per);

        /* the Japanese order on a disc without it: no switch set */
        if (n != 76) {
            s_valueNames = kModeJpn;
            writeModeFile(kModeJpn, n, modeFileValue);
            debug_VariableInit();
            CHECK(debug_frame == retailFrame,
                  "debug mode %s: a file in the Japanese order set DebugFrameStep %d (%d)", slug,
                  debug_frame, retailFrame);
        }
        /* this disc's order, SnapSize 5: set to the range's end */
        s_valueNames = own;
        writeModeFile(own, n, modeFileValue);
        debug_VariableInit();
        CHECK(debug_frame == 7, "debug mode %s: own-order file DebugFrameStep %d", slug,
              debug_frame);
        CHECK(debug_snapshot_size == (is2001                     ? 3
                                      : strcmp(slug, "pal") == 0 ? 4
                                                                 : 5),
              "debug mode %s: SnapSize 5 read as %d", slug, debug_snapshot_size);
        s_option = 0;
        remove(path);
    }
    ico_region_select("pal");
    systemStatus[0] = 1;
    systemStatus[1] = 2;
    s_dev = 0;
    s_option = 0;
    debug_VariableInit();
    s_dev = dev;
}

/* the game variants' way in: the bind and the menu opened through it */
static void checkMenuOpen(void)
{
    const Pts *p;
    const int least = strPts("DEBUG MENU") + strPts("FIXED BUG ID LIST");
    const int dev = s_dev;

    CHECK(s_bind.binds > 0 && s_bind.oneHit == &debug_one_hit_only &&
              s_bind.dodge == &debug_ignore_dodge && s_bind.battle == &debug_enemy_battle_type &&
              s_bind.demoCam == &debug_ignore_demo_camera && s_bind.hand == &debug_hand_camera &&
              s_bind.menuOpen == debug_MenuOpen,
          "debug_VariableInit binds the five switches and debug_MenuOpen (%d binds)", s_bind.binds);
    CHECK(s_bind.chainBinds > 0 && s_bind.chainCycle == &debug_chain_cycle_speed &&
              s_bind.chainSlow == &debug_chain_slow_speed,
          "debug_VariableInit binds the two chain switches (%d binds)", s_bind.chainBinds);
    /* developer mode on, as the Debug menu row needs (and as debug_Menu
       runs only then, main.c): debug_PrintfDummy draws nothing without it,
       and checkOptionFile leaves it off */
    s_dev = 1;
    /* closed: a tick with no pad draws nothing */
    debug_Menu_off();
    debugBackGroundDisableFlag = 0;
    pad[0].flags = 0;
    pad[0].now = 0;
    pad[0].rep = 0;
    debug_Menu();
    p = endFrame();
    CHECK(p->n == 0, "menu closed: %d points", p->n);
    /* opened through the bound opener, no SELECT: up on each of three ticks */
    if (s_bind.menuOpen != NULL) {
        s_bind.menuOpen();
    }
    CHECK(debugBackGroundDisableFlag == 1, "debug_MenuOpen sets the background flag as SELECT");
    for (int tick = 1; tick <= 3; tick++) {
        debug_Menu();
        p = endFrame();
        CHECK(p->n >= least, "opened by debug_MenuOpen, tick %d: %d points, at least %d", tick,
              p->n, least);
    }
    /* a second open while it is up changes nothing; Triangle closes it */
    debug_MenuOpen();
    pad[0].flags = 0x40;
    debug_Menu();
    endFrame();
    pad[0].flags = 0;
    debug_Menu();
    p = endFrame();
    CHECK(p->n == 0 && debugBackGroundDisableFlag == 0, "Triangle closes it: %d points", p->n);
    s_dev = dev;
}

static void checkFontWindow(void)
{
    debug_PrintFontWindow(0xFFFFFF00, "hello\n");
    debug_window_flag = 0;
    debug_FlushFont();
    const Pts *p = endFrame();
    CHECK(p->n == 0, "font window off: %d points", p->n);
    debug_window_flag = 1;
    debug_FlushFont();
    p = endFrame();
    CHECK(p->n == strPts("hello"), "font window: %d points, %d for \"hello\"", p->n,
          strPts("hello"));
    debug_window_flag = 0;
}

static void checkOptionFile(const char *root)
{
    char path[1100];
    FILE *f;

    /* TRIANGLE on the option page saves the table (the menu is still on
       the page from checkMenu) */
    debug_hair_tight_level = 55;
    pad[0].flags = 0x10;
    debug_Menu();
    endFrame();
    pad[0].flags = 0;
    CHECK(ico_host0_path("host0:thisIsYourDebugOption", path, sizeof(path), 0) == 0, "path");
    f = fopen(path, "rb");
    CHECK(f != NULL, "%s not written", path);
    if (f) {
        char line[64] = "";
        CHECK(fgets(line, sizeof(line), f) != NULL && strcmp(line, "# FrameStep          \n") == 0,
              "first line '%s'", line);
        fclose(f);
    }
    (void)root;

    /* developer mode on, debug_option 1: the file's values */
    s_dev = 1;
    s_option = 1;
    debug_zoom_per = 0;
    debug_VariableInit();
    CHECK(debug_hair_tight_level == 55, "debug_option 1: hair tight %d, 55 from the file",
          debug_hair_tight_level);
    CHECK(debug_zoom_per == 100, "zoom %d", debug_zoom_per);
    /* debug_option 0: the retail values */
    s_option = 0;
    debug_VariableInit();
    CHECK(debug_hair_tight_level == 20, "debug_option 0: hair tight %d, retail 20",
          debug_hair_tight_level);
    /* developer mode off: the retail values whatever debug_option says */
    s_dev = 0;
    s_option = 1;
    debug_VariableInit();
    CHECK(debug_hair_tight_level == 20, "developer mode off: hair tight %d, retail 20",
          debug_hair_tight_level);
    s_option = 0;
    /* developer mode off: host0: is not reached (retail's cdrom0: path) */
    remove(path);
}

/* The developer text under the mirror mode.  The present
 * flips the picture, so the target the overlay is drawn into (SCENE, or
 * DISPLAY after the reduction) must hold it flipped about its centre (pixel
 * p at w - 1 - p): glyphs, outlines and backdrops together, for an
 * asymmetric string ("F7"), the font window and the developer menu, as for
 * the other UI.  Each overlay is drawn twice per pass: what a frame leaves
 * in the state reaches the next frame's lists, so both passes start from the
 * state the overlay itself leaves. */
static void sceneFrame(RdTargetId id)
{
    static const uint8_t black[4] = {0, 0, 0, 0x80};
    dl_SetDLPriority(0);
    rd_set_target(rd_target(id), id == RD_TARGET_DISPLAY ? (RdTarget){0} : rd_target(id), 512,
                  id == RD_TARGET_DISPLAY ? 256 : 512, 1);
    rd_clear_target(rd_target(id), black, 1, 0);
}

static void drawOverlay(int kind)
{
    sceneFrame(kind == 3 ? RD_TARGET_DISPLAY : RD_TARGET_SCENE);
    switch (kind) {
    case 0:
    case 3:
        debug_font_flag |= 2;                                       /* the backdrop sprite too */
        debug_Printf(100, kind == 3 ? 130 : 50, 0xFF800000u, "F7"); /* DISPLAY is 256 high */
        break;
    case 1:
        debug_PrintFontWindow(0xFFFFFF00, "hello\nworld 7\n");
        debug_window_flag = 1;
        debug_FlushFont();
        debug_window_flag = 0;
        break;
    default:
        /* SELECT opens the menu, then 65 ticks: a whole turn of the blink
           line (debug_MenuBlink counts 0 to 64), so each draw ends with the
           line as it began, whatever the checks before left it at */
        dl_Swap();
        for (int step = 0; step < 66; step++) {
            sceneFrame(RD_TARGET_SCENE);
            pad[0].flags = step == 0 ? 0x100 : 0;
            debug_Menu();
            dl_Swap();
        }
        pad[0].flags = 0;
        return;
    }
    dl_Swap();
}

static void checkMirroredText(const char *scale)
{
    static uint8_t a[1024 * 1024 * 4], b[1024 * 1024 * 4];
    static const char *const kName[4] = {"text F7", "font window", "menu", "text F7 on DISPLAY"};
    const int saveFlag = debug_font_flag;
    for (int kind = 0; kind < 4; kind++) {
        const RdTargetId id = kind == 3 ? RD_TARGET_DISPLAY : RD_TARGET_SCENE;
        uint32_t w = 0, h = 0;
        for (int mirror = 0; mirror < 2; mirror++) {
            rd_set_mirror(mirror);
            s_dev = 1;
            systemStatus[1] = 2;
            for (int rep = 0; rep < 2; rep++) {
                if (kind == 2) {
                    debug_Menu_off();
                }
                if (kind == 1) {
                    debug_ClearFontWindow();
                }
                drawOverlay(kind);
            }
            if (!rd__read_target(rd_target(id), mirror ? b : a, sizeof(a), &w, &h) || w < 512) {
                CHECK(0, "readback (%s, mirror %d)", kName[kind], mirror);
                rd_set_mirror(0);
                debug_font_flag = saveFlag;
                return;
            }
        }
        rd_set_mirror(0);
        int lit = 0, bad = 0;
        for (uint32_t y = 0; y < h; y++) {
            for (uint32_t x = 0; x < w; x++) {
                const uint8_t *p = &a[((size_t)y * w + x) * 4];
                const uint8_t *q = &b[((size_t)y * w + (w - 1 - x)) * 4];
                lit += p[0] != 0;
                if (memcmp(p, q, 4) != 0 && bad++ < 3) {
                    printf("  %s: differs at %u,%u: %u,%u,%u,%u vs %u,%u,%u,%u\n", kName[kind], x,
                           y, p[0], p[1], p[2], p[3], q[0], q[1], q[2], q[3]);
                }
            }
        }
        printf("  mirrored developer overlay (%s), %s: %d lit pixels, %d differ from the flip\n",
               scale, kName[kind], lit, bad);
        CHECK(lit > 20, "%s drew %d lit pixels", kName[kind], lit);
        CHECK(bad == 0, "%s: %d pixels differ from the flipped unmirrored overlay", kName[kind],
              bad);
    }
    debug_font_flag = saveFlag;
}

static void checkPixels(const char *root)
{
    uint32_t w = 0, h = 0;
    uint8_t *px = malloc(512 * 512 * 4);
    static const uint8_t black[4] = {0, 0, 0, 0x80};
    char path[1100];

    if (!px) {
        failures++;
        return;
    }
    dl_SetDLPriority(0);
    rd_set_target(rd_target(RD_TARGET_SCENE), rd_target(RD_TARGET_SCENE), 512, 512, 1);
    rd_clear_target(rd_target(RD_TARGET_SCENE), black, 1, 0);
    debug_Printf(100, 50, 0xFF800000u, "-");
    dl_Swap();
    if (!rd__read_target(rd_target(RD_TARGET_SCENE), px, 512 * 512 * 4, &w, &h) || w != 512) {
        CHECK(0, "SCENE readback");
        free(px);
        return;
    }
    /* the dash's glyph row: y = py + 8, x = px + 1 .. px + 7 (screen
       coordinates are GS - 2048 + W / 2) */
    {
        int gx = 100 * 512 / 640 + 1 + 3, gy = 50 * 512 / 224 - 1 + 8;
        const uint8_t *in = &px[(gy * 512 + gx) * 4];
        const uint8_t *out = &px[(gy * 512 + gx + 40) * 4];
        CHECK(in[0] > out[0] && in[1] > out[1], "glyph pixel %u,%u,%u vs %u,%u,%u", in[0], in[1],
              in[2], out[0], out[1], out[2]);
    }
    free(px);
    checkMirroredText("Original");

    /* the snapshot: SnapSize None writes nothing, 1x1 a PNG */
    debug_snapshot_size = 0;
    CHECK(debug_SnapShot(0) == -1, "SnapSize None");
    debug_snapshot_size = 1;
    s_dev = 1;
    CHECK(debug_SnapShot(0) == 1, "snapshot");
    snprintf(path, sizeof(path), "%s/screenshots/snap0000000.png", root);
    {
        FILE *f = fopen(path, "rb");
        unsigned char sig[8] = {0};
        CHECK(f != NULL, "%s not written", path);
        if (f) {
            CHECK(fread(sig, 1, 8, f) == 8 && memcmp(sig, "\x89PNG\r\n\x1a\n", 8) == 0,
                  "not a PNG");
            fclose(f);
            remove(path);
        }
    }
    debug_snapshot_size = 0;
}

/* debug.h's DbgMenuItem: the menu's table, each row's tool swapped for a
   probe below */
typedef struct {
    char *label;
    int (*fn)(int);
    int stay;
} TestMenuItem;

extern TestMenuItem debugMenu[27];

int ico_debug_area_ready(void);
void ico_debug_camera_editor_tick(void);
void ico_debug_camera_editor_left(void);

/* a tool's stand-in: counted, its opens counted, never the tool itself (the
   tools of the other files are stubs that fail when run) */
static int s_probeCalls, s_probeFirsts;

static int toolProbe(int a)
{
    s_probeCalls++;
    s_probeFirsts += a != 0;
    return 0;
}

/* a stage switch in flight (the switch's lock, the stage change, no boy) or
   the area up again */
static void areaLoading(int on)
{
    graphics_ready = on;
    systemStatus[6] = on;
    if (on) {
        boyGObj = 0;
    }
}

/* the menu open on row r of the European disc's list */
static void openOnRow(int r)
{
    debug_Menu_off();
    debugBackGroundDisableFlag = 0;
    debug_MenuOpen();
    menuTick(0, 0);
    for (int i = 0; i < r; i++) {
        menuTick(0x4000, 0);
    }
}

/* The Debug menu while an area loads (port/game/debug_menu_gate.c, called
   from debug_Menu): the phone's crashes were Target Object and Motion Viewer
   reading the objects a stage switch had freed (GetRootPosition reading
   address 0 under debug_TargetGObj; SetMotionPlaySpeedRatio at 0x288 under
   Motion Viewer).  For every row: chosen while the area loads and operated
   with Circle, Down, Up, Triangle, Cross, Square and Select, the tool does
   not run (none can read a missing object) and the grey line says why; once
   the area is up it opens (its first tick, with the open's argument).  A
   tool open when the switch begins does not run during it and goes back to
   the list once the area is up, then opens afresh when chosen.  Debug Mode
   and LoadINFO run all the same.  The game's words: graphics_ready on the
   European family and the USA disc, lock_execIcoMisc on the 2001 builds,
   the stage change, the freeing, a film.  SE TEST and Free Camera across a
   switch with their own code.  The Camera Editor's leave puts back the
   camera mode and the DebugFont switch from before its open. */
static void checkAreaLoading(void)
{
    static const int ops[][2] = {{0, 0x20}, {0x4000, 0}, {0x1000, 0}, {0, 0x10},
                                 {0, 0x40}, {0, 0x80},   {0, 0x100},  {0, 0x20}};
    const int dev = s_dev;
    char note[64];

    s_dev = 1;
    ico_region_select("pal");
    systemStatus[6] = 0;
    for (int r = 0; r < 27; r++) {
        const char *label = debug_MenuRowLabel(r);
        const int runs = strcmp(label, "Debug Mode") == 0 || strcmp(label, "LoadINFO") == 0;
        int (*const fn)(int) = debugMenu[r].fn;
        int grey, least;

        snprintf(note, sizeof(note), "AREA LOADING: %s WAITS", label);
        least = strGlyphPts(note);
        debugMenu[r].fn = toolProbe;

        /* chosen while the area loads */
        openOnRow(r);
        areaLoading(1);
        s_probeCalls = s_probeFirsts = 0;
        rowTick(0, 0x20);
        grey = rowTick(0, 0);
        for (size_t k = 0; k < sizeof(ops) / sizeof(ops[0]); k++) {
            const int g = rowTick(ops[k][0], ops[k][1]);
            grey = g < grey ? g : grey;
        }
        if (runs) {
            CHECK(s_probeCalls > 0, "%s: did not run while the area loads", label);
        } else {
            CHECK(s_probeCalls == 0, "%s: ran %d times while the area loads", label, s_probeCalls);
            CHECK(grey >= least, "%s: %d grey points while it waits, %d for the line", label, grey,
                  least);
        }
        areaLoading(0);
        s_probeCalls = s_probeFirsts = 0;
        rowTick(0, 0);
        if (!runs) {
            CHECK(s_probeCalls == 1 && s_probeFirsts == 1,
                  "%s: once the area is up %d ticks ran, %d of them an open", label, s_probeCalls,
                  s_probeFirsts);

            /* open when the switch begins */
            openOnRow(r);
            s_probeCalls = s_probeFirsts = 0;
            rowTick(0, 0x20);
            rowTick(0, 0);
            rowTick(0, 0);
            CHECK(s_probeCalls == 2 && s_probeFirsts == 1, "%s: opened, %d ticks ran (%d opens)",
                  label, s_probeCalls, s_probeFirsts);
            areaLoading(1);
            for (size_t k = 0; k < sizeof(ops) / sizeof(ops[0]); k++) {
                rowTick(ops[k][0], ops[k][1]);
            }
            CHECK(s_probeCalls == 2, "%s: ran %d times across the switch", label, s_probeCalls - 2);
            areaLoading(0);
            rowTick(0, 0);
            rowTick(0, 0);
            CHECK(s_probeCalls == 2 && debugBackGroundDisableFlag != 0,
                  "%s: after the switch %d more ticks ran (back to the list expected), menu up "
                  "%d",
                  label, s_probeCalls - 2, debugBackGroundDisableFlag);
            rowTick(0, 0x20);
            rowTick(0, 0);
            CHECK(s_probeCalls == 3 && s_probeFirsts == 2,
                  "%s: chosen again: %d ticks, %d opens (3, 2 expected)", label, s_probeCalls,
                  s_probeFirsts);
        }
        debugMenu[r].fn = fn;
        debug_Menu_off();
        debugBackGroundDisableFlag = 0;
    }

    /* the words, one at a time, on the European disc and the 2001 builds */
    areaLoading(0);
    CHECK(ico_debug_area_ready(), "the area reads as loading with every word clear");
    graphics_ready = 1;
    CHECK(!ico_debug_area_ready(), "pal: graphics_ready set reads as ready");
    graphics_ready = 0;
    stageManagerFreeResourceFlag = 1;
    CHECK(!ico_debug_area_ready(), "the freeing reads as ready");
    stageManagerFreeResourceFlag = 0;
    mpegPlay = 3;
    CHECK(!ico_debug_area_ready(), "a film reads as ready");
    mpegPlay = 0;
    systemStatus[6] = 1;
    CHECK(!ico_debug_area_ready(), "the stage change reads as ready");
    systemStatus[6] = 0;
    ico_region_select("jun26");
    lock_execIcoMisc = 1;
    CHECK(!ico_debug_area_ready(), "jun26: lock_execIcoMisc set reads as ready");
    lock_execIcoMisc = 0;
    graphics_ready = 1;
    CHECK(ico_debug_area_ready(), "jun26: graphics_ready (not its lock) reads as loading");
    graphics_ready = 0;
    ico_region_select("pal");

    /* SE TEST (row 14) across a switch, no boy (the title's movie to stage
       1): Circle plays without a position before, nothing during */
    openOnRow(14);
    s_sePlays = 0;
    rowTick(0, 0x20);
    rowTick(0, 0);
    rowTick(0, 0x20);
    CHECK(s_sePlays == 1 && s_sePos == NULL, "SE TEST before the switch: %d plays", s_sePlays);
    areaLoading(1);
    for (int k = 0; k < 4; k++) {
        rowTick(0, 0x20);
        rowTick(0, 0);
    }
    CHECK(s_sePlays == 1, "SE TEST: %d plays during the switch", s_sePlays - 1);
    areaLoading(0);
    rowTick(0, 0);
    rowTick(0, 0x20); /* the list's Circle: SE TEST opens again */
    rowTick(0, 0);
    rowTick(0, 0x20);
    CHECK(s_sePlays == 2, "SE TEST after the switch: %d plays (2 expected)", s_sePlays);
    debug_Menu_off();
    debugBackGroundDisableFlag = 0;

    /* Free Camera (row 1) across a switch: no claim on the second
       controller while the area loads */
    openOnRow(1);
    s_pad2Claims = 0;
    rowTick(0, 0x20);
    rowTick(0, 0);
    CHECK(s_pad2Claims == 1, "Free Camera: %d claims before the switch (its one tick)",
          s_pad2Claims);
    areaLoading(1);
    rowTick(0, 0);
    rowTick(0, 0x100);
    CHECK(s_pad2Claims == 1, "Free Camera: %d claims during the switch", s_pad2Claims - 1);
    areaLoading(0);
    debug_Menu_off();
    debugBackGroundDisableFlag = 0;

    /* the Camera Editor's leave: the camera mode and DebugFont from before */
    s_mainTicks = 100;
    s_cameraMode = 3;
    debug_font_flag = 0;
    ico_debug_camera_editor_tick();
    CameraSetMode(1);
    debug_font_flag = 1;
    s_mainTicks = 101;
    ico_debug_camera_editor_tick();
    ico_debug_camera_editor_left();
    CHECK(s_cameraMode == 3 && debug_font_flag == 0,
          "Camera Editor left: camera mode %d, DebugFont %d (3, 0 expected)", s_cameraMode,
          debug_font_flag);
    /* a later open from the semi-automatic camera, DebugFont on */
    s_mainTicks = 200;
    s_cameraMode = 2;
    debug_font_flag = 1;
    ico_debug_camera_editor_tick();
    CameraSetMode(1);
    ico_debug_camera_editor_left();
    CHECK(s_cameraMode == 2 && debug_font_flag == 1,
          "Camera Editor left again: camera mode %d, DebugFont %d (2, 1 expected)", s_cameraMode,
          debug_font_flag);
    /* a leave with no open puts nothing back */
    CameraSetMode(1);
    ico_debug_camera_editor_left();
    CHECK(s_cameraMode == 1, "a second leave set the camera mode to %d", s_cameraMode);
    s_cameraMode = 3;
    debug_font_flag = 0;
    s_dev = dev;
}

int main(int argc, char **argv)
{
    rd__set_not_implemented_fatal(true); /* a stub command replayed stops the test */
    char root[1024];

    snprintf(root, sizeof(root), "%s/rd_debug_host0", argc > 1 ? argv[1] : ".");
    ico_host0_set_root(root);

    if (!rd__init_record_only(512, 512)) {
        printf("FAIL rd__init_record_only\n");
        return 1;
    }
    dl_Init();
    systemStatus[0] = 1;
    systemStatus[1] = 2;
    debug_VariableInit();
    debug_Init();
    measureGlyphs();
    CHECK(s_glyph[' '] == 0 && s_outline[' '] == 0, "space has points");
    CHECK(s_glyph['A'] > 0 && s_outline['A'] > 0, "'A' has no points");
    checkFont();
    checkMenu();
    checkFontWindow();
    checkOptionFile(root);
    checkMenuOpen();
    checkMenuRows();
    checkDiscLists();
    checkAreaLoading();
    checkModeRows();
    CHECK(gif_HostUndecodedTotal() == 0, "%u undecoded register writes", gif_HostUndecodedTotal());
    rd_shutdown();
    if (failures) {
        printf("rd_debug_test: %d failures\n", failures);
        return 1;
    }

    RdSettings st;
    memset(&st, 0, sizeof(st));
    st.preset = RD_PRESET_ORIGINAL;
    if (!rd_init(512, 512, &st, NULL)) {
        printf("rd_debug_test: recording ok; SKIP the pixel checks: no usable Vulkan device\n");
        return 77;
    }
    gif_HostForgetTextures();
    gif_HostFrameReset();
    dl_Clear();
    checkPixels(root);
    CHECK(rhi_vk_validation_error_count() == 0, "%u validation errors",
          rhi_vk_validation_error_count());
    rd_shutdown();
    /* the mirrored overlay again at scene scale 2 (Enhanced) */
    memset(&st, 0, sizeof(st));
    st.preset = RD_PRESET_ENHANCED;
    st.outputWidth = 640;
    st.outputHeight = 480;
    st.aspect = 4.0f / 3.0f;
    st.sceneScale = 2.0f;
    if (rd_init(512, 512, &st, NULL)) {
        gif_HostForgetTextures();
        gif_HostFrameReset();
        dl_Clear();
        checkMirroredText("Enhanced 2x");
        rd_shutdown();
    } else {
        CHECK(0, "rd_init at scene scale 2");
    }
    if (failures) {
        printf("rd_debug_test: %d failures\n", failures);
        return 1;
    }
    printf("rd_debug_test: ok\n");
    return 0;
}
