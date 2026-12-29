/*
 * port/game/test/stage_tool_keep_test.c
 *
 * Keep stage settings between areas (port/game/stage_tool_keep.h) on the
 * CPU, on each of the seven discs in turn: the module and the Debug menu's
 * gate (debug_menu_gate.c) whole, the game's Fog Tool and fog table (ZFog.c)
 * and matrices whole, the lights and the textures counted.  An area load is
 * the one InitIcoMisc makes: the area's own record written (0x130 bytes of it
 * on the 2001 discs), the hook, then fog_MakeFogClut.
 *
 *   off          the option or developer mode off: a load leaves the area's
 *                own record, bit for bit, and nothing is derived again
 *   one field    each word a tool edits, alone: it goes on in the next two
 *                areas and every other word is the area's own; on the 2001
 *                discs the words past their record are never written
 *   derived      the lights are made again for a light's word and the
 *                filter word for the sample mode, and only then
 *   the game     what a room writes with the tool closed, or outside the
 *                tool's own stretch with it open, is not kept, and a value
 *                it writes over a kept one gives way in that room only
 *   put back     a value set back to the area's own is no longer kept, the
 *                floats' steps up and down too; the Light Tool's own rewrite
 *                of a direction it does not turn keeps nothing
 *   states       after a state's load the area is the state's, its values are
 *                not kept, the kept ones go on from the next area; the Light
 *                Tool's rewrite of a kept direction there changes nothing
 *   load file    Load Settings, a whole record in one tick: the values that
 *                differ from the area's own kept, a kept one that matches let go
 *   left alone   the title, the model viewer and a film take no kept value,
 *                one log line each, and the next area does; a test room does
 *   log          one line when a value becomes kept and one when it is let go,
 *                with both values, none for the steps between
 *   forgotten    by the option off and by developer mode off
 *   other tools  a pass with another tool open keeps nothing
 *   fog          the real Fog Tool moved with the pad: the next area's fog
 *                table is the one of the kept values over its own
 *   the tables   every word the tools' tables name (GsBase.c, Shadow.c,
 *                ZFog.c) and every vector Light Tool writes is a field here;
 *                the calls in model_viewer.c and state_host.c stand
 *
 * Exit 0, 1 on a failure.
 */
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd.h"
#include "typedef.h"
#include "main.h"
#include "Light.h"
#include "Matrix.h"
#include "Texture.h"
#include "ZFog.h"
#include "../../include/ico_frame.h"

#include "config.h"
#include "options.h"
#include "stage_tool_keep.h"
#include "../../core/region.h"
#include "../../test/ico_check.h"

int ico_debug_tool_gate(int row, int first);
const char *debug_MenuRowLabel(int row);
unsigned int ico_host_main_ticks(void);
void InitTableSin(void);
int CameraGetMode(void);
void CameraSetMode(int mode);
int ico_video_effect_fog(void);

/* --- the game, stubbed ---------------------------------------------------- */
StageSetting GlobalStageSetting;
PadState pad[16];
int systemStatus[12];
int stage_no, graphics_ready, lock_execIcoMisc, mpegPlay, stageManagerFreeResourceFlag;
int ScreenWidth = 512, ScreenHeight = 448;
IcoFrame gsFrame = {512, 448, 8, 512.0f, 4.0f / 3.0f};
int screenOffsetX, screenOffsetY;
int debug_font_flag;
int debug_fullscreen_effect = 1;

static const char *s_label = "Stage Setting";
static int s_lights, s_filters;

const char *debug_MenuRowLabel(int row)
{
    (void)row;
    return s_label;
}

unsigned int ico_host_main_ticks(void)
{
    return 1;
}

int CameraGetMode(void)
{
    return 3;
}

void CameraSetMode(int mode)
{
    (void)mode;
}

struct Light *light_AddLight(GObj *self, int b, int kind)
{
    CHECK(self == NULL && b == 0 && kind == 0);
    s_lights++;
    return NULL;
}

int tex_RemakeRegistersSampleMin(int arg)
{
    (void)arg;
    s_filters++;
    return 0;
}

int ico_video_effect_fog(void)
{
    return 1;
}

void FlushCache(int operation)
{
    (void)operation;
}

void debug_Printf(int a, int b, unsigned int c, const char *fmt, ...)
{
    (void)a, (void)b, (void)c, (void)fmt;
}

void debug_PrintfDummy(int x, int y, unsigned int col, const char *fmt, ...)
{
    (void)x, (void)y, (void)col, (void)fmt;
}

void debug_StdPrintfDummy(const char *fmt, ...)
{
    (void)fmt;
}

int tex_AllocVramAuto(int kind, int size)
{
    (void)kind, (void)size;
    return 0x3000;
}

void tex_ResetVramPri(int pri)
{
    (void)pri;
}

/* the renderer: the fog record's table kept */
static unsigned char s_lut[256 * 4];

void rd_post(RdPostKind kind, const RdPostParams *params)
{
    if (kind == RD_POST_FOG) {
        memcpy(s_lut, params->lut, sizeof(s_lut));
    }
}

void rd_screen_prims(RdPrim type, const RdScreenVtx *v, uint32_t count, RdSpace space, int uvFixed,
                     RdKey key)
{
    (void)type, (void)v, (void)count, (void)space, (void)uvFixed, (void)key;
}

RdTarget rd_target(RdTargetId id)
{
    RdTarget t;

    memset(&t, 0, sizeof(t));
    (void)id;
    return t;
}

RdTex rd_target_texture(RdTarget t, RdTexView view)
{
    RdTex x;

    memset(&x, 0, sizeof(x));
    (void)t, (void)view;
    return x;
}

void rd_set_target(RdTarget color, RdTarget depth, uint32_t gsW, uint32_t gsH, int useOffset)
{
    (void)color, (void)depth, (void)gsW, (void)gsH, (void)useOffset;
}

void rd_pabe(int on)
{
    (void)on;
}

void rd_blend_func(RdBlend eq, uint8_t fix)
{
    (void)eq, (void)fix;
}

void rd_texture(RdTex tex, RdTexFn fn, RdTcc tcc)
{
    (void)tex, (void)fn, (void)tcc;
}

void rd_texture_off(void) {}

void rd_z_write(int on)
{
    (void)on;
}

void rd_test_gs(uint64_t gsTestWord)
{
    (void)gsTestWord;
}

void rd_sampler_filter(RdFilter mag, RdFilter min)
{
    (void)mag, (void)min;
}

void rd_abe(int abe)
{
    (void)abe;
}

void rd_gouraud(int iip)
{
    (void)iip;
}

void rd_tex_a(RdTexA mode)
{
    (void)mode;
}

/* --- areas and tools ------------------------------------------------------ */
#define WORDS ((int)(sizeof(StageSetting) / 4))
#define FLOAT_WORD(w) ((w) < 0x80 / 4 || (w) == (int)(offsetof(StageSetting, grainScale) / 4))

/* the bytes an area load writes: the 2001 discs' record ends at 0x130 */
static int recordBytes(void)
{
    return ICO_NTSCAUG6JUN26 ? 0x130 : (int)sizeof(StageSetting);
}

/* stage's own record, every word different in every area */
static void ownRecord(int stage, StageSetting *out)
{
    int *i = (int *)out;
    float *f = (float *)out;

    for (int w = 0; w < recordBytes() / 4; w++) {
        if (FLOAT_WORD(w)) {
            f[w] = 0.1f + 0.01f * (float)((w * 7 + stage * 13) % 60);
        } else {
            i[w] = 20 + (w * 5 + stage * 11) % 90;
        }
    }
    out->fogOn = 1;
    out->fogNear = 10 + stage;
    out->fogFar = 200 + stage;
}

/* the area load, as InitIcoMisc runs it */
static void load(int stage)
{
    ownRecord(stage, &GlobalStageSetting);
    s_lights = s_filters = 0;
    stage_no = stage;
    ico_stage_tool_stage_loaded(stage);
    fog_MakeFogClut();
}

/* one of Main's passes with the open tool's tick: edit stands for the tool */
static void pass(void (*edit)(void))
{
    CHECK(ico_debug_tool_gate(4, 0) == 0);
    if (edit != NULL) {
        edit();
    }
    ico_stage_tool_after();
}

/* a pass with the menu closed */
static void closedPass(void)
{
    ico_stage_tool_after();
}

static void fresh(int keep, int dev)
{
    ico_opt_set_stage_tool_keep(0);
    ico_opt_set_developer_mode(0);
    ico_stage_tool_after(); /* forgets */
    CHECK(ico_stage_tool_kept() == 0);
    ico_opt_set_stage_tool_keep(keep);
    ico_opt_set_developer_mode(dev);
    memset(&GlobalStageSetting, 0, sizeof(GlobalStageSetting));
    s_label = "Stage Setting";
}

/* how many bytes of the record are not stage's own, outside [at, at + n) */
static int notOwn(int stage, int at, int n)
{
    StageSetting own = GlobalStageSetting;
    int bad = 0;

    ownRecord(stage, &own);
    for (int b = 0; b < (int)sizeof(own); b++) {
        bad += (b < at || b >= at + n) && ((char *)&own)[b] != ((char *)&GlobalStageSetting)[b];
    }
    return bad;
}

/* the field the edit below writes, and the step it adds */
static int s_at, s_size, s_step;

static void editField(void)
{
    char *p = (char *)&GlobalStageSetting + s_at;

    for (int b = 0; b < s_size; b += 4) {
        if (FLOAT_WORD((s_at + b) / 4)) {
            float f;

            memcpy(&f, p + b, 4);
            f += 0.5f * (float)s_step;
            memcpy(p + b, &f, 4);
        } else {
            int i;

            memcpy(&i, p + b, 4);
            i += s_step;
            memcpy(p + b, &i, 4);
        }
    }
}

static void editFog(void)
{
    GlobalStageSetting.fogFar = 77;
}

static void editTwo(void)
{
    GlobalStageSetting.fogColA = 99;
    GlobalStageSetting.viewScale = 222;
}

/* --- the cases, on the selected disc -------------------------------------- */
static void testOff(const char *slug)
{
    for (int k = 0; k < 3; k++) {
        fresh(k & 1, k >> 1);
        load(3);
        pass(editFog);
        CHECK(GlobalStageSetting.fogFar == 77);
        load(4);
        CHECK(notOwn(4, 0, 0) == 0 && s_lights == 0 && s_filters == 0,
              "%s: keep %d, developer mode %d: the area's own record", slug, k & 1, k >> 1);
        CHECK(ico_stage_tool_kept() == 0);
    }
}

static void testEachField(const char *slug)
{
    const char *name;
    int at, size, n = 0;

    for (int i = 0; ico_stage_tool_field(i, &name, &at, &size); i++) {
        const int here = at < recordBytes();
        const int light = at < 0x60;
        char edited[16];

        fresh(1, 1);
        load(5);
        s_at = at;
        s_size = size;
        s_step = 3;
        pass(editField);
        pass(NULL);
        memcpy(edited, (char *)&GlobalStageSetting + at, (size_t)size);
        CHECK(ico_stage_tool_kept() == here, "%s: %s: %d kept", slug, name, ico_stage_tool_kept());
        if (!here) {
            continue;
        }
        n++;
        for (int stage = 6; stage < 8; stage++) {
            load(stage);
            CHECK(memcmp(edited, (char *)&GlobalStageSetting + at, (size_t)size) == 0,
                  "%s: %s kept in area %d", slug, name, stage);
            CHECK(notOwn(stage, at, size) == 0, "%s: %s kept: the rest is area %d's own", slug,
                  name, stage);
            CHECK(s_lights == light && s_filters == (strcmp(name, "texSampleMode") == 0),
                  "%s: %s: lights made again %d, filter %d", slug, name, s_lights, s_filters);
        }
    }
    CHECK(n == (ICO_NTSCAUG6JUN26 ? 49 : 81), "%s: %d fields", slug, n);
}

static void testGameWrites(const char *slug)
{
    fresh(1, 1);
    load(5);
    pass(editFog);
    /* the room's own effects, the menu closed, then with the tool open: after
       the tool's stretch and before the next one's */
    GlobalStageSetting.postEffect = 7;
    closedPass();
    pass(NULL);
    GlobalStageSetting.depthFieldStart = 1234;
    pass(NULL);
    GlobalStageSetting.viewScale = 150;
    pass(NULL);
    CHECK(ico_stage_tool_kept() == 1, "%s: the game's writes: %d kept", slug,
          ico_stage_tool_kept());
    load(6);
    CHECK(GlobalStageSetting.fogFar == 77);
    CHECK(notOwn(6, (int)offsetof(StageSetting, fogFar), 4) == 0,
          "%s: the game's writes stay in their room", slug);

    /* the room writes over a kept value: its own there, kept in the next */
    GlobalStageSetting.fogFar = 111;
    pass(NULL);
    CHECK(GlobalStageSetting.fogFar == 111 && ico_stage_tool_kept() == 1);
    load(7);
    CHECK(GlobalStageSetting.fogFar == 77, "%s: a kept value is back in the next area", slug);

    /* and setting it to what the room wrote puts it back */
    GlobalStageSetting.fogFar = 111;
    pass(editFog);
    s_at = (int)offsetof(StageSetting, fogFar);
    s_size = 4;
    s_step = 111 - 77;
    pass(editField);
    CHECK(GlobalStageSetting.fogFar == 111 && ico_stage_tool_kept() == 0,
          "%s: put back to the room's own", slug);
}

static void rotateByNothing(void)
{
    _InitCurrentMatrix();
    _RotCurrentMatrixX(0);
    _ApplyCurrentMatrix(GlobalStageSetting.flatLightDir[1], GlobalStageSetting.flatLightDir[1]);
}

static void colourUp(void)
{
    GlobalStageSetting.flatLightCol[2][1] += 0.01f;
}

static void colourDown(void)
{
    GlobalStageSetting.flatLightCol[2][1] -= 0.01f;
}

static void colourScale(void)
{
    GlobalStageSetting.flatLightCol[2][1] *= 1.01f;
}

static void testPutBack(const char *slug)
{
    /* a minute of the Light Tool on its direction page, nothing pressed, below */
    fresh(1, 1);
    load(5);
    pass(editTwo);
    CHECK(ico_stage_tool_kept() == 2);
    load(6);
    /* back to area 6's own, not to area 5's */
    s_at = (int)offsetof(StageSetting, viewScale);
    s_size = 4;
    {
        StageSetting own;

        memset(&own, 0, sizeof(own));
        ownRecord(6, &own);
        s_step = own.viewScale - 222;
    }
    pass(editField);
    CHECK(ico_stage_tool_kept() == 1);
    load(7);
    CHECK(GlobalStageSetting.fogColA == 99 &&
              notOwn(7, (int)offsetof(StageSetting, fogColA), 4) == 0,
          "%s: put back: no longer kept", slug);

    fresh(1, 1);
    load(5);
    for (int k = 0; k < 20; k++) {
        pass(colourUp);
    }
    CHECK(ico_stage_tool_kept() == 1);
    for (int k = 0; k < 20; k++) {
        pass(colourDown);
    }
    CHECK(ico_stage_tool_kept() == 0, "%s: a colour stepped up and down again", slug);
    for (int k = 0; k < 1800; k++) {
        pass(rotateByNothing);
    }
    CHECK(ico_stage_tool_kept() == 0, "%s: a direction rewritten without a turn", slug);
}

static void testStates(const char *slug)
{
    fresh(1, 1);
    load(5);
    pass(editFog);
    /* a state of another area with values of its own */
    ownRecord(9, &GlobalStageSetting);
    GlobalStageSetting.fogColR = 3;
    ico_stage_tool_state_loaded();
    closedPass();
    pass(NULL);
    CHECK(ico_stage_tool_kept() == 1, "%s: the state's values are not kept (%d)", slug,
          ico_stage_tool_kept());
    CHECK(GlobalStageSetting.fogFar == 209 && GlobalStageSetting.fogColR == 3,
          "%s: the loaded area is the state's", slug);
    load(6);
    CHECK(GlobalStageSetting.fogFar == 77 && notOwn(6, (int)offsetof(StageSetting, fogFar), 4) == 0,
          "%s: the kept value goes on from the next area", slug);

    /* a state taken with the kept value in its area: one step away and one
       back is still the player's value */
    ico_stage_tool_state_loaded();
    s_at = (int)offsetof(StageSetting, fogFar);
    s_size = 4;
    s_step = 1;
    pass(editField);
    s_step = -1;
    pass(editField);
    CHECK(ico_stage_tool_kept() == 1, "%s: a kept value in a state's area", slug);
    load(7);
    CHECK(GlobalStageSetting.fogFar == 77);

    /* a state loaded between a tool's tick and the pass's end */
    CHECK(ico_debug_tool_gate(4, 0) == 0);
    ownRecord(9, &GlobalStageSetting);
    ico_stage_tool_state_loaded();
    closedPass();
    CHECK(ico_stage_tool_kept() == 1);
}

static void turnLight(void)
{
    _InitCurrentMatrix();
    _RotCurrentMatrixX(1024);
    _ApplyCurrentMatrix(GlobalStageSetting.flatLightDir[1], GlobalStageSetting.flatLightDir[1]);
}

/* the Light Tool open on its direction page in a state's area, nothing
   pressed: the kept direction stays the player's */
static void testStateLight(const char *slug)
{
    float want[3];

    fresh(1, 1);
    load(5);
    pass(turnLight);
    CHECK(ico_stage_tool_kept() == 1);
    memcpy(want, GlobalStageSetting.flatLightDir[1], sizeof(want));
    ownRecord(9, &GlobalStageSetting);
    GlobalStageSetting.flatLightDir[1][0] = -0.0f; /* InitStageLight negates a zero */
    ico_stage_tool_state_loaded();
    for (int k = 0; k < 60; k++) {
        pass(rotateByNothing);
    }
    load(6);
    CHECK(memcmp(want, GlobalStageSetting.flatLightDir[1], sizeof(want)) == 0,
          "%s: a kept direction the Light Tool only wrote again", slug);
    /* one real turn there is the player's */
    ico_stage_tool_state_loaded();
    pass(turnLight);
    memcpy(want, GlobalStageSetting.flatLightDir[1], sizeof(want));
    load(7);
    CHECK(memcmp(want, GlobalStageSetting.flatLightDir[1], sizeof(want)) == 0,
          "%s: a turn in a state's area", slug);
    /* and so is the tools' smallest step, a hundredth */
    fresh(1, 1);
    load(5);
    pass(colourUp);
    GlobalStageSetting.flatLightCol[2][1] = 0.05f;
    ico_stage_tool_state_loaded();
    pass(colourScale);
    load(6);
    CHECK(GlobalStageSetting.flatLightCol[2][1] == 0.05f * 1.01f, "%s: a step of a hundredth",
          slug);
}

/* gsb_LoadStageSettings: the saved file's record read over the whole one */
static StageSetting s_file;

static void loadFile(void)
{
    memcpy(&GlobalStageSetting, &s_file, (size_t)recordBytes());
}

static void testLoadFile(const char *slug)
{
    const char *name;
    int at, size, differ = 0;

    fresh(1, 1);
    load(5);
    pass(editTwo); /* fogColA and viewScale */
    /* the file: the area's own, but for three values and viewScale again */
    s_file = GlobalStageSetting;
    ownRecord(5, &s_file);
    s_file.fogColR += 9;
    s_file.shadowDepth += 9;
    s_file.flatLightDir[2][1] += 0.5f;
    s_file.viewScale = 222;
    pass(loadFile);
    CHECK(ico_stage_tool_kept() == 4, "%s: Load Settings: %d kept", slug, ico_stage_tool_kept());
    load(6);
    CHECK(GlobalStageSetting.fogColR == s_file.fogColR &&
              GlobalStageSetting.shadowDepth == s_file.shadowDepth &&
              GlobalStageSetting.flatLightDir[2][1] == s_file.flatLightDir[2][1] &&
              GlobalStageSetting.viewScale == 222,
          "%s: Load Settings: the differing values", slug);
    ownRecord(6, &s_file); /* the file of area 6 as the disc has it: all put back */
    pass(loadFile);
    CHECK(ico_stage_tool_kept() == 0, "%s: the area's own file: %d kept", slug,
          ico_stage_tool_kept());
    /* another area's whole record: every field */
    ownRecord(9, &s_file);
    pass(loadFile);
    for (int i = 0; ico_stage_tool_field(i, &name, &at, &size); i++) {
        StageSetting own;

        memset(&own, 0, sizeof(own));
        ownRecord(6, &own);
        differ += at < recordBytes() &&
                  memcmp((char *)&own + at, (char *)&s_file + at, (size_t)size) != 0;
    }
    CHECK(differ > 20 && ico_stage_tool_kept() == differ, "%s: another area's file: %d kept of %d",
          slug, ico_stage_tool_kept(), differ);
}

static void testLeftAlone(const char *slug)
{
    const int title = ico_region_cur()->stage_title;

    for (int k = 0; k < 3; k++) {
        const int stage = k == 0 ? title : 12;

        fresh(1, 1);
        load(5);
        pass(editFog);
        ico_mv_active = k == 1;
        mpegPlay = k == 2;
        load(stage);
        CHECK(notOwn(stage, 0, 0) == 0 && s_lights == 0 && ico_stage_tool_kept() == 1,
              "%s: %s: its own record, the value still kept", slug,
              k == 0   ? "the title"
              : k == 1 ? "the model viewer"
                       : "a film");
        ico_mv_active = mpegPlay = 0;
        load(12);
        CHECK(GlobalStageSetting.fogFar == 77, "%s: the area after it", slug);
    }
}

static void testForgotten(const char *slug)
{
    for (int k = 0; k < 2; k++) {
        fresh(1, 1);
        load(5);
        pass(editFog);
        CHECK(ico_stage_tool_kept() == 1);
        if (k == 0) {
            ico_opt_set_stage_tool_keep(0);
        } else {
            ico_opt_set_developer_mode(0);
        }
        closedPass();
        CHECK(GlobalStageSetting.fogFar == 77, "%s: the area keeps its look", slug);
        ico_opt_set_stage_tool_keep(1);
        ico_opt_set_developer_mode(1);
        load(6);
        CHECK(notOwn(6, 0, 0) == 0, "%s: forgotten by %s", slug,
              k == 0 ? "the option off" : "developer mode off");
        /* and a change made after it is on again is kept */
        pass(editFog);
        load(7);
        CHECK(GlobalStageSetting.fogFar == 77);
    }
    /* turned on in the middle of an area */
    fresh(0, 1);
    load(5);
    pass(editFog);
    ico_opt_set_stage_tool_keep(1);
    pass(editTwo);
    load(6);
    CHECK(ico_stage_tool_kept() == 2 && GlobalStageSetting.fogColA == 99 &&
              GlobalStageSetting.fogFar == 206,
          "%s: on: the changes from then on", slug);
}

static void testOtherTool(const char *slug)
{
    fresh(1, 1);
    load(5);
    s_label = "Camera Editor";
    pass(editFog);
    CHECK(ico_stage_tool_kept() == 0, "%s: another tool's pass", slug);
    /* an area loading: the gate does not run the tool */
    s_label = "Stage Setting";
    systemStatus[6] = 1;
    CHECK(ico_debug_tool_gate(4, 0) == 1);
    ownRecord(6, &GlobalStageSetting);
    ico_stage_tool_after();
    CHECK(ico_stage_tool_kept() == 0, "%s: the area's load is no change", slug);
    systemStatus[6] = 0;
    CHECK(ico_debug_tool_gate(4, 0) == -1);
}

/* the Fog Tool, moved with the pad as the player moves it */
static void fogTool(void)
{
    (void)fog_FogTool();
}

static void fogKey(int key, int times)
{
    for (int k = 0; k < times; k++) {
        pad[0].rep = key;
        pass(fogTool);
        pad[0].rep = 0;
        pass(fogTool);
    }
}

static void fogLut(unsigned char *out)
{
    fog_DrawFog();
    memcpy(out, s_lut, sizeof(s_lut));
}

static void testFog(const char *slug)
{
    unsigned char kept[sizeof(s_lut)], own[sizeof(s_lut)], want[sizeof(s_lut)];
    StageSetting r;

    fresh(1, 1);
    load(5);
    fogKey(0x4000, 1);  /* Down: Fog Color R */
    fogKey(0x2000, 30); /* Right */
    fogKey(0x4000, 3);  /* Fog Color A */
    fogKey(0x2000, 25);
    fogKey(0x4000, 2); /* Fog Near */
    fogKey(0x2000, 40);
    memset(&pad[0], 0, sizeof(pad[0]));
    CHECK(ico_stage_tool_kept() == 3, "%s: Fog Tool: %d kept", slug, ico_stage_tool_kept());
    r = GlobalStageSetting;
    load(6);
    fogLut(kept);

    /* area 6's own with the three values, made without the module */
    memset(&GlobalStageSetting, 0, sizeof(GlobalStageSetting));
    ownRecord(6, &GlobalStageSetting);
    fog_MakeFogClut();
    fogLut(own);
    GlobalStageSetting.fogColR = r.fogColR;
    GlobalStageSetting.fogColA = r.fogColA;
    GlobalStageSetting.fogNear = r.fogNear;
    fog_MakeFogClut();
    fogLut(want);
    CHECK(memcmp(own, want, sizeof(want)) != 0);
    CHECK(memcmp(kept, want, sizeof(want)) == 0, "%s: area 6's fog table with the kept values",
          slug);
    /* leave the tool's cursor on its first row for the next disc */
    pad[0].flags = 0x40;
    pass(fogTool);
    pad[0].flags = 0;
}

/* --- the sources ----------------------------------------------------------- */
static char *readSource(const char *path)
{
    FILE *f = fopen(path, "rb");
    char *t = NULL;
    long n;

    CHECK(f != NULL, "%s opens", path);
    if (f == NULL) {
        return NULL;
    }
    if (fseek(f, 0, SEEK_END) == 0 && (n = ftell(f)) >= 0 && fseek(f, 0, SEEK_SET) == 0 &&
        (t = malloc((size_t)n + 1)) != NULL) {
        t[fread(t, 1, (size_t)n, f)] = '\0';
    }
    fclose(f);
    return t;
}

static int hasField(const char *name, size_t n)
{
    const char *have;
    int at, size;

    for (int i = 0; ico_stage_tool_field(i, &have, &at, &size); i++) {
        if (strlen(have) == n && memcmp(have, name, n) == 0) {
            return 1;
        }
    }
    return 0;
}

/* the rows of a tool's table: {" label ", &GlobalStageSetting.<member>, */
static int tableRows(const char *path)
{
    static const char kRow[] = "\", &GlobalStageSetting.";
    char *text = readSource(path);
    int n = 0;

    for (const char *p = text; p != NULL && (p = strstr(p, kRow)) != NULL;) {
        p += sizeof(kRow) - 1;
        const size_t len = strcspn(p, ",");
        CHECK(hasField(p, len), "%s: a row edits %.*s, which stage_tool_keep.c does not keep", path,
              (int)len, p);
        n++;
    }
    free(text);
    return n;
}

static int hasText(const char *path, const char *want)
{
    char *text = readSource(path);
    const int r = text != NULL && strstr(text, want) != NULL;

    free(text);
    return r;
}

static void testSources(void)
{
    char *text;

    CHECK(tableRows(ICO_GSBASE_SRC) == 4 * 7 + 21);
    CHECK(tableRows(ICO_SHADOW_SRC) == 8);
    CHECK(tableRows(ICO_ZFOG_SRC) == 9);
    /* Light Tool has no table: the record's members its file names */
    text = readSource(ICO_LIGHT_SRC);
    for (const char *p = text; p != NULL && (p = strstr(p, "GlobalStageSetting.")) != NULL;) {
        p += sizeof("GlobalStageSetting.") - 1;
        CHECK(strncmp(p, "flatLightDir", 12) == 0 || strncmp(p, "flatLightCol", 12) == 0 ||
                  strncmp(p, "ambientCol", 10) == 0,
              "Light.c names %.16s", p);
    }
    free(text);
    for (int i = 0; i < 9; i++) {
        char name[32];

        snprintf(name, sizeof(name), "flatLightCol[%d][%d]", i / 3, i % 3);
        CHECK(hasField(name, strlen(name)), "%s", name);
        snprintf(name, sizeof(name), i < 3 ? "flatLightDir[%d]" : "ambientCol[%d]", i % 3);
        CHECK(hasField(name, strlen(name)), "%s", name);
    }
    /* the pass's end of the tool's stretch, and the state's load */
    CHECK(hasText(ICO_MODEL_VIEWER_SRC, "    ico_stage_tool_after();\n"));
    CHECK(hasText(ICO_STATE_HOST_SRC,
                  "    ico_yorda_look_state_loaded();\n    ico_stage_tool_state_loaded();\n"));
    /* and the voice notes' (port/audio/voice_note.h) */
    CHECK(hasText(ICO_STATE_HOST_SRC, "    ico_voice_note_state_loaded();"));
}

/* the log into dir/stage_tool_keep.log, read back */
static void testLog(const char *dir)
{
    char path[1100];
    char *text;

    snprintf(path, sizeof(path), "%s/stage_tool_keep.log", dir);
    CHECK(ico_region_select("pal") == 0);
    fresh(1, 1);
    load(5);
    fflush(stderr);
    CHECK(freopen(path, "w", stderr) != NULL);
    s_at = (int)offsetof(StageSetting, fogFar);
    s_size = 4;
    s_step = 1;
    for (int k = 0; k < 10; k++) {
        pass(editField);
    }
    load(ico_region_cur()->stage_title);
    load(5);
    s_step = -1;
    for (int k = 0; k < 10; k++) {
        pass(editField);
    }
    fflush(stderr);
    text = readSource(path);
    if (text != NULL) {
        const char *on = strstr(text, "kept from now on: fogFar 206 (the area's own 205)\n");
        const char *off =
            strstr(text, "let go: fogFar 206 was the kept value (the area's own 205)\n");
        const char *left = strstr(text, "is the title screen and stays its own; the 1 kept");

        CHECK(on != NULL && left != NULL && off != NULL && on < left && left < off);
        CHECK(on != NULL && strstr(on + 1, "kept from now on") == NULL);
        CHECK(off != NULL && strstr(off + 1, "let go: ") == NULL);
        CHECK(left != NULL && strstr(left + 1, "is the title screen") == NULL);
        if (ico_check_failures > 0) {
            printf("%s", text);
        }
    }
    free(text);
}

int main(int argc, char **argv)
{
    static const char *const kDiscs[] = {"pal", "jpn", "kor", "cn", "chn", "ntsc", "aug6", "jun26"};

    ico_config_reset("/nonexistent/stage_tool_keep_test.toml",
                     "/nonexistent/stage_tool_keep_test.ini");
    ico_opt_reload();
    InitTableSin();
    CHECK(ico_opt_stage_tool_keep() == 0, "off by default");
    for (int d = 0; d < (int)(sizeof(kDiscs) / sizeof(kDiscs[0])); d++) {
        CHECK(ico_region_select(kDiscs[d]) == 0);
        testOff(kDiscs[d]);
        testEachField(kDiscs[d]);
        testGameWrites(kDiscs[d]);
        testPutBack(kDiscs[d]);
        testStates(kDiscs[d]);
        testStateLight(kDiscs[d]);
        testLoadFile(kDiscs[d]);
        testLeftAlone(kDiscs[d]);
        testForgotten(kDiscs[d]);
        testOtherTool(kDiscs[d]);
        testFog(kDiscs[d]);
    }
    testSources();
    if (argc > 1) {
        testLog(argv[1]);
    }
    return ico_check_summary("stage_tool_keep_test");
}
