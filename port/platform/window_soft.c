/*
 * port/platform/window_soft.c: see window_soft.h.
 */
#include "window_soft.h"

#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "gpu_access_linux.h"
#include "gpu_fix_linux.h"
#include "popup.h"
#include "rhi_start_note.h"
#include "soft_notice.h"
#include "strings.h"

int window_soft_case(const struct IcoGpuAccessFacts *facts)
{
    if (facts == NULL) {
        return UI_SOFT_GENERIC;
    }
    switch (facts->kase) {
    case ICO_GPU_ACCESS_NO_NODE:
        return UI_SOFT_NO_NODE;
    case ICO_GPU_ACCESS_NO_GROUP:
        return UI_SOFT_NO_GROUP;
    case ICO_GPU_ACCESS_NOT_LIVE:
        return UI_SOFT_NOT_LIVE;
    case ICO_GPU_ACCESS_DENIED:
    case ICO_GPU_ACCESS_OPENABLE:
    case ICO_GPU_ACCESS_GROUPS_UNREAD: /* no usermod line on a guess */
        return UI_SOFT_UNKNOWN;
    default:
        return UI_SOFT_GENERIC;
    }
}

static const char *caseWords(int c)
{
    switch (c) {
    case UI_SOFT_NO_NODE:
        return "ChromeOS gives Linux no graphics device (the flag and a restart of the Chromebook)";
    case UI_SOFT_NO_GROUP:
        return "the graphics device's group is not the user's (the usermod line, then Shut down "
               "Linux)";
    case UI_SOFT_NOT_LIVE:
        return "the group was added and Linux not started again since (Shut down Linux)";
    case UI_SOFT_UNKNOWN:
        return "the graphics device is there and still the processor draws (cause not known: "
               "send the log)";
    default:
        return "no graphics driver in use (the generic words)";
    }
}

void window_soft_start(const char *backend)
{
    static int s_shown;
    char body[400];

    if (!rhi_soft_device()) {
        return;
    }
    const IcoGpuAccessFacts *f = ico_gpu_access_current();
    const int c = window_soft_case(f);
    fprintf(stderr,
            "window: %s draws every picture with the processor (%s, a software renderer: no "
            "graphics chip in use; the game will be very slow); the cause on this system: %s%s\n",
            backend != NULL ? backend : "the renderer", rhi_soft_device_name(), caseWords(c),
            s_shown ? "; the notice was shown at an earlier start of this run" : "; notice shown");
    if (s_shown) {
        return;
    }
    s_shown = 1;
    ui_soft_notice_body((UiSoftCase)c, f != NULL ? f->nodeGroup : NULL, body, sizeof body);
    (void)ui_popup_push_held(ui_soft_notice_title(), body, UI_SOFT_NOTICE_SECONDS);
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
    snprintf(buf, n, "%s%s%s", rhi_soft_device() ? ", drawn by the processor" : "",
             access[0] != '\0' ? ", graphics device access: " : "", access);
    return buf;
}

#if ICO_GPU_ACCESS_BUILD
/* the box's buttons' ids */
enum { FIX_BUTTON_NOT_NOW = 0, FIX_BUTTON_RUN = 1 };

void window_soft_offer_fix(void)
{
    const IcoGpuAccessFacts *f = ico_gpu_access_current();
    IcoGpuFixPlan plan;
    char text[1024], err[160];
    int pressed = FIX_BUTTON_NOT_NOW, status = -1;

    if (f == NULL || !f->cros || f->kase != ICO_GPU_ACCESS_NO_GROUP) {
        return; /* nothing to offer: no line, the start goes on as before */
    }
    ico_gpu_fix_plan(f, "/", NULL, &plan);
    fprintf(stderr, "ico_pc: graphics device fix: %s; the command: %s; sudo -n true: %s%d%s%s%s\n",
            ico_gpu_fix_offer_name(plan.offer), plan.shown[0] != '\0' ? plan.shown : "none",
            plan.probeStatus < 0 ? "not run or not started (" : "status ", plan.probeStatus,
            plan.probeStatus < 0 ? ")" : "", plan.probeErr[0] != '\0' ? "; its words: " : "",
            plan.probeErr);
    if (plan.offer != ICO_GPU_FIX_OFFER) {
        return; /* the notice gives the Terminal step, as before */
    }
    const SDL_MessageBoxButtonData buttons[2] = {
        {SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT | SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT,
         FIX_BUTTON_NOT_NOW, ui_str(UI_STR_MT_NO)},
        {0, FIX_BUTTON_RUN, ui_str(UI_STR_MT_YES)}};
    SDL_MessageBoxData d;

    snprintf(text, sizeof text, ui_str(UI_STR_GPU_FIX_ASK), plan.shown);
    SDL_zero(d);
    d.flags = SDL_MESSAGEBOX_WARNING;
    d.title = ui_soft_notice_title();
    d.message = text;
    d.numbuttons = 2;
    d.buttons = buttons;
    if (!SDL_ShowMessageBox(&d, &pressed)) {
        fprintf(stderr,
                "ico_pc: graphics device fix: the box could not be shown (%s); nothing run\n",
                SDL_GetError());
        return;
    }
    /* the gate: only the button that names the command runs it */
    const IcoGpuFixResult r =
        ico_gpu_fix_apply(&plan, pressed == FIX_BUTTON_RUN ? 1 : 0, NULL, &status, err, sizeof err);
    if (r == ICO_GPU_FIX_NOT_CONFIRMED) {
        fprintf(stderr, "ico_pc: graphics device fix: %s (the player chose No)\n",
                ico_gpu_fix_result_name(r));
    } else {
        fprintf(stderr, "ico_pc: graphics device fix: %s (status %d%s%s)\n",
                ico_gpu_fix_result_name(r), status, err[0] != '\0' ? "; its words: " : "", err);
    }
    if (r == ICO_GPU_FIX_NOT_CONFIRMED) {
        return;
    }
    if (r == ICO_GPU_FIX_DONE) {
        ico_gpu_access_reread("after the graphics device fix");
        snprintf(text, sizeof text, "%s", ui_str(UI_STR_SOFT_NOT_LIVE));
    } else {
        ui_soft_notice_body(UI_SOFT_NO_GROUP, plan.group, text, sizeof text);
    }
    if (!SDL_ShowSimpleMessageBox(r == ICO_GPU_FIX_DONE ? SDL_MESSAGEBOX_INFORMATION
                                                        : SDL_MESSAGEBOX_WARNING,
                                  ui_soft_notice_title(), text, NULL)) {
        fprintf(stderr, "ico_pc: graphics device fix: the answer's box could not be shown (%s)\n",
                SDL_GetError());
    }
}
#endif
