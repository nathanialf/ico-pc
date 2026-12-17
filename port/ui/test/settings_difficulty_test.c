/* settings_difficulty_test.c: the New Game screen's Difficulty row and the
 * Customize pages over the shared fixture (settings_fixture.h), run by the
 * real layout code, one disc per run (no argument the European disc, else
 * the slug: ctests settings_difficulty, settings_difficulty_<slug>):
 *
 *   - each preset's draft from the Difficulty row (Normal, Hard, Easy around,
 *     the row's text and note), with nothing in force before the confirm;
 *   - Customize: opened from the screen on its first row, Shadows, Combat and
 *     Rules from it, Back to Customize on the link and to the screen on
 *     Customize; an edit there turns the mode Custom (the draft's row, no
 *     config key, the journey untouched), the Difficulty row steps to a
 *     preset and back to the kept Custom draft, an edit back to a preset's
 *     rows shows that preset again;
 *   - Knock-downs count greyed while the limit is Off, Permadeath never;
 *     Hard's limit and count;
 *   - the confirm hands the draft to the journey (ico_difficulty_begin:
 *     its rows, its mode, a New Game's origin and journey);
 *   - a cleared save's New Game+: the draft starts from that save's rows,
 *     kept through Triangle and back; a title New Game starts at Normal;
 *   - the pause menu's read-only view: Gameplay's Difficulty link (hidden
 *     from the title) opens Customize and its pages on the journey in force,
 *     every row greyed with "Chosen when the journey began", a step changes
 *     nothing, Back returns to Gameplay on the link; the New Game screen's
 *     pages are the draft's again afterwards;
 *   - the pause menu's journey line and the listener (no pop-up for a knock-down or the end; the difficulty
 *     listener: the Continue list's refusal, each counted knock-down short of
 *     the limit);
 *   - Customize's Mirror mode and New Game+: no rows of the draft, a step
 *     toggles the screen's choice (its line) and leaves the draft and its
 *     mode, Difficulty stepped keeps both, the pause menu's view shows the
 *     journey's values greyed and refuses a step;
 *   - the screen's notes fit two lines in every table; the moved rows' notes
 *     carry no achievements tail.
 * CPU only. */
#include "settings_fixture.h"

#include "settings_difficulty.h"
#include "settings_newgame.h" /* ui__newgame_value */
#include "popup.h"

/* stderr to a file for a stretch: the log lines the pages write */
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

/* the screen up, the cursor on Difficulty */
static int ngOpen(int cleared)
{
    gFlagGameClear = cleared;
    const int ml = ui_new_game_screen_enter();
    CHECK(ml >= 0, "the New Game screen is built");
    lt_switch_layout(ml);
    CHECK(settle(ml, 60), "the New Game screen (%d)", current_layout_id);
    return ml;
}

static void ngSetup(void)
{
    useConfig("version = 1\n[ui]\nlanguage = \"en\"\n");
    fakeTables();
    lt_ext_reset();
    ui_settings_reset();
    memset(pad, 0, sizeof(pad));
    pad[0].ana[0] = pad[0].ana[1] = pad[0].ana[2] = pad[0].ana[3] = 128;
    NonLinearCameraMove = 2;
    gFlagGameClear = 0;
    init_layout_texture(2);
    settle(fxLayout(54), 4);
    ico_difficulty_reset();
}

static const char *ngValue(void)
{
    return lt_ext_row_text(ui_new_game_screen_difficulty() + 1);
}

/* the draft's rows are preset mode's */
static int draftIs(IcoDiffMode mode)
{
    IcoDifficulty p;
    ico_difficulty_preset(mode, &p);
    return memcmp(ui_new_game_screen_draft()->row, p.row, sizeof(p.row)) == 0;
}

static void testPresets(void)
{
    ngSetup();
    const int ml = ngOpen(0);
    const LtProp *l = lt_ext_layout(ml);
    const int note = l->last - 1;
    CHECK(l->curItem == ui_new_game_screen_difficulty() && strcmp(ngValue(), "Normal") == 0 &&
              draftIs(ICO_DIFF_NORMAL),
          "Normal to begin with (%s)", ngValue());
    press(LT_PAD_RIGHT);
    CHECK(strcmp(ngValue(), "Hard") == 0 && draftIs(ICO_DIFF_HARD) &&
              strncmp(lt_ext_row_text(note), "Faster, tougher", 15) == 0,
          "Right: Hard, its rows and note (%s)", lt_ext_row_text(note));
    CHECK(ui_new_game_screen_draft()->row[ICO_DIFF_KNOCK_LIMIT] == 3 &&
              ui_new_game_screen_draft()->row[ICO_DIFF_KNOCK_SCOPE] == ICO_DIFF_SCOPE_ROOM,
          "Hard: three knock-downs in a room");
    press(LT_PAD_RIGHT);
    CHECK(strcmp(ngValue(), "Easy") == 0 && draftIs(ICO_DIFF_EASY) &&
              strncmp(lt_ext_row_text(note), "Slower, gentler", 15) == 0,
          "Right: Easy around (no Custom yet) (%s)", ngValue());
    press(LT_PAD_RIGHT);
    CHECK(strcmp(ngValue(), "Normal") == 0 && draftIs(ICO_DIFF_NORMAL), "Right: Normal");
    press(LT_PAD_LEFT);
    CHECK(strcmp(ngValue(), "Easy") == 0, "Left: Easy");
    CHECK(!ui__diff_has_custom() && !ico_difficulty_has_journey() &&
              ico_difficulty_active()->mode == ICO_DIFF_NORMAL,
          "nothing in force before the confirm");
    press(LT_PAD_TRIANGLE);
    CHECK(settle(fxLayout(9), 60), "Triangle: the vibration screen");
}

/* Customize from the screen: its layout, the cursor on its first row */
static int custOpen(int ml)
{
    lt_ext_layout(ml)->curItem = ui_new_game_screen_customize();
    frame(0);
    press(lt_ext_confirm_button());
    const int cl = ui_settings_page_layout(UI_PAGE_CUSTOMIZE);
    int labels[8];
    ui_settings_page_rows(UI_PAGE_CUSTOMIZE, labels, NULL, NULL, 8);
    CHECK(settle(cl, 60) && lt_ext_layout(cl)->curItem == labels[0],
          "Customize opens on Shadows (%d)", current_layout_id);
    return cl;
}

static void testCustomize(void)
{
    char p[1100];
    ngSetup();
    int ml = ngOpen(0);
    int cl = custOpen(ml);
    const int sl = openLink(cl, UI_PAGE_CUSTOMIZE, UI_PAGE_SHADOWS);
    for (int k = 0; k < 4; k++) {
        frame(0);
    }
    int lb[16], op[16], lv[16];
    const int sn = ui_settings_page_rows(UI_PAGE_SHADOWS, lb, op, lv, 16);
    CHECK(sn == 8 && lt_ext_layout(sl)->curItem == lb[0] && op[0] == UI_OPT_SHADOW_SPEED &&
              strcmp(lt_ext_row_text(lv[0]), "Original") == 0,
          "Shadows opens on Shadow speed, Original");
    checkPageFits(UI_PAGE_SHADOWS, "Customize > Shadows");
    press(LT_PAD_RIGHT);
    CHECK(strcmp(lt_ext_row_text(lv[0]), "Faster") == 0 &&
              ui_new_game_screen_draft()->row[ICO_DIFF_SHADOW_SPEED] == ICO_SPEED_FASTER &&
              ui__diff_draft_mode() == ICO_DIFF_CUSTOM && ui__diff_has_custom(),
          "Right on Shadow speed: Faster, the draft Custom");
    CHECK(ico_opt_shadow_speed() == ICO_SPEED_ORIGINAL && !ico_difficulty_has_journey() &&
              ico_config_get_string("gameplay.shadow_speed", NULL) == NULL,
          "the journey in force and the config untouched");
    /* No Shadows: the page's own row, Off, its note */
    for (int i = 0; i < sn; i++) {
        if (op[i] == UI_OPT_DIFF_NO_SHADOWS) {
            lt_ext_layout(sl)->curItem = lb[i];
            frame(0);
            CHECK(
                strcmp(lt_ext_row_text(lv[i]), "Off") == 0 &&
                    noteStarting(UI_PAGE_SHADOWS, "On: Shadows never appear") >= 0 &&
                    !lt_ext_prop(noteStarting(UI_PAGE_SHADOWS, "On: Shadows never appear"))->masked,
                "No Shadows: Off, its note on the cursor");
        }
    }
    press(LT_PAD_TRIANGLE);
    CHECK(settle(cl, 60) &&
              lt_ext_layout(cl)->curItem == ui_settings_row_of(UI_PAGE_CUSTOMIZE, UI_OPT_LINK),
          "Back: Customize, on the Shadows link");
    press(LT_PAD_TRIANGLE);
    CHECK(settle(ml, 60) && lt_ext_layout(ml)->curItem == ui_new_game_screen_customize() &&
              strcmp(ngValue(), "Custom") == 0,
          "Back: the screen on Customize, Difficulty Custom (%s)", ngValue());
    /* Difficulty: Custom, then the presets and back to the kept draft */
    lt_ext_layout(ml)->curItem = ui_new_game_screen_difficulty();
    frame(0);
    press(LT_PAD_RIGHT);
    CHECK(strcmp(ngValue(), "Easy") == 0 && draftIs(ICO_DIFF_EASY), "Right from Custom: Easy (%s)",
          ngValue());
    press(LT_PAD_LEFT);
    CHECK(strcmp(ngValue(), "Custom") == 0 &&
              ui_new_game_screen_draft()->row[ICO_DIFF_SHADOW_SPEED] == ICO_SPEED_FASTER,
          "Left: Custom again, the kept rows (%s)", ngValue());
    press(LT_PAD_LEFT);
    CHECK(strcmp(ngValue(), "Hard") == 0 && draftIs(ICO_DIFF_HARD), "Left: Hard");
    press(LT_PAD_RIGHT);
    CHECK(strcmp(ngValue(), "Custom") == 0, "Right: Custom");
    /* an edit back to Normal's rows: Normal again */
    cl = custOpen(ml);
    openLink(cl, UI_PAGE_CUSTOMIZE, UI_PAGE_SHADOWS);
    press(LT_PAD_LEFT);
    CHECK(ui__diff_draft_mode() == ICO_DIFF_NORMAL, "Left on Shadow speed: Normal's rows");
    press(LT_PAD_TRIANGLE);
    settle(cl, 60);
    /* Rules: the count greyed while the limit is Off, Permadeath never */
    const int rl = openLink(cl, UI_PAGE_CUSTOMIZE, UI_PAGE_RULES);
    for (int k = 0; k < 4; k++) {
        frame(0);
    }
    const int rn = ui_settings_page_rows(UI_PAGE_RULES, lb, op, lv, 16);
    checkPageFits(UI_PAGE_RULES, "Customize > Rules");
    int lim = -1, scope = -1, perma = -1;
    for (int i = 0; i < rn; i++) {
        lim = op[i] == UI_OPT_DIFF_KNOCK_LIMIT ? i : lim;
        scope = op[i] == UI_OPT_DIFF_KNOCK_SCOPE ? i : scope;
        perma = op[i] == UI_OPT_DIFF_PERMADEATH ? i : perma;
    }
    CHECK(lim >= 0 && scope == lim + 1 && perma == scope + 1,
          "Rules: the limit, its count, Permadeath");
    if (lim >= 0 && scope >= 0 && perma >= 0) {
        CHECK(strcmp(lt_ext_row_text(lv[lim]), "Off") == 0 &&
                  strcmp(lt_ext_row_text(lv[scope]), "Each room") == 0 &&
                  lt_ext_row_dim(lb[scope]) && lt_ext_row_dim(lv[scope]) &&
                  !lt_ext_row_dim(lb[perma]),
              "the limit Off: the count greyed, Permadeath not");
        lt_ext_layout(rl)->curItem = lb[lim];
        frame(0);
        press(LT_PAD_RIGHT);
        CHECK(strcmp(lt_ext_row_text(lv[lim]), "1") == 0 && !lt_ext_row_dim(lb[scope]),
              "Right: a limit of 1, the count no longer greyed");
        press(LT_PAD_LEFT);
        press(LT_PAD_LEFT);
        CHECK(strcmp(lt_ext_row_text(lv[lim]), "9") == 0, "Left twice: 9 (around)");
        lt_ext_layout(rl)->curItem = lb[scope];
        frame(0);
        press(LT_PAD_RIGHT);
        CHECK(strcmp(lt_ext_row_text(lv[scope]), "Whole journey") == 0, "the count: Whole journey");
        lt_ext_layout(rl)->curItem = lb[perma];
        frame(0);
        press(LT_PAD_RIGHT);
        CHECK(strcmp(lt_ext_row_text(lv[perma]), "On") == 0 &&
                  noteStarting(UI_PAGE_RULES, "On: any game over ends this journey") >= 0,
              "Permadeath On, its note");
    }
    press(LT_PAD_TRIANGLE);
    settle(cl, 60);
    press(LT_PAD_TRIANGLE);
    CHECK(settle(ml, 60), "back on the screen");
    /* the confirm: the draft is the journey's */
    IcoDifficulty want = *ui_new_game_screen_draft();
    const int games = s_newGames;
    press(LT_PAD_START);
    CHECK(s_newGames == games + 1, "START: the game starts");
    const IcoDifficulty *a = ico_difficulty_active();
    CHECK(memcmp(a->row, want.row, sizeof(want.row)) == 0 && a->mode == ICO_DIFF_CUSTOM &&
              a->origin == ICO_DIFF_ORIGIN_NEW && ico_difficulty_has_journey() &&
              a->knocks_room == 0 && a->knocks_journey == 0 && a->finished == 0,
          "the journey has the draft's rows, Custom, a New Game's");
    CHECK(ico_difficulty_row(ICO_DIFF_KNOCK_LIMIT) == 9 && ico_difficulty_row(ICO_DIFF_PERMADEATH),
          "the limit and Permadeath in force");
    /* the moved rows never wrote a config key */
    CHECK(ui_settings_save() == 0, "save");
    path(p, sizeof(p), "settings_test.toml");
    IcoToml *t = ico_toml_load(p);
    if (t != NULL) {
        CHECK(!ico_toml_has(t, "gameplay.shadow_speed") && !ico_toml_has(t, "variants.no_hints"),
              "no journey row in the config");
        ico_toml_free(t);
    }
    ico_difficulty_reset();
}

/* a cleared save's New Game+ starts from its rows, kept through the
   vibration screen and back; the title's New Game starts at Normal */
static void testClearedSave(void)
{
    IcoDifficulty hard, custom;
    ngSetup();
    ico_difficulty_preset(ICO_DIFF_HARD, &hard);
    ico_difficulty_begin(&hard); /* the loaded save's record: a journey */
    int ml = ngOpen(1);
    CHECK(strcmp(ngValue(), "Hard") == 0 && draftIs(ICO_DIFF_HARD) && !ui__diff_has_custom(),
          "a cleared Hard save: the draft Hard (%s)", ngValue());
    CHECK(!ico_difficulty_has_journey(), "the screen's reset: Normal in force, no journey");
    press(LT_PAD_TRIANGLE);
    CHECK(settle(fxLayout(9), 60), "Triangle: the vibration screen");
    ml = ngOpen(1);
    CHECK(strcmp(ngValue(), "Hard") == 0, "again from the vibration screen: still Hard");
    press(LT_PAD_TRIANGLE);
    settle(fxLayout(9), 60);
    /* a customized save: Custom offered from the start */
    ico_difficulty_preset(ICO_DIFF_NORMAL, &custom);
    custom.row[ICO_DIFF_YORDA_TRIPS] = 1;
    ico_difficulty_begin(&custom);
    ml = ngOpen(1);
    CHECK(strcmp(ngValue(), "Custom") == 0 && ui__diff_has_custom() &&
              ui_new_game_screen_draft()->row[ICO_DIFF_YORDA_TRIPS] == 1,
          "a cleared Custom save: Custom, its rows (%s)", ngValue());
    press(LT_PAD_TRIANGLE);
    settle(fxLayout(9), 60);
    /* the title's New Game */
    ml = ngOpen(0);
    CHECK(strcmp(ngValue(), "Normal") == 0 && draftIs(ICO_DIFF_NORMAL) && !ui__diff_has_custom(),
          "the title's New Game: Normal (%s)", ngValue());
    (void)ml;
    press(LT_PAD_TRIANGLE);
    settle(fxLayout(9), 60);
    gFlagGameClear = 0;
    ico_difficulty_reset();
}

/* the screen's notes (the four modes', Customize's, and Customize's Mirror
   mode and New Game+ notes) fit its two lines in
   every table; the moved rows' notes on Customize's pages carry no
   achievements tail */
static void testNotes(void)
{
    static const int kNotes[] = {
        UI_STR_DIFF_EASY_NOTE,       UI_STR_DIFF_NORMAL_NOTE,    UI_STR_DIFF_HARD_NOTE,
        UI_STR_DIFF_CUSTOM_NOTE,     UI_STR_DIFF_CUSTOMIZE_NOTE, UI_STR_DIFF_LOCKED_NOTE,
        UI_STR_DIFF_NO_SHADOWS_NOTE, UI_STR_MIRROR_SCREEN,       UI_STR_NEWGAME_PLUS_SCREEN};
    static const UiSettingsPage kPages[3] = {UI_PAGE_SHADOWS, UI_PAGE_COMBAT, UI_PAGE_RULES};
    ngSetup();
    for (int lang = 0; lang < UI_LANG_TABLES; lang++) {
        ui_set_language((UiLang)lang);
        for (unsigned k = 0; k < sizeof(kNotes) / sizeof(kNotes[0]); k++) {
            char buf[256];
            ui_settings_wrap_note(kNotes[k], buf, sizeof(buf));
            const char *nl = strchr(buf, '\n');
            CHECK(nl == NULL || strchr(nl + 1, '\n') == NULL,
                  "language %d note %d: at most two lines (%s)", lang, kNotes[k], buf);
        }
    }
    ui_set_language(UI_LANG_EN);
    for (int p = 0; p < 3; p++) {
        for (int i = 0; i < 16; i++) {
            const int str = ui_settings_page_note_str(kPages[p], i);
            CHECK(str < 0 || (strstr(ui_str((UiStrId)str), "chievements") == NULL),
                  "page %d note %d: no achievements tail (%s)", kPages[p], i,
                  str < 0 ? "" : ui_str((UiStrId)str));
        }
    }
}

/* the Difficulty link's label on Gameplay, -1 for none */
static int gameLink(void)
{
    int labels[24], opts[24];
    const int n = ui_settings_page_rows(UI_PAGE_GAMEPLAY, labels, opts, NULL, 24);
    for (int i = 0; i < n; i++) {
        if (opts[i] == UI_OPT_LINK &&
            lt_ext_prop(labels[i])->right == ui_settings_page_layout(UI_PAGE_CUSTOMIZE)) {
            return labels[i];
        }
    }
    return -1;
}

static void testReadOnly(void)
{
    IcoDifficulty hard;
    int lb[16], op[16], lv[16];

    /* from the title: no link */
    int mainL = enterMain(1);
    int gameL = openPage(mainL, -1, UI_PAGE_GAMEPLAY);
    for (int k = 0; k < 4; k++) {
        frame(0);
    }
    CHECK(gameLink() >= 0 && !ui_settings_row_shown(gameLink()),
          "the title: Gameplay has no Difficulty link");

    /* from the pause menu, a Hard journey in force */
    ico_difficulty_reset();
    mainL = enterMain(0);
    ico_difficulty_preset(ICO_DIFF_HARD, &hard);
    hard.row[ICO_DIFF_SHADOW_SPEED] = ICO_SPEED_FASTEST;
    ico_difficulty_begin(&hard);
    gameL = openPage(mainL, -1, UI_PAGE_GAMEPLAY);
    for (int k = 0; k < 4; k++) {
        frame(0);
    }
    const int link = gameLink();
    CHECK(link >= 0 && ui_settings_row_shown(link) &&
              strcmp(lt_ext_row_text(link), ui_str(UI_STR_DIFF_LINK)) == 0,
          "the pause menu: Gameplay has the Difficulty link");
    const int cl = openLink(gameL, UI_PAGE_GAMEPLAY, UI_PAGE_CUSTOMIZE);
    CHECK(ui__diff_readonly(), "opened from Gameplay: read-only");
    const int sl = openLink(cl, UI_PAGE_CUSTOMIZE, UI_PAGE_SHADOWS);
    for (int k = 0; k < 4; k++) {
        frame(0);
    }
    const int sn = ui_settings_page_rows(UI_PAGE_SHADOWS, lb, op, lv, 16);
    CHECK(sn == 8 && op[0] == UI_OPT_SHADOW_SPEED &&
              strcmp(lt_ext_row_text(lv[0]), ui_str(UI_STR_VAL_SPEED_FASTEST)) == 0,
          "the journey's rows (Fastest, not the draft's Original): %s",
          sn > 0 ? lt_ext_row_text(lv[0]) : "");
    for (int i = 0; i + 1 < sn; i++) {
        CHECK(lt_ext_row_dim(lb[i]) && lt_ext_row_dim(lv[i]), "row %d greyed", i);
    }
    int n = noteStarting(UI_PAGE_SHADOWS, ui_str(UI_STR_DIFF_LOCKED_NOTE));
    CHECK(n >= 0 && !lt_ext_prop(n)->masked, "the note: chosen when the journey began");
    CHECK(ui__diff_note(UI_OPT_DIFF_NO_SHADOWS) == UI_STR_DIFF_LOCKED_NOTE,
          "No Shadows off: the locked note");
    ico_difficulty_set_row(ICO_DIFF_NO_SHADOWS, 1);
    CHECK(ui__diff_note(UI_OPT_DIFF_NO_SHADOWS) == UI_STR_DIFF_NO_SHADOWS_NOTE,
          "No Shadows on: its own note (the story warning)");
    ico_difficulty_set_row(ICO_DIFF_NO_SHADOWS, 0);
    press(LT_PAD_RIGHT);
    press(LT_PAD_LEFT);
    CHECK(ico_difficulty_row(ICO_DIFF_SHADOW_SPEED) == ICO_SPEED_FASTEST &&
              strcmp(lt_ext_row_text(lv[0]), ui_str(UI_STR_VAL_SPEED_FASTEST)) == 0 &&
              ico_difficulty_active()->mode == ICO_DIFF_CUSTOM,
          "steps are ignored (%s)", lt_ext_row_text(lv[0]));
    /* every page: the journey's values (Hard's limit of 3 on Rules), all greyed */
    press(LT_PAD_TRIANGLE);
    CHECK(settle(cl, 60), "Back: Customize");
    const int rl = openLink(cl, UI_PAGE_CUSTOMIZE, UI_PAGE_RULES);
    for (int k = 0; k < 4; k++) {
        frame(0);
    }
    const int rn = ui_settings_page_rows(UI_PAGE_RULES, lb, op, lv, 16);
    for (int i = 0; i < rn; i++) {
        if (op[i] == UI_OPT_DIFF_KNOCK_LIMIT) {
            CHECK(strcmp(lt_ext_row_text(lv[i]), "3") == 0, "Hard's limit, 3 (%s)",
                  lt_ext_row_text(lv[i]));
        }
        if (op[i] == UI_OPT_DIFF_KNOCK_SCOPE || op[i] == UI_OPT_DIFF_PERMADEATH) {
            CHECK(lt_ext_row_dim(lb[i]) && lt_ext_row_dim(lv[i]), "Rules row %d greyed", i);
        }
    }
    (void)rl;
    checkPageFits(UI_PAGE_RULES, "Customize > Rules (read-only)");
    press(LT_PAD_TRIANGLE);
    CHECK(settle(cl, 60), "Back: Customize");
    press(LT_PAD_TRIANGLE);
    CHECK(settle(gameL, 60) && lt_ext_layout(gameL)->curItem == link,
          "Back from Customize: Gameplay, on the Difficulty link (%d)", current_layout_id);
    (void)sl;

    /* the New Game screen's pages are the draft's again */
    ngSetup();
    ico_difficulty_begin(&hard);
    const int ml = ngOpen(0);
    const int ncl = custOpen(ml);
    CHECK(!ui__diff_readonly(), "from the New Game screen: not read-only");
    const int nsl = openLink(ncl, UI_PAGE_CUSTOMIZE, UI_PAGE_SHADOWS);
    for (int k = 0; k < 4; k++) {
        frame(0);
    }
    ui_settings_page_rows(UI_PAGE_SHADOWS, lb, op, lv, 16);
    CHECK(strcmp(lt_ext_row_text(lv[0]), ui_str(UI_STR_VAL_ORIGINAL)) == 0 &&
              !lt_ext_row_dim(lb[0]) && !lt_ext_row_dim(lv[0]),
          "the draft's Original, not greyed (%s)", lt_ext_row_text(lv[0]));
    (void)nsl;
    ico_difficulty_reset();
}

/* the pause menu's journey line text and the listener's pop-ups (the refusal's alone) */
static void testNoPopups(void)
{
    IcoDifficulty d;
    char line[96], want[96];

    ngSetup();
    ui_settings_install(); /* registers the listener (a no-op when built) */
    ico_difficulty_reset();
    ui__diff_line_text(line, sizeof(line));
    CHECK(strcmp(line, ui_str(UI_STR_DIFF_NORMAL)) == 0, "Normal: %s", line);
    ico_difficulty_preset(ICO_DIFF_HARD, &d); /* Hard: the limit is 3 in each room */
    ico_difficulty_begin(&d);
    ui__diff_line_text(line, sizeof(line));
    snprintf(want, sizeof(want), "%s 0 / 3", ui_str(UI_STR_DIFF_HARD));
    CHECK(strcmp(line, want) == 0, "Hard: %s (want %s)", line, want);
    ui_popup_reset();
    CHECK(!ui_popup_active(), "no pop-up to begin with");
    /* a counted knock-down short of the limit: the log line, no pop-up (the
       only pop-up that appears by itself during play is an achievement) */
    CHECK(ico_difficulty_knockdown(1, 0, 0) == 0, "counted");
    CHECK(!ui_popup_active(), "the first knock-down raises no pop-up (%s)",
          ui_popup_active() ? ui_popup_title() : "");
    /* the pause menu's line carries the count instead */
    ui__diff_line_text(line, sizeof(line));
    snprintf(want, sizeof(want), "%s 1 / 3", ui_str(UI_STR_DIFF_HARD));
    CHECK(strcmp(line, want) == 0, "the journey line keeps the count: %s (want %s)", line, want);
    ico_difficulty_tick(1, 0, 0); /* back on his feet */
    CHECK(ico_difficulty_knockdown(1, 0, 0) == 0, "the second is counted");
    CHECK(!ui_popup_active(), "the second raises no pop-up (%s)",
          ui_popup_active() ? ui_popup_title() : "");
    /* the one at the limit: no pop-up, the game over follows */
    ico_difficulty_tick(1, 0, 0);
    CHECK(ico_difficulty_knockdown(1, 0, 0) == 1, "the limit");
    CHECK(!ui_popup_active(), "no pop-up at the limit");
    ico_difficulty_game_over();
    CHECK(!ui_popup_active(), "no pop-up at the game over");
    /* a Permadeath journey ending (its game over, or the knock-down limit
       reached): none either */
    ico_difficulty_notify(ICO_DIFF_EV_ENDED, 0, 0);
    CHECK(!ui_popup_active(), "the end raises no pop-up (%s)",
          ui_popup_active() ? ui_popup_title() : "");
    /* the Continue list's refusal answers the player's own choice: its
       pop-up stays */
    ico_difficulty_notify(ICO_DIFF_EV_REFUSED, 0, 0);
    CHECK(ui_popup_active() && strstr(ui_popup_title(), ui_str(UI_STR_DIFF_TOAST_ENDED)) != NULL,
          "the refusal's pop-up (%s)", ui_popup_active() ? ui_popup_title() : "");
    ui_popup_reset();
    ico_difficulty_reset();
}

/* the left stick pushed to x (0 left, 255 right) for ticks frames, then
   let go: no d-pad bit in the word, only the stick */
static void stickX(int x, int ticks)
{
    for (int k = 0; k < 3; k++) {
        frame(0);
    }
    pad[0].ana[2] = (unsigned char)x;
    for (int k = 0; k < ticks; k++) {
        frame(0);
    }
    pad[0].ana[2] = 128;
    for (int k = 0; k < 3; k++) {
        frame(0);
    }
}

/* the owner's play test: the stick's left and right step Difficulty as the
   d-pad does (one step a push, held or not, the mode wrapping as a Settings
   row that wraps); Customize's rows (Mirror mode among them) keep taking it */
static void testStick(void)
{
    ngSetup();
    const int ml = ngOpen(0);
    LtProp *l = lt_ext_layout(ml);
    stickX(255, 1);
    CHECK(l->curItem == ui_new_game_screen_difficulty() && ui__diff_draft_mode() == ICO_DIFF_HARD &&
              draftIs(ICO_DIFF_HARD),
          "stick right: Hard (%s)", ico_difficulty_mode_name(ui__diff_draft_mode()));
    stickX(255, 60);
    CHECK(ui__diff_draft_mode() == ICO_DIFF_EASY,
          "stick right held 60 ticks: one step, Easy around (%s)",
          ico_difficulty_mode_name(ui__diff_draft_mode()));
    stickX(0, 1);
    CHECK(ui__diff_draft_mode() == ICO_DIFF_HARD && l->curItem == ui_new_game_screen_difficulty(),
          "stick left: Hard again, the cursor still on Difficulty (%s)",
          ico_difficulty_mode_name(ui__diff_draft_mode()));
    stickX(0, 1);
    CHECK(ui__diff_draft_mode() == ICO_DIFF_NORMAL, "stick left: Normal");
    CHECK(!ico_difficulty_has_journey() && ico_difficulty_active()->mode == ICO_DIFF_NORMAL,
          "the stick changes nothing in force before the confirm");
    /* Customize: the stick on Mirror mode toggles it, Difficulty stays */
    const int cl = custOpen(ml);
    {
        int lb[8], op[8], lv[8];
        const int cn = ui_settings_page_rows(UI_PAGE_CUSTOMIZE, lb, op, lv, 8);
        CHECK(cn == 6 && op[3] == UI_OPT_NEWGAME_MIRROR, "Customize's Mirror mode row (%d)", cn);
        if (cn == 6) {
            lt_ext_layout(cl)->curItem = lb[3];
            frame(0);
            stickX(255, 1);
            CHECK(ui__newgame_value(UI_OPT_NEWGAME_MIRROR, 0) == 1 &&
                      strcmp(lt_ext_row_text(lv[3]), "On") == 0,
                  "stick right on Mirror mode: On (%s)", lt_ext_row_text(lv[3]));
            stickX(0, 1);
            CHECK(ui__newgame_value(UI_OPT_NEWGAME_MIRROR, 0) == 0, "stick left: Off");
            CHECK(ui__diff_draft_mode() == ICO_DIFF_NORMAL,
                  "Mirror mode's stick leaves Difficulty");
            lt_ext_layout(cl)->curItem = lb[0];
            frame(0);
        }
    }
    /* a Customize page's row (an ordinary Settings page) steps by the stick too */
    const int sl = openLink(cl, UI_PAGE_CUSTOMIZE, UI_PAGE_SHADOWS);
    int lb[16], op[16];
    const int sn = ui_settings_page_rows(UI_PAGE_SHADOWS, lb, op, NULL, 16);
    CHECK(sn > 0 && op[0] == UI_OPT_SHADOW_SPEED && lt_ext_layout(sl)->curItem == lb[0],
          "Shadows on Shadow speed");
    stickX(255, 1);
    CHECK(ui_new_game_screen_draft()->row[ICO_DIFF_SHADOW_SPEED] == ICO_SPEED_FASTER &&
              ui__diff_draft_mode() == ICO_DIFF_CUSTOM,
          "stick right on Shadow speed: Faster, the draft Custom");
    press(LT_PAD_TRIANGLE);
    settle(cl, 60);
    press(LT_PAD_TRIANGLE);
    CHECK(settle(ml, 60), "back on the screen");
    ico_difficulty_reset();
}

/* Customize's Mirror mode and New Game+ (every difficulty): no row of the
   draft (ui__diff_row -1), routed as one (ui__diff_opt); a step toggles the
   screen's choice with its line and leaves the draft, its mode and a kept
   Custom draft; Difficulty stepped keeps both; the confirm applies them.
   The pause menu's view shows the journey's own values greyed with the
   locked note and refuses a step (gFlagGameClear and the run's mirror value
   untouched). */
static void testScreenRows(void)
{
    char log[2048];
    static const int kOpt[2] = {UI_OPT_NEWGAME_MIRROR, UI_OPT_NEWGAME_PLUS};
    for (int k = 0; k < 2; k++) {
        CHECK(ui__diff_row(kOpt[k]) == -1 && ui__diff_opt(kOpt[k]) && ui__diff_shown(kOpt[k]),
              "option %d: no row of the draft, routed as Customize's", kOpt[k]);
    }
    ngSetup();
    ico_opt_set_mirror(0);
    int ml = ngOpen(0);
    const int cl = custOpen(ml);
    int lb[8], op[8], lv[8];
    const int cn = ui_settings_page_rows(UI_PAGE_CUSTOMIZE, lb, op, lv, 8);
    CHECK(cn == 6 && op[3] == UI_OPT_NEWGAME_MIRROR && op[4] == UI_OPT_NEWGAME_PLUS &&
              op[5] == UI_OPT_BACK && lv[3] >= 0 && lv[4] >= 0,
          "Customize: Shadows, Combat, Rules, Mirror mode, New Game+, Back (%d)", cn);
    if (cn != 6) {
        return;
    }
    checkPageFits(UI_PAGE_CUSTOMIZE, "Customize");
    CHECK(strcmp(lt_ext_row_text(lv[3]), "Off") == 0 &&
              strcmp(lt_ext_row_text(lv[4]), "Off") == 0 && !lt_ext_row_dim(lb[3]) &&
              !lt_ext_row_dim(lb[4]),
          "a title New Game: both Off, not greyed");
    CHECK(ui__diff_note(UI_OPT_NEWGAME_MIRROR) == UI_STR_MIRROR_SCREEN &&
              ui__diff_note(UI_OPT_NEWGAME_PLUS) == UI_STR_NEWGAME_PLUS_SCREEN,
          "their own notes");
    /* a Custom draft kept aside first: the two rows leave it */
    const int sl = openLink(cl, UI_PAGE_CUSTOMIZE, UI_PAGE_SHADOWS);
    (void)sl;
    press(LT_PAD_RIGHT); /* Shadow speed Faster: Custom */
    press(LT_PAD_TRIANGLE);
    CHECK(settle(cl, 60) && ui__diff_draft_mode() == ICO_DIFF_CUSTOM, "a Custom draft");
    IcoDifficulty before = *ui_new_game_screen_draft();
    lt_ext_layout(cl)->curItem = lb[3];
    frame(0);
    errCapture();
    press(LT_PAD_RIGHT);
    errRelease(log, sizeof(log));
    CHECK(strcmp(lt_ext_row_text(lv[3]), "On") == 0 &&
              strstr(log, "newgame: Customize: Mirror mode on (Difficulty stays custom)") != NULL,
          "Right on Mirror mode: On, its line (\"%s\")", log);
    lt_ext_layout(cl)->curItem = lb[4];
    frame(0);
    press(LT_PAD_LEFT);
    CHECK(strcmp(lt_ext_row_text(lv[4]), "On") == 0 && gFlagGameClear == 0 && ico_opt_mirror() == 0,
          "Left on New Game+: On; nothing applied before the start");
    CHECK(memcmp(ui_new_game_screen_draft(), &before, sizeof(before)) == 0 &&
              ui__diff_draft_mode() == ICO_DIFF_CUSTOM && ui__diff_has_custom(),
          "the draft, its mode and the kept Custom draft untouched");
    press(LT_PAD_TRIANGLE);
    CHECK(settle(ml, 60), "Back: the screen");
    /* Difficulty to Hard keeps both */
    lt_ext_layout(ml)->curItem = ui_new_game_screen_difficulty();
    frame(0);
    press(LT_PAD_LEFT); /* from Custom: Hard */
    CHECK(strcmp(ngValue(), "Hard") == 0 && draftIs(ICO_DIFF_HARD), "Left: Hard (%s)", ngValue());
    CHECK(ui__newgame_value(UI_OPT_NEWGAME_MIRROR, 0) == 1 &&
              ui__newgame_value(UI_OPT_NEWGAME_PLUS, 0) == 1,
          "Difficulty stepped (%s): Mirror mode and New Game+ kept", ngValue());
    press(LT_PAD_START);
    CHECK(ico_opt_mirror() == 1 && gFlagGameClear == 1, "START: both applied");
    CHECK(ui__newgame_value(UI_OPT_NEWGAME_MIRROR, 1) == 1 &&
              ui__newgame_value(UI_OPT_NEWGAME_PLUS, 1) == 1,
          "the journey's values: the run's mirror value, the cleared flag");

    /* the pause menu's view: the journey's values, greyed, the locked note,
       a step refused with its line */
    const int mainL = enterMain(0);
    int gameL = openPage(mainL, -1, UI_PAGE_GAMEPLAY);
    for (int k = 0; k < 4; k++) {
        frame(0);
    }
    ico_opt_set_mirror(1);
    gFlagGameClear = 0;
    const int rcl = openLink(gameL, UI_PAGE_GAMEPLAY, UI_PAGE_CUSTOMIZE);
    for (int k = 0; k < 4; k++) {
        frame(0);
    }
    CHECK(ui_settings_page_rows(UI_PAGE_CUSTOMIZE, lb, op, lv, 8) == 6, "Customize's rows again");
    CHECK(ui__diff_readonly(), "from Gameplay: read-only");
    CHECK(strcmp(lt_ext_row_text(lv[3]), ui_str(UI_STR_ON)) == 0 &&
              strcmp(lt_ext_row_text(lv[4]), ui_str(UI_STR_OFF)) == 0,
          "the journey's values: mirrored, no New Game+ (%s, %s)", lt_ext_row_text(lv[3]),
          lt_ext_row_text(lv[4]));
    CHECK(lt_ext_row_dim(lb[3]) && lt_ext_row_dim(lv[3]) && lt_ext_row_dim(lb[4]) &&
              lt_ext_row_dim(lv[4]),
          "both greyed");
    CHECK(ui__diff_note(UI_OPT_NEWGAME_MIRROR) == UI_STR_DIFF_LOCKED_NOTE &&
              ui__diff_note(UI_OPT_NEWGAME_PLUS) == UI_STR_DIFF_LOCKED_NOTE,
          "the note: chosen when the journey began");
    const int keepMirror = ui__newgame_value(UI_OPT_NEWGAME_MIRROR, 0);
    lt_ext_layout(rcl)->curItem = lb[4];
    frame(0);
    errCapture();
    press(LT_PAD_RIGHT);
    errRelease(log, sizeof(log));
    CHECK(gFlagGameClear == 0 && strcmp(lt_ext_row_text(lv[4]), ui_str(UI_STR_OFF)) == 0 &&
              strstr(log, "new_game_plus not stepped: chosen when the journey began") != NULL,
          "a step on New Game+ refused, the flag untouched (\"%s\")", log);
    lt_ext_layout(rcl)->curItem = lb[3];
    frame(0);
    press(LT_PAD_LEFT);
    CHECK(ico_opt_mirror() == 1 && ui__newgame_value(UI_OPT_NEWGAME_MIRROR, 0) == keepMirror,
          "a step on Mirror mode refused, the run's value and the screen's choice untouched");
    press(LT_PAD_TRIANGLE);
    CHECK(settle(gameL, 60), "Back: Gameplay");
    gFlagGameClear = 0;
    ico_opt_set_mirror(0);
    ico_difficulty_reset();
}

/* the New Game screen's Start with New Game+ chosen or not (the journey's
   gFlagGameClear) */
static void ngStart(int plus)
{
    const int ml = ngOpen(gFlagGameClear);
    if (ui__newgame_value(UI_OPT_NEWGAME_PLUS, 0) != plus) {
        ui__newgame_step(UI_OPT_NEWGAME_PLUS);
    }
    lt_ext_layout(ml)->curItem = ui_new_game_screen_difficulty();
    frame(0);
    press(LT_PAD_START);
    CHECK(gFlagGameClear == plus, "Start with New Game+ %d: the flag %d", plus, gFlagGameClear);
}

/* New Game+ across saves on the North American disc and the 2001 discs,
   whose game block has no gFlagGameClear: layout_action.c's save step keeps
   it per slot (ico_new_game_plus_slot_saved, called here as that step
   does), a later run's Continue takes the slot's own (_loaded, as both load
   twins do), a first journey's save loads as one after a New Game+ game,
   and the title clears a journey's flag, so the screen starts Off. On the
   other discs the title leaves the flag to the game's own rule. */
static void testNewGamePlusKept(void)
{
    const char *slug = ico_region_cur()->slug;
    ngSetup();
    if (!ICO_NTSCAUG6JUN26) {
        gFlagGameClear = 1;
        ui_settings_title_mask(1);
        CHECK(gFlagGameClear == 1, "%s: the title leaves gFlagGameClear to the game", slug);
        gFlagGameClear = 0;
        return;
    }
    /* a first journey saved in slot 4, a New Game+ journey in slot 2 */
    ngStart(0);
    CHECK(ico_new_game_plus_slot_saved(4, 0xAB04u, gFlagGameClear) == 0, "%s: slot 4 saved", slug);
    ui_settings_title_mask(1);
    ngStart(1);
    CHECK(ico_new_game_plus_slot_saved(2, 0xAB02u, gFlagGameClear) == 0, "%s: slot 2 saved", slug);
    /* the program started again: the flag's initial 0, config.toml read
       again; the title, then Continue on slot 2 */
    gFlagGameClear = 0;
    char p[1100];
    path(p, sizeof(p), "settings_test.toml");
    ico_config_reset(p, "");
    ico_opt_reload();
    ui_settings_title_mask(1);
    gFlagGameClear = ico_new_game_plus_slot_loaded(2, 0xAB02u);
    CHECK(gFlagGameClear == 1 && ui__newgame_value(UI_OPT_NEWGAME_PLUS, 1) == 1,
          "%s: the New Game+ save continued in a new run: New Game+ (%d)", slug, gFlagGameClear);
    /* back at the title: the journey's flag cleared, the screen Off */
    ui_settings_title_mask(1);
    CHECK(gFlagGameClear == 0, "%s: the title clears a journey's New Game+", slug);
    ngOpen(gFlagGameClear);
    CHECK(ui__newgame_value(UI_OPT_NEWGAME_PLUS, 0) == 0,
          "%s: the screen after a New Game+ journey starts Off", slug);
    press(LT_PAD_TRIANGLE);
    settle(fxLayout(9), 60);
    /* a New Game+ game, then Continue on the first journey's save: no New
       Game+ (with or without the title between) */
    ngStart(1);
    gFlagGameClear = ico_new_game_plus_slot_loaded(4, 0xAB04u);
    CHECK(gFlagGameClear == 0, "%s: a first journey continued after a New Game+ game", slug);
    gFlagGameClear = 1;
    ui_settings_title_mask(1);
    gFlagGameClear = ico_new_game_plus_slot_loaded(4, 0xAB04u);
    CHECK(gFlagGameClear == 0, "%s: the same through the title", slug);
    /* a save from elsewhere (no entry, another sum): a first journey */
    CHECK(ico_new_game_plus_slot_loaded(2, 0x9999u) == 0 &&
              ico_new_game_plus_slot_loaded(6, 1u) == 0,
          "%s: no entry for the save: no New Game+", slug);
    gFlagGameClear = 0;
    ico_opt_set_mirror(0);
    ico_difficulty_reset();
}

int main(int argc, char **argv)
{
    snprintf(s_dir, sizeof(s_dir), "%s", argc > 1 ? argv[1] : ".");
    setEnv("LC_ALL", NULL);
    setEnv("LANG", "en_GB.UTF-8");
    const char *slug = argc > 2 ? argv[2] : "pal";
    CHECK(ico_region_select(slug) == 0, "the %s disc", slug);
    testPresets();
    testStick();
    testCustomize();
    testClearedSave();
    testReadOnly();
    testScreenRows();
    testNewGamePlusKept();
    testNoPopups();
    testNotes();
    gFlagGameClear = 0;
    ico_opt_set_ui_language(-1);
    CHECK(ico_region_select("pal") == 0, "the European disc again");
    printf("settings_difficulty_test %s: %s\n", slug, failures ? "failed" : "ok");
    return failures ? 1 : 0;
}
