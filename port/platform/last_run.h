/*
 * port/platform/last_run.h
 *
 * logs/last-run.txt: where a run was when it ended without a word (issue
 * 215: a Retroid Pocket 6 whose runs end with no crash line, no device loss
 * and no watchdog end, at a different point each time).
 *
 * The file has a fixed size (LAST_RUN_BYTES) and a fixed layout: one line a
 * field, each in a slot of its own width at its own offset, padded with
 * blanks and ended by a check of the slot's bytes ("... [3fa1c2d0]\n").  It is
 * rewritten in place with one positional write of the whole file: at every
 * heartbeat (2 s, not synced: a process the system kills leaves the
 * system's page cache, which still reaches the disc) and at every phase
 * change (synced: about ten a run; play's stage changes, which come on the
 * game's Main thread, are written and synced by the watchdog's thread
 * within its next poll, last_run_serve, so the game never waits on the
 * disc).  A write the process did not finish
 * leaves each slot whole, from one write or the other, or failing its
 * check (last_run_parse marks it torn, never a mix).
 *
 * The fields: the version and commit, the pid, the start time (UTC) and,
 * on Linux and Android, the first 8 hex digits of the kernel's boot id
 * ("2026-11-18 09:43:44 UTC, boot 1a2b3c4d": a new boot id means the device
 * restarted, exit_info.h), seconds since the start, the phase (starting with the start's last step,
 * the start-up set with its pipeline, a self-test by its step's name, the
 * game starting, the first picture, play with the stage and the last Main
 * tick), in front or in the background since when, the last onTrimMemory
 * level and when, the GPU's reset count at the start and now (Android's
 * kernel GPU driver; the sampler's setter), free memory now and the run's
 * lowest with the start-up set's floor, the process's memory now and its
 * peak, the driver's GPU memory for this process where a source is
 * readable, the pipelines made and the last pipeline note, and the end:
 * "running" until one is written ("clean", "crash (signal N)" from the
 * crash handler with async-signal-safe calls only, the device loss's and
 * the watchdog's own words, and "closed, but the AppImage's files could not
 * be read at the very end ..." for a SIGBUS of exit_bus.h's kind).
 *
 * At the next start (diag_host.c ico_diag_startup_activity_begin, beside
 * the activity file's lines) the file is read before it is rewritten, its
 * fields go to the log as "ico_pc: the previous run: <field>: <value>"
 * lines, and it becomes logs/last-run-previous.txt by a rename (the folder
 * synced; a synced copy where the rename fails), which a report zip carries
 * with last-run.txt (report.c).  This run's file is written and synced as
 * last-run.txt.new, then renamed to last-run.txt (issue 215: a device that
 * restarted kept the unsynced copy as zero bytes; now a restart at any step
 * leaves a whole record under one of the names).  Nothing here changes
 * behaviour.
 *
 * Android 11 and later: each phase change also keeps a summary of at most
 * LAST_RUN_SUMMARY_MAX bytes, which the next heartbeat (last_run_beat, the
 * heartbeat's own thread: never the game's fiber stack) hands to
 * ActivityManager.setProcessStateSummary
 * (android/last_run_android.c), which the system keeps in the process's
 * exit record even when the files are lost.
 */
#ifndef ICO_PLATFORM_LAST_RUN_H
#define ICO_PLATFORM_LAST_RUN_H

#include <stddef.h>
#include <stdint.h>

#include "last_run_skin.h" /* the skin check's counts (issue 217) */

/* the slots, in the file's order */
enum {
    LAST_RUN_HEADER,
    LAST_RUN_VERSION,
    LAST_RUN_PID,
    LAST_RUN_STARTED,
    LAST_RUN_SECONDS,
    LAST_RUN_PHASE,
    LAST_RUN_APP,
    LAST_RUN_TRIM,
    LAST_RUN_RESETS,
    LAST_RUN_FREE,
    LAST_RUN_PROCESS,
    LAST_RUN_GPU_MEMORY,
    LAST_RUN_PIPELINES,
    LAST_RUN_END,
    LAST_RUN_SLOTS
};

/* the file's size: the slots' widths summed (last_run.c s_width) */
#define LAST_RUN_BYTES 2120
/* a slot's end: " [hhhhhhhh]\n" (its check) */
#define LAST_RUN_TAIL 12
/* the widest slot's value, with its NUL */
#define LAST_RUN_VALUE_MAX 440
/* the header's value: the layout's version */
#define LAST_RUN_FORMAT "format 1"
/* ActivityManager.setProcessStateSummary's limit (128 bytes), with the NUL */
#define LAST_RUN_SUMMARY_MAX 129
/* the boot id's short form in the start slot: 8 hex digits and the NUL,
   after the word */
#define LAST_RUN_BOOT_MAX 9
#define LAST_RUN_BOOT_WORD ", boot "

/* the phases, in the order a start passes them */
enum {
    LAST_RUN_PHASE_STARTING,
    LAST_RUN_PHASE_SET,
    LAST_RUN_PHASE_SELFTEST,
    LAST_RUN_PHASE_GAME,
    LAST_RUN_PHASE_FIRST_PICTURE,
    LAST_RUN_PHASE_PLAY,
    LAST_RUN_PHASE_UNKNOWN
};

/* the ends */
enum {
    LAST_RUN_END_RUNNING,
    LAST_RUN_END_CLEAN,
    LAST_RUN_END_CRASH,
    LAST_RUN_END_LOSS,
    LAST_RUN_END_HANG,
    LAST_RUN_END_WATCHDOG,
    /* closed, but the AppImage's files could not be read at the very end
       (exit_bus.h): its own kind, a clean end for the install's marks */
    LAST_RUN_END_UNREADABLE,
    LAST_RUN_END_UNKNOWN
};

/* LAST_RUN_END_UNREADABLE's words in the end slot */
#define LAST_RUN_END_UNREADABLE_WORDS                                                              \
    "closed, but the AppImage's files could not be read at the very end (after the saves were "    \
    "written)"

/* a slot as last_run_parse found it */
enum {
    LAST_RUN_SLOT_READ,
    LAST_RUN_SLOT_CUT,  /* the file ends before the slot does */
    LAST_RUN_SLOT_TORN, /* its check fails: a write the process did not finish */
};

/* What a last-run.txt says (last_run_parse).  -1 for a figure not read or
   not known. */
typedef struct LastRunFacts {
    int found; /* the header read with LAST_RUN_FORMAT */
    int slots; /* the slots read */
    int state[LAST_RUN_SLOTS];
    char value[LAST_RUN_SLOTS][LAST_RUN_VALUE_MAX];
    long pid;
    double seconds; /* since the start, at the last write */
    int phase;      /* LAST_RUN_PHASE_* */
    int stage;      /* play's stage, -1 none */
    long tick;      /* play's last Main tick, -1 none */
    int background; /* 1 in the background, 0 in front, -1 unknown */
    int trimLevel;  /* the last onTrimMemory level, -1 none */
    int resetsStart, resetsNow;
    long freeMb, freeLowMb, floorMb;
    long rssMb, peakMb;
    int end;                      /* LAST_RUN_END_* */
    int endSignal;                /* a crash's signal, -1 none */
    char boot[LAST_RUN_BOOT_MAX]; /* the boot id's short form, "" none */
} LastRunFacts;

/* --- The pure part (tested on every platform) ------------------------------ */

const char *last_run_slot_key(int slot);
size_t last_run_slot_offset(int slot);
size_t last_run_slot_width(int slot);
/* The slot's line, exactly last_run_slot_width(slot) bytes (no NUL), into
   out: "<key>: <value>", blanks, " [hhhhhhhh]\n"; a value too long is cut, a
   newline in it becomes a blank.  Async-signal-safe (no library call). */
void last_run_slot_build(int slot, const char *value, char *out);
/* The whole file from the slots' values (NULL: ""), LAST_RUN_BYTES bytes */
void last_run_text(const char *const values[LAST_RUN_SLOTS], char *out);
/* Reads n bytes of a last-run.txt (a file cut short, or torn by a write
   the process did not finish): every slot whole and checked is read,
   the others are marked.  Returns the slots read. */
int last_run_parse(const char *buf, size_t n, LastRunFacts *out);
/* The log line for one slot of the previous run's file, without "ico_pc: "
   ("the previous run: phase: play: stage 1, Main tick 4 (since 14.2 s)");
   0 for a slot that has no line (the header). */
int last_run_previous_line(const LastRunFacts *f, int slot, char *out, size_t size);
/* "2026-11-16 20:56:01 UTC" for seconds since 1970 */
void last_run_utc_text(long long unixSeconds, char *out, size_t size);
/* The phase's words ("play", "the start-up set", ...) */
const char *last_run_phase_words(int phase);
/* The phase a step line moves the run to (ico_diag_step's text, the
   current phase, a self-test in progress, the start-up set not finished):
   the start's "the game runs" step; from the game on, and in a set not
   finished, the current phase; a self-test's step; else "starting" */
int last_run_phase_for_step(const char *step, int current, int selftest, int setOpen);
/* The stage a milestone names ("first Main tick done (stage_no 1)",
   "stage_no -1 -> 1", trace_host.c), LAST_RUN_NO_STAGE for none */
#define LAST_RUN_NO_STAGE (-2)
int last_run_milestone_stage(const char *milestone);
/* The system's summary (at most 128 bytes, LAST_RUN_SUMMARY_MAX with the
   NUL): "ico-pc <phase> | resets 47->66 | free 1911 MB, lowest 1897" */
void last_run_summary_text(const char *phase, int resetsStart, int resetsNow, long freeMb,
                           long lowMb, char *out, size_t size);
/* The same with a figure of its own between the resets and the free memory
   (extra: the skin check's short form, last_run_skin.h; NULL or "" none):
   "ico-pc <phase> | resets 47->66 | skin box 0 twin 0 made 0 | free 1911 MB,
   lowest 1897", the phase cut first */
void last_run_summary_text_with(const char *phase, int resetsStart, int resetsNow, long freeMb,
                                long lowMb, const char *extra, char *out, size_t size);
/* logs/last-run.txt and logs/last-run-previous.txt beside the activity
   file's path (its folder); 0 when both fit */
int last_run_paths(const char *activityPath, char *cur, char *prev, size_t size);
/* The boot id's short form (the first 8 hex digits of
   /proc/sys/kernel/random/boot_id, lower case) from raw: 0, or -1 with ""
   when raw does not start with 8 hex digits or size < LAST_RUN_BOOT_MAX */
int last_run_boot_short(const char *raw, char *out, size_t size);
/* This boot's short form (Linux and Android): 0, or -1 with "" where the
   file is not readable (other systems: always) */
int last_run_boot_now(char *out, size_t size);

/* --- The run's file (last_run.c) ------------------------------------------- */

/* What the heartbeat hands over (diag_host.c): -1 for a figure not known */
typedef struct LastRunBeat {
    unsigned ticks;     /* the Main ticks so far */
    unsigned pipesMade; /* ico_diag_set_pipelines_made */
    const char *note;   /* the activity note, "" none */
    long rssKb, peakKb, availKb, totalKb;
    long floorMb; /* -1 no floor on this system, 0 off */
    /* the system's split after the free figure (mem_breakdown.h
       mem_breakdown_last_run_text: "file cache 2104, anon 3012, ..."; ""
       none) */
    char memText[112];
} LastRunBeat;

/* Reads the previous run's file beside activityPath (each line through
   log, without "ico_pc: "), renames it to last-run-previous.txt
   (last_run_keep_previous), then writes this run's as last-run.txt.new
   (synced) and renames that to last-run.txt.  No last-run.txt: a
   last-run-previous.txt is kept (a start that ended between the two
   renames).  Again later: the file is opened again. */
void last_run_begin(const char *activityPath, const char *version, void (*log)(const char *line));
/* last_run_begin's first step: cur renamed over prev, the folder synced
   (host_fs.h ico_rename_replace): 0, or -1 (nothing moved) */
int last_run_keep_previous(const char *cur, const char *prev);
/* The heartbeat's figures: the file rewritten, not synced */
void last_run_beat(const LastRunBeat *b);
/* Phase changes (written and synced; Android's summary): a step line, a
   self-test on or off, the start-up set's count, a present, a milestone */
void last_run_step(const char *step);
void last_run_selftest(int on);
void last_run_set_pipelines(unsigned done, unsigned total);
/* The self-test now running inside the start's self-test phase (the
   renderer's hook, rd.h rd_set_selftest_fn: "the shadow count", ...): the
   phase's words name it ("a self-test: the shadow count (since 4.1 s)"),
   written and synced as any phase change; outside that phase (a renderer
   switch in play) or NULL: nothing */
void last_run_selftest_name(const char *name);
/* A start-up check a display change runs in play, before it runs
   (rd.h rd_set_late_check_fn): the phase stays and names it ("play: stage 1,
   Main tick 4 (since 14.2 s); the last step: the start-up check a1x, run at
   a display change").  A change's
   first name is written and synced as "the start-up checks of a display
   change, from a1x on", then each name is written as it comes; NULL: over,
   taken out again, synced */
void last_run_late_check(const char *name);
/* The start-up set over with made of its total made (diag_host.h
   ico_diag_set_pipelines_over): a set still open is closed with that
   count, in the words "start-up set 51 made of 684, the rest on first use"
   when made is below the total (written and synced); a set its last
   progress call closed is left as it is */
void last_run_set_pipelines_over(unsigned made);
/* 1 when this present moved the run to the first picture (once a run;
   without the file too) */
int last_run_present(void);
/* A stage milestone (trace_host.c, on the game's Main thread): play at
   that stage.  Once a thread serves (last_run_serve) the write and its
   sync are left to it; before that (or with no watchdog thread) written
   and synced here as any phase change */
void last_run_milestone(const char *milestone);
/* The serving thread's poll (diag_host.c's watchdog, every 250 ms; the
   first call makes it the server): a milestone's write and sync if one is
   pending.  The ms they took, or -1 when nothing was pending (or no
   file) */
double last_run_serve(void);
/* 1 while a milestone's write waits for the serving thread */
int last_run_pending(void);
/* a served write this long or longer is logged (diag_host.c: "ico_pc:
   last-run: a stage change's record took ...") */
#define LAST_RUN_SLOW_SERVE_MS 100.0
/* in front (0) or in the background (1) */
void last_run_background(int background);
/* an onTrimMemory level and its name */
void last_run_trim(int level, const char *name);
/* The GPU's reset count (Android's sampler): the start's (why: NULL when
   readable, else why not), then each sample's */
void last_run_set_gpu_resets_start(int32_t start, const char *why);
void last_run_set_gpu_resets(int32_t now);
/* the kernel GPU driver's reset count as last sampled, below 0 not read */
int32_t last_run_gpu_resets_now(void);
/* the activity note (diag_host.c ico_diag_set_activity, "" cleared):
   copied only, written with the next write */
void last_run_set_note(const char *note);
/* the driver's GPU memory for this process, as the sampler words it */
void last_run_set_gpu_memory(const char *text);
/* the text last set (mem_watch.c's lines) */
const char *last_run_gpu_memory_text(void);
/* the system's summary hook (Android 11+, android/last_run_android.c),
   called by last_run_beat's thread with the summary kept since its last
   call, if a phase change kept one */
void last_run_set_summary_hook(void (*fn)(const char *summary));
/* Ends: written and synced.  last_run_end_crash: async-signal-safe (the
   crash handler; code a signal, or on Windows the exception's code) */
void last_run_end_clean(void);
void last_run_end_words(const char *words);
void last_run_end_crash(unsigned long code);
/* The end slot set to words (cut to the slot), written and synced:
   async-signal-safe (end_watch.h: a signal whose default ends the run,
   an exit() outside the game's own ends).  The next start reads the words
   as they are ("ended by SIGPIPE ...", "exit(1) outside ..."). */
void last_run_end_async(const char *words);
/* 1 when this run's end is already written (anything but "running": a
   clean end, a crash, a loss, a hang, the watchdog, an end by words).
   Reads only; async-signal-safe. */
int last_run_end_written(void);
/* last_run_end_async, unless an end is already written: the first end
   stands (the watchdog's or a hang's end, then a signal while its box is
   open, must not read as an end without a cause at the next start).
   overClean 1 (end_watch.h's exit marker): a "clean" written so far, by an
   end-of-run step on the way out of an exit() the game did not call, is
   written over as before; every other end stands.  1 written, 0 the
   earlier end left as it is.  Async-signal-safe. */
int last_run_end_async_first(const char *words, int overClean);
/* The AppImage's files unreadable at the exit (exit_bus.h, the crash
   handler): when the end written so far is exactly "clean" (the window's
   close wrote it, after every end-of-run step that saves), the end becomes
   LAST_RUN_END_UNREADABLE_WORDS (written and synced): 1; anything else
   ("clean, after: ...", no end, no file) is left for the crash's end: 0.
   Async-signal-safe. */
int last_run_end_unreadable(void);
/* 1 when the end written so far is exactly "clean" (the window's close):
   the crash handler's question before it claims the end.  Reads only;
   async-signal-safe. */
int last_run_end_is_clean(void);
/* the file's path ("" before last_run_begin) */
const char *last_run_path(void);
/* Issue 215 (set_size.h): the start-up set's size decision in short words
   ("start-up set sized by the memory fall: VU left to first use (14.3 MB a
   pipeline)", "" none),
   after the phase's own words in every phase from then on */
void last_run_set_size_words(const char *words);
/* the lowest free memory the beats read, MB (-1 none yet) */
long last_run_lowest_mb(void);
/* Issue 217: the skin check's counts (last_run_skin.h), read through fn at
   every write (any thread: fn reads relaxed atomics only; NULL none): their
   words in the pipelines slot ("...; the skin check: 35 checks, 0 box checks
   drawn, ...; the last pipeline note: ..."), their short form in the
   system's summary, made again by the beat that sees it change */
void last_run_set_skin_source(void (*fn)(LastRunSkin *out));
/* the skin check's words now (through the source; "" without one, or with
   the check off): the report's summary (report.c) */
void last_run_skin_now(char *out, size_t size);

#endif
