/*
 * port/platform/test/desktop_entry_test.c
 *
 * The applications-menu entry (desktop_entry.c): the exact file text, the
 * Exec quoting for a path with a space, '$', '"', '\', '`' and '%', the
 * refusals (empty, a newline in the path, too small a buffer), the data
 * folder rule (XDG_DATA_HOME absolute, else HOME/.local/share), and an
 * install over a fake data folder: both files in place under the app id's
 * name, the PNG byte for byte, no .tmp left, a second install replacing the
 * first.  Then the start's refresh (desktop_icon.c) over the same folder: an
 * entry an earlier version wrote gets the plated icon and the keywords line,
 * its program path kept, and a second start writes nothing; no entry, an
 * entry somebody changed and a picture of the player's own: nothing written.
 * argv[1]: a folder the test may write in.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../render/rd_png.h"
#include "app_icon.h"
#include "desktop_entry.h"
#include "desktop_icon.h"
#include "host_fs.h"

static int fails;

#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                 \
            fails++;                                                                               \
        }                                                                                          \
    } while (0)

/* the entry for exe equals the text with the given Exec line */
static void exec_case(const char *exe, const char *execLine)
{
    char got[1024], want[1024];

    snprintf(want, sizeof(want),
             "[Desktop Entry]\nType=Application\nName=ICO\n%s\nIcon=com.defnf.icopc\n"
             "Categories=Game;\nTerminal=false\nStartupWMClass=com.defnf.icopc\n",
             execLine);
    CHECK(ico_desktop_entry_text(got, sizeof(got), exe, 0) == 0);
    if (strcmp(got, want) != 0) {
        printf("FAIL exec for [%s]:\n--- got\n%s--- want\n%s", exe, got, want);
        fails++;
    }
    strcat(want, "Keywords=ICO;\n"); /* with its icon */
    CHECK(ico_desktop_entry_text(got, sizeof(got), exe, 1) == 0 && strcmp(got, want) == 0);
}

static int slurp(const char *path, char *buf, size_t cap, size_t *n)
{
    FILE *f = ico_fopen(path, "rb");

    if (f == NULL) {
        return -1;
    }
    *n = fread(buf, 1, cap, f);
    fclose(f);
    return 0;
}

static void put(const char *path, const void *data, size_t n)
{
    FILE *f = ico_fopen(path, "wb");

    CHECK(f != NULL && fwrite(data, 1, n, f) == n);
    if (f != NULL) {
        fclose(f);
    }
}

static int same_file(const char *path, const void *data, size_t n)
{
    static char buf[400000];
    size_t got = 0;

    return slurp(path, buf, sizeof(buf), &got) == 0 && got == n && memcmp(buf, data, n) == 0;
}

/* the start's refresh, over base (made, empty) */
static void refresh_cases(const char *base)
{
    /* what v0.11.0 to v0.12.7 wrote */
    static const char old[] = "[Desktop Entry]\nType=Application\nName=ICO\n"
                              "Exec=\"/games/my dir/ico_pc\"\nIcon=com.defnf.icopc\n"
                              "Categories=Game;\nTerminal=false\nStartupWMClass=com.defnf.icopc\n";
    static const char theirs[] = "\x89PNG\r\n\x1a\nthe player's own picture";
    static uint8_t letter[ICO_ICON_SIZE * ICO_ICON_SIZE * 4];
    char data[1100], entry[1200], pic[1200], icon[1200], now[600], d[1200];
    uint8_t *raw = NULL, *plated = NULL, corner[4];
    size_t rawN = 0, platedN = 0;

    for (int y = 21; y < 235; y++) {
        for (int x = 98; x < 158; x++) {
            memset(letter + (y * ICO_ICON_SIZE + x) * 4, 255, 4);
        }
    }
    snprintf(icon, sizeof(icon), "%s/ico-pc.png", base);
    CHECK(
        rd_write_png_mem(letter, ICO_ICON_SIZE, ICO_ICON_SIZE, ICO_ICON_SIZE * 4, 1, &raw, &rawN));
    put(icon, raw, rawN);
    CHECK(ico_desktop_icon_png(icon, &plated, &platedN) == 0);
    if (raw == NULL || plated == NULL) {
        return;
    }
    CHECK(ico_app_icon_png_flat(plated, platedN, corner) == 0 && corner[3] == 0);
    CHECK(platedN != rawN || memcmp(plated, raw, rawN) != 0);

    snprintf(data, sizeof(data), "%s/refresh", base);
    snprintf(entry, sizeof(entry), "%s/applications/com.defnf.icopc.desktop", data);
    snprintf(pic, sizeof(pic), "%s/icons/hicolor/256x256/apps/com.defnf.icopc.png", data);
    ico_remove(entry);
    ico_remove(pic);
    snprintf(d, sizeof(d), "%s/icons/hicolor/256x256/apps", data);
    ico_rmdir(d);
    snprintf(d, sizeof(d), "%s/icons/hicolor/256x256", data);
    ico_rmdir(d);
    snprintf(d, sizeof(d), "%s/icons/hicolor", data);
    ico_rmdir(d);
    snprintf(d, sizeof(d), "%s/icons", data);
    ico_rmdir(d);
    snprintf(d, sizeof(d), "%s/applications", data);
    ico_rmdir(d);
    ico_rmdir(data);

    /* the row never pressed: not even a folder */
    CHECK(ico_desktop_icon_refresh(data, icon) == 0);
    CHECK(ico_path_kind(data, NULL, NULL) == -1);

    /* the entry and the bare letter of an earlier version */
    CHECK(ico_desktop_entry_install(data, "/games/my dir/ico_pc", raw, rawN) == 0);
    put(entry, old, sizeof(old) - 1);
    CHECK(ico_desktop_icon_refresh(data, icon) == 1);
    snprintf(now, sizeof(now), "%sKeywords=ICO;\n", old);
    CHECK(same_file(pic, plated, platedN));
    CHECK(same_file(entry, now, strlen(now)));
    CHECK(ico_desktop_icon_refresh(data, icon) == 0); /* the next start */

    /* an entry written before the game had made its icon */
    put(entry, old, sizeof(old) - 1);
    ico_remove(pic);
    CHECK(ico_desktop_icon_refresh(data, icon) == 1);
    CHECK(same_file(pic, plated, platedN) && same_file(entry, now, strlen(now)));

    /* the player's own picture: it and the entry stay */
    put(entry, old, sizeof(old) - 1);
    put(pic, theirs, sizeof(theirs));
    CHECK(ico_desktop_icon_refresh(data, icon) == 0);
    CHECK(same_file(pic, theirs, sizeof(theirs)) && same_file(entry, old, sizeof(old) - 1));

    /* entries that are not the game's own words: another name, a line more */
    put(pic, raw, rawN);
    snprintf(now, sizeof(now), "%sComment=mine\n", old);
    put(entry, now, strlen(now));
    CHECK(ico_desktop_icon_refresh(data, icon) == 0);
    CHECK(same_file(entry, now, strlen(now)) && same_file(pic, raw, rawN));
    snprintf(now, sizeof(now), "%s", old);
    memcpy(strstr(now, "ICO"), "Ico", 3);
    put(entry, now, strlen(now));
    CHECK(ico_desktop_icon_refresh(data, icon) == 0);
    CHECK(same_file(entry, now, strlen(now)) && same_file(pic, raw, rawN));

    /* the entry removed, its icon left: nothing comes back */
    ico_remove(entry);
    CHECK(ico_desktop_icon_refresh(data, icon) == 0);
    CHECK(ico_path_kind(entry, NULL, NULL) == -1 && same_file(pic, raw, rawN));
    ico_remove(pic);
    free(raw);
    free(plated);
}

int main(int argc, char **argv)
{
    char base[1024], p[2400], got[2048];
    const char png[] = "\x89PNG\r\n\x1a\n-not really a picture-\0\xff";
    const unsigned char *pngB = (const unsigned char *)png;
    size_t n;

    if (argc < 2) {
        printf("usage: desktop_entry_test <scratch folder>\n");
        return 2;
    }

    exec_case("/games/ico_pc", "Exec=\"/games/ico_pc\"");
    exec_case("/games/my dir/ico_pc", "Exec=\"/games/my dir/ico_pc\"");
    /* the Exec quoting's backslash, then every backslash doubled by the
       string value's escaping (the specification unescapes the string
       first): a dollar, a double quote and a backtick take two
       backslashes, a literal backslash is four */
    exec_case("/g/a$b", "Exec=\"/g/a\\\\$b\"");
    exec_case("/g/a\"b", "Exec=\"/g/a\\\\\"b\"");
    exec_case("/g/a\\b", "Exec=\"/g/a\\\\\\\\b\"");
    exec_case("/g/a`b", "Exec=\"/g/a\\\\`b\"");
    exec_case("/g/100%/x", "Exec=\"/g/100%%/x\"");
    exec_case("/g/$\"\\%", "Exec=\"/g/\\\\$\\\\\"\\\\\\\\%%\"");
    exec_case("C:\\\\x", "Exec=\"C:\\\\\\\\\\\\\\\\x\""); /* two literal backslashes: eight */

    /* refusals: empty, NULL, a line break, no room (out left empty) */
    strcpy(got, "x");
    CHECK(ico_desktop_entry_text(got, sizeof(got), "", 0) == -1 && got[0] == '\0');
    CHECK(ico_desktop_entry_text(got, sizeof(got), NULL, 0) == -1);
    CHECK(ico_desktop_entry_text(got, sizeof(got), "/a\nExec=/bin/sh", 0) == -1 && got[0] == '\0');
    CHECK(ico_desktop_entry_text(got, sizeof(got), "/a\rb", 0) == -1);
    CHECK(ico_desktop_entry_text(got, 20, "/games/ico_pc", 0) == -1 && got[0] == '\0');
    CHECK(ico_desktop_entry_text(got, 0, "/games/ico_pc", 0) == -1);

    /* the data folder rule */
    CHECK(setenv("XDG_DATA_HOME", "/xdg/data", 1) == 0 && setenv("HOME", "/home/p", 1) == 0);
    CHECK(ico_desktop_entry_data_home(got, sizeof(got)) == 0 && strcmp(got, "/xdg/data") == 0);
    CHECK(setenv("XDG_DATA_HOME", "relative/path", 1) == 0);
    CHECK(ico_desktop_entry_data_home(got, sizeof(got)) == 0 &&
          strcmp(got, "/home/p/.local/share") == 0);
    CHECK(unsetenv("XDG_DATA_HOME") == 0);
    CHECK(ico_desktop_entry_data_home(got, sizeof(got)) == 0 &&
          strcmp(got, "/home/p/.local/share") == 0);
    CHECK(ico_desktop_entry_data_home(got, 8) == -1 && got[0] == '\0');
    CHECK(unsetenv("HOME") == 0);
    CHECK(ico_desktop_entry_data_home(got, sizeof(got)) == -1 && got[0] == '\0');

    /* an install over a fake data folder */
    snprintf(base, sizeof(base), "%s/desktop_entry_scratch", argv[1]);
    ico_mkdir(argv[1]);
    ico_mkdir(base);

    {
        char data[1100], entry[1200], pic[1200];

        snprintf(data, sizeof(data), "%s/share", base);
        snprintf(entry, sizeof(entry), "%s/applications/com.defnf.icopc.desktop", data);
        snprintf(pic, sizeof(pic), "%s/icons/hicolor/256x256/apps/com.defnf.icopc.png", data);

        CHECK(ico_desktop_entry_install(data, "/games/my dir/ico_pc", pngB, sizeof(png)) == 0);
        CHECK(slurp(entry, got, sizeof(got) - 1, &n) == 0);
        got[n] = '\0';
        CHECK(strstr(got, "Exec=\"/games/my dir/ico_pc\"\n") != NULL);
        CHECK(strncmp(got, "[Desktop Entry]\nType=Application\nName=ICO\n", 41) == 0);
        CHECK(slurp(pic, got, sizeof(got), &n) == 0 && n == sizeof(png) &&
              memcmp(got, png, n) == 0);
        snprintf(p, sizeof(p), "%s.tmp", entry);
        CHECK(ico_path_kind(p, NULL, NULL) == -1);
        snprintf(p, sizeof(p), "%s.tmp", pic);
        CHECK(ico_path_kind(p, NULL, NULL) == -1);

        /* a second install replaces the first */
        CHECK(ico_desktop_entry_install(data, "/other/ico_pc", pngB, sizeof(png)) == 0);
        CHECK(slurp(entry, got, sizeof(got) - 1, &n) == 0);
        got[n] = '\0';
        CHECK(strstr(got, "Exec=\"/other/ico_pc\"\n") != NULL && strstr(got, "my dir") == NULL);

        /* no picture named: the entry alone */
        ico_remove(pic);
        CHECK(ico_desktop_entry_install(data, "/third/ico_pc", NULL, 0) == 0);
        CHECK(ico_path_kind(pic, NULL, NULL) == -1);
        CHECK(slurp(entry, got, sizeof(got) - 1, &n) == 0);
        got[n] = '\0';
        CHECK(strstr(got, "Exec=\"/third/ico_pc\"\n") != NULL);

        /* refusals */
        CHECK(ico_desktop_entry_install(NULL, "/x", pngB, sizeof(png)) == -1);
        CHECK(ico_desktop_entry_install("", "/x", pngB, sizeof(png)) == -1);
        CHECK(ico_desktop_entry_install(data, "", pngB, sizeof(png)) == -1);

        ico_remove(entry);
        ico_remove(pic);
    }
    refresh_cases(base);

    printf(fails ? "desktop_entry_test: %d failures\n" : "desktop_entry_test ok\n", fails);
    return fails != 0;
}
