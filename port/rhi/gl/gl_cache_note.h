/* gl_cache_note.h: the OpenGL start's line on what keeps compiled shaders
 * between runs (gl_device.c, issue 233).
 *
 * The backend's own program cache (gl_bincache.h) and a driver's own
 * on-disk shader cache are what spare a second start the compiles; both
 * need what this line reads.  Issue 233's Intel HD Graphics 2500 under Mesa
 * 25.0.7 compiled the same three VU vertex shaders for about 50 s each on
 * two runs in a row, before the program cache, so Mesa's kept nothing.
 * Mesa's cache is off for a process where MESA_SHADER_CACHE_DISABLE (or the older
 * MESA_GLSL_CACHE_DISABLE) is true, where Mesa was built with the cache off
 * by default, where the user and effective IDs differ, or where its folder
 * cannot be made (under MESA_SHADER_CACHE_DIR, else XDG_CACHE_HOME, else
 * ~/.cache) (Mesa 25.0.7 src/util/disk_cache_os.c disk_cache_enabled,
 * disk_cache_generate_cache_dir).  Mesa's gallium drivers offer
 * ARB_get_program_binary's one format exactly when the driver's disk cache
 * was made (src/mesa/state_tracker/st_extensions.c: NumProgramBinaryFormats
 * = 1 when screen->get_disk_shader_cache returns one), so
 * GL_NUM_PROGRAM_BINARY_FORMATS tells, from the driver, whether Mesa's
 * cache is on in this process; with no format the game's own program cache
 * is off too (glGetProgramBinary has nothing to give).
 *
 *   rhi_gl: shader cache: the driver offers 0 program binary formats: Mesa's
 *   on-disk shader cache is off in this process (MESA_SHADER_CACHE_DISABLE
 *   not set, MESA_GLSL_CACHE_DISABLE not set, MESA_SHADER_CACHE_DIR not
 *   set, XDG_CACHE_HOME not set, INTEL_DEBUG not set; else a folder it
 *   cannot make, a Mesa built with the cache off, or a user ID not the real
 *   one); the game's own program cache needs such a format too and is off,
 *   so every start compiles every shader again
 *
 * CPU only: gl_cache_note_test (rhi_gl_cache_note) builds this file alone. */
#ifndef GL_CACHE_NOTE_H
#define GL_CACHE_NOTE_H

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* the variables the line names, in its order: MESA_SHADER_CACHE_DISABLE,
 * MESA_GLSL_CACHE_DISABLE, MESA_SHADER_CACHE_DIR, XDG_CACHE_HOME,
 * INTEL_DEBUG (its disk-cache flags turn Intel's driver cache off) */
#define GL_CACHE_NOTE_VARS 5

/* the line's text after "shader cache: " into out (always terminated):
 * formats GL_NUM_PROGRAM_BINARY_FORMATS (negative: not read, the query
 * unknown before OpenGL 4.1), mesa whether the version text names Mesa,
 * values the variables' values (NULL: not set) */
void gl_cache_note(char *out, size_t size, int formats, bool mesa,
                   const char *const values[GL_CACHE_NOTE_VARS]);

#ifdef __cplusplus
}
#endif

#endif /* GL_CACHE_NOTE_H */
