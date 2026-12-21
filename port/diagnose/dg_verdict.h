/*
 * port/diagnose/dg_verdict.h
 *
 * The report's summary in plain words, decided from what the checks found
 * (docs/port/DIAGNOSE.md, "The summary").  Pure: the facts in, the text
 * out; tested over fake results.
 *
 * What it says:
 *   - which window system and graphics API the game should use here: the
 *     working one on a graphics chip with the quickest measured drawing,
 *     else the quickest working one drawn by the processor;
 *   - whether a graphics chip is reachable, and by which route;
 *   - when it is not, the one cause found, in this order: no graphics
 *     device node; a node that does not open (its group not the user's;
 *     the group given but Linux not started again since; refused for
 *     another reason); a node that opens but whose driver is not used (the
 *     virtual GPU offers no 3D, or the driver's own words); the window
 *     system failing (which one, how);
 *   - before any of those, when no window opened and the session's window
 *     system does not answer (DISPLAY's socket refuses or is missing, or
 *     the Wayland socket takes a connection and the compositor stays
 *     silent): that, with how long Linux has been up.  Seen in issue 243's
 *     report: a Chromebook's Linux up for 40 hours in which X11 had worked
 *     two days before.  On ChromeOS the cause is named as ChromeOS's window
 *     service for Linux apps, with what is known of it from ChromeOS's
 *     source (dg_verdict.c cause_stalled has the sources): it stops
 *     answering when Chrome is restarted while Linux keeps running, and
 *     comes back when the Chromebook is turned off and on again.  Nothing
 *     done inside Linux is named, and nothing is said to have been tried.
 *     The state of the bridge inside Linux (sommelier) is named with it
 *     when known: its service failed, its process stopped, running but
 *     silent, running with no services, no such services, no process.
 *     Elsewhere the step to try first is to log out and in, or restart;
 *     that it cures it is not proven, and the words say "try";
 *   - each window system's and each graphics API's result in one table.
 */
#ifndef ICO_DIAGNOSE_DG_VERDICT_H
#define ICO_DIAGNOSE_DG_VERDICT_H

#include <stddef.h>

enum { DG_VIDEO_X11 = 0, DG_VIDEO_WAYLAND, DG_VIDEOS };

enum { DG_API_VULKAN = 0, DG_API_OPENGL, DG_API_OPENGLES, DG_APIS };

/* how far one combination got, in order */
typedef enum DgStep {
    DG_STEP_NONE = 0,  /* not run, or ended before the video start */
    DG_STEP_VIDEO,     /* SDL's video started on the driver */
    DG_STEP_WINDOW,    /* the window made */
    DG_STEP_DEVICE,    /* the graphics API's device (and its swapchain or context) made */
    DG_STEP_PRESENTED, /* pictures presented */
    DG_STEP_RENDERER,  /* the game's renderer made (its shaders) */
    DG_STEP_MEASURED,  /* the draw test ran */
} DgStep;

typedef struct DgCombo {
    int ran;        /* the child ran */
    DgStep reached; /* the last step it finished */
    char
        failWords[320]; /* how it failed, when it did ("" none): the child's own words or its end */
    int endSig;         /* the signal that ended it, 0 none */
    int endLimit;       /* it was ended at its limit */
    int software; /* the device draws with the processor (1), a graphics chip (0), unknown (-1) */
    char device[160]; /* the device's name ("" unknown) */
    double texaNs;    /* the rate card's textured fragment, ns (0 not measured) */
    double shadeNs;   /* its shaded fragment, ns (0 not measured) */
    double presentMs; /* an empty picture's time, median, ms (0 not measured) */
    double rcTotalMs; /* the rate card's wall time in all, ms (0 not measured): the same
                         work on every API, so a coarse check of the timer's figures */
    int timerSuspect; /* set by dg_verdict_check_timers: its timer's figures disagree with
                         its wall time against another processor-drawn combination */
} DgCombo;

/* a session socket (DISPLAY's, WAYLAND_DISPLAY's) as dg_system.c found it */
enum {
    DG_SOCK_UNKNOWN = 0, /* not set, a network display, or not checked */
    DG_SOCK_ANSWERS,     /* it took a connection */
    DG_SOCK_DEAD,        /* named by the session, but refusing or missing */
};

/* the X server's and the Wayland compositor's own probes (dg_probe_sys.c) */
enum {
    DG_ANSWER_UNKNOWN = 0, /* not run, or ended before its connection */
    DG_ANSWER_YES,         /* connected and answered */
    DG_ANSWER_NO,          /* no connection */
    DG_ANSWER_SILENT,      /* connecting or waiting for its answer at the stage's limit */
};

/* ChromeOS's window bridge for Linux (sommelier): its two systemd user
   units as "systemctl --user show" gave them (dg_main.c asks in a child) */
enum { DG_BRIDGE_WL = 0, DG_BRIDGE_X, DG_BRIDGE_UNITS };

typedef struct DgUnit {
    int asked;       /* systemctl answered for the unit */
    int loaded;      /* LoadState=loaded: the unit exists */
    char active[20]; /* ActiveState: active, inactive, failed, activating... */
    char sub[20];    /* SubState: running, dead, failed, auto-restart... */
    char result[24]; /* Result: success, exit-code, signal, timeout... */
    int restarts;    /* NRestarts (-1 not given) */
} DgUnit;

/* "sommelier@0.service", "sommelier-x@0.service" */
const char *dg_bridge_unit_name(int which);
/* systemctl show's "Key=Value" lines into u (asked set when a known key
   was among them) */
void dg_unit_parse(const char *text, DgUnit *u);

typedef struct DgFacts {
    int cros;       /* ChromeOS's Linux environment */
    int crosNew;    /* its newer kind (no container) */
    int linuxVm;    /* other virtual machines (WSL), for the words only */
    int driDir;     /* /dev/dri exists */
    int nodeExists; /* a render node (renderD128) exists */
    int nodeOpens;  /* it opened for reading and writing */
    int openErr;    /* the open's errno when not */
    int holds;      /* the process holds the node's group */
    int holdsKnown;
    int listed; /* the group database lists the user in it */
    char nodeGroup[64];
    unsigned nodeMode;     /* the node's permission bits (0 not read) */
    char drmDriver[32];    /* the kernel driver behind the node ("" unknown) */
    int virgl;             /* the virtual GPU offers virgl (OpenGL): 1, 0, -1 unknown */
    int venus;             /* it offers Venus (Vulkan): 1, 0, -1 unknown */
    char driverWords[320]; /* the first words of a graphics driver that refused ("" none) */
    int videoAsked;        /* SDL_VIDEODRIVER or SDL_VIDEO_DRIVER set */
    int xSocket;           /* DISPLAY's socket: DG_SOCK_* */
    int wlSocket;          /* WAYLAND_DISPLAY's socket: DG_SOCK_* */
    int xAnswer;           /* the X server's probe: DG_ANSWER_* */
    int wlAnswer;          /* the Wayland compositor's probe: DG_ANSWER_* */
    double upS;            /* how long Linux has been up, seconds (0 not read) */
    /* ChromeOS's window bridge (read on ChromeOS only) */
    int bridgeFiles; /* its units' template files are installed */
    DgUnit bridge[DG_BRIDGE_UNITS];
    int bridgeProcs;     /* sommelier processes found in /proc (-1 not looked for) */
    int bridgeProcsHeld; /* those stopped (T) or zombies (Z) */
    /* a window bridge of the check's own (dg_main.c bridge_own; win_bridge.h's
       WbPrivate: 0 not tried, 1 sommelier not installed, 2 it did not start,
       3 ChromeOS gave it no answer, 4 its connection was closed, 5 it answers) */
    int bridgeOwn;
    int bridgeOwnVideo; /* the window system started through it: 1, 0, -1 not tried */
    int bridgeOwnUsed;  /* the session's socket gave no answer and it did: the Wayland
                           rows went through it, as the game plays through its own */
    DgCombo combo[DG_VIDEOS][DG_APIS];
} DgFacts;

/* how far the progress window's helper got, by its marks (dg_probe.h) */
enum {
    DG_WINDOW_MARK_UNKNOWN = -1, /* no marks file (no work folder) */
    DG_WINDOW_MARK_NONE = 0,     /* its window system's start has not returned */
    DG_WINDOW_MARK_VIDEO,        /* the window system started */
    DG_WINDOW_MARK_WINDOW,       /* its window made */
    DG_WINDOW_MARK_SHOWN,        /* its first picture presented */
};

typedef struct DgWindowFacts {
    int started;     /* the helper's process was started */
    int alive;       /* it is still running at the check's end */
    int mark;        /* DG_WINDOW_MARK_* */
    char driver[24]; /* the video driver it started on ("" unknown) */
    int exitStatus;  /* not alive: its status (-1: a signal ended it) */
    int sig;         /* the signal */
    int ended;       /* alive and never past its window system's start: the check ended it */
} DgWindowFacts;

/* "x11", "wayland"; "vulkan", "opengl", "opengles" (the names SDL and the
   game's settings use) */
const char *dg_video_name(int v);
const char *dg_api_name(int a);
/* "X11", "Wayland"; "Vulkan", "OpenGL", "OpenGL ES" */
const char *dg_video_pretty(int v);
const char *dg_api_pretty(int a);

/* "a graphics chip", "quick", "slow", "very slow" from a combination's
   measures (the classes: docs/port/DIAGNOSE.md) */
/* Marks the processor-drawn combinations whose rate card figures cannot be
   trusted: another one measured a textured or a shaded fragment more than
   five times slower while this one's rate card took more than half its wall
   time (seen: OpenGL ES on llvmpipe reading 1.5 ns textured where OpenGL and
   Vulkan read 43 to 44 ns on the same processor, its rate card 5.1 s against
   5.6 s; under a 0.45 core quota 74 ns textured against 195 to 197, but
   0.16 ns shaded against 8.7 to 21, its rate card 14.0 s against 7.7 and
   12.5 s).
   Their figures stay in the table; they rank after the trusted ones. */
void dg_verdict_check_timers(DgFacts *f);
const char *dg_speed_class(const DgCombo *c);

/* The best working combination: *video, *api; 1 on a graphics chip, 0
   drawn by the processor, -1 none works.  A chip before the processor; then
   the first in the game's own order (Vulkan, OpenGL, OpenGL ES; on ChromeOS
   Wayland before X11, elsewhere X11 first) among those whose measured cost
   is within 10 % of the lowest, so a measurement's spread from one run to
   the next does not change the answer */
int dg_verdict_pick(const DgFacts *f, int *video, int *api);

/* The summary's text (several lines, '\n'-ended) into out; its length */
size_t dg_verdict_text(const DgFacts *f, char *out, size_t size);

/* 1 when no window opened on any window system and the session's window
   system does not answer: DISPLAY's socket named but refusing or missing,
   or the Wayland socket answering while the compositor stayed silent (its
   probe, or a combination that never got past the window system's start by
   its limit).  The summary then names the step to try first. */
int dg_verdict_session_stalled(const DgFacts *f);

/* "about 40 h 6 min", "about 12 min", "45 s" from seconds ("" for none or
   less than one): to the nearest minute from one minute on, and "about"
   says it is rounded */
size_t dg_uptime_words(double seconds, char *out, size_t size);

/* The summary's "Progress window:" words from what is known of the helper:
   "shown (on Wayland)" only when its first picture was presented; a helper
   merely running is never called open. */
size_t dg_window_words(const DgWindowFacts *w, char *out, size_t size);

/* One line for a combination in the table: "works on a graphics chip
   (NVIDIA ...), quick: textured 0.4 ns, empty picture 0.9 ms" / "fails at
   the window: ..." */
size_t dg_combo_words(const DgCombo *c, char *out, size_t size);

#endif /* ICO_DIAGNOSE_DG_VERDICT_H */
