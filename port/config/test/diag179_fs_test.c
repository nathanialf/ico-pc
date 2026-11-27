/*
 * port/config/test/diag179_fs_test.c
 *
 * Issue 179's test build never writes the player's files (host_fs.h
 * ico_fs_diag179_root, config.c, host_config.c ico_host_logs_dir), each
 * source compiled here with ICO_DIAG179=1 (the program's own objects are the
 * release's in every other build).  A planted run in a made-up per-user
 * folder: a settings file, an attempt's mark and the game's own log in
 * logs/, a memory card file; the build's progress file written under
 * logs/diag179 as the run writes it; then every way a write could reach the
 * player's files tried (the settings saved, the first run's file, a write,
 * a move over, a remove, a folder, an escape by "..").  Each is refused and
 * every planted file comes back byte for byte; the build's own folder takes
 * its writes, moves and removes.
 */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "config.h"
#include "diag179_plan.h"
#include "host_config.h"
#include "host_fs.h"

static int fails;

#define CHECK(cond, ...)                                                                           \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                            \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
            fails++;                                                                               \
        }                                                                                          \
    } while (0)

static void put(const char *path, const char *text)
{
    FILE *f = fopen(path, "wb"); /* the planting itself: before the root is set */
    if (f) {
        fputs(text, f);
        fclose(f);
    }
}

static int same(const char *path, const char *text)
{
    char buf[256];
    FILE *f = fopen(path, "rb");
    if (!f) {
        return 0;
    }
    const size_t n = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    buf[n] = '\0';
    return strcmp(buf, text) == 0;
}

int main(int argc, char **argv)
{
    char base[512], pref[512], logs[1024], diag[1024], cfg[1024], mark[1024], log[1024], card[1024],
        cardDir[1024], prog[1024], tmp[1024], esc[1024], made[1024];
    const char *root = argc > 1 ? argv[1] : ".";
    snprintf(base, sizeof(base), "%.400s/diag179_fs_XXXXXX", root);
    if (mkdtemp(base) == NULL) {
        printf("diag179_fs: no folder under %s\n", root);
        return 1;
    }
    snprintf(pref, sizeof(pref), "%.480s", base);
    snprintf(logs, sizeof(logs), "%.480s/logs", pref);
    snprintf(diag, sizeof(diag), "%.480s/logs/diag179", pref);
    snprintf(cfg, sizeof(cfg), "%.480s/config.toml", pref);
    snprintf(mark, sizeof(mark), "%.480s/vu-zero-mark.txt", logs);
    snprintf(log, sizeof(log), "%.480s/ico-pc.log", logs);
    snprintf(cardDir, sizeof(cardDir), "%.480s/memcard", pref);
    snprintf(card, sizeof(card), "%.480s/slot0.bin", cardDir);
    snprintf(prog, sizeof(prog), "%.480s/progress.txt", diag);
    snprintf(tmp, sizeof(tmp), "%.480s/progress.tmp", diag);
    snprintf(esc, sizeof(esc), "%.480s/../config.toml", diag);
    snprintf(made, sizeof(made), "%.480s/states", pref);
    mkdir(logs, 0777);
    mkdir(cardDir, 0777);
    static const char *k_cfg = "version = 3\n[video]\npreset = \"original\"\n";
    static const char *k_mark = "counting v0.11.16\n";
    static const char *k_log = "the game's own log\n";
    static const char *k_card = "a save";
    put(cfg, k_cfg);
    put(mark, k_mark);
    put(log, k_log);
    put(card, k_card);

    /* the build's folder made, then the only one written */
    CHECK(ico_mkdir(diag) == 0, "logs/diag179 made before the root");
    ico_fs_diag179_root(diag);

    /* the planted run's progress file, written as the window writes it */
    IcoD179Progress *p = calloc(1, sizeof(*p));
    char *text = malloc(256u * 1024u);
    ico_d179_new(p, "v0.11.17-rc9 (commit test)");
    ico_d179_begin(p, 1, "the kept pictures, picture 1");
    const size_t n = ico_d179_write(p, text, 256u * 1024u);
    FILE *f = ico_fopen(tmp, "wb");
    CHECK(f != NULL, "the build's own file written");
    if (f) {
        fwrite(text, 1, n, f);
        CHECK(ico_fsync(f) == 0, "synced");
        fclose(f);
    }
    CHECK(ico_rename_replace(tmp, prog) == 0, "moved into place in its own folder");
    CHECK(same(prog, "") == 0, "the progress file holds the run");

    /* every way to the player's files */
    ico_config_reset(cfg, NULL);
    CHECK(ico_config_set_string("video.preset", "enhanced") == 0, "set in memory");
    CHECK(ico_config_save() == 0, "the save says done");
    CHECK(ico_config_write_first_run() == 1, "no first run's file");
    errno = 0;
    CHECK(ico_fopen(cfg, "wb") == NULL && errno == EACCES, "config.toml refused for writing");
    CHECK(ico_fopen(cfg, "ab") == NULL, "appending refused");
    CHECK(ico_fopen(cfg, "r+") == NULL, "read-write refused");
    f = ico_fopen(cfg, "rb");
    CHECK(f != NULL, "reading is fine");
    if (f) {
        fclose(f);
    }
    put(tmp, "x"); /* a planted file in the build's own folder */
    CHECK(ico_rename_replace(tmp, cfg) == -1, "a move over config.toml refused");
    CHECK(ico_rename_replace(mark, prog) == -1, "a move from the marks refused");
    CHECK(ico_remove(mark) == -1 && ico_remove(log) == -1 && ico_remove(card) == -1,
          "removes refused");
    CHECK(ico_mkdir(made) == -1 && ico_rmdir(cardDir) == -1, "folders refused");
    CHECK(ico_fopen(esc, "wb") == NULL, "an escape by \"..\" refused");
    CHECK(ico_fopen(mark, "wb") == NULL, "the game's mark refused");
    CHECK(ico_remove(tmp) == 0, "its own file removed");
    CHECK(ico_fs_diag179_refused() >= 11, "the refusals counted (%u)", ico_fs_diag179_refused());

    CHECK(same(cfg, k_cfg), "config.toml byte for byte");
    CHECK(same(mark, k_mark), "the mark byte for byte");
    CHECK(same(log, k_log), "the game's log byte for byte");
    CHECK(same(card, k_card), "the save byte for byte");
    struct stat st;
    CHECK(stat(made, &st) != 0, "no states folder made");

    /* the build's logs folder is logs/diag179 */
    char lg[1200];
    CHECK(ico_host_logs_dir(lg, sizeof(lg)) == 0 && strlen(lg) > 12 &&
              strcmp(lg + strlen(lg) - 12, "logs/diag179") == 0,
          "the logs folder %s", lg);

    /* the phone's own paths (Android: SDL's external files folder, the path
       the logs folder and the gate are both built from, host_android.c
       ico_android_paths): the root with a trailing slash, a file in it, a
       sibling with the same prefix, an escape; and an unwritable progress
       folder refuses cleanly (no file, no crash) */
    {
        const char *phone = "/storage/emulated/0/Android/data/com.defnf.icopc/files/logs/diag179/";
        ico_fs_diag179_root(phone);
        errno = 0;
        CHECK(ico_fopen("/storage/emulated/0/Android/data/com.defnf.icopc/files/logs/diag179x/a",
                        "wb") == NULL &&
                  errno == EACCES,
              "a sibling folder sharing the prefix is refused");
        CHECK(ico_fopen("/storage/emulated/0/Android/data/com.defnf.icopc/files/config.toml",
                        "wb") == NULL,
              "the player's settings on the phone's path are refused");
        CHECK(ico_fopen("/storage/emulated/0/Android/data/com.defnf.icopc/files/logs/diag179/../"
                        "x.txt",
                        "wb") == NULL,
              "an escape by .. on the phone's path is refused");
        /* a write under the root goes to the file system: here the folder
           does not exist, so the open fails with the system's own error, not
           the gate's (the root's trailing slash taken off) */
        errno = 0;
        FILE *f = ico_fopen(
            "/storage/emulated/0/Android/data/com.defnf.icopc/files/logs/diag179/progress.tmp",
            "wb");
        CHECK(f == NULL && errno != EACCES, "under the root: the gate lets it through (errno %d)",
              errno);
        if (f) {
            fclose(f);
        }
    }
    /* the planted folder removed (the root off first) */
    ico_fs_diag179_root("");
    unlink(prog);
    unlink(cfg);
    unlink(mark);
    unlink(log);
    unlink(card);
    rmdir(cardDir);
    rmdir(diag);
    rmdir(logs);
    rmdir(pref);
    free(text);
    free(p);
    if (fails) {
        printf("diag179_fs: %d failures\n", fails);
        return 1;
    }
    printf("diag179_fs: ok\n");
    return 0;
}
