/*
 * port/diagnose/dg_system.h
 *
 * The system facts the diagnostic program reads in its own process
 * (docs/port/DIAGNOSE.md, "What it examines"): files under /proc, /sys,
 * /etc and /dev, the environment, the process's groups.  Nothing here calls
 * a driver or a window system's library (those are the probes in their
 * children), so nothing here can hang or end the program.
 */
#ifndef ICO_DIAGNOSE_DG_SYSTEM_H
#define ICO_DIAGNOSE_DG_SYSTEM_H

#include "dg_report.h"
#include "gpu_access_linux.h"

/* what the summary needs of them */
typedef struct DgSysFacts {
    IcoGpuAccessFacts access; /* gpu_access_linux's reading, the game's own */
    char renderDriver[32];    /* the kernel driver behind renderD128 by /sys ("" unknown) */
    int virgl;                /* the virtio GPU's VIRTIO_GPU_F_VIRGL by /sys: 1, 0, -1 unknown */
    int wsl;                  /* Windows' Linux (the test machines; the words only) */
    int videoAsked;           /* SDL_VIDEODRIVER or SDL_VIDEO_DRIVER set */
} DgSysFacts;

/* The system: kernel, distribution, C library, processor, memory, uptime,
   ChromeOS's marks, the packages' versions, the Vulkan and EGL driver
   files, the environment's display and driver settings */
void dg_system_write(DgReport *r, DgSysFacts *f);

/* The graphics device's access as the game reads it (its two log lines),
   /dev/dri's entries with their owners and modes, their drivers in /sys,
   the virtual GPU's features, and the session's sockets */
void dg_access_write(DgReport *r, DgSysFacts *f);

/* "0.12.7 x86-64, glibc 2.41, Debian GNU/Linux 13 (trixie)" for the
   terminal's first line */
void dg_system_brief(char *out, size_t size);

#endif /* ICO_DIAGNOSE_DG_SYSTEM_H */
