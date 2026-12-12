/*
 * port/data/early_disc.h
 *
 * The disc known before the game mounts it, for the start-up screen's
 * readers (the music, port/audio/start_music.h; the title letters,
 * port/platform/start_letters.h): they run on workers while the window's
 * start-up screen shows, and on Android some of that time comes before the
 * game's own mount (the window opens first).  Both read through one mount:
 *
 *  - the game's own mount (ico_vfs_disc) when it is of the disc named: no
 *    mount of the readers' at all (desktop always: the game mounts before
 *    the window opens; Android's first start and use_iso: the disc is
 *    named only by the game's mount);
 *  - else one early mount, made by the first reader's ico_early_disc_acquire
 *    and shared by the next: made at most once a start, let go once no
 *    reader holds it and the game has mounted its disc (or at the run's
 *    end), so a reader that starts after another has finished, before the
 *    game's mount, still finds it and never mounts the disc a second time.
 *
 * A mount's lookups and reads take its lock (vfs.h), so the readers' reads
 * and the game's disc thread's take turns on a shared mount.  The game's own
 * mount is not changed by any of this.
 *
 * main_host.c names the disc (ico_early_disc_set): on Android before the
 * window opens, the archive of the disc the start will play by the same
 * rule mount_game_data uses ([game] disc, else the archive there is, else
 * the disc played last), when that disc's archive is there (so not on the
 * first start); then, on every system, the archive or image the game data
 * was just mounted from.  No disc named: the readers do nothing.
 *
 * Threads: ico_early_disc_set, _acquire, _release and _shutdown on the main
 * thread (vfs.h: mounting is not thread-safe); ico_early_disc_row on any.
 */
#ifndef ICO_PORT_EARLY_DISC_H
#define ICO_PORT_EARLY_DISC_H

#include "vfs.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Names the disc: `location` an archive (ico.o2r: a name ending in .o2r)
   or a disc image, `row` its row of ico_discs / config/regions.txt.  The
   first call wins (a later one naming another location is logged and
   ignored: a reader may have started on the first); NULL or a row out of
   range names none.  Every call also lets go of an early mount no reader
   holds once the game's own mount exists (main_host.c calls it right after
   that mount). */
void ico_early_disc_set(const char *location, int row);

/* The row named, or -1 for none (any thread). */
int ico_early_disc_row(void);

/* The disc named, mounted for a reader, its row in *row; *mountMs the time
   this call spent mounting (0 when it shared the early mount already made,
   -1 when it is the game's own mount).  Every non-NULL return is given back
   once with ico_early_disc_release.  NULL when none is named, or when the
   one early mount failed (one line on stderr, at that mount: never tried
   again this start) or was already let go; the caller logs its own line. */
IcoVfs *ico_early_disc_acquire(int *row, double *mountMs);

/* A reader done with the mount ico_early_disc_acquire gave it (NULL: none).
   The early mount is unmounted here when no reader holds it any more and
   the game's own mount exists (or after ico_early_disc_shutdown); the
   game's own mount is never unmounted here. */
void ico_early_disc_release(IcoVfs *vfs);

/* The run's end: an early mount no reader holds is let go now, one still
   held at its last release; the disc named is forgotten. */
void ico_early_disc_shutdown(void);

/* What the readers did with the disc this start, for the tests: early
   mounts made (0 or 1), early mounts let go, readers holding the early
   mount now, acquires answered with the game's own mount. */
typedef struct IcoEarlyDiscStats {
    int mounts, unmounts, holds, gameShares;
} IcoEarlyDiscStats;

void ico_early_disc_stats(IcoEarlyDiscStats *out);

/* Tests: the mount, the unmount and the game's mount through fakes (NULL:
   vfs.h's own); ico_early_disc_reset forgets everything but the fakes. */
typedef struct IcoEarlyDiscOps {
    IcoVfs *(*mount)(const char *location); /* NULL, the reason on stderr, on failure */
    void (*unmount)(IcoVfs *vfs);
    IcoVfs *(*game)(void);                      /* the game's own mount, or NULL */
    const char *(*location)(const IcoVfs *vfs); /* what a mount is of */
} IcoEarlyDiscOps;

void ico_early_disc_set_ops(const IcoEarlyDiscOps *ops);
void ico_early_disc_reset(void);

#ifdef __cplusplus
}
#endif

#endif /* ICO_PORT_EARLY_DISC_H */
