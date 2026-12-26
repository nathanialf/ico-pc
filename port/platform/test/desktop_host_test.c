/*
 * port/platform/test/desktop_host_test.c
 *
 * The id the game's window carries (desktop_host.c), read back from SDL
 * (SDL_PROP_APP_METADATA_IDENTIFIER_STRING, which its video drivers give the
 * window): on ChromeOS the old id in the first run over an earlier version's
 * entry, whose new one waits for the title's capture, or for the close when
 * no capture came; the new id in the next run; elsewhere always the one id.
 * The program's path, the icon and the platform are the test's own.
 * argv[1]: a folder the test may write in.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../render/rd_png.h"
#include "app_icon.h"
#include "desktop_entry.h"
#include "desktop_host.h"
#include "desktop_icon.h"
#include "gpu_access_linux.h"
#include "host_fs.h"
#include "steam_shortcut.h"

#include "../ui/settings.h"

static int fails;

#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                 \
            fails++;                                                                               \
        }                                                                                          \
    } while (0)

static IcoGpuAccessFacts s_facts;
static char s_icon[1200], s_exe[1200];
static int s_wanted;

const IcoGpuAccessFacts *ico_gpu_access_current(void)
{
    return &s_facts;
}

int ico_app_icon_wanted(void)
{
    return s_wanted;
}

int ico_app_icon_current_path(char *out, size_t size, int ico)
{
    (void)ico;
    snprintf(out, size, "%s", s_icon);
    return 0;
}

int ico_steam_self_exe(char *out, size_t size)
{
    snprintf(out, size, "%s", s_exe);
    return 0;
}

static int named(const char *id)
{
    const char *got = SDL_GetAppMetadataProperty(SDL_PROP_APP_METADATA_IDENTIFIER_STRING);
    return got != NULL && strcmp(got, id) == 0;
}

static int there(const char *data, const char *id)
{
    return ico_desktop_entry_kind(data, id) == ICO_DESKTOP_ENTRY_OURS;
}

int main(int argc, char **argv)
{
    static uint8_t letter[ICO_ICON_SIZE * ICO_ICON_SIZE * 4];
    const char *const old = ICO_DESKTOP_APP_ID, *const now = ICO_DESKTOP_CHROMEOS_ID;
    char base[1024], data[1100];
    uint8_t *png = NULL;
    size_t n = 0;
    FILE *f;

    if (argc < 2) {
        printf("usage: desktop_host_test <scratch folder>\n");
        return 2;
    }
    snprintf(base, sizeof(base), "%s/desktop_host_scratch", argv[1]);
    ico_mkdir(base);
    snprintf(data, sizeof(data), "%s/share", base);
    CHECK(setenv("XDG_DATA_HOME", data, 1) == 0);
    snprintf(s_icon, sizeof(s_icon), "%s/letter.png", base);
    snprintf(s_exe, sizeof(s_exe), "%s/ico_pc", base);
    for (int y = 21; y < 235; y++) {
        memset(letter + (y * ICO_ICON_SIZE + 98) * 4, 255, 60 * 4);
    }
    CHECK(rd_write_png_mem(letter, ICO_ICON_SIZE, ICO_ICON_SIZE, ICO_ICON_SIZE * 4, 1, &png, &n));
    f = ico_fopen(s_icon, "wb");
    CHECK(f != NULL && fwrite(png, 1, n, f) == n);
    if (f != NULL) {
        fclose(f);
    }
    free(png);
    (void)ico_desktop_entry_remove(data, old, NULL);
    (void)ico_desktop_entry_remove(data, now, NULL);

    /* elsewhere: the one id, nothing moved */
    CHECK(ico_desktop_host_press() == UI_DESKTOP_DONE);
    ico_desktop_host_metadata("v1");
    CHECK(named(old));
    s_wanted = 1;
    ico_desktop_host_refresh(1);
    ico_desktop_host_close();
    CHECK(there(data, old) && !there(data, now));

    /* ChromeOS, the first run: the old id; the new entry after the capture */
    s_facts.cros = 1;
    ico_desktop_host_metadata("v1");
    CHECK(named(old));
    ico_desktop_host_refresh(1);
    CHECK(there(data, old) && !there(data, now));
    s_wanted = 0;
    ico_desktop_host_refresh(0);
    CHECK(there(data, old) && there(data, now));
    ico_desktop_host_close();
    CHECK(!there(data, old) && there(data, now));

    /* the next run */
    ico_desktop_host_metadata("v1");
    CHECK(named(now));
    ico_desktop_host_refresh(1);
    ico_desktop_host_close();
    CHECK(there(data, now));
    CHECK(ico_desktop_entry_remove(data, now, NULL) == 1);

    /* a first run whose capture never came: at the close */
    s_facts.cros = 0;
    CHECK(ico_desktop_host_press() == UI_DESKTOP_DONE);
    s_facts.cros = 1;
    s_wanted = 1;
    ico_desktop_host_metadata(NULL);
    CHECK(named(old));
    ico_desktop_host_refresh(1);
    CHECK(!there(data, now));
    ico_desktop_host_close();
    CHECK(!there(data, old) && there(data, now));
    CHECK(ico_desktop_entry_remove(data, now, NULL) == 1);

    /* one that cannot make a picture (a filter on): at the start */
    s_facts.cros = 0;
    CHECK(ico_desktop_host_press() == UI_DESKTOP_DONE);
    s_facts.cros = 1;
    s_wanted = ICO_APP_ICON_NOT_PLAIN;
    ico_desktop_host_metadata(NULL);
    ico_desktop_host_refresh(1);
    CHECK(named(old) && there(data, now));
    ico_desktop_host_close();
    CHECK(ico_desktop_entry_remove(data, now, NULL) == 1);

    printf(fails ? "desktop_host_test: %d failures\n" : "desktop_host_test ok\n", fails);
    return fails != 0;
}
