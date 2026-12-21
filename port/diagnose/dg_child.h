/*
 * port/diagnose/dg_child.h
 *
 * One probe of the diagnostic program in a child process of its own, with a
 * time limit (docs/port/DIAGNOSE.md).
 *
 * A probe that can crash, hang or end its process (a graphics driver, the
 * window system's library, SDL's video start-up) never runs in the parent:
 * the parent starts a child, reads what it writes (its standard output and
 * error on one pipe, so the lines keep their order), applies the time limit
 * of the stage the child says it is in, and records how it ended.  One bad
 * driver cannot stop the rest of the checks.
 *
 * The child's lines that start with "@@" are its protocol:
 *   @@stage <name> <seconds>   a stage begins; its limit counts from now
 *   @@ <key> <value>           a result (the value runs to the line's end)
 * Every other line is the child's own text (the port's log lines, a driver's
 * words), kept for the report.
 *
 * At the limit the child's process group gets SIGTERM, then SIGKILL after
 * the grace; a child the kernel does not let go of even then (stuck inside a
 * driver's call) is left behind and said so, and the parent goes on.
 *
 * Linux only (fork, execve, poll); the pure parts (the line parser and the
 * end's words) build everywhere.
 */
#ifndef ICO_DIAGNOSE_DG_CHILD_H
#define ICO_DIAGNOSE_DG_CHILD_H

#include <stddef.h>

#define DG_MAX_KV 128
#define DG_KEY_MAX 40
#define DG_VAL_MAX 480

typedef enum DgEnd {
    DG_END_NOT_RUN = 0, /* not started (notRun says why) */
    DG_END_EXIT,        /* it ended by itself with a status */
    DG_END_SIGNAL,      /* a signal ended it (not the parent's) */
    DG_END_LIMIT,       /* the parent ended it at its stage's limit */
    DG_END_STUCK,       /* still there after SIGKILL: left behind */
} DgEnd;

typedef struct DgKv {
    char key[DG_KEY_MAX];
    char val[DG_VAL_MAX];
} DgKv;

typedef struct DgChildSpec {
    char *const *argv;    /* argv[0]: the program's path */
    char *const *envSet;  /* "NAME=VALUE" set in the child, NULL-ended; NULL: none */
    char *const *envDrop; /* names removed in the child, NULL-ended; NULL: none */
    double firstLimitS;   /* the limit before the child names a stage */
    double graceS;        /* from SIGTERM to SIGKILL at the limit (0: 2 s) */
    double stuckS;        /* how long SIGKILL is waited for (0: 5 s) */
    /* every line as it comes (protocol lines too), for the progress; NULL */
    void (*onLine)(void *ctx, const char *line);
    void *ctx;
    size_t keepBytes; /* the child's own text kept (0: 256 KiB) */
} DgChildSpec;

typedef struct DgChildResult {
    DgEnd end;
    int status;     /* DG_END_EXIT */
    int sig;        /* DG_END_SIGNAL; DG_END_LIMIT: the signal that ended it */
    int killed;     /* DG_END_LIMIT: SIGTERM was not enough (SIGKILL sent) */
    double secs;    /* from the start to the end */
    char stage[48]; /* the last stage named ("" none) */
    double stageLimitS;
    double stageSecs; /* time in the last stage at the end */
    char lastLine[320];
    char notRun[160];
    char *text; /* the child's own lines ("" none), NUL-ended */
    size_t textLen;
    size_t dropped; /* bytes of its text not kept (from the middle) */
    int nkv;
    DgKv kv[DG_MAX_KV];
} DgChildResult;

/* The child running now (its process id, 0 none), for a signal handler of
   the parent that ends it with the parent (the child has a process group of
   its own, so a terminal's Ctrl-C does not reach it). */
extern volatile long dg_child_pid;

/* Runs the child to its end (or its limit).  0 when it ran (whatever its
   end), -1 when it could not be started (out->end DG_END_NOT_RUN). */
int dg_child_run(const DgChildSpec *spec, DgChildResult *out);
void dg_child_free(DgChildResult *r);

/* The variable every child that may load Mesa is started with, so that no
   process of the check writes a shader cache outside the check's own work
   folder: "MESA_SHADER_CACHE_DIR=<cacheDir>", or, with no folder (NULL or
   ""; the progress window, which outlives the folder), no cache at all:
   "MESA_SHADER_CACHE_DISABLE=true".  out; its length. */
size_t dg_child_cache_var(const char *cacheDir, char *out, size_t size);

/* The last value given for key, NULL when none */
const char *dg_child_get(const DgChildResult *r, const char *key);

/* --- the pure part (tested) ------------------------------------------- */

/* A line of the protocol: 1 a stage (a: its name, *secs its limit), 2 a
   result (a: its key, b: its value), 0 not a protocol line. */
int dg_child_parse_line(const char *line, char *a, size_t an, char *b, size_t bn, double *secs);

/* "ended by itself with status 0 after 2.3 s", "ended by SIGPIPE (a write
   to ...) after 0.1 s, in its stage \"video\"", "did not end in its stage
   \"renderer\"'s 90 s limit: ended by the check (SIGTERM) after 91.0 s",
   ... with the last line when the end was not status 0.  Returns the
   length. */
size_t dg_child_end_words(const DgChildResult *r, char *out, size_t size);

/* "SIGPIPE (a write to a pipe or socket whose other end is closed, such as
   the display server's connection)"; "signal N" for one not named */
/* the signal's short name ("SIGSEGV", or "signal 40") */
const char *dg_signal_name(int sig);
const char *dg_signal_words(int sig);

#endif /* ICO_DIAGNOSE_DG_CHILD_H */
