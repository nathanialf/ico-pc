/*
 * port/game/debug_menu_gate.c
 *
 * The Debug menu's tools wait while an area loads (debug.c debug_Menu calls
 * ico_debug_tool_gate before each tick of the open tool).  Part of the
 * ico_debug_menu_live object beside debug_menu_live.c; a file of its own so
 * rd_debug_test links the real gate without DATA.DF's directory.
 *
 * Main calls debug_Menu every tick, a stage switch too: the stage manager
 * loads in its own threads (StageManager.c start_stage_Load_thread frees
 * the old area's objects, InitIcoMisc builds the new one's) while Main goes
 * on, as it did in the development build that called debug_Menu (main.c's
 * note), and on the PS2 a tool reading a freed or missing object read
 * garbage instead of stopping the game.  The game's own word for "the
 * area's objects are not there" is the lock its switch requests set
 * (stgmgrForceSwitch, stgmgrForceSwitchWithFade: graphics_ready, or
 * lock_execIcoMisc on the 2001 builds) and InitIcoMisc clears once the
 * objects are made; ExecIcoMisc and Main skip the stage's work while it is
 * set (icoMisc.c, main.c).  With it: systemStatus[6] (the stage change,
 * set by the switch and the game load, cleared at InitIcoMisc's end),
 * stageManagerFreeResourceFlag (the old area being freed) and mpegPlay (a
 * film between areas).
 *
 * While any is set the open tool is not run (the PS2's tools read the
 * missing objects: Target Object's camera target, Motion Viewer's object,
 * the boy's position): the menu draws a grey line instead, logged once a
 * wait.  A tool that ran before the switch began holds the old area's
 * objects (Target Object's target and its blink mask, Motion Viewer's
 * object and saved function, the Camera Editor's sets): once the area is
 * up it goes back to the menu's list without another tick, logged, and
 * opens on the new area's objects when chosen again.  A tool chosen while
 * the area loads opens once it is up.  Two rows run all the same: Debug
 * Mode (switches only) and LoadINFO (made to watch the loads).
 *
 * The Motion Viewer keeps more than an object across ticks: its menu level
 * and its orient list, a block of the partition every stage switch resets
 * (ios_partition_sugipon, StageManager.c stop_free_resources).  The new
 * area's object of the kind can stand where the old one did, so the viewer
 * cannot tell from the object: the gate's close is noted for it
 * (ico_debug_motion_viewer_area_changed) and it starts over at its next
 * tick (motionViewer.c motionViewerForgetGone).
 *
 * The lines carry Main's tick as the pass's end counts it (passTick: the
 * count moves at the pass's end, trace_host.c ico_host_main_tick, and the
 * lines written there carry the new one: the game journal's "stage: tick N
 * ... entered", the "stage_no A -> B" and "menu screen" lines).  A tool
 * opens in debug_Menu, before the pass's stage work, so its "opens" line
 * stands before the same pass's journal line and carries the same N.  The
 * remote's "pressed at Main tick N" is the pass after: its N is the count
 * during the pass.
 */
#include <stdio.h>
#include <string.h>

#include "typedef.h"
#include "main.h"         /* graphics_ready, lock_execIcoMisc, systemStatus, stage_no */
#include "StageManager.h" /* stageManagerFreeResourceFlag, mpegPlay */
#include "stage_tool_keep.h"

/* debug.c: a row's label on this disc */
const char *debug_MenuRowLabel(int row);
void debug_PrintfDummy(int x, int y, unsigned int col, const char *fmt, ...);

int ico_debug_area_ready(void);
int ico_debug_tool_gate(int row, int first);
int ico_debug_motion_viewer_area_changed(void);
unsigned int ico_host_main_ticks(void);

int ico_debug_area_ready(void)
{
    return PAL_AUG6JUN26(graphics_ready, lock_execIcoMisc) == 0 && systemStatus[6] == 0 &&
           stageManagerFreeResourceFlag == 0 && mpegPlay == 0;
}

/* the rows that run while an area loads */
static int runsWhileLoading(const char *label)
{
    return label != NULL && (strcmp(label, "Debug Mode") == 0 || strcmp(label, "LoadINFO") == 0);
}

/* this pass's number in the lines its end writes */
static unsigned int passTick(void)
{
    return ico_host_main_ticks() + 1u;
}

static int s_waiting;   /* the open tool is waiting for the area */
static int s_ran;       /* it had run before the wait began */
static int s_mvChanged; /* the Motion Viewer was closed across a switch */

int ico_debug_motion_viewer_area_changed(void)
{
    const int r = s_mvChanged;

    s_mvChanged = 0;
    return r;
}

/* 1 the tool waits, -1 it goes back to the list, 0 it runs this tick */
static int toolGate(const char *label, int first)
{
    if (label == NULL || runsWhileLoading(label)) {
        return 0;
    }
    if (!ico_debug_area_ready()) {
        if (!s_waiting) {
            s_waiting = 1;
            s_ran = first == 0;
            fprintf(stderr,
                    "debug: %s waits: an area is loading (stage %d, lock %d, change %d, freeing "
                    "%d, film %d) at Main tick %u\n",
                    label, stage_no, PAL_AUG6JUN26(graphics_ready, lock_execIcoMisc),
                    systemStatus[6], stageManagerFreeResourceFlag, mpegPlay, passTick());
        }
        debug_PrintfDummy(10, 40, 0x80808000u, "AREA LOADING: %s WAITS", label);
        return 1;
    }
    if (s_waiting) {
        s_waiting = 0;
        if (s_ran && first == 0) {
            fprintf(stderr,
                    "debug: %s: the area changed while it was open (stage %d now); back to the "
                    "menu's list at Main tick %u\n",
                    label, stage_no, passTick());
            if (strcmp(label, "Motion Viewer") == 0) {
                s_mvChanged = 1;
            }
            return -1;
        }
        fprintf(stderr, "debug: %s opens: the area is up (stage %d) at Main tick %u\n", label,
                stage_no, passTick());
    }
    return 0;
}

int ico_debug_tool_gate(int row, int first)
{
    const char *label = debug_MenuRowLabel(row);
    const int r = toolGate(label, first);

    if (r == 0 && label != NULL && strcmp(label, "Stage Setting") == 0) {
        /* the tool runs now: its own changes from here to the pass's
           ico_mv_tick (stage_tool_keep.h) */
        ico_stage_tool_before();
    }
    return r;
}

/* The Camera Editor's leave (camera-editor.c debug_CameraEditor).  The
   editor turns the hand camera on (CameraSetMode(1)) and the DebugFont
   switch (debug_font_flag 1, its list's lines) at every tick, and Triangle
   on its group list left both as they were: the picture stayed on the
   still hand camera with the camera's debug lines (HANDCAM, GOBJ, BLUR,
   FEED, LOD) until Select, so Ico walked out of a picture that did not
   follow him.  The camera mode and the switch from before the open are
   put back at the leave, logged.  An open is a tick with none at the Main
   tick before. */
int CameraGetMode(void);
void CameraSetMode(int mode);
extern int debug_font_flag;

void ico_debug_camera_editor_tick(void);
void ico_debug_camera_editor_left(void);

static int s_ceOpen;
static unsigned int s_ceTick;
static int s_ceMode, s_ceFont;

void ico_debug_camera_editor_tick(void)
{
    const unsigned int now = ico_host_main_ticks();

    if (!s_ceOpen || now - s_ceTick > 1u) {
        s_ceOpen = 1;
        s_ceMode = CameraGetMode();
        s_ceFont = debug_font_flag;
    }
    s_ceTick = now;
}

void ico_debug_camera_editor_left(void)
{
    if (!s_ceOpen) {
        return;
    }
    s_ceOpen = 0;
    fprintf(stderr,
            "debug: Camera Editor left: the camera mode back to %d (from %d), DebugFont back to "
            "%d\n",
            s_ceMode, CameraGetMode(), s_ceFont);
    CameraSetMode(s_ceMode);
    debug_font_flag = s_ceFont;
}
