/*
 * port/platform/window_soft.h
 *
 * A start whose graphics device draws with the processor (issue 243: a
 * software renderer, rhi_start_note.h rhi_soft_device): its log line, the
 * notice once a start with the step for the cause found on Linux
 * (gpu_access_linux.h, the words port/ui/soft_notice.h), and the summary
 * line's clause.  The window's host (window_host.c) calls these.
 */
#ifndef ICO_PLATFORM_WINDOW_SOFT_H
#define ICO_PLATFORM_WINDOW_SOFT_H

#include <stddef.h>

/* After the start's renderer came up on backend: when its device draws
   with the processor, one log line naming the device and the cause, and
   the notice (once a run: a later start of the window, such as an
   Android restart, shows none). */
void window_soft_start(const char *backend);

/* The summary's clause after the GPU (", drawn by the processor" when it
   does, ", graphics device access: <the facts' summary>" on Linux; "" with
   neither), into buf; buf is returned. */
const char *window_soft_summary(char *buf, size_t n);

/* The notice's case for the facts (NULL facts: off Linux, the generic
   words): a port/ui/soft_notice.h UiSoftCase. */
struct IcoGpuAccessFacts;
int window_soft_case(const struct IcoGpuAccessFacts *facts);

/* Before the start's window, on ChromeOS's Linux environment when the
   graphics device's group is not the user's (gpu_fix_linux.h): a box that
   offers to run the one command that adds the group, with the command
   shown, run only when its button is pressed, and a second box with the
   answer (Shut down Linux next, or the Terminal step when it failed).
   Nothing anywhere else; every step logged ("ico_pc: graphics device
   fix: ..."). */
#include "gpu_access_linux.h"
#if ICO_GPU_ACCESS_BUILD
void window_soft_offer_fix(void);
#else
static inline void window_soft_offer_fix(void) {}
#endif

#endif /* ICO_PLATFORM_WINDOW_SOFT_H */
