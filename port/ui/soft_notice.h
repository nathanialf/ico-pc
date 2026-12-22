/*
 * port/ui/soft_notice.h
 *
 * The notice at a start whose graphics device draws with the processor (a
 * software renderer: Mesa's llvmpipe, SwiftShader; issue 243), in the
 * player's language: a title and a body with the step for the cause found
 * (port/platform/gpu_access_linux.h, mapped by port/platform/window_soft.c):
 *   UI_SOFT_GENERIC    not ChromeOS's Linux environment: the system draws
 *                      with the processor, no graphics driver is in use,
 *                      the game will be very slow;
 *   UI_SOFT_NO_NODE    ChromeOS does not give Linux the graphics chip, in
 *                      three numbered steps: the
 *                      chrome://flags#crostini-gpu-support flag, Enabled;
 *                      the page's Restart button not to be pressed (it
 *                      does not apply the setting and Linux apps may show
 *                      no window after it, see below); the Chromebook
 *                      turned off and on again, then the game started
 *                      again;
 *   UI_SOFT_NO_GROUP   ChromeOS's Linux has the graphics device and none
 *                      of the game's ways to it worked (the render node is
 *                      another group's and the game's own way through the
 *                      primary node, port/platform/card_route.h, was
 *                      declined or could not be tried): the game will be
 *                      very slow, no setting of the player's fixes it,
 *                      send ico-pc.log to the issues address.  A request
 *                      for a report, not a cure: the game never asks for
 *                      an administrator's command;
 *   UI_SOFT_CHOSEN     ChromeOS's Linux has the graphics device, and the
 *                      game's own way to it was not tried only because the
 *                      Graphics API was chosen by hand (Vulkan has no way
 *                      through the primary node; card_route_host.h
 *                      card_route_by_hand): set Options > Graphics >
 *                      Graphics API to Automatic, then start the game
 *                      again.  The choice itself is left as it is;
 *   UI_SOFT_CHOSEN_OTHER  the same Linux, OpenGL or OpenGL ES chosen by
 *                      hand: the way was tried with that API alone and did
 *                      not serve, and Automatic would try the other one as
 *                      well: the same step;
 *   UI_SOFT_CHOSEN_SOFT  any Linux: the processor draws with the API chosen
 *                      by hand, and Automatic looks for one that uses the
 *                      graphics chip: the same step;
 *   UI_SOFT_NOW_AUTO   any Linux: Automatic is set by now and the renderer
 *                      up is still an earlier choice's: start the game
 *                      again (Apply to Automatic does not look: it starts
 *                      Vulkan, or what Automatic started this run);
 *   UI_SOFT_UNKNOWN    the device is reachable (or refused for another
 *                      reason) and still the processor draws: the cause is
 *                      not known here, send the log.
 * Why the Chromebook off and on, and not the flags page's Restart button:
 * ChromeOS reads the flag only when it starts Linux
 * (CrostiniManager::StartTerminaVm, set_enable_gpu under kCrostiniGpuSupport:
 * https://chromium.googlesource.com/chromium/src/+/HEAD/chrome/browser/ash/crostini/crostini_manager.cc),
 * and that button restarts Chrome inside the user's session
 * (FlagsUIHandler::HandleRestartBrowser, "restart inside the user session":
 * https://chromium.googlesource.com/chromium/src/+/HEAD/chrome/browser/ui/webui/flags/flags_ui_handler.cc)
 * while Linux keeps running with the old setting (the service that holds
 * it stops only with the session's ui job, "stop on stopping ui":
 * https://chromium.googlesource.com/chromiumos/platform2/+/HEAD/vm_tools/init/vm_concierge.conf).
 * After that restart of Chrome the Linux that kept running gets no answer
 * from ChromeOS's window service (port/platform/win_bridge.h, the sources
 * there), which is the "no window" of the second step.
 * Read from the sources, not tried on a Chromebook.  The notices never tell
 * the player to shut Linux down from ChromeOS's menus or to type a restart
 * line (settings_adapter_test holds every language to that).
 * Shown once a start as a popup held UI_SOFT_NOTICE_SECONDS (popup.h
 * ui_popup_push_held: it never waits for a button, so an unattended start
 * goes on), and again whenever the player asks: Options > Graphics > "Why
 * is the game slow?" (settings.h UI_OPT_GRAPHICS_SOFT_WHY, shown while the
 * processor draws; port/platform/window_soft.h window_soft_again).  Options
 * > Graphics > Graphics API says it as well (UI_STR_VAL_GRAPHICS_SOFTWARE).
 */
#ifndef PORT_UI_SOFT_NOTICE_H
#define PORT_UI_SOFT_NOTICE_H

#include <stddef.h>

typedef enum UiSoftCase {
    UI_SOFT_GENERIC = 0,
    UI_SOFT_NO_NODE,
    UI_SOFT_NO_GROUP,
    UI_SOFT_CHOSEN,
    UI_SOFT_CHOSEN_OTHER,
    UI_SOFT_CHOSEN_SOFT,
    UI_SOFT_NOW_AUTO,
    UI_SOFT_UNKNOWN,
    UI_SOFT_CASES
} UiSoftCase;

/* how long the notice stays up: seconds of real time in the window
   (popup.h ui_popup_set_clock), not of game steps, which a device that
   draws with the processor takes a few of a second */
#define UI_SOFT_NOTICE_SECONDS 20

/* the notice's title */
const char *ui_soft_notice_title(void);
/* its body for case c into buf (n bytes); buf is returned */
const char *ui_soft_notice_body(UiSoftCase c, char *buf, size_t n);

#endif /* PORT_UI_SOFT_NOTICE_H */
