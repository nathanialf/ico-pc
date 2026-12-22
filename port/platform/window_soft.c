/*
 * port/platform/window_soft.c: see window_soft.h.
 */
#include "window_soft.h"

#include <stdio.h>
#include <string.h>

#include "card_route_host.h"
#include "gpu_access_linux.h"
#include "popup.h"
#include "rhi.h"
#include "rhi_start_note.h"
#include "soft_notice.h"

int window_soft_case(const struct IcoGpuAccessFacts *facts, int byHand)
{
    if (facts == NULL) {
        return UI_SOFT_GENERIC;
    }
    if (byHand != CARD_ROUTE_HAND_NO) { /* the player's own step, whatever keeps the node closed */
        return byHand == CARD_ROUTE_HAND_ALONE   ? UI_SOFT_CHOSEN
               : byHand == CARD_ROUTE_HAND_OTHER ? UI_SOFT_CHOSEN_OTHER
               : byHand == CARD_ROUTE_HAND_SOFT  ? UI_SOFT_CHOSEN_SOFT
                                                 : UI_SOFT_NOW_AUTO;
    }
    switch (facts->kase) {
    case ICO_GPU_ACCESS_NO_NODE:
        return UI_SOFT_NO_NODE;
    case ICO_GPU_ACCESS_NO_GROUP:
    /* the group in the group file and not yet this process's: the same
       words, the game's own way (card_route.h) having been tried as well */
    case ICO_GPU_ACCESS_NOT_LIVE:
        return UI_SOFT_NO_GROUP;
    case ICO_GPU_ACCESS_DENIED:
    case ICO_GPU_ACCESS_OPENABLE:
    case ICO_GPU_ACCESS_GROUPS_UNREAD: /* no cause named on a guess */
        return UI_SOFT_UNKNOWN;
    default:
        return UI_SOFT_GENERIC;
    }
}

static const char *caseWords(int c)
{
    switch (c) {
    case UI_SOFT_NO_NODE:
        return "ChromeOS gives Linux no graphics device (the flag, then the Chromebook off and "
               "on)";
    case UI_SOFT_NO_GROUP:
        return "the graphics device is there, its render node is another group's and the "
               "game's own way to it was not in use (no step for the player: send the log)";
    case UI_SOFT_CHOSEN:
        return "the graphics device is there and the game's own way to it was not tried, for "
               "the Graphics API chosen by hand (Automatic, then the game started again)";
    case UI_SOFT_CHOSEN_OTHER:
        return "the graphics device is there and the game's own way to it did not serve with the "
               "Graphics API chosen by hand, the only one tried (Automatic, then the game started "
               "again)";
    case UI_SOFT_CHOSEN_SOFT:
        return "the processor draws with the Graphics API chosen by hand (Automatic, then the "
               "game started again)";
    case UI_SOFT_NOW_AUTO:
        return "the Graphics API was chosen by hand and is Automatic now (the game started "
               "again)";
    case UI_SOFT_UNKNOWN:
        return "the graphics device is there and still the processor draws (cause not known: "
               "send the log)";
    default:
        return "no graphics driver in use (the generic words)";
    }
}

/* the notice for the cause found on this system, held */
static int noticePush(int c)
{
    char body[400];

    ui_soft_notice_body((UiSoftCase)c, body, sizeof body);
    return ui_popup_push_held(ui_soft_notice_title(), body, UI_SOFT_NOTICE_SECONDS);
}

void window_soft_again(void)
{
    if (!rhi_soft_device()) {
        return;
    }
    const IcoGpuAccessFacts *f = ico_gpu_access_current();
    const int c = window_soft_case(f, card_route_by_hand());
    if (ui_popup_has_title(ui_soft_notice_title())) {
        fprintf(stderr, "window: the processor's notice asked for again while it is up (%s)\n",
                caseWords(c));
        return;
    }
    const int rc = noticePush(c);
    fprintf(stderr, "window: the processor's notice asked for again from Options: %s (%s)\n",
            rc == 0 ? "shown" : "not shown, the popups' queue is full", caseWords(c));
}

void window_soft_start(const char *backend)
{
    static int s_shown;

    /* ChromeOS's Linux: the route's line with the renderer that came up */
    card_route_renderer_up(backend, rhi_adapter_name());
    if (!rhi_soft_device()) {
        return;
    }
    const IcoGpuAccessFacts *f = ico_gpu_access_current();
    const int c = window_soft_case(f, card_route_by_hand());
    fprintf(stderr,
            "window: %s draws every picture with the processor (%s, a software renderer: no "
            "graphics chip in use; the game will be very slow); the cause on this system: %s%s\n",
            backend != NULL ? backend : "the renderer", rhi_soft_device_name(), caseWords(c),
            s_shown ? "; the notice was shown at an earlier start of this run" : "; notice shown");
    if (s_shown) {
        return;
    }
    s_shown = 1;
    (void)noticePush(c);
}

const char *window_soft_summary(char *buf, size_t n)
{
    char access[256] = "";
    const IcoGpuAccessFacts *f = ico_gpu_access_current();

    if (n == 0) {
        return buf;
    }
#if ICO_GPU_ACCESS_BUILD
    if (f != NULL) {
        ico_gpu_access_summary(f, access, sizeof access);
    }
#else
    (void)f;
#endif
    char route[224];

    snprintf(buf, n, "%s%s%s%s", rhi_soft_device() ? ", drawn by the processor" : "",
             access[0] != '\0' ? ", graphics device access: " : "", access,
             card_route_words(route, sizeof route));
    return buf;
}
