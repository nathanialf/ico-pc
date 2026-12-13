/*
 * port/data/early_disc.c
 *
 * The disc known before the game mounts it (early_disc.h).
 */
#include "early_disc.h"

#include <stdio.h>
#include <string.h>

#include "archive.h"    /* ico_discs, ico_vfs_mount_archive */
#include "ico_thread.h" /* ico_thread_now_ms */

/* the longest location kept (a path on the host) */
#define EARLY_DISC_PATH_MAX 4096

static int ends_o2r(const char *s)
{
    const size_t n = strlen(s);

    return n > 4 && (s[n - 4] == '.') && (s[n - 3] == 'o' || s[n - 3] == 'O') && s[n - 2] == '2' &&
           (s[n - 1] == 'r' || s[n - 1] == 'R');
}

/* vfs.h's own mount (the archive backend for a .o2r, else the image's) */
static IcoVfs *real_mount(const char *location)
{
    return ends_o2r(location) ? ico_vfs_mount_archive(location)
                              : ico_vfs_mount(&ico_vfs_iso9660, location);
}

static const IcoEarlyDiscOps k_real = {real_mount, ico_vfs_unmount, ico_vfs_disc, ico_vfs_location};

/* file statics at the end of the file's data: the location is written once,
   before `row` is published (release), and read after it (acquire); the
   rest is the main thread's */
static char s_location[EARLY_DISC_PATH_MAX];
static int s_row = -1;
static const IcoEarlyDiscOps *s_ops = &k_real;
static IcoVfs *s_own; /* the early mount, while it is up */
static int s_tried;   /* the early mount was made or failed: never again this start */
static int s_final;   /* the run's end: let go at the last release */
static IcoEarlyDiscStats s_stats;

/* the game's own mount, when it is of the disc named */
static IcoVfs *game_same(void)
{
    IcoVfs *game = s_ops->game();
    const char *at = game != NULL ? s_ops->location(game) : NULL;

    return at != NULL && strcmp(at, s_location) == 0 ? game : NULL;
}

/* the early mount let go when no reader holds it and none can come for it
   any more (the game's mount exists: a later reader shares that one, or of
   another disc finds none; or the run's end) */
static void settle(void)
{
    if (s_own == NULL || s_stats.holds > 0 || (!s_final && s_ops->game() == NULL)) {
        return;
    }
    s_ops->unmount(s_own);
    s_own = NULL;
    s_stats.unmounts++;
    fprintf(stderr, "ico_pc: start-up screen: its early mount of %s let go (%s)\n", s_location,
            s_final ? "the run's end" : "its readers are done and the game has its own mount");
}

void ico_early_disc_set(const char *location, int row)
{
    const int was = __atomic_load_n(&s_row, __ATOMIC_ACQUIRE);

    if (location == NULL || location[0] == '\0' || row < 0 || row >= ICO_REGION_COUNT ||
        strlen(location) >= sizeof(s_location)) {
        settle();
        return;
    }
    if (was >= 0) {
        if (was != row || strcmp(s_location, location) != 0) {
            fprintf(stderr,
                    "ico_pc: the start-up screen reads %s (%s); the game plays %s (%s): kept "
                    "for this start\n",
                    s_location, ico_discs[was].id, location, ico_discs[row].id);
        }
        settle();
        return;
    }
    memcpy(s_location, location, strlen(location) + 1);
    __atomic_store_n(&s_row, row, __ATOMIC_RELEASE);
    settle();
}

int ico_early_disc_row(void)
{
    return __atomic_load_n(&s_row, __ATOMIC_ACQUIRE);
}

IcoVfs *ico_early_disc_acquire(int *row, double *mountMs)
{
    const int r = __atomic_load_n(&s_row, __ATOMIC_ACQUIRE);
    IcoVfs *game;
    double ms;

    if (row != NULL) {
        *row = r;
    }
    if (mountMs != NULL) {
        *mountMs = 0.0;
    }
    if (r < 0) {
        return NULL;
    }
    game = game_same();
    if (game != NULL) {
        s_stats.gameShares++;
        if (mountMs != NULL) {
            *mountMs = -1.0;
        }
        return game;
    }
    if (s_own != NULL) {
        s_stats.holds++;
        return s_own;
    }
    if (s_tried) {
        return NULL; /* failed, or let go: never a second mount */
    }
    s_tried = 1;
    ms = ico_thread_now_ms();
    s_own = s_ops->mount(s_location);
    ms = ico_thread_now_ms() - ms;
    if (s_own == NULL) {
        fprintf(stderr,
                "ico_pc: start-up screen: %s could not be mounted early for its readers (%.1f "
                "ms; not tried again this start)\n",
                s_location, ms);
        return NULL;
    }
    s_stats.mounts++;
    s_stats.holds = 1;
    if (mountMs != NULL) {
        *mountMs = ms;
    }
    fprintf(stderr,
            "ico_pc: start-up screen: %s mounted early for its readers (%s, %.1f ms on the "
            "main thread; the title letters and the music share it)\n",
            s_location, ends_o2r(s_location) ? "the game data archive" : "the disc image", ms);
    return s_own;
}

void ico_early_disc_release(IcoVfs *vfs)
{
    if (vfs == NULL || vfs != s_own || s_stats.holds <= 0) {
        return; /* the game's own mount, or nothing held */
    }
    s_stats.holds--;
    settle();
}

void ico_early_disc_shutdown(void)
{
    s_final = 1;
    settle();
    __atomic_store_n(&s_row, -1, __ATOMIC_RELEASE);
}

void ico_early_disc_stats(IcoEarlyDiscStats *out)
{
    *out = s_stats;
}

void ico_early_disc_set_ops(const IcoEarlyDiscOps *ops)
{
    s_ops = ops != NULL ? ops : &k_real;
}

void ico_early_disc_reset(void)
{
    __atomic_store_n(&s_row, -1, __ATOMIC_RELEASE);
    s_location[0] = '\0';
    s_own = NULL;
    s_tried = 0;
    s_final = 0;
    memset(&s_stats, 0, sizeof(s_stats));
}
