/* gl_es_bind.h: the storage-block binding points of the OpenGL ES shader
 * column.
 *
 * The desktop GLSL binds a storage buffer at 16 + its register (a read one
 * at t, a written one at u: gl_internal.h gl_bind_point, GL_UNIT_STORAGE_BASE),
 * points 16, 20, 21 and 22 for the shaders' four blocks.  OpenGL ES 3.1
 * guarantees only 4 storage-block binding points
 * (GL_MAX_SHADER_STORAGE_BUFFER_BINDINGS), so the ES column numbers the four
 * blocks 0 to 3.  This table is the one map: tools/spirv_to_glsl.py --es
 * reads the GL_ES_STORAGE_POINTS lines below to write the ES text's bindings
 * (one X(kind, register, point) per line, kind 't' read or 'u' written), the
 * backend binds through gl_es_storage_point, and shaders_glsl_es_table holds
 * the embedded ES texts to it.  A register without a line has no ES point:
 * the translation step refuses a module that declares one.
 *
 * No GL header: the unit is plain C for the tests on every host.  The blocks
 * (port/shaders/vu_common.hlsli): t0 vu_stream, t4 vu_rec_buf, t5 vu_ring,
 * u6 vu_rec_out (the vertex stores: the store builds, made on OpenGL ES where
 * the vertex stage takes their 3 blocks, gl_device.c gl_es_vertex_stores). */
#ifndef PORT_RHI_GL_GL_ES_BIND_H
#define PORT_RHI_GL_GL_ES_BIND_H

#include <stdbool.h>
#include <stdint.h>

/* X(kind, register, ES binding point) */
#define GL_ES_STORAGE_POINTS(X)                                                                    \
    X('t', 0, 0)                                                                                   \
    X('t', 4, 1)                                                                                   \
    X('t', 5, 2)                                                                                   \
    X('u', 6, 3)

/* the points OpenGL ES 3.1 guarantees (GL_MAX_SHADER_STORAGE_BUFFER_BINDINGS) */
#define GL_ES_STORAGE_POINT_COUNT 4u
/* no ES point for the register */
#define GL_ES_STORAGE_NONE (-1)

/* The ES binding point of a storage buffer at register `slot`, read (t) or
 * written (u), or GL_ES_STORAGE_NONE. */
static inline int gl_es_storage_point(bool written, uint32_t slot)
{
#define GL_ES_STORAGE_CASE(k, r, p)                                                                \
    if ((written ? 'u' : 't') == (k) && slot == (uint32_t)(r)) {                                   \
        return (p);                                                                                \
    }
    GL_ES_STORAGE_POINTS(GL_ES_STORAGE_CASE)
#undef GL_ES_STORAGE_CASE
    return GL_ES_STORAGE_NONE;
}

#endif
