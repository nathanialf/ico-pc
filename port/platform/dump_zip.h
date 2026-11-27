/*
 * port/platform/dump_zip.h
 *
 * F12's zip: the frame's .rddump, the tick before's (so rd_replay_tool
 * --interp rebuilds the pictures between the two) and a copy of the log in
 * one file, because GitHub issues refuse .rddump attachments but accept
 * .zip. The .png files are left out (far too big at high scales), and stay
 * loose files beside the zip.
 */
#ifndef ICO_PLATFORM_DUMP_ZIP_H
#define ICO_PLATFORM_DUMP_ZIP_H

#include <stddef.h>

/* The scene ledger's text (port/render/rd_ledger.h rd_ledger_report_text:
   the last stages played and the stage in play so far): every zip here
   that takes the log (F12's, the Settings picture's, the slow-scene and
   skin-check captures', the loss dumps') takes it beside the log as
   scene-ledger.txt; fn writes at most cap - 1 bytes and returns the
   length.  NULL (the default; a build without the renderer) leaves it out. */
void ico_dump_zip_set_ledger(size_t (*fn)(char *out, size_t cap));
/* The per-picture table (port/platform/pic_log_live.h pic_log_window_text):
   every zip that takes the log takes it beside the log as pictures.txt, in
   a block of cap bytes made for it (no block: the zip without it); fn
   writes at most cap - 1 bytes and returns the length.  NULL (the
   default) leaves it out. */
void ico_dump_zip_set_pictures(size_t (*fn)(char *out, size_t cap), size_t cap);
#if ICO_DIAG179
/* issue 179's test build: the scene ledger's text and the pictures' text
   (pictures.txt) as the dumps hold them, into out (cap bytes; the
   pictures' text wants *want bytes); the length, 0 none */
size_t ico_dump_zip_ledger_text(char *out, size_t cap);
size_t ico_dump_zip_pictures_text(char *out, size_t cap, size_t *want);
#endif

/* Writes zip_path holding the file dump_path under its own name, then
   prev_path (NULL or "": none; the tick before, second so a zip's first
   .rddump stays the frame) and, when it can be read, the file log_path under
   its own name (log_path NULL or "" means no log). Both are taken as they are on disk now, so the dump must
   be closed. 0: both are in; 1: the dump alone (the log could not be read);
   -1: nothing written, why (when not NULL) holds the reason. After 0 or 1
   the loose dump file is deleted, the zip being where it lives now; after
   -1 it is kept. */
int ico_frame_dump_zip(const char *zip_path, const char *dump_path, const char *prev_path,
                       const char *log_path, char *why, size_t why_size);

/* Adds the file file_path to the zip zip_path (a zip this code wrote) under
   the name entry, keeping every entry it holds (the bug-report picture:
   the presented PNG exists only after the next present, so after the zip).
   0: added; -1: the zip is as it was, why (when not NULL) holding the
   reason.  *added_size (when not NULL) is the file's size in bytes. */
int ico_zip_add_file(const char *zip_path, const char *file_path, const char *entry, char *why,
                     size_t why_size, size_t *added_size);

/* ico_zip_add_file of the file path under its own name, the file deleted
   once the zip holds it (F12's blended present's frame) */
int ico_zip_move_file(const char *zip_path, const char *path, char *why, size_t why_size,
                      size_t *added_size);

/* A zip from entries held in memory (the automatic dumps' worker,
   dump_auto.c: the rddump was copied on the game thread, the zip is built on
   the worker): the entries e[0..n) (n at most ICO_ZIP_MEM_MAX, the first is
   the frame so rd_replay_tool takes it) and, when it can be read, log_path
   under its own name. The same result as ico_loss_dump_zip (0 both, 1 the
   entries alone, -1 nothing written); no file is deleted. */
#define ICO_ZIP_MEM_MAX 6 /* ICO_LOSS_DUMP_FILES_MAX: the loss dump's files */

typedef struct IcoZipMem {
    const char *name;
    const void *data;
    size_t size;
} IcoZipMem;

int ico_zip_mem_files(const char *zip_path, const IcoZipMem *e, int n, const char *log_path,
                      int stored, char *why, size_t why_size);

/* Adds the n files paths (each under its own name, stored: they are zips
   already) and, when note is not NULL, a text entry note_name holding note
   to the zip zip_path in one rebuild (the bug report's bundled captures,
   dump_auto.c).  A file that cannot be read (gone since it was listed) is
   left out, a line "<name>: left out: gone ..." added to the note, and
   counted in *gone (NULL: not asked); the others still go in.  0: added;
   -1: the zip is as it was, why holding the reason. */
int ico_zip_add_bundle(const char *zip_path, const char *const *paths, int n, const char *note_name,
                       const char *note, int *gone, char *why, size_t why_size);

/* The device-loss dump (window_host.c device_lost_quit): zip_path holding
   lost_path, then before_path (NULL or "": none), then log_path, each under
   its own name, as ico_frame_dump_zip writes its one dump (the same
   result, and the loose dumps deleted after a 0 or 1).  The lost frame is
   the first .rddump, so rd_replay_tool and the loss bisect
   (ico_dump_zip_extract) take it.  stored: the entries stored, not
   deflated (the loss dump: written on the watchdog's thread after a GPU
   hang, issue 123, where a deflate's seconds delay the run's end); 0
   deflated at F12's level (the slow-scene dump). */
#define ICO_LOSS_DUMP_FILES 2
int ico_loss_dump_zip(const char *zip_path, const char *lost_path, const char *before_path,
                      const char *log_path, int stored, char *why, size_t why_size);
/* The same with the files paths[0..n) (n at most ICO_LOSS_DUMP_FILES_MAX):
   the game's frames first when there are any (the next start's loss bisect
   takes the first .rddump), then the start-up checks' frame copies
   (.rdtest: no bisect replays them) and the app's own system log lines
   (window_loss.c, docs/port/CRASH_LOGS.md); the loose files deleted after
   a 0 or 1 */
#define ICO_LOSS_DUMP_FILES_MAX 6
int ico_loss_dump_zip_files(const char *zip_path, const char *const *paths, int n,
                            const char *log_path, int stored, char *why, size_t why_size);
/* dir/loss-<stamp>.zip into out; 0, or -1 when it does not fit */
int ico_loss_dump_path(char *out, size_t size, const char *dir, const char *stamp);
/* Deletes the oldest loss-*.zip files in dir until keep remain (a device
   lost at every start must not fill a phone); the number deleted, or -1
   when dir cannot be read. */
#define ICO_LOSS_DUMP_KEEP 3
int ico_loss_dump_prune(const char *dir, int keep);

/* The same, the zip just written (zip_path, as the walk names it: dir, '/'
   and the name) counted among the kept and never deleted: by name alone a
   zip written after the clock went back (a set clock, a time zone, the
   hour a daylight saving change repeats) sorts before older ones and was
   the first deleted, and the activity file then named a zip that was gone.
   info (may be NULL): found zips before, removed, their names (up to what
   fits), and saved: 1 when the plain name order would have deleted zip_path. */
typedef struct IcoPruneInfo {
    int found, removed, saved;
    char names[400];
} IcoPruneInfo;

int ico_loss_dump_prune_except(const char *dir, int keep, const char *zip_path, IcoPruneInfo *info);

/* The slow-scene dump (window_host.c slow_scene_write, issue 179): one
   frame and the log, written with ico_loss_dump_zip (no frame before), as
   dir/slow-<stamp>.zip; kept to ICO_SLOW_DUMP_KEEP by the same walk as the
   loss zips'. Path: 0, or -1 when it does not fit; prune: the number
   deleted, or -1 when dir cannot be read. */
#define ICO_SLOW_DUMP_KEEP 3
int ico_slow_dump_path(char *out, size_t size, const char *dir, const char *stamp);
int ico_slow_dump_prune(const char *dir, int keep);

/* The first entry of zip_path whose name ends in ".rddump", in a malloc
   block (free it) with its size in *size and, when name is not NULL, its
   name in name (name_size bytes). NULL when the zip cannot be read or holds
   no such entry. rd_replay_tool takes a F12 zip with this. */
void *ico_dump_zip_extract(const char *zip_path, size_t *size, char *name, size_t name_size);
/* The same for the entry after nth other .rddump entries (0: the first; 1:
   an F12 or loss zip's tick before) */
void *ico_dump_zip_extract_nth(const char *zip_path, int nth, size_t *size, char *name,
                               size_t name_size);

/* The same, saying why it returned NULL in why (why_size bytes; may be
   NULL): "cannot open <zip>: <errno text> (errno N)" (the file is gone or
   not readable), "cannot read ..." (a read broke), "<zip> is not a zip:
   <bytes>, <the reader's error>" (empty, truncated or another file's bytes),
   "<zip> is a zip (...) with no frame number N (.rddump) inside ...; it
   holds: <the entries and their sizes>", or "... whose frame entry <name>
   could not be extracted: <error>" (a damaged entry).  why is "" on
   success.  The bisect's start-up line (window_host.c bisect_dump_file). */
void *ico_dump_zip_extract_why(const char *zip_path, int nth, size_t *size, char *name,
                               size_t name_size, char *why, size_t why_size);

/* The aspect sweep (Shift+F12 in photo mode, window_host.c): one paused
   frame captured at ICO_SWEEP_COUNT aspects.  Aspect i has the name
   ico_sweep_aspect_name(i) ("4x3", "16x9", "32x9", "48x9", "60x9": the tokens
   tools/native_frame_check.py reads) and the value ico_sweep_aspect_value(i)
   (4/3, 16/9, 32/9, 48/9 and 60/9, the widest the frame holds). */
#define ICO_SWEEP_COUNT 5
const char *ico_sweep_aspect_name(int i);
float ico_sweep_aspect_value(int i);

/* Writes zip_path holding, for each aspect whose two files exist, the entries
   <name>.rddump and <name>.png from the files <prefix><name>.rddump and
   <prefix><name>.png (no log).  The 4:3 member comes first, so
   rd_replay_tool, which takes a zip's first .rddump, replays it.  Returns the
   number of aspects in the zip (0 to ICO_SWEEP_COUNT), the loose files of
   those deleted; -1 with nothing written (and the loose files kept) when no
   aspect has both files or the zip cannot be written, why (when not NULL)
   holding the reason. */
int ico_sweep_zip(const char *zip_path, const char *prefix, char *why, size_t why_size);

#endif /* ICO_PLATFORM_DUMP_ZIP_H */
