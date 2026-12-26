/*
 * port/game/model_viewer.c
 *
 * Settings > Extras > Models, the game side (model_viewer.h).  Built from
 * the development build's Motion Viewer (sugipon/src/motionViewer.c)
 * without calling it: MotionViewer() runs on the
 * debug CSV windows, pad 1 and the debug font.  What is taken from it:
 *
 *   objMenuProc       the object is found by its kind, its run function is
 *                     parked (fn = 0), the camera's target is set at
 *                     priority 3 (Camctrl_SetTarget), its parallel motion
 *                     table cleared and its motion shift stopped
 *                     (SetParallelMotionTableWithNoRequest, ctrl.shiftStop)
 *   motKindMenuProc   a motion of the object's block plays through
 *                     DisableChangeRootUpdateMode, DisableMotionOrientUpdate
 *                     and InitMotionOrient(obj, oriFrom, oriTo, -1, -1, id);
 *                     a motion the stage does not hold is not offered ("NO
 *                     MOTION IN THIS STAGE": area != 0, blendKind 320,
 *                     motionTable[id] == 0); the frame is
 *                     ForMotionViewer_GetCurrentAnimationFrame of
 *                     GetNbMotionFrames - 1; the motion's frame-dependent
 *                     sequence runs (the motion manager's update calls
 *                     ExecFrameDependSequence): its sounds and vibration
 *                     play, its effects are not entered while ico_mv_active
 *                     is set (frameDependSequence.c playEff)
 *   modeMessage       the root update mode 19 ("RotOnly"): the root turns
 *                     but does not travel, so a walk stays in view
 *
 * The states:
 *
 *   MV_OFF      the title.  The model list (a port layout, ui_list.h) is
 *               opened from Settings > Extras > Models; Cross on a model
 *               saves the settings, fades the title music as a new game
 *               does and loads the model's host stage with ico_mv_active
 *               set (options.h): the stage starts no script
 *               (sceneManager.c) and the achievements are suspended
 *   MV_LOADING  until the host stage is up
 *   MV_VIEW     the object is found and every other object parked (not
 *               active: neither its functions nor its display list run;
 *               the system objects, kind -1, run on); pause is off
 *               (enable_game_pause) and the fog off; the renderer keeps
 *               only the object's own draws (rd.h rd_set_draw_filter: its
 *               display object's key, and whatever its display list draws,
 *               learned while it runs) over a grey backdrop recorded in
 *               list 0; the camera orbits it (our own yaw, pitch and
 *               distance through SetWSMatrix, the camera left in mode 0,
 *               which does not touch the view).  Its animations are a list
 *               at the right; its name, the animation and the frame are on
 *               rows of the viewer's layout, styled as the Settings rows
 *   MV_LIST     Triangle: the model list on the host stage.  Cross loads
 *               the next model's stage (the same stage is loaded again, so
 *               each model starts from a fresh stage); Triangle goes back
 *               to the title the way the pause menu's End Game does
 *               (layout_action.c la_host_end_game)
 *   MV_LEAVING  until the title is up: then the filter is off and
 *               ico_mv_active clear
 *
 * Settings > Extras > Characters from the title runs in the viewer
 * (s_chars; settings.h UiCharactersHost): Ico's model is loaded as picking
 * it in the list does, and once it is up the Settings page of Characters is
 * the layout shown, as a panel at the left (settings.c charactersPlace),
 * the model right of it (MODEL_SHIFT_CHARS).  The page reads the pad (its
 * rows, Left / Right, Square, L1 / R1); the viewer only turns and zooms
 * the camera.  Every step bumps the colours' serial, so the model's
 * textures are decoded again on the next frame (Texture.c tex_ResetVram).
 * Switch (or L1 / R1) loads the other character's stage, the page staying
 * up.  Triangle goes back to the title, which comes up with no menu and no
 * logo (ui_settings_title_return); back in MV_OFF the viewer waits
 * (RETURN_TIMEOUT_TICKS) for the title's card check to have decided (13 or
 * 12, unseen) and the layout to be faded in, then opens Settings on Extras
 * (ui_settings_reopen_page), Back returning to the decided title menu.
 *
 * The early show title art (the table's member rows, Extras > Unused
 * content's art row: ico_mv_models_enter_at) is no stage's object: once its
 * host stage is up, setup has model_viewer_member.c register the row's
 * model and texture from their logo pack members as the pack loader does
 * and build its object, then finds it as any other row.  The list offers
 * a member row only on a disc whose logo pack holds it (mv_model_shown):
 * the European disc has the copyright only, the June 2001 demo none.
 *
 * Nothing is saved and no game flag is set but what End Game resets.  The
 * viewer's own buffers are host memory (malloc), not the game's arena; the
 * art's model and texture are in the arena, as the stage's own.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "typedef.h"
#include "gobj.h"
#include "main.h"
#include "camera-root.h"
#include "geometryManager.h"
#include "motionFileManager.h"
#include "motionManager2.h"
#include "motionOrientManager.h"
#include "StageManager.h"
#include "GifPacket.h"
#include "DisplayP2O.h"
#include "layout_texture.h"
#include "Packet.h"
#include "Texture.h"

#include "font.h"
#include "../core/region.h" /* ico_region_cur: the disc's id and stage count */
#include "df_pack.h"        /* port/data: ico_df_has, whether DATA.DF holds a stage's pack */
#include "layout_ext.h"
#include "model_viewer.h"
#include "model_viewer_cam.h"
#include "motion_name.h"
#include "options.h"
#include "stage_tool_keep.h" /* the Stage Setting tools' kept values */
#include "settings.h"
#include "strings.h"
#include "ui_hint.h"
#include "ui_list.h"

#ifdef ICO_RD
#include "GifHost.h"
#include "modelpack.h"
#include "popup.h"
#include "rd.h"
#endif

/* --- the game's side ------------------------------------------------------- */

extern PadState pad[16];
extern int stage_no;
extern int systemStatus[12];
extern int enable_game_pause; /* layout_action.c */
extern MotionDef motionKind[];
extern GenGeo objLayout[]; /* the layout rows (gamesys.h) */
/* layout_action.c (ICO_HOST) */
extern void POSITIVE_SE(void);
extern void NEGATIVE_SE(void);

/* The two "face shadow" textures of the Queen (face_sadow_sd and
   face_sadow_sd_00) carry an endless UV scroll in their TIM2 header (0.25 U
   and 1/16 V a frame), and every scene that shows her stops it at once with
   tex_SetUVScroll(..., 0.8, 0.8, 1) / (..., 0.45, 0.45, 1) (script.c:199,
   st25a.c:170, st04a.c:406): on the PS2 the shadow sweeps in once and holds
   still. The viewer runs no script, so without this the shadow would sweep
   across her face forever (the "black pulse"). The resting offsets are set
   directly, scroll 0, so nothing sweeps when a model loads. A texture that
   is not loaded is skipped (tex_SetUVScroll itself indexes a -1 lookup). */
static void restScriptedScrolls(void)
{
    static const struct {
        const char *name;
        float at;
    } rest[] = {{"face_sadow_sd", 0.8f}, {"face_sadow_sd_00", 0.45f}};

    for (size_t i = 0; i < sizeof(rest) / sizeof(rest[0]); i++) {
        if (tex_GetTextureNo(rest[i].name) >= 0) {
            tex_SetUVScroll(rest[i].name, rest[i].at, rest[i].at, 0.0f, 0.0f, rest[i].at,
                            rest[i].at, 1);
        }
    }
}

extern void CUR_SE(void);
extern void la_host_leave(void);
extern void la_host_title_music_fade(void);
extern void la_host_end_game(void);
/* fumi/src/act-game.c: puts the boy, the girl and the stick at the stage's
   first entrance (what start_stage does, common/src/icoMisc.c) */
extern void ACTGame_SetActors_Debug(int stage, unsigned char flag);
/* sugipon/src/enemy.c: a shadow's loaded flag (its model drawn) */
extern void SetEnemyHitGeometryAction(GObj *self, int on);
unsigned int ico_host_main_ticks(void); /* trace_host.c */

/* the pad's trigger bits (keyInput.c's logical word) */
#define PAD_L1 0x0004
#define PAD_R1 0x0008
#define PAD_SELECT 0x0100 /* ICO_PAD_SELECT (pad_script.h) */
#define PAD_SQUARE 0x0080
#define PAD_UP 0x1000
#define PAD_DOWN 0x4000
/* the disc's confirm (Cross, Circle on the Japanese disc) and the port
   screens' back buttons (Triangle and the other of Cross and Circle):
   layout_ext.h, as the Settings pages */
#define PAD_OK (lt_ext_confirm_button())
#define PAD_BACK (lt_ext_port_back_buttons())

#define TITLE_STAGE (ico_region_cur()->stage_title) /* 1 on both discs */
/* modeMessage's "RotOnly" */
#define ROOT_ROT_ONLY 19
/* the backdrop: a neutral grey, dark enough for the menu's light text */
#define BACKDROP_GREY 78
/* the free camera's field of view, degrees (the stick rates are
   model_viewer_cam.h's) */
#define CAM_FOV 40.0f
/* how far the model sits left of the middle, in distances */
#define MODEL_SHIFT 0.16f
/* in Characters it sits right of the middle, clear of the panel at the
   left (settings.c CV_*: the panel ends at x 348 of 640) */
#define MODEL_SHIFT_CHARS -0.16f
#define LOAD_TIMEOUT_TICKS 3000u
/* the title's stage back after End Game (a few hundred ticks); past this
   the viewer lets go of the game anyway */
#define LEAVE_TIMEOUT_TICKS 3000u
#define LOG_EVERY_TICKS 25u
/* the title's menu after Characters (10 s at 25 ticks a second):
   past this Settings is not opened again (a log line) */
#define RETURN_TIMEOUT_TICKS 250u
#define LAYOUT_TITLE_CONTINUE                                                                      \
    (ico_region_cur()->layout_title_continue)                 /* 12, 9 on the Japanese disc */
#define LAYOUT_TITLE_NEW (ico_region_cur()->layout_title_new) /* 13, 10 on the Japanese disc */

enum { MV_OFF, MV_LOADING, MV_VIEW, MV_LIST, MV_LEAVING };

static int s_state = MV_OFF;
static int s_pauseSaved = 1;    /* enable_game_pause on the title, put back there */
static int s_model = -1;        /* the table row viewed or loading */
static int s_chars;             /* Settings > Extras > Characters runs here */
static int s_returnExtras;      /* back from Characters: Settings on Extras */
static int s_sawChange;         /* the stage change has begun (systemStatus[6]) */
static unsigned int s_since;    /* the Main tick the state began */
static GObj *s_obj;             /* the object viewed */
static void (*s_objDl)(GObj *); /* its display function, wrapped */
static int *s_anims;            /* the motions the stage holds, host memory */
static int s_animCount;
static int s_sel;          /* the animation selected (index into s_anims) */
static int s_playing = -1; /* the motion id playing, -1 for none */
static int s_loop;
static int saveAvailable(void);
#ifdef ICO_RD
static int s_saveWait; /* Select armed the one-shot dump, its outcome not yet known */
#endif
static unsigned int s_logTick;
static int s_logFrame;
static int s_animsLeftOut; /* the block's motions the stage cannot play, out of the list */
static MvCam s_cam;        /* the orbit: yaw, pitch, distance and its limits, the vertical move */
static float s_centre[3];  /* the model's box centre, model space */
static int s_rooted;       /* the target follows the root (a skeleton) */
static char s_ovName[96], s_ovAnim[128], s_ovFrame[64];

/* --- the table rows the stage can show ------------------------------------- */

/* a motion's name for the screen and the log (motion_name.h: the table's is
   EUC-JP), each kept from its first asking on: the list holds the pointers */
static const char *motionName(int id)
{
    static char s_names[MV_MOTION_TABLE_SIZE][40];

    if (id < 0 || id >= MV_MOTION_KINDS) {
        return "";
    }
    if (s_names[id][0] == '\0') {
        (void)motion_name_ascii(s_names[id], sizeof s_names[id], motionKind[id].name);
    }
    return s_names[id];
}

static const char *modelName(int row)
{
    return row >= 0 && row < mv_modelCount ? ui_str((UiStrId)mv_models[row].nameStr) : "";
}

static const char *modelNameEn(int row)
{
    return row >= 0 && row < mv_modelCount ? ui_str_in(UI_LANG_EN, (UiStrId)mv_models[row].nameStr)
                                           : "";
}

/* --- the layouts ---------------------------------------------------------- */

static int s_listLayout = -1, s_viewLayout = -1;
static int s_rowName = -1, s_rowAnim = -1, s_rowFrame = -1;
static UiList s_list, s_animList;
/* the prompts (ui_hint.h): the model list's, and the viewer's two lines
   (the sticks; the buttons) */
static UiHint s_listHint, s_viewSticks, s_viewKeys;

static int listProc(int first, int item);
static int viewProc(int first, int item);

static LtProperty *P(int index)
{
    return lt_ext_prop(index);
}

/* as settings.c's pages */
static int addLayout(int first, int last, float shade, int (*proc)(int, int), int def)
{
    LtProp l;
    memset(&l, 0, sizeof(l));
    l.first = first;
    l.last = last;
    l.fadeInTime = 0.3f;
    l.fadeOutTime = 0.1f;
    l.colA = shade;
    l.proc = proc;
    l.procFirst = 1;
    l.defaultItem = def;
    l.curItem = def;
    l.link = -1;
    return lt_ext_add_layout(&l);
}

static int nextRow(void)
{
    return LT_GAME_PROPERTY_COUNT + lt_ext_prop_count();
}

/* the rows the list offers on this disc (mv_model_shown), in table order;
   rebuilt as the list opens */
#define MV_LIST_ROWS 64
static int s_rows[MV_LIST_ROWS];
static int s_rowCount;
/* ico_mv_models_enter_at: the row the cursor opens on, and Back to the
   Unused content page */
static int s_listAt = -1;
static int s_listFromUnused;

static void refreshRows(void)
{
    s_rowCount = 0;
    for (int row = 0; row < mv_modelCount && s_rowCount < MV_LIST_ROWS; row++) {
        if (mv_model_shown(row)) {
            s_rows[s_rowCount++] = row;
        }
    }
}

static int listIndexOf(int row)
{
    for (int i = 0; i < s_rowCount; i++) {
        if (s_rows[i] == row) {
            return i;
        }
    }
    return -1;
}

/* the model list: the names, the hint in the status line */
static int listCount(void *user)
{
    (void)user;
    return s_rowCount;
}

static void listFill(void *user, int d, UiListSlot *out)
{
    (void)user;
    out->labelStr = d >= 0 && d < s_rowCount ? mv_models[s_rows[d]].nameStr : 0;
}

static void listDecorate(void *user, int d)
{
    (void)user;
    (void)d;
    /* Triangle: back to Extras from the title, to the title from a model */
    ui_hint_set_str(&s_listHint, UI_HINT_MV_LIST_BACK,
                    s_state == MV_LIST ? UI_STR_MV_HINT_TITLE : UI_STR_BACK);
    ui_hint_layout(&s_listHint);
}

static void mvStart(int row);
static void mvToTitle(void);
static void putBackShadow(void);

/* PC port: whether model row's host stage can load on this disc. The June
   2001 demo's DATA.DF holds 49 of the retail discs' entries (no STGLOG,
   STGTTL, STGSTAFF*, ...: region_jun26.c), and a stage whose pack is not
   there loads nothing and dies building its objects (main.c's start_stage
   refusal), so on the demo a model whose stage's pack (stageData's
   dataFile, .DF) is not in DATA.DF is refused with a line; every other
   disc holds every host stage's pack (the viewer's survey). 1 when the disc
   cannot be asked. */
static int modelStageOnDisc(int row, const char *what)
{
    const int stage = mv_model_stage(&mv_models[row]);
    char name[48];
    IcoVfs *vfs;
    int has;

    if (!ICO_JUN26) {
        return 1;
    }
    if (stage <= 0 || stage >= ico_region_cur()->stage_count) {
        fprintf(stderr,
                "model_viewer: %s not opened: \"%s\" has no stage on this disc (the European "
                "stage %d has no row here)\n",
                what, modelNameEn(row), mv_models[row].stage);
        return 0;
    }
    vfs = ico_vfs_disc();
    if (vfs == NULL) {
        return 1;
    }
    snprintf(name, sizeof(name), "%s.DF", stageData[stage].dataFile);
    has = ico_df_has(vfs, name);
    if (has == 0) {
        fprintf(stderr,
                "model_viewer: %s not opened: \"%s\" lives on stage %d (%s), whose pack %s is "
                "not in this disc's DATA.DF (%s)\n",
                what, modelNameEn(row), stage, stageData[stage].name, name,
                ico_region_cur()->disc_id);
        return 0;
    }
    return 1;
}

static int listInput(void *user, int d, int flags)
{
    (void)user;
    if (flags & PAD_BACK) {
        NEGATIVE_SE();
        la_host_leave();
        if (s_state == MV_LIST) {
            mvToTitle();
            return -1;
        }
        /* back on Extras' Models row, or on Unused content's art row when
           the list was opened from there */
        const int page = s_listFromUnused ? UI_PAGE_UNUSED : UI_PAGE_EXTRAS;
        int to = ui_settings_page_layout(page);
        int row =
            ui_settings_row_of(page, s_listFromUnused ? UI_OPT_UNUSED_ART : UI_OPT_EXTRAS_MODELS);
        if (to >= 0 && row >= 0) {
            lt_ext_layout(to)->defaultItem = row;
        }
        return to;
    }
    const int pick = d >= 0 && d < s_rowCount ? s_rows[d] : -1;
    if ((flags & PAD_OK) && pick >= 0 && !modelStageOnDisc(pick, "the model")) {
        NEGATIVE_SE();
        return -1;
    }
    if ((flags & PAD_OK) && pick >= 0) {
        POSITIVE_SE();
        la_host_leave();
        mvStart(pick);
        return -1;
    }
    return UI_LIST_PASS;
}

static const UiListDef kListDef = {listCount, listFill, NULL, listInput, listDecorate};

/* the animations: the motion names as the game's table spells them */
static int animCount(void *user)
{
    (void)user;
    return s_animCount;
}

static void animFill(void *user, int d, UiListSlot *out)
{
    (void)user;
    out->label = motionName(s_anims[d]);
    out->colA = "";
}

static const UiListDef kAnimDef = {animCount, animFill, NULL, NULL, NULL};

static int built(void)
{
    return s_listLayout >= LT_GAME_LAYOUT_COUNT &&
           s_listLayout < LT_GAME_LAYOUT_COUNT + lt_ext_layout_count() &&
           lt_ext_layout(s_listLayout)->proc == listProc;
}

static void build(void)
{
    UiListStyle st;
    int first, last;

    ui_font_init();
    /* the model list: the Settings list pages' look (settings.c) */
    first = nextRow();
    int header = ui_settings_add_row(20, 12, 600, 40, 0, -1, UI_STR_EXTRAS_MODELS, NULL, 30.0f,
                                     UI_ALIGN_CENTER);
    P(header)->centerX = 1;
    memset(&st, 0, sizeof(st));
    st.y0 = 40;
    st.pitch = 18;
    st.label = (UiListCol){40, 560, 24.0f, UI_ALIGN_LEFT};
    st.colA = (UiListCol){440, 160, 21.0f, UI_ALIGN_RIGHT};
    st.statusY = 196;
    ui_list_build(&s_list, &kListDef, NULL, &st);
    /* the status line stays empty: the prompts take its place */
    ui_hint_build(&s_listHint, 196, 19.0f, ui_hint_mv_list, UI_HINT_MV_LIST_COUNT);
    last = nextRow() - 1;
    s_listLayout = addLayout(first, last + 1, 0.6f, listProc, s_list.label[0]);

    /* the viewer: the animations at the right, the hint at the bottom, no
       shade over the picture */
    first = nextRow();
    memset(&st, 0, sizeof(st));
    st.y0 = 30;
    st.pitch = 15;
    st.label = (UiListCol){404, 216, 18.0f, UI_ALIGN_LEFT};
    st.colA = (UiListCol){620, 4, 18.0f, UI_ALIGN_RIGHT};
    st.statusY = 196;
    ui_list_build(&s_animList, &kAnimDef, NULL, &st);
    ui_hint_build(&s_viewSticks, 180, 19.0f, ui_hint_mv_sticks, UI_HINT_MV_STICKS_COUNT);
    ui_hint_build(&s_viewKeys, 196, 19.0f, ui_hint_mv_keys, UI_HINT_MV_KEYS_COUNT);
    /* the name, the animation and the frame at the top left, as Settings
       rows: a list label's size, then a note's */
    s_rowName = ui_settings_add_row(24, 10, 360, 30, 0, -1, 0, " ", 24.0f, UI_ALIGN_LEFT);
    s_rowAnim = ui_settings_add_row(24, 26, 360, 30, 0, -1, 0, " ", 19.0f, UI_ALIGN_LEFT);
    s_rowFrame = ui_settings_add_row(24, 38, 360, 30, 0, -1, 0, " ", 19.0f, UI_ALIGN_LEFT);
    lt_ext_set_counter(s_rowFrame, 1); /* a new number every tick */
    last = nextRow() - 1;
    s_viewLayout = addLayout(first, last + 1, 0.0f, viewProc, s_animList.label[0]);
    fprintf(stderr, "model_viewer: layouts %d and %d (%d of %d properties in use)\n", s_listLayout,
            s_viewLayout, lt_ext_prop_count(), LT_EXT_MAX_PROPERTIES);
}

static int listProc(int first, int item)
{
    LtProp *lay = lt_ext_layout(s_listLayout);
    (void)item;
    ui_settings_apply_language();
    if (first) {
        refreshRows();
        ui_list_reset(&s_list);
        /* the cursor on the model last viewed, or the one the list was
           opened on */
        const int at = listIndexOf(s_model >= 0 ? s_model : s_listAt);
        s_listAt = -1;
        if (at >= 0) {
            int shown = s_rowCount < UI_LIST_SLOTS ? s_rowCount : UI_LIST_SLOTS;
            s_list.offset = at < shown ? 0 : at - shown + 1;
            lay->curItem = s_list.label[at - s_list.offset];
        }
    }
    ui_list_refresh(&s_list, lay->curItem);
    if (lt_fade_status() != 2 || (s_state != MV_OFF && s_state != MV_LIST)) {
        return -1;
    }
    lt_analog2Pad();
    int r = ui_list_proc(&s_list, lay, pad[0].flags);
    ui_list_refresh(&s_list, lay->curItem);
    return r;
}

/* the viewer's layout: its list follows the selection; the viewer's tick
   reads the pad, so the layout's own cursor moves are off */
static void refreshView(void)
{
    LtProp *lay = lt_ext_layout(s_viewLayout);
    int shown = s_animCount < UI_LIST_SLOTS ? s_animCount : UI_LIST_SLOTS;
    if (s_sel < s_animList.offset) {
        s_animList.offset = s_sel;
    } else if (s_sel >= s_animList.offset + shown) {
        s_animList.offset = s_sel - shown + 1;
    }
    if (shown > 0) {
        lay->curItem = s_animList.label[s_sel - s_animList.offset];
    }
    ui_list_refresh(&s_animList, lay->curItem);
    if (s_animCount == 0) {
        lt_ext_set_str(s_animList.label[0], UI_STR_MV_NO_ANIMATIONS);
    }
    /* without animations only Triangle is left */
    for (int i = UI_HINT_MV_PLAY; i < UI_HINT_MV_BACK; i++) {
        ui_hint_show(&s_viewKeys, i, s_animCount > 0);
    }
    /* Select, saving the model's files, with Developer mode on */
    ui_hint_show(&s_viewKeys, UI_HINT_MV_SAVE, saveAvailable());
    ui_hint_layout(&s_viewSticks);
    ui_hint_layout(&s_viewKeys);
    lt_ext_set_text(s_rowName, s_ovName);
    lt_ext_set_text(s_rowAnim, s_ovAnim);
    lt_ext_set_text(s_rowFrame, s_ovFrame);
}

static int viewProc(int first, int item)
{
    (void)first;
    (void)item;
    ui_settings_apply_language();
    lt_item_select_disable = 1;
    refreshView();
    return -1;
}

int ico_mv_models_enter(void)
{
    if (s_state != MV_OFF) {
        return -1;
    }
    if (!built()) {
        build();
    }
    refreshRows();
    s_listAt = -1;
    s_listFromUnused = 0;
    return s_listLayout;
}

int ico_mv_models_enter_at(int row)
{
    if (s_state != MV_OFF) {
        fprintf(stderr, "model_viewer: the list not opened at row %d: the viewer is still %s\n",
                row, s_state == MV_LEAVING ? "leaving" : "running");
        return -1;
    }
    const int to = ico_mv_models_enter();
    if (to < 0 || listIndexOf(row) < 0) {
        fprintf(stderr, "model_viewer: the list not opened at row %d (%s)\n", row,
                to < 0 ? "no list" : "not offered on this disc");
        return -1;
    }
    s_listAt = row;
    s_listFromUnused = 1;
    fprintf(stderr, "model_viewer: the list opened at \"%s\" (row %d of %d offered)\n",
            modelNameEn(row), listIndexOf(row) + 1, s_rowCount);
    return to;
}

int ico_mv_title_list_layout(void)
{
    return s_state == MV_OFF && built() ? s_listLayout : -1;
}

int ico_mv_characters_enter(void)
{
    /* each refusal says why (Extras' Characters row then stays) */
    if (s_state != MV_OFF) {
        fprintf(stderr, "model_viewer: characters not opened: the viewer is still %s\n",
                s_state == MV_LEAVING ? "leaving" : "running");
        return -1;
    }
    if (mv_modelCount < 2) {
        fprintf(stderr, "model_viewer: characters not opened: no models (%d)\n", mv_modelCount);
        return -1;
    }
    if (!modelStageOnDisc(MV_ROW_ICO, "characters")) {
        return -1;
    }
    s_chars = 1;
    s_returnExtras = 0;
    fprintf(stderr, "model_viewer: characters\n");
    mvStart(MV_ROW_ICO);
    return 0;
}

int ico_mv_characters_shown(void)
{
    if (!s_chars) {
        return -2;
    }
    return s_state == MV_VIEW ? s_model : -1;
}

void ico_mv_characters_switch(int character)
{
    if (s_chars && s_state == MV_VIEW && (character == MV_ROW_ICO || character == MV_ROW_YORDA) &&
        character != s_model && modelStageOnDisc(character, "the other character")) {
        mvStart(character);
    }
}

void ico_mv_characters_leave(void)
{
    if (s_chars && s_state == MV_VIEW) {
        mvToTitle();
    }
}

/* --- the viewer ------------------------------------------------------------ */

static void freeAnims(void)
{
    free(s_anims);
    s_anims = NULL;
    s_animCount = 0;
    s_sel = 0;
    s_playing = -1;
}

static void setState(int st)
{
    s_state = st;
    if (st != MV_VIEW) {
#ifdef ICO_RD
        if (s_saveWait) {
            modelpack_dump_object_once(NULL);
        }
        s_saveWait = 0;
#endif
        s_cam.panY = 0.0f; /* the move is per model: gone when one is left */
        s_cam.panX = 0.0f;
    }
    s_since = ico_host_main_ticks();
}

static void mvFailed(const char *why)
{
    fprintf(stderr, "model_viewer: failed: %s (model %d, stage %d)\n", why, s_model, stage_no);
    mvToTitle();
}

static void mvStart(int row)
{
    const MvModel *m = &mv_models[row];
    if (s_state == MV_OFF) {
        /* leaving the title: what closing Settings writes, the title music
           fading as for a new game */
        ui_settings_save();
        la_host_title_music_fade();
        s_pauseSaved = enable_game_pause;
    }
    putBackShadow();
    s_model = row;
    s_obj = NULL;
    s_objDl = NULL;
    s_sawChange = 0;
    freeAnims();
    ico_mv_active = 1;
    setState(MV_LOADING);
    fprintf(stderr, "model_viewer: loading stage %d for \"%s\"\n", mv_model_stage(m),
            modelNameEn(row));
    /* the boy and the girl are built where the game's object records put
       them: there, as a start_stage boot puts them (its gflag 394 is one
       End Game's gflagInit clears) */
    ACTGame_SetActors_Debug(mv_model_stage(m), 0);
    stgmgrForceSwitchWithFade(mv_model_stage(m), 1.0f, 8.0f);
}

/* the viewer off: the draw filter, the pause menu and the flag given back */
static void mvLetGo(void)
{
#ifdef ICO_RD
    rd_set_draw_filter(false, NULL, 0);
#endif
    ico_mv_active = 0;
    enable_game_pause = s_pauseSaved;
    s_model = -1;
    s_chars = 0;
    setState(MV_OFF);
}

static void mvToTitle(void)
{
    /* from Characters (Triangle there, or a failure): Settings on Extras
       once the title is back */
    s_returnExtras = s_chars;
    if (s_chars) {
        /* the title comes up with no menu and no logo until its
           card check has decided (settings.h ui_settings_title_return) */
        ui_settings_title_return(UI_PAGE_EXTRAS);
        /* Characters' colours, however the viewer is left (Triangle has
           written them already; a failure has not) */
        ui_settings_save();
    }
    putBackShadow();
    freeAnims();
    s_obj = NULL;
    s_sawChange = 0;
    setState(MV_LEAVING);
    fprintf(stderr, "model_viewer: back to the title\n");
    la_host_end_game();
}

/* A shadow still in its generator is hidden by its layout row (enemy_act.c
   isEnemyHyde and actEnemyFlagCheckActive: the row's display bit 21 clear
   or its dead bit 18 set); of the survey's shadows only the plain one is
   out when its stage loads (stage 46).  The row is set to "out" while the
   shadow is viewed and put back as it was when the viewer leaves the
   stage (objLayout outlives the stage). */
#define GEN_DEAD 0x40000u
#define GEN_SHOWN 0x200000u
static int s_genRow = -1;
static unsigned int s_genFlags;

static void bringOutShadow(GObj *g)
{
    if (g->kind == 4 && g->labelId > 0) {
        s_genRow = g->labelId;
        s_genFlags = objLayout[s_genRow].flags;
        objLayout[s_genRow].flags = (s_genFlags | GEN_SHOWN) & ~GEN_DEAD;
    }
}

/* A shadow is drawn only once it has come out (enemy.c EnemyDL and
   DisplayEnemy: Act flags18 bit 33, which enemy_act.c's subEnemyCollision
   sets each tick once the shadow has a motion request, and the work's
   loaded flag, SetEnemyHitGeometryAction): the viewer's shadow never comes
   out, so both are set for it, at each display, as its own threads put it
   back in the generator. */
static void showShadow(void)
{
    if (s_obj != NULL && s_obj->kind == 4 && s_obj->act != NULL) {
        GOBJ_ACT(s_obj)->flags18.ll |= 1ULL << 33;
        SetEnemyHitGeometryAction(s_obj, 1);
        if (s_genRow == s_obj->labelId) {
            objLayout[s_genRow].flags = (objLayout[s_genRow].flags | GEN_SHOWN) & ~GEN_DEAD;
        }
    }
}

static void putBackShadow(void)
{
    if (s_genRow > 0) {
        objLayout[s_genRow].flags = s_genFlags;
        s_genRow = -1;
    }
}

/* the display list of the object viewed: what it draws is the model */
static void viewDl(GObj *g)
{
    showShadow();
#ifdef ICO_RD
    rd_draw_filter_open(true);
#endif
    if (s_objDl != NULL) {
        s_objDl(g);
    }
#ifdef ICO_RD
    rd_draw_filter_open(false);
#endif
}

static GObj *findObject(const MvModel *m)
{
    GObj *g;
    if (m->label > 0) {
        g = isysGObjSearchFromObjLayoutID(m->label);
        if (g != NULL && g->kind == m->kind && g->dobj != NULL &&
            g->dobj->modelId == mv_model_id(m)) {
            return g;
        }
    }
    for (g = isysGObjGetExist_begin(); g != NULL; g = isysGObjGetExist_next(g)) {
        if (g->kind == m->kind && g->dobj != NULL && g->dobj->modelId == mv_model_id(m)) {
            return g;
        }
    }
    return NULL;
}

/* the model's box (model space) gives the orbit's centre and distance */
static void frameModel(GObj *g)
{
    const Sub15C *d = g->dobj;
    float lo[3] = {0, 0, 0}, hi[3] = {0, 0, 0};
    float r = 60.0f;
    if (d->model != NULL) {
        const PObjModel *pm = d->model;
        for (int k = 0; k < 3; k++) {
            lo[k] = hi[k] = pm->box[0][k];
        }
        for (int i = 1; i < 8; i++) {
            for (int k = 0; k < 3; k++) {
                lo[k] = pm->box[i][k] < lo[k] ? pm->box[i][k] : lo[k];
                hi[k] = pm->box[i][k] > hi[k] ? pm->box[i][k] : hi[k];
            }
        }
        float dx = hi[0] - lo[0], dy = hi[1] - lo[1], dz = hi[2] - lo[2];
        float rr = 0.5f * sqrtf(dx * dx + dy * dy + dz * dz);
        /* the object's own scale (its first node's: the queen is drawn half
           as large again) */
        if (d->nodes != NULL && d->nodes[0].scale[0] > 0.1f && d->nodes[0].scale[0] < 20.0f) {
            rr *= d->nodes[0].scale[0];
        }
        if (rr > 1.0f && rr < 100000.0f) {
            r = rr;
        } else {
            lo[0] = lo[1] = lo[2] = hi[0] = hi[1] = hi[2] = 0.0f;
        }
    }
    for (int k = 0; k < 3; k++) {
        s_centre[k] = 0.5f * (lo[k] + hi[k]);
    }
    /* a skeleton is framed on its root, the middle of the body (the hips;
       the box runs from the feet), as measured on the boy, the girl and the
       shadows: the target follows the root through the animations */
    s_rooted = d->skelNodeNum > 0;
    s_cam.dist = r * 2.0f / tanf(CAM_FOV * 0.5f * 3.14159265f / 180.0f);
    s_cam.distMin = r * 1.2f;
    s_cam.distMax = s_cam.dist * 4.0f;
    s_cam.pitch = 0.18f;
    s_cam.yaw = 0.0f;
    s_cam.panY = 0.0f;
    s_cam.panX = 0.0f;
    if (s_rooted) {
        /* in front of it */
        float dir[4];
        GetRootOrient(dir, g);
        s_cam.yaw = atan2f(dir[0], dir[2]);
    }
    fprintf(stderr,
            "model_viewer: box (%.0f %.0f %.0f)-(%.0f %.0f %.0f), radius %.0f, distance %.0f\n",
            lo[0], lo[1], lo[2], hi[0], hi[1], hi[2], r, s_cam.dist);
}

static void targetOf(float t[3])
{
    const Sub15C *d = s_obj->dobj;
    if (s_rooted) {
        float p[4];
        GetRootPosition(p, s_obj);
        t[0] = p[0];
        t[1] = p[1];
        t[2] = p[2];
    } else {
        /* the centre where the object's first node puts it (the matrix it
           is drawn with; a stage animation object's is the animation's),
           else its own matrix */
        const float (*mx)[4] = d->nodeNum > 0 && d->nodeMtx != 0
                                   ? (const float (*)[4])(const void *)(char *)d->nodeMtx
                                   : (const float (*)[4])d->matrix;
        for (int k = 0; k < 3; k++) {
            t[k] =
                mx[0][k] * s_centre[0] + mx[1][k] * s_centre[1] + mx[2][k] * s_centre[2] + mx[3][k];
        }
    }
}

static void placeCamera(void)
{
    float t[3];

    union {
        float f[12];
    } in;

    targetOf(t);
    memset(&in, 0, sizeof(in));
    float cp = cosf(s_cam.pitch), sp = sinf(s_cam.pitch);
    /* the model left of the picture's middle, clear of the list at the
       right: eye and target moved along the view's right */
    float side = s_cam.dist * (s_chars ? MODEL_SHIFT_CHARS : MODEL_SHIFT) -
                 s_cam.panX; /* panX: the model right */
    float rx = -cosf(s_cam.yaw) * side, rz = sinf(s_cam.yaw) * side;
    in.f[0] = t[0] + s_cam.dist * cp * sinf(s_cam.yaw) + rx;
    in.f[1] = t[1] - s_cam.dist * sp + s_cam.panY;
    in.f[2] = t[2] + s_cam.dist * cp * cosf(s_cam.yaw) + rz;
    in.f[4] = t[0] + rx;
    in.f[5] = t[1] + s_cam.panY;
    in.f[6] = t[2] + rz;
    in.f[8] = CAM_FOV;
    CameraSetMode(0);
    SetWSMatrix(&in);
}

/* the backdrop, first in the frame's first list */
static void drawBackdrop(void)
{
    static const char kTag = 0;
    GifRect r = {-400, -140, 800, 280};
    GifColor c = {BACKDROP_GREY, BACKDROP_GREY, BACKDROP_GREY + 2, 0x80};
#ifdef ICO_RD
    gif_FullFrameBegin();
    gif_HostDrawKey(&kTag, 0, 0);
#else
    (void)kTag;
#endif
    gif_StartPacketPri(0);
    gif_SetZWrite(0);
    gif_SetZTest(0);
    gif_Sprite(&r, 0, 0, &c, 0);
    gif_SetZTest(1);
    gif_SetZWrite(1);
    gif_EndPacket();
#ifdef ICO_RD
    gif_HostDrawKey(0, 0, 0);
    gif_FullFrameEnd();
#endif
}

static int currentFrame(int *total)
{
    int mot = ForMotionViewer_GetCurrentMotion(s_obj);
    int n = ico_mv_motion_playable(mot, NULL) ? GetNbMotionFrames(mot) - 1 : 0;
    float f = ForMotionViewer_GetCurrentAnimationFrame(s_obj);
    *total = n > 0 ? n : 0;
    return f > 0.0f ? (int)f : 0;
}

static void play(void)
{
    const MvModel *m = &mv_models[s_model];
    if (s_animCount == 0) {
        return;
    }
    int id = s_anims[s_sel];
    int missing = -1;
    if (!ico_mv_motion_playable(id, &missing)) {
        /* the list leaves these out; a motion the stage cannot hold is not started */
        static unsigned char logged[MV_MOTION_TABLE_SIZE];
        if (id >= 0 && id < (int)sizeof logged && !logged[id]) {
            logged[id] = 1;
            if (missing >= 0) {
                fprintf(stderr, "model_viewer: motion \"%s\" is not loaded here (partner \"%s\")\n",
                        motionName(id), motionName(missing));
            } else {
                fprintf(stderr, "model_viewer: motion \"%s\" is not loaded here (its own data)\n",
                        motionName(id));
            }
        }
        return;
    }
    DisableChangeRootUpdateMode(s_obj);
    DisableMotionOrientUpdate(s_obj);
    InitMotionOrient(s_obj, m->oriFrom, m->oriTo, -1, -1, id);
    s_playing = id;
    s_logTick = ico_host_main_ticks();
    fprintf(stderr, "model_viewer: motion \"%s\" frame 0/%d\n", motionName(id),
            GetNbMotionFrames(id) - 1);
    s_logFrame = 0;
}

/* Developer mode: one line per texture the model's packets use, with the
 * ICO header values that decide the game's effect lists (the shine list, the
 * CLUT scroll, the UV scroll, the alpha test), to compare with the PS2 */
static void logTexture(int idx, unsigned char *seen)
{
    if (idx < 0 || idx >= 200 || seen[idx]) {
        return;
    }
    seen[idx] = 1;
    const TexExt *e = tex_GetTexExtData(idx);
    if (e == NULL) {
        return;
    }
    const char *name = tex_GetTextureName(idx);
    char label[32] = "";
    if (name != NULL && name[0] != 0) {
        snprintf(label, sizeof label, "%.24s", name);
    }
    fprintf(stderr,
            "model_viewer: texture %d (%s): animated %d shine %d clut scroll %d..%d speed %d "
            "step %d uv scroll %g %g alpha test %d fail %d func %d\n",
            idx, label, e->animated, e->file.shine, e->file.csBgn, e->file.csEnd, e->file.csSpd,
            e->file.csStp, (double)e->file.scrlU, (double)e->file.scrlV, e->file.alpTst,
            e->file.alpFai, e->file.texFnc);
}

static void logModelTextures(const Sub15C *d)
{
    unsigned char seen[200] = {0};
    const PObjModel *pm = d != NULL ? d->model : NULL;
    if (pm == NULL || pm->groups == NULL) {
        return;
    }
    for (int j = 0; j < pm->partCount; j++) {
        const PacHeader *pkt = pm->groups[j].packets;
        for (int n = 0; pkt != NULL && n < 100000; n++, pkt = pkt->next) {
            logTexture(pkt->tex, seen);
            logTexture(pkt->tex1, seen);
        }
    }
}

static void setup(void)
{
    const MvModel *m = &mv_models[s_model];
    /* the early show art: its members registered and its object built on
       the stage, now that it is up (model_viewer_member.c) */
    if (m->member != NULL && mv_member_load(m) == NULL) {
        mvFailed("the early show title art could not be loaded");
        return;
    }
    GObj *g = findObject(m);
    if (g == NULL) {
        mvFailed("the object is not in its stage");
        return;
    }
    /* every other object parked; the system objects (the camera, kind -1)
       run on */
    for (GObj *o = isysGObjGetExist_begin(); o != NULL; o = isysGObjGetExist_next(o)) {
        if (o != g && o->kind >= 0) {
            o->active = 0;
        }
    }
    /* the run lists on, as the game layout's first tick turns them on
       (layout_action.c la_game_loop), which the viewer's layout replaces */
    isysGObjActiveLink(0, 1);
    s_obj = g;
    g->active = 1;
    g->fn = 0;
    bringOutShadow(g);
    showShadow();
    s_objDl = g->dl;
    g->dl = viewDl;
    enable_game_pause = 0;
    GlobalStageSetting.fogOn = 0;
    restScriptedScrolls();
    /* the animations the stage holds */
    s_anims =
        malloc(sizeof(int) * (size_t)(m->motLast > m->motFirst ? m->motLast - m->motFirst : 1));
    s_animCount = 0;
    s_animsLeftOut = 0;
    if (s_anims == NULL) {
        mvFailed("out of memory");
        return;
    }
    if (g->dobj->skelNodeNum > 0) {
        for (int id = m->motFirst; id < m->motLast; id++) {
            if (ico_mv_motion_playable(id, NULL)) {
                s_anims[s_animCount++] = id;
            } else {
                s_animsLeftOut++;
            }
        }
    }
    if (s_animCount > 0) {
        /* objMenuProc's set-up */
        Camctrl_SetTarget(g, 0, 3);
        SetParallelMotionTableWithNoRequest(g, 0, 0);
        g->dobj->ctrl.shiftStop = 1;
        SetMotionPlaySpeedRatio(g, 1.0f);
        SetRootUpdateMode(g, ROOT_ROT_ONLY);
        /* the motion it stands in, if it is one of them */
        int cur = ForMotionViewer_GetCurrentMotion(g);
        for (int i = 0; i < s_animCount; i++) {
            if (s_anims[i] == cur) {
                s_sel = i;
            }
        }
    }
    frameModel(g);
#ifdef ICO_RD
    {
        const void *own[1] = {g->dobj};
        rd_set_draw_filter(true, own, 1);
    }
#endif
    s_loop = 0;
    s_playing = -1;
#ifdef ICO_RD
    if (s_saveWait) {
        modelpack_dump_object_once(NULL); /* a shot for the model left */
    }
    s_saveWait = 0;
#endif
    setState(MV_VIEW);
    ui_list_reset(&s_animList);
    fprintf(stderr,
            "model_viewer: stage %d loaded id %d \"%s\" (%d animations, %d left out: their motion "
            "data is not loaded on this stage); the stage's picture "
            "effects: post %d, feedback %d colour %d %d %d %d\n",
            stage_no, mv_model_id(m), modelNameEn(s_model), s_animCount, s_animsLeftOut,
            (int)GlobalStageSetting.postEffect, (int)GlobalStageSetting.feedbackEffect,
            (int)GlobalStageSetting.feedbackCol[0], (int)GlobalStageSetting.feedbackCol[1],
            (int)GlobalStageSetting.feedbackCol[2], (int)GlobalStageSetting.feedbackCol[3]);
    if (ico_opt_developer_mode() != 0) {
        logModelTextures(g->dobj);
    }
}

/* the model files can be saved: Developer mode on, and the renderer there */
static int saveAvailable(void)
{
#ifdef ICO_RD
    return ico_opt_developer_mode() != 0;
#else
    return 0;
#endif
}

#ifdef ICO_RD
/* the part of the dumps folder from "models" on, so the popup stays short */
static const char *shortDir(const char *dir)
{
    const char *p = dir, *last = dir;
    while ((p = strstr(p, "models")) != NULL) {
        if (p == dir || p[-1] == '/' || p[-1] == '\\') {
            last = p;
        }
        p += 6;
    }
    return last;
}

/* whether a translated format holds exactly one %d and then one %s, and
   nothing else that prints */
static int savedFmtOk(const char *f)
{
    int d = 0, str = 0;
    for (; f && *f; f++) {
        if (*f != '%') {
            continue;
        }
        f++;
        if (*f == '%') {
            continue;
        }
        if (*f == 'd' && d == 0 && str == 0) {
            d = 1;
        } else if (*f == 's' && d == 1 && str == 0) {
            str = 1;
        } else {
            return 0;
        }
    }
    return f != NULL && d == 1 && str == 1;
}

static void saveDone(int n)
{
    char body[UI_POPUP_TEXT];
    ui_settings_apply_language();
    if (n > 0) {
        const char *fmt = ui_str(UI_STR_MV_SAVED_FMT);
        if (!savedFmtOk(fmt)) {
            fmt = ui_str_in(UI_LANG_EN, UI_STR_MV_SAVED_FMT);
        }
        snprintf(body, sizeof(body), fmt, n, shortDir(modelpack_dump_dir()));
        ui_popup_push(body, "");
    } else {
        ui_popup_push(ui_str(UI_STR_MV_SAVED_NONE), "");
    }
    fprintf(stderr, "model_viewer: saved %d model files to %s\n", n, modelpack_dump_dir());
}
#endif

static void viewInput(void)
{
    int flags = pad[0].flags;
    if (s_chars) {
        /* the Characters page reads the pad, the left stick its rows
           (lt_analog2Pad): the camera only turns and zooms */
        const unsigned char ana[4] = {pad[0].ana[0], pad[0].ana[1], 128, 128};
        mv_cam_step(&s_cam, (unsigned)pad[0].now, ana);
        return;
    }
    mv_cam_step(&s_cam, (unsigned)pad[0].now, pad[0].ana);
    if (lt_fade_status() != 2 || current_layout_id != s_viewLayout) {
        return;
    }
    if (flags & PAD_BACK) {
        NEGATIVE_SE();
        setState(MV_LIST);
        lt_switch_layout(s_listLayout);
        return;
    }
#ifdef ICO_RD
    if ((flags & PAD_SELECT) && !s_saveWait && saveAvailable() && s_obj != NULL) {
        modelpack_dump_object_once(s_obj->dobj);
        s_saveWait = 1;
        POSITIVE_SE();
    }
#endif
    if (s_animCount == 0) {
        return;
    }
    if (flags & (PAD_L1 | PAD_UP)) {
        s_sel = (s_sel + s_animCount - 1) % s_animCount;
        CUR_SE();
    }
    if (flags & (PAD_R1 | PAD_DOWN)) {
        s_sel = (s_sel + 1) % s_animCount;
        CUR_SE();
    }
    if (flags & PAD_OK) {
        POSITIVE_SE();
        play();
    }
    if (flags & PAD_SQUARE) {
        s_loop = !s_loop;
        CUR_SE();
    }
}

static void viewTick(void)
{
    int total = 0, frame = 0;
    if (s_state == MV_VIEW) {
        /* the viewer's layout, or in Characters the Settings page */
        const int want = s_chars ? ui_settings_page_layout(UI_PAGE_CHARACTERS) : s_viewLayout;
        if (want >= 0 && current_layout_id != want && lt_fade_status() == 2) {
            lt_switch_layout(want);
        }
        viewInput();
#ifdef ICO_RD
        if (s_saveWait) {
            int n = modelpack_dump_object_status();
            if (n >= 0) {
                s_saveWait = 0;
                saveDone(n);
            }
        }
#endif
    }
    if (s_state != MV_VIEW && s_state != MV_LIST) {
        return;
    }
    enable_game_pause = 0;
    showShadow();
    if (s_animCount > 0) {
        frame = currentFrame(&total);
        int mot = ForMotionViewer_GetCurrentMotion(s_obj);
        if (s_loop && s_playing >= 0 &&
            (mot != s_playing || s_obj->dobj->ctrl.frameEnd != 0 || frame >= total)) {
            play();
            mot = ForMotionViewer_GetCurrentMotion(s_obj);
            frame = currentFrame(&total);
        }
        /* while it plays: once a second, while the frame moves */
        if (s_playing >= 0 && ico_host_main_ticks() - s_logTick >= LOG_EVERY_TICKS &&
            frame != s_logFrame) {
            s_logTick = ico_host_main_ticks();
            s_logFrame = frame;
            fprintf(stderr, "model_viewer: motion \"%s\" frame %d/%d\n", motionName(mot), frame,
                    total);
        }
        snprintf(s_ovAnim, sizeof(s_ovAnim), "%s: %s%s%s", ui_str(UI_STR_MV_ANIMATION),
                 motionName(mot), s_loop ? "  \xC2\xB7  " : "",
                 s_loop ? ui_str(UI_STR_MV_LOOP) : "");
        snprintf(s_ovFrame, sizeof(s_ovFrame), "%s %d / %d", ui_str(UI_STR_MV_FRAME), frame, total);
    } else {
        snprintf(s_ovAnim, sizeof(s_ovAnim), "%s", ui_str(UI_STR_MV_NO_ANIMATIONS));
        s_ovFrame[0] = '\0';
    }
    snprintf(s_ovName, sizeof(s_ovName), "%s", modelName(s_model));
    placeCamera();
    drawBackdrop();
}

void ico_mv_tick(void)
{
    static int hooked;
    if (!hooked) {
        hooked = 1;
        ui_settings_set_models_handler(ico_mv_models_enter);
        static const UiCharactersHost host = {ico_mv_characters_enter, ico_mv_characters_shown,
                                              ico_mv_characters_switch, ico_mv_characters_leave};
        ui_settings_set_characters_host(&host);
    }
    /* the Stage Setting tools' changes of this pass: the game's debug_Menu ran
       just before, and nothing of the game's runs between (stage_tool_keep.h) */
    ico_stage_tool_after();
    unsigned int now = ico_host_main_ticks();
    switch (s_state) {
    case MV_OFF:
        if (s_returnExtras) {
            /* back from Characters: Settings on Extras (its
               Characters row) once the title's menu is up and faded in
               (lt_switch_layout works only then) */
            if (stage_no == TITLE_STAGE && lt_fade_status() == 2 && ui_settings_title_decided() &&
                (current_layout_id == LAYOUT_TITLE_CONTINUE ||
                 current_layout_id == LAYOUT_TITLE_NEW)) {
                s_returnExtras = 0;
                const int to = ui_settings_reopen_page(UI_PAGE_EXTRAS);
                if (to >= 0) {
                    lt_switch_layout(to);
                }
            } else if (now - s_since > RETURN_TIMEOUT_TICKS) {
                s_returnExtras = 0;
                ui_settings_title_return(-1);
                fprintf(stderr,
                        "model_viewer: the title's menu did not come back; Settings not "
                        "reopened (stage %d, layout %d)\n",
                        stage_no, current_layout_id);
            }
        }
        return;
    case MV_LOADING:
        if (systemStatus[6] != 0 && !s_sawChange) {
            s_sawChange = 1;
#ifdef ICO_RD
            /* the stage being left is behind the fade: from here no world
               draw is kept until the model is found */
            rd_set_draw_filter(true, NULL, 0);
#endif
        }
        if (s_sawChange && systemStatus[6] == 0 &&
            stage_no == mv_model_stage(&mv_models[s_model])) {
            setup();
        } else if (now - s_since > LOAD_TIMEOUT_TICKS) {
            mvFailed("the stage did not load");
        }
        return;
    case MV_VIEW:
    case MV_LIST:
        if (stage_no != mv_model_stage(&mv_models[s_model]) || systemStatus[6] != 0) {
            /* a stage change the viewer did not ask for: its objects are
               gone; the host stage again starts it over, any other stage
               times out to the title */
            fprintf(stderr, "model_viewer: the stage changed under the viewer\n");
            putBackShadow();
#ifdef ICO_RD
            rd_set_draw_filter(true, NULL, 0);
#endif
            s_obj = NULL;
            s_objDl = NULL;
            freeAnims();
            s_sawChange = 1;
            setState(MV_LOADING);
            return;
        }
        viewTick();
        return;
    case MV_LEAVING:
        if (systemStatus[6] != 0) {
            s_sawChange = 1;
        }
        if (s_sawChange && systemStatus[6] == 0 && stage_no == TITLE_STAGE) {
            mvLetGo();
            fprintf(stderr, "model_viewer: the title is back\n");
        } else if (now - s_since > LEAVE_TIMEOUT_TICKS) {
            /* the title never came: the draw filter, the pause and the flag
               given back where the game stands */
            mvLetGo();
            fprintf(stderr, "model_viewer: failed: the title did not come back (stage %d)\n",
                    stage_no);
        }
        return;
    }
}
