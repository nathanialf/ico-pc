/*
 * port/platform/remote_status.h
 *
 * A release candidate's remote: the signals out (docs/port/ANDROID_REMOTE.md).
 * The status, one "key=value" a line, rewritten whole at every change of
 * state and at least once a second: written to a temporary name beside it
 * and renamed over it, so a reader sees the old file or the new one, never
 * half of one; each write's seq is one more than the last.  The results
 * manifest of a bench run, written the same way when the run ends.  The
 * one-line form of the status for the system log (logcat), written at each
 * change of state.  Pure C over stdio (tested by remote_status_test);
 * compiled into the program only with ICO_RC_TOOLS on Android.
 */
#ifndef ICO_PLATFORM_REMOTE_STATUS_H
#define ICO_PLATFORM_REMOTE_STATUS_H

#include <stddef.h>
#include <stdint.h>

#define ICO_REMOTE_STATUS_FILE "status.txt"
#define ICO_REMOTE_MANIFEST_FILE "manifest.txt"
#define ICO_REMOTE_LOG_TAG "IcoRemote"
#define ICO_REMOTE_STATUS_MAX 4096
#define ICO_REMOTE_PATHS 12 /* the rc paths listed at most */
#define ICO_REMOTE_FILES 8  /* the files a manifest names at most */
#define ICO_REMOTE_EVERY_MS 1000.0

typedef struct IcoRemotePath {
    char name[24];   /* "fog-fill", "bench", ... */
    char state[136]; /* "on", "off", "not applicable: ...", "failed: ...", "not yet" */
} IcoRemotePath;

typedef struct IcoRemoteStatus {
    /* the run */
    uint64_t seq; /* set by the writer */
    char version[48], commit[48], run[32];
    double uptime; /* s since the process started */
    /* the game */
    char stage[16]; /* "boot", "opening", "title", "play", "scene", "pause", "movie", "loading",
                       "menu" */
    int stageNo, layout;
    int control;   /* the boy is in play */
    int firstRoom; /* stage_no is the first room's (the European disc's stage 3) */
    int pauseMenu; /* the pause menu is up (not the heartbeat's flag) */
    int scene;     /* a cutscene's layout or a movie */
    int movie;     /* a movie plays */
    uint32_t mainTick, vsync;
    uint64_t pictures; /* records the window drained */
    double fps;        /* pictures presented in the last second */
    double gpuMs;      /* their mean GPU time (< 0 none) */
    /* the phone */
    int thermal;     /* Android's thermal status 0 .. 6, -1 not read */
    double headroom; /* < 0 not read */
    double batteryC; /* < -100 not read */
    char batteryWhy[48];
    /* the rc paths (n of them; "pending" until the first frame) */
    int nPaths;
    IcoRemotePath path[ICO_REMOTE_PATHS];
    /* the bench */
    char bench[16]; /* "idle", "running", "ended", "off" */
    int benchFrame, benchFrames, benchPercent, benchRound, benchRounds;
    char benchPhase[16]; /* "timing", "checking", "ready", "" */
    char benchText[160];
    int benchKept, benchHeld, benchRuns;
    /* every frame kept this process: "<kind>@<stage>#<frame>:<held|run>"
       joined by ',' ("" none) */
    char benchList[400];
    char benchEnded[192];
    /* the pad and the commands */
    int padRemote; /* the remote holds the pad (pad script), 0 live controls */
    /* the touch screen (input_sdl.h IcoRemoteTouchNow): known, the fingers
       down and the remote's of them, the controls shown and acting, the
       layout editor open, what the fingers hold ("look+r2", "none") */
    int touchDevice, touchFingers, touchRemote, touchShown, touchActs, touchEditor;
    char touchHolds[96];
    /* port 0's camera stick the game's last read was given (input.h
       IcoCameraGiven): from 0 none, 1 live, 2 a pad script; the bytes after
       Invert camera X / Y and Mirror, the same before them, the axes turned
       (1 x, 2 y), Mirror, the reads */
    int camFrom;
    unsigned camRx, camRy, camPushedRx, camPushedRy, camTurned;
    int camMirror;
    unsigned long camReads;
    uint32_t cmdSeen; /* the highest id taken from a file */
    int cmdQueued;    /* waiting */
    uint32_t cmdRun;  /* running now (0 none) */
    char cmdRunVerb[16];
    uint32_t cmdLast; /* the last finished */
    char cmdLastVerb[16];
    char cmdLastState[12]; /* "done", "refused", "failed" */
    char cmdLastResult[320];
    int ready;         /* nothing queued or running and no bench: a command is taken at once */
    char load[96];     /* the last state load: "exact slot 4 at tick T", "checkpoint ...", "" */
    uint32_t loadTick; /* the Main tick the last load ended at (0 none) */
    /* the held frames (bench_held.h): the mode ("off", "worst", "at",
       "worst+at"), each stage's worst "<stage>@<tick>#<frame>:<ms>/<own>",
       the moments "<stage>@<tick>[#<frame>]:<state>", the frames held in
       memory and their MB */
    char heldMode[12];
    char heldWorst[400];
    char heldAt[400];
    int heldFrames;
    unsigned heldMb;
    /* Android's renderer switch by a restart (window_gfx_restart.h
       window_gfx_trial_word): "none", "waiting-title", "loading", "opening",
       "waiting-button", "counting" */
    char trial[16];
} IcoRemoteStatus;

/* The text of s (seq as given), "key=value\n" lines; its length (as
   snprintf: cut to cap) */
size_t ico_remote_status_text(const IcoRemoteStatus *s, char *out, size_t cap);
/* 1 when a and b differ in their state: the stage, the screen, control,
   the pause, the scene, the movie, the bench's state, frame and phase, an rc
   path, the commands' ids and states, ready, the load, the held frames'
   mode, lists and count, the touch screen's fingers, controls shown and
   acting and editor; not the counters, the clocks, the rates, the
   temperatures, what the fingers hold or the camera stick */
int ico_remote_status_changed(const IcoRemoteStatus *a, const IcoRemoteStatus *b);
/* the one-line form for logcat: "seq=N stage=S control=0 ... ready=1" */
size_t ico_remote_status_line(const IcoRemoteStatus *s, char *out, size_t cap);

/* text into dir/name through dir/name.tmp and a rename: 0, or -1 with the
   reason in why */
int ico_remote_write_atomic(const char *dir, const char *name, const char *text, size_t len,
                            char *why, size_t n);

/* The manifest of a bench run that ended */
typedef struct IcoRemoteManifest {
    char run[32];
    int benchRun;    /* the run's number this process, 1 .. */
    char where[48];  /* "at the pause", "by a command", ... */
    char ended[192]; /* its stop words and why */
    int frames, framesRun, rows, variants, ran;
    int held;       /* frames held for the next run (the cap left them) */
    char list[400]; /* the kept frames as the status's bench_list */
    int picCompared, picDiffering;
    double seconds;
    int nFiles;
    char file[ICO_REMOTE_FILES][96]; /* paths under the files folder ("logs/bench-....csv") */
} IcoRemoteManifest;

size_t ico_remote_manifest_text(const IcoRemoteManifest *m, char *out, size_t cap);

/* The bench's screen words (rd_bench_run.c's "Measuring the picture: frame
   F of N, P %", "Checking the pictures: frame F of N, round R of M", "...,
   getting ready", "..., why") into the status's fields; 1 when they were
   read */
int ico_remote_bench_words(const char *text, IcoRemoteStatus *s);

#endif /* ICO_PLATFORM_REMOTE_STATUS_H */
