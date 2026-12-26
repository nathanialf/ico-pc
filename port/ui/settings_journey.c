/*
 * port/ui/settings_journey.c
 *
 * The pause menu's journey lines (settings_journey.h): their rows, their
 * texts and their places, and the play time and area name they share with the
 * Save states page (settings_states.h).
 */
#include "settings_journey.h"

#include <stdio.h>
#include <string.h>

#include "ico_gamestate.h"
#include "layout_ext.h"
#include "menu_font.h" /* ui_measure_menu_text */
#include "menu_text.h"
#include "settings.h"
#include "settings_difficulty.h" /* the Difficulty line's text */
#include "settings_newgame.h"    /* UI__NOTE_SIZE */
#include "settings_states.h"     /* ui__settings_area_name, ui__settings_play_time */
#include "strings.h"
#include "ui_list.h"        /* ui_settings_add_row */
#include "../core/region.h" /* ico_region_cur: the running disc */

extern int systemStatus[12]; /* common/src/main.c: [0] 1 PAL 50 Hz, 0 60 Hz; [1] the frame step */
extern int stage_no;         /* common/src/main.c: the stage running, 1 the title */

static LtProperty *P(int index)
{
    return lt_ext_prop(index);
}

/* The journey's lines on the pause menu's right (ui__journey_show): a label and
   a value row per line (s_statBack: the panel they once had, no row now), after the Photo mode row in its
   layout; hidden by default */
enum {
    STAT_PLAY_TIME,
    STAT_DEATHS,
    STAT_CAPTURES,
    STAT_SAVES,
    STAT_ENEMIES,
    STAT_DIFFICULTY, /* the mode, "n / N" with a knock-down limit, Permadeath */
    STAT_AREA,
    STAT_LINES
};

static int s_statsBuilt;
static int s_statBack = -1;
static int s_statLabel[STAT_LINES], s_statValue[STAT_LINES];
/* the line under them: how the 3D scenes are drawn (ui_settings_set_scene_way_query) */
static int s_wayLabel = -1, s_wayValue = -1;
static int (*s_wayQuery)(void);

/* The pause menu's right side: a block that ends at x STATS_RIGHT, the
   menu's own left margin mirrored (the pause rows' letters start
   PAUSE_LETTERS_IN into their boxes at x 40), inside the 4:3 picture's free
   space right of the game's rows and between its two black bars (field
   lines 0 .. 35 and 200 .. 230), never wider than STATS_W (from x 300).
   Nothing is drawn behind it: the lines are the menus' own lettering with
   its outline (the port's full rim), the labels in the menus' dim tone (the
   colour at half, as a row the cursor is not on) and the values bright.
   The first line is centred on Options' word (ui__journey_show), then one line
   every STATS_PITCH field lines, the label left and the value right in a
   box as tall as the pitch (y units are half field lines); the play time,
   the area and the difficulty come first, then STATS_GROUP_GAP more and
   the counts.  The block is as
   wide as its widest line (ui__journey_show), so a label is never far from its
   value. */
#define STATS_X 300
#define STATS_RIGHT (640 - 40 - PAUSE_LETTERS_IN)
#define STATS_W (STATS_RIGHT - STATS_X)
#define STATS_OPTIONS_MID 5 /* the middle of Options' word under its row's top */
#define STATS_Y 49          /* with Options at field line 50 */
#define STATS_PITCH 12
#define STATS_GROUP_GAP 4
#define STATS_GAP 14 /* between a label and its value, at least */
#define STATS_W_MIN 120

static const int kStatLabel[STAT_LINES] = {
    UI_STR_STATS_PLAY_TIME, UI_STR_STATS_DEATHS, UI_STR_STATS_CAPTURES, UI_STR_STATS_SAVES,
    UI_STR_STATS_ENEMIES,   UI_STR_DIFF_LINE,    UI_STR_STATS_AREA};

/* the way's words, 0 where there is none to tell */
static int wayStr(void)
{
    switch (s_wayQuery != NULL ? s_wayQuery() : 0) {
    case 1:
        return UI_STR_STATS_WAY_UNTIMED;
    case 2: /* the quicker */
    case 4: /* no clear difference */
        return UI_STR_STATS_WAY_DIRECT;
    case 3:
        return UI_STR_STATS_WAY_STEPS;
    case 5:
        return UI_STR_STATS_WAY_NEVER;
    default:
        return 0;
    }
}

void ui_settings_set_scene_way_query(int (*fn)(void))
{
    s_wayQuery = fn;
}

static int addLine(int y, int label, int *l, int *v)
{
    *l = ui_settings_add_row(STATS_X, y, STATS_W, 2 * STATS_PITCH, 0, -1, label, label ? NULL : " ",
                             UI__NOTE_SIZE, UI_ALIGN_LEFT);
    *v = ui_settings_add_row(STATS_X, y, STATS_W, 2 * STATS_PITCH, 0, -1, 0, " ", UI__NOTE_SIZE,
                             UI_ALIGN_RIGHT);
    if (*l < 0 || *v < 0) {
        return 0;
    }
    P(*l)->defaultMask = P(*v)->defaultMask = 1;
    /* the menus' lettering with its outline (nothing behind the lines
       sets them off); the label in the dim tone */
    lt_ext_set_dim(*l, 1);
    return 1;
}

/* each line's label and value; returns the last row */
int ui__journey_build(void)
{
    s_statBack = -1;  /* no panel behind the lines */
    (void)s_statBack; /* kept: a state's layout names it */
    for (int i = 0; i < STAT_LINES; i++) {
        if (!addLine(STATS_Y + i * STATS_PITCH, kStatLabel[i], &s_statLabel[i], &s_statValue[i])) {
            return -1;
        }
        lt_ext_set_counter(s_statValue[i], i == STAT_PLAY_TIME);
    }
    if (!addLine(STATS_Y + STAT_LINES * STATS_PITCH, UI_STR_STATS_WAY, &s_wayLabel, &s_wayValue)) {
        return -1;
    }
    s_statsBuilt = 1;
    return s_wayValue;
}

/* The play time as the save screen shows it: layout_action.c playTime's
   frames over ((60 - s0 * 10) / s1) * s1, clamped to 99:59:59 */
void ui__settings_play_time(unsigned int frames, char *buf, size_t size)
{
    const int s1 = systemStatus[1] > 0 ? systemStatus[1] : 1;
    const int fps = ((60 - systemStatus[0] * 10) / s1) * s1;
    unsigned int h = 0, m = 0, sec = 0;
    if (fps > 0) {
        const unsigned int f = (unsigned int)fps;
        sec = (frames / f) % 60;
        m = (frames / (f * 60)) % 60;
        h = frames / (f * 3600);
    }
    if (h >= 100) {
        h = 99;
        m = 59;
        sec = 59;
    }
    snprintf(buf, size, "%02u:%02u:%02u", h, m, sec);
}

/* The couch's name the save screen shows for this stage
   (layout_action.c _la_set_preview_info: row stage + 134), where its sheet
   has one: the rows of stages 3 .. 38 (after row 172 the stage alone does
   not pick the row: two are chosen by the couch's own id, the switch in
   _la_set_preview_info, and from 176 they are the card slots' words);
   NULL elsewhere, so the line is left out (the stages' own names are
   developer labels, not for players) */
const char *ui__settings_area_name(int stage)
{
    /* the running disc's end stage (63, 61 on the Japanese and Korean discs) as the
       save screen maps it; stages 3 .. 38 are the same rows on every disc,
       and the menu text table's rows (the European disc's, stage + 134)
       name them in the port's text, in the port's language (these lines
       are the port's, not a sheet's) */
    if (stage == ico_region_cur()->stage_end) {
        stage = ico_region_cur()->area_name_end_as;
    }
    if (stage < 3 || stage > 38) {
        return NULL;
    }
    for (int i = 0; i < ui_menu_text_row_count; i++) {
        if (ui_menu_text_rows[i].row == stage + ico_region_info_pal.area_name_row_base) {
            return ui_str((UiStrId)ui_menu_text_items[ui_menu_text_rows[i].item].str);
        }
    }
    return NULL;
}

/* a line at y in the block (bx, bw), or hidden (vis 0) */
static void placeLine(int label, int value, int str, const char *text, int vis, int y, int bx,
                      int bw)
{
    LtProperty *l = P(label), *v = P(value);
    l->defaultMask = v->defaultMask = vis ? 0 : 1;
    lt_mask_property(label, vis ? 0 : 1);
    lt_mask_property(value, vis ? 0 : 1);
    if (!vis) {
        return;
    }
    /* the value at the right, whole; the label's box ends STATS_GAP
       before it, so a long label in another language is set smaller
       (layout_ext.c's fit) instead of running into the value */
    const float vw = text[0] ? ui_measure_menu_text(UI__NOTE_SIZE, text) : 0.0f;
    int lw = bw - (int)(vw + 0.999f) - (text[0] ? STATS_GAP : 0);
    lw = lw < bw / 3 ? bw / 3 : lw;
    l->dispY = v->dispY = y;
    l->dispX = v->dispX = bx;
    l->dispW = lw;
    v->dispW = bw;
    lt_ext_set_text(value, text[0] ? text : " ");
    if (str) {
        lt_ext_set_str(label, str);
    }
}

/* Shows the lines (show) or hides them, each pause frame: the layout code
   puts every row back to its defaultMask before the procs run, and the
   default follows the last frame's choice so the lines fade with the menu.
   Shown while a stage runs (not the title's stage 1) and photo mode is
   off; the visible lines are packed from the top, the area's only where
   the save screen names one. */
void ui__journey_show(int show)
{
    char text[STAT_LINES][96];
    int on[STAT_LINES];
    if (!s_statsBuilt) {
        return;
    }
    if (show) {
        ui_settings_apply_language();
        ui__settings_play_time(ico_gs_play_frames(), text[STAT_PLAY_TIME], sizeof(text[0]));
        snprintf(text[STAT_DEATHS], sizeof(text[0]), "%u", ico_gs_run_game_overs());
        snprintf(text[STAT_CAPTURES], sizeof(text[0]), "%u", ico_gs_run_captures());
        snprintf(text[STAT_SAVES], sizeof(text[0]), "%u", ico_gs_run_saves());
        snprintf(text[STAT_ENEMIES], sizeof(text[0]), "%u", ico_gs_run_enemies());
        for (int i = 0; i < STAT_LINES; i++) {
            on[i] = 1;
        }
        if (ico_gs_run_partial()) {
            /* an older save kept no count of these: hidden rather than
               counted from the load, until a New Game */
            on[STAT_SAVES] = on[STAT_ENEMIES] = 0;
        }
        /* the journey's difficulty has a line of its own */
        ui__diff_line_text(text[STAT_DIFFICULTY], sizeof(text[0]));
        const char *area = ui__settings_area_name(stage_no);
        on[STAT_AREA] = area != NULL;
        snprintf(text[STAT_AREA], sizeof(text[0]), "%s", area ? area : "");
    } else {
        memset(on, 0, sizeof(on));
    }
    /* the block's width: the widest line's label, gap and value, so the
       labels start near their values; the play time measured at its widest
       digits, so the block does not move as the clock runs */
    float wide = (float)STATS_W_MIN;
    for (int i = 0; show && i < STAT_LINES; i++) {
        if (!on[i]) {
            continue;
        }
        const char *val = i == STAT_PLAY_TIME ? "00:00:00" : text[i];
        const float lw =
            kStatLabel[i] ? ui_measure_menu_text(UI__NOTE_SIZE, ui_str(kStatLabel[i])) : 0;
        const float vw = val[0] ? ui_measure_menu_text(UI__NOTE_SIZE, val) : 0.0f;
        const float w = lw + vw + (val[0] ? STATS_GAP : 0);
        wide = w > wide ? w : wide;
    }
    const int wayId = show ? wayStr() : 0;
    const char *way = wayId ? ui_str((UiStrId)wayId) : "";
    if (wayId) {
        const float w = ui_measure_menu_text(UI__NOTE_SIZE, ui_str(UI_STR_STATS_WAY)) +
                        ui_measure_menu_text(UI__NOTE_SIZE, way) + STATS_GAP;
        wide = w > wide ? w : wide;
    }
    const int bw = wide >= (float)STATS_W ? STATS_W : (int)(wide + 0.999f);
    const int bx = STATS_RIGHT - bw;
    /* the first line centred on Options' word, wherever the disc's data
       puts its row (the word's rectangle on the sheet is 20 texels, 10
       field lines, tall) */
    const int top = texProperty[ico_region_cur()->row_pause_options].dispY + STATS_OPTIONS_MID -
                    STATS_PITCH / 2;
    /* the order shown: where the journey is, then what happened on it */
    const int kOrder[STAT_LINES] = {STAT_PLAY_TIME, STAT_AREA,  STAT_DIFFICULTY, STAT_DEATHS,
                                    STAT_CAPTURES,  STAT_SAVES, STAT_ENEMIES};
    int shown = 0;
    for (int k = 0; k < STAT_LINES; k++) {
        const int i = kOrder[k];
        placeLine(s_statLabel[i], s_statValue[i], kStatLabel[i], text[i], on[i],
                  top + shown * STATS_PITCH + (k >= 3 ? STATS_GROUP_GAP : 0), bx, bw);
        shown += on[i];
    }
    placeLine(s_wayLabel, s_wayValue, UI_STR_STATS_WAY, way, wayId != 0,
              top + shown * STATS_PITCH + 2 * STATS_GROUP_GAP, bx, bw);
}

void ui__journey_reset(void)
{
    s_statsBuilt = 0;
    s_statBack = -1;
    for (int i = 0; i < STAT_LINES; i++) {
        s_statLabel[i] = s_statValue[i] = -1;
    }
    s_wayLabel = s_wayValue = -1;
}
