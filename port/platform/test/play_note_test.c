/* play_note_test.c: the block's longest run of frames not presented and
 * time between two pictures (play_note.h), over a block's end; the major page
 * faults read from /proc/self/stat's text.  The storage's lines
 * (storage_note.h): the mount that holds a folder, among nested, escaped and
 * look-alike ones; a log read back whole, with a stray byte and with another
 * file's bytes in it, in pieces of any size. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "play_note.h"
#include "storage_note.h"

static int failures;

#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);                                    \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

#define MS 1000000ull

static void skips(void)
{
    PlaySkips s;
    char t[160];
    uint64_t now = 1000 * MS;

    memset(&s, 0, sizeof(s));
    /* every frame presented: nothing said */
    for (int i = 0; i < 5; i++, now += 33 * MS) {
        play_skips_note(&s, true, now);
    }
    play_skips_take(&s, t, sizeof(t));
    CHECK(t[0] == '\0');
    /* a picture, 6 left out, a picture, 2 left out, a picture */
    const int left[2] = {6, 2};
    play_skips_note(&s, true, now);
    for (int k = 0; k < 2; k++) {
        for (int i = 0; i < left[k]; i++) {
            play_skips_note(&s, false, now += 33 * MS);
        }
        play_skips_note(&s, true, now += 33 * MS);
    }
    play_skips_take(&s, t, sizeof(t));
    CHECK(strcmp(t, "; longest run of frames not presented 6 (231 ms between two pictures at "
                    "most)") == 0);
    /* a run over the block's end is counted on, its time so far in the first
       block and whole in the next */
    for (int i = 0; i < 3; i++) {
        play_skips_note(&s, false, now += 33 * MS);
    }
    play_skips_take(&s, t, sizeof(t));
    CHECK(strstr(t, "presented 3 (99 ms ") != NULL);
    play_skips_note(&s, false, now += 33 * MS);
    play_skips_note(&s, true, now += 33 * MS);
    play_skips_take(&s, t, sizeof(t));
    CHECK(strstr(t, "presented 4 (165 ms ") != NULL);
}

static void faults(void)
{
    unsigned long long v = 0;

    CHECK(play_majflt_parse("812 (ico (x) pc) R 1 812 812 0 -1 4194304 90210 0 371 0 55 9", &v) &&
          v == 371);
    CHECK(!play_majflt_parse("812 (ico_pc) R 1 812", &v));
    CHECK(!play_majflt_parse("", &v));
}

static void mounts(void)
{
    static const char info[] =
        "22 1 179:2 / / rw,noatime shared:1 - ext4 /dev/root rw\n"
        "30 22 0:5 / /dev rw - devtmpfs udev rw\n"
        "41 22 179:3 / /roms rw,relatime shared:9 - vfat /dev/mmcblk0p3 rw\n"
        "42 22 179:9 / /roms2 rw,relatime shared:10 - exfat /dev/mmcblk1p1 rw,errors=remount-ro\n"
        "43 22 179:9 / /media/my\\040card ro - fuseblk /dev/sda1 rw\n";
    StorageMount m;

    CHECK(storage_mount_of(info, "/roms2/ports/ico-pc/userdata", &m) &&
          strcmp(m.type, "exfat") == 0 && strcmp(m.source, "/dev/mmcblk1p1") == 0 &&
          strcmp(m.at, "/roms2") == 0 && strcmp(m.options, "rw,relatime") == 0);
    CHECK(storage_mount_of(info, "/roms2x", &m) && strcmp(m.type, "ext4") == 0);
    CHECK(storage_mount_of(info, "/roms", &m) && strcmp(m.type, "vfat") == 0);
    CHECK(storage_mount_of(info, "/media/my card/ico", &m) && strcmp(m.type, "fuseblk") == 0);
    CHECK(!storage_mount_of("", "/roms", &m) && !storage_mount_of("nonsense\n", "/roms", &m));
}

static void game(void)
{
    char t[96];

    play_game_memory_text(12, 37 * 1024 + 5, t, sizeof(t));
    CHECK(strcmp(t, "; the game: major page faults 12, 37 MB swapped out") == 0);
    play_game_memory_text(12, 0, t, sizeof(t));
    CHECK(strcmp(t, "; the game: major page faults 12, 0 MB swapped out") == 0);
    play_game_memory_text(12, -1, t, sizeof(t)); /* no VmSwap line */
    CHECK(strcmp(t, "; the game: major page faults 12") == 0);
}

static void logs(void)
{
    const size_t n = 96 * 1024;
    char *log = malloc(n), t[400];
    StorageLogCheck c;

    if (log == NULL) {
        CHECK(0);
        return;
    }
    for (size_t i = 0; i < n; i++) {
        log[i] = i % 80 == 79 ? '\n' : (char)('a' + i % 26);
    }
    memcpy(log + 100, "\xC3\xA9\t\x1b[0m\r", 8); /* a UTF-8 letter, a tab, a colour */
    memset(&c, 0, sizeof(c));
    storage_log_check(&c, log, n);
    CHECK(c.bad == 0 && storage_log_text(&c, "x.log", t, sizeof(t)) == 0 && t[0] == '\0');
    log[5000] = 1; /* a stray byte is no damage */
    memset(&c, 0, sizeof(c));
    storage_log_check(&c, log, n);
    CHECK(c.bad == 1 && storage_log_text(&c, "x.log", t, sizeof(t)) == 0);
    log[5000] = 'a';
    /* 6000 bytes of another file from 64 KB on: two blocks */
    memset(log + 65536, 0, 6000);
    memset(&c, 0, sizeof(c));
    for (size_t at = 0; at < n; at += 1000) { /* in pieces across the blocks */
        storage_log_check(&c, log + at, n - at < 1000 ? n - at : 1000);
    }
    CHECK(c.bad == 6000 && c.blocks == 2 && c.first == 65536 && c.bytes == n);
    CHECK(storage_log_text(&c, "x.log", t, sizeof(t)) > 0 &&
          strcmp(t, "the log of the run before (x.log, 96 KB) reads back damaged: 6000 bytes that "
                    "no log line has in 2 of its 24 blocks of 4 KB, the first at byte 65536; "
                    "the game writes no such bytes") == 0);
    free(log);
}

int main(void)
{
    skips();
    faults();
    mounts();
    logs();
    game();
    if (failures) {
        printf("play_note_test: %d failures\n", failures);
        return 1;
    }
    printf("play_note_test: ok\n");
    return 0;
}
