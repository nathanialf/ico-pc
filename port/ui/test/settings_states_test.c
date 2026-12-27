/* settings_states_test.c: the Save states page, the pause menu's rows
 * (Photo mode, Save states, Achievements: their places with three, two and
 * one shown, End Game 16 lines lower with three and at least 22 under Back
 * with any (End Game 60 under Options, the North American data), offsets from the data's
 * own places; no Square prompt there) and the Continue screen's Square prompt (settings.c, "the
 * Save states page"), over the shared fixture (settings_fixture.h) with a
 * fake UiStatesHost, fake picture textures and a fake Continue screen; the
 * slot picture's box at its own shape (lt_ext_image_fit: 16:9, 4:3 and a
 * tall picture in the 72 x 54 tile, centred, none stretched); the page's shortcut
 * (ui_settings_states_key): in play it asks for Start and the page opens
 * once the pause menu is up (Back then returns to the menu's row), on the
 * pause menu it opens the page, a second
 * press on the page closes it into the game, a press the pause menu does not
 * take within 60 frames is dropped, and each ignore (no host, the title,
 * photo mode, no pause allowed, another screen) with its line.  CPU only;
 * the host's own work (files, memory, the pause picture) is
 * state_host_test's.  After a load (ui_settings_reapply_after_state_load,
 * every disc's run): the hold type and, on the disc with a language of its
 * own, the game's language the restore put back are this run's again, the
 * Debug menu closed when the state had developer mode on and this run has
 * it off; nothing when they already are this run's.  The status line's
 * every text in every language inside the screen on every disc
 * (testStatusFits), and every page's note on at most two lines with the
 * disc's lettering in force (testPageNotesFit). */
#include "settings_fixture.h"
#include "settings_pause_rows.h" /* ui__pause_end_dy */
#include "settings_states.h"     /* ui__settings_wrap_note */
#include "photo_mode.h"
#include "pointer.h"
#include "popup.h"
#include "ico_unused.h"
#include "ui_mouse.h"
#include "variants.h"

#include <time.h>

/* ---------------------------------------------------------- the fakes */

static UiStateSlotInfo s_slots[UI_STATES_SLOTS];
static int s_canSave;
static int s_listCalls, s_requests, s_reqAct, s_reqSlot, s_reqRet, s_reqRefusal;
/* the frame of the last listing and of the last request */
static int s_listFrame, s_reqFrame;
/* the textures: load numbers them from 100, destroy counts */
static int s_loads, s_destroys, s_lastDestroyed;
static char s_lastLoaded[260];

static void fakeList(UiStateSlotInfo out[UI_STATES_SLOTS])
{
    s_listCalls++;
    s_listFrame = frame_count;
    memcpy(out, s_slots, sizeof(s_slots));
}

static int fakeRequest(int action, int slot, int *refusal_str)
{
    s_requests++;
    s_reqFrame = frame_count;
    s_reqAct = action;
    s_reqSlot = slot;
    *refusal_str = s_reqRet != 0 ? s_reqRefusal : 0;
    return s_reqRet;
}

static int fakeCanSave(void)
{
    return s_canSave;
}

static unsigned int fakeLoad(const char *path, int *w, int *h)
{
    snprintf(s_lastLoaded, sizeof(s_lastLoaded), "%s", path);
    *w = 320;
    *h = 240;
    return 100u + (unsigned)s_loads++;
}

static void fakeDestroy(unsigned int tex)
{
    s_destroys++;
    s_lastDestroyed = (int)tex;
}

static int s_closed; /* the host told that the page closed */

static void fakeClosed(void)
{
    s_closed++;
}

static const UiStatesHost kHost = {fakeList, fakeRequest, fakeCanSave, fakeClosed};
static const UiStatesTexFuncs kTex = {fakeLoad, fakeDestroy};

/* slot 1 in use and loadable, 2 empty, 3 in use but from another version
   (with a picture), 4 in use and loadable (with a picture); 2023-11-14
   22:13:20 UTC, 1 h 2 min 5 s of play */
static void fillSlots(void)
{
    memset(s_slots, 0, sizeof(s_slots));
    s_slots[0].present = s_slots[0].loadable = 1;
    s_slots[0].saved_at = 1700000000LL;
    s_slots[1].present = 0;
    s_slots[2].present = 1;
    s_slots[2].loadable = 0;
    s_slots[2].refusal_str = UI_STR_STATES_REFUSED_BUILD;
    s_slots[2].saved_at = 1700000060LL;
    snprintf(s_slots[2].png_path, sizeof(s_slots[2].png_path), "slot3.png");
    s_slots[3].present = s_slots[3].loadable = 1;
    s_slots[3].saved_at = 1700000120LL;
    snprintf(s_slots[3].png_path, sizeof(s_slots[3].png_path), "slot4.png");
}

extern int systemStatus[12];

/* frames past ui_settings_states_key's 60 a press waits for the pause menu */
#define ST_KEY_WAIT 70

/* the play time as the card shows it for 1 h 2 min 5 s */
static unsigned playFrames(void)
{
    const int s1 = systemStatus[1] > 0 ? systemStatus[1] : 1;
    const int fps = ((60 - systemStatus[0] * 10) / s1) * s1;
    return (unsigned)fps * (3600u + 120u + 5u);
}

static void resetFakes(void)
{
    ui_popup_reset();
    fillSlots();
    for (int i = 0; i < UI_STATES_SLOTS; i++) {
        s_slots[i].play_frames = s_slots[i].present ? playFrames() : 0;
    }
    s_canSave = 1;
    s_listCalls = s_requests = s_reqAct = s_reqSlot = s_reqRet = s_reqRefusal = 0;
    s_listFrame = s_reqFrame = 0;
    s_loads = s_destroys = s_lastDestroyed = 0;
    s_closed = 0;
    s_lastLoaded[0] = '\0';
}

/* ------------------------------------------------------------ helpers */

static int s_errSaved = -1;

static void errCapture(void)
{
    char p[1100];
    path(p, sizeof(p), "settings_test_stderr.txt");
    fflush(stderr);
    s_errSaved = dup(2);
    FILE *f = freopen(p, "wb", stderr);
    (void)f;
}

static void errRelease(char *out, size_t n)
{
    char p[1100];
    path(p, sizeof(p), "settings_test_stderr.txt");
    fflush(stderr);
    dup2(s_errSaved, 2);
    close(s_errSaved);
    clearerr(stderr);
    out[0] = '\0';
    FILE *f = fopen(p, "rb");
    if (f) {
        size_t got = fread(out, 1, n - 1, f);
        out[got] = '\0';
        fclose(f);
    }
}

/* The Continue screen as the fixture plays it: the file select (19 on the
   European disc, la_mc_load_file_select; no rows of its own here) linked to
   the files' layout (14, la_mc_file_select) holding the ten files' item rows
   at their places (x 210 + 50 k, y 70 and 90).  The files' fake returns the
   file under the cursor on the confirm, as the game's does; the file
   select's fake records the item it is handed and its first ticks. */
static int s_lfItem = -2, s_lfFirsts;

static int fakeFileSelect(int first, int item)
{
    (void)first;
    (void)item;
    const int cur = texLayout[fxLayout(14)].curItem - ico_region_cur()->row_mc_item;
    return (pad[0].flags & lt_ext_confirm_button()) ? cur : -1;
}

static int fakeLoadFiles(int first, int item)
{
    s_lfFirsts += first != 0;
    s_lfItem = item;
    return -1;
}

static void fakeContinue(void)
{
    const int lf = fxLayout(19), mf = fxLayout(14), it = ico_region_cur()->row_mc_item;
    for (int i = 0; i < 10; i++) {
        setRow(it + i, -1, -1, i < 5 ? it + i + 5 : -1, i >= 5 ? it + i - 5 : -1, -1, -1,
               i < 5 ? 70 : 90);
        texProperty[it + i].dispX = 210 + 50 * (i % 5);
        texProperty[it + i].dispW = 20;
        texProperty[it + i].dispH = 30;
    }
    setLayout(mf, it, it + 10, it, -1);
    setLayout(lf, it + 10, it + 10, -1, mf);
    texLayout[mf].proc = fakeFileSelect;
    texLayout[lf].proc = fakeLoadFiles;
    s_mcFilesShown = 0;
    s_lfItem = -2;
    s_lfFirsts = 0;
}

/* the pause menu or the title built fresh, with or without the host (it is
   read when the menus are built) */
static void startMenus(int withHost, int stage)
{
    ui_settings_set_states_host(withHost ? &kHost : NULL);
    ui_settings_set_states_tex_funcs(&kTex);
    stage_no = stage;
    resetFakes();
    useConfig("version = 1\n");
    fakeTables();
    fakeContinue();
    lt_ext_reset();
    ui_settings_reset();
    memset(pad, 0, sizeof(pad));
    pad[0].ana[0] = pad[0].ana[1] = pad[0].ana[2] = pad[0].ana[3] = 128;
    NonLinearCameraMove = 2;
    ui_set_language(UI_LANG_EN);
    init_layout_texture(2);
    settle(fxLayout(54), 4);
}

static void toPause(void)
{
    lt_switch_layout(fxLayout(57));
    CHECK(settle(fxLayout(57), 40), "the pause menu");
}

/* the page opened from the pause menu's row */
static int pauseToStates(void)
{
    toPause();
    texLayout[fxLayout(57)].curItem = ui_settings_states_row();
    press(lt_ext_confirm_button());
    const int l = ui_settings_page_layout(UI_PAGE_STATES);
    CHECK(settle(l, 60), "the Save states page from the pause menu (%d)", current_layout_id);
    return l;
}

/* the Continue screen, its files shown (the card check done) */
static void toContinue(void)
{
    lt_switch_layout(fxLayout(19));
    CHECK(settle(fxLayout(19), 60), "the Continue screen (%d)", current_layout_id);
    s_mcFilesShown = 1;
    frame(0);
}

/* the page opened from the Continue screen: Square */
static int continueToStates(void)
{
    toContinue();
    press(LT_PAD_SQUARE);
    const int l = ui_settings_page_layout(UI_PAGE_STATES);
    CHECK(settle(l, 60), "the Save states page from the Continue screen (%d)", current_layout_id);
    return l;
}

static const char *txt(int row)
{
    return lt_ext_row_text(row);
}

static int cardRows(int slot, int out[8])
{
    const int n = ui_settings_states_card(slot, out);
    CHECK(n == 8, "slot %d: the card's rows (%d)", slot, n);
    return n == 8;
}

static int cursorOn(int statesL)
{
    return lt_ext_layout(statesL)->curItem;
}

static void moveTo(int statesL, int slot)
{
    int c[8];
    if (cardRows(slot, c)) {
        lt_ext_layout(statesL)->curItem = c[1];
        frame(0);
    }
}

static void idle(int frames)
{
    for (int i = 0; i < frames; i++) {
        frame(0);
    }
}

/* ------------------------------------------------------------- tests */

/* the pause menu's lower bar (the OK and Back glyphs) starts on this line on
   every disc; the journey's lines on its right from x 300 (settings_journey.c) */
#define PAUSE_BAR_Y 200
#define PAUSE_LINES_X 300

/* the port rows' places on the pause menu: rows {Photo mode, Save states,
   Achievements} (-1 for one not built or masked), Options at oy, Back and
   End Game at by and ey; the rows shown are at Options' height and letters,
   in that order, linked from Options to Back, the masked ones stepped over */
static void pausePlaces(const char *what, const int rows[3], int oy, int by, int ey)
{
    const int o = fxRow(294), b = fxRow(295), e = fxRow(296);
    const LtProperty *po = &texProperty[o], *pb = &texProperty[b], *pe = &texProperty[e];
    const int built[3] = {ui_settings_photo_row(), ui_settings_states_row(),
                          ui_settings_achievements_row()};
    int prev = o, k = 0;
    const int pitch = (rows[0] >= 0) + (rows[1] >= 0) + (rows[2] >= 0) >= 2 ? 16 : 20;
    CHECK(po->dispY == oy && pb->dispY == by && pe->dispY == ey,
          "%s: Options %d, Back %d, End Game %d (want %d, %d, %d)", what, po->dispY, pb->dispY,
          pe->dispY, oy, by, ey);
    for (int i = 0; i < 3; i++) {
        if (built[i] < 0) {
            continue;
        }
        const LtProperty *r = lt_ext_prop(built[i]);
        if (rows[i] < 0) {
            CHECK(r->defaultMask, "%s: row %d masked", what, i);
            continue;
        }
        k++;
        CHECK(!r->defaultMask && r->dispY == oy + k * pitch && r->dispH == po->dispH &&
                  r->dispX == po->dispX + 6 && r->dispX + r->dispW < PAUSE_LINES_X,
              "%s: row %d at %d (want %d), shown, Options' height and letters, ends at x %d", what,
              i, r->dispY, oy + k * pitch, r->dispX + r->dispW);
        CHECK(r->upItem == prev &&
                  (prev == o ? po->downItem : lt_ext_prop(prev)->downItem) == built[i],
              "%s: row %d after %d in the cursor's walk", what, i, prev);
        prev = built[i];
    }
    CHECK((prev == o ? po->downItem : lt_ext_prop(prev)->downItem) == b && pb->upItem == prev &&
              pb->downItem == e && pe->upItem == b,
          "%s: then Back (from %d) and End Game", what, prev);
    CHECK(pb->dispY + pb->dispH / 2 <= pe->dispY && pe->dispY + pe->dispH / 2 <= PAUSE_BAR_Y,
          "%s: Back (to line %d) above End Game (%d to %d), above the bar (%d)", what,
          pb->dispY + pb->dispH / 2, pe->dispY, pe->dispY + pe->dispH / 2, PAUSE_BAR_Y);
}

/* the pause menu's port rows: with a stage and the host, Options 50, Photo
   mode 66, Save states 82, Achievements 98, Back 114, End Game 136 (16
   under its place); two rows at 16 (End Game where the data has it); one
   at the game's 20; the menus' own check (pauseRowsOk) still accepts the
   tables when they are installed again with the rows moved; the places
   are offsets from the data's own (other places in the tables move them
   alike) */
static void testPauseRows(void)
{
    char log[512];
    const int o = fxRow(294), e = fxRow(296);

    startMenus(1, 11);
    const int st = ui_settings_states_row(), ph = ui_settings_photo_row();
    const int ac = ui_settings_achievements_row();
    const int mainL = ui_settings_page_layout(UI_PAGE_MAIN);
    CHECK(st >= LT_GAME_PROPERTY_COUNT && ph >= LT_GAME_PROPERTY_COUNT && st > ph && ac > st,
          "the rows: Photo mode %d, Save states %d, Achievements %d", ph, st, ac);
    CHECK(strcmp(txt(st), ui_str(UI_STR_STATES)) == 0 &&
              strcmp(txt(ac), ui_str(UI_STR_SECTION_ACHIEVEMENTS)) == 0,
          "their words \"%s\", \"%s\"", txt(st), txt(ac));
    CHECK(texProperty[o].right == mainL, "Options opens the menu: the rows were accepted");
    toPause();
    const int all[3] = {ph, st, ac};
    pausePlaces("three rows", all, 50, 114, 136);
    CHECK(lt_ext_prop(st)->right == ui_settings_page_layout(UI_PAGE_STATES) &&
              lt_ext_prop(ac)->right == ui_settings_page_layout(UI_PAGE_ACHIEVEMENTS),
          "the rows open the Save states and Achievements pages");
    CHECK(lt_ext_row_size(st) == UI_MENU_TEXT_SIZE && lt_ext_row_size(ac) == UI_MENU_TEXT_SIZE,
          "the rows at the game rows' size");
    /* lettered as Options, Back and End Game are (their halo on the sheet) */
    CHECK(lt_ext_rim_of(ph) == o && lt_ext_rim_of(st) == o && lt_ext_rim_of(ac) == o,
          "the rows lettered as Options (%d): %d %d %d", o, lt_ext_rim_of(ph), lt_ext_rim_of(st),
          lt_ext_rim_of(ac));

    /* the same tables installed again, the rows where they were left */
    errCapture();
    ui_settings_install();
    errRelease(log, sizeof(log));
    CHECK(strstr(log, "not the expected ones") == NULL && texProperty[o].right == mainL,
          "installed again over the moved rows: accepted (\"%s\")", log);
    frame(0);
    pausePlaces("three rows, installed again", all, 50, 114, 136);

    /* no stage: Photo mode out of the way, End Game back at its place */
    stage_no = 1;
    lt_switch_layout(fxLayout(54));
    settle(fxLayout(54), 20);
    toPause();
    const int noPhoto[3] = {-1, st, ac};
    pausePlaces("no stage", noPhoto, 50, 98, 120);

    /* no host: Photo mode and Achievements at 16 */
    startMenus(0, 11);
    toPause();
    CHECK(ui_settings_states_row() == -1, "no host: no Save states row");
    const int noHost[3] = {ui_settings_photo_row(), -1, ui_settings_achievements_row()};
    pausePlaces("no host", noHost, 50, 98, 120);
    /* and no stage: Achievements alone at the game's pitch */
    startMenus(0, 1);
    toPause();
    const int alone[3] = {-1, -1, ui_settings_achievements_row()};
    pausePlaces("no host, no stage", alone, 50, 90, 120);

    /* the data's places elsewhere (Options 46, End Game 124): the same
       offsets from them */
    startMenus(1, 11);
    texProperty[o].dispY = 46;
    texProperty[fxRow(295)].dispY = 66;
    texProperty[e].dispY = 124;
    lt_ext_reset();
    ui_settings_reset();
    ui_settings_install();
    toPause();
    const int all2[3] = {ui_settings_photo_row(), ui_settings_states_row(),
                         ui_settings_achievements_row()};
    pausePlaces("Options 46, End Game 124", all2, 46, 110, 140);
    CHECK(lt_ext_rim_of(all2[0]) == o && lt_ext_rim_of(all2[1]) == o && lt_ext_rim_of(all2[2]) == o,
          "built again: the rows lettered as Options");

    /* End Game 60 lines under Options in the data (the North American and
       2001 discs): with rows shown it stays 22 lines under Back, as on the
       European disc (three rows: 136; two: 120), and installing the moved
       tables again keeps its data place */
    startMenus(1, 11);
    texProperty[o].dispY = 50;
    texProperty[fxRow(295)].dispY = 70;
    texProperty[e].dispY = 110;
    lt_ext_reset();
    ui_settings_reset();
    ui_settings_install();
    toPause();
    const int all3[3] = {ui_settings_photo_row(), ui_settings_states_row(),
                         ui_settings_achievements_row()};
    pausePlaces("End Game 110", all3, 50, 114, 136);
    ui_settings_install();
    frame(0);
    pausePlaces("End Game 110, installed again", all3, 50, 114, 136);
    CHECK(ui__pause_end_dy() == 60, "End Game's data place kept: %d under Options",
          ui__pause_end_dy());
    stage_no = 1;
    lt_switch_layout(fxLayout(54));
    settle(fxLayout(54), 20);
    toPause();
    const int noPhoto3[3] = {-1, all3[1], all3[2]};
    pausePlaces("End Game 110, no stage", noPhoto3, 50, 98, 120);
}

/* Extras: nine rows from both entries, host or not, none of them Save states */
static void testExtrasRows(void)
{
    for (int title = 0; title < 2; title++) {
        for (int host = 0; host < 2; host++) {
            startMenus(host, 11);
            int labels[24];
            if (title) {
                const int t = fxLayout(13);
                lt_switch_layout(t);
                settle(t, 60);
                press(0x4000);
                press(lt_ext_confirm_button());
            } else {
                pauseToMain();
            }
            const int ml = ui_settings_page_layout(UI_PAGE_MAIN);
            CHECK(settle(ml, 60), "title %d: the menu", title);
            openPage(ml, -1, UI_PAGE_EXTRAS);
            const int n = ui_settings_page_rows(UI_PAGE_EXTRAS, labels, NULL, NULL, 24);
            CHECK(n == 12, "title %d, host %d: %d Extras rows", title, host, n);
            for (int i = 0; i < n; i++) {
                CHECK(strcmp(txt(labels[i]), ui_str(UI_STR_STATES)) != 0 &&
                          lt_ext_prop(labels[i])->right != ui_settings_page_layout(UI_PAGE_STATES),
                      "title %d, host %d: Extras row %d is no Save states link", title, host, i);
            }
        }
    }
}

/* the mouse: one Main tick as main.c runs it (the pointer's tick, then the
   layouts), the pointer on the middle of row j of a 640 x 480 view */
static void mouseFrame(void)
{
    pad[0].flags = pad[0].now = 0;
    ui_mouse_tick();
    frame(pad[0].flags);
}

static void pointAt(int j)
{
    const LtProperty *e = lt_ext_prop(j);
    const float gx = (float)e->dispX + (float)(e->dispW ? e->dispW : e->texW) * 0.5f;
    const float gy = 2.0f * (float)e->dispY + (float)(e->dispH ? e->dispH : e->texH) * 0.5f;
    ico_pointer_move(gx / 640.0f, (gy - 2.0f) / 448.0f);
}

/* The Continue screen's prompt: with the host, a layout with no cursor
   between the file select and the files' layout, Square and "Save states"
   under the frame of the file picture, shown once the files are; the
   files' confirm reaches the file select unchanged through it; Square (or a
   click on the prompt) opens the page with Load and Delete only, Back
   returns to the Continue screen, which starts again (reads the card).
   Without the host nothing of it, the item handed on as before. */
static void testContinue(void)
{
    char log[512];
    const int lf = fxLayout(19), mf = fxLayout(14), it = ico_region_cur()->row_mc_item;
    const int conf = lt_ext_confirm_button();

    /* no host: the file select links the files, the item as it was */
    startMenus(0, 1);
    CHECK(ui_settings_states_prompt_layout() == -1 && texLayout[lf].link == mf,
          "no host: no prompt, the file select links %d (want %d)", texLayout[lf].link, mf);
    toContinue();
    texLayout[mf].curItem = it + 3;
    frame(conf);
    CHECK(s_lfItem == 3, "no host: the confirm on file 4 reaches the file select as 3 (%d)",
          s_lfItem);
    frame(LT_PAD_SQUARE);
    frame(0);
    CHECK(current_layout_id == lf, "no host: Square does nothing (%d)", current_layout_id);

    /* the host: the prompt's layout in the chain */
    startMenus(1, 1);
    s_canSave = 0; /* the host's answer on the title */
    const int pl = ui_settings_states_prompt_layout();
    CHECK(pl >= LT_GAME_LAYOUT_COUNT, "the prompt's layout (%d)", pl);
    if (pl < 0) {
        return;
    }
    const LtProp *pp = lt_ext_layout(pl);
    CHECK(texLayout[lf].link == pl && pp->link == mf && pp->curItem == -1 && pp->defaultItem == -1,
          "the file select links the prompt (%d), the prompt the files (%d), no cursor",
          texLayout[lf].link, pp->link);
    CHECK(pp->last - pp->first == 2 && lt_ext_is_glyph_row(lt_ext_prop(pp->first)) &&
              strcmp(txt(pp->first + 1), ui_str(UI_STR_STATES)) == 0,
          "the prompt: a glyph and \"%s\"", txt(pp->first + 1));
    const int glyph = pp->first, words = pp->first + 1;
    int uv[4];
    lt_ext_glyph_source(LT_GLYPH_SQUARE, uv);
    CHECK(lt_ext_prop(glyph)->texU == uv[0] && lt_ext_prop(glyph)->texV == uv[1] &&
              lt_ext_prop(glyph)->texW == uv[2] && lt_ext_prop(glyph)->texH == uv[3],
          "the glyph is Square's (the disc's own rectangle)");
    CHECK(lt_ext_pointer_role(glyph) == LT_POINTER_SQUARE &&
              lt_ext_pointer_role(words) == LT_POINTER_SQUARE,
          "both rows: a click is Square");
    /* installed again: the chain kept, not doubled */
    errCapture();
    ui_settings_install();
    errRelease(log, sizeof(log));
    CHECK(texLayout[lf].link == pl && pp->link == mf && strstr(log, "no Save states") == NULL,
          "installed again: the same chain (\"%s\")", log);

    /* hidden until the card check shows the files */
    lt_switch_layout(lf);
    CHECK(settle(lf, 60), "the Continue screen");
    CHECK(lt_ext_prop(words)->masked && lt_ext_prop(glyph)->masked,
          "the prompt hidden before the files show");
    frame(LT_PAD_SQUARE);
    frame(0);
    CHECK(current_layout_id == lf, "Square before the files show: nothing (%d)", current_layout_id);
    s_mcFilesShown = 1;
    frame(0);
    const LtProperty *pw = lt_ext_prop(words), *pg = lt_ext_prop(glyph);
    CHECK(!pw->masked && !pg->masked, "the prompt shown with the files");
    /* its place: under the file picture's frame (to line 180 on the
       European disc, 169 on the others), above the OK / Back bar (200),
       across the middle */
    CHECK(pw->dispY == 183 && pw->dispY + pw->dispH / 2 <= 200 && pg->dispY > 180 &&
              pg->dispY + pg->dispH / 2 <= 200,
          "the prompt's lines: words %d..%d, glyph %d..%d", pw->dispY, pw->dispY + pw->dispH / 2,
          pg->dispY, pg->dispY + pg->dispH / 2);
    CHECK(pg->dispX + pg->dispW <= pw->dispX && pg->dispX > 100 && pw->dispX + pw->dispW < 540 &&
              abs((pg->dispX + pw->dispX + pw->dispW) / 2 - 320) <= 4,
          "Square left of the words, the pair centred (%d .. %d)", pg->dispX,
          pw->dispX + pw->dispW);

    /* the files' confirm reaches the file select unchanged through the prompt */
    texLayout[mf].curItem = it + 7;
    frame(conf);
    CHECK(s_lfItem == 7, "the confirm on file 8 reaches the file select as 7 (%d)", s_lfItem);
    frame(0);
    CHECK(s_lfItem == -1, "no confirm: -1 handed on (%d)", s_lfItem);
    /* Square with the confirm: the file's, not the page */
    frame(conf | LT_PAD_SQUARE);
    frame(0);
    CHECK(current_layout_id == lf, "Square with the confirm: no page (%d)", current_layout_id);

    /* Square opens the page */
    const int sl = ui_settings_page_layout(UI_PAGE_STATES);
    const int leaves = s_leaves, firsts = s_lfFirsts;
    errCapture();
    frame(LT_PAD_SQUARE);
    errRelease(log, sizeof(log));
    CHECK(s_leaves == leaves + 1 && strstr(log, "opened from the Continue screen") != NULL,
          "Square: the file select left (%d), logged (\"%s\")", s_leaves - leaves, log);
    CHECK(settle(sl, 60), "Square opens the page (%d)", current_layout_id);
    CHECK(s_leaves >= leaves + 2, "the page's first tick clears the file select's filter again");
    int c[4][8];
    memset(c, 0xFF, sizeof(c)); /* -1 rows if the page is missing: no cursor on garbage */
    for (int i = 0; i < UI_STATES_SLOTS; i++) {
        cardRows(i, c[i]);
    }
    CHECK(strcmp(txt(c[0][2]), ui_str(UI_STR_STATES_ACT_LOAD)) == 0 &&
              strcmp(txt(c[1][2]), " ") == 0,
          "from Continue: slot 1 \"%s\", the empty slot \"%s\" (no Save)", txt(c[0][2]),
          txt(c[1][2]));
    lt_ext_layout(sl)->curItem = c[0][1];
    press(LT_PAD_RIGHT);
    CHECK(strcmp(txt(c[0][2]), ui_str(UI_STR_STATES_ACT_DELETE)) == 0,
          "Right: \"%s\" (Load, Delete only)", txt(c[0][2]));
    press(LT_PAD_RIGHT);
    CHECK(strcmp(txt(c[0][2]), ui_str(UI_STR_STATES_ACT_LOAD)) == 0, "Right again: \"%s\"",
          txt(c[0][2]));
    {
        const char *hint = ui_str(UI_STR_STATES_TITLE_HINT), *line = txt(c[0][7]);
        const size_t n = strcspn(line, "\n");
        CHECK(n > 0 && strncmp(line, hint, n) == 0, "the title's line: \"%s\"", line);
    }
    CHECK(ui_settings_covers_title() == 1, "the page covers the title (the logo down)");

    /* Back: the Continue screen again, from its first tick */
    errCapture();
    press(LT_PAD_TRIANGLE);
    errRelease(log, sizeof(log));
    CHECK(settle(lf, 60), "Back returns to the Continue screen (%d)", current_layout_id);
    CHECK(s_lfFirsts == firsts + 1 && strstr(log, "back to the Continue screen") != NULL,
          "the file select starts again (%d first ticks), logged (\"%s\")", s_lfFirsts - firsts,
          log);
    CHECK(texLayout[lf].link == pl && pp->link == mf && texLayout[mf].curItem == it,
          "the chain as it was, the files' cursor on its default (%d)", texLayout[mf].curItem);
    CHECK(s_destroys == 2, "the pictures released (%d)", s_destroys);
    texLayout[mf].curItem = it + 2;
    frame(conf);
    CHECK(s_lfItem == 2, "after Back: the confirm on file 3 reaches the file select (%d)",
          s_lfItem);
    frame(0);

    /* a click on the prompt is Square */
    ui_mouse_reset();
    ui_mouse_set_view(640, 480, 0, 0, 640, 480);
    pointAt(words);
    mouseFrame();
    ico_pointer_button(1);
    ico_pointer_button(0);
    mouseFrame();
    CHECK(settle(sl, 60), "a click on the prompt opens the page (%d)", current_layout_id);
    press(LT_PAD_TRIANGLE);
    CHECK(settle(lf, 60), "Back again");
    ui_mouse_set_view(0, 0, 0, 0, 0, 0);

    /* a load from the page: the pause menu's row, as from the pause menu */
    continueToStates();
    ui_settings_sync_after_state_load();
    idle(3);
    CHECK(current_layout_id == fxLayout(57) || settle(fxLayout(57), 60),
          "a load from the Continue screen's page closes it to the pause menu (%d)",
          current_layout_id);
}

/* the four cards from the fake host: texts, geometry, pictures */
static void testCards(void)
{
    setEnv("TZ", "UTC");
    tzset();
    startMenus(1, 11);
    const int sl = pauseToStates();
    int c[4][8];
    for (int i = 0; i < UI_STATES_SLOTS; i++) {
        cardRows(i, c[i]);
    }
    CHECK(s_listCalls >= 1, "the page listed the slots when it opened (%d)", s_listCalls);
    CHECK(lt_ext_layout(sl)->curItem == c[0][1], "the cursor on slot 1");
    char want[64], time5[16];
    snprintf(time5, sizeof(time5), "01:02:05");
    for (int i = 0; i < UI_STATES_SLOTS; i++) {
        snprintf(want, sizeof(want), "Slot %d", i + 1);
        CHECK(strcmp(txt(c[i][1]), want) == 0, "slot %d: label \"%s\"", i + 1, txt(c[i][1]));
    }
    CHECK(strstr(txt(c[0][5]), time5) != NULL && strcmp(txt(c[0][6]), "2023-11-14 22:13") == 0,
          "slot 1: \"%s\" and \"%s\"", txt(c[0][5]), txt(c[0][6]));
    CHECK(strcmp(txt(c[1][5]), "Empty") == 0 && strcmp(txt(c[1][6]), " ") == 0,
          "slot 2 empty: \"%s\", \"%s\"", txt(c[1][5]), txt(c[1][6]));
    CHECK(strstr(txt(c[2][5]), time5) != NULL && strcmp(txt(c[2][6]), "2023-11-14 22:14") == 0,
          "slot 3: \"%s\" and \"%s\"", txt(c[2][5]), txt(c[2][6]));
    CHECK(lt_ext_row_dim(c[2][5]) == 1 && lt_ext_row_dim(c[2][6]) == 1 &&
              lt_ext_row_dim(c[0][5]) == 0 && lt_ext_row_dim(c[3][5]) == 0,
          "only the slot that cannot load is greyed");

    /* geometry: 41 apart from 36, each card's rows inside it, all inside the
       226 lines, the status line under the last card */
    const LtProp *lay = lt_ext_layout(sl);
    for (int i = 0; i < UI_STATES_SLOTS; i++) {
        const int y = 36 + 41 * i;
        const LtProperty *im = lt_ext_prop(c[i][0]);
        CHECK(im->dispX == 40 && im->dispW == 72 && im->dispH == 54 && im->dispY == y,
              "slot %d: picture box %d,%d %dx%d", i + 1, im->dispX, im->dispY, im->dispW,
              im->dispH);
        CHECK(lt_ext_prop(c[i][1])->dispY == y && lt_ext_prop(c[i][5])->dispY == y + 13 &&
                  lt_ext_prop(c[i][6])->dispY == y + 22,
              "slot %d: label %d, texts %d and %d", i + 1, lt_ext_prop(c[i][1])->dispY,
              lt_ext_prop(c[i][5])->dispY, lt_ext_prop(c[i][6])->dispY);
        CHECK(lt_ext_prop(c[i][1])->selectable && !lt_ext_prop(c[i][5])->selectable &&
                  !lt_ext_prop(c[i][6])->selectable,
              "slot %d: only the label is a stop", i + 1);
        CHECK(lt_ext_pointer_role(c[i][0]) == LT_POINTER_NONE &&
                  lt_ext_pointer_role(c[i][5]) == LT_POINTER_NONE &&
                  lt_ext_pointer_role(c[i][3]) == LT_POINTER_LEFT &&
                  lt_ext_pointer_role(c[i][4]) == LT_POINTER_RIGHT &&
                  lt_ext_pointer_role(c[i][2]) == LT_POINTER_STEP,
              "slot %d: the pointer's roles", i + 1);
    }
    for (int r = lay->first; r < lay->last; r++) {
        const LtProperty *p = lt_ext_prop(r);
        CHECK(p->dispY >= 0 && p->dispY + p->dispH / 2 <= 226, "row %d inside the window (%d..%d)",
              r, p->dispY, p->dispY + p->dispH / 2);
    }
    CHECK(lt_ext_prop(c[3][6])->dispY + lt_ext_prop(c[3][6])->dispH / 2 <=
              lt_ext_prop(c[0][7])->dispY,
          "the status line is under the last card's date");

    /* the pictures: slots 3 and 4 have one, made at the sizes the host gave */
    int w, h;
    CHECK(s_loads == 2, "two pictures loaded when the page opened (%d)", s_loads);
    CHECK(lt_ext_row_image(c[0][0], &w, &h) == 0 && lt_ext_row_image(c[1][0], &w, &h) == 0,
          "the slots without a picture draw nothing");
    const unsigned t3 = lt_ext_row_image(c[2][0], &w, &h);
    CHECK(t3 >= 100 && w == 320 && h == 240, "slot 3: texture %u at %dx%d", t3, w, h);
    const unsigned t4 = lt_ext_row_image(c[3][0], &w, &h);
    CHECK(t4 >= 100 && t4 != t3 && w == 320 && h == 240, "slot 4: texture %u at %dx%d", t4, w, h);

    /* the listing is read again a few times a second: an unchanged picture
       is not loaded again, a new file replaces the old texture, a written-again
       picture (the same file, a new time) is loaded again, an emptied slot
       drops it */
    const int calls = s_listCalls;
    idle(80);
    CHECK(s_listCalls > calls && s_loads == 2 && s_destroys == 0,
          "listed again (%d calls), nothing reloaded (%d loads, %d destroys)", s_listCalls - calls,
          s_loads, s_destroys);
    snprintf(s_slots[3].png_path, sizeof(s_slots[3].png_path), "slot4b.png");
    idle(40);
    CHECK(s_loads == 3 && s_destroys == 1 && s_lastDestroyed == (int)t4 &&
              strcmp(s_lastLoaded, "slot4b.png") == 0,
          "a new file: loaded (%d), the old texture destroyed (%d, %d)", s_loads, s_destroys,
          s_lastDestroyed);
    s_slots[3].saved_at += 5;
    idle(40);
    CHECK(s_loads == 4 && s_destroys == 2, "written again: loaded again (%d, %d)", s_loads,
          s_destroys);
    s_slots[2].present = 0;
    idle(40);
    CHECK(lt_ext_row_image(c[2][0], &w, &h) == 0 && s_destroys == 3 &&
              strcmp(txt(c[2][5]), "Empty") == 0,
          "an emptied slot: no picture (%d destroys), \"%s\"", s_destroys, txt(c[2][5]));

    /* Back: every picture released, the rows empty, the host told once */
    CHECK(s_closed == 0, "the page open: not closed (%d)", s_closed);
    press(0x10);
    CHECK(settle(fxLayout(57), 60), "Back to the pause menu");
    CHECK(s_destroys == 4 && lt_ext_row_image(c[3][0], &w, &h) == 0,
          "closing the page released the last picture (%d destroys)", s_destroys);
    idle(5);
    CHECK(s_closed == 1, "Back: the host told once (%d)", s_closed);
}

/* the actions: Save, Load, Delete stepped by Left and Right, the hidden ones */
static void testActions(void)
{
    startMenus(1, 11);
    const int sl = pauseToStates();
    int c[4][8];
    for (int i = 0; i < UI_STATES_SLOTS; i++) {
        cardRows(i, c[i]);
    }
    /* a slot in use: all three, Save first; the arrows show */
    CHECK(strcmp(txt(c[0][2]), "Save") == 0 && lt_ext_prop(c[0][3])->masked == 0 &&
              lt_ext_prop(c[0][4])->masked == 0,
          "slot 1: \"%s\", arrows shown", txt(c[0][2]));
    press(0x2000);
    CHECK(strcmp(txt(c[0][2]), "Load") == 0, "Right: \"%s\"", txt(c[0][2]));
    press(0x2000);
    CHECK(strcmp(txt(c[0][2]), "Delete") == 0, "Right: \"%s\"", txt(c[0][2]));
    press(0x2000);
    CHECK(strcmp(txt(c[0][2]), "Save") == 0, "Right wraps: \"%s\"", txt(c[0][2]));
    press(0x8000);
    CHECK(strcmp(txt(c[0][2]), "Delete") == 0, "Left wraps: \"%s\"", txt(c[0][2]));
    /* the choice is the slot's own */
    press(0x4000);
    CHECK(cursorOn(sl) == c[1][1], "Down: slot 2");
    CHECK(strcmp(txt(c[0][2]), "Delete") == 0, "slot 1 keeps its choice");
    /* an empty slot: Save alone, no arrows, Left and Right do nothing */
    CHECK(strcmp(txt(c[1][2]), "Save") == 0 && lt_ext_prop(c[1][3])->masked == 1 &&
              lt_ext_prop(c[1][4])->masked == 1,
          "slot 2 empty: \"%s\", no arrows", txt(c[1][2]));
    press(0x2000);
    CHECK(strcmp(txt(c[1][2]), "Save") == 0, "Right on a single action does nothing");
    /* the cursor loops: Up from slot 1 is slot 4 */
    moveTo(sl, 0);
    press(0x1000);
    CHECK(cursorOn(sl) == c[3][1], "Up from slot 1: slot 4");
    press(0x4000);
    CHECK(cursorOn(sl) == c[0][1], "Down from slot 4: slot 1");

    /* saves not allowed (the title; the pause menu at a moment the host
       refuses): Save is gone from every slot */
    moveTo(sl, 0);
    press(0x2000); /* slot 1 from Delete round to Save */
    CHECK(strcmp(txt(c[0][2]), "Save") == 0, "slot 1 back on Save: \"%s\"", txt(c[0][2]));
    s_canSave = 0;
    idle(2);
    CHECK(strcmp(txt(c[0][2]), "Load") == 0 && strcmp(txt(c[1][2]), " ") == 0 &&
              strcmp(txt(c[3][2]), "Load") == 0,
          "no saves: \"%s\", \"%s\", \"%s\"", txt(c[0][2]), txt(c[1][2]), txt(c[3][2]));
    CHECK(lt_ext_prop(c[0][3])->masked == 0 && lt_ext_prop(c[1][3])->masked == 1,
          "no saves: slot 1 steps Load and Delete, the empty slot has no arrows");
    press(0x2000);
    CHECK(strcmp(txt(c[0][2]), "Delete") == 0, "Right: \"%s\"", txt(c[0][2]));
    press(0x2000);
    CHECK(strcmp(txt(c[0][2]), "Load") == 0, "Right wraps past Save: \"%s\"", txt(c[0][2]));
    /* Cross on an empty slot with nothing to do: a refusal sound, no request */
    moveTo(sl, 1);
    const int neg = s_sounds[2];
    press(lt_ext_confirm_button());
    CHECK(s_requests == 0 && s_sounds[2] > neg, "Cross on an empty slot: nothing asked (%d)",
          s_requests);
    s_canSave = 1;

    /* the Quick save shortcut replaced slot 1's state: a fourth action, with
       its note, asked at once (it can be put back the same way); slot 4 has
       none */
    s_slots[0].replaced = 1;
    moveTo(sl, 0);
    idle(40);
    for (int k = 0; k < 4 && strcmp(txt(c[0][2]), "Bring back") != 0; k++) {
        press(0x2000);
    }
    CHECK(strcmp(txt(c[0][2]), "Bring back") == 0, "slot 1: \"%s\"", txt(c[0][2]));
    const int asked = s_requests;
    press(lt_ext_confirm_button());
    CHECK(s_requests == asked + 1 && s_reqAct == UI_STATES_ACT_BACK && s_reqSlot == 1,
          "Bring back: asked at once (%d, action %d, slot %d)", s_requests - asked, s_reqAct,
          s_reqSlot);
    moveTo(sl, 3);
    for (int k = 0; k < 4; k++) {
        CHECK(strcmp(txt(c[3][2]), "Bring back") != 0, "slot 4 offers none");
        press(0x2000);
    }
}

/* Load asks at once; Save over a slot in use and Delete ask twice within
   two seconds; Save on an empty slot at once; refused requests show a popup */
static void testConfirm(void)
{
    const int conf = lt_ext_confirm_button();
    startMenus(1, 11);
    const int sl = pauseToStates();
    int c[4][8];
    for (int i = 0; i < UI_STATES_SLOTS; i++) {
        cardRows(i, c[i]);
    }
    /* Load */
    moveTo(sl, 0);
    press(0x2000);
    press(conf);
    CHECK(s_requests == 1 && s_reqAct == UI_STATES_ACT_LOAD && s_reqSlot == 1,
          "Load: asked at once (%d: %d, slot %d)", s_requests, s_reqAct, s_reqSlot);
    /* Save over slot 1: the first Cross only asks to press again */
    press(0x8000); /* back to Save */
    CHECK(strcmp(txt(c[0][2]), "Save") == 0, "on Save: \"%s\"", txt(c[0][2]));
    s_requests = 0;
    press(conf);
    CHECK(s_requests == 0 && strstr(txt(c[0][7]), "Press again to save") != NULL,
          "Save over a state: not yet (%d), the line says \"%s\"", s_requests, txt(c[0][7]));
    press(conf);
    CHECK(s_requests == 1 && s_reqAct == UI_STATES_ACT_SAVE && s_reqSlot == 1,
          "the second Cross saves (%d: %d, slot %d)", s_requests, s_reqAct, s_reqSlot);
    CHECK(strstr(txt(c[0][7]), "Press again") == NULL, "the line is the note again");
    /* too late: the third press arms again */
    s_requests = 0;
    press(conf);
    idle(130);
    press(conf);
    CHECK(s_requests == 0, "a second Cross after two seconds only arms again (%d)", s_requests);
    /* the cursor leaving cancels */
    press(0x4000);
    press(0x1000);
    press(conf);
    CHECK(s_requests == 0, "a Cross after the cursor left only arms (%d)", s_requests);
    press(conf);
    CHECK(s_requests == 1, "and the next one saves (%d)", s_requests);
    /* Left or Right between the presses cancels too */
    s_requests = 0;
    press(conf);
    press(0x2000);
    press(0x8000);
    press(conf);
    CHECK(s_requests == 0, "a step between the presses cancels (%d)", s_requests);
    idle(130);
    /* Delete */
    press(0x8000);
    CHECK(strcmp(txt(c[0][2]), "Delete") == 0, "on Delete: \"%s\"", txt(c[0][2]));
    s_requests = 0;
    press(conf);
    CHECK(s_requests == 0 && strstr(txt(c[0][7]), "Press again to delete") != NULL,
          "Delete: the line says \"%s\"", txt(c[0][7]));
    press(conf);
    CHECK(s_requests == 1 && s_reqAct == UI_STATES_ACT_DELETE && s_reqSlot == 1,
          "the second Cross deletes (%d: %d, slot %d)", s_requests, s_reqAct, s_reqSlot);
    /* Save on an empty slot: at once */
    moveTo(sl, 1);
    s_requests = 0;
    press(conf);
    CHECK(s_requests == 1 && s_reqAct == UI_STATES_ACT_SAVE && s_reqSlot == 2,
          "Save on an empty slot: asked at once (%d: %d, slot %d)", s_requests, s_reqAct,
          s_reqSlot);
    /* accepted: the listing is read again at the next tick (inside press,
       which runs two more frames after the one that asked) */
    CHECK(s_listFrame == s_reqFrame + 1,
          "an accepted request lists again at once (asked at frame %d, listed at %d)", s_reqFrame,
          s_listFrame);
    /* refused at once: the host's reason in a popup */
    s_reqRet = -1;
    s_reqRefusal = UI_STR_STATES_PAUSE_FIRST;
    ui_popup_reset();
    const int neg = s_sounds[2];
    press(conf);
    CHECK(ui_popup_active() && s_sounds[2] > neg, "a refusal: a popup and the refusal sound");
}

/* in a test room of Extras > Unused content (ico_unused_active): Save and
   Load are refused before the host with the plain popup and one line each */
static void testTestRoom(void)
{
    char log[2048];
    const int conf = lt_ext_confirm_button();
    startMenus(1, 11);
    const int sl = pauseToStates();
    ico_unused_set_running(ICO_UNUSED_ARENA);
    /* Save on the empty slot 2 */
    moveTo(sl, 1);
    s_requests = 0;
    ui_popup_reset();
    const int neg = s_sounds[2];
    errCapture();
    press(conf);
    errRelease(log, sizeof(log));
    CHECK(s_requests == 0 && ui_popup_active() && s_sounds[2] > neg,
          "a test room: Save refused before the host (%d asked), a popup, the refusal sound",
          s_requests);
    CHECK(strstr(log, "unused: save state refused in a test room") != NULL,
          "a test room: the line (\"%s\")", log);
    /* Load on slot 1: refused the same way */
    moveTo(sl, 0);
    press(0x2000); /* Save -> Load */
    s_requests = 0;
    ui_popup_reset();
    const int negLoad = s_sounds[2];
    errCapture();
    press(conf);
    errRelease(log, sizeof(log));
    CHECK(s_requests == 0 && ui_popup_active() && s_sounds[2] > negLoad,
          "a test room: Load refused before the host (%d asked), a popup, the refusal sound",
          s_requests);
    CHECK(strstr(log, "unused: save state load refused in a test room (slot 1)") != NULL,
          "a test room: the load's line (\"%s\")", log);
    ico_unused_set_running(-1);
    /* out of the room: Load on slot 1 is asked again (the popup gone
       first, so the press reaches the card) */
    ui_popup_reset();
    s_requests = 0;
    press(conf);
    CHECK(s_requests == 1 && s_reqAct == UI_STATES_ACT_LOAD && s_reqSlot == 1,
          "out of the room: Load asked (%d: %d, slot %d)", s_requests, s_reqAct, s_reqSlot);
    /* out of the room: Save on slot 2 is asked again */
    moveTo(sl, 1);
    s_requests = 0;
    press(conf);
    CHECK(s_requests == 1 && s_reqAct == UI_STATES_ACT_SAVE, "out of the room: Save asked (%d)",
          s_requests);
    CHECK(strcmp(ui_str(UI_STR_STATES_REFUSED_UNUSED), "Not in a test room") == 0,
          "the refusal's words");
}

/* the title: no Save, the hint under the cards; Back to Extras */
static void testTitle(void)
{
    startMenus(1, 11);
    s_canSave = 0;
    const int sl = continueToStates();
    int c[4][8];
    for (int i = 0; i < UI_STATES_SLOTS; i++) {
        cardRows(i, c[i]);
    }
    CHECK(strcmp(txt(c[0][2]), "Load") == 0 && strcmp(txt(c[1][2]), " ") == 0,
          "the title: slot 1 \"%s\", empty slot \"%s\"", txt(c[0][2]), txt(c[1][2]));
    CHECK(strstr(txt(c[0][7]), "Saving is done from the pause menu") != NULL,
          "the title: the line says \"%s\"", txt(c[0][7]));
    /* the cursor on a slot that cannot load: why */
    moveTo(sl, 2);
    idle(2);
    CHECK(strstr(txt(c[0][7]), "Saved by another version of the game") != NULL,
          "slot 3: the line says \"%s\"", txt(c[0][7]));
    moveTo(sl, 3);
    idle(2);
    CHECK(strstr(txt(c[0][7]), "Saving is done") != NULL, "slot 4: the hint again");
    /* Load from the title is asked as from the pause menu */
    press(lt_ext_confirm_button());
    CHECK(s_requests == 1 && s_reqAct == UI_STATES_ACT_LOAD && s_reqSlot == 4,
          "the title loads slot 4 (%d: %d, %d)", s_requests, s_reqAct, s_reqSlot);
    press(0x10);
    CHECK(settle(fxLayout(19), 60), "Back to the Continue screen");
    CHECK(s_destroys == 2, "the pictures released (%d)", s_destroys);
    /* the pause menu's wording of the same line */
    startMenus(1, 11);
    pauseToStates();
    int c2[8];
    cardRows(0, c2);
    CHECK(strstr(txt(c2[7]), "A state belongs to this disc") != NULL,
          "the pause menu: the line says \"%s\"", txt(c2[7]));
}

/* The status line's every text in every language, as its row letters it
   (issue 257: at y 205 the note's second line, "the action.", was under the
   screen's last line in English at 4:3): the page's note from the pause
   menu and from the title, the second press asked for Save and for Delete,
   every line the host gives a slot (main_host.c states_list:
   UI_STR_STATES_CKPT_ROW and state_refusal_str's), and a Permadeath
   journey's.  Each is the whole text on at most two lines, the row is the
   other pages' note row (y 196), the last line's descenders end at least
   three field lines above the screen's last (LT_EXT_SCREEN_BOTTOM: where
   a note row's two lines end in the tallest lettering, the Korean), the
   capitals start at least six lines under the last card's date, and the
   cards stand under the header.  On every disc (the lettering's geometry is
   the disc's sheet's). */
#define ST_NOTE_ROW_Y 196
#define ST_BOTTOM_MARGIN 3.0f
#define ST_DATE_GAP 6.0f

static void stripBlanks(const char *in, char *out, size_t size)
{
    size_t n = 0;
    for (; *in && n + 1 < size; in++) {
        if (*in != ' ' && *in != '\n') {
            out[n++] = *in;
        }
    }
    out[n] = '\0';
}

static int s_fitChecked;

/* want: the text the line should be (NULL: not compared) */
static void statusFits(const char *lang, const char *what, const int c[8], int lastDate,
                       const char *want)
{
    char a[400], b[400];
    float top = 0.0f, bottom = 0.0f, dateBottom = 0.0f;
    const int n = lt_ext_row_text_lines(c[7], &top, &bottom);
    (void)lt_ext_row_text_lines(lastDate, NULL, &dateBottom);
    s_fitChecked++;
    CHECK(n >= 1 && n <= 2, "%s %s: the status line on one or two lines (%d: \"%s\")", lang, what,
          n, txt(c[7]));
    CHECK(bottom <= (float)LT_EXT_SCREEN_BOTTOM - ST_BOTTOM_MARGIN,
          "%s %s: the status line ends on line %.1f, inside the screen (to %d less %.0f): \"%s\"",
          lang, what, (double)bottom, LT_EXT_SCREEN_BOTTOM, (double)ST_BOTTOM_MARGIN, txt(c[7]));
    CHECK(top >= dateBottom + ST_DATE_GAP,
          "%s %s: the status line's capitals from line %.1f, the last date to %.1f", lang, what,
          (double)top, (double)dateBottom);
    CHECK(ui_measure_menu_text(lt_ext_row_size(c[7]), txt(c[7])) <= (float)lt_ext_prop(c[7])->dispW,
          "%s %s: the status line inside its row's width", lang, what);
    if (want != NULL) {
        stripBlanks(txt(c[7]), a, sizeof(a));
        stripBlanks(want, b, sizeof(b));
        CHECK(strcmp(a, b) == 0, "%s %s: the line is the whole text (\"%s\", want \"%s\")", lang,
              what, txt(c[7]), want);
    }
}

/* "Quick save" on slot 1's card and no other: on its last line, after the date
   or alone with the slot empty, at its full size, inside the screen, not a
   stop, never greyed */
static void quickSave(const char *ln, const char *what, int sl, int c[4][8])
{
    const char *word = ui_str(UI_STR_REMAP_QUICK_SAVE);
    int row = -1, n = 0;

    for (int r = lt_ext_layout(sl)->first; r < lt_ext_layout(sl)->last; r++) {
        if (strcmp(txt(r), word) == 0) {
            row = r;
            n++;
        }
    }
    CHECK(n == 1, "%s %s: \"%s\" once on the page (%d)", ln, what, word, n);
    if (n != 1) {
        return;
    }
    const LtProperty *p = lt_ext_prop(row), *l = lt_ext_prop(c[0][6]);
    const char *date = txt(c[0][6]);
    const int none = strcmp(date, " ") == 0;
    const float dateEnd = (float)l->dispX + (none ? 0.0f : lt_ext_row_width_of(c[0][6], date));
    const float end = (float)p->dispX + ui_measure_menu_text(lt_ext_row_size(row), word);
    CHECK(none == !s_slots[0].present, "%s %s: the date \"%s\"", ln, what, date);
    CHECK(!p->masked && p->dispY == l->dispY && p->dispH == l->dispH,
          "%s %s: shown on slot 1's last line (%d, want %d)", ln, what, p->dispY, l->dispY);
    CHECK((none ? p->dispX == l->dispX : (float)p->dispX >= dateEnd + 12.0f) &&
              end <= (float)(p->dispX + p->dispW) && end <= 604.0f,
          "%s %s: from %d (the date to %.1f) to %.1f", ln, what, p->dispX, (double)dateEnd,
          (double)end);
}

static void testStatusFits(void)
{
    static const char *const kLang[UI_LANG_TABLES] = {
        "en", "fr", "de", "it", "es", "ja", "ko", "zh", "ru-bobttz", "ru-cobra838", "pt-br"};
    /* the lines the host gives a slot */
    static const int kSlotLines[] = {
        UI_STR_STATES_CKPT_ROW,      UI_STR_STATES_OFF,           UI_STR_STATES_PAUSE_FIRST,
        UI_STR_STATES_EMPTY,         UI_STR_STATES_REFUSED_BUILD, UI_STR_STATES_REFUSED_DISC,
        UI_STR_STATES_REFUSED_CHECK, UI_STR_STATES_SAVE_FAILED,   UI_STR_DIFF_STATES_LOCKED,
        UI_STR_STATES_REFUSED_BUSY,
    };
    const int conf = lt_ext_confirm_button();
    char what[64], want[400];
    setEnv("TZ", "UTC");
    tzset();
    s_fitChecked = 0;
    for (int lang = 0; lang < UI_LANG_TABLES; lang++) {
        const char *ln = kLang[lang];
        int c[4][8];
        /* from the pause menu */
        startMenus(1, 11);
        ico_opt_set_ui_language(lang); /* [ui] language: the menus set it each tick */
        int sl = pauseToStates();
        for (int i = 0; i < UI_STATES_SLOTS; i++) {
            cardRows(i, c[i]);
        }
        CHECK((int)ui_get_language() == lang, "%s: the menus are in the language (%d)", ln,
              (int)ui_get_language());
        const int was = s_slots[0].present;
        s_slots[0].present = 0;
        idle(40);
        quickSave(ln, "slot 1 empty", sl, c);
        s_slots[0].present = 1;
        idle(40);
        quickSave(ln, "slot 1 in use", sl, c);
        s_slots[0].present = was;
        const int date = c[3][6];
        const LtProperty *st = lt_ext_prop(c[0][7]);
        CHECK(st->dispY == ST_NOTE_ROW_Y && st->dispH == 30,
              "%s: the status line is a note row (y %d, %d high)", ln, st->dispY, st->dispH);
        /* the cards: the first one's capitals and picture under the header's
           letters, each card's date above the next card */
        float headBottom = 0.0f, top = 0.0f, bottom = 0.0f;
        int header = -1;
        for (int r = lt_ext_layout(sl)->first; r < c[0][0]; r++) {
            if (lt_ext_row_text_lines(r, NULL, &bottom) > 0) {
                header = r;
                headBottom = bottom;
            }
        }
        (void)lt_ext_row_text_lines(c[0][1], &top, NULL);
        CHECK(header >= 0 && top >= headBottom + 4.0f &&
                  (float)lt_ext_prop(c[0][0])->dispY >= headBottom + 4.0f,
              "%s: slot 1 (capitals from %.1f, picture from %d) under the header (to %.1f)", ln,
              (double)top, lt_ext_prop(c[0][0])->dispY, (double)headBottom);
        for (int i = 0; i + 1 < UI_STATES_SLOTS; i++) {
            s_slots[i].present = s_slots[i].loadable = 1;
            s_slots[i].saved_at = 1700000000LL;
        }
        idle(40);
        for (int i = 0; i + 1 < UI_STATES_SLOTS; i++) {
            (void)lt_ext_row_text_lines(c[i][6], NULL, &bottom);
            (void)lt_ext_row_text_lines(c[i + 1][1], &top, NULL);
            CHECK(bottom > 0.0f && top >= bottom + 4.0f &&
                      lt_ext_prop(c[i][0])->dispY + lt_ext_prop(c[i][0])->dispH / 2 <
                          lt_ext_prop(c[i + 1][0])->dispY,
                  "%s: slot %d (date to %.1f) above slot %d (capitals from %.1f)", ln, i + 1,
                  (double)bottom, i + 2, (double)top);
        }
        moveTo(sl, 3);
        idle(2);
        statusFits(ln, "the note", c[0], date, ui_str(UI_STR_STATES_NOTE));
        /* the second press: Save over slot 4, then Delete */
        press(conf);
        snprintf(what, sizeof(what), "press again (%s)", txt(c[3][2]));
        CHECK(strcmp(txt(c[3][2]), ui_str(UI_STR_STATES_ACT_SAVE)) == 0 &&
                  strcmp(txt(c[0][7]), ui_str(UI_STR_STATES_NOTE)) != 0,
              "%s: Save asks for a second press (\"%s\")", ln, txt(c[0][7]));
        statusFits(ln, what, c[0], date, NULL);
        press(0x2000);
        press(0x2000);
        press(conf);
        snprintf(what, sizeof(what), "press again (%s)", txt(c[3][2]));
        CHECK(strcmp(txt(c[3][2]), ui_str(UI_STR_STATES_ACT_DELETE)) == 0 &&
                  strcmp(txt(c[0][7]), ui_str(UI_STR_STATES_NOTE)) != 0,
              "%s: Delete asks for a second press (\"%s\")", ln, txt(c[0][7]));
        statusFits(ln, what, c[0], date, NULL);
        press(0x8000);
        CHECK(s_requests == 0, "%s: nothing was asked of the host (%d)", ln, s_requests);
        /* a slot's own line */
        for (unsigned k = 0; k < sizeof(kSlotLines) / sizeof(kSlotLines[0]); k++) {
            s_slots[3].loadable = kSlotLines[k] == UI_STR_STATES_CKPT_ROW;
            s_slots[3].refusal_str = kSlotLines[k];
            idle(40);
            snprintf(what, sizeof(what), "slot line %d", kSlotLines[k]);
            const char *src = ui_str((UiStrId)kSlotLines[k]);
            statusFits(ln, what, c[0], date, strstr(src, "%s") == NULL ? src : NULL);
        }
        s_slots[3].loadable = 1;
        s_slots[3].refusal_str = 0;
        /* the fourth action's note */
        s_slots[3].replaced = 1;
        idle(40);
        for (int k = 0; k < 4 && strcmp(txt(c[3][2]), ui_str(UI_STR_STATES_ACT_BACK)) != 0; k++) {
            press(0x2000);
        }
        statusFits(ln, "Bring back", c[0], date, ui_str(UI_STR_STATES_ACT_BACK_NOTE));
        s_slots[3].replaced = 0;
        idle(40);
        /* a Permadeath journey's */
        ico_difficulty_reset();
        ico_difficulty_set_row(ICO_DIFF_PERMADEATH, 1);
        idle(2);
        statusFits(ln, "Permadeath", c[0], date, ui_str(UI_STR_DIFF_STATES_SAVE_LOCKED));
        ico_difficulty_reset();
        /* from the title */
        startMenus(1, 11);
        ico_opt_set_ui_language(lang); /* [ui] language: the menus set it each tick */
        s_canSave = 0;
        sl = continueToStates();
        for (int i = 0; i < UI_STATES_SLOTS; i++) {
            cardRows(i, c[i]);
        }
        moveTo(sl, 3);
        idle(2);
        quickSave(ln, "the title", sl, c);
        statusFits(ln, "the title's hint", c[0], c[3][6], ui_str(UI_STR_STATES_TITLE_HINT));
        snprintf(want, sizeof(want), "%s", ui_str(UI_STR_STATES_REFUSED_BUILD));
        moveTo(sl, 2);
        idle(2);
        statusFits(ln, "the title, slot 3", c[0], c[3][6], want);
    }
    ico_opt_set_ui_language(-1);
    ui_set_language(UI_LANG_EN);
    CHECK(s_fitChecked == UI_LANG_TABLES * 17, "every status text was measured (%d)", s_fitChecked);
}

/* Every page's note on this disc in every language, wrapped as its row
   letters it with the menus up (the disc's sheet geometry in force, which a
   measure without the menus does not have): at most two lines, a third
   would be under the screen's last line as the Save states page's was.
   The demo's own note on the Shadows row took three in French and German,
   and 53 notes of the Japanese, Korean and Chinese text on the Asian disc
   while its lettering's gap was a fixed number of texels at every size
   (menu_font.c geoGap). */
static void testPageNotesFit(void)
{
    static const char *const kLang[UI_LANG_TABLES] = {
        "en", "fr", "de", "it", "es", "ja", "ko", "zh", "ru-bobttz", "ru-cobra838", "pt-br"};
    int checked = 0;
    for (int lang = 0; lang < UI_LANG_TABLES; lang++) {
        startMenus(1, 11);
        ico_opt_set_ui_language(lang);
        toPause();
        idle(2);
        CHECK((int)ui_get_language() == lang, "%s: the menus are in the language", kLang[lang]);
        for (int pg = 0; pg < UI_PAGE_COUNT; pg++) {
            for (int i = 0; i < 40; i++) {
                const int str = ui_settings_page_note_str((UiSettingsPage)pg, i);
                char buf[256];
                if (str < 0) {
                    continue;
                }
                ui_settings_wrap_note(str, buf, sizeof(buf));
                const char *nl = strchr(buf, '\n');
                const int more = nl != NULL && strchr(nl + 1, '\n') != NULL;
                checked++;
                CHECK(!more, "%s page %d note %d: at most two lines (%s)", kLang[lang], pg, str,
                      buf);
            }
        }
    }
    ico_opt_set_ui_language(-1);
    ui_set_language(UI_LANG_EN);
    CHECK(checked >= UI_LANG_TABLES * 10, "the notes were found (%d)", checked);
}

/* The notes a page writes into its note row at run time, which
   testPageNotesFit does not see (the New Game screen's, the Achievements
   list's lines, the backup rows', the graphics countdown, the texture
   export, the graphics driver and the touch editor), in every language with
   the disc's lettering in force: at most two lines as the table has them
   (a number or a name put in is no longer than its mark by more than a few
   letters).  The graphics driver's note after a loss is longer in every
   language and stands higher (settings.c noteRoom, settings_adapter's
   testDriverLossNote). */
static void testLiveNotesFit(void)
{
    static const int kNotes[] = {
        UI_STR_DIFF_EASY_NOTE,
        UI_STR_DIFF_NORMAL_NOTE,
        UI_STR_DIFF_HARD_NOTE,
        UI_STR_DIFF_CUSTOM_NOTE,
        UI_STR_DIFF_CUSTOMIZE_NOTE,
        UI_STR_DIFF_LOCKED_NOTE,
        UI_STR_DIFF_NO_SHADOWS_NOTE,
        UI_STR_MIRROR_SCREEN,
        UI_STR_NEWGAME_PLUS_SCREEN,
        UI_STR_RA_SIGN_IN_NOTE,
        UI_STR_RA_UNAVAILABLE,
        UI_STR_RA_GAME_NONE,
        UI_STR_RA_GAME_LOADING,
        UI_STR_RA_GAME_READY,
        UI_STR_RA_GAME_UNKNOWN,
        UI_STR_RA_GAME_FAILED,
        UI_STR_RA_ACH_NOT_CHECKED_NOTE,
        UI_STR_ACH_NOT_ON_DISC,
        UI_STR_ACH_FROM_ACCOUNT,
        UI_STR_BACKUP_CHOOSING,
        UI_STR_BACKUP_PROGRESS,
        UI_STR_BACKUP_NOTE,
        UI_STR_RESTORE_CHOOSING,
        UI_STR_RESTORE_PROGRESS,
        UI_STR_RESTORE_READING,
        UI_STR_RESTORE_ASK_NOTE,
        UI_STR_RESTORE_NOTE,
        UI_STR_GRAPHICS_API_SOFT_NOTE,
        UI_STR_GRAPHICS_KEEP_ASK,
        UI_STR_GRAPHICS_KEEP_WAIT,
        UI_STR_EXPORT_TEXTURES_PROGRESS,
        UI_STR_EXPORT_TEXTURES_NOTE,
        UI_STR_GPU_DRIVER_NOTE,
        UI_STR_GPU_DRIVER_FAILED,
        UI_STR_TOUCH_EDIT_NOTE,
        UI_STR_TOUCH_EDIT_LOCKED,
    };
    static const char *const kLang[UI_LANG_TABLES] = {
        "en", "fr", "de", "it", "es", "ja", "ko", "zh", "ru-bobttz", "ru-cobra838", "pt-br"};
    for (int lang = 0; lang < UI_LANG_TABLES; lang++) {
        startMenus(1, 11);
        ico_opt_set_ui_language(lang);
        toPause();
        idle(2);
        for (unsigned k = 0; k < sizeof(kNotes) / sizeof(kNotes[0]); k++) {
            char buf[512];
            ui__settings_wrap_note(ui_str((UiStrId)kNotes[k]), 580.0f, buf, sizeof(buf));
            const char *nl = strchr(buf, '\n');
            CHECK(nl == NULL || strchr(nl + 1, '\n') == NULL,
                  "%s live note %d: at most two lines (%s)", kLang[lang], kNotes[k], buf);
        }
    }
    ico_opt_set_ui_language(-1);
    ui_set_language(UI_LANG_EN);
}

/* Back from the pause menu's row returns to it with the cursor on the row;
   a state loaded under the page closes it on the same row */
static void testBackAndLoad(void)
{
    startMenus(1, 11);
    pauseToStates();
    press(0x10);
    CHECK(settle(fxLayout(57), 60), "Triangle: the pause menu");
    CHECK(texLayout[fxLayout(57)].curItem == ui_settings_states_row(),
          "the cursor on the Save states row (%d, want %d)", texLayout[fxLayout(57)].curItem,
          ui_settings_states_row());
    /* a load while the page is up */
    int w, h;
    int c[8];
    const int sl = pauseToStates();
    cardRows(3, c);
    CHECK(lt_ext_row_image(c[0], &w, &h) != 0, "the picture is up");
    const int told = s_closed;
    ui_settings_sync_after_state_load();
    const int sounds = s_sounds[2];
    idle(3);
    CHECK(current_layout_id == fxLayout(57) || settle(fxLayout(57), 60),
          "the page closes after a load (%d, was %d)", current_layout_id, sl);
    CHECK(s_closed == told + 1, "a load: the host told once (%d)", s_closed - told);
    CHECK(texLayout[fxLayout(57)].curItem == ui_settings_states_row() &&
              lt_ext_row_image(c[0], &w, &h) == 0 && s_sounds[2] == sounds,
          "the pause menu on the Save states row, the picture released, no sound");
    /* a load that left the game on the pause menu: the cursor moves there */
    toPause();
    texLayout[fxLayout(57)].curItem = fxRow(294);
    ui_settings_sync_after_state_load();
    CHECK(texLayout[fxLayout(57)].curItem == ui_settings_states_row(),
          "sync on the pause menu: the cursor on the row (%d)", texLayout[fxLayout(57)].curItem);
}

/* the slot's picture keeps its shape in the tile (x 40..112, y units
   80..134 for a card at field line 40): a 16:9 picture as wide as the box
   and centred down, a 4:3 one too (the tile is a little narrower than
   4:3 on screen), a tall one as tall as the box and centred across; the
   page's tiles are that box */
static void testPictureBox(void)
{
    const float in[4] = {40.0f, 80.0f, 112.0f, 134.0f};
    float out[4];
    const float yx = 15.0f / 14.0f; /* font.h UI_X_PER_Y */

    lt_ext_image_fit(in, 960, 540, out);
    const float h169 = 72.0f / (16.0f / 9.0f) / yx;
    CHECK(out[0] == 40.0f && out[2] == 112.0f && fabsf((out[3] - out[1]) - h169) < 0.01f &&
              fabsf((out[1] - 80.0f) - (134.0f - out[3])) < 0.01f,
          "16:9: %g,%g..%g,%g (height %g)", out[0], out[1], out[2], out[3], h169);
    CHECK(fabsf((out[2] - out[0]) / ((out[3] - out[1]) * yx) - 16.0f / 9.0f) < 0.001f,
          "16:9: the shape kept on screen");
    lt_ext_image_fit(in, 960, 720, out);
    CHECK(out[0] == 40.0f && out[2] == 112.0f && out[3] - out[1] < 54.0f &&
              fabsf((out[2] - out[0]) / ((out[3] - out[1]) * yx) - 4.0f / 3.0f) < 0.001f,
          "4:3: %g,%g..%g,%g", out[0], out[1], out[2], out[3]);
    lt_ext_image_fit(in, 540, 720, out);
    CHECK(out[1] == 80.0f && out[3] == 134.0f && out[2] - out[0] < 72.0f &&
              fabsf((out[0] - 40.0f) - (112.0f - out[2])) < 0.01f &&
              fabsf((out[2] - out[0]) / (54.0f * yx) - 0.75f) < 0.001f,
          "3:4: %g,%g..%g,%g", out[0], out[1], out[2], out[3]);
    lt_ext_image_fit(in, 0, 540, out);
    CHECK(memcmp(in, out, sizeof(in)) == 0, "no size: the box");

    startMenus(1, 11);
    pauseToStates();
    int c[8];
    if (cardRows(0, c)) {
        const LtProperty *im = lt_ext_prop(c[0]);
        CHECK(im->dispX == (int)in[0] && im->dispW == (int)(in[2] - in[0]) && im->dispH == 54,
              "the tile is that box (%d, %dx%d)", im->dispX, im->dispW, im->dispH);
    }
}

/* the Save states page shortcut's line of the last call, captured */
static int keyPress(int startOpensPause, char *log, size_t n)
{
    errCapture();
    const int r = ui_settings_states_key(startOpensPause);
    errRelease(log, n);
    return r;
}

static void testStatesKey(void)
{
    char log[1024];
    const int pause = fxLayout(57), play = fxLayout(54);

    /* no host: nothing */
    startMenus(0, 11);
    CHECK(keyPress(1, log, sizeof(log)) == 0 &&
              strstr(log, "shortcut: Save states page ignored: save states are off") != NULL,
          "no host: ignored (\"%s\")", log);
    /* the title: nothing (Square on the Continue screen opens the page) */
    startMenus(1, 1);
    toPause();
    CHECK(keyPress(0, log, sizeof(log)) == 0 && strstr(log, "ignored: on the title") != NULL,
          "the title: ignored (\"%s\")", log);
    idle(5);
    CHECK(current_layout_id == pause, "the title: nothing opened (%d)", current_layout_id);

    /* in play: Start asked for; the page once the pause menu is up */
    startMenus(1, 11);
    const int sl = ui_settings_page_layout(UI_PAGE_STATES);
    CHECK(current_layout_id == play, "in play (%d)", current_layout_id);
    CHECK(keyPress(1, log, sizeof(log)) == 1 && strstr(log, "Start pressed") != NULL,
          "in play: Start asked for (\"%s\")", log);
    const int sounds = s_sounds[1];
    lt_switch_layout(pause); /* what the window's Start does through la_game_loop */
    errCapture();
    const int opened = settle(sl, 80);
    errRelease(log, sizeof(log));
    CHECK(opened && strstr(log, "shortcut: Save states page opened") != NULL,
          "in play: the page after the pause menu (%d; \"%s\")", current_layout_id, log);
    CHECK(s_sounds[1] > sounds, "the page opens with the confirm sound");
    /* Back as from the row: the pause menu, the cursor on the row */
    press(lt_ext_back_buttons());
    CHECK(settle(pause, 60) && texLayout[pause].curItem == ui_settings_states_row(),
          "Back: the pause menu on the Save states row (%d, %d)", current_layout_id,
          texLayout[pause].curItem);

    /* on the pause menu: the page; again on the page: the game */
    CHECK(keyPress(0, log, sizeof(log)) == 0 && strstr(log, "ignored") == NULL,
          "the pause menu: no Start, nothing ignored (\"%s\")", log);
    CHECK(settle(sl, 60), "the pause menu: the page (%d)", current_layout_id);
    const int resumes = s_resumes, told = s_closed;
    CHECK(keyPress(0, log, sizeof(log)) == 0, "the page: no Start");
    errCapture();
    const int closed = settle(play, 60);
    errRelease(log, sizeof(log));
    CHECK(closed && s_resumes == resumes + 1 &&
              strstr(log, "shortcut: Save states page closed (back to the game)") != NULL,
          "the page: back to the game (%d, %d resumes; \"%s\")", current_layout_id,
          s_resumes - resumes, log);
    idle(3);
    CHECK(current_layout_id == play, "and it stays in the game (%d)", current_layout_id);
    CHECK(s_closed == told + 1, "its shortcut: the host told once (%d)", s_closed - told);

    /* a press the pause menu does not take in time: dropped */
    CHECK(keyPress(1, log, sizeof(log)) == 1, "in play again: Start asked for");
    idle(ST_KEY_WAIT);
    toPause();
    errCapture();
    idle(10);
    errRelease(log, sizeof(log));
    CHECK(current_layout_id == pause &&
              strstr(log, "shortcut: Save states page ignored: the pause menu did not") != NULL,
          "too late: the pause menu stays (%d; \"%s\")", current_layout_id, log);

    /* where the game cannot pause, in photo mode, on another screen */
    lt_switch_layout(play);
    settle(play, 40);
    enable_game_pause = 0;
    CHECK(keyPress(1, log, sizeof(log)) == 0 &&
              strstr(log, "ignored: the game cannot be paused here") != NULL,
          "no pause allowed: ignored (\"%s\")", log);
    enable_game_pause = 1;
    CHECK(keyPress(0, log, sizeof(log)) == 0 &&
              strstr(log, "ignored: only in play, on the pause menu") != NULL,
          "a scene (Start would skip it): ignored (\"%s\")", log);
    toPause();
    ico_photo_enter();
    CHECK(keyPress(0, log, sizeof(log)) == 0 && strstr(log, "ignored: photo mode is open") != NULL,
          "photo mode: ignored (\"%s\")", log);
    ico_photo_exit();
    pauseToMain();
    CHECK(settle(ui_settings_page_layout(UI_PAGE_MAIN), 60), "Options");
    CHECK(keyPress(0, log, sizeof(log)) == 0 && strstr(log, "ignored: only in play") != NULL,
          "Options: ignored (\"%s\")", log);
    idle(5);
    CHECK(current_layout_id == ui_settings_page_layout(UI_PAGE_MAIN),
          "Options: nothing opened (%d)", current_layout_id);
}

/* the page without a host: reachable by nothing, but built and harmless */
static void testNoHost(void)
{
    startMenus(0, 11);
    const int sl = ui_settings_page_layout(UI_PAGE_STATES);
    CHECK(sl >= LT_GAME_LAYOUT_COUNT && ui_settings_states_row() == -1,
          "no host: the page's layout exists (%d), no pause row", sl);
    int c[8];
    cardRows(0, c);
    lt_switch_layout(sl);
    CHECK(settle(sl, 60), "the page can be switched to");
    CHECK(strcmp(txt(c[5]), "Empty") == 0 && strcmp(txt(c[2]), " ") == 0,
          "every slot empty, no action: \"%s\" \"%s\"", txt(c[5]), txt(c[2]));
    press(lt_ext_confirm_button());
    CHECK(s_requests == 0, "Cross asks nothing");
    press(0x10);
    CHECK(s_requests == 0, "Back leaves");
}

/* a Permadeath journey in force (ico_difficulty_states_locked): no state
   saves or loads, so the pause menu's row is greyed (it still opens the
   page, for Delete), the page's line says so in place of "pick the
   action", and the Continue screen's prompt is not shown and Square there
   opens nothing; Normal again: all as before */
static void testPermadeath(void)
{
    char log[2048];
    startMenus(1, 11);
    ico_difficulty_reset();
    toPause();
    const int st = ui_settings_states_row();
    CHECK(st >= 0 && !lt_ext_row_dim(st), "Normal: the Save states row not greyed");
    ico_difficulty_set_row(ICO_DIFF_PERMADEATH, 1);
    CHECK(ico_difficulty_states_locked(), "Permadeath in force");
    frame(0);
    CHECK(lt_ext_row_dim(st) && !lt_ext_prop(st)->masked && !lt_ext_prop(st)->defaultMask,
          "Permadeath: the row greyed, still shown");
    const int sl = pauseToStates();
    moveTo(sl, 1); /* the empty slot */
    int c[8];
    if (cardRows(1, c)) {
        const char *want = ui_str(UI_STR_DIFF_STATES_SAVE_LOCKED), *line = txt(c[7]);
        const size_t n = strcspn(line, "\n");
        CHECK(n > 0 && strncmp(line, want, n) == 0, "Permadeath: the page's line \"%s\"", line);
    }
    press(LT_PAD_TRIANGLE);
    CHECK(settle(fxLayout(57), 60), "Back: the pause menu");
    ico_difficulty_reset();
    frame(0);
    CHECK(!lt_ext_row_dim(st), "Normal again: the row not greyed");

    /* the Continue screen: the prompt held back while locked */
    startMenus(1, 1);
    s_canSave = 0;
    const int pl = ui_settings_states_prompt_layout();
    CHECK(pl >= 0, "the prompt's layout (%d)", pl);
    if (pl < 0) {
        return;
    }
    const int lf = fxLayout(19), words = lt_ext_layout(pl)->first + 1;
    ico_difficulty_set_row(ICO_DIFF_PERMADEATH, 1);
    lt_switch_layout(lf);
    CHECK(settle(lf, 60), "the Continue screen (%d)", current_layout_id);
    errCapture();
    s_mcFilesShown = 1;
    frame(0);
    frame(0);
    errRelease(log, sizeof(log));
    CHECK(lt_ext_prop(words)->masked && lt_ext_prop(words - 1)->masked,
          "Permadeath: the files shown, the prompt not");
    CHECK(strstr(log, "Save states prompt not shown") != NULL, "its line (\"%s\")", log);
    frame(LT_PAD_SQUARE);
    frame(0);
    frame(0);
    CHECK(current_layout_id == lf, "Permadeath: Square opens nothing (%d)", current_layout_id);
    ico_difficulty_reset();
    frame(0);
    CHECK(!lt_ext_prop(words)->masked, "Normal: the prompt shown again");
    s_mcFilesShown = 0;
}

/* the Square rows (LT_POINTER_SQUARE) of the layouts chained after the pause
   menu, as exec_layout_texture draws them with it */
static int pausePromptRows(int out[4])
{
    int n = 0, hops = 0;
    for (int l = texLayout[fxLayout(57)].link; l >= 0 && hops < 16; l = lt_ext_layout(l)->link) {
        const LtProp *p = lt_ext_layout(l);
        for (int j = p->first; j < p->last && n < 4; j++) {
            if (lt_ext_pointer_role(j) == LT_POINTER_SQUARE) {
                out[n++] = j;
            }
        }
        hops++;
    }
    return n;
}

/* The pause menu has no Square prompt and reads no Square (v0.9.6 to
   v0.11.8 the Continue screen's prompt was drawn there; v0.11.9 to v0.11.12
   it had its own): with the host no Square rows in the layouts chained after
   it, Square (the pad or the touch button) leaves it current with no line,
   in Normal and in photo mode, a Permadeath journey and a test room; the
   Save states row and its shortcut still open the page; the Continue screen's prompt
   is unchanged (shown with the files, Square opens the page); no host: no
   rows, Square nothing */
static void testPauseSquare(void)
{
    char log[2048];
    int r[4];
    const int pause = fxLayout(57);
    startMenus(1, 11);
    ico_difficulty_reset();
    toPause();
    const int st = ui_settings_states_row(), pl = ui_settings_states_prompt_layout();
    const int sl = ui_settings_page_layout(UI_PAGE_STATES);
    CHECK(st >= 0 && pl >= 0 && sl >= 0, "the row %d, the Continue screen's layout %d, the page %d",
          st, pl, sl);
    if (st < 0 || pl < 0 || sl < 0) {
        return;
    }
    CHECK(pausePromptRows(r) == 0, "no Square rows on the pause menu");

    /* Square: nothing, no line; in Normal and where v0.11.12 refused it */
    static const char *const kWhen[4] = {"Normal", "photo mode", "Permadeath", "a test room"};
    for (int k = 0; k < 4; k++) {
        if (k == 1) {
            ico_photo_enter();
        } else if (k == 2) {
            ico_difficulty_set_row(ICO_DIFF_PERMADEATH, 1);
        } else if (k == 3) {
            ico_unused_set_running(ICO_UNUSED_ARENA);
        }
        frame(0);
        errCapture();
        frame(LT_PAD_SQUARE);
        frame(0);
        frame(0);
        errRelease(log, sizeof(log));
        CHECK(current_layout_id == pause &&
                  strstr(log, "opened from the pause menu (Square)") == NULL &&
                  strstr(log, "Square on the pause menu") == NULL,
              "%s: Square does nothing (%d; \"%s\")", kWhen[k], current_layout_id, log);
        CHECK(pausePromptRows(r) == 0, "%s: no Square rows", kWhen[k]);
        if (k == 1) {
            ico_photo_exit();
        }
        ico_difficulty_reset();
        ico_unused_set_running(-1);
        frame(0);
    }

    /* the row opens the page; Back returns to it */
    texLayout[pause].curItem = st;
    press(lt_ext_confirm_button());
    CHECK(settle(sl, 60), "the row opens the page (%d)", current_layout_id);
    press(LT_PAD_TRIANGLE);
    CHECK(settle(pause, 60) && texLayout[pause].curItem == st,
          "Back: the pause menu on the Save states row (%d, %d)", current_layout_id,
          texLayout[pause].curItem);

    /* the shortcut on the pause menu opens the page */
    errCapture();
    (void)ui_settings_states_key(0);
    const int opened = settle(sl, 60);
    errRelease(log, sizeof(log));
    CHECK(opened && strstr(log, "shortcut: Save states page opened") != NULL,
          "the shortcut opens the page (%d; \"%s\")", current_layout_id, log);
    press(LT_PAD_TRIANGLE);
    CHECK(settle(pause, 60), "Back again (%d)", current_layout_id);

    /* the Continue screen's prompt: shown with the files, Square opens the page */
    const LtProp *pp = lt_ext_layout(pl);
    toContinue();
    CHECK(pp->last - pp->first == 2 && !lt_ext_prop(pp->first)->masked &&
              !lt_ext_prop(pp->first + 1)->masked &&
              lt_ext_pointer_role(pp->first) == LT_POINTER_SQUARE &&
              strcmp(txt(pp->first + 1), ui_str(UI_STR_STATES)) == 0,
          "the Continue screen's prompt: %d rows, shown, \"%s\"", pp->last - pp->first,
          txt(pp->first + 1));
    press(LT_PAD_SQUARE);
    CHECK(settle(sl, 60), "Square on the Continue screen opens the page (%d)", current_layout_id);
    s_mcFilesShown = 0;

    /* no host: no rows, Square nothing */
    startMenus(0, 11);
    toPause();
    CHECK(pausePromptRows(r) == 0, "no host: no Square rows on the pause menu");
    frame(LT_PAD_SQUARE);
    frame(0);
    CHECK(current_layout_id == pause, "no host: Square does nothing (%d)", current_layout_id);
}

/* a state loaded under this run's settings: what the restore put back of
   the saving run's game settings is set to this run's again */
static void testReapplyAfterLoad(void)
{
    const int lang = ico_region_cur()->has_game_language;
    /* the game's Debug-menu switches the variants bind (debug.c
       debug_VariableInit), here plain ints at their retail values */
    int oneHit = 0, dodge = 0, battle = 3, demoCam = 0, handCam = 1;
    int got;

    useConfig("version = 1\n[game]\nlanguage = \"fr\"\n[gameplay]\nhold_type = \"toggle\"\n");
    CHECK(ico_opt_hold_type() == ICO_HOLD_TOGGLE, "this run: toggle");
    CHECK(!lang || ico_boot_language() == 3, "this run: French (%d)", ico_boot_language());
    CHECK(!ico_opt_developer_mode(), "this run: no developer mode");
    ico_variants_bind_debug(&oneHit, &dodge, &battle, &demoCam, &handCam, NULL);
    ico_variants_debug_menu_clear();
    CHECK(!ico_variants_suspend_achievements(), "this run: achievements on");
    /* a state saved without developer mode: the Debug menu not counted */
    s_menuOffs = 0;
    CHECK((ui_settings_reapply_after_state_load("gameplay.developer_mode=false\n") &
           UI_REAPPLY_DEBUG_MENU) == 0 &&
              s_menuOffs == 0 && !ico_variants_suspend_achievements(),
          "no developer mode in the state: achievements on");
    /* the restore: the saving run's hold type A and German, a state saved in
       developer mode with Debug-menu switches changed (BrainOnOff and the
       others are not bound: they keep the state's) */
    optionControlType = ICO_HOLD_HOLD;
    NonLinearCameraMove = 4;
    oneHit = 1;
    battle = 0;
    demoCam = 1;
    got = ui_settings_reapply_after_state_load("gameplay.mirror=\ngameplay.developer_mode=true\n");
    CHECK(got == (UI_REAPPLY_HOLD_TYPE | (lang ? UI_REAPPLY_LANGUAGE : 0) | UI_REAPPLY_DEBUG_MENU),
          "what changed: %d", got);
    CHECK(optionControlType == ICO_HOLD_TOGGLE, "the hold type: %d", optionControlType);
    CHECK(NonLinearCameraMove == (lang ? 3 : 4), "the game's language: %d", NonLinearCameraMove);
    CHECK(s_menuOffs == 1, "the Debug menu closed: %d", s_menuOffs);
    /* the run counts as one that used the Debug menu: achievements off, as
       after the row's press; the bound switches are this run's */
    CHECK(ico_variants_suspend_achievements(), "developer-mode state: achievements off");
    CHECK(oneHit == 0 && dodge == 0 && battle == 3 && demoCam == 0 && handCam == 1,
          "the bound switches put back: %d %d %d %d %d", oneHit, dodge, battle, demoCam, handCam);
    /* already this run's, a state saved without developer mode: nothing */
    got = ui_settings_reapply_after_state_load("gameplay.developer_mode=false\n");
    CHECK(got == 0 && s_menuOffs == 1, "nothing to do: %d", got);
    CHECK(ui_settings_reapply_after_state_load(NULL) == 0 && s_menuOffs == 1, "no keys text");
    /* developer mode on in this run: the menu is left as the state has it */
    useConfig("version = 1\n[game]\nlanguage = \"fr\"\n[gameplay]\nhold_type = \"toggle\"\n"
              "developer_mode = true\n");
    CHECK(ui_settings_reapply_after_state_load("gameplay.developer_mode=true\n") == 0 &&
              s_menuOffs == 1,
          "developer mode on now: the menu left");
    /* the hold type alone: A now, B in the state */
    useConfig("version = 1\n[gameplay]\nhold_type = \"hold\"\nhold_type_chosen = true\n");
    optionControlType = ICO_HOLD_TOGGLE;
    NonLinearCameraMove = lang ? ico_boot_language() : 4;
    CHECK(ui_settings_reapply_after_state_load("") == UI_REAPPLY_HOLD_TYPE &&
              optionControlType == ICO_HOLD_HOLD,
          "A again: %d", optionControlType);
    useConfig("version = 1\n");
    NonLinearCameraMove = 2;
    ui_set_language(UI_LANG_EN);
    ico_variants_debug_menu_clear();
    ico_variants_bind_debug(NULL, NULL, NULL, NULL, NULL, NULL);
}

int main(int argc, char **argv)
{
    snprintf(s_dir, sizeof(s_dir), "%s", argc > 1 ? argv[1] : ".");
    setEnv("LC_ALL", NULL);
    setEnv("LANG", "en_GB.UTF-8");
    if (argc > 2) {
        /* the other discs: the pause rows, Extras and the Continue screen's
           prompt on their numbers */
        CHECK(ico_region_select(argv[2]) == 0, "the %s region", argv[2]);
        testPauseRows();
        testExtrasRows();
        testContinue();
        testPermadeath();
        testPauseSquare();
        testStatesKey();
        testReapplyAfterLoad();
        testStatusFits();
        testPageNotesFit();
        testLiveNotesFit();
        CHECK(ico_region_select("pal") == 0, "the European region again");
        printf("settings_states_test %s: %s\n", argv[2], failures ? "failed" : "ok");
        return failures ? 1 : 0;
    }
    testPauseRows();
    testExtrasRows();
    testContinue();
    testPermadeath();
    testPauseSquare();
    testCards();
    testActions();
    testConfirm();
    testTestRoom();
    testTitle();
    testBackAndLoad();
    testNoHost();
    testPictureBox();
    testStatesKey();
    testReapplyAfterLoad();
    testStatusFits();
    testPageNotesFit();
    testLiveNotesFit();
    if (failures) {
        printf("settings_states_test: %d failure(s)\n", failures);
        return 1;
    }
    printf("settings_states_test: ok\n");
    return 0;
}
