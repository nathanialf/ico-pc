/* start_box_test.c: the failed-start box's text (port/platform/start_box.c)
 * from the backends' reasons (port/rhi/rhi_start_note.c), CPU only.
 *
 * Exit 0 on success, 1 on a failure. */
#include "rhi_start_note.h"
#include "start_box.h"
#include <stdio.h>
#include <string.h>

static int failures;

#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);                                    \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

#define CHECK_TEXT(got, want)                                                                      \
    do {                                                                                           \
        if (strcmp((got), (want)) != 0) {                                                          \
            printf("FAIL %s:%d:\n  got  \"%s\"\n  want \"%s\"\n", __FILE__, __LINE__, (got),       \
                   (want));                                                                        \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

static const char kMore[] = "\n\nTo report it, attach the newest file in logs that starts with "
                            "report- (this time: report-x.zip).";

int main(void)
{
    char notes[1024], box[1600];

    /* no note: an empty text, and the boxes that claim no version on a
     * computer and say what Vulkan needs on a phone */
    rhi_start_note_reset();
    CHECK(rhi_start_note_text(notes, sizeof notes) == 0);
    CHECK_TEXT(notes, "");
    ico_start_box_text(box, sizeof box, false, notes, kMore);
    CHECK_TEXT(box, "Could not open the game window.\nThe game's graphics could not start.\n"
                    "Update your graphics driver and try again; the log says why.\n\nTo report "
                    "it, attach the newest file in logs that starts with report- (this time: "
                    "report-x.zip).");
    CHECK(strstr(box, "Vulkan 1.1") == NULL);
    ico_start_box_text(box, sizeof box, true, NULL, NULL);
    CHECK_TEXT(box, "Could not start the game's graphics.\nICO needs a device whose graphics "
                    "support Vulkan 1.1, or Vulkan 1.0 with its maintenance1 extension (nearly "
                    "every phone and tablet of the last years).\nInstall the latest system update "
                    "and try again; the log says why.");

    /* a computer whose Vulkan has no driver, then OpenGL refused at 4.0 (the
     * texts vk_device.c, window_host.c and gl_device.c note); the
     * dispatcher's own "it did not start" comes after the backend's and is
     * dropped, a name outside the four is ignored */
    rhi_start_note_no_window("vulkan");
    rhi_start_note("vulkan", "it did not start");
    rhi_start_note("opengl",
                   "the graphics driver offers OpenGL %s; the game needs OpenGL 4.3, or OpenGL 4.2 "
                   "with some additions the log names",
                   "4.0");
    rhi_start_note("opengl", "it did not start");
    rhi_start_note("metal", "it did not start");
    CHECK(rhi_start_note_has("vulkan"));
    CHECK(rhi_start_note_has("opengl"));
    CHECK(!rhi_start_note_has("d3d12"));
    CHECK(!rhi_start_note_has("metal"));
    CHECK(!rhi_start_note_has(NULL));
    const size_t n = rhi_start_note_text(notes, sizeof notes);
    CHECK_TEXT(notes, "Vulkan: no Vulkan driver was found.\nOpenGL: the graphics driver offers "
                      "OpenGL 4.0; the game needs OpenGL 4.3, or OpenGL 4.2 with some additions "
                      "the log names.\n");
    CHECK(n == strlen(notes));
    ico_start_box_text(box, sizeof box, false, notes, kMore);
    CHECK_TEXT(box, "Could not open the game window.\nVulkan: no Vulkan driver was found.\n"
                    "OpenGL: the graphics driver offers OpenGL 4.0; the game needs OpenGL 4.3, "
                    "or OpenGL 4.2 with some additions the log names.\nUpdate your graphics "
                    "driver and try again; the log says why.\n\nTo report it, attach the newest "
                    "file in logs that starts with report- (this time: report-x.zip).");

    /* a note's reason alone, for the log line of Automatic's next step */
    CHECK_TEXT(rhi_start_note_reason("vulkan"), "no Vulkan driver was found");
    CHECK(rhi_start_note_reason("opengles") == NULL);
    CHECK(rhi_start_note_reason(NULL) == NULL);

    /* a Linux system where Automatic went through all three (window_host.c
     * window_fallback_backend: Vulkan, OpenGL, OpenGL ES): the box names
     * each, in the order tried, with its reason */
    rhi_start_note("opengles", "the graphics driver lacks a part of OpenGL ES the game needs (the "
                               "log names it)");
    rhi_start_note_text(notes, sizeof notes);
    ico_start_box_text(box, sizeof box, false, notes, NULL);
    CHECK_TEXT(box, "Could not open the game window.\nVulkan: no Vulkan driver was found.\n"
                    "OpenGL: the graphics driver offers OpenGL 4.0; the game needs OpenGL 4.3, "
                    "or OpenGL 4.2 with some additions the log names.\nOpenGL ES: the graphics "
                    "driver lacks a part of OpenGL ES the game needs (the log names it).\n"
                    "Update your graphics driver and try again; the log says why.");

    /* the player's names of Direct3D, and another backend's window note */
    rhi_start_note_reset();
    rhi_start_note("d3d12", "it did not start");
    rhi_start_note_no_window("d3d11");
    rhi_start_note_text(notes, sizeof notes);
    CHECK_TEXT(notes,
               "Direct3D 12: it did not start.\nDirect3D 11: the system gave it no window.\n");

    /* cut at the buffer's end, NUL-terminated */
    char small[24];
    const size_t k = rhi_start_note_text(small, sizeof small);
    CHECK(k == sizeof small - 1);
    CHECK(strlen(small) == sizeof small - 1);
    CHECK(strncmp(small, "Direct3D 12: it did not", 23) == 0);
    char tiny[8];
    CHECK(ico_start_box_text(tiny, sizeof tiny, false, notes, NULL) == sizeof tiny - 1);
    CHECK_TEXT(tiny, "Could n");

    /* no display opened at all (video_start.h, issue 244): what failed, and
     * no word about a graphics driver, which was never reached */
    ico_start_box_display_text(box, sizeof box,
                               "No display could be opened (asked for: wayland: wayland not "
                               "available; then tried: x11: No available video device)",
                               NULL, kMore);
    CHECK_TEXT(box, "Could not open the game window.\nNo display could be opened (asked for: "
                    "wayland: wayland not available; then tried: x11: No available video "
                    "device).\nThe game found no desktop to show its window on. If "
                    "SDL_VIDEODRIVER or SDL_VIDEO_DRIVER is set on your system, remove it and "
                    "try again; the log says why.\n\nTo report it, attach the newest file in "
                    "logs that starts with report- (this time: report-x.zip).");
    CHECK(strstr(box, "graphics driver") == NULL);
    ico_start_box_display_text(box, sizeof box, NULL, "", NULL);
    CHECK_TEXT(box, "Could not open the game window.\nNo display could be opened.\nThe game "
                    "found no desktop to show its window on. If SDL_VIDEODRIVER or "
                    "SDL_VIDEO_DRIVER is set on your system, remove it and try again; the log "
                    "says why.");
    CHECK(ico_start_box_display_text(tiny, sizeof tiny, "x", NULL, NULL) == sizeof tiny - 1);
    CHECK_TEXT(tiny, "Could n");
    /* with a step (start_guard_no_display_step: a Chromebook's Linux whose
     * window system has stopped answering, issue 243's report: X11 "not
     * available" with DISPLAY set): the step stands in place of "found no
     * desktop" */
    ico_start_box_display_text(box, sizeof box,
                               "No display could be opened (tried: wayland,x11: x11 not "
                               "available)",
                               "Linux's window system on this Chromebook has stopped answering, "
                               "so no window can open. Linux has to start again. Try this: "
                               "right-click the Terminal icon on the shelf, choose \"Shut down "
                               "Linux\", then open the Terminal and start the game again.",
                               kMore);
    CHECK_TEXT(
        box,
        "Could not open the game window.\nNo display could be opened (tried: "
        "wayland,x11: x11 not available).\nLinux's window system on this Chromebook "
        "has stopped answering, so no window can open. Linux has to start again. "
        "Try this: right-click the Terminal icon on the shelf, choose \"Shut down "
        "Linux\", then open the Terminal and start the game again.\nIf SDL_VIDEODRIVER or SDL_VIDEO_DRIVER is set on your system, "
        "remove it and try again; the log says why.\n\nTo report it, attach the "
        "newest file in logs that starts with report- (this time: report-x.zip).");
    CHECK(strstr(box, "found no desktop") == NULL);
    /* the graphics box keeps its advice: a backend failed after the display opened */
    ico_start_box_text(box, sizeof box, false, notes, NULL);
    CHECK(strstr(box, "Update your graphics driver and try again") != NULL);

    if (failures) {
        printf("start_box_test: %d failures\n", failures);
        return 1;
    }
    printf("start_box_test: ok\n");
    return 0;
}
