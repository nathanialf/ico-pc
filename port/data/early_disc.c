/*
 * port/data/early_disc.c
 *
 * The disc known before the game mounts it (early_disc.h).
 */
#include "early_disc.h"

#include <stdio.h>
#include <string.h>

#include "archive.h" /* ico_discs, ico_vfs_mount_archive */

/* the longest location kept (a path on the host) */
#define EARLY_DISC_PATH_MAX 4096

/* file statics at the end of the file's data: the location is written once,
   before `row` is published (release), and read after it (acquire) */
static char s_location[EARLY_DISC_PATH_MAX];
static int s_row = -1;

static int ends_o2r(const char *s)
{
    const size_t n = strlen(s);

    return n > 4 && (s[n - 4] == '.') && (s[n - 3] == 'o' || s[n - 3] == 'O') && s[n - 2] == '2' &&
           (s[n - 1] == 'r' || s[n - 1] == 'R');
}

void ico_early_disc_set(const char *location, int row)
{
    const int was = __atomic_load_n(&s_row, __ATOMIC_ACQUIRE);

    if (location == NULL || location[0] == '\0' || row < 0 || row >= ICO_REGION_COUNT ||
        strlen(location) >= sizeof(s_location)) {
        return;
    }
    if (was >= 0) {
        if (was != row || strcmp(s_location, location) != 0) {
            fprintf(stderr,
                    "ico_pc: the start-up screen reads %s (%s); the game plays %s (%s): kept "
                    "for this start\n",
                    s_location, ico_discs[was].id, location, ico_discs[row].id);
        }
        return;
    }
    memcpy(s_location, location, strlen(location) + 1);
    __atomic_store_n(&s_row, row, __ATOMIC_RELEASE);
}

int ico_early_disc_row(void)
{
    return __atomic_load_n(&s_row, __ATOMIC_ACQUIRE);
}

IcoVfs *ico_early_disc_mount(int *row, int *shared)
{
    const int r = __atomic_load_n(&s_row, __ATOMIC_ACQUIRE);
    IcoVfs *vfs;
    const char *game;

    if (row != NULL) {
        *row = r;
    }
    if (shared != NULL) {
        *shared = 0;
    }
    if (r < 0) {
        return NULL;
    }
    game = ico_vfs_location(ico_vfs_disc());
    if (game != NULL && strcmp(game, s_location) == 0 && shared != NULL) {
        *shared = 1;
        return ico_vfs_disc();
    }
    vfs = ends_o2r(s_location) ? ico_vfs_mount_archive(s_location)
                               : ico_vfs_mount(&ico_vfs_iso9660, s_location);
    return vfs;
}

void ico_early_disc_reset(void)
{
    __atomic_store_n(&s_row, -1, __ATOMIC_RELEASE);
    s_location[0] = '\0';
}
