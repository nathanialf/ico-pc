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
    DgCombo combo[DG_VIDEOS][DG_APIS];
} DgFacts;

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
   drawn by the processor, -1 none works */
int dg_verdict_pick(const DgFacts *f, int *video, int *api);

/* The summary's text (several lines, '\n'-ended) into out; its length */
size_t dg_verdict_text(const DgFacts *f, char *out, size_t size);

/* One line for a combination in the table: "works on a graphics chip
   (NVIDIA ...), quick: textured 0.4 ns, empty picture 0.9 ms" / "fails at
   the window: ..." */
size_t dg_combo_words(const DgCombo *c, char *out, size_t size);

#endif /* ICO_DIAGNOSE_DG_VERDICT_H */
