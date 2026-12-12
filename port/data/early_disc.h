/*
 * port/data/early_disc.h
 *
 * The disc known before the game mounts it, for the start-up screen's
 * readers (the music, port/audio/start_music.h; the title letters): they
 * run on workers while the window's start-up screen shows, and some of
 * that time comes before the game's own mount (Android opens the window
 * first) and all of it beside the game's own reads (the disc reader
 * thread), so a reader mounts a volume of its own (vfs.h: two mounts
 * share nothing) until the game's own mount of the same disc exists, and
 * shares that one after.
 *
 * main_host.c names the disc (ico_early_disc_set): on Android before the
 * window opens, the archive of the disc the start will play by the same
 * rule mount_game_data uses ([game] disc, else the archive there is, else
 * the disc played last), when that disc's archive is there (so not on the
 * first start); then, on every system, the archive or image the game data
 * was just mounted from (the other systems mount it before the window
 * opens; Android's first start names its disc here, after the copy).  No
 * disc named: the readers do nothing.
 */
#ifndef ICO_PORT_EARLY_DISC_H
#define ICO_PORT_EARLY_DISC_H

#include "vfs.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Names the disc: `location` an archive (ico.o2r: a name ending in .o2r)
   or a disc image, `row` its row of ico_discs / config/regions.txt.  Main
   thread.  The first call wins (a later one naming another location is
   logged and ignored: a reader may have started on the first); NULL or a
   row out of range names none. */
void ico_early_disc_set(const char *location, int row);

/* The row named, or -1 for none (any thread). */
int ico_early_disc_row(void);

/* The disc named mounted for a reader, its row in *row: the game's own
   mount (ico_vfs_disc) when it is of the same location, *shared 1 and
   never unmounted by the reader (its reads take that mount's lock, vfs.h:
   no second mount, so nothing of the image is opened or logged again);
   else a mount of its own (the archive backend for a .o2r, else the image
   backend), *shared 0, unmounted by the caller (ico_vfs_unmount).  NULL
   when none is named or the mount fails (the reason on stderr).  Main
   thread (vfs.h: mounting is not thread-safe). */
IcoVfs *ico_early_disc_mount(int *row, int *shared);

/* Tests: forget the disc named. */
void ico_early_disc_reset(void);

#ifdef __cplusplus
}
#endif

#endif /* ICO_PORT_EARLY_DISC_H */
