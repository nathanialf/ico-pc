/* start_box.c: the failed-start box's text (start_box.h). */
#include "start_box.h"
#include <stdio.h>

size_t ico_start_box_text(char *out, size_t cap, bool phone, const char *notes, const char *more)
{
    if (!out || cap == 0) {
        return 0;
    }
    const bool haveNotes = notes && notes[0];
    /* without a backend's reason: what Vulkan needs on a phone (its only
     * backend: vk_device.c vkr_rate_device), nothing about a version on a
     * computer, where several backends may have been tried */
    const char *head =
        phone ? "Could not start the game's graphics.\n" : "Could not open the game window.\n";
    const char *none =
        phone ? "ICO needs a device whose graphics support Vulkan 1.1, or Vulkan 1.0 with its "
                "maintenance1 extension (nearly every phone and tablet of the last years).\n"
              : "The game's graphics could not start.\n";
    const char *advice = phone ? "Install the latest system update and try again; the log says why."
                               : "Update your graphics driver and try again; the log says why.";
    const int n =
        snprintf(out, cap, "%s%s%s%s", head, haveNotes ? notes : none, advice, more ? more : "");
    if (n < 0) {
        out[0] = '\0';
        return 0;
    }
    return (size_t)n < cap ? (size_t)n : cap - 1;
}

size_t ico_start_box_display_text(char *out, size_t cap, const char *why, const char *step,
                                  const char *more)
{
    if (!out || cap == 0) {
        return 0;
    }
    const bool haveStep = step && step[0];
    const int n = snprintf(out, cap,
                           "Could not open the game window.\n%s.\n%s%sIf SDL_VIDEODRIVER or "
                           "SDL_VIDEO_DRIVER is set on your system, remove it and try again; the "
                           "log says why.%s",
                           why && why[0] ? why : "No display could be opened",
                           haveStep ? step : "The game found no desktop to show its window on.",
                           haveStep ? "\n" : " ", more ? more : "");
    if (n < 0) {
        out[0] = '\0';
        return 0;
    }
    return (size_t)n < cap ? (size_t)n : cap - 1;
}
