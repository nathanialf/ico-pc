/* settings_adapter_test.c: Options > Graphics > Graphics card
 * (settings_graphics.c, ui_settings_set_adapter_names), over the shared
 * fixture (settings_fixture.h) with a fake UiGraphicsHost:
 * - no card names and one name: the row hidden, and with one renderer the
 *   Graphics link too; two names: the link shows (one renderer: the
 *   Graphics API row hidden), the row shows with its words and note, the
 *   page fits;
 * - Right goes round Automatic and the names, writing [video] adapter
 *   ("" for Automatic), and leaving the page writes the file;
 * - a saved name the list lacks shows as written and steps from
 *   Automatic;
 * - Apply: hidden on the card running and on Automatic when Automatic
 *   picks it, shown on another card; Cross asks the host for the renderer
 *   running on that card; Keep writes it; Revert asks for the card before
 *   and puts the value back; the countdown hides the row; Automatic on a
 *   run started on another card asks for "" (Automatic); a card that did
 *   not start is the card popup and the value the page found back;
 * - the keep countdown after a long switch (settings.h
 *   UI_GFX_KEEP_LONG_SWITCH_SECONDS, the host's switchSeconds): a switch
 *   of 200 s waits for the first button with its own note, a thousand
 *   vsyncs switch nothing back, a button (Down) starts the 10 s, which run
 *   out as before; a switch of exactly the bound counts at once;
 * - a tap anywhere on the touch screen starts the waiting countdown too
 *   (a tap before the switch does not);
 * - Android's two renderers (Vulkan, OpenGL ES): the Graphics API row's
 *   values, Automatic on Vulkan, and the rc remote's graphics-api through
 *   the row's own Apply and Keep;
 * - the strings, translated in every language;
 * - issue 243: the Graphics API row's word and note when the device in
 *   use draws with the processor (Automatic on Vulkan and moved on to
 *   OpenGL, a renderer chosen and running; none on a graphics chip or on a
 *   renderer stepped to), the start's notice for each cause (soft_notice.h: the
 *   flag, the Terminal line with the device's group, the Chromebook off
 *   and on again, the log), each fitting a popup and translated in every
 *   language; no language tells the player to shut Linux down or to type a
 *   restart line;
 * - the Graphics driver page's note after a loss on the phone's own driver
 *   (three lines and more in every language): it stands higher by its
 *   lines past two and ends inside the screen, under the page's rows; on
 *   the other discs too;
 * - every popup the port pushes, in every language, on the other discs
 *   too: the box inside the screen, every line of the title and the body
 *   inside the box, the text whole (testPopupsFit).
 * CPU only.  Exit 0 on success, 1 on a failure. */
#include "settings_fixture.h"
#include "popup.h"
#include "settings_backup.h"   /* ui__settings_fmt */
#include "settings_graphics.h" /* ui__gfx_api_note */
#include "settings_wrap.h"     /* ui__settings_wrap_text */
#include "soft_notice.h"
#include "pointer.h"  /* a tap on the touch screen */
#include "ui_mouse.h" /* the pointer on a row */

static const char *const kCards[] = {"NVIDIA GeForce RTX 3060 Laptop GPU",
                                     "Intel(R) UHD Graphics 630"};

/* the fake host: Vulkan on s_card */
static char s_card[256];
static char s_askedName[16][16], s_askedCard[16][256];
static int s_askedWhy[16];
static int s_begins, s_kepts;
static int s_answer = UI_GFX_SWITCH_DONE;

static const char *s_fakeRun = "vulkan";

static const char *fakeRunning(void)
{
    return s_fakeRun;
}

/* Automatic's renderer of this run, where it moved on from Vulkan */
static const char *fakeAutomatic(void)
{
    return s_fakeRun;
}

static const char *fakeRunningAdapter(void)
{
    return s_card;
}

static int fakeBegin(const char *name, const char *adapter, int why)
{
    const int i = s_begins < 16 ? s_begins : 15;
    snprintf(s_askedName[i], sizeof(s_askedName[i]), "%s", name);
    snprintf(s_askedCard[i], sizeof(s_askedCard[i]), "%s", adapter != NULL ? adapter : "(null)");
    s_askedWhy[i] = why;
    s_begins++;
    if (s_answer == UI_GFX_SWITCH_DONE) {
        /* "" is Automatic: the first card here */
        snprintf(s_card, sizeof(s_card), "%s",
                 adapter != NULL && adapter[0] != '\0' ? adapter : kCards[0]);
    }
    return s_answer;
}

static int fakePoll(void)
{
    return UI_GFX_SWITCH_DONE;
}

static void fakeKept(void)
{
    s_kepts++;
}

static const UiGraphicsHost kHost = {fakeRunning, fakeBegin, fakePoll,
                                     fakeKept,    NULL,      fakeRunningAdapter};

/* the last switch's time (UiGraphicsHost.switchSeconds) */
static double s_switchSecs;

static double fakeSwitchSeconds(void)
{
    return s_switchSecs;
}

static const UiGraphicsHost kHostTimed = {
    fakeRunning, fakeBegin, fakePoll, fakeKept, NULL, fakeRunningAdapter, fakeSwitchSeconds};

static int rowOn(UiSettingsOpt opt)
{
    const int row = ui_settings_row_of(UI_PAGE_GRAPHICS, opt);
    return row >= 0 && !lt_ext_prop(row)->defaultMask;
}

static const char *value(void)
{
    return ui_settings_value_text(UI_OPT_GRAPHICS_ADAPTER);
}

/* the row's value is name, or name cut to fit the row with an ellipsis
   (U+2026, three bytes) at its end */
static int valueIs(const char *name)
{
    const char *v = value();
    size_t n = strlen(v);
    if (strcmp(v, name) == 0) {
        return 1;
    }
    if (n >= 3 && (unsigned char)v[n - 3] == 0xE2 && (unsigned char)v[n - 2] == 0x80 &&
        (unsigned char)v[n - 1] == 0xA6) {
        return strncmp(v, name, n - 3) == 0;
    }
    return 0;
}

/* the first 15 bytes of a translated string (whole UTF-8 sequences) for
   noteStarting */
static const char *head15(const char *s)
{
    static char buf[16];
    size_t n = strlen(s) < 15 ? strlen(s) : 15;
    while (n > 0 && ((unsigned char)s[n] & 0xC0) == 0x80) {
        n--;
    }
    memcpy(buf, s, n);
    buf[n] = '\0';
    return buf;
}

static const char *key(void)
{
    return ico_config_get_string("video.adapter", "?");
}

static void vsyncs(int n)
{
    for (int i = 0; i < n; i++) {
        ui_settings_vsync();
    }
}

static void testRow(void)
{
    static const char *const kOne[] = {"vulkan"};
    char p[1100];

    ui_settings_set_graphics_host(NULL);
    ui_settings_set_backend_names(kOne, 1);
    ui_settings_set_adapter_names(NULL, 0, NULL, NULL);
    useConfig("version = 1\n");
    int mainL = enterMain(1);
    frame(0);
    int link = mainLink(UI_PAGE_GRAPHICS);
    CHECK(link >= 0 && !ui_settings_row_shown(link), "no cards, one renderer: no Graphics link");
    CHECK(!ui_settings_opt_shown(UI_OPT_GRAPHICS_ADAPTER), "no cards: no row");
    ui_settings_set_adapter_names(kCards, 1, kCards[0], kCards[0]);
    mainL = enterMain(1);
    frame(0);
    link = mainLink(UI_PAGE_GRAPHICS);
    CHECK(link >= 0 && !ui_settings_row_shown(link), "one card, one renderer: no Graphics link");
    CHECK(!ui_settings_opt_shown(UI_OPT_GRAPHICS_ADAPTER), "one card: no row");

    /* two cards: the link, the row, no Graphics API row with one renderer */
    ui_settings_set_adapter_names(kCards, 2, kCards[0], kCards[0]);
    mainL = enterMain(1);
    frame(0);
    link = mainLink(UI_PAGE_GRAPHICS);
    CHECK(link >= 0 && ui_settings_row_shown(link), "two cards: the Graphics link shows");
    const int pageL = openPage(mainL, -1, UI_PAGE_GRAPHICS);
    const int row = ui_settings_row_of(UI_PAGE_GRAPHICS, UI_OPT_GRAPHICS_ADAPTER);
    CHECK(row >= 0 && rowOn(UI_OPT_GRAPHICS_ADAPTER) &&
              strcmp(lt_ext_row_text(row), ui_str(UI_STR_OPT_GRAPHICS_ADAPTER)) == 0,
          "the Graphics card row");
    CHECK(!ui_settings_opt_shown(UI_OPT_GRAPHICS_API) && !rowOn(UI_OPT_GRAPHICS_API),
          "one renderer: no Graphics API row");
    CHECK(noteStarting(UI_PAGE_GRAPHICS, head15(ui_str(UI_STR_GRAPHICS_ADAPTER_NOTE))) >= 0,
          "the note");
    checkPageFits(UI_PAGE_GRAPHICS, "Graphics (one renderer, two cards)");
    CHECK(strcmp(value(), ui_str(UI_STR_VAL_GRAPHICS_AUTOMATIC)) == 0, "no key: Automatic (%s)",
          value());

    /* Right: each card, then Automatic again */
    for (int i = 0; i < 2; i++) {
        ui_settings_step(UI_OPT_GRAPHICS_ADAPTER, 1);
        CHECK(valueIs(kCards[i]), "Right %d shows %s (%s)", i, kCards[i], value());
        CHECK(strcmp(key(), kCards[i]) == 0, "Right %d writes %s (%s)", i, kCards[i], key());
    }
    ui_settings_step(UI_OPT_GRAPHICS_ADAPTER, 1);
    CHECK(strcmp(value(), ui_str(UI_STR_VAL_GRAPHICS_AUTOMATIC)) == 0 && strcmp(key(), "") == 0,
          "Right wraps to Automatic, an empty name (%s)", key());
    ui_settings_step(UI_OPT_GRAPHICS_ADAPTER, -1);
    CHECK(strcmp(key(), kCards[1]) == 0, "Left wraps to the last (%s)", key());

    /* leaving the page writes the file */
    press(LT_PAD_TRIANGLE);
    CHECK(settle(mainL, 60), "Back leaves the page (%d)", pageL);
    CHECK(ui_settings_save() == 0, "save");
    path(p, sizeof(p), "settings_test.toml");
    IcoToml *t = ico_toml_load(p);
    CHECK(t != NULL, "the file");
    if (t) {
        const char *a = ico_toml_get(t, "video.adapter");
        CHECK(a != NULL && strcmp(a, kCards[1]) == 0, "[video] adapter = %s (%s)", kCards[1],
              a ? a : "-");
        ico_toml_free(t);
    }

    /* a saved name the list lacks: as written, and Right from Automatic */
    useConfig("version = 1\n[video]\nadapter = \"AMD Radeon RX 6600\"\n");
    enterMainKeep(1);
    CHECK(strcmp(value(), "AMD Radeon RX 6600") == 0, "an unlisted name shows as written (%s)",
          value());
    ui_settings_step(UI_OPT_GRAPHICS_ADAPTER, 1);
    CHECK(strcmp(key(), kCards[0]) == 0, "an unlisted name steps from Automatic (%s)", key());
    ui_settings_set_adapter_names(NULL, 0, NULL, NULL);
    ui_settings_set_backend_names(NULL, 0);
}

static void testApply(void)
{
    static const char *const kOne[] = {"vulkan"};
    char p[1100];

    snprintf(s_card, sizeof(s_card), "%s", kCards[0]);
    s_answer = UI_GFX_SWITCH_DONE;
    s_begins = s_kepts = 0;
    ui_popup_reset();
    ui_popup_set_vsync_hz(60);
    ui_settings_set_backend_names(kOne, 1);
    ui_settings_set_adapter_names(kCards, 2, kCards[0], kCards[0]);
    ui_settings_set_graphics_host(&kHost);
    useConfig("version = 1\n");
    const int mainL = enterMain(1);
    frame(0);
    int pageL = openPage(mainL, -1, UI_PAGE_GRAPHICS);
    const int apply = ui_settings_row_of(UI_PAGE_GRAPHICS, UI_OPT_GRAPHICS_APPLY);
    const int keep = ui_settings_row_of(UI_PAGE_GRAPHICS, UI_OPT_GRAPHICS_KEEP);

    /* Automatic picks the card running, and the card itself: no Apply */
    CHECK(!rowOn(UI_OPT_GRAPHICS_APPLY), "Automatic on its own card: no Apply");
    ui_settings_step(UI_OPT_GRAPHICS_ADAPTER, 1);
    frame(0);
    CHECK(!rowOn(UI_OPT_GRAPHICS_APPLY), "the card running: no Apply");

    /* another card: Apply; Cross asks for vulkan on it; the countdown */
    ui_settings_step(UI_OPT_GRAPHICS_ADAPTER, 1);
    frame(0);
    CHECK(rowOn(UI_OPT_GRAPHICS_APPLY), "another card: Apply shows");
    lt_ext_layout(pageL)->curItem = apply;
    press(0x40);
    CHECK(s_begins == 1 && strcmp(s_askedName[0], "vulkan") == 0 &&
              strcmp(s_askedCard[0], kCards[1]) == 0 && s_askedWhy[0] == UI_GFX_WHY_APPLY,
          "Apply asks for vulkan on %s (%d, %s, %s)", kCards[1], s_begins, s_askedName[0],
          s_askedCard[0]);
    CHECK(rowOn(UI_OPT_GRAPHICS_KEEP) && !rowOn(UI_OPT_GRAPHICS_ADAPTER),
          "the countdown hides the row");
    CHECK(strcmp(key(), "") == 0, "on trial: the config holds the value found (%s)", key());

    /* the countdown runs out: the card before, the value as it was */
    vsyncs(600);
    CHECK(s_begins == 2 && strcmp(s_askedCard[1], kCards[0]) == 0 &&
              s_askedWhy[1] == UI_GFX_WHY_TIMEOUT && strcmp(s_card, kCards[0]) == 0,
          "10 s: back on %s (%d, %s)", kCards[0], s_begins, s_askedCard[1]);
    CHECK(strcmp(key(), "") == 0 && s_kepts == 0, "nothing kept (%s)", key());

    /* Keep: written */
    frame(0);
    ui_settings_step(UI_OPT_GRAPHICS_ADAPTER, -1); /* Automatic -> the last card */
    frame(0);
    CHECK(strcmp(key(), kCards[1]) == 0 && rowOn(UI_OPT_GRAPHICS_APPLY), "the second card again");
    lt_ext_layout(pageL)->curItem = apply;
    press(0x40);
    lt_ext_layout(pageL)->curItem = keep;
    press(0x40);
    CHECK(s_kepts == 1 && strcmp(s_card, kCards[1]) == 0 && strcmp(key(), kCards[1]) == 0,
          "Keep: on %s, the value %s", s_card, key());
    press(LT_PAD_TRIANGLE);
    CHECK(settle(mainL, 60), "Back leaves the page");
    CHECK(ui_settings_save() == 0, "save");
    path(p, sizeof(p), "settings_test.toml");
    IcoToml *t = ico_toml_load(p);
    if (t) {
        const char *a = ico_toml_get(t, "video.adapter");
        CHECK(a != NULL && strcmp(a, kCards[1]) == 0, "Keep: [video] adapter = %s (%s)", kCards[1],
              a ? a : "-");
        ico_toml_free(t);
    } else {
        CHECK(0, "the file");
    }

    /* Revert: Automatic chosen on the second card asks for "", then the
       second card again, the value back */
    pageL = openPage(mainL, -1, UI_PAGE_GRAPHICS);
    ui_settings_step(UI_OPT_GRAPHICS_ADAPTER, 1); /* the last card -> Automatic */
    frame(0);
    CHECK(strcmp(key(), "") == 0 && rowOn(UI_OPT_GRAPHICS_APPLY),
          "Automatic (the first card) on the second: Apply");
    lt_ext_layout(pageL)->curItem = apply;
    press(0x40);
    CHECK(s_begins == 4 && strcmp(s_askedCard[3], "") == 0, "Apply asks for Automatic (%s)",
          s_askedCard[3]);
    press(0x40); /* the cursor is on Revert */
    CHECK(s_begins == 5 && strcmp(s_askedCard[4], kCards[1]) == 0 &&
              s_askedWhy[4] == UI_GFX_WHY_REVERT && strcmp(key(), kCards[1]) == 0,
          "Revert: back on %s, the value %s", s_askedCard[4], key());

    /* a card that did not start: the card popup, the value found back */
    ui_popup_reset();
    ui_settings_step(UI_OPT_GRAPHICS_ADAPTER, -1); /* the last card -> the first */
    frame(0);
    s_answer = UI_GFX_SWITCH_FAILED;
    lt_ext_layout(pageL)->curItem = apply;
    press(0x40);
    {
        char want[300];
        snprintf(want, sizeof(want), "The graphics card %s could not start; %s is kept", kCards[0],
                 kCards[1]);
        CHECK(strcmp(ui_popup_title(), want) == 0, "failed: \"%s\"", ui_popup_title());
    }
    frame(0);
    CHECK(strcmp(key(), kCards[1]) == 0 && !rowOn(UI_OPT_GRAPHICS_KEEP),
          "failed: the value back to %s (%s), no countdown", kCards[1], key());
    s_answer = UI_GFX_SWITCH_DONE;

    /* the strings, translated in every language */
    static const UiStrId kIds[] = {UI_STR_OPT_GRAPHICS_ADAPTER, UI_STR_GRAPHICS_ADAPTER_NOTE,
                                   UI_STR_GRAPHICS_ADAPTER_FAILED};
    for (int l = 1; l < UI_LANG_COUNT; l++) {
        for (unsigned i = 0; i < sizeof(kIds) / sizeof(kIds[0]); i++) {
            const char *tr = ui_str_in((UiLang)l, kIds[i]);
            CHECK(tr[0] != '\0' && strcmp(tr, ui_str_in(UI_LANG_EN, kIds[i])) != 0,
                  "language %d, string %d translated", l, kIds[i]);
        }
    }
    ui_settings_set_graphics_host(NULL);
    ui_settings_set_adapter_names(NULL, 0, NULL, NULL);
    ui_settings_set_backend_names(NULL, 0);
    ui_popup_set_vsync_hz(0);
    ui_popup_reset();
}

/* issue 233: OpenGL's shaders took 200 s on an HD Graphics 2500 and the
   10 s countdown ran out before the player looked */
static void testKeepWait(void)
{
    static const char *const kOne[] = {"vulkan"};

    snprintf(s_card, sizeof(s_card), "%s", kCards[0]);
    s_answer = UI_GFX_SWITCH_DONE;
    s_begins = s_kepts = 0;
    ui_popup_reset();
    ui_popup_set_vsync_hz(60);
    ui_settings_set_backend_names(kOne, 1);
    ui_settings_set_adapter_names(kCards, 2, kCards[0], kCards[0]);
    ui_settings_set_graphics_host(&kHostTimed);
    useConfig("version = 1\n");
    const int mainL = enterMain(1);
    frame(0);
    const int pageL = openPage(mainL, -1, UI_PAGE_GRAPHICS);
    const int apply = ui_settings_row_of(UI_PAGE_GRAPHICS, UI_OPT_GRAPHICS_APPLY);

    s_switchSecs = 200.4;
    ui_settings_step(UI_OPT_GRAPHICS_ADAPTER, 1);
    ui_settings_step(UI_OPT_GRAPHICS_ADAPTER, 1); /* the second card */
    frame(0);
    lt_ext_layout(pageL)->curItem = apply;
    press(0x40);
    CHECK(s_begins == 1 && strcmp(s_card, kCards[1]) == 0 && rowOn(UI_OPT_GRAPHICS_KEEP),
          "a 200 s switch: on trial on %s, Keep shown (%d)", s_card, s_begins);
    const int note = noteStarting(UI_PAGE_GRAPHICS, "Keep these settings?");
    CHECK(note >= 0 &&
              strstr(lt_ext_row_text(note), "Press any button to start the 10 s countdown") != NULL,
          "waiting: the note asks for a button: %s", note >= 0 ? lt_ext_row_text(note) : "-");
    vsyncs(1000);
    frame(0);
    CHECK(s_begins == 1 && rowOn(UI_OPT_GRAPHICS_KEEP), "waiting: 1000 vsyncs switch nothing (%d)",
          s_begins);
    press(LT_PAD_DOWN);
    frame(0);
    CHECK(note >= 0 && strstr(lt_ext_row_text(note), "Reverting in 10 s") != NULL,
          "a button: the countdown shows: %s", note >= 0 ? lt_ext_row_text(note) : "-");
    vsyncs(599);
    CHECK(s_begins == 1, "after the button: 599 vsyncs, still counting (%d)", s_begins);
    vsyncs(1);
    CHECK(s_begins == 2 && strcmp(s_askedCard[1], kCards[0]) == 0 &&
              s_askedWhy[1] == UI_GFX_WHY_TIMEOUT,
          "600 vsyncs after the button: back on %s (%d, %s)", kCards[0], s_begins, s_askedCard[1]);
    CHECK(strcmp(key(), "") == 0 && s_kepts == 0, "nothing kept (%s)", key());

    /* a switch of the bound itself counts at once */
    s_switchSecs = (double)UI_GFX_KEEP_LONG_SWITCH_SECONDS;
    frame(0);
    ui_settings_step(UI_OPT_GRAPHICS_ADAPTER, -1); /* Automatic -> the last card */
    frame(0);
    lt_ext_layout(pageL)->curItem = apply;
    press(0x40);
    CHECK(s_begins == 3 && rowOn(UI_OPT_GRAPHICS_KEEP), "a 10 s switch: applied (%d)", s_begins);
    vsyncs(600);
    CHECK(s_begins == 4 && s_askedWhy[3] == UI_GFX_WHY_TIMEOUT,
          "a 10 s switch: the countdown ran at once (%d)", s_begins);

    for (int l = 1; l < UI_LANG_COUNT; l++) {
        const char *tr = ui_str_in((UiLang)l, UI_STR_GRAPHICS_KEEP_WAIT);
        CHECK(tr[0] != '\0' && strcmp(tr, ui_str_in(UI_LANG_EN, UI_STR_GRAPHICS_KEEP_WAIT)) != 0,
              "language %d: the waiting note translated", l);
    }
    s_switchSecs = 0.0;
    ui_settings_set_graphics_host(NULL);
    ui_settings_set_adapter_names(NULL, 0, NULL, NULL);
    ui_settings_set_backend_names(NULL, 0);
    ui_popup_set_vsync_hz(0);
    ui_popup_reset();
}

/* a phone (OpenGL ES): the countdown after a long switch also starts at a
   tap anywhere on the touch screen, one that hits no control and no row
   (pointer.h ico_pointer_touch_down; the touch d-pad's presses are buttons
   already); a tap before the switch does not count */
static void testKeepWaitTap(void)
{
    static const char *const kOne[] = {"vulkan"};

    snprintf(s_card, sizeof(s_card), "%s", kCards[0]);
    s_answer = UI_GFX_SWITCH_DONE;
    s_begins = s_kepts = 0;
    ui_popup_reset();
    ui_popup_set_vsync_hz(60);
    ui_settings_set_backend_names(kOne, 1);
    ui_settings_set_adapter_names(kCards, 2, kCards[0], kCards[0]);
    ui_settings_set_graphics_host(&kHostTimed);
    useConfig("version = 1\n");
    const int mainL = enterMain(1);
    frame(0);
    const int pageL = openPage(mainL, -1, UI_PAGE_GRAPHICS);
    const int apply = ui_settings_row_of(UI_PAGE_GRAPHICS, UI_OPT_GRAPHICS_APPLY);

    s_switchSecs = 200.4;
    ico_pointer_touch_down(); /* before the switch: not the first button */
    ui_settings_step(UI_OPT_GRAPHICS_ADAPTER, 1);
    ui_settings_step(UI_OPT_GRAPHICS_ADAPTER, 1);
    frame(0);
    lt_ext_layout(pageL)->curItem = apply;
    press(0x40);
    const int note = noteStarting(UI_PAGE_GRAPHICS, "Keep these settings?");
    vsyncs(1000);
    frame(0);
    CHECK(s_begins == 1 && rowOn(UI_OPT_GRAPHICS_KEEP) && note >= 0 &&
              strstr(lt_ext_row_text(note), "Press any button") != NULL,
          "a tap before the switch: still waiting (%d)", s_begins);
    ico_pointer_touch_down(); /* a tap on no control and no row */
    vsyncs(1);
    frame(0);
    CHECK(note >= 0 && strstr(lt_ext_row_text(note), "Reverting in 10 s") != NULL,
          "a tap: the countdown shows: %s", note >= 0 ? lt_ext_row_text(note) : "-");
    vsyncs(598);
    CHECK(s_begins == 1, "after the tap: 599 vsyncs, still counting (%d)", s_begins);
    vsyncs(1);
    CHECK(s_begins == 2 && s_askedWhy[1] == UI_GFX_WHY_TIMEOUT,
          "600 vsyncs after the tap: back (%d)", s_begins);
    s_switchSecs = 0.0;
    ui_settings_set_graphics_host(NULL);
    ui_settings_set_adapter_names(NULL, 0, NULL, NULL);
    ui_settings_set_backend_names(NULL, 0);
    ui_popup_set_vsync_hz(0);
    ui_popup_reset();
}

static int s_errSaved;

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
        out[fread(out, 1, n - 1, f)] = '\0';
        fclose(f);
    }
}

/* The log's line of a Revert names the renderer that comes back: here the
   setting says opengl while OpenGL ES runs (a start that fell back), so the
   switch goes to opengles, not to the setting's */
static void testRevertLine(void)
{
    static const char *const kThree[] = {"vulkan", "opengl", "opengles"};
    char why[160], log[2048];

    s_answer = UI_GFX_SWITCH_DONE;
    s_begins = s_kepts = 0;
    s_fakeRun = "opengles";
    ui_popup_reset();
    ui_popup_set_vsync_hz(60);
    ui_settings_set_backend_names(kThree, 3);
    ui_settings_set_adapter_names(NULL, 0, NULL, NULL);
    ui_settings_set_graphics_host(&kHostTimed);
    useConfig("version = 1\n[video]\nbackend = \"opengl\"\n");
    const int mainL = enterMainKeep(1);
    frame(0);
    (void)openPage(mainL, -1, UI_PAGE_GRAPHICS);
    CHECK(ui_settings_graphics_remote("vulkan", why, sizeof why) == 0 && s_begins == 1,
          "vulkan applied: %s", why);
    errCapture();
    const int r = ui_settings_graphics_remote("revert", why, sizeof why);
    errRelease(log, sizeof log);
    CHECK(r == 0 && s_begins == 2 && strcmp(s_askedName[1], "opengles") == 0,
          "Revert asks for the renderer that ran (%d, %s): %s", s_begins, s_askedName[1], why);
    CHECK(strstr(log, "settings: Graphics API back to opengles (reverted; the setting stays "
                      "opengl)\n") != NULL,
          "Revert's line names it: %s", log);
    s_fakeRun = "vulkan";
    ui_settings_set_graphics_host(NULL);
    ui_settings_set_backend_names(NULL, 0);
    ui_popup_set_vsync_hz(0);
    ui_popup_reset();
}

/* Android with OpenGL ES (the android-arm64 build's two renderers): the
   Graphics API row goes Automatic, Vulkan, OpenGL ES; Automatic is Vulkan
   (no Apply on Vulkan); and an rc build's remote (settings.h
   ui_settings_graphics_remote) takes the row's own path: a name the build
   lacks and the renderer running refused, OpenGL ES applied (the host asked
   for opengles), Keep writes it, Revert with nothing on trial refused */
static void testAndroidRow(void)
{
    static const char *const kTwo[] = {"vulkan", "opengles"};
    char why[160];

    s_answer = UI_GFX_SWITCH_DONE;
    s_begins = s_kepts = 0;
    ui_popup_reset();
    ui_popup_set_vsync_hz(60);
    ui_settings_set_backend_names(kTwo, 2);
    ui_settings_set_adapter_names(NULL, 0, NULL, NULL);
    ui_settings_set_graphics_host(&kHostTimed);
    useConfig("version = 1\n");
    const int mainL = enterMain(1);
    frame(0);
    (void)openPage(mainL, -1, UI_PAGE_GRAPHICS);
    CHECK(ui_settings_opt_shown(UI_OPT_GRAPHICS_API), "two renderers: the Graphics API row");
    CHECK(strcmp(ui_settings_value_text(UI_OPT_GRAPHICS_API),
                 ui_str(UI_STR_VAL_GRAPHICS_AUTOMATIC)) == 0 &&
              !rowOn(UI_OPT_GRAPHICS_APPLY),
          "Automatic on Vulkan: no Apply (%s)", ui_settings_value_text(UI_OPT_GRAPHICS_API));
    static const char *const kLabels[] = {"Vulkan", "OpenGL ES"};
    for (int i = 0; i < 2; i++) {
        ui_settings_step(UI_OPT_GRAPHICS_API, 1);
        frame(0);
        CHECK(strcmp(ui_settings_value_text(UI_OPT_GRAPHICS_API), kLabels[i]) == 0 &&
                  strcmp(ico_config_get_string("video.backend", "?"), kTwo[i]) == 0,
              "Right %d: %s (%s)", i, kLabels[i], ui_settings_value_text(UI_OPT_GRAPHICS_API));
    }
    CHECK(rowOn(UI_OPT_GRAPHICS_APPLY), "OpenGL ES: Apply shows");
    ui_settings_step(UI_OPT_GRAPHICS_API, 1);
    frame(0);
    CHECK(strcmp(ico_config_get_string("video.backend", "?"), "") == 0, "Right wraps to Automatic");

    /* Automatic that moved on to OpenGL ES (Linux: neither Vulkan nor OpenGL
       started): the row names what is in use, and no Apply is offered */
    {
        static const UiGraphicsHost kHostMoved = {
            fakeRunning,   fakeBegin,          fakePoll,         fakeKept,
            fakeAutomatic, fakeRunningAdapter, fakeSwitchSeconds};
        char want[96];
        s_fakeRun = "opengles";
        ui_settings_set_graphics_host(&kHostMoved);
        frame(0);
        snprintf(want, sizeof want, "%s (OpenGL ES)", ui_str(UI_STR_VAL_GRAPHICS_AUTOMATIC));
        CHECK(strcmp(ui_settings_value_text(UI_OPT_GRAPHICS_API), want) == 0 &&
                  !rowOn(UI_OPT_GRAPHICS_APPLY),
              "Automatic on OpenGL ES: the row says so, no Apply (%s)",
              ui_settings_value_text(UI_OPT_GRAPHICS_API));
        s_fakeRun = "vulkan";
        frame(0);
        CHECK(strcmp(ui_settings_value_text(UI_OPT_GRAPHICS_API),
                     ui_str(UI_STR_VAL_GRAPHICS_AUTOMATIC)) == 0,
              "Automatic on Vulkan: the word alone (%s)",
              ui_settings_value_text(UI_OPT_GRAPHICS_API));
        ui_settings_set_graphics_host(&kHostTimed);
    }

    CHECK(ui_settings_graphics_remote("opengl", why, sizeof why) == -1 &&
              strstr(why, "not a renderer") != NULL,
          "remote: a renderer the build lacks: %s", why);
    CHECK(ui_settings_graphics_remote("vulkan", why, sizeof why) == -1 &&
              strstr(why, "runs already") != NULL && s_begins == 0 &&
              strcmp(ico_config_get_string("video.backend", "?"), "") == 0,
          "remote: the renderer running, the setting untouched: %s", why);
    CHECK(ui_settings_graphics_remote("revert", why, sizeof why) == -1,
          "remote: Revert with nothing on trial: %s", why);
    CHECK(ui_settings_graphics_remote("GLES", why, sizeof why) == 0 && s_begins == 1 &&
              strcmp(s_askedName[0], "opengles") == 0 && s_askedWhy[0] == UI_GFX_WHY_APPLY,
          "remote: gles applied as opengles (%d, %s): %s", s_begins, s_askedName[0], why);
    CHECK(ui_settings_graphics_remote_state() == UI_GFX_SWITCH_DONE, "remote: on trial");
    CHECK(ui_settings_graphics_remote("keep", why, sizeof why) == 0 && s_kepts == 1 &&
              strcmp(ico_config_get_string("video.backend", "?"), "opengles") == 0,
          "remote: Keep writes opengles (%s): %s", ico_config_get_string("video.backend", "?"),
          why);
    CHECK(ui_settings_graphics_remote_state() == UI_GFX_SWITCH_FAILED, "remote: nothing left");
    ui_settings_set_graphics_host(NULL);
    ui_settings_set_backend_names(NULL, 0);
    ui_popup_set_vsync_hz(0);
    ui_popup_reset();
}

/* issue 243: the renderer running draws with the processor */
static int s_soft;

static int fakeChip(void)
{
    return 1;
}

/* a value text v is want, or want cut to its box with an ellipsis */
static int fitted(const char *v, const char *want)
{
    const size_t n = strlen(v);
    if (strcmp(v, want) == 0) {
        return 1;
    }
    return n > 3 && strcmp(v + n - 3, "\xE2\x80\xA6") == 0 && strncmp(v, want, n - 3) == 0;
}

static int fakeSoftware(void)
{
    return s_soft;
}

/* the host's notice shown again (UiGraphicsHost.softNotice), counted */
static int s_notices;

static void fakeSoftNotice(void)
{
    s_notices++;
}

/* Linux's three renderers: the Graphics API row's words when the device in
   use draws with the processor, and the start's notice for each cause
   (soft_notice.h) */
static void testSoftware(void)
{
    static const char *const kThree[] = {"vulkan", "opengl", "opengles"};
    static const UiGraphicsHost kHostSoft = {fakeRunning,       fakeBegin,     fakePoll,
                                             fakeKept,          fakeAutomatic, fakeRunningAdapter,
                                             fakeSwitchSeconds, fakeSoftware,  fakeSoftNotice};
    /* a host that cannot show the notice again */
    static const UiGraphicsHost kHostSoftOnly = {
        fakeRunning,   fakeBegin,          fakePoll,          fakeKept,
        fakeAutomatic, fakeRunningAdapter, fakeSwitchSeconds, fakeSoftware};
    const char *v;

    s_answer = UI_GFX_SWITCH_DONE;
    s_begins = s_kepts = 0;
    ui_popup_reset();
    ui_settings_set_backend_names(kThree, 3);
    ui_settings_set_adapter_names(NULL, 0, NULL, NULL);
    ui_settings_set_graphics_host(&kHostSoft);
    useConfig("version = 1\n");
    const int mainL = enterMain(1);
    frame(0);
    (void)openPage(mainL, -1, UI_PAGE_GRAPHICS);
    /* Automatic on Vulkan's llvmpipe (every API software): the word in
       the renderer's place, the note says the rest */
    s_fakeRun = "vulkan";
    s_soft = 1;
    frame(0);
    v = ui_settings_value_text(UI_OPT_GRAPHICS_API);
    CHECK(fitted(v, "Automatic (processor)"), "%s", v);
    CHECK(ui__gfx_api_note() == UI_STR_GRAPHICS_API_SOFT_NOTE, "the note: drawn by the processor");
    /* Automatic that moved on to OpenGL, still software */
    s_fakeRun = "opengl";
    frame(0);
    v = ui_settings_value_text(UI_OPT_GRAPHICS_API);
    CHECK(fitted(v, "Automatic (processor)"), "%s", v);
    /* a graphics chip: the words and the note as before */
    s_soft = 0;
    frame(0);
    v = ui_settings_value_text(UI_OPT_GRAPHICS_API);
    CHECK(fitted(v, "Automatic (OpenGL)"), "%s", v);
    CHECK(ui__gfx_api_note() == UI_STR_GRAPHICS_API_NOTE, "the note: Apply's");
    s_fakeRun = "vulkan";
    frame(0);
    CHECK(strcmp(ui_settings_value_text(UI_OPT_GRAPHICS_API), "Automatic") == 0, "%s",
          ui_settings_value_text(UI_OPT_GRAPHICS_API));
    /* a renderer chosen and running on the processor; stepped to another
       one not running, the word and the note go */
    s_soft = 1;
    ui_settings_step(UI_OPT_GRAPHICS_API, 1);
    frame(0);
    v = ui_settings_value_text(UI_OPT_GRAPHICS_API);
    CHECK(fitted(v, "Vulkan (processor)"), "%s", v);
    CHECK(ui__gfx_api_note() == UI_STR_GRAPHICS_API_SOFT_NOTE, "the note, Vulkan chosen");
    ui_settings_step(UI_OPT_GRAPHICS_API, 1);
    frame(0);
    v = ui_settings_value_text(UI_OPT_GRAPHICS_API);
    CHECK(strcmp(v, "OpenGL") == 0, "%s", v);
    CHECK(ui__gfx_api_note() == UI_STR_GRAPHICS_API_NOTE, "the note, OpenGL not running");
    {
        /* a system where a start may miss the chip: the note says when this
           one did not; the processor's note goes first */
        UiGraphicsHost chip = kHostSoft;
        chip.chipDraws = fakeChip;
        ui_settings_set_graphics_host(&chip);
        CHECK(ui__gfx_api_note() == UI_STR_GRAPHICS_API_CHIP_NOTE, "the note, the chip draws");
        ui_settings_step(UI_OPT_GRAPHICS_API, -1); /* Vulkan, running on the processor */
        CHECK(ui__gfx_api_note() == UI_STR_GRAPHICS_API_SOFT_NOTE, "the processor's note first");
        ui_settings_step(UI_OPT_GRAPHICS_API, 1);
        ui_settings_set_graphics_host(&kHostSoft);
        CHECK(ui__gfx_api_note() == UI_STR_GRAPHICS_API_NOTE, "a host that does not say");
    }
    s_soft = 0;
    s_fakeRun = "vulkan";

    /* "Why is the game slow?": the row shows while the processor draws and
       the host can show the start's notice again; Cross on it asks the host
       for the notice, every time; hidden with a graphics chip, with a host
       that cannot show it and during Apply's countdown */
    {
        const int pageL = ui_settings_page_layout(UI_PAGE_GRAPHICS);
        const int why = ui_settings_row_of(UI_PAGE_GRAPHICS, UI_OPT_GRAPHICS_SOFT_WHY);
        const int api = ui_settings_row_of(UI_PAGE_GRAPHICS, UI_OPT_GRAPHICS_API);
        useConfig("version = 1\n");
        frame(0);
        CHECK(why >= 0 && !rowOn(UI_OPT_GRAPHICS_SOFT_WHY) &&
                  !ui_settings_opt_shown(UI_OPT_GRAPHICS_SOFT_WHY),
              "a graphics chip: no row (%d)", why);
        s_soft = 1;
        s_notices = 0;
        frame(0);
        CHECK(rowOn(UI_OPT_GRAPHICS_SOFT_WHY) && ui_settings_opt_shown(UI_OPT_GRAPHICS_SOFT_WHY),
              "the processor draws: the row shows");
        CHECK(strcmp(lt_ext_row_text(why), "Why is the game slow?") == 0, "the row's words: %s",
              lt_ext_row_text(why));
        lt_ext_layout(pageL)->curItem = why;
        frame(0);
        CHECK(noteStarting(UI_PAGE_GRAPHICS, "Shows the notice from the start again") >= 0,
              "the row's note");
        press(lt_ext_confirm_button());
        CHECK(s_notices == 1, "Cross on the row: the notice asked for (%d)", s_notices);
        CHECK(current_layout_id == pageL && lt_ext_layout(pageL)->curItem == why,
              "the page stays, the cursor on the row");
        press(lt_ext_confirm_button());
        CHECK(s_notices == 2, "again: asked for again (%d)", s_notices);
        CHECK(s_begins == 0 && strcmp(ico_config_get_string("video.backend", ""), "") == 0,
              "nothing switched, nothing written");
        /* Apply's countdown hides it; it is back when the countdown ends */
        s_switchSecs = 0.0;
        ui_settings_step(UI_OPT_GRAPHICS_API, 1); /* Vulkan */
        ui_settings_step(UI_OPT_GRAPHICS_API, 1); /* OpenGL: not the one running */
        frame(0);
        CHECK(rowOn(UI_OPT_GRAPHICS_APPLY) && rowOn(UI_OPT_GRAPHICS_SOFT_WHY),
              "a choice to apply: Apply and the row");
        lt_ext_layout(pageL)->curItem = ui_settings_row_of(UI_PAGE_GRAPHICS, UI_OPT_GRAPHICS_APPLY);
        press(lt_ext_confirm_button());
        CHECK(rowOn(UI_OPT_GRAPHICS_KEEP) && !rowOn(UI_OPT_GRAPHICS_SOFT_WHY),
              "the countdown hides the row");
        vsyncs(600);
        frame(0);
        CHECK(!rowOn(UI_OPT_GRAPHICS_KEEP) && rowOn(UI_OPT_GRAPHICS_SOFT_WHY),
              "the countdown over: the row again");
        CHECK(s_notices == 2, "the countdown asked for no notice (%d)", s_notices);
        useConfig("version = 1\n");
        frame(0);
        /* a host with no way to show it: no row */
        lt_ext_layout(pageL)->curItem = api;
        ui_settings_set_graphics_host(&kHostSoftOnly);
        frame(0);
        CHECK(!rowOn(UI_OPT_GRAPHICS_SOFT_WHY), "no softNotice: no row");
        ui_settings_set_graphics_host(&kHostSoft);
        frame(0);
        CHECK(rowOn(UI_OPT_GRAPHICS_SOFT_WHY), "the host again: the row");
        /* one renderer and one card: the page's link still shows for it */
        ui_settings_set_backend_names(kThree, 1);
        CHECK(ui_settings_opt_shown(UI_OPT_GRAPHICS_SOFT_WHY) &&
                  !ui_settings_opt_shown(UI_OPT_GRAPHICS_API),
              "one renderer: the row without the Graphics API row");
        ui_settings_set_backend_names(kThree, 3);
        s_soft = 0;
        frame(0);
        CHECK(!rowOn(UI_OPT_GRAPHICS_SOFT_WHY), "a graphics chip again: no row");
        CHECK(s_notices == 2, "nothing asked for since (%d)", s_notices);
    }

    /* the row by the pointer: pointing at it moves the cursor there and a
       click is Cross on it (ui_mouse.h); the touch screen's question
       (pointer.h ico_pointer_row_at, the same hit test) finds the row
       under a finger */
    {
        const int pageL = ui_settings_page_layout(UI_PAGE_GRAPHICS);
        const int why = ui_settings_row_of(UI_PAGE_GRAPHICS, UI_OPT_GRAPHICS_SOFT_WHY);
        const int api = ui_settings_row_of(UI_PAGE_GRAPHICS, UI_OPT_GRAPHICS_API);
        const LtProperty *e = lt_ext_prop(why);
        const int w = e->dispW ? e->dispW : e->texW;
        const int h = e->dispH ? e->dispH : e->texH;
        int l = -1, r = -1;
        s_soft = 1;
        s_notices = 0;
        ui_mouse_reset();
        ico_pointer_reset();
        ui_mouse_set_view(640, 480, 0, 0, 640, 480);
        lt_ext_layout(pageL)->curItem = api;
        for (int i = 0; i < 2; i++) {
            ui_mouse_tick();
            frame(0);
        }
        /* the row's middle, as fractions of a 640 x 480 view */
        const float nx = (e->centerX ? 320.0f : (float)e->dispX + (float)w * 0.5f) / 640.0f;
        const float ny = (2.0f * (float)e->dispY + (float)h * 0.5f - 2.0f) / 448.0f;
        ico_pointer_move(nx, ny);
        ui_mouse_tick();
        frame(0);
        CHECK(lt_ext_layout(pageL)->curItem == why, "pointing: the cursor on the row (%d, want %d)",
              lt_ext_layout(pageL)->curItem, why);
        CHECK(s_notices == 0, "pointing asks for nothing");
        ico_pointer_button(1);
        ico_pointer_button(0);
        ui_mouse_tick();
        frame(pad[0].flags);
        frame(0);
        frame(0);
        CHECK(s_notices == 1, "a click on the row: the notice asked for (%d)", s_notices);
        CHECK(current_layout_id == pageL, "the page stays");
        CHECK(ico_pointer_row_at(nx, ny, &l, &r) == 1 && l == pageL && r == why,
              "a finger there is on the row (%d, %d)", l, r);
        lt_ext_layout(pageL)->curItem = api;
        s_soft = 0;
        ui_mouse_reset();
        ico_pointer_reset();
        frame(0);
    }

    /* the notice: the title, each cause's body, the group in the line */
    char body[UI_POPUP_TEXT];
    CHECK(strcmp(ui_soft_notice_title(), "The graphics chip is not in use") == 0, "%s",
          ui_soft_notice_title());
    ui_soft_notice_body(UI_SOFT_GENERIC, body, sizeof body);
    CHECK(strstr(body, "drawing every picture with the\nprocessor") != NULL &&
              strstr(body, "no graphics driver is in use") != NULL &&
              strstr(body, "very slow") != NULL,
          "generic: %s", body);
    ui_soft_notice_body(UI_SOFT_NO_NODE, body, sizeof body);
    CHECK(strstr(body, "chrome://flags#crostini-gpu-support") != NULL &&
              strstr(body, "Enabled") != NULL && strstr(body, "\n1. ") != NULL &&
              strstr(body, "\n2. Do not press the page's Restart button") != NULL &&
              strstr(body, "Linux apps may show no\nwindow after it") != NULL &&
              strstr(body, "\n3. Turn the Chromebook off and on again") != NULL &&
              strstr(body, "again, then\nstart the game again.") != NULL &&
              strstr(body, "windows back") == NULL,
          "no node: %s", body);
    /* the device is there and no way to it worked: no step for the player
       (no Terminal line, no administrator's command), the log asked for */
    ui_soft_notice_body(UI_SOFT_NO_GROUP, body, sizeof body);
    CHECK(
        strstr(body, "has the graphics chip") != NULL && strstr(body, "could not use it") != NULL &&
            strstr(body, "The game found no setting that fixes this") != NULL &&
            strstr(body,
                   "look again, set Options > Graphics > Graphics API to\nAutomatic, turn the "
                   "Chromebook off and on again, then\nstart the game again. That may not help") !=
                NULL &&
            strstr(body, "ico-pc.log") != NULL &&
            strstr(body, "github.com/nathanialf/ico-pc/issues") != NULL &&
            strstr(body, "sudo") == NULL && strstr(body, "usermod") == NULL &&
            strstr(body, "Terminal") == NULL && strstr(body, "%") == NULL,
        "no group: %s", body);
    /* the API chosen by hand: the one step, and what the game says when it
       does not help; no promise */
    ui_soft_notice_body(UI_SOFT_CHOSEN, body, sizeof body);
    CHECK(
        strstr(body, "You chose the Graphics API yourself") != NULL &&
            strstr(body, "looks for the graphics chip\nwhen it starts and says so if it cannot") !=
                NULL &&
            strstr(body, "Set Options > Graphics > Graphics API to Automatic") != NULL &&
            strstr(body, "then start the game again") != NULL &&
            strstr(body, "Chromebook") == NULL && strstr(body, "ico-pc.log") == NULL,
        "chosen: %s", body);
    ui_soft_notice_body(UI_SOFT_NEXT, body, sizeof body);
    CHECK(strstr(body, "chooses how it draws when it\nstarts") != NULL &&
              strstr(body, "may use the graphics chip") != NULL &&
              strstr(body, "another") == NULL && strstr(body, "Start the game again") != NULL &&
              strstr(body, "Options") == NULL && strstr(body, "Chromebook") == NULL &&
              strstr(body, "ico-pc.log") == NULL,
          "the next start: %s", body);
    ui_soft_notice_body(UI_SOFT_NOT_TRIED, body, sizeof body);
    CHECK(strstr(body, "This start did not try the graphics\nchip: with Vulkan") != NULL &&
              strstr(body, "Options > Graphics > Graphics API to\nAutomatic") != NULL &&
              strstr(body, "close the game and start it again") != NULL &&
              strstr(body, "only when it starts") != NULL,
          "not tried: %s", body);
    ui_soft_notice_body(UI_SOFT_TRY_NEXT, body, sizeof body);
    CHECK(strstr(body, "still drawing every picture") != NULL &&
              strstr(body, "only when it starts, and this start did not") != NULL &&
              strstr(body, "Close the game and start it again") != NULL,
          "the next start tries it: %s", body);
    ui_soft_notice_body(UI_SOFT_UNKNOWN, body, sizeof body);
    CHECK(strstr(body, "not known") != NULL && strstr(body, "ico-pc.log") != NULL, "unknown: %s",
          body);
    /* every body fits a popup (UI_POPUP_TEXT with room for the wide
       languages' line breaks) and every language translates the words */
    static const UiStrId kIds[] = {UI_STR_VAL_GRAPHICS_SOFTWARE,
                                   UI_STR_GRAPHICS_API_SOFT_NOTE,
                                   UI_STR_SOFT_TITLE,
                                   UI_STR_SOFT_GENERIC,
                                   UI_STR_SOFT_NO_NODE,
                                   UI_STR_SOFT_NO_GROUP,
                                   UI_STR_SOFT_CHOSEN,
                                   UI_STR_SOFT_NEXT,
                                   UI_STR_SOFT_NOT_TRIED,
                                   UI_STR_SOFT_TRY_NEXT,
                                   UI_STR_GRAPHICS_API_CHIP_NOTE,
                                   UI_STR_SOFT_UNKNOWN,
                                   UI_STR_GRAPHICS_SOFT_WHY,
                                   UI_STR_GRAPHICS_SOFT_WHY_NOTE};
    /* what the two ChromeOS notices never say, in any language: ChromeOS's
       menu word for stopping Linux (each language's, as the notices had
       them; the phrase broke over a line in some, so the word alone), the
       Terminal icon's menu, a restart line to type, an administrator's command */
    static const UiStrId kCros[] = {UI_STR_SOFT_NO_NODE, UI_STR_SOFT_NO_GROUP};
    static const char *const kNever[] = {"Shut down", "herunterfahren", "Apagar", "Arrêter",
                                         "Arresta",   "シャットダウン", "종료",   "關閉",
                                         "systemctl", "right-click",    "sudo",   "usermod"};
    for (int l = 0; l < UI_LANG_COUNT; l++) {
        for (size_t i = 0; i < sizeof kCros / sizeof kCros[0]; i++) {
            const char *tr = ui_str_in((UiLang)l, kCros[i]);
            for (size_t k = 0; k < sizeof kNever / sizeof kNever[0]; k++)
                CHECK(strstr(tr, kNever[k]) == NULL, "language %d, string %d says \"%s\"", l,
                      (int)kCros[i], kNever[k]);
            CHECK(strstr(tr, "Chromebook") != NULL, "language %d, string %d names the Chromebook",
                  l, (int)kCros[i]);
        }
        for (size_t i = 0; i < sizeof kIds / sizeof kIds[0]; i++) {
            const char *tr = ui_str_in((UiLang)l, kIds[i]);
            for (size_t k = 0; k < sizeof kNever / sizeof kNever[0]; k++)
                CHECK(strstr(tr, kNever[k]) == NULL, "language %d, string %d says \"%s\"", l,
                      (int)kIds[i], kNever[k]);
            CHECK(strlen(tr) + 24 < UI_POPUP_TEXT, "language %d, string %d: %u bytes", l,
                  (int)kIds[i], (unsigned)strlen(tr));
            CHECK(l == 0 || (tr[0] != '\0' && strcmp(tr, ui_str_in(UI_LANG_EN, kIds[i])) != 0),
                  "language %d, string %d translated", l, (int)kIds[i]);
        }
        const char *grp = ui_str_in((UiLang)l, UI_STR_SOFT_NO_GROUP);
        CHECK(strstr(grp, "ico-pc.log") != NULL &&
                  strstr(grp, "github.com/nathanialf/ico-pc/issues") != NULL &&
                  strchr(grp, '%') == NULL && strchr(grp, '$') == NULL,
              "language %d: the log and where it goes, nothing to type", l);
        const char *own = ui_str_in((UiLang)l, UI_STR_SOFT_CHOSEN);
        static const UiStrId kWay[] = {UI_STR_SETTINGS, UI_STR_SECTION_GRAPHICS,
                                       UI_STR_OPT_GRAPHICS_API, UI_STR_VAL_GRAPHICS_AUTOMATIC};
        for (size_t k = 0; k < sizeof kWay / sizeof kWay[0]; k++)
            CHECK(strstr(own, ui_str_in((UiLang)l, kWay[k])) != NULL &&
                      strstr(grp, ui_str_in((UiLang)l, kWay[k])) != NULL,
                  "language %d: the step names \"%s\" as the page does", l,
                  ui_str_in((UiLang)l, kWay[k]));
        const char *node = ui_str_in((UiLang)l, UI_STR_SOFT_NO_NODE);
        CHECK(strstr(node, "chrome://flags#crostini-gpu-support") != NULL,
              "language %d: the flag as it is typed", l);
        /* three numbered steps in every language: the flag, the page's
           Restart button by ChromeOS's own word (not to be pressed), the
           Chromebook off and on last */
        const char *s1 = strstr(node, "\n1. "), *s2 = strstr(node, "\n2. "),
                   *s3 = strstr(node, "\n3. ");
        const char *flag = strstr(node, "chrome://flags"), *restart = strstr(node, "Restart");
        CHECK(s1 != NULL && s2 != NULL && s3 != NULL && s1 < s2 && s2 < s3,
              "language %d: three numbered steps", l);
        CHECK(s1 != NULL && s2 != NULL && s3 != NULL && flag > s1 && flag < s2 && restart > s2 &&
                  restart < s3 && strstr(s3, "Chromebook") != NULL,
              "language %d: the flag in step 1, Restart in step 2, the Chromebook in step 3", l);
    }
    ui_settings_set_graphics_host(NULL);
    ui_settings_set_backend_names(NULL, 0);
    ui_popup_reset();
}

/* The Graphics driver page's note after a loss on the phone's own driver
   (settings.c gpuRefresh): it names the drivers folder's path and takes
   three lines and more in every language (four with the chosen driver's
   line at its head), where the note row has room for two above the
   screen's last line.  A shown note of more than two lines stands higher
   by the lines past two (settings.c noteRoom), so its last line ends
   inside the screen as a two-line note's does (three field lines above
   LT_EXT_SCREEN_BOTTOM), under the page's rows; the two-line note is at
   the note row again.  In every language, with the disc's lettering. */
static int s_dnLost, s_dnInfo;

static int dnZero(void)
{
    return 0;
}

static int dnOne(void)
{
    return 1;
}

static int dnMinus(void)
{
    return -1;
}

static const char *dnName(int i)
{
    (void)i;
    return "Turnip 24.1";
}

static void dnSelect(int i)
{
    (void)i;
}

static int dnFailed(int i)
{
    (void)i;
    return 0;
}

static int dnFileBegin(int i)
{
    (void)i;
    return -1;
}

static const char *dnFolder(void)
{
    return "Android/data/com.defnf.icopc/files/drivers";
}

static int dnLost(void)
{
    return s_dnLost;
}

static const char *dnInfo(int i)
{
    (void)i;
    return s_dnInfo ? "Qualcomm's driver 512.676.1, Vulkan 1.3" : NULL;
}

static void testDriverLossNote(void)
{
    static const UiGpuDriverHost kHost = {
        dnZero,   dnName, dnMinus, dnSelect,    dnFailed, dnOne,  dnMinus, dnZero,
        dnSelect, dnZero, dnName,  dnFileBegin, dnFolder, dnLost, dnInfo,  NULL};
    ui_settings_set_graphics_host(NULL);
    ui_settings_set_adapter_names(NULL, 0, NULL, NULL);
    ui_settings_set_gpu_driver_host(&kHost);
    useConfig("version = 1\n");
    const int mainL = enterMain(1);
    frame(0);
    const int gpuL = openPage(mainL, -1, UI_PAGE_GPU_DRIVER);
    const int driver = ui_settings_row_of(UI_PAGE_GPU_DRIVER, UI_OPT_GPU_DRIVER);
    const int back = ui_settings_row_of(UI_PAGE_GPU_DRIVER, UI_OPT_BACK);
    const int note = ui_settings_note_row_of(UI_PAGE_GPU_DRIVER, UI_OPT_GPU_DRIVER);
    CHECK(driver >= 0 && back >= 0 && note >= 0, "the driver page's rows (%d, %d, %d)", driver,
          back, note);
    if (driver < 0 || back < 0 || note < 0) {
        ui_settings_set_gpu_driver_host(NULL);
        return;
    }
    s_dnLost = 1;
    for (int info = 0; info < 2; info++) {
        s_dnInfo = info;
        for (int lang = 0; lang < UI_LANG_TABLES; lang++) {
            float top = 0.0f, bottom = 0.0f;
            ico_opt_set_ui_language(lang);
            lt_ext_layout(gpuL)->curItem = driver;
            frame(0);
            frame(0);
            const int n = lt_ext_row_text_lines(note, &top, &bottom);
            CHECK(strstr(lt_ext_row_text(note), "com.defnf.icopc") != NULL,
                  "language %d, line %d: the note names the folder (%s)", lang, info,
                  lt_ext_row_text(note));
            CHECK(lang != UI_LANG_EN || n >= 3, "English, line %d: the loss note takes %d lines",
                  info, n);
            CHECK(n >= 1 && bottom <= (float)LT_EXT_SCREEN_BOTTOM - 3.0f,
                  "language %d, line %d: the loss note's %d lines end on line %.1f (%s)", lang,
                  info, n, (double)bottom, lt_ext_row_text(note));
            CHECK(n < 3 || lt_ext_prop(note)->dispY < 196,
                  "language %d, line %d: a note of %d lines stands higher (%d)", lang, info, n,
                  lt_ext_prop(note)->dispY);
            CHECK(lt_ext_prop(back)->dispY + lt_ext_prop(back)->dispH / 2 <=
                      lt_ext_prop(note)->dispY,
                  "language %d, line %d: the note (from %d) under Back (%d)", lang, info,
                  lt_ext_prop(note)->dispY, lt_ext_prop(back)->dispY);
        }
    }
    s_dnInfo = 0;
    s_dnLost = 0;
    for (int lang = 0; lang < UI_LANG_TABLES; lang++) {
        ico_opt_set_ui_language(lang);
        lt_ext_layout(gpuL)->curItem = driver;
        frame(0);
        frame(0);
        CHECK(lt_ext_row_text_lines(note, NULL, NULL) <= 2 && lt_ext_prop(note)->dispY == 196,
              "language %d, no loss: the note of two lines at the note row again (%d)", lang,
              lt_ext_prop(note)->dispY);
    }
    ico_opt_set_ui_language(-1);
    ui_settings_set_gpu_driver_host(NULL);
    frame(0);
}

/* Every popup the port shows (popup.c: the title, the body under it, no
   button prompt: a popup is timed; the box as wide and as high as its
   text, from grid line 30 down), in every language with the disc's
   lettering: the box
   inside the screen (font.h: the frame's 448 lines are grid y 2 .. 450,
   640 across), the title and every line of the body no wider than the
   box's inside (a sentence pushed as the title, or a body line written
   longer than the box, is broken by the popup), the lettering's last line
   above the box's lower edge, and the text whole (not cut at
   UI_POPUP_TEXT).  The
   strings are those of the call sites of ui_popup_push and
   ui_popup_push_held (the bug-report picture's two, with the dumps folder's
   path, in settings_dumps_test.c), made as each site makes them; a name, a number or a
   path a site puts in is a sample of the longest kind (a graphics card's
   name, a folder of 48 letters). */
static int s_pfChecked, s_pfTitles;
static float s_pfLowest;

static void popupFits(int lang, const char *what, int id, const char *title, const char *body)
{
    float r[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    char line[UI_POPUP_TEXT];
    ui_popup_reset();
    CHECK(strlen(title) < UI_POPUP_TEXT && strlen(body) < UI_POPUP_TEXT,
          "language %d, %s %d: the text is whole (%u, %u of %d)", lang, what, id,
          (unsigned)strlen(title), (unsigned)strlen(body), UI_POPUP_TEXT);
    CHECK(ui_popup_push(title, body) == 0, "language %d, %s %d: queued", lang, what, id);
    for (int k = 0; k <= ui_popup_slide_vsyncs(); k++) {
        ui_popup_vsync();
    }
    CHECK(ui_popup_panel(r), "language %d, %s %d: showing", lang, what, id);
    const float in = r[2] - r[0] - 2.0f * UI_POPUP_PAD_X + 0.5f;
    CHECK(r[0] >= 0.0f && r[2] <= UI_GRID_W && r[1] >= UI_GRID_CY - 224.0f &&
              r[3] <= UI_GRID_CY + 224.0f,
          "language %d, %s %d: the box %.1f,%.1f %.1f,%.1f inside the screen", lang, what, id,
          (double)r[0], (double)r[1], (double)r[2], (double)r[3]);
    const float tw = ui_measure_menu_text(UI_POPUP_TITLE_SIZE, ui_popup_title_shown());
    CHECK(tw <= in, "language %d, %s %d: the title %.1f wide in a box of %.1f (%s)", lang, what, id,
          (double)tw, (double)in, title);
    for (const char *b = ui_popup_body(); b != NULL && *b != '\0';) {
        const char *e = strchr(b, '\n');
        const size_t n = e != NULL ? (size_t)(e - b) : strlen(b);
        memcpy(line, b, n);
        line[n] = '\0';
        const float w = ui_measure_menu_text(UI_POPUP_BODY_SIZE, line);
        CHECK(w <= in, "language %d, %s %d: a body line %.1f wide in a box of %.1f (%s)", lang,
              what, id, (double)w, (double)in, line);
        b = e != NULL ? e + 1 : NULL;
    }
    {
        /* down the box: the title's lines, then the body's, end above its
           lower edge (the lettering as the strips lay it out) */
        float ta = 0.0f, td = 0.0f, tEnd = 0.0f, bEnd = 0.0f;
        ui_menu_font_metrics(UI_POPUP_TITLE_SIZE, &ta, &td, NULL);
        const int tl = ui_menu_text_span(UI_POPUP_TITLE_SIZE, ui_popup_title_shown(),
                                         UI_VALIGN_BASELINE, NULL, &tEnd);
        const float base = r[1] + UI_POPUP_PAD_Y + ta;
        const float top = base + (tl > 1 && tEnd > td ? tEnd : td) + UI_POPUP_GAP_Y;
        const int bl =
            ui_menu_text_span(UI_POPUP_BODY_SIZE, ui_popup_body(), UI_VALIGN_TOP, NULL, &bEnd);
        CHECK(
            base + tEnd <= r[3] + 0.01f && (bl == 0 || top + bEnd <= r[3] + 0.01f),
            "language %d, %s %d: %d title and %d body lines end on %.1f and %.1f in a box to %.1f",
            lang, what, id, tl, bl, (double)(base + tEnd), (double)(top + bEnd), (double)r[3]);
        if (tl > 1) {
            s_pfTitles++;
        }
    }
    if (r[3] > s_pfLowest) {
        s_pfLowest = r[3];
    }
    s_pfChecked++;
    ui_popup_reset();
}

static void testPopupsFit(void)
{
    /* a title alone */
    static const int kAlone[] = {
        UI_STR_DIFF_TOAST_ENDED,   UI_STR_GPU_DRIVER_ADDED,         UI_STR_GPU_DRIVER_BAD,
        UI_STR_GPU_DRIVER_NOSPACE, UI_STR_GPU_DRIVER_UNREADABLE,    UI_STR_GPU_DRIVER_REMOVED,
        UI_STR_MV_SAVED_NONE,      UI_STR_GRAPHICS_RESTART_REFUSED,
    };
    /* a title and a body from the table */
    static const int kPair[][2] = {
        {UI_STR_RESTORE_DONE, UI_STR_RESTORE_DONE_RESTART},
        {UI_STR_RESTORE_DONE, UI_STR_RESTORE_DONE_CLOSE},
        {UI_STR_RESTORE_CONFIRM_TITLE, UI_STR_RESTORE_CONFIRM_BODY},
        {UI_STR_BACKUP_FAILED, UI_STR_BACKUP_WHY_WRITE},
        {UI_STR_BACKUP_FAILED, UI_STR_BACKUP_WHY_BUSY},
        {UI_STR_BACKUP_FAILED, UI_STR_BACKUP_WHY_NOTHING},
        {UI_STR_BACKUP_FAILED, UI_STR_BACKUP_WHY_NO_DIALOG},
        {UI_STR_BACKUP_FAILED, UI_STR_BACKUP_WHY_NO_SPACE},
        {UI_STR_RESTORE_FAILED, UI_STR_BACKUP_WHY_READ},
        {UI_STR_RESTORE_FAILED, UI_STR_BACKUP_WHY_NOT_BACKUP},
        {UI_STR_RESTORE_FAILED, UI_STR_BACKUP_WHY_NEWER},
        {UI_STR_RESTORE_FAILED, UI_STR_BACKUP_WHY_DAMAGED},
        {UI_STR_RESTORE_FAILED, UI_STR_BACKUP_WHY_UNSAFE},
        {UI_STR_RESTORE_FAILED, UI_STR_BACKUP_WHY_TOO_BIG},
        {UI_STR_STATES, UI_STR_STATES_REFUSED_UNUSED},
        {UI_STR_STATES, UI_STR_STATES_OFF},
        {UI_STR_STATES, UI_STR_STATES_EMPTY},
        {UI_STR_STATES, UI_STR_STATES_PAUSE_FIRST},
        {UI_STR_STATES, UI_STR_STATES_PAUSE_FIRST_LOAD},
        {UI_STR_STATES, UI_STR_STATES_REFUSED_BUILD},
        {UI_STR_STATES, UI_STR_STATES_REFUSED_BUSY},
        {UI_STR_STATES, UI_STR_STATES_REFUSED_CHECK},
        {UI_STR_STATES, UI_STR_STATES_REFUSED_DISC},
        {UI_STR_STATES, UI_STR_STATES_SAVE_FAILED},
        {UI_STR_STATES, UI_STR_STATES_CKPT_LOADED},
        {UI_STR_STATES, UI_STR_STATES_CKPT_NONE},
        {UI_STR_STATES, UI_STR_STATES_DELETED},
        {UI_STR_STATES, UI_STR_STATES_LOADED},
        {UI_STR_STATES, UI_STR_STATES_SAVED},
        {UI_STR_STATES, UI_STR_STATES_WENT_BACK},
        {UI_STR_STATES, UI_STR_STATES_NOT_HERE},
        {UI_STR_STATES, UI_STR_DIFF_STATES_LOCKED},
        {UI_STR_STATES, UI_STR_DIFF_STATES_SAVE_LOCKED},
        {UI_STR_STEAM_ADDED, UI_STR_STEAM_ADDED_BODY},
        {UI_STR_STEAM_EXISTS, -1},
        {UI_STR_STEAM_RUNNING, UI_STR_STEAM_RUNNING_BODY},
        {UI_STR_STEAM_NOT_FOUND, UI_STR_STEAM_NOT_FOUND_BODY},
        {UI_STR_STEAM_NO_USER, UI_STR_STEAM_NO_USER_BODY},
        {UI_STR_STEAM_FAILED, UI_STR_STEAM_FAILED_BODY},
        {UI_STR_DESKTOP_ADDED, UI_STR_DESKTOP_ADDED_BODY},
        {UI_STR_DESKTOP_FAILED, UI_STR_DESKTOP_FAILED_BODY},
        {UI_STR_SOFT_TITLE, UI_STR_SOFT_NO_NODE},
        {UI_STR_SOFT_TITLE, UI_STR_SOFT_NO_GROUP},
        {UI_STR_SOFT_TITLE, UI_STR_SOFT_CHOSEN},
        {UI_STR_SOFT_TITLE, UI_STR_SOFT_NEXT},
        {UI_STR_SOFT_TITLE, UI_STR_SOFT_UNKNOWN},
        {UI_STR_SOFT_TITLE, UI_STR_SOFT_GENERIC},
        {UI_STR_POPUP_TEST_TITLE, UI_STR_POPUP_TEST_BODY},
    };
    /* the folder popups of the Graphics driver page (settings.c
       gpuFolderPopup: the path put in, then broken into lines) */
    static const int kFolder[] = {UI_STR_GPU_DRIVER_NO_PICKER, UI_STR_GPU_DRIVER_NO_PICKER_APP,
                                  UI_STR_GPU_DRIVER_CANCELLED};
    static const char kDir[] = "Android/data/com.defnf.icopc/files/drivers/sample";
    static const char kCardA[] = "NVIDIA GeForce RTX 3090", kCardB[] = "Intel(R) UHD Graphics 770";
    const int one[1] = {12345};
    s_pfChecked = 0;
    s_pfTitles = 0;
    s_pfLowest = 0.0f;
    useConfig("version = 1\n");
    (void)enterMain(1);
    for (int lang = 0; lang < UI_LANG_TABLES; lang++) {
        char t[2 * UI_POPUP_TEXT], b[2 * UI_POPUP_TEXT], x[2 * UI_POPUP_TEXT];
        ico_opt_set_ui_language(lang);
        frame(0);
        frame(0);
        for (unsigned i = 0; i < sizeof(kAlone) / sizeof(kAlone[0]); i++) {
            popupFits(lang, "title", kAlone[i], ui_str((UiStrId)kAlone[i]), "");
        }
        for (unsigned i = 0; i < sizeof(kPair) / sizeof(kPair[0]); i++) {
            popupFits(lang, "body", kPair[i][1], ui_str((UiStrId)kPair[i][0]),
                      kPair[i][1] < 0 ? "" : ui_str((UiStrId)kPair[i][1]));
        }
        for (unsigned i = 0; i < sizeof(kFolder) / sizeof(kFolder[0]); i++) {
            ui__settings_fmt(kFolder[i], "s", NULL, "Android/data/com.defnf.icopc/files/drivers", x,
                             UI_POPUP_TEXT);
            ui__settings_wrap_text(x, UI_POPUP_BODY_SIZE, UI_POPUP_BODY_WIDTH, b, UI_POPUP_TEXT);
            popupFits(lang, "folder", kFolder[i], ui_str(UI_STR_SECTION_GPU_DRIVER), b);
        }
        /* the renderer or the card that did not start: a sentence as the title */
        snprintf(t, sizeof(t), ui_str(UI_STR_GRAPHICS_FAILED), "OpenGL ES", "Vulkan");
        popupFits(lang, "title", UI_STR_GRAPHICS_FAILED, t, "");
        snprintf(t, sizeof(t), ui_str(UI_STR_GRAPHICS_ADAPTER_FAILED), kCardA, kCardB);
        popupFits(lang, "title", UI_STR_GRAPHICS_ADAPTER_FAILED, t, "");
        /* the start that moved to another renderer */
        snprintf(b, sizeof(b), ui_str(UI_STR_START_GUARD_BODY), "OpenGL ES", "Vulkan");
        popupFits(lang, "body", UI_STR_START_GUARD_BODY, ui_str(UI_STR_START_GUARD_TITLE), b);
        /* the save states' notices with a number or another version in them,
           the loaded one that says how to go back on a single line */
        {
            static const int kSlot[] = {UI_STR_STATES_LOADED_BACK, UI_STR_STATES_BROUGHT_BACK};
            for (unsigned i = 0; i < sizeof(kSlot) / sizeof(kSlot[0]); i++) {
                snprintf(b, sizeof(b), ui_str((UiStrId)kSlot[i]), 1);
                popupFits(lang, "body", kSlot[i], ui_str(UI_STR_STATES), b);
                CHECK(strchr(b, '\n') == NULL &&
                          ui_measure_menu_text(UI_POPUP_BODY_SIZE, b) <= UI_POPUP_BODY_WIDTH,
                      "language %d, notice %d: one line (%.0f of %.0f)", lang, kSlot[i],
                      (double)ui_measure_menu_text(UI_POPUP_BODY_SIZE, b),
                      (double)UI_POPUP_BODY_WIDTH);
            }
            char ckpt[UI_POPUP_TEXT];
            snprintf(ckpt, sizeof(ckpt), ui_str(UI_STR_STATES_CKPT_LOADED), "v0.12.8");
            snprintf(b, sizeof(b), "%s\n%s", ckpt, ui_str(UI_STR_STATES_BACK_HOW));
            popupFits(lang, "body", UI_STR_STATES_BACK_HOW, ui_str(UI_STR_STATES), b);
            snprintf(b, sizeof(b), "%s\n%s", ui_str(UI_STR_STATES_PAUSE_FIRST),
                     ui_str(UI_STR_STATES_QUICK_HINT));
            popupFits(lang, "body", UI_STR_STATES_QUICK_HINT, ui_str(UI_STR_STATES), b);
        }
        /* the backup's and the texture export's ends */
        popupFits(lang, "body", UI_STR_BACKUP_DONE_BODY, ui_str(UI_STR_BACKUP_DONE),
                  ui__settings_fmt(UI_STR_BACKUP_DONE_BODY, "ds", one, kDir, b, UI_POPUP_TEXT));
        popupFits(
            lang, "body", UI_STR_EXPORT_TEXTURES_DONE_BODY, ui_str(UI_STR_EXPORT_TEXTURES_DONE),
            ui__settings_fmt(UI_STR_EXPORT_TEXTURES_DONE_BODY, "ds", one, kDir, b, UI_POPUP_TEXT));
        popupFits(lang, "body", UI_STR_EXPORT_TEXTURES_STOPPED_BODY,
                  ui_str(UI_STR_EXPORT_TEXTURES_STOPPED),
                  ui__settings_fmt(UI_STR_EXPORT_TEXTURES_STOPPED_BODY, "d", one, NULL, b,
                                   UI_POPUP_TEXT));
        popupFits(
            lang, "body", UI_STR_EXPORT_TEXTURES_FAILED_BODY, ui_str(UI_STR_EXPORT_TEXTURES_FAILED),
            ui__settings_fmt(UI_STR_EXPORT_TEXTURES_FAILED_BODY, "s", one, kDir, b, UI_POPUP_TEXT));
        /* the restore's question: every line it can have (settings_backup.c) */
        {
            static const int kLines[3] = {UI_STR_RESTORE_VERSION, UI_STR_RESTORE_SAVED,
                                          UI_STR_RESTORE_DISCS};
            static const char *const kWith[3] = {"v0.12.7", "2026-12-21 23:59",
                                                 "SCES-50760, SCPS-11003, SCPS-56001, SCUS-97113"};
            size_t n = 0;
            for (int i = 0; i < 3; i++) {
                ui__settings_fmt(kLines[i], "s", NULL, kWith[i], x, 160);
                n += (size_t)snprintf(b + n, sizeof(b) - n, "%s%s", n > 0 ? "\n" : "", x);
            }
            snprintf(b + n, sizeof(b) - n, "\n%s\n%s", ui_str(UI_STR_RESTORE_OTHER_DISC),
                     ui_str(UI_STR_RESTORE_PRESS));
            popupFits(lang, "body", UI_STR_RESTORE_PRESS, ui_str(UI_STR_RESTORE_ASK_TITLE), b);
        }
        /* the model viewer's export (model_viewer.c saveDone) */
        snprintf(t, sizeof(t), ui_str(UI_STR_MV_SAVED_FMT), 12345, "dump/SCES-50760/models");
        popupFits(lang, "title", UI_STR_MV_SAVED_FMT, t, "");
        /* photo mode: the Film effect's word, a saved picture's name */
        for (int m = 0; m < ICO_PHOTO_FILM_MODES; m++) {
            popupFits(lang, "film", m, ui_str(UI_STR_OPT_FILM_EFFECT),
                      ui__photo_film_word(m, x, 64));
        }
        popupFits(lang, "body", UI_STR_PHOTO_SAVED, ui_str(UI_STR_PHOTO_SAVED),
                  "ico_2026-12-21_23-59-59.png");
        popupFits(lang, "body", UI_STR_PHOTO_FAILED, ui_str(UI_STR_PHOTO_FAILED),
                  "ico_2026-12-21_23-59-59.png");
        /* the achievements: the port's words, broken as achievements.c breaks them */
        for (int a = UI_STR_ACH_FIRST; a < UI_STR_ACH_LAST; a += 2) {
            ico_ach_popup_wrap(ui_str((UiStrId)(a + 1)), b, UI_POPUP_TEXT);
            popupFits(lang, "achievement", a, ui_str((UiStrId)a), b);
        }
    }
    ico_opt_set_ui_language(-1);
    frame(0);
    CHECK(s_pfChecked >= UI_LANG_TABLES * 100, "the popups were found (%d)", s_pfChecked);
    /* the longest, the Chromebook notice of eight lines, ends near the
       middle of the screen */
    CHECK(s_pfLowest > 200.0f && s_pfLowest < 300.0f,
          "the lowest box ends on grid line %.1f of 450", (double)s_pfLowest);
    printf("settings_adapter_test: %d popups (%d with a title of two lines or more), the lowest "
           "box ends on grid line %.1f of 450\n",
           s_pfChecked, s_pfTitles, (double)s_pfLowest);
}

int main(int argc, char **argv)
{
    snprintf(s_dir, sizeof(s_dir), "%s", argc > 1 ? argv[1] : ".");
    setEnv("LC_ALL", NULL);
    setEnv("LANG", "en_GB.UTF-8");
    if (argc > 2) {
        /* the other discs: the row on their numbers */
        CHECK(ico_region_select(argv[2]) == 0, "the %s region", argv[2]);
        testRow();
        testDriverLossNote();
        testPopupsFit();
        CHECK(ico_region_select("pal") == 0, "the European region again");
        printf("settings_adapter_test %s: %s\n", argv[2], failures ? "failed" : "ok");
        return failures ? 1 : 0;
    }
    testRow();
    testApply();
    testKeepWait();
    testKeepWaitTap();
    testRevertLine();
    testAndroidRow();
    testSoftware();
    testDriverLossNote();
    testPopupsFit();
    if (failures) {
        printf("settings_adapter_test: %d failure(s)\n", failures);
        return 1;
    }
    printf("settings_adapter_test: ok\n");
    return 0;
}
