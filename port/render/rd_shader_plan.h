/* rd_shader_plan.h: the start-up shader set walked for any backend kind
 * (rd_shader_plan.c; rd_internal.h rd__shader_plan is its count for the
 * running backend), and the table's column a backend kind makes its
 * modules from. */
#ifndef RD_SHADER_PLAN_H
#define RD_SHADER_PLAN_H

#include <stdbool.h>
#include <stdint.h>

#include "rhi.h"
#include "shaders_gen.h"

/* One name the walk asks for: optional, its absence from the column leaves
 * a feature out (rd__gpu_init's optional entries, the destination-read
 * twins), not the start; made, the column has it (rd__make_shader hands it
 * to rhi_create_shader) */
typedef void (*RdPlanVisit)(void *ctx, const char *name, bool optional, bool made);

typedef struct RdPlanWalk {
    RhiBackendKind kind;
    RdPlanVisit visit;
    void *ctx;
} RdPlanWalk;

/* rd__gpu_init's loops for a device of kind with lim (dstStorage and
 * dstAttach as it decides them), each name asked for handed to visit (may
 * be NULL); the count of those made */
uint32_t rd__shader_plan_walk(RhiBackendKind kind, const RhiLimits *lim, bool dstStorage,
                              bool dstAttach, RdPlanVisit visit, void *ctx);

/* b (NULL: false) has the form kind's backend takes: the desktop GLSL on
 * OpenGL, the ESSL column on OpenGL ES (an entry without ES text: the
 * compute and input-attachment builds, the interlock and vertex-store
 * builds, NO_GLSL_ES; docs/port/SHADERS.md), any entry elsewhere */
bool rd__shader_in_column(const IcoShaderBlob *b, RhiBackendKind kind);

#endif
