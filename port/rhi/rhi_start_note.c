/* rhi_start_note.c: why a graphics backend did not start (rhi_start_note.h). */
#include "rhi_start_note.h"
#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define NOTE_MAX 5

typedef struct StartNote {
    char backend[12]; /* "opengles" the longest */
    char reason[240];
} StartNote;

static StartNote s_notes[NOTE_MAX];
static unsigned s_count;

static const char *player_name(const char *backend)
{
    if (strcmp(backend, "vulkan") == 0) {
        return "Vulkan";
    }
    if (strcmp(backend, "d3d12") == 0) {
        return "Direct3D 12";
    }
    if (strcmp(backend, "d3d11") == 0) {
        return "Direct3D 11";
    }
    if (strcmp(backend, "opengl") == 0) {
        return "OpenGL";
    }
    if (strcmp(backend, "opengles") == 0) {
        return "OpenGL ES";
    }
    return NULL;
}

bool rhi_start_note_has(const char *backend)
{
    if (!backend) {
        return false;
    }
    for (unsigned i = 0; i < s_count; i++) {
        if (strcmp(s_notes[i].backend, backend) == 0) {
            return true;
        }
    }
    return false;
}

const char *rhi_start_note_reason(const char *backend)
{
    for (unsigned i = 0; backend && i < s_count; i++) {
        if (strcmp(s_notes[i].backend, backend) == 0) {
            return s_notes[i].reason;
        }
    }
    return NULL;
}

void rhi_start_note(const char *backend, const char *fmt, ...)
{
    if (!backend || !fmt || !player_name(backend) || rhi_start_note_has(backend) ||
        s_count >= NOTE_MAX) {
        return;
    }
    StartNote *n = &s_notes[s_count++];
    snprintf(n->backend, sizeof n->backend, "%s", backend);
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(n->reason, sizeof n->reason, fmt, ap);
    va_end(ap);
}

void rhi_start_note_no_window(const char *backend)
{
    if (backend && strcmp(backend, "vulkan") == 0) {
        rhi_start_note(backend, "no Vulkan driver was found");
    } else {
        rhi_start_note(backend, "the system gave it no window");
    }
}

size_t rhi_start_note_text(char *out, size_t cap)
{
    if (!out || cap == 0) {
        return 0;
    }
    out[0] = '\0';
    size_t len = 0;
    for (unsigned i = 0; i < s_count && len + 1 < cap; i++) {
        const int k = snprintf(out + len, cap - len, "%s: %s.\n", player_name(s_notes[i].backend),
                               s_notes[i].reason);
        if (k < 0) {
            break;
        }
        len += (size_t)k < cap - len ? (size_t)k : cap - len - 1;
    }
    return len;
}

void rhi_start_note_reset(void)
{
    memset(s_notes, 0, sizeof s_notes);
    s_count = 0;
}

/* --- a device that draws with the processor ------------------------------- */

static bool s_softRefused;
static bool s_softPassed;
static char s_softPassedName[256];
static bool s_softDevice;
static char s_softDeviceName[256];

/* whether word is in text, any case (ASCII) */
static bool has_word(const char *text, const char *word)
{
    const size_t w = strlen(word);
    for (const char *s = text; *s != '\0'; s++) {
        size_t i = 0;
        while (i < w && s[i] != '\0' &&
               tolower((unsigned char)s[i]) == tolower((unsigned char)word[i])) {
            i++;
        }
        if (i == w) {
            return true;
        }
    }
    return false;
}

bool rhi_soft_name(const char *renderer)
{
    if (renderer == NULL) {
        return false;
    }
    return has_word(renderer, "llvmpipe") || has_word(renderer, "softpipe") ||
           has_word(renderer, "lavapipe") || has_word(renderer, "swiftshader") ||
           strcmp(renderer, "Microsoft Basic Render Driver") == 0 ||
           strcmp(renderer, "GDI Generic") == 0;
}

void rhi_soft_set_refused(bool on)
{
    s_softRefused = on;
}

bool rhi_soft_refused(void)
{
    return s_softRefused;
}

void rhi_soft_note_passed(const char *backend, const char *device)
{
    (void)backend;
    s_softPassed = true;
    snprintf(s_softPassedName, sizeof s_softPassedName, "%s", device != NULL ? device : "");
}

bool rhi_soft_take_passed(char *device, size_t n)
{
    const bool was = s_softPassed;
    if (device != NULL && n > 0) {
        snprintf(device, n, "%s", was ? s_softPassedName : "");
    }
    s_softPassed = false;
    s_softPassedName[0] = '\0';
    return was;
}

void rhi_soft_note_device(bool software, const char *name)
{
    s_softDevice = software;
    snprintf(s_softDeviceName, sizeof s_softDeviceName, "%s", name != NULL ? name : "");
}

bool rhi_soft_device(void)
{
    return s_softDevice;
}

const char *rhi_soft_device_name(void)
{
    return s_softDeviceName;
}
