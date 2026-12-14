/* rhi_start_note.h: why a graphics backend did not start, in the player's
 * words, for the failed-start box (port/platform/main_host.c).
 *
 * A backend notes its reason where it gives up (the OpenGL driver's version
 * against what the game needs, Vulkan's missing driver or device); the
 * dispatcher (rhi_backend.c rhi_init) notes "did not start" for a backend
 * that failed without one, and the window (window_host.c) a backend the
 * system gave no window.  The first note of a backend is kept.  Pure C, no
 * I/O: in ico_device_table, which every backend and the platform link.
 * docs/port/BACKENDS.md, "When no backend starts". */
#ifndef PORT_RHI_RHI_START_NOTE_H
#define PORT_RHI_RHI_START_NOTE_H

#include <stdbool.h>
#include <stddef.h>

#if defined(__GNUC__) || defined(__clang__)
#define RHI_START_NOTE_FMT __attribute__((format(printf, 2, 3)))
#else
#define RHI_START_NOTE_FMT
#endif

/* The reason of backend (its config name: "vulkan", "d3d12", "d3d11",
 * "opengl", "opengles"; any other name is ignored), a sentence without its
 * final full stop; kept only when the backend has none yet.  At most 5
 * backends, a reason up to 239 bytes (longer is cut). */
void rhi_start_note(const char *backend, const char *fmt, ...) RHI_START_NOTE_FMT;
/* The system gave the backend no window (SDL_CreateWindow refused it): for
 * Vulkan that is no Vulkan driver (SDL refuses an SDL_WINDOW_VULKAN window
 * without its loader), for the others "the system gave it no window". */
void rhi_start_note_no_window(const char *backend);
/* Whether backend has a note. */
bool rhi_start_note_has(const char *backend);
/* The backend's reason (the sentence, no full stop), NULL without one: for
 * the log line of Automatic's next step (window_host.c). */
const char *rhi_start_note_reason(const char *backend);
/* The notes in the order they were made, one line each: "<Name>: <reason>.\n"
 * with the player's name of the backend (Vulkan, Direct3D 12, Direct3D 11,
 * OpenGL, OpenGL ES), into out (NUL-terminated, cut at cap); the length written.  0 and
 * "" with no note. */
size_t rhi_start_note_text(char *out, size_t cap);
/* Forgets every note (the tests). */
void rhi_start_note_reset(void);

#endif /* PORT_RHI_RHI_START_NOTE_H */
