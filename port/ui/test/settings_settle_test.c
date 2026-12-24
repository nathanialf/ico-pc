/* settings_settle_test.c: the display rows whose change makes the picture's
 * targets again (Resolution, Aspect, Window mode, ...) come into force once
 * the player stops pressing (video_options.h ico_video_choose).
 *
 * - five quick presses on Resolution: the row and the kept options have
 *   each at once, the window sees one change, ICO_VIDEO_SETTLE_MS after the
 *   last press, with the last value
 * - leaving the row, the page, or the program right after a press: in force
 *   there and then, and in the saved file
 * - the page gone from under a press (a state loaded): the pause still ends
 * - presses that come back to the value in force: no change at all
 * - Window mode: the row steps from its own waiting choice, not from what
 *   the window still is
 * - a row that remakes nothing (Vsync) is in force at the press
 * - the pause is for slow changes: a press is in force at the next pump once
 *   a change was measured quick, waits again after a slow one, and waits
 *   with none measured
 * - no window (nothing ticks): in force at the press
 *
 * argv[1]: the work folder. */
#include "settings_fixture.h"

static uint64_t s_now = 1000;

/* the window's pump, every 20 ms, for ms; the serial's changes counted as
   video_apply sees them */
static unsigned s_applied, s_seen;

static void pump(unsigned ms)
{
    for (unsigned t = 0; t < ms; t += 20) {
        s_now += 20;
        ico_video_settle_tick(s_now);
        if (ico_video_serial() != s_seen) {
            s_seen = ico_video_serial();
            s_applied++;
        }
    }
}

static int chosen(void)
{
    IcoVideoOptions o;
    ico_video_get(&o);
    return o.resScale;
}

static int live(void)
{
    IcoVideoOptions o;
    ico_video_in_force(&o);
    return o.resScale;
}

static int s_page;

static void start(UiSettingsOpt row)
{
    useConfig("version = 1\n[video]\npreset = \"custom\"\nresolution = \"1x\"\n");
    ico_video_reload();
    s_page = openPage(enterMain(1), 0, UI_PAGE_DISPLAY);
    lt_ext_layout(s_page)->curItem = ui_settings_row_of(UI_PAGE_DISPLAY, row);
    frame(0);
    pump(20);
    s_applied = 0;
}

static int savedHas(const char *words)
{
    static char text[16384];
    FILE *f = fopen(ico_config_toml_path(), "rb");
    size_t n = f != NULL ? fread(text, 1, sizeof(text) - 1, f) : 0;
    text[n] = '\0';
    if (f != NULL) {
        fclose(f);
    }
    return strstr(text, words) != NULL;
}

static int s_window; /* what the window is, for the Window mode row */

static int windowIs(void)
{
    return s_window;
}

int main(int argc, char **argv)
{
    snprintf(s_dir, sizeof(s_dir), "%s", argc > 1 ? argv[1] : ".");
    setEnv("LC_ALL", NULL);
    setEnv("LANG", "en_GB.UTF-8");

    /* no window yet: at once */
    useConfig("version = 1\n[video]\npreset = \"custom\"\nresolution = \"1x\"\n");
    ico_video_reload();
    s_page = openPage(enterMain(1), 0, UI_PAGE_DISPLAY);
    lt_ext_layout(s_page)->curItem = ui_settings_row_of(UI_PAGE_DISPLAY, UI_OPT_RESOLUTION);
    frame(0);
    press(LT_PAD_RIGHT);
    CHECK(live() == 2, "no window: 2x at the press (%d)", live());

    /* five quick presses: one change */
    start(UI_OPT_RESOLUTION);
    for (int i = 0; i < 5; i++) {
        const int was = chosen();
        press(LT_PAD_RIGHT);
        CHECK(chosen() != was, "press %d: the row has its value at once (%dx)", i + 1, chosen());
        pump(200);
    }
    const int last = chosen();
    pump(ICO_VIDEO_SETTLE_MS - 200 - 40);
    CHECK(s_applied == 0, "the window saw %u changes before the pause ended", s_applied);
    pump(ICO_VIDEO_SETTLE_MS);
    CHECK(s_applied == 1, "five quick presses: %u changes in the window, want 1", s_applied);
    CHECK(live() == last && last > 1, "with the last value (%d, %d)", live(), last);

    /* the row left right after a press */
    start(UI_OPT_RESOLUTION);
    press(LT_PAD_RIGHT);
    lt_ext_layout(s_page)->curItem = ui_settings_row_of(UI_PAGE_DISPLAY, UI_OPT_VSYNC);
    frame(0);
    pump(20);
    CHECK(s_applied == 1 && live() == 2, "leaving the row: in force (%u, %dx)", s_applied, live());

    /* the page left right after a press */
    start(UI_OPT_RESOLUTION);
    press(LT_PAD_RIGHT);
    press(LT_PAD_TRIANGLE);
    pump(20);
    CHECK(s_applied == 1 && live() == 2, "leaving the page: in force (%u, %dx)", s_applied, live());
    CHECK(savedHas("resolution = \"2x\""), "and saved");

    /* the program closed right after a press */
    start(UI_OPT_RESOLUTION);
    press(LT_PAD_RIGHT);
    CHECK(ui_settings_save_on_quit() == 0 && savedHas("resolution = \"2x\""),
          "closing the game: the press saved");

    /* the page gone from under the press: no page runs, the window does */
    start(UI_OPT_RESOLUTION);
    press(LT_PAD_RIGHT);
    pump(ICO_VIDEO_SETTLE_MS + 40);
    CHECK(s_applied == 1 && live() == 2, "no page: in force (%u, %dx)", s_applied, live());

    /* there and back */
    start(UI_OPT_RESOLUTION);
    press(LT_PAD_RIGHT);
    press(LT_PAD_LEFT);
    pump(ICO_VIDEO_SETTLE_MS + 40);
    CHECK(s_applied == 0 && live() == 1, "there and back: no change (%u)", s_applied);

    /* Window mode, the window still windowed while the choice waits */
    ui_settings_set_window_mode_query(windowIs);
    s_window = ICO_WINDOW_WINDOWED;
    start(UI_OPT_WINDOW_MODE);
    press(LT_PAD_RIGHT);
    CHECK(strcmp(ui_settings_value_text(UI_OPT_WINDOW_MODE), "Borderless") == 0,
          "Window mode shows the choice (%s)", ui_settings_value_text(UI_OPT_WINDOW_MODE));
    press(LT_PAD_RIGHT);
    pump(ICO_VIDEO_SETTLE_MS + 40);
    {
        IcoVideoOptions o;
        ico_video_in_force(&o);
        CHECK(s_applied == 1 && o.windowMode == ICO_WINDOW_FULLSCREEN,
              "two presses: Fullscreen, one change (%d, %u)", o.windowMode, s_applied);
    }
    CHECK(strcmp(ui_settings_value_text(UI_OPT_WINDOW_MODE), "Windowed") == 0,
          "once asked, the row is the window's own mode again (%s)",
          ui_settings_value_text(UI_OPT_WINDOW_MODE));
    ui_settings_set_window_mode_query(NULL);

    /* the last change's own time decides: under ICO_VIDEO_QUICK_MS no pause */
    static const struct {
        double ms;
        int wait;
    } kTook[] = {{-1.0, 1},
                 {ICO_VIDEO_QUICK_MS - 1.0, 0},
                 {ICO_VIDEO_QUICK_MS, 1},
                 {40.0, 0},
                 {5800.0, 1},
                 {40.0, 0},
                 {-1.0, 1}};

    for (size_t i = 0; i < sizeof(kTook) / sizeof(kTook[0]); i++) {
        ico_video_change_took(kTook[i].ms);
        start(UI_OPT_RESOLUTION);
        press(LT_PAD_RIGHT);
        pump(20);
        CHECK(s_applied == (kTook[i].wait ? 0u : 1u) && live() == (kTook[i].wait ? 1 : 2),
              "last change %.0f ms: %u changes at the next pump (%dx)", kTook[i].ms, s_applied,
              live());
        pump(ICO_VIDEO_SETTLE_MS + 40);
        CHECK(s_applied == 1 && live() == 2, "last change %.0f ms: %u changes in all (%dx)",
              kTook[i].ms, s_applied, live());
    }
    /* two presses waiting when a quick time comes in: one change */
    start(UI_OPT_RESOLUTION);
    press(LT_PAD_RIGHT);
    press(LT_PAD_RIGHT);
    ico_video_change_took(40.0);
    pump(20);
    CHECK(s_applied == 1 && live() == chosen(), "waiting presses at a quick time: %u", s_applied);
    ico_video_change_took(-1.0);

    /* a row that makes no target */
    start(UI_OPT_VSYNC);
    press(LT_PAD_RIGHT);
    pump(20);
    CHECK(s_applied == 1, "Vsync: at the press (%u)", s_applied);

    if (failures) {
        printf("settings_settle_test: %d failure(s)\n", failures);
        return 1;
    }
    printf("settings_settle_test: ok\n");
    return 0;
}
