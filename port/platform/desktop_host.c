/*
 * port/platform/desktop_host.c: see desktop_host.h.
 */
#include "desktop_host.h"

#include <stdio.h>

#include "app_icon.h"
#include "desktop_entry.h"
#include "desktop_icon.h"
#include "gpu_access_linux.h"
#include "steam_shortcut.h"

#include "../ui/settings.h"

/* a carry left for the title's capture (or the close) */
static int s_waiting;

/* ChromeOS's Linux environment, whose entry has an id of its own */
static int on_chromeos(void)
{
    const IcoGpuAccessFacts *f = ico_gpu_access_current();
    return f != NULL && f->cros;
}

void ico_desktop_host_metadata(const char *version)
{
    char home[1024];

    (void)ico_desktop_entry_data_home(home, sizeof(home)); /* "" when there is none */
    SDL_SetAppMetadata("ICO PC", version, ico_desktop_icon_id(home, on_chromeos()));
}

int ico_desktop_host_press(void)
{
    char exe[1024], home[1024], png[1024];

    if (ico_steam_self_exe(exe, sizeof(exe)) != 0 ||
        ico_desktop_entry_data_home(home, sizeof(home)) != 0) {
        fprintf(stderr, "ico_pc: applications menu: no program path or data folder\n");
        return UI_DESKTOP_FAILED;
    }
    if (ico_app_icon_current_path(png, sizeof(png), 0) != 0) {
        png[0] = '\0';
    }
    return ico_desktop_icon_press(home, on_chromeos(), exe, png) == 0 ? UI_DESKTOP_DONE
                                                                      : UI_DESKTOP_FAILED;
}

static void refresh(int wait)
{
    char exe[1024], home[1024], png[1024];

    s_waiting = 0;
    if (ico_desktop_entry_data_home(home, sizeof(home)) != 0 ||
        ico_app_icon_current_path(png, sizeof(png), 0) != 0) {
        return;
    }
    if (ico_steam_self_exe(exe, sizeof(exe)) != 0) {
        exe[0] = '\0';
    }
    s_waiting = ico_desktop_icon_refresh(home, on_chromeos(), exe, png, wait) == ICO_DESKTOP_WAITS;
}

void ico_desktop_host_refresh(int start)
{
    /* 1 alone: with a picture the capture cannot use (a filter on) none is
       coming, and the letter there is the one to take */
    refresh(start && on_chromeos() && ico_app_icon_wanted() == 1);
}

void ico_desktop_host_close(void)
{
    char home[1024];

    if (s_waiting) {
        refresh(0);
    }
    if (ico_desktop_entry_data_home(home, sizeof(home)) == 0) {
        (void)ico_desktop_icon_close(home, on_chromeos());
    }
}
