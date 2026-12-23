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

/* The same notice again, for the cause found on this system (Options >
   Graphics > "Why is the game slow?", settings.h
   UiGraphicsHost.softNotice): nothing when the device does not draw with
   the processor or the notice is still up; a log line. */
void window_soft_again(void);

/* After Options > Graphics > Apply and Keep of another renderer: when it still
   draws with the processor and this start never looked for the graphics chip
   (it began on Vulkan, which has no way to it on ChromeOS's Linux), the
   notice that the game looks only when it starts, so the next start tries
   it; once a run, a log line. */
void window_soft_switched(void);

/* The summary's clause after the GPU (", drawn by the processor" when it
   does, ", graphics device access: <the facts' summary>" on Linux; "" with
   neither), into buf; buf is returned. */
const char *window_soft_summary(char *buf, size_t n);

/* The notice's case for the facts (NULL facts: off Linux, the generic
   words) and byHand (a card_route_host.h CardRouteHand: what the Graphics
   API chosen has to do with it, by the setting and the renderer up now): a
   port/ui/soft_notice.h UiSoftCase. */
struct IcoGpuAccessFacts;
int window_soft_case(const struct IcoGpuAccessFacts *facts, int byHand);

#endif /* ICO_PLATFORM_WINDOW_SOFT_H */
