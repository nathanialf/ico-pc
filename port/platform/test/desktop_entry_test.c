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
 * its program path kept (but for a file that is gone), and a second start writes nothing; no entry, an
 * entry somebody changed and a picture of the player's own: nothing written.
 * On ChromeOS the same entry goes on under the present id: written again in
 * the first run, the old one removed when the window is gone or at the next
 * start, the window's id the one whose entry ChromeOS knows; the player's
 * own files stay, and no other desktop sees any of it.  The picture's
 * outline by ChromeOS's circle test: the plate passes, a bare letter not.
 * ChromeOS's picture is the letter in black on a clear background, not round,
 * so that ChromeOS's white circle goes behind it; every other desktop's keeps
 * the bytes it had, and the log names the entry and its picture's crc32.
 * The look that belongs to the present id is held here: a change of it must
 * raise the id.
 * argv[1]: a folder the test may write in.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <unistd.h>

#include <fcntl.h>

#include "miniz.h"

#include "../render/rd_png.h"
#include "../render/texpack.h"
#include "app_icon.h"
#include "desktop_entry.h"
#include "desktop_icon.h"
#include "host_fs.h"

#define ID ICO_DESKTOP_APP_ID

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
    CHECK(ico_desktop_entry_text(got, sizeof(got), ID, exe, 0) == 0);
    if (strcmp(got, want) != 0) {
        printf("FAIL exec for [%s]:\n--- got\n%s--- want\n%s", exe, got, want);
        fails++;
    }
    strcat(want, "Keywords=ICO;\n"); /* with its icon */
    CHECK(ico_desktop_entry_text(got, sizeof(got), ID, exe, 1) == 0 && strcmp(got, want) == 0);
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

/* what the game logs from here on goes to path, until log_end */
static int log_begin(const char *path)
{
    const int was = dup(2), fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0600);

    CHECK(was >= 0 && fd >= 0 && dup2(fd, 2) == 2);
    close(fd);
    return was;
}

/* 1: one line of it holds id, and the crc32 of the PNG after "crc32 " */
static int log_end(int was, const char *path, const char *id, const uint8_t *png, size_t n)
{
    char log[4096], crc[32];
    size_t got = 0;
    int ok = 0;

    dup2(was, 2);
    close(was);
    CHECK(slurp(path, log, sizeof(log) - 1, &got) == 0);
    log[got] = '\0';
    snprintf(crc, sizeof(crc), "crc32 %08x", (unsigned)mz_crc32(MZ_CRC32_INIT, png, n));
    for (char *l = strtok(log, "\n"); l != NULL; l = strtok(NULL, "\n")) {
        ok |= strstr(l, id) != NULL && strstr(l, crc) != NULL;
    }
    ico_remove(path);
    return ok;
}

static int gone(const char *path)
{
    return ico_path_kind(path, NULL, NULL) == -1;
}

#define LOOK(cond)                                                                                 \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printf("FAIL %s:%d: %s: the menu picture's look changed. ChromeOS shows a new look "   \
                   "only under a new id: raise ICO_DESKTOP_CHROMEOS_ID (desktop_icon.h), put the " \
                   "id it replaces first in desktop_icon.c's s_earlier, then set this look\n",     \
                   __FILE__, __LINE__, #cond);                                                     \
            fails++;                                                                               \
        }                                                                                          \
    } while (0)

/* the look that goes with the present id: a cream letter 60 x 214 with a soft
   edge, off the middle and not quite opaque (a captured one is 220, a few of
   its edge's pixels more), comes out black, opaque, whole and centred, everything else clear */
static void look_case(const char *base)
{
    static uint8_t letter[ICO_ICON_SIZE * ICO_ICON_SIZE * 4];
    const int S = ICO_ICON_SIZE;
    char path[1200];
    uint8_t *png = NULL, *black = NULL;
    size_t pngN = 0, blackN = 0;
    IcoDesktopIconRound round = {0};
    TexpackImage img = {0};
    int coloured = 0, wrong = 0;

    LOOK(strcmp(ICO_DESKTOP_CHROMEOS_ID, "com.defnf.icopc.icon2") == 0);
    for (int y = 30; y < 244; y++) {
        for (int x = 60; x < 120; x++) {
            uint8_t *p = letter + (y * S + x) * 4;
            p[0] = 255, p[1] = 247, p[2] = 227, p[3] = x == 60 ? 100 : x == 119 ? 250 : 220;
        }
    }
    snprintf(path, sizeof(path), "%s/look.png", base);
    CHECK(rd_write_png_mem(letter, S, S, S * 4, 1, &png, &pngN));
    put(path, png, pngN);
    CHECK(ico_desktop_icon_png(path, 1, &black, &blackN, &round) == 0);
    CHECK(texpack_load_png(black, blackN, path, &img) == 0 && img.w == S && img.h == S);
    for (int i = 0; img.w == S && i < S * S; i++) {
        const uint8_t *p = img.lv[0].data + (size_t)i * 4;
        const int x = i % S, y = i / S;
        const int in = x >= 98 && x < 158 && y >= 21 && y < 235;

        coloured += (p[0] | p[1] | p[2]) != 0;
        wrong += p[3] != (!in ? 0 : x == 98 ? 116 : 255);
    }
    LOOK(coloured == 0); /* no light pixel, no dark circle's brown */
    LOOK(wrong == 0);    /* nor its shape */
    /* ChromeOS draws its white circle behind what is not round */
    LOOK(!round.round && round.off > 0.02);
    texpack_free_image(&img);
    free(png);
    free(black);
    ico_remove(path);
}

/* the program an entry starts after the change of id and after a refresh:
   (was, there: an old path that is there or not; now) */
static void program_cases(const char *base, const char *data, const char *icon,
                          const uint8_t *plated, size_t platedN)
{
    static const struct {
        const char *was, *now;
        int there, carried, refreshed; /* 1: the running program */
    } k[] = {
        {"v1/ico_pc", "v2/ico_pc", 1, 1, 0},     /* an older version's folder */
        {"v1/ico_pc", "v2/ico_pc", 0, 1, 1},     /* the same, deleted */
        {"v1/play $%.sh", "v2/ico_pc", 1, 0, 0}, /* the player's script */
        {"v1/play $%.sh", "v2/ico_pc", 0, 1, 0}, /* which is gone */
        {"v1/ICO-v0.12.8-x86_64.AppImage", "v2/ICO-v0.12.9-x86_64.AppImage", 1, 1, 0},
        {"v1/ICO-v0.12.8-x86_64.AppImage", "v2/ICO-v0.12.9-x86_64.AppImage", 0, 1, 1},
        {"v1/ico_pc", "v2/gone", 0, 0, 0}, /* the running one not there */
    };

    char was[1200], now[1200], p[1200], e[1200], want[4096];

    snprintf(p, sizeof(p), "%s/v1", base);
    ico_mkdir(p);
    snprintf(p, sizeof(p), "%s/v2", base);
    ico_mkdir(p);
    for (size_t i = 0; i < sizeof(k) / sizeof(k[0]); i++) {
        for (int carry = 0; carry < 2; carry++) {
            const char *id = carry ? ICO_DESKTOP_CHROMEOS_ID : ID;
            const int over = carry ? k[i].carried : k[i].refreshed;

            printf("program case %d, %s\n", (int)i, carry ? "new id" : "same id");
            snprintf(was, sizeof(was), "%s/%s", base, k[i].was);
            snprintf(now, sizeof(now), "%s/%s", base, k[i].now);
            if (k[i].there) {
                put(was, "x", 1);
            }
            if (strstr(now, "gone") == NULL) {
                put(now, "x", 1);
            }
            /* the entry an earlier press wrote, its picture up to date */
            CHECK(ico_desktop_entry_text(want, sizeof(want), ID, was, 1) == 0);
            snprintf(e, sizeof(e), "%s/applications/" ID ".desktop", data);
            put(e, want, strlen(want));
            snprintf(e, sizeof(e), "%s/icons/hicolor/256x256/apps/" ID ".png", data);
            put(e, plated, platedN);
            CHECK(ico_desktop_icon_refresh(data, carry, now, icon, 0) == (carry || over));
            CHECK(ico_desktop_entry_text(want, sizeof(want), id, over ? now : was, 1) == 0);
            snprintf(e, sizeof(e), "%s/applications/%s.desktop", data, id);
            CHECK(same_file(e, want, strlen(want)));
            CHECK(ico_desktop_icon_refresh(data, carry, now, icon, 0) == 0);
            CHECK(ico_desktop_icon_close(data, carry) == carry);
            CHECK(ico_desktop_entry_remove(data, id, NULL) == 1);
            ico_remove(was);
            ico_remove(now);
        }
    }
    CHECK(!ico_desktop_entry_same_program("/a/Other-1.AppImage", "/a/ICO-1.AppImage"));
    CHECK(!ico_desktop_entry_same_program("/a/ico_pc2", "/a/ico_pc"));
}

/* Exec lines the game would not have written are the player's: every byte of
   the entry stays, the running program is there and the line's is not; on
   ChromeOS the line goes on under the new id as it is */
static void own_exec_cases(const char *base, const char *data, const char *icon, const uint8_t *raw,
                           size_t rawN, const uint8_t *plated, size_t platedN)
{
    static const char *const line[] = {
        "\"/usr/bin/no-such-wrapper\" \"/no/such/ico_pc\"", /* the last name is the game's */
        "\"/no/such/ico_pc\" \"--fast\"",
        "\"/no/such/ico_pc\" --fast %U",
        "env A=1 \"/no/such/ico_pc\"",
        "/no/such/ico_pc",
        "\"ico_pc\"",
        "\"/no/such`x`/ico_pc\"",
        "\"/no/such/$HOME/ico_pc\"",
        "\"/no/such/%f/ico_pc\"",
    };
    char now[1200], e1[1200], p1[1200], e2[1200], old[1024], want[1024];
    static const char text[] = "[Desktop Entry]\nType=Application\nName=ICO\nExec=%s\nIcon=%s\n"
                               "Categories=Game;\nTerminal=false\nStartupWMClass=%s\n%s";

    snprintf(now, sizeof(now), "%s/ico_pc", base);
    put(now, "x", 1);
    snprintf(e1, sizeof(e1), "%s/applications/" ID ".desktop", data);
    snprintf(p1, sizeof(p1), "%s/icons/hicolor/256x256/apps/" ID ".png", data);
    snprintf(e2, sizeof(e2), "%s/applications/" ICO_DESKTOP_CHROMEOS_ID ".desktop", data);
    for (size_t i = 0; i < sizeof(line) / sizeof(line[0]); i++) {
        printf("own Exec line: %s\n", line[i]);
        snprintf(old, sizeof(old), text, line[i], ID, ID, i % 2 ? "Keywords=ICO;\n" : "");
        snprintf(want, sizeof(want), text, line[i], ICO_DESKTOP_CHROMEOS_ID,
                 ICO_DESKTOP_CHROMEOS_ID, "Keywords=ICO;\n");
        put(e1, old, strlen(old));
        put(p1, i == 0 ? raw : plated, i == 0 ? rawN : platedN);
        /* the game's own picture beside it is still brought up to date */
        CHECK(ico_desktop_icon_refresh(data, 0, now, icon, 0) == (i == 0));
        CHECK(same_file(e1, old, strlen(old)) && same_file(p1, plated, platedN));
        CHECK(ico_desktop_entry_remove(data, ID, NULL) == 0);
        CHECK(ico_desktop_icon_refresh(data, 1, now, icon, 0) == 1);
        CHECK(same_file(e2, want, strlen(want)) && same_file(e1, old, strlen(old)));
        if (i == 0) { /* the new one with another line: the old one is not lost */
            snprintf(want, sizeof(want), text, "x", ICO_DESKTOP_CHROMEOS_ID,
                     ICO_DESKTOP_CHROMEOS_ID, "");
            put(e2, want, strlen(want));
            CHECK(ico_desktop_icon_close(data, 1) == 0 && same_file(e1, old, strlen(old)));
            ico_remove(e1);
        } else {
            CHECK(ico_desktop_icon_close(data, 1) == 1 && ico_path_kind(e1, NULL, NULL) == -1);
            CHECK(ico_desktop_icon_refresh(data, 1, now, icon, 0) == 0);
            CHECK(same_file(e2, want, strlen(want)));
        }
        ico_remove(e2);
    }
    ico_remove(now);
    ico_remove(p1);
    snprintf(p1, sizeof(p1), "%s/icons/hicolor/256x256/apps/" ICO_DESKTOP_CHROMEOS_ID ".png", data);
    ico_remove(p1);
}

/* the same over ChromeOS's rule (it keeps the first picture it read for an
   id): the entry of an earlier version goes on under the present id */
static void chromeos_cases(const char *data, const char *icon, const uint8_t *raw, size_t rawN,
                           const uint8_t *plated, size_t platedN, const uint8_t *black,
                           size_t blackN)
{
    static const char kw[] = "Keywords=ICO;\n";
    static const char theirs[] = "\x89PNG\r\n\x1a\nthe player's own picture";
    char old[600], want[700], e1[1200], p1[1200], e2[1200], p2[1200], log[1200];
    int was;

    snprintf(e1, sizeof(e1), "%s/applications/com.defnf.icopc.desktop", data);
    snprintf(p1, sizeof(p1), "%s/icons/hicolor/256x256/apps/com.defnf.icopc.png", data);
    snprintf(e2, sizeof(e2), "%s/applications/com.defnf.icopc.icon2.desktop", data);
    snprintf(p2, sizeof(p2), "%s/icons/hicolor/256x256/apps/com.defnf.icopc.icon2.png", data);
    snprintf(log, sizeof(log), "%s/log.txt", data);
    ico_remove(e2);
    ico_remove(p2);
    /* what v0.12.8 left: a program path with every quoted sign */
    snprintf(old, sizeof(old),
             "[Desktop Entry]\nType=Application\nName=ICO\nExec=\"/g/a b\\\\$%%%%\"\n"
             "Icon=com.defnf.icopc\nCategories=Game;\nTerminal=false\n"
             "StartupWMClass=com.defnf.icopc\n%s",
             kw);
    snprintf(want, sizeof(want),
             "[Desktop Entry]\nType=Application\nName=ICO\nExec=\"/g/a b\\\\$%%%%\"\n"
             "Icon=com.defnf.icopc.icon2\nCategories=Game;\nTerminal=false\n"
             "StartupWMClass=com.defnf.icopc.icon2\n%s",
             kw);

    /* no entry: nothing written; the window already has the present id */
    CHECK(strcmp(ico_desktop_icon_id(data, 1), "com.defnf.icopc.icon2") == 0);
    CHECK(ico_desktop_icon_refresh(data, 1, "", icon, 0) == 0 && gone(e1) && gone(e2) && gone(p2));

    /* the first run: the window keeps the id ChromeOS knows, the entry is
       there twice until the window is gone, then once */
    put(e1, old, strlen(old));
    put(p1, plated, platedN);
    CHECK(strcmp(ico_desktop_icon_id(data, 1), ID) == 0);
    /* the letter is about to be made again: not yet */
    CHECK(ico_desktop_icon_refresh(data, 1, "", icon, 1) == ICO_DESKTOP_WAITS && gone(e2));
    CHECK(gone(p2));
    was = log_begin(log);
    CHECK(ico_desktop_icon_refresh(data, 1, "", icon, 0) == 1);
    CHECK(log_end(was, log, ICO_DESKTOP_CHROMEOS_ID, black, blackN));
    CHECK(same_file(e2, want, strlen(want)) && same_file(p2, black, blackN));
    CHECK(same_file(e1, old, strlen(old)) && same_file(p1, plated, platedN));
    CHECK(ico_desktop_icon_refresh(data, 1, "", icon, 0) == 0); /* after a capture */
    CHECK(ico_desktop_icon_close(data, 1) == 1);
    CHECK(gone(e1) && gone(p1) && same_file(e2, want, strlen(want)));
    CHECK(ico_desktop_icon_close(data, 1) == 0);

    /* the next run: the present id, nothing written; another letter stays
       under it */
    CHECK(strcmp(ico_desktop_icon_id(data, 1), "com.defnf.icopc.icon2") == 0);
    CHECK(ico_desktop_icon_refresh(data, 1, "", icon, 0) == 0);
    put(p2, raw, rawN);
    CHECK(ico_desktop_icon_refresh(data, 1, "", icon, 0) == 1);
    CHECK(same_file(p2, black, blackN) && same_file(e2, want, strlen(want)) && gone(e1));

    /* a first run that was killed: the next start ends it */
    put(e1, old, strlen(old));
    CHECK(strcmp(ico_desktop_icon_id(data, 1), "com.defnf.icopc.icon2") == 0);
    CHECK(gone(e1) && same_file(e2, want, strlen(want)));

    /* another copy's window is still under the old id (its lock on the
       file): a second start and close leave the entry, the next takes it */
    put(e1, old, strlen(old));
    {
        const int fd = open(e1, O_RDONLY);
        CHECK(fd >= 0 && flock(fd, LOCK_SH | LOCK_NB) == 0);
        CHECK(strcmp(ico_desktop_icon_id(data, 1), "com.defnf.icopc.icon2") == 0);
        CHECK(ico_desktop_icon_close(data, 1) == 0 && !gone(e1));
        close(fd);
    }
    CHECK(ico_desktop_icon_close(data, 1) == 1 && gone(e1));

    /* and this run's own window under the old id holds that lock itself */
    ico_remove(e2);
    put(e1, old, strlen(old));
    CHECK(strcmp(ico_desktop_icon_id(data, 1), ID) == 0);
    {
        const int fd = open(e1, O_RDONLY);
        CHECK(fd >= 0 && flock(fd, LOCK_EX | LOCK_NB) != 0);
        (void)ico_desktop_icon_close(data, 1);
        CHECK(flock(fd, LOCK_EX | LOCK_NB) == 0);
        close(fd);
    }

    /* the player's changes: an entry of theirs under the old id is neither
       carried nor removed, nor one with their picture */
    ico_remove(e2);
    ico_remove(p2);
    snprintf(want, sizeof(want), "%sComment=mine\n", old);
    put(e1, want, strlen(want));
    CHECK(strcmp(ico_desktop_icon_id(data, 1), ID) == 0);
    CHECK(ico_desktop_icon_refresh(data, 1, "", icon, 0) == 0 && gone(e2) && gone(p2));
    CHECK(ico_desktop_icon_close(data, 1) == 0 && same_file(e1, want, strlen(want)));
    put(e1, old, strlen(old));
    put(p1, theirs, sizeof(theirs));
    CHECK(ico_desktop_icon_refresh(data, 1, "", icon, 0) == 0 && gone(e2) && gone(p2));

    /* a press in the first run: the present id at once, the old one (its
       picture the game's) at the close; the player's picture keeps it */
    was = log_begin(log);
    CHECK(ico_desktop_icon_press(data, 1, "/games/ico_pc", icon) == 0);
    CHECK(log_end(was, log, " as " ICO_DESKTOP_CHROMEOS_ID " ", black, blackN));
    CHECK(same_file(p2, black, blackN) && !gone(e2) && !gone(e1));
    CHECK(ico_desktop_icon_close(data, 1) == 0 && !gone(e1));
    CHECK(same_file(p1, theirs, sizeof(theirs)));
    put(p1, raw, rawN);
    CHECK(ico_desktop_icon_close(data, 1) == 1 && gone(e1) && gone(p1) && !gone(e2));
    ico_remove(e2);
    ico_remove(p2);

    /* every other Linux desktop: the one id, whatever is pressed or closed */
    put(e1, old, strlen(old));
    put(p1, plated, platedN);
    CHECK(strcmp(ico_desktop_icon_id(data, 0), ID) == 0);
    CHECK(ico_desktop_icon_refresh(data, 0, "", icon, 0) == 0);
    CHECK(ico_desktop_icon_press(data, 0, "/games/ico_pc", icon) == 0);
    CHECK(ico_desktop_icon_close(data, 0) == 0 && !gone(e1) && !gone(p1) && gone(e2) && gone(p2));
    ico_remove(e1);
    ico_remove(p1);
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
    uint8_t *raw = NULL, *plated = NULL, *black = NULL, corner[4];
    size_t rawN = 0, platedN = 0, blackN = 0;
    IcoDesktopIconRound round = {0};

    for (int y = 21; y < 235; y++) {
        for (int x = 98; x < 158; x++) {
            memset(letter + (y * ICO_ICON_SIZE + x) * 4, 255, 4);
        }
    }
    snprintf(icon, sizeof(icon), "%s/ico-pc.png", base);
    CHECK(
        rd_write_png_mem(letter, ICO_ICON_SIZE, ICO_ICON_SIZE, ICO_ICON_SIZE * 4, 1, &raw, &rawN));
    put(icon, raw, rawN);
    CHECK(ico_desktop_icon_png(icon, 1, &black, &blackN, NULL) == 0);
    CHECK(ico_desktop_icon_png(icon, 0, &plated, &platedN, &round) == 0);
    if (raw == NULL || plated == NULL || black == NULL) {
        return;
    }
    CHECK(ico_app_icon_png_flat(plated, platedN, corner) == 0 && corner[3] == 0);
    /* round by ChromeOS's test: the plate (232 of 256 wide); not the bare
       letter, nor a full square */
    CHECK(round.round && round.width > 0.90 && round.width < 0.917 && round.off < 0.001);
    ico_desktop_icon_round(letter, ICO_ICON_SIZE, &round);
    CHECK(!round.round && round.off > 0.02);
    look_case(base);
    /* every other desktop's picture: the bytes v0.12.8 wrote */
    CHECK(mz_crc32(MZ_CRC32_INIT, plated, platedN) == 0x8ad085bbu);
    CHECK(blackN != platedN || memcmp(black, plated, blackN) != 0);
    memset(letter, 255, sizeof(letter));
    ico_desktop_icon_round(letter, ICO_ICON_SIZE, &round);
    CHECK(!round.round && round.width > 1.2);
    memset(letter, 0, sizeof(letter));
    ico_desktop_icon_round(letter, ICO_ICON_SIZE, &round);
    CHECK(!round.round);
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
    CHECK(ico_desktop_icon_refresh(data, 0, "", icon, 0) == 0);
    CHECK(ico_path_kind(data, NULL, NULL) == -1);

    /* the entry and the bare letter of an earlier version */
    CHECK(ico_desktop_entry_install(data, ID, "/games/my dir/ico_pc", raw, rawN) == 0);
    put(entry, old, sizeof(old) - 1);
    CHECK(ico_desktop_icon_refresh(data, 0, "", icon, 0) == 1);
    snprintf(now, sizeof(now), "%sKeywords=ICO;\n", old);
    CHECK(same_file(pic, plated, platedN));
    CHECK(same_file(entry, now, strlen(now)));
    CHECK(ico_desktop_icon_refresh(data, 0, "", icon, 0) == 0); /* the next start */

    /* an entry written before the game had made its icon */
    put(entry, old, sizeof(old) - 1);
    ico_remove(pic);
    CHECK(ico_desktop_icon_refresh(data, 0, "", icon, 0) == 1);
    CHECK(same_file(pic, plated, platedN) && same_file(entry, now, strlen(now)));

    /* the player's own picture: it and the entry stay */
    put(entry, old, sizeof(old) - 1);
    put(pic, theirs, sizeof(theirs));
    CHECK(ico_desktop_icon_refresh(data, 0, "", icon, 0) == 0);
    CHECK(same_file(pic, theirs, sizeof(theirs)) && same_file(entry, old, sizeof(old) - 1));

    /* entries that are not the game's own words: another name, a line more */
    put(pic, raw, rawN);
    snprintf(now, sizeof(now), "%sComment=mine\n", old);
    put(entry, now, strlen(now));
    CHECK(ico_desktop_icon_refresh(data, 0, "", icon, 0) == 0);
    CHECK(same_file(entry, now, strlen(now)) && same_file(pic, raw, rawN));
    snprintf(now, sizeof(now), "%s", old);
    memcpy(strstr(now, "ICO"), "Ico", 3);
    put(entry, now, strlen(now));
    CHECK(ico_desktop_icon_refresh(data, 0, "", icon, 0) == 0);
    CHECK(same_file(entry, now, strlen(now)) && same_file(pic, raw, rawN));

    /* the entry removed, its icon left: nothing comes back */
    ico_remove(entry);
    CHECK(ico_desktop_icon_refresh(data, 0, "", icon, 0) == 0);
    CHECK(ico_path_kind(entry, NULL, NULL) == -1 && same_file(pic, raw, rawN));
    ico_remove(pic);
    chromeos_cases(data, icon, raw, rawN, plated, platedN, black, blackN);
    program_cases(base, data, icon, plated, platedN);
    own_exec_cases(base, data, icon, raw, rawN, plated, platedN);
    free(raw);
    free(plated);
    free(black);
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
    CHECK(ico_desktop_entry_text(got, sizeof(got), ID, "", 0) == -1 && got[0] == '\0');
    CHECK(ico_desktop_entry_text(got, sizeof(got), ID, NULL, 0) == -1);
    CHECK(ico_desktop_entry_text(got, sizeof(got), ID, "/a\nExec=/bin/sh", 0) == -1 &&
          got[0] == '\0');
    CHECK(ico_desktop_entry_text(got, sizeof(got), ID, "/a\rb", 0) == -1);
    CHECK(ico_desktop_entry_text(got, 20, ID, "/games/ico_pc", 0) == -1 && got[0] == '\0');
    CHECK(ico_desktop_entry_text(got, 0, ID, "/games/ico_pc", 0) == -1);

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

        CHECK(ico_desktop_entry_install(data, ID, "/games/my dir/ico_pc", pngB, sizeof(png)) == 0);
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
        CHECK(ico_desktop_entry_install(data, ID, "/other/ico_pc", pngB, sizeof(png)) == 0);
        CHECK(slurp(entry, got, sizeof(got) - 1, &n) == 0);
        got[n] = '\0';
        CHECK(strstr(got, "Exec=\"/other/ico_pc\"\n") != NULL && strstr(got, "my dir") == NULL);

        /* no picture named: the entry alone */
        ico_remove(pic);
        CHECK(ico_desktop_entry_install(data, ID, "/third/ico_pc", NULL, 0) == 0);
        CHECK(ico_path_kind(pic, NULL, NULL) == -1);
        CHECK(slurp(entry, got, sizeof(got) - 1, &n) == 0);
        got[n] = '\0';
        CHECK(strstr(got, "Exec=\"/third/ico_pc\"\n") != NULL);

        /* refusals */
        CHECK(ico_desktop_entry_install(NULL, ID, "/x", pngB, sizeof(png)) == -1);
        CHECK(ico_desktop_entry_install("", ID, "/x", pngB, sizeof(png)) == -1);
        CHECK(ico_desktop_entry_install(data, ID, "", pngB, sizeof(png)) == -1);

        ico_remove(entry);
        ico_remove(pic);
    }
    refresh_cases(base);

    printf(fails ? "desktop_entry_test: %d failures\n" : "desktop_entry_test ok\n", fails);
    return fails != 0;
}
