/* settings_extra_test.c's Graphics driver cases (testGpuDriver and its fake
 * host): included by settings_extra_test.c where they stood, so they share its
 * helpers; a file of their own keeps it under the repository's file size
 * cap. */

/* Settings > Graphics driver (a fake host), the Quit game label */
static int s_gpuN = 0, s_gpuSel = -1, s_gpuFailed = -1, s_gpuAdreno = 1;
static int s_gpuBegins, s_gpuPolls, s_gpuRemoved = -99, s_gpuSelects;
static int s_gpuResult[8], s_gpuResultN, s_gpuResultAt;
static int s_gpuFiles, s_gpuFileBegins, s_gpuFileBegun = -99;
static const char *const kGpuFileNames[2] = {"turnip-a.zip", "B.ZIP"};
static const char *const kGpuNames[3] = {"Turnip 24.1", "Turnip 25.0", "Mesa"};

static int gpuCount(void)
{
    return s_gpuN;
}

static const char *gpuName(int i)
{
    return kGpuNames[i];
}

static int gpuSelected(void)
{
    return s_gpuSel;
}

static void gpuSelect(int i)
{
    s_gpuSel = i;
    s_gpuSelects++;
    s_gpuFailed = -1; /* as the real host: a new choice forgets the failure */
}

static int gpuLastFailed(int i)
{
    return i == s_gpuFailed;
}

static int gpuAdreno(void)
{
    return s_gpuAdreno;
}

static int gpuBegin(void)
{
    s_gpuBegins++;
    return 0;
}

static int gpuPoll(void)
{
    s_gpuPolls++;
    return s_gpuResultAt < s_gpuResultN ? s_gpuResult[s_gpuResultAt++] : UI_GPU_INSTALL_PENDING;
}

static void gpuRemove(int i)
{
    s_gpuRemoved = i;
    s_gpuN--;
}

static int gpuFileCount(void)
{
    return s_gpuFiles;
}

static const char *gpuFileName(int i)
{
    return kGpuFileNames[i];
}

static int gpuFileBegin(int i)
{
    s_gpuFileBegins++;
    s_gpuFileBegun = i;
    return 0;
}

static int s_gpuLost;

static const char *gpuFolderPath(void)
{
    return "Android/data/test/files/drivers";
}

static int gpuLostOnStock(void)
{
    return s_gpuLost;
}

/* the last-seen words per driver (-1 the phone's own); "" for the second
   driver, which has not been started */
static int s_gpuInfoOn = 0;

static const char *gpuInfo(int i)
{
    if (!s_gpuInfoOn) {
        return NULL;
    }
    return i < 0    ? "Qualcomm's driver 512.676.1, Vulkan 1.3"
           : i == 0 ? "Turnip, Mesa 25.3.0, Vulkan 1.4"
                    : "Not started yet, so its version is not known.";
}

static const char *gpuInstallWhy(void)
{
    return "this driver package is not built for this phone's 16 KB memory pages";
}

static const UiGpuDriverHost kGpuHost = {gpuCount,      gpuName,        gpuSelected, gpuSelect,
                                         gpuLastFailed, gpuAdreno,      gpuBegin,    gpuPoll,
                                         gpuRemove,     gpuFileCount,   gpuFileName, gpuFileBegin,
                                         gpuFolderPath, gpuLostOnStock, gpuInfo,     gpuInstallWhy};

static int an22bShown(UiSettingsPage page, UiSettingsOpt opt)
{
    const int row = ui_settings_row_of(page, opt);
    return row >= 0 && ui_settings_row_shown(row);
}

/* the main page's Graphics driver link: its row, -1 */
static int an22bLink(void)
{
    int labels[20];
    const int n = ui_settings_page_rows(UI_PAGE_MAIN, labels, NULL, NULL, 20);
    for (int i = 0; i < n; i++) {
        if (strcmp(lt_ext_row_text(labels[i]), "Graphics driver") == 0) {
            return labels[i];
        }
    }
    return -1;
}

static void an22bResult(int a, int b)
{
    s_gpuResult[0] = a;
    s_gpuResult[1] = b;
    s_gpuResultN = 2;
    s_gpuResultAt = 0;
}

static int s_an22bQuits;
static int s_an22bGame;

static void an22bQuit(void)
{
    s_an22bQuits++;
}

static int an22bIsGame(void)
{
    return s_an22bGame;
}

/* the text of a row of layout l starting with prefix, -1 */
static int an22bTextIn(int l, const char *text)
{
    const LtProp *lay = lt_ext_layout(l);
    for (int j = lay->first; j < lay->last; j++) {
        if (strcmp(lt_ext_row_text(j), text) == 0) {
            return j;
        }
    }
    return -1;
}

static void testGpuDriver(void)
{
    ui_settings_set_gpu_driver_host(NULL);
    ui_popup_reset();

    /* no host: the link is there and hidden */
    enterMain(1);
    frame(0);
    CHECK(an22bLink() >= 0 && !ui_settings_row_shown(an22bLink()),
          "no host: the Graphics driver link is hidden");

    /* a host: the link shows after Effects and opens the page */
    s_gpuN = 2;
    s_gpuSel = -1;
    s_gpuFailed = -1;
    s_gpuAdreno = 1;
    ui_settings_set_gpu_driver_host(&kGpuHost);
    int mainL = enterMain(1);
    frame(0);
    {
        int labels[20];
        ui_settings_page_rows(UI_PAGE_MAIN, labels, NULL, NULL, 20);
        const int link = an22bLink();
        CHECK(link == labels[4] && ui_settings_row_shown(link),
              "host: the link shows after Effects and Graphics (%d)", link);
        CHECK(lt_ext_prop(link)->right == ui_settings_page_layout(UI_PAGE_GPU_DRIVER),
              "the link opens the page");
    }
    const int gpuL = openPage(mainL, 4, UI_PAGE_GPU_DRIVER);
    const int driver = ui_settings_row_of(UI_PAGE_GPU_DRIVER, UI_OPT_GPU_DRIVER);
    CHECK(strcmp(ui_settings_value_text(UI_OPT_GPU_DRIVER), "Built-in") == 0, "Built-in at first");
    CHECK(an22bShown(UI_PAGE_GPU_DRIVER, UI_OPT_GPU_ADD), "Add shows on an Adreno");
    CHECK(!an22bShown(UI_PAGE_GPU_DRIVER, UI_OPT_GPU_REMOVE), "Remove is hidden on Built-in");

    /* Right steps Built-in, the first, the second, around; each choice goes to the host */
    lt_ext_layout(gpuL)->curItem = driver;
    press(0x2000);
    CHECK(s_gpuSel == 0 && strcmp(ui_settings_value_text(UI_OPT_GPU_DRIVER), "Turnip 24.1") == 0,
          "Right: the first driver (%d)", s_gpuSel);
    CHECK(an22bShown(UI_PAGE_GPU_DRIVER, UI_OPT_GPU_REMOVE), "Remove shows on a driver");
    ui_settings_step(UI_OPT_GPU_DRIVER, 1);
    CHECK(s_gpuSel == 1, "Right: the second driver (%d)", s_gpuSel);
    ui_settings_step(UI_OPT_GPU_DRIVER, 1);
    CHECK(s_gpuSel == -1, "Right wraps to Built-in (%d)", s_gpuSel);
    ui_settings_step(UI_OPT_GPU_DRIVER, -1);
    CHECK(s_gpuSel == 1, "Left wraps to the last driver (%d)", s_gpuSel);

    /* the one that did not start keeps its name on the row; the page's note
       says so (a sentence fits there, not in the value box) */
    s_gpuFailed = 1;
    frame(0);
    CHECK(strcmp(ui_settings_value_text(UI_OPT_GPU_DRIVER), "Turnip 25.0") == 0, "failed: %s",
          ui_settings_value_text(UI_OPT_GPU_DRIVER));
    {
        const int note = ui_settings_note_row_of(UI_PAGE_GPU_DRIVER, UI_OPT_GPU_DRIVER);
        CHECK(note >= 0 && strstr(lt_ext_row_text(note), "did not start") != NULL,
              "failed: the note says so (%s)", note >= 0 ? lt_ext_row_text(note) : "-");
    }
    s_gpuFailed = -1;
    frame(0);
    {
        const int note = ui_settings_note_row_of(UI_PAGE_GPU_DRIVER, UI_OPT_GPU_DRIVER);
        CHECK(note >= 0 && strstr(lt_ext_row_text(note), "Adreno") != NULL,
              "the note is back to the Adreno line");
    }
    /* as the real host leaves it after a failure (gpu_driver_android.c
       driver_failed): the choice back on Built-in, the driver remembered as
       failed; the note says so until a driver is chosen again */
    s_gpuSel = -1;
    s_gpuFailed = 1;
    frame(0);
    CHECK(strcmp(ui_settings_value_text(UI_OPT_GPU_DRIVER), "Built-in") == 0,
          "after a failure: Built-in (%s)", ui_settings_value_text(UI_OPT_GPU_DRIVER));
    {
        const int note = ui_settings_note_row_of(UI_PAGE_GPU_DRIVER, UI_OPT_GPU_DRIVER);
        CHECK(note >= 0 && strstr(lt_ext_row_text(note), "did not start") != NULL,
              "after a failure: the note says so on Built-in (%s)",
              note >= 0 ? lt_ext_row_text(note) : "-");
    }
    ui_settings_step(UI_OPT_GPU_DRIVER, 1);
    frame(0);
    CHECK(s_gpuSel == 0 && s_gpuFailed == -1, "a new choice forgets the failure (%d %d)", s_gpuSel,
          s_gpuFailed);
    {
        const int note = ui_settings_note_row_of(UI_PAGE_GPU_DRIVER, UI_OPT_GPU_DRIVER);
        CHECK(note >= 0 && strstr(lt_ext_row_text(note), "Adreno") != NULL,
              "a new choice: the note is the Adreno line again");
    }
    /* each driver's last-seen words head the note: the phone's own, the
       first driver, the one never started; a failed driver's note keeps
       its words after the line, and with no line the note is as before */
    s_gpuInfoOn = 1;
    s_gpuSel = -1;
    s_gpuFailed = -1;
    frame(0);
    {
        const int note = ui_settings_note_row_of(UI_PAGE_GPU_DRIVER, UI_OPT_GPU_DRIVER);
        const char *t = note >= 0 ? lt_ext_row_text(note) : "";
        CHECK(strstr(t, "512.676.1") != NULL && strstr(t, "Vulkan 1.3") != NULL &&
                  strstr(t, "Adreno") != NULL,
              "the phone's own driver: its line, then the Adreno note (%s)", t);
        CHECK(strstr(t, "Mesa 25.3.0") == NULL, "the phone's own driver: not the Turnip line");
    }
    ui_settings_step(UI_OPT_GPU_DRIVER, 1);
    frame(0);
    {
        const int note = ui_settings_note_row_of(UI_PAGE_GPU_DRIVER, UI_OPT_GPU_DRIVER);
        const char *t = note >= 0 ? lt_ext_row_text(note) : "";
        CHECK(s_gpuSel == 0 && strstr(t, "Turnip, Mesa 25.3.0") != NULL &&
                  strstr(t, "Vulkan 1.4") != NULL && strstr(t, "512.676.1") == NULL &&
                  strstr(t, "Adreno") != NULL,
              "the first driver: the Turnip line (%s)", t);
    }
    ui_settings_step(UI_OPT_GPU_DRIVER, 1);
    frame(0);
    {
        const int note = ui_settings_note_row_of(UI_PAGE_GPU_DRIVER, UI_OPT_GPU_DRIVER);
        const char *t = note >= 0 ? lt_ext_row_text(note) : "";
        CHECK(s_gpuSel == 1 && strstr(t, "Not started yet") != NULL && strstr(t, "Adreno") != NULL,
              "a driver never started: the sentence says so (%s)", t);
    }
    s_gpuFailed = 1;
    frame(0);
    {
        const int note = ui_settings_note_row_of(UI_PAGE_GPU_DRIVER, UI_OPT_GPU_DRIVER);
        const char *t = note >= 0 ? lt_ext_row_text(note) : "";
        CHECK(strstr(t, "did not start") != NULL, "a failed driver: its note stays (%s)", t);
    }
    s_gpuFailed = -1;
    s_gpuInfoOn = 0;
    s_gpuSel = 0;
    frame(0);
    {
        const int note = ui_settings_note_row_of(UI_PAGE_GPU_DRIVER, UI_OPT_GPU_DRIVER);
        const char *t = note >= 0 ? lt_ext_row_text(note) : "";
        CHECK(strstr(t, "Turnip, Mesa") == NULL && strstr(t, "Adreno") != NULL,
              "no line from the host: the note alone again (%s)", t);
    }
    /* a loss on the phone's own Qualcomm driver: the note names the driver
       package route and the folder's path; a failed driver's note wins */
    s_gpuLost = 1;
    frame(0);
    {
        const int note = ui_settings_note_row_of(UI_PAGE_GPU_DRIVER, UI_OPT_GPU_DRIVER);
        CHECK(note >= 0 && strstr(lt_ext_row_text(note), "Turnip") != NULL &&
                  strstr(lt_ext_row_text(note), "Android/data/test/files/drivers") != NULL,
              "after a loss: the note names Turnip and the folder (%s)",
              note >= 0 ? lt_ext_row_text(note) : "-");
    }
    s_gpuFailed = s_gpuSel; /* the chosen driver failed: gpuShowFailed looks at the choice */
    frame(0);
    {
        const int note = ui_settings_note_row_of(UI_PAGE_GPU_DRIVER, UI_OPT_GPU_DRIVER);
        CHECK(note >= 0 && strstr(lt_ext_row_text(note), "did not start") != NULL,
              "a loss and a failed driver: the failed driver's note");
    }
    s_gpuFailed = -1;
    s_gpuLost = 0;
    frame(0);

    /* Add: the picker opens, the page polls every frame until it answers */
    frame(0);
    const int add = ui_settings_row_of(UI_PAGE_GPU_DRIVER, UI_OPT_GPU_ADD);
    lt_ext_layout(gpuL)->curItem = add;
    s_gpuBegins = s_gpuPolls = 0;
    an22bResult(UI_GPU_INSTALL_PENDING, UI_GPU_INSTALL_ADDED);
    press(0x40);
    CHECK(s_gpuBegins == 1, "Cross on Add opens the picker (%d)", s_gpuBegins);
    for (int k = 0; k < 4; k++) {
        frame(0);
    }
    CHECK(s_gpuPolls == 2, "polled until the answer, then stopped (%d)", s_gpuPolls);
    CHECK(strcmp(ui_popup_title(), "Driver added") == 0, "added: \"%s\"", ui_popup_title());

    static const struct {
        int result;
        const char *title;
        const char *body; /* the popup's body with its line breaks as spaces, "" for none */
    } kAnswers[] = {
        {UI_GPU_INSTALL_BAD, "This file is not a driver package.", ""},
        {UI_GPU_INSTALL_NOSPACE, "Not enough space to add this driver.", ""},
        /* a package built for 4 KB pages on a 16 KB phone: the host's sentence */
        {UI_GPU_INSTALL_PAGES, "Graphics driver",
         "this driver package is not built for this phone's 16 KB memory pages"},
        /* the folder routes: the page's name, the sentence and the folder's
           path (this host's own) */
        {UI_GPU_INSTALL_NO_PICKER, "Graphics driver",
         "The file picker did not open. Copy the driver\xE2\x80\x99s zip into the drivers "
         "folder instead: Android/data/test/files/drivers"},
        {UI_GPU_INSTALL_NO_PICKER_APP, "Graphics driver",
         "No app here can choose a file. Copy the driver\xE2\x80\x99s zip into the drivers "
         "folder instead: Android/data/test/files/drivers"},
        {UI_GPU_INSTALL_UNREADABLE, "Unreadable: copy it to this device first", ""},
        {UI_GPU_INSTALL_CANCELLED, "Graphics driver",
         "No file chosen. If no file picker appears, copy the driver\xE2\x80\x99s zip into the "
         "drivers folder and use Add from the drivers folder: Android/data/test/files/drivers"}};

    for (unsigned i = 0; i < sizeof(kAnswers) / sizeof(kAnswers[0]); i++) {
        ui_popup_reset();
        an22bResult(kAnswers[i].result, kAnswers[i].result);
        press(0x40);
        frame(0);
        frame(0);
        CHECK(strcmp(ui_popup_title(), kAnswers[i].title) == 0, "answer %d: \"%s\"",
              kAnswers[i].result, ui_popup_title());
        CHECK(ui_popup_active(), "answer %d: a popup", kAnswers[i].result);
        char body[UI_POPUP_TEXT];
        snprintf(body, sizeof(body), "%s", ui_popup_body());
        for (char *c = body; *c != '\0'; c++) {
            *c = *c == '\n' ? ' ' : *c;
        }
        CHECK(strcmp(body, kAnswers[i].body) == 0, "answer %d: body \"%s\"", kAnswers[i].result,
              body);
    }

    /* Add from the drivers folder: hidden with no zip, shown with two, Left
       and Right go round them, Cross adds the shown one and the same poll
       answers; a second Cross while the copy runs is ignored */
    ui_popup_reset();
    s_gpuFiles = 0;
    frame(0);
    CHECK(!an22bShown(UI_PAGE_GPU_DRIVER, UI_OPT_GPU_ADD_FILE), "no zip: the folder row is hidden");
    s_gpuFiles = 2;
    frame(0);
    CHECK(an22bShown(UI_PAGE_GPU_DRIVER, UI_OPT_GPU_ADD_FILE), "two zips: the folder row shows");
    CHECK(strcmp(ui_settings_value_text(UI_OPT_GPU_ADD_FILE), "turnip-a.zip") == 0, "first zip: %s",
          ui_settings_value_text(UI_OPT_GPU_ADD_FILE));
    ui_settings_step(UI_OPT_GPU_ADD_FILE, 1);
    CHECK(strcmp(ui_settings_value_text(UI_OPT_GPU_ADD_FILE), "B.ZIP") == 0, "Right: %s",
          ui_settings_value_text(UI_OPT_GPU_ADD_FILE));
    ui_settings_step(UI_OPT_GPU_ADD_FILE, 1);
    CHECK(strcmp(ui_settings_value_text(UI_OPT_GPU_ADD_FILE), "turnip-a.zip") == 0,
          "Right wraps: %s", ui_settings_value_text(UI_OPT_GPU_ADD_FILE));
    ui_settings_step(UI_OPT_GPU_ADD_FILE, -1);
    CHECK(strcmp(ui_settings_value_text(UI_OPT_GPU_ADD_FILE), "B.ZIP") == 0, "Left wraps: %s",
          ui_settings_value_text(UI_OPT_GPU_ADD_FILE));
    lt_ext_layout(gpuL)->curItem = ui_settings_row_of(UI_PAGE_GPU_DRIVER, UI_OPT_GPU_ADD_FILE);
    s_gpuFileBegins = 0;
    s_gpuFileBegun = -99;
    s_gpuBegins = 0;
    for (int k = 0; k < 4; k++) {
        s_gpuResult[k] = UI_GPU_INSTALL_PENDING; /* the polls of the two presses' frames */
    }
    s_gpuResult[4] = UI_GPU_INSTALL_UNREADABLE;
    s_gpuResultN = 5;
    s_gpuResultAt = 0;
    press(0x40);
    press(0x40); /* still copying: ignored */
    CHECK(s_gpuFileBegins == 1 && s_gpuFileBegun == 1 && s_gpuBegins == 0,
          "Cross adds the shown zip once (%d, zip %d, picker %d)", s_gpuFileBegins, s_gpuFileBegun,
          s_gpuBegins);
    for (int k = 0; k < 4; k++) {
        frame(0);
    }
    CHECK(strcmp(ui_popup_title(), "Unreadable: copy it to this device first") == 0,
          "unreadable: \"%s\"", ui_popup_title());
    s_gpuFiles = 0;

    /* Remove: Built-in is chosen, the host deletes the chosen one, a box says so */
    ui_popup_reset();
    s_gpuSel = 1;
    frame(0);
    lt_ext_layout(gpuL)->curItem = ui_settings_row_of(UI_PAGE_GPU_DRIVER, UI_OPT_GPU_REMOVE);
    press(0x40);
    CHECK(s_gpuRemoved == 1 && s_gpuSel == -1, "Remove: driver 1 deleted, Built-in chosen (%d %d)",
          s_gpuRemoved, s_gpuSel);
    CHECK(strcmp(ui_popup_title(), "Driver removed") == 0, "removed: \"%s\"", ui_popup_title());
    frame(0);
    CHECK(!an22bShown(UI_PAGE_GPU_DRIVER, UI_OPT_GPU_REMOVE), "Remove hides again");

    /* a phone without Adreno graphics: no Add on the page, and the page's
       link on the main menu is hidden */
    s_gpuAdreno = 0;
    frame(0);
    CHECK(!an22bShown(UI_PAGE_GPU_DRIVER, UI_OPT_GPU_ADD), "non-Adreno: Add is hidden");
    s_gpuBegins = 0;
    lt_ext_layout(gpuL)->curItem = add;
    press(0x40);
    CHECK(s_gpuBegins == 0, "a hidden Add does nothing");
    press(0x10);
    CHECK(settle(mainL, 60), "Triangle: back to the menu");
    for (int k = 0; k < 4; k++) {
        frame(0); /* the main page refreshes */
    }
    CHECK(an22bLink() >= 0 && !ui_settings_row_shown(an22bLink()),
          "non-Adreno: the Graphics driver link is hidden");
    s_gpuAdreno = 1;
    for (int k = 0; k < 4; k++) {
        frame(0);
    }
    CHECK(an22bLink() >= 0 && ui_settings_row_shown(an22bLink()), "Adreno again: the link shows");

    /* the Main page with the link and Developer mode: thirteen rows, in
       the window */
    ico_opt_set_developer_mode(1);
    for (int k = 0; k < 4; k++) {
        frame(0);
    }
    {
        int labels[20], shown = 0;
        const int n = ui_settings_page_rows(UI_PAGE_MAIN, labels, NULL, NULL, 20);
        CHECK(ui_settings_page_scroll(UI_PAGE_MAIN, &shown, NULL, NULL) == 1 && shown == 13,
              "thirteen rows shown, the page scrolls (%d)", shown);
        const LtProperty *back = lt_ext_prop(labels[n - 1]);
        CHECK(!back->defaultMask && back->dispY == winBackY(13), "Back at %d", back->dispY);
        checkPageFits(UI_PAGE_MAIN, "Main (Graphics driver, developer mode)");
    }
    ico_opt_set_developer_mode(0);
    ui_settings_set_gpu_driver_host(NULL);
    frame(0);
    CHECK(!ui_settings_row_shown(an22bLink()), "the host removed: the link hides again");

    /* the strings, in all five languages */
    static const UiStrId kIds[] = {
        UI_STR_SECTION_GPU_DRIVER,     UI_STR_OPT_GPU_DRIVER,       UI_STR_VAL_GPU_BUILTIN,
        UI_STR_GPU_DRIVER_ADD,         UI_STR_GPU_DRIVER_REMOVE,    UI_STR_GPU_DRIVER_NOTE,
        UI_STR_GPU_DRIVER_ADDED,       UI_STR_GPU_DRIVER_BAD,       UI_STR_GPU_DRIVER_REMOVED,
        UI_STR_GPU_DRIVER_FAILED,      UI_STR_GPU_DRIVER_NOSPACE,   UI_STR_QUIT_GAME,
        UI_STR_QUIT_GAME_CONFIRM,      UI_STR_GPU_DRIVER_NO_PICKER, UI_STR_GPU_DRIVER_NO_PICKER_APP,
        UI_STR_GPU_DRIVER_UNREADABLE,  UI_STR_GPU_DRIVER_ADD_FILE,  UI_STR_GPU_DRIVER_CANCELLED,
        UI_STR_GPU_DRIVER_NOTE_LOST,   UI_STR_SECTION_GRAPHICS,     UI_STR_OPT_GRAPHICS_API,
        UI_STR_VAL_GRAPHICS_AUTOMATIC, UI_STR_GRAPHICS_API_NOTE};
    static const UiLang kLangs[5] = {UI_LANG_EN, UI_LANG_FR, UI_LANG_DE, UI_LANG_IT, UI_LANG_ES};
    for (int l = 0; l < 5; l++) {
        for (unsigned i = 0; i < sizeof(kIds) / sizeof(kIds[0]); i++) {
            CHECK(ui_str_in(kLangs[l], kIds[i])[0] != '\0', "language %d, string %d", l, kIds[i]);
        }
    }
    CHECK(strcmp(ui_str_in(UI_LANG_ES, UI_STR_QUIT_GAME_CONFIRM), "\xC2\xBFSalir del juego?") == 0,
          "Spanish question");
}
