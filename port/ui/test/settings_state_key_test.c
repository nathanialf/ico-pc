/* settings_state_key_test.c: what the Save state, Quick save and Load state
 * shortcuts do (port/platform/window_shortcuts.c over settings_states_key.c) by where the
 * game is, over the shared fixture (settings_fixture.h) with the real rules
 * of where a state can be saved (port/game/state_rules.c) and a host of the
 * test's that counts what is asked and what is refused.
 *
 * The table: play, the pause menu, Options, the Save states page, the title,
 * a scene, a movie, the disc and the card busy, a room change, Permadeath,
 * photo mode, a test room, save states off.  Save state saves on the pause
 * menu alone; in play it is refused with its notice and the game goes on.
 * Quick save in play is the pause
 * menu, one save there, play again, with no button of play acting on the
 * menu; busy for a moment is waited for, busy for long is refused with its
 * notice; what a pause does not end is refused without a pause.  A button
 * pressed again, a second shortcut on the way and both in one step give one
 * save.  A pause menu that does not come gives a notice.  Everything held
 * through the pause: no choice, no cursor move, no sound, no menu drawn.
 *
 * The loaded notice: while it says the press goes back the press does, and
 * loads in a row leave one.  CPU only. */
#include "settings_fixture.h"
#include "settings_states_key.h"
#include "game_speed.h"
#include "shortcuts.h"
#include "state.h"
#include "state_keys.h"
#include "state_rules.h"
#include "states_notice.h"
#include "popup.h"
#include "../../platform/window_shortcuts.h"

enum {
    SAVE = 1u << (ICO_T_STATE_SAVE - ICO_T_SHORTCUT_FIRST),
    QUICK = 1u << (ICO_T_QUICK_SAVE - ICO_T_SHORTCUT_FIRST),
    LOAD = 1u << (ICO_T_STATE_LOAD - ICO_T_SHORTCUT_FIRST),
    PAGE = 1u << (ICO_T_STATES_PAGE - ICO_T_SHORTCUT_FIRST),
    ACH = 1u << (ICO_T_ACH_PAGE - ICO_T_SHORTCUT_FIRST),
    FAST = 1u << (ICO_T_FAST_FORWARD - ICO_T_SHORTCUT_FIRST)
};

/* ------------------------------------------------------- the test's host */

static IcoStateConds s_c; /* what the game shows; layout and pause filled per use */
static int s_saveWaits;   /* a save asked for, its poll not come */
static int s_saves, s_loads;
static IcoStateResult s_refused; /* the last refusal shown, OK none */
static int s_notices;
static int s_savedLayout;
static int s_probe, s_probed; /* poll: the fades a save would hold */
static int s_loadWaits;

static void conds(IcoStateConds *c)
{
    const IcoRegionInfo *rg = ico_region_cur();
    *c = s_c;
    c->layout = current_layout_id;
    c->layout_pause = rg->layout_pause;
    c->layout_count = LT_GAME_LAYOUT_COUNT;
    c->stage = stage_no;
    c->stage_title = rg->stage_title;
    c->paused = current_layout_id != rg->layout_play;
}

static void refuse(IcoStateResult r)
{
    s_refused = r;
    s_notices++;
}

/* the host step's end: ico_state_host_poll */
static void poll(void)
{
    IcoStateConds c;
    IcoStateResult r;

    s_loadWaits = 0;
    if (!s_saveWaits) {
        return;
    }
    s_saveWaits = 0;
    conds(&c);
    r = ico_state_conditions(&c, 1, NULL);
    if (r != ICO_STATE_OK) {
        refuse(r);
        return;
    }
    s_saves++;
    s_savedLayout = current_layout_id;
    if (s_probe) {
        /* what a state made now holds of the menu's fades, by what the game's
           own switch away does with it (the game is not used after this) */
        lt_switch_layout(ico_region_cur()->layout_play);
        s_probed = lt_fade_status();
    }
}

static int hostRefused(void)
{
    IcoStateConds c;
    IcoStateResult r;

    conds(&c);
    r = ico_state_conditions(&c, 0, NULL);
    if (r == ICO_STATE_OK || r == ICO_STATE_CARD_BUSY || r == ICO_STATE_DISC_BUSY) {
        return 0;
    }
    refuse(r);
    return 1;
}

static const char *hostWaits(void)
{
    IcoStateConds c;

    conds(&c);
    return ico_state_conditions(&c, 1, NULL) == ICO_STATE_OK ? NULL : "the disc";
}

static void hostSave(void)
{
    s_saveWaits = 1;
}

static int hostWaiting(void)
{
    return s_saveWaits;
}

static const UiStateKeyHost kKey = {hostRefused, hostWaits, hostSave, hostWaiting};

static int s_again;

/* Save state's: the plain save */
static int s_plain;

void ico_state_request_save(int slot)
{
    CHECK(slot == ICO_STATE_SHORTCUT_SLOT, "the Save state shortcut's slot (%d)", slot);
    s_plain++;
    s_saveWaits = 1;
}

void ico_state_request_load_key(int slot, int pressed_again)
{
    s_again = pressed_again;
    CHECK(slot == ICO_STATE_SHORTCUT_SLOT, "the Load state shortcut's slot (%d)", slot);
    s_loads++;
    s_loadWaits = 1;
}

int ico_state_request_waiting(void)
{
    return s_saveWaits || s_loadWaits;
}

/* the page's host: there, so its shortcut has a page */
static void list(UiStateSlotInfo out[UI_STATES_SLOTS])
{
    memset(out, 0, sizeof(UiStateSlotInfo) * UI_STATES_SLOTS);
}

static int request(int action, int slot, int *refusal)
{
    (void)action;
    (void)slot;
    *refusal = 0;
    return 0;
}

static int canSave(void)
{
    return 1;
}

static void closed(void) {}

static const UiStatesHost kPage = {list, request, canSave, closed};

/* ------------------------------------------------------------- helpers */

static void start(int stage)
{
    ui_settings_set_states_host(&kPage);
    ui_state_key_set_host(&kKey);
    memset(&s_c, 0, sizeof s_c);
    s_c.available = 1;
    s_c.disc_idle = 1;
    s_saveWaits = s_loadWaits = s_saves = s_loads = s_notices = s_plain = 0;
    s_refused = ICO_STATE_OK;
    enable_game_pause = 1;
    stage_no = stage;
    ui_popup_reset();
    useConfig("version = 1\n");
    fakeTables();
    lt_ext_reset();
    ui_settings_reset();
    memset(pad, 0, sizeof(pad));
    pad[0].ana[0] = pad[0].ana[1] = pad[0].ana[2] = pad[0].ana[3] = 128;
    ui_set_language(UI_LANG_EN);
    init_layout_texture(2);
    settle(fxLayout(54), 4);
}

/* one pump: the presses, Start as la_game_loop takes it (unless the room
   ignores it), the game's step, the poll */
static int s_startIgnored;

static int pump(unsigned bits, unsigned positional, int inPlay, int flags)
{
    int tapped = 0;

    window_shortcuts_tick();
    if (bits != 0) {
        tapped = window_shortcuts_act(bits, positional, inPlay);
    }
    if (tapped && !s_startIgnored) {
        lt_switch_layout(fxLayout(57));
    }
    frame(flags);
    poll();
    return tapped;
}

static void pumps(int n)
{
    for (int i = 0; i < n; i++) {
        (void)pump(0, 0, 0, 0);
    }
}

static void toPause(void)
{
    lt_switch_layout(fxLayout(57));
    CHECK(settle(fxLayout(57), 40), "the pause menu");
}

/* --------------------------------------------------------------- tests */

static void testPlay(void)
{
    const int play = fxLayout(54), pause = fxLayout(57);
    const int resumes = s_resumes;

    start(11);
    CHECK(pump(QUICK, 0, 1, 0) == 1, "in play: Start tapped");
    CHECK(ui_state_key_busy(), "on its way");
    pumps(200);
    CHECK(s_saves == 1 && s_savedLayout == pause, "one save, on the pause menu (%d, layout %d)",
          s_saves, s_savedLayout);
    CHECK(current_layout_id == play && s_resumes == resumes + 1 && !ui_state_key_busy(),
          "and play again (%d, %d resumes)", current_layout_id, s_resumes - resumes);
    CHECK(s_notices == 0, "no refusal");
    /* a face button in play does it too */
    CHECK(pump(QUICK, QUICK, 1, 0) == 1, "a face button in play");
    pumps(200);
    CHECK(s_saves == 2 && current_layout_id == play, "saves (%d)", s_saves);
}

/* the player goes on pressing: nothing on the menu acts, one save */
static void testHands(void)
{
    const int play = fxLayout(54), pause = fxLayout(57);
    int other = 0;

    start(11);
    (void)pump(QUICK, 0, 1, 0);
    for (int i = 0; i < 200; i++) {
        (void)pump(i % 3 == 0 ? QUICK | LOAD | PAGE : 0, 0, i == 0 || current_layout_id == play,
                   i % 2 ? lt_ext_confirm_button() : 0x4000 /* Down */);
        other |= current_layout_id != play && current_layout_id != pause;
        if (s_saves == 1 && !ui_state_key_busy()) {
            break;
        }
    }
    CHECK(!other && current_layout_id != ui_settings_page_layout(UI_PAGE_MAIN),
          "no choice was made on the menu");
    CHECK(s_saves == 1 && s_loads == 0, "one save, no load (%d, %d)", s_saves, s_loads);
    pumps(60);
    CHECK(current_layout_id == play, "play (%d)", current_layout_id);

    /* both in one step: the save alone */
    start(11);
    (void)pump(QUICK | LOAD, 0, 1, 0);
    CHECK(s_loads == 0, "Quick save and Load together: no load");
    pumps(200);
    CHECK(s_saves == 1 && s_loads == 0, "one save (%d, %d)", s_saves, s_loads);
}

/* the pause menu's own proc (la_game_pause): Start, confirm on its row and
   Back leave it */
static int s_menuTook;

static int pauseProc(int first, int item)
{
    (void)first;
    (void)item;
    s_menuTook += lt_fade_status() == 2 && pad[0].flags != 0;
    return -1;
}

static void restStick(void)
{
    pad[0].ana[2] = pad[0].ana[3] = 128;
    pad[0].now = pad[0].flags = 0;
    lt_analog2Pad(); /* the menus' last buttons: none */
}

/* everything held through the short pause: no choice, no cursor, no sound,
   nothing of the menu drawn, and the game stands four ticks; then the menu is
   as the game has it, its fade too */
static void testHeld(void)
{
    const int play = fxLayout(54), pause = fxLayout(57);
    int fade[2], stood = 0, drawn = 0, hid = 0;

    for (int round = 0; round < 2; round++) {
        start(11);
        texLayout[pause].proc = pauseProc;
        s_menuTook = 0;
        lt_switch_layout(pause);
        for (fade[round] = 0;
             !(current_layout_id == pause && lt_fade_status() == 2) && fade[round] < 100;
             fade[round]++) {
            frame(0);
        }
        /* the test's menu does take them */
        frame(0);
        frame(lt_ext_confirm_button());
        CHECK(s_menuTook == 1, "a pause by hand takes a button (%d)", s_menuTook);
        if (!ICO_JUN26) { /* its menus have no stick */
            s_menuSounds = 0;
            restStick();
            pad[0].ana[3] = 0;
            frame(0);
            CHECK(texLayout[pause].curItem != fxRow(295) && s_menuSounds == 1,
                  "and the stick (%d, %d sounds)", texLayout[pause].curItem, s_menuSounds);
        }
        restStick();
        CHECK(!lt_ext_hides(&texProperty[fxRow(295)], 0) && !lt_ext_hides(&s_menuTook, 1),
              "and is drawn");
        lt_switch_layout(play);
        CHECK(settle(play, 60), "play");
        if (round == 1) {
            break;
        }
        const int cursor = fxRow(295);
        CHECK(texLayout[pause].defaultItem == cursor, "a pause starts on Back");
        s_menuTook = s_menuSounds = 0;
        for (int stick = 0; stick < 7; stick++) {
            stood = 0;
            /* each edge of the stick, new to the menus, Up and Down, and the
               buttons, on every tick */
            restStick();
            pad[0].ana[2] = stick == 0 ? 0 : stick == 1 ? 255 : 128;
            pad[0].ana[3] = stick == 2 ? 0 : stick == 3 ? 255 : 128;
            /* the buttons apart from it: with confirm or Back down the menu
               moves no cursor */
            const int all = stick == 4   ? 0x1000
                            : stick == 5 ? 0x4000
                            : stick == 6 ? lt_ext_confirm_button() | 0x10 | 0x40 | 0x800
                                         : 0;
            (void)pump(QUICK, 0, 1, all);
            for (int i = 0; i < 60 && ui_state_key_busy(); i++) {
                const int menu = current_layout_id == pause;
                pump(0, 0, 0, all);
                stood += menu;
                if (menu) {
                    drawn +=
                        !lt_ext_hides(&texProperty[fxRow(295)], 0) || !lt_ext_hides(&s_menuTook, 1);
                    hid++;
                    CHECK(texLayout[pause].curItem == cursor, "the cursor stays (%d, %d)",
                          texLayout[pause].curItem, cursor);
                }
            }
            CHECK(s_saves == stick + 1 && current_layout_id == play && !ui_state_key_busy(),
                  "saved, and play (%d)", s_saves);
            CHECK(stood == 3, "the menu stood for %d ticks", stood);
        }
        CHECK(s_menuTook == 0, "no button reached the menu (%d)", s_menuTook);
        CHECK(s_menuSounds == 0, "no menu sound (%d)", s_menuSounds);
        CHECK(drawn == 0 && hid > 0, "the menu is not drawn (%d of %d)", drawn, hid);
        CHECK(!lt_ext_hides(&texProperty[fxRow(295)], 0), "drawn again after");
    }
    CHECK(fade[1] == fade[0] && fade[0] > 3, "the menu's fade is the game's again (%d, %d)",
          fade[0], fade[1]);
    restStick();
}

static void testMenus(void)
{
    const int pause = fxLayout(57);

    start(11);
    toPause();
    CHECK(pump(QUICK, 0, 0, 0) == 0 && s_saves == 1 && s_savedLayout == pause,
          "the pause menu: saved at once (%d)", s_saves);
    pumps(100);
    CHECK(current_layout_id == pause, "and the menu stays (%d)", current_layout_id);
    CHECK(pump(QUICK | LOAD, QUICK | LOAD, 0, 0) == 0 && s_saves == 1 && s_loads == 0,
          "a face button there keeps its menu job");
    (void)pump(LOAD, 0, 0, 0);
    CHECK(s_loads == 1, "Load there");
    /* the pages over the pause menu */
    pauseToMain();
    CHECK(settle(ui_settings_page_layout(UI_PAGE_MAIN), 60), "Options");
    (void)pump(QUICK, 0, 0, 0);
    CHECK(s_saves == 2, "Options: saved (%d)", s_saves);
    toPause();
    (void)pump(PAGE, 0, 0, 0);
    CHECK(settle(ui_settings_page_layout(UI_PAGE_STATES), 60), "the Save states page");
    (void)pump(QUICK, 0, 0, 0);
    CHECK(s_saves == 3 && s_notices == 0, "the Save states page: saved (%d)", s_saves);
}

/* a refusal without a pause: Start is not tapped, the notice's reason */
static void refusedAt(const char *what, int inPlay, IcoStateResult want)
{
    s_notices = 0;
    s_refused = ICO_STATE_OK;
    const int tapped = pump(QUICK, 0, inPlay, 0);
    pumps(100);
    CHECK(!tapped && s_notices == 1 && s_refused == want && s_saves == 0,
          "%s: one notice (%d), reason %d (want %d), no save (%d), Start %d", what, s_notices,
          (int)s_refused, (int)want, s_saves, tapped);
}

static void testRefused(void)
{
    const int play = fxLayout(54);

    start(11);
    s_c.locked = 1;
    refusedAt("Permadeath in play", 1, ICO_STATE_PERMADEATH);
    start(11);
    s_c.available = 0;
    refusedAt("save states off", 1, ICO_STATE_OFF);
    start(11);
    s_c.unused = 1;
    refusedAt("a test room", 1, ICO_STATE_PHOTO);
    start(11);
    s_c.movie = 1;
    refusedAt("a movie", 1, ICO_STATE_MOVIE);
    start(11);
    s_c.stage_switch = 1;
    refusedAt("a room change", 1, ICO_STATE_STAGE_SWITCH);
    start(11);
    refusedAt("a scene, where Start is not the pause", 0, ICO_STATE_NOT_PAUSED);
    start(11);
    enable_game_pause = 0;
    refusedAt("play that cannot be paused", 1, ICO_STATE_NOT_PAUSED);
    start(11);
    toPause();
    s_c.photo = 1;
    refusedAt("photo mode", 0, ICO_STATE_PHOTO);
    start(ico_region_cur()->stage_title);
    refusedAt("the title", 0, ICO_STATE_NOT_PAUSED);

    /* the pause menu does not come: a notice, and nothing is left waiting */
    start(11);
    s_startIgnored = 1;
    CHECK(pump(QUICK, 0, 1, 0) == 1, "Start tapped");
    pumps(UI_STATE_KEY_PAUSE_TICKS + 5);
    s_startIgnored = 0;
    CHECK(s_notices == 1 && s_refused == ICO_STATE_NOT_PAUSED && !ui_state_key_busy() &&
              current_layout_id == play,
          "a room that takes no Start: a notice (%d, %d)", s_notices, (int)s_refused);
    toPause();
    pumps(20);
    CHECK(s_saves == 0 && current_layout_id == fxLayout(57),
          "a later pause is the player's own (%d saves)", s_saves);
}

static void testBusy(void)
{
    const int play = fxLayout(54);

    /* the disc reads for a moment: waited for on the menu */
    start(11);
    s_c.disc_idle = 0;
    CHECK(pump(QUICK, 0, 1, 0) == 1, "the disc busy: the pause first");
    pumps(UI_STATE_KEY_WAIT_TICKS - 5);
    CHECK(s_saves == 0 && s_notices == 0, "waited for (%d, %d)", s_saves, s_notices);
    s_c.disc_idle = 1;
    pumps(60);
    CHECK(s_saves == 1 && s_notices == 0 && current_layout_id == play, "then saved (%d)", s_saves);
    /* for good: refused, and play again */
    start(11);
    s_c.card_busy = 1;
    (void)pump(QUICK, 0, 1, 0);
    pumps(200);
    CHECK(s_saves == 0 && s_notices == 1 && s_refused == ICO_STATE_CARD_BUSY &&
              current_layout_id == play && !ui_state_key_busy(),
          "the card busy for long: its notice, and play (%d, %d)", s_notices, (int)s_refused);
}

static void testLoad(void)
{
    start(11);
    CHECK(pump(LOAD, 0, 1, 0) == 0 && s_loads == 1, "Load in play: at once, no pause (%d)",
          s_loads);
    CHECK(s_again, "a key can be pressed again on the menu");
    (void)pump(LOAD, LOAD, 1, 0);
    CHECK(s_loads == 2 && !s_again, "a face button in play loads, but cannot there");
    s_loads = 1;
    /* a second press before its poll */
    s_loadWaits = 1;
    CHECK(window_shortcuts_act(LOAD, 0, 1) == 0 && s_loads == 1, "one load at a time (%d)",
          s_loads);
    CHECK(window_shortcuts_act(QUICK, 0, 1) == 0 && !ui_state_key_busy(), "no save over it");
    s_loadWaits = 0;
}

/* Fast forward: in play the speed chosen last and 1x in turn, no pause, no
   menu; outside play and while a save is under way the press is dropped */
static void testFastForward(void)
{
    start(11);
    ico_game_speed_set(3, ICO_GAME_SPEED_BY_MENU);
    CHECK(pump(FAST, 0, 1, 0) == 0 && ico_game_speed() == 1, "3x to 1x (%d)", ico_game_speed());
    CHECK(pump(FAST, 0, 1, 0) == 0 && ico_game_speed() == 3, "and back (%d)", ico_game_speed());
    CHECK(pump(FAST, FAST, 1, 0) == 0 && ico_game_speed() == 1, "a face button in play");
    CHECK(pump(FAST, 0, 0, 0) == 0 && ico_game_speed() == 1, "outside play: no change");
    CHECK(current_layout_id == fxLayout(54) && s_notices == 0 && s_saves == 0,
          "play goes on, nothing else done");
    s_loadWaits = 1;
    CHECK(pump(FAST, 0, 1, 0) == 0 && ico_game_speed() == 1, "a load waits: dropped");
    s_loadWaits = 0;
}

/* Save state: on the pause menu and the pages over it alone, as it always
   was; in play its notice and no pause */
static void testSaveState(void)
{
    const int play = fxLayout(54), pause = fxLayout(57);

    start(11);
    for (int face = 0; face < 2; face++) {
        s_notices = 0;
        CHECK(pump(SAVE, face ? SAVE : 0, 1, 0) == 0 && !ui_state_key_busy(),
              "Save state in play: no Start");
        pumps(100);
        CHECK(s_saves == 0 && s_notices == 1 && s_refused == ICO_STATE_NOT_PAUSED &&
                  current_layout_id == play,
              "its notice, no save, play goes on (%d, %d, %d)", s_saves, s_notices, (int)s_refused);
    }
    s_notices = 0;
    toPause();
    CHECK(pump(SAVE, 0, 0, 0) == 0 && s_saves == 1 && s_savedLayout == pause && s_plain == 3,
          "the pause menu: saved at once (%d)", s_saves);
    CHECK(pump(SAVE, SAVE, 0, 0) == 0 && s_saves == 1, "a face button there keeps its menu job");
    /* with Quick save in one step there: one save */
    CHECK(pump(SAVE | QUICK, 0, 0, 0) == 0 && s_saves == 2, "both: one save (%d)", s_saves);
    pumps(60);
    CHECK(s_saves == 2 && s_notices == 0 && current_layout_id == pause, "and the menu stays");
    /* the title */
    start(ico_region_cur()->stage_title);
    (void)pump(SAVE, 0, 0, 0);
    CHECK(s_saves == 0 && s_notices == 1 && s_refused == ICO_STATE_NOT_PAUSED,
          "the title: refused");
}

/* the state Quick save makes holds the game's own fades between its menus,
   not the switch without them that the flow uses around the save */
static void testSavedFades(void)
{
    enum { FADES = 3, NONE = 5 }; /* layout_texture.c fadeState, leaving a layout */

    start(11);
    toPause();
    lt_set_fade_mode(1);
    lt_switch_layout(ico_region_cur()->layout_play);
    CHECK(lt_fade_status() == NONE, "the switch without fades shows (%d)", lt_fade_status());
    lt_set_fade_mode(0);

    start(11);
    s_probe = 1;
    s_probed = -1;
    for (int i = 0; i < 60 && s_saves == 0; i++) {
        pump(i == 0 ? QUICK : 0, 0, current_layout_id == ico_region_cur()->layout_play, 0);
    }
    s_probe = 0;
    CHECK(s_saves == 1 && s_probed == FADES, "saved with the menu's fades (%d, %d saves)", s_probed,
          s_saves);
}

/* the loaded notice (states_notice.h) through the way back's rules
   (state_keys.h), a press, a pause and a play at a time: what it says is what
   the press does, whatever is shown or waiting */
static IcoStateBack s_way;
static double s_ms;
static int s_held;

static int saysBack(void)
{
    char want[UI_POPUP_TEXT];
    snprintf(want, sizeof want, ui_str(UI_STR_STATES_LOADED_BACK), 1);
    return strcmp(ui_popup_body(), want) == 0;
}

static int s_room = 12, s_change, s_refuses; /* the room, its change under way, a load refused */

static IcoStateWay way(void)
{
    return s_held ? ico_state_back_way(&s_way, s_change || s_refuses) : ICO_STATE_WAY_NONE;
}

/* the notice of a load that continued from a checkpoint, with the offer */
static int ckptSaysBack(void)
{
    return strncmp(ui_popup_body(), "The words\n", 10) == 0 &&
           strstr(ui_popup_body(), ui_str(UI_STR_STATES_BACK_HOW)) != NULL;
}

static uint64_t clockNs(void)
{
    return (uint64_t)(s_ms * 1e6);
}

static void wayStep(int paused)
{
    const IcoStateBackSeen in = {paused, s_room, 1, s_change, s_change || s_refuses, s_ms};

    if (ico_state_back_step(&s_way, &in) != NULL) {
        s_held = 0;
    }
    ui_states_notice_tick(way());
    ui_popup_vsync();
    CHECK((!saysBack() && !ckptSaysBack()) || way() == ICO_STATE_WAY_OPEN,
          "the notice says so only while the press goes back (%.0f)", s_ms);
    s_ms += 20.0;
}

static void wayRun(int paused, int ms)
{
    for (int i = 0; i < ms / 20; i++) {
        wayStep(paused);
    }
}

static IcoStateKeyDoes f9(void)
{
    const IcoStateKeyDoes d = ico_state_load_key_does(&s_way, s_held, s_ms);

    if (d == ICO_STATE_KEY_LOADS) {
        s_held = 1;
        ico_state_back_opened(&s_way, 0, 12, s_ms);
        ui_states_notice_loaded(1, NULL, way());
    } else if (d == ICO_STATE_KEY_GOES_BACK) {
        s_held = 0;
        ico_state_back_taken(&s_way, s_ms);
        ui_states_notice(ui_str(UI_STR_STATES_WENT_BACK));
    }
    return d;
}

/* a load that continues from a checkpoint: what happened at once, the offer
   when its room stands and a load is not refused there, up until the way back
   closes */
static void testCheckpointNotice(void)
{
    int shown = 0, first = -1, last = -1;

    ui_popup_reset();
    ui_popup_set_clock(clockNs);
    s_ms += 1000.0;
    s_held = 1;
    s_change = 0;
    ico_state_back_opened(&s_way, 1, 0, s_ms);
    ui_states_notice_loaded(1, "The words", way());
    wayStep(1);
    CHECK(strcmp(ui_popup_body(), "The words") == 0, "no offer as the room change begins (\"%s\")",
          ui_popup_body());
    s_change = 1;
    wayRun(0, 6000);
    CHECK(!ui_popup_active(), "a slow change: the words had their time");
    s_change = 0;
    s_refuses = 1;
    s_room = 13;
    wayRun(0, 1000);
    CHECK(!ui_popup_active(), "the room is there, a load still refused: nothing said");
    s_refuses = 0;
    for (int i = 0; i < 800; i++) {
        const int open = (wayStep(0), way() == ICO_STATE_WAY_OPEN);

        CHECK(open == ckptSaysBack(), "step %d: open %d, \"%s\"", i, open, ui_popup_body());
        if (ckptSaysBack()) {
            shown++;
            first = first < 0 ? i : first;
            last = i;
        }
    }
    CHECK(first == 0 && last - first + 1 == shown && shown * 20 >= (int)ICO_STATE_BACK_MS,
          "from the first moment to the last, in one piece (%d to %d, %d)", first, last, shown);
    CHECK(UI_STATES_BACK_SECONDS * 1000.0 > ICO_STATE_BACK_MS, "held longer than that");
    CHECK(!ui_popup_active(), "and gone with it");
    /* refused for a moment while it is up: gone, and back */
    s_held = 1;
    ico_state_back_opened(&s_way, 1, 0, s_ms);
    ui_states_notice_loaded(1, "The words", way());
    s_change = 1;
    wayRun(0, 100);
    s_change = 0;
    wayRun(0, 1000);
    CHECK(ckptSaysBack(), "up");
    s_refuses = 1;
    wayRun(0, 100);
    CHECK(!ui_popup_active(), "a press would be refused: gone");
    s_refuses = 0;
    wayRun(0, 100);
    CHECK(ckptSaysBack(), "and up again");
    s_room = 14;
    wayRun(0, 100);
    CHECK(!ui_popup_active(), "the player left the room: gone");
    /* on the pause menu a notice that had its time does not come again */
    s_held = 1;
    s_room = 12;
    ico_state_back_opened(&s_way, 0, 12, s_ms);
    ui_states_notice_loaded(1, NULL, way());
    wayRun(1, 6000);
    CHECK(!ui_popup_active(), "had its time");
    s_refuses = 1;
    wayRun(1, 100);
    s_refuses = 0;
    wayRun(1, 100);
    CHECK(!ui_popup_active(), "and is not said again");
    ui_popup_set_clock(NULL);
    s_held = 0;
}

static void testNotice(void)
{
    start(11);
    memset(&s_way, 0, sizeof s_way);
    s_ms = 5000.0;
    /* F9 by mistake, Start, F9 */
    CHECK(f9() == ICO_STATE_KEY_LOADS, "loads");
    wayRun(1, 1000);
    CHECK(saysBack(), "the notice says how to go back (\"%s\")", ui_popup_body());
    wayStep(0);
    CHECK(!ui_popup_active(), "the game goes on: gone at that step");
    wayRun(0, 1000);
    CHECK(f9() == ICO_STATE_KEY_LOADS, "the press loads again");
    wayRun(1, 1000);
    CHECK(saysBack(), "and says so again");
    /* pressed again there: back, one notice, the new one */
    CHECK(f9() == ICO_STATE_KEY_GOES_BACK, "goes back");
    wayStep(0);
    wayStep(0);
    CHECK(strcmp(ui_popup_body(), ui_str(UI_STR_STATES_WENT_BACK)) == 0,
          "what happened, at once (\"%s\")", ui_popup_body());
    ui_popup_reset();
    s_ms += 1000.0;
    /* a hard part tried again and again: a load, Start, play, a load */
    for (int i = 0; i < 6; i++) {
        CHECK(f9() == ICO_STATE_KEY_LOADS, "try %d loads", i);
        wayRun(1, 400);
        wayRun(0, 800);
    }
    CHECK(!ui_popup_active(), "none waits to be shown in play");
    /* loads whose button cannot be pressed again on the menu: no offer, and
       one notice however many */
    ui_states_notice_loaded(1, NULL, ICO_STATE_WAY_NONE);
    ui_states_notice_loaded(1, NULL, ICO_STATE_WAY_NONE);
    ui_states_notice_loaded(1, NULL, ICO_STATE_WAY_NONE);
    CHECK(!saysBack(), "no offer");
    ui_states_notice_tick(ICO_STATE_WAY_NONE);
    CHECK(ui_popup_active(), "it stays");
    for (int i = 0; i < 2 * ui_popup_slide_vsyncs() + ui_popup_hold_vsyncs() + 1; i++) {
        ui_popup_vsync();
    }
    CHECK(!ui_popup_active(), "one, not three");
    testCheckpointNotice();
}

/* the two pages' rows: from play through the pause menu, no save, no load */
static void testPages(void)
{
    static const struct {
        unsigned bit;
        int page;
    } rows[] = {{PAGE, UI_PAGE_STATES}, {ACH, UI_PAGE_ACHIEVEMENTS}};

    for (int i = 0; i < 2; i++) {
        start(11);
        CHECK(pump(rows[i].bit, 0, 1, 0) == 1, "page %d in play: Start tapped", i);
        CHECK(settle(ui_settings_page_layout(rows[i].page), 80), "page %d opens", i);
        CHECK(s_saves == 0 && s_loads == 0 && s_notices == 0, "nothing saved or loaded");
    }
}

int main(int argc, char **argv)
{
    snprintf(s_dir, sizeof(s_dir), "%s", argc > 1 ? argv[1] : ".");
    setEnv("LC_ALL", NULL);
    setEnv("LANG", "en_GB.UTF-8");
    if (argc > 2) {
        CHECK(ico_region_select(argv[2]) == 0, "the %s region", argv[2]);
    }
    testPlay();
    testHands();
    testHeld();
    testMenus();
    testRefused();
    testBusy();
    testLoad();
    testFastForward();
    testSaveState();
    testSavedFades();
    testNotice();
    testPages();
    printf("settings_state_key_test%s%s: %s\n", argc > 2 ? " " : "", argc > 2 ? argv[2] : "",
           failures ? "failed" : "ok");
    return failures ? 1 : 0;
}
