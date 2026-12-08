/* gl_cache_note.c: the OpenGL start's line on what keeps compiled shaders
 * between runs (gl_cache_note.h says what and why). */
#include "gl_cache_note.h"

#include <stdio.h>
#include <string.h>

/* the variables' words: "NAME=value" or "NAME not set", joined by ", " */
static void vars(char *out, size_t size, const char *const values[GL_CACHE_NOTE_VARS])
{
    static const char *const kNames[GL_CACHE_NOTE_VARS] = {
        "MESA_SHADER_CACHE_DISABLE", "MESA_GLSL_CACHE_DISABLE", "MESA_SHADER_CACHE_DIR",
        "XDG_CACHE_HOME", "INTEL_DEBUG"};
    size_t at = 0;
    out[0] = '\0';
    for (int i = 0; i < GL_CACHE_NOTE_VARS && at + 1 < size; i++) {
        const int n =
            values[i] != NULL
                ? snprintf(out + at, size - at, "%s%s=%s", i ? ", " : "", kNames[i], values[i])
                : snprintf(out + at, size - at, "%s%s not set", i ? ", " : "", kNames[i]);
        if (n < 0) {
            break;
        }
        at += (size_t)n < size - at ? (size_t)n : size - at - 1;
    }
}

void gl_cache_note(char *out, size_t size, int formats, bool mesa,
                   const char *const values[GL_CACHE_NOTE_VARS])
{
    char v[512];
    if (size == 0) {
        return;
    }
    vars(v, sizeof(v), values);
    if (formats < 0) {
        snprintf(out, size,
                 "the driver's program binary formats not read (OpenGL before 4.1 without "
                 "ARB_get_program_binary): the game's own program cache is off, so only the "
                 "driver's own cache can spare the next start the compiles");
    } else if (!mesa && formats == 0) {
        snprintf(out, size,
                 "the driver offers 0 program binary formats: the game's own program cache is "
                 "off, so only the driver's own cache can spare the next start the compiles");
    } else if (!mesa) {
        snprintf(out, size,
                 "the driver offers %d program binary format%s; the game keeps the programs it "
                 "links in its own program cache (the program cache line)",
                 formats, formats == 1 ? "" : "s");
    } else if (formats > 0) {
        snprintf(out, size,
                 "the driver offers %d program binary format%s: Mesa's on-disk shader cache is on "
                 "in this process (%s), so the next start should find these shaders there (a "
                 "compile as long again on the next start means it did not); the game keeps the "
                 "programs it links in its own program cache as well",
                 formats, formats == 1 ? "" : "s", v);
    } else {
        snprintf(out, size,
                 "the driver offers 0 program binary formats: Mesa's on-disk shader cache is off "
                 "in this process (%s; else a folder it cannot make, a Mesa built with the cache "
                 "off, or a user ID not the real one); the game's own program cache needs such a "
                 "format too and is off, so every start compiles every shader again",
                 v);
    }
}
