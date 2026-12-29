/* gl_internal.h: shared state of the OpenGL backend of port/rhi/rhi.h.
 *
 * OpenGL 4.3 core with ARB_clip_control and ARB_buffer_storage, or a 4.2
 * core context with every 4.3 feature the backend uses as an extension
 * (gl_device.c s_gl42Needs; the shaders' #version line rewritten,
 * gl_glsl.c), on a context SDL makes (on the game's window, or on a hidden
 * 1x1 window the backend owns when headless); every entry point through
 * gl_loader.h (glf.Name).
 * docs/port/RHI.md, "OpenGL backend", describes the conventions:
 *
 *  - Clip space: glClipControl(GL_LOWER_LEFT, GL_ZERO_TO_ONE) at init and
 *    every vertex program's gl_Position.y negated after its main
 *    (gl_resource.c gl_flip_vertex_y), so the renderer's D3D-style clip
 *    space (depth 0..1, row 0 at the top, FragCoord from the top left) and
 *    its viewports and scissors pass through unflipped, with D3D's top-left
 *    fill rule on Mesa (GL_UPPER_LEFT flips Mesa's rule: gl_device.c
 *    gl_defaults).  Texture row 0 is memory row 0 everywhere; only the
 *    default framebuffer is upside down, so the swapchain's image is an
 *    RGBA8 texture blitted y-flipped to framebuffer 0 at present
 *    (gl_swapchain.c).
 *  - Bindings (tools/spirv_to_glsl.py, docs/port/SHADERS.md): uniform
 *    block b at binding b; storage buffer t at 16 + t; a sampled texture t
 *    at texture unit 16 + t, its sampler object at the same unit (GLSL has
 *    combined samplers only: gl_bind_point); storage image u at image unit
 *    u.  Texture unit 0 and the GL_COPY_READ_BUFFER /
 *    GL_COPY_WRITE_BUFFER / GL_PIXEL_PACK_BUFFER / GL_PIXEL_UNPACK_BUFFER
 *    binding points are scratch: any create, copy or readback may change
 *    them, and the active texture unit is unknown between calls.  The
 *    command code (gl_cmd.c) sets what it uses before each use.
 *  - Command lists execute while they are recorded (lists are recorded and
 *    submitted in order, rhi.h); rhi_submit places the frame slot's fence
 *    (gl_frame_fence); rhi_wait_frame waits for the slot's previous fence,
 *    then runs its deferred deletes, resets its bind group arena and reads
 *    its timestamps.
 *
 * Who defines which rhi.h entry point:
 *   gl_device.c     init, shutdown, backend, limits, adapter_name,
 *                   device_lost, get_stats, wait_frame, frame_slot,
 *                   wait_idle, collect_garbage_now, set_submit_tag,
 *                   gpu_progress, cmd_checkpoint, cmd_begin_label,
 *                   cmd_end_label, timestamps_supported,
 *                   cmd_write_timestamp, read_timestamps,
 *                   read_timestamps_busy, the pipeline
 *                   cache entries, set_vulkan_loader, injector_name,
 *                   overlay_name, prefer_mailbox, present_mailbox,
 *                   present_fifo_fallback, present_fifo_fallback_on,
 *                   set_exclusive_fullscreen, the present timing entries,
 *                   the backend table (RHI_BACKEND_DEFINE)
 *   gl_resource.c   buffers, textures, samplers, shaders, bind group
 *                   layouts, bind groups, readback_texture
 *   gl_swapchain.c  resize_swapchain, swapchain_format, swapchain_size,
 *                   swapchain_rotation, surface_poll_restart, acquire_backbuffer, present,
 *                   present_shown, wait_present_room, release_surface,
 *                   recreate_surface, present_mode_name, present_statistics
 *   gl_pipeline.c   create_pipeline, create_pipelines, destroy_pipeline
 *   gl_cmd.c        begin_commands, end_commands, submit, and every other
 *                   rhi_cmd_* entry point
 *   gl_glsl.c       rhi_gl_inflate_glsl (the deflated GLSL of the table),
 *                   rhi_gl_glsl_for_version (its #version line on 4.2);
 *                   rhi_gl_inflate_glsl_es, rhi_gl_glsl_es_for_version (the
 *                   OpenGL ES column, its #version line on ES 3.1)
 *   gl_es_bind.h    the ES column's storage binding points (gl_es_storage_point)
 */
#ifndef PORT_RHI_GL_GL_INTERNAL_H
#define PORT_RHI_GL_GL_INTERNAL_H

#include <SDL3/SDL.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include "../d3d12/d3d12_plan.h" /* the handle pools and the bind group layout rules */
#include "../rhi.h"
#include "../rhi_native.h"
#include "gl_loader.h"

/* gl_glsl.c (port/rhi/gl/gl_glsl.h): the text of a table entry's deflated
 * GLSL, and its version line on a 4.2 context (rhi_gl_glsl_for_version) */
#include "gl_glsl.h"
/* the OpenGL ES column's storage binding points (gl_bind_point) */
#include "gl_es_bind.h"

/* ------------------------------------------------------------ formats */
typedef struct GlFormat {
    GLenum internal;    /* the storage format (glTexStorage2D) */
    GLenum format;      /* the transfer format (glTexSubImage2D, glReadPixels) */
    GLenum type;        /* the transfer type */
    uint8_t texelBytes; /* a texel in a tightly packed buffer row (a block for BC) */
    bool depth, stencil;
    bool integer; /* sampled as an integer texture: no filtering, sampler 0 */
    bool block;   /* BC: 4x4 blocks of texelBytes, glCompressedTexSubImage2D */
} GlFormat;

/* gl_resource.c: the table entry of an RhiFormat (RHI_FMT_UNKNOWN's for any
 * value out of range: internal 0). */
const GlFormat *gl_format(RhiFormat f);

/* ------------------------------------------------------------ objects */
/* sorted, disjoint byte ranges of a buffer (gl_es_fall.c) */
typedef struct GlEsSpans {
    uint32_t n;
    uint64_t lo[8], hi[8];
} GlEsSpans;

typedef struct GlBuffer {
    GLuint name;
    uint64_t size;
    uint32_t usage; /* RhiBufferUsage bits */
    RhiMemory memory;
    void *mapped; /* UPLOAD and READBACK: persistently mapped at creation */
    /* OpenGL ES replacements (gl_es_fall.c): without GL_EXT_buffer_storage
     * the CPU copy of an UPLOAD or READBACK buffer (`mapped` points at it);
     * the frame it was last noted in (rhi_buffer_note_written: append-only
     * in that frame) and its mark; the ranges sent since the CPU last
     * could write them (the noted frame, else the command list: sentKey):
     * read whole (sent) and through a storage view (viewed);
     * the vertex texture of a buffer the vertex shaders read through
     * textures, its rows and the ranges of the buffer it does not hold
     * yet */
    uint8_t *shadow;
    uint64_t noteFrame, noteHi;
    uint64_t sentKey;
    GlEsSpans sent, viewed;
    GLuint vtex;
    uint32_t vtexRows;
    uint32_t staleCount;
    uint64_t staleLo[4], staleHi[4];
    bool noted; /* noteFrame is set */
    /* GL_ES_FALL_BUFFER_TEX: the buffer texture over the buffer and the
     * range it holds (bytes; the whole buffer where it fits the device's
     * GL_MAX_TEXTURE_BUFFER_SIZE) */
    GLuint btex;
    uint64_t btexOff, btexSize;
} GlBuffer;

/* the storages a texture can have for uploads into it while an unfinished
 * picture reads it (gl_cmd.c gl_tex_rename): frames in flight and one */
#define GL_TEX_POOL (RHI_FRAMES_IN_FLIGHT + 1)

typedef struct GlTexture {
    GLuint name;
    GLuint uintView; /* RHI_TEX_UINT_VIEW: the GL_RGBA8UI view (glTextureView), 0 none */
    /* a sampled single-sampled D32F_S8 texture's stencil (RHI_ASPECT_STENCIL):
     * a glTextureView of it with GL_DEPTH_STENCIL_TEXTURE_MODE GL_STENCIL_INDEX,
     * 0 none */
    GLuint stencilView;
    GLenum target; /* GL_TEXTURE_2D or GL_TEXTURE_2D_MULTISAMPLE */
    RhiFormat format;
    uint32_t width, height, mips, usage;
    uint32_t samples;   /* 1, or the multisampled count */
    bool backbuffer;    /* the swapchain's image (gl_swapchain.c owns it) */
    char debugName[32]; /* RhiTextureDesc.debugName (the 10 s upload lines) */
    /* OpenGL ES's uploads into a texture an unfinished picture reads
     * (gl_cmd.c gl_tex_rename): the frame index + 1 of the last draw that
     * sampled it and of the last GPU copy that wrote it (0 never) */
    uint64_t esReadFrame, esWriteFrame;
    /* its storages (the first name and the ones made for uploads into it
     * while busy), each with the frame index + 1 of its last use; the
     * levels above 0 still owed by the storage in use since such an
     * upload (a bit a level) and the storage they are copied from */
    GLuint esPool[GL_TEX_POOL];
    uint64_t esPoolUse[GL_TEX_POOL];
    uint32_t esPoolN;
    uint32_t esLevelsDue;
    GLuint esDueFrom;
    /* OpenGL ES without texture views: GL_DEPTH_STENCIL_TEXTURE_MODE set on
     * the texture itself (GL_DS_MODE_*, 0 the default depth; gl_cmd.c
     * gl_ds_mode) */
    uint8_t esDsMode;
    /* the read order's pass mark (gl_cmd.c gl_read_order): the pass count
     * when a pass last had it as an attachment, 0 never */
    uint64_t readOrderPass;
    /* the second-source guard (gl_cmd.c): a pass on it without a depth drew
     * with a blend naming the second source, so its later passes without a
     * depth take the scratch depth at their start */
    bool guardSeen;
} GlTexture;

typedef struct GlSampler {
    GLuint name;
    bool filters; /* a LINEAR min, mag or mip filter (OpenGL ES depth textures take none) */
} GlSampler;

/* A separable program of one stage (glCreateShaderProgramv). */
/* a module compiled after the start (RhiShaderDesc.later): its job on the
 * after-the-start thread until the first pipeline that names it takes the
 * program (gl_compile.c gl_compile_later_take; program 0 until then) */
typedef struct GlShader {
    GLuint program;
    RhiShaderStage stage;
    struct GlJob *job;
    /* OpenGL ES: the text compiled (the pipeline pairs the stages'
     * varyings from it: gl_es_iface.h), NULL on desktop OpenGL */
    char *esText;
    /* OpenGL ES without enough vertex storage blocks: the ES storage points
     * this vertex program reads through textures (gl_es_fall.c) */
    uint32_t esVsbPoints;
    uint32_t textBytes; /* the text compiled (gl_warm.c takes the large ones) */
    /* the module's name (RhiShaderDesc.debugName, cut to fit), for lines */
    char name[40];
} GlShader;

typedef struct GlLayout {
    D3dpLayout l; /* d3dp_layout_build: slots, dynamic ranks in ascending slot order */
} GlLayout;

/* A pipeline (gl_pipeline.c fills it; the command code applies it): a
 * program pipeline object with the two programs, a vertex array object
 * with the attribute formats and bindings (glVertexAttrib*Format, the
 * buffers bound per draw with glBindVertexBuffer and the strides below),
 * and the fixed-function state, kept in the RHI's terms. */
typedef struct GlPipeline {
    GLuint ppo;
    GLuint vao;
    GLenum mode; /* GL_TRIANGLES, GL_TRIANGLE_STRIP, GL_LINES, GL_POINTS */
    uint32_t strides[RHI_MAX_VERTEX_ATTRS]; /* per vertex buffer binding */
    uint32_t bindingMask;                   /* the bindings the layout uses */
    RhiBlendState blend[RHI_MAX_COLOR_TARGETS];
    RhiDepthStencilState depthStencil;
    RhiFormat colorFormats[RHI_MAX_COLOR_TARGETS];
    uint32_t colorCount;
    RhiFormat depthFormat;
    uint32_t samples;
    RhiDstRead dstRead;
    bool noRaster;    /* RhiPipelineDesc.noRaster: GL_RASTERIZER_DISCARD at the draw */
    uint32_t dynamic; /* RHI_DYN_* */
    uint32_t layoutCount;
    uint32_t layoutIds[RHI_MAX_BIND_SLOTS];
    /* OpenGL ES: the vertex program it draws with (its own, or the padded
     * pair's) and the points that program reads through textures */
    GLuint esVsProg;
    uint32_t esVsbPoints;
    /* the vertex buffer bindings stepped per instance (OpenGL ES's buffer
     * copies: the bytes a draw reads, gl_es_fall.c) */
    uint32_t instanceMask;
    /* OpenGL ES: its first draw's state read back against the shadow
       (gl_cmd.c gl_es_state_audit) */
    bool audited;
    /* OpenGL ES's audit (gl_cmd.c gl_es_audit_due): 1 drawn with a blend
     * that reads no second source (or none), 2 with one that does */
    uint8_t blendSeen;
    uint8_t blendBefore; /* blendSeen before the draw being audited */
    /* a noRaster pipeline's vertex shader name, for its draws' check
       (gl_cmd.c gl_store_draw_check) */
    char vsName[40];
    uint8_t warm; /* gl_warm.c: 1 drawn with when made, 2 not, its first draw in play still owed */
    /* OpenGL ES: its stages' texts' #version numbers (gl_es_pair_programs),
       and whether its first draw validated it (gl_cmd.c gl_pipe_first_check) */
    int esVsVer, esFsVer;
    bool validated;
    /* its fragment shader's name ("none" without one), for the draw clock's
       line (gl_cmd.c gl_dc_draw) */
    char fsName[40];
    /* OpenGL ES: its fragment shader reads the depth by the framebuffer
       fetch (gl_LastFragDepthARM, gl_es_local.c): drawn with the depth test
       on, ALWAYS and no write where it asks none (gl_cmd.c gl_want_raster),
       since a driver may give the read only with the test on (Mesa's
       llvmpipe: 0 without it, the self-test's finding) */
    bool depthFetch;
} GlPipeline;

/* ----------------------------------------------------- bind groups
 * A transient bind group (rhi.h: valid for the frame it was made in) is a
 * run of entries in its frame slot's arena, each ready for one GL bind:
 *   GL_BIND_UNIFORM  glBindBufferRange(GL_UNIFORM_BUFFER, point, name,
 *                    offset (+ the bind-time offset of rank dyn), size)
 *   GL_BIND_STORAGE  glBindBufferRange(GL_SHADER_STORAGE_BUFFER, point,
 *                    name, offset, size)
 *   GL_BIND_TEXTURE  glActiveTexture(GL_TEXTURE0 + point),
 *                    glBindTexture(target, name), glBindSampler(point,
 *                    sampler)
 *   GL_BIND_IMAGE    glBindImageTexture(point, name, 0, GL_FALSE, 0,
 *                    GL_READ_WRITE, GL_RGBA8)
 * Samplers have no entry of their own: GLSL samples through combined
 * samplers at the texture's unit, so each texture entry carries the sampler
 * object of the group's sampler slot with its number (s1 for t1), else the
 * group's lowest sampler slot; 0 (the texture's own NEAREST parameters) for
 * integer textures, the UINT view and multisampled textures, which GL does
 * not filter.  A slot without a usable binding gets no entry (logged once
 * per kind of fault). */
enum { GL_BIND_UNIFORM = 0, GL_BIND_STORAGE, GL_BIND_TEXTURE, GL_BIND_IMAGE };

#define GL_BIND_STATIC 0xFFu /* GlBindEntry.dyn of a binding without a bind-time offset */
#define GL_UNIT_TEXTURE_BASE 16u
#define GL_UNIT_STORAGE_BASE 16u
#define GL_UNIT_IMAGE_BASE 0u

typedef struct GlBindEntry {
    uint8_t kind;   /* GL_BIND_* */
    uint8_t dyn;    /* the rank of a dynamic uniform (its bind-time offset), or GL_BIND_STATIC */
    uint16_t point; /* binding point, texture unit or image unit */
    GLuint name;    /* buffer, texture (or its UINT view) */
    GLuint sampler; /* GL_BIND_TEXTURE: the sampler object, 0 for none */
    GLenum target;  /* GL_BIND_TEXTURE: GL_TEXTURE_2D or GL_TEXTURE_2D_MULTISAMPLE */
    uint64_t offset, size; /* buffers: the range (a dynamic uniform's base and per-draw size) */
    /* GL_BIND_TEXTURE of the texture itself (no view): its handle, so a
     * bind takes the name it has now (gl_cmd.c gl_tex_rename) and marks
     * the read; 0 for a view or another kind */
    uint32_t texId;
    /* a depth-stencil texture read by its own mode (g_gl.stencilByMode):
     * GL_DS_MODE_DEPTH or GL_DS_MODE_STENCIL, 0 none */
    uint8_t dsMode;
} GlBindEntry;

typedef struct GlBindGroup {
    uint32_t layoutId;
    uint32_t first, count; /* its entries in the frame's arena */
    uint32_t dynCount;     /* the bind-time offsets it takes */
} GlBindGroup;

/* the profile rhi_gl_set_profile (rhi_gl.h) recorded: OpenGL ES (gl_device.c) */
bool gl_profile_es(void);

/* gl_bind_point's answer for a storage register the OpenGL ES column has no
 * point for (the bind group gets no entry, logged) */
#define GL_BIND_POINT_NONE 0xFFFFu

/* The binding point of an RHI slot of a type (the map above; on OpenGL ES a
 * storage buffer at gl_es_bind.h's point instead):
 * b -> b, storage buffer t -> 16 + t (a written one, u: 16 + u), sampled texture t -> unit 16 + t,
 * storage texture u -> image unit u (the translation step takes the SPIR-V's 48 off). */
static inline uint32_t gl_bind_point(RhiBindType type, uint32_t slot)
{
    switch (type) {
    case RHI_BIND_UNIFORM_BUFFER:
    case RHI_BIND_UNIFORM_BUFFER_DYNAMIC:
        return slot;
    case RHI_BIND_STORAGE_BUFFER:
    case RHI_BIND_STORAGE_BUFFER_RW: /* u -> 16 + u (tools/spirv_to_glsl.py moves the SSBO there) */
        if (gl_profile_es()) {
            /* the ES column's compact points (gl_es_bind.h), GL_BIND_POINT_NONE
               for a register it has none for */
            const int p = gl_es_storage_point(type == RHI_BIND_STORAGE_BUFFER_RW, slot);
            return p < 0 ? GL_BIND_POINT_NONE : (uint32_t)p;
        }
        return GL_UNIT_STORAGE_BASE + slot;
    case RHI_BIND_STORAGE_TEXTURE:
        return GL_UNIT_IMAGE_BASE + slot;
    case RHI_BIND_SAMPLED_TEXTURE:
    case RHI_BIND_SAMPLER:
    default:
        return GL_UNIT_TEXTURE_BASE + slot;
    }
}

/* ------------------------------------------------------ command lists
 * gl_cmd.c owns the command state; the frame slot only counts and resets
 * the lists (handle id: (frame tag << 20) | (index + 1), as D3D12's).
 * gl_cmd.c may add fields. */
#define GL_MAX_CMD_LISTS 8

/* The dynamic depth and blend groups (rhi_cmd_set_depth_state,
 * rhi_cmd_set_blend_state) in OpenGL's terms: the values a draw wants and
 * the values the list last gave, the blend equation in Vulkan's terms
 * (RhiStats.dynamicSets counts the commands the Vulkan backend would record
 * for them). */
typedef struct GlDepthDyn {
    bool test, write;
    GLenum func;
} GlDepthDyn;

typedef struct GlBlendDyn {
    bool enable;
    GLenum src, dst, eq, srcA, dstA, eqA;
    uint8_t mask; /* bits 0..3 = R G B A */
} GlBlendDyn;

typedef struct GlCmdList {
    bool recording, submitted;
    bool inPass;
    uint64_t serial; /* unique per recording, never 0 */

    /* gl_cmd.c: what the list has set; applied at its draws */
    uint32_t pipeline;                   /* the pipeline's id, 0 none */
    uint32_t groups[RHI_MAX_BIND_SLOTS]; /* bind group ids */
    uint32_t offsets[RHI_MAX_BIND_SLOTS][RHI_MAX_DYNAMIC_OFFSETS];
    uint32_t groupDirty;                 /* groups to bind again */
    GLuint vbName[RHI_MAX_VERTEX_ATTRS]; /* vertex buffers per binding */
    uint64_t vbOffset[RHI_MAX_VERTEX_ATTRS];
    uint32_t vbDirty; /* bindings to bind again */
    GLuint vbVao;     /* the VAO they were bound into */
    GLuint ibName;    /* the index buffer */
    uint64_t ibOffset;
    bool ibU32, ibDirty;
    uint8_t stencilRef;
    bool blendConstSet;
    float blendConst[4];
    bool viewportSet, scissorSet;
    RhiViewport viewport;
    RhiRect scissor;
    /* the open pass: its framebuffer (0: none usable, the draws skipped),
     * a read-only depth (no depth or stencil writes) */
    GLuint passFbo;
    bool passBad;
    bool readOnlyDepth;
    /* the dynamic groups (vk_cmd.c's model): set since the bind, given
     * since a bind of a pipeline with the group static, wanted, given */
    uint32_t dynSet, dynValid;
    GlDepthDyn depthWant, depthHave;
    GlBlendDyn blendWant, blendHave;
    /* the bind cache (docs/port/RHI.md "The bind cache"): the dynamic
     * groups set since the last draw (RhiStats.stateSetsSkipped counts
     * their commands found in force, gl_count_dynamic) */
    uint32_t dynFresh;
    /* the open pass's attachments whose store is DONT_CARE (colour i as
     * bit i, the depth as bit 8, the stencil as bit 9): invalidated at its
     * end (gl_cmd.c gl_pass_store_end) */
    uint32_t storeGone;
    uint32_t storeInt; /* of storeGone's colour bits, the integer targets */
    /* a release candidate's ICO_RHI_GL_L3_DEPTH=invalidate (gl_price.h): the
       open pass's depth (bit 0) and stencil (bit 1) loaded, and written by a
       draw of it */
    uint8_t dsLoaded, dsWritten;
    /* the passes begun in the list (the tests' ICO_GL_FAKE_FIRST_PASS_DUAL
       and the second-source guard's lines, gl_cmd.c) */
    uint32_t passNo;
    /* the second-source guard (gl_cmd.c, rhi.h rhi_guard_dual_no_depth):
       the open pass's colour targets where it has no depth and a scratch
       one can be attached (guardCount 0: not such a pass), their size, and
       whether the scratch depth is attached */
    struct GlTexture *guardColour[RHI_MAX_COLOR_TARGETS];
    uint32_t guardCount, guardW, guardH;
    bool guardDepth;
    uint32_t passDraws; /* the open pass's draws so far (the guard's "split" count) */
    bool passDual;      /* the open pass counted in RhiStats.dualNoDepthPasses */
} GlCmdList;

/* ---------------------------------------------------- deferred deletes
 * GL keeps an object alive while queued commands use it, but its name can
 * be handed out again at once; a bind group made earlier in the frame
 * holds names, so deletes wait for the slot's recycle (rhi_wait_frame). */
enum {
    GL_GARBAGE_BUFFER = 0,
    GL_GARBAGE_TEXTURE,
    GL_GARBAGE_SAMPLER,
    GL_GARBAGE_PROGRAM,
    GL_GARBAGE_PIPELINE, /* a program pipeline object */
    GL_GARBAGE_VAO,
    GL_GARBAGE_FRAMEBUFFER,
    GL_GARBAGE_KINDS
};

typedef struct GlGarbage {
    uint8_t kind;
    GLuint name;
} GlGarbage;

/* --------------------------------------------------------- frame slot */
typedef struct GlFrame {
    GLsync fence;    /* placed by the slot's last submit (gl_frame_fence) */
    bool needFinish; /* a submit's glFenceSync failed: the recycle waits with glFinish */
    GlCmdList lists[GL_MAX_CMD_LISTS];
    uint32_t listCount;
    /* the transient bind groups and their entries */
    GlBindGroup *groups;
    uint32_t groupCount, groupCap;
    GlBindEntry *entries;
    uint32_t entryCount, entryCap;
    GlGarbage *garbage;
    uint32_t garbageCount, garbageCap;
    /* GPU timestamps: a query object per index, made at its first use;
     * the indices written this frame */
    GLuint tsQuery[RHI_MAX_TIMESTAMPS];
    uint32_t tsWritten[RHI_TIMESTAMP_WORDS];
    /* each index written with RHI_TIMESTAMP_ISSUE_TIME, its issue time: the
     * GL time when the stamp and every command before it had been handed
     * over (glGetInteger64v GL_TIMESTAMP, ARB_timer_query's latency
     * measure); the stamps written without it; the indices in the order
     * written (gl_device.c gl_collect_busy) */
    uint64_t tsIssued[RHI_MAX_TIMESTAMPS];
    uint32_t tsNoIssue;
    uint8_t tsOrder[RHI_MAX_TIMESTAMPS];
    uint32_t tsOrderCount;
} GlFrame;

/* --------------------------------------------------------------- device */
/* gl_start_screen.c's state, cleared with g_gl at rhi_init: the set's
 * shader in hand and its size (RhiShaderDesc.planIndex, planTotal), when
 * the set began, the screens drawn, the last one's end and the slowest,
 * whether the draws during a compile were turned off (a slow one), the
 * set over (the first command list or pipeline), ICO_GL_START_SCREEN read
 * and off */
typedef struct GlStartScreen {
    uint32_t index, total, drawn;
    uint64_t startNs, lastNs, slowestNs;
    uint64_t heldNs, idleNs; /* the compile in hand (gl_start_screen_wait) */
    bool noWaitDraws, ended, envRead, off;
    /* the slow draws during compiles so far, and the shader whose compile
       had the last one (no second try in it) */
    uint32_t slowDraws, slowIndex;
    uint32_t tries; /* draws tried during a compile after the draws there went off */
} GlStartScreen;

typedef struct GlState {
    bool initialised;
    RhiLimits limits;
    char adapterName[160];
    char driverText[320];
    char versionText[160];
    int major, minor; /* GL_MAJOR_VERSION, GL_MINOR_VERSION */
    bool core;        /* a core profile context */
    /* the 4.3 core request was refused and a 4.2 core one asked for
     * (gl_device.c gl_create_context); the shaders whose #version line was
     * rewritten for a 4.2 context (gl_resource.c rhi_create_shader) */
    bool refused43;
    uint32_t glslRewritten;

    /* the context and the window it is current on */
    SDL_GLContext context;
    SDL_Window *window;    /* the game's window (RhiDeviceDesc.sdlWindow), NULL headless */
    SDL_Window *ownWindow; /* the hidden 1x1 window of a headless device */
    bool ownVideo;         /* rhi_init started SDL's video subsystem */

    /* extensions and limits the other files read */
    bool hasTextureBarrier; /* glTextureBarrier (4.5 or ARB_texture_barrier) */
    bool hasInterlock;      /* ARB_fragment_shader_interlock */
    bool hasAnisotropy;     /* GL_MAX_TEXTURE_MAX_ANISOTROPY (4.6 or the extensions) */
    bool hasTimerQuery;
    bool hasMultiBind; /* glBindBuffersRange (4.4 or ARB_multi_bind) */
    bool hasS3tc, hasBptc;
    GLint uboAlign, ssboAlign; /* the offset alignments of uniform and storage ranges */
    GLint maxUniformBlockSize;
    GLint maxImageUnits;

    /* the debug output (KHR_debug, RhiDeviceDesc.debugLayers) */
    bool debug;
    uint32_t debugErrors, debugOther;
    uint32_t labelDepth; /* debug groups open (rhi_cmd_begin_label) */
    GLint maxLabelDepth;

    /* frames */
    GlFrame frames[RHI_FRAMES_IN_FLIGHT];
    uint64_t frameIndex;
    uint64_t listSerial;

    /* objects (d3d12_plan.h's pools: id = (generation << 20) | (index + 1)) */
    D3dpPool buffers, textures, samplers, shaders, layouts, pipelines;

    /* scratch framebuffers: a read and a draw one for readbacks, copies,
     * resolves and the present's blit */
    GLuint scratchRead, scratchDraw;
    /* a zeroed buffer for uniform and storage slots without a usable
     * binding (gl_resource.c, made at the first need) */
    GLuint nullBuffer;

    /* the swapchain (gl_swapchain.c): the backbuffer texture's id, its
     * size, the vsync asked for; absent headless and after
     * rhi_release_surface */
    uint32_t backbuffer;
    uint32_t swapWidth, swapHeight;
    bool vsync;
    bool wholePictures; /* gl_swap_watch.h gl_swap_whole_pictures, as the swapchain was made */
    bool surface;       /* a window to present to */
    bool hadSurface;    /* rhi_swapchain_format keeps RGBA8 after a release */
    bool acquired;      /* rhi_acquire_backbuffer since the last present */
    bool presentShown;  /* rhi_present_shown */
    bool preferMailbox, exclusiveFullscreen;
    uint64_t swapchains, presents, presentNs, acquireNs;

    /* GPU timestamps (ARB_timer_query): the last recycled slot's, in ns,
     * and its busy clock (rhi_read_timestamps_busy, gl_collect_busy) */
    bool timestamps;
    uint64_t tsResult[RHI_MAX_TIMESTAMPS];
    uint32_t tsCount;
    uint64_t tsBusy[RHI_MAX_TIMESTAMPS];
    uint32_t tsBusyCount;

    /* rhi_set_submit_tag (kept for the logs) */
    uint32_t tagReplay, tagFrame;

    /* RhiStats: the counts the other files keep at the Vulkan backend's
     * points, and the fence waits */
    RhiStats counts;
    uint64_t fenceWaits, fenceWaitNs;

    /* the window's wait hooks (rhi.h RhiWaitHooks, RhiDeviceDesc.waits),
     * copied at rhi_init; hasWaits false for the tests and tools */
    RhiWaitHooks waits;
    bool hasWaits;
    /* the driver said so, or a fence did not signal in the time an OpenGL
     * driver is given (gl_wait_fence, rhi_patience.h): the device counts as
     * lost (rhi_device_lost), no wait is made again */
    bool lost;
    /* the programs' compiles are finished with a draw of their own when a
     * pipeline is made (gl_warm.c): the driver would compile at the first
     * draw, unannounced */
    bool warm;
    uint64_t presentAtNs; /* the last present's return (rhi_patience_picture) */
    /* the shader compiles (gl_compile.c): the compile thread, NULL when the
     * compiles run on the calling thread; KHR_parallel_shader_compile used
     * there instead; a compile the driver stalled in (the device's start
     * fails: every later compile returns none) and its name; the count and
     * the longest */
    struct GlCompiler *compiler;
    bool parallelKhr;
    bool compileStalled;
    char stalledName[96];
    uint32_t compiles;
    uint64_t compileNs, compileLongestNs, compileCpuNs;
    char compileLongestName[96];
    /* the compiles asked for after a stalled one (none tried) */
    uint32_t notTried;
    /* the after-the-start compile thread (gl_compile_later_post), made at
     * its first module; laterStalled: given up on or not made (the rest
     * compiled when made); the modules queued, taken by a pipeline made or
     * failed, the takes that waited and their time */
    struct GlCompiler *later;
    bool laterStalled;
    uint32_t laterPosted, laterMade, laterFailed, laterWaits;
    uint64_t laterWaitNs;
    /* the progress screen while the start-up set compiles (gl_start_screen.c) */
    GlStartScreen screen;
    /* OpenGL ES (gl_device.c): the 3.2 request refused and 3.1 asked for;
     * depth read by glReadPixels (GL_NV_read_depth), else by a draw
     * (gl_es_read.c) and the draws made; the gpu_shader5 extension written
     * for `precise` on 3.1 (gl_es_needs.c's pick); the shaders whose
     * #version line was rewritten for 3.1; the vertex shaders' storage
     * blocks (GL_MAX_VERTEX_SHADER_STORAGE_BLOCKS, or ICO_GL_FAKE_VERTEX_SSBO) */
    bool refused32;
    bool hasReadDepth;
    uint32_t esDepthDraws;
    const char *esGpuShader5;
    uint32_t glslEsRewritten;
    GLint vertexStorageBlocks;
    /* OpenGL ES replacements in use (gl_es_fall.c, GL_ES_FALL_*: what the
     * device lacks, chosen at the start) and the vertex textures' width
     * (1 << esFallShift texels) */
    unsigned esFall;
    unsigned esFallShift;
    /* OpenGL ES: glMemoryBarrier(GL_ALL_BARRIER_BITS) after each copy of a
     * texture into a buffer (gl_es_read.c's record copy self-test: set
     * when the copies read without it differed and with it did not) */
    bool esPackBarrier;
    /* OpenGL ES without texture views: a depth-stencil texture's stencil
     * read through the texture itself, its GL_DEPTH_STENCIL_TEXTURE_MODE
     * switched at the bind (RhiLimits.stencilView; gl_device.c
     * gl_stencil_mode_limit, gl_cmd.c gl_ds_mode) */
    bool stencilByMode;
    /* OpenGL ES's local read by the non-coherent framebuffer fetch
     * (ICO_RHI_GL_LOCAL_READ=noncoherent, gl_es_local.c):
     * GL_FRAMEBUFFER_FETCH_NONCOHERENT_QCOM enabled for the run and
     * rhi_cmd_local_read_barrier a glFramebufferFetchBarrierQCOM */
    bool localNonCoherent;
} GlState;

#define GL_DS_MODE_DEPTH 1u
#define GL_DS_MODE_STENCIL 2u

extern GlState g_gl;

/* OpenGL ES's GL calls by class, a picture's mean in a line every 10 s
 * (gl_cmd.c gl_calls_picture, from rhi_present): gl_calls_begin returns 0
 * off OpenGL ES, gl_calls_end adds the class's count and time from it */
enum {
    GL_CALL_DRAW,
    GL_CALL_BIND,
    GL_CALL_UPLOAD,
    GL_CALL_READ,
    GL_CALL_QUERY,
    GL_CALL_PASS,   /* a render pass's begin (framebuffer, clears) and its end */
    GL_CALL_COPY,   /* a copy or resolve between textures */
    GL_CALL_SUBMIT, /* a list's fence and flush: the commands handed to the driver */
    GL_CALL_COUNT
};

uint64_t gl_calls_begin(void);
void gl_calls_end(int cls, uint64_t t0);
void gl_calls_picture(void);
/* the window's swap (gl_swapchain.c, OpenGL ES): what the frame slots' fences
   say around it (gl_swap_note.h) */
void gl_swap_note_begin(void);
void gl_swap_note_end(uint64_t swapNs);
/* a device begins (rhi_init): its counters are at 0, the line's baselines are
   the one before's (an API switched to and back) */
void gl_calls_forget(void);
/* gl_cmd.c: a render pass's end and a timestamp, for the 10 s line's pass
   counts (OpenGL ES) */
void gl_passes_end(void);
void gl_passes_stamp(void);

#define GL_LOG(...)                                                                                \
    do {                                                                                           \
        fprintf(stderr, "rhi_gl: " __VA_ARGS__);                                                   \
        fputc('\n', stderr);                                                                       \
    } while (0)

/* GL_LOG written out at once: stderr is fully buffered on Windows
 * (port/platform/host_config.c ico_host_redirect_output) and flushed by the
 * host loop once a vsync, so a hang inside the driver (a context's start, a
 * shader compile) would keep the line in the buffer; the start lines and
 * the compile's lines go this way. */
#define GL_LOG_DIRECT(...)                                                                         \
    do {                                                                                           \
        GL_LOG(__VA_ARGS__);                                                                       \
        fflush(stderr);                                                                            \
    } while (0)

/* A rate for repeated failure lines: true for the first 8 of a counter,
 * then for every 100th (*n counts every call). */
static inline bool gl_log_rate(uint32_t *n)
{
    const uint32_t k = ++*n;
    return k <= 8u || k % 100u == 0u;
}

static inline uint64_t gl_now_ns(void)
{
    return SDL_GetTicksNS();
}

static inline GlFrame *gl_cur_frame(void)
{
    return &g_gl.frames[g_gl.frameIndex % RHI_FRAMES_IN_FLIGHT];
}

/* the frame tag of transient handles (command lists, bind groups) */
static inline uint32_t gl_frame_tag(void)
{
    return (uint32_t)(g_gl.frameIndex & D3DP_GEN_MASK);
}

/* gl_device.c */
/* A command list of the current frame (rhi_begin_commands hands out
 * (frame tag << 20) | (index + 1) for lists[index]), NULL for any other id. */
GlCmdList *gl_get_cmd(RhiCommandList cl);
/* After a submit's commands: the slot's fence (glFenceSync, then glFlush),
 * replacing an earlier one of the same frame; rhi_submit calls it. */
void gl_frame_fence(void);
/* Waits for a fence of the backend's own, as a frame's is waited for (the
 * window's pump between slices, the driver's time, rhi_patience.h); what
 * names it in the lines; the time held in ns.  g_gl.lost where the driver
 * is gone.  holdNs: the tests' slow driver, the fence taken as not signalled
 * for that long (0 none). */
uint64_t gl_wait_fence(GLsync s, const char *what, uint64_t holdNs);
/* True when the context offers an extension (GL_EXTENSIONS, GetStringi). */
bool gl_has_extension(const char *name);
/* Drains glGetError after a step of the backend's own (create, readback):
 * logs "rhi_gl: <what>: GL error 0x...." (rate-limited) and returns false
 * when there was one. */
bool gl_check(const char *what);

/* gl_resource.c */
GlBuffer *gl_get_buffer(RhiBuffer b);
GlTexture *gl_get_texture(RhiTexture t);
GlSampler *gl_get_sampler(RhiSampler s);
GlShader *gl_get_shader(RhiShader s);
GlLayout *gl_get_layout(RhiBindGroupLayout l);
GlBindGroup *gl_get_bind_group(RhiBindGroup g);

/* the entries of a bind group of the current frame */
static inline const GlBindEntry *gl_bind_entries(const GlBindGroup *g)
{
    return &gl_cur_frame()->entries[g->first];
}

/* OpenGL ES's draw clock (gl_cmd.c): a frame slot's turn begins
 * (rhi_wait_frame) */
void gl_draw_clock_frame(void);
/* A GL name deleted when the current frame slot is recycled. */
void gl_defer(uint8_t kind, GLuint name);
/* A fresh name with a texture's storage (its levels) and sampling state
 * (gl_cmd.c gl_tex_rename), 0 where GL refused it. */
GLuint gl_texture_storage_again(const GlTexture *t);
/* gl_resource.c: the stencil read by the texture's own mode, probed (a
 * 1x1 depth-stencil texture switched to GL_STENCIL_INDEX and back) */
bool gl_stencil_mode_probe(char *why, size_t whySize);
/* gl_cmd.c: the depth mode put back before a depth read outside the bind loop */
void gl_ds_mode_depth(GlTexture *t);
/* Runs a slot's deferred deletes. */
void gl_destroy_garbage(GlFrame *f);
/* The backbuffer texture (gl_swapchain.c): made and released outside the
 * deferred path (the device is idle). */
uint32_t gl_register_backbuffer(uint32_t w, uint32_t h);
void gl_release_backbuffer(uint32_t id);
/* rhi_shutdown: every object still alive */
void gl_release_all_objects(void);

/* gl_cmd.c: a texture's GL name is about to be deleted (its deferred
 * delete runs): the framebuffers the command code keeps for it go. */
void gl_fbo_forget_texture(GLuint name);
/* gl_cmd.c: nothing bound at the binding points the bind groups use is
 * taken as known (a buffer, texture or sampler is about to be deleted:
 * OpenGL unbinds it and may hand its name out again). */
void gl_forget_units(void);
/* gl_cmd.c: the command state at rhi_init (after the device defaults) and
 * at rhi_shutdown (its cached framebuffers deleted while the context is
 * current). */
void gl_cmd_init(void);
void gl_cmd_shutdown(void);

/* gl_pipeline.c: the OpenGL values of the RHI's fixed-function enums
 * (shared with gl_cmd.c's dynamic state) */
GLenum gl_blend_factor(RhiBlendFactor f);
GLenum gl_blend_op(RhiBlendOp op);
GLenum gl_compare(RhiCompare c);
GLenum gl_stencil_op(RhiStencilOp op);

/* gl_warm.c: a pipeline's first draw made when the pipeline is, on a
 * driver that finishes the compile only there (its header says which and
 * why).  gl_warm_init at rhi_init (the device's name known, its line);
 * gl_warm_pipeline after a pipeline is made; gl_warm_shutdown with the
 * context current (its line with the counts). */
void gl_warm_init(void);
void gl_warm_pipeline(uint32_t pipelineId, const char *name, uint32_t textBytes);
void gl_warm_shutdown(void);
/* gl_cmd.c, around a draw's (p) or a copy's (NULL) own call where g_gl.warm:
 * the longest one kept for RhiStats.slowCallTake */
uint64_t gl_warm_call_begin(const GlPipeline *p);
void gl_warm_call_end(const GlPipeline *p, uint64_t t0);
/* a point drawn with blending on and a plain function (ONE, ONE) into a
 * target of its own (gl_cmd.c gl_host_blend says why); false: it could not
 * be made */
bool gl_warm_plain_draw(void);
/* gl_cmd.c, for gl_warm.c: three vertices drawn with the pipeline's own
 * state into fbo (w x h), every uniform and storage point and vertex buffer
 * holding zeros (the storage a shader writes: sink), outside the command
 * lists: an open list binds its own again at its next command; fbo 0: only
 * that, nothing drawn.  false when nothing was drawn */
bool gl_cmd_warm_draw(uint32_t pipelineId, GLuint fbo, uint32_t w, uint32_t h, GLuint zeros,
                      GLuint sink, uint32_t bytes);

/* gl_swapchain.c */
/* gl_compile.c: the shader compiles.  gl_compile_init at the end of
 * rhi_init (the device's context current, on the window): with the window's
 * wait hooks a compile thread with a context of the same share group, else
 * KHR_parallel_shader_compile where offered, else nothing (the calling
 * thread compiles, as the tests and tools do); its line says which.
 * gl_compile_shutdown in rhi_shutdown before the context goes (an
 * abandoned thread is left as it is).  gl_compile_program makes a separable
 * program of one stage from text (taken: freed here) and returns it (0
 * none), *linked its link status and log its info log when not linked; a
 * compile past the hooks' limit is abandoned (gl_compile.c) and every
 * later call returns 0 at once. */
void gl_compile_init(void);
void gl_compile_shutdown(void);
GLuint gl_compile_program(GLenum type, char *text, const char *name, GLint *linked, char *log,
                          size_t logSize, uint32_t planIndex);
/* After the start (RhiShaderDesc.later, gl_compile.c's header):
 * gl_compile_later_post queues text (taken) on the after-the-start thread
 * and returns its job, or NULL (no compile thread, a stalled start, not the
 * window's thread at the first one: the caller compiles it now);
 * gl_compile_later_take waits for the job's end where it has not ended
 * (moved to the front of the queue; the same pump and limit), consumes the
 * job and returns the linked program (0: failed, logged);
 * gl_compile_later_forget consumes a job nobody will take (the shader
 * destroyed, the device's end), its program deleted. */
struct GlJob *gl_compile_later_post(GLenum type, char *text, const char *name);
GLuint gl_compile_later_take(struct GlJob *job);
void gl_compile_later_forget(struct GlJob *job);

bool gl_swapchain_create(uint32_t w, uint32_t h, bool vsync);
void gl_swapchain_destroy(void);
/* after SDL_GL_CreateContext for any context beside the device's, the
 * device's current again on the calling thread: the swap interval vsync asks
 * for set again and logged ("swap interval 1 asked again after <after> ...");
 * nothing without a swapchain */
void gl_swap_interval_again(const char *after);
/* vsync on with swaps that never wait for the display (interval 0), the game
 * keeping to the display's rate itself: Wayland (gl_swap_watch.h), or a
 * release candidate's price (gl_price.h ICO_RHI_GL_SWAP=0).  What
 * rhi_present_mailbox, the present mode's name and
 * RhiStats.fenceWaitsHoldDisplay answer by */
bool gl_swap_unwaited(void);

/* gl_start_screen.c: the progress screen while the start-up shader set
 * compiles (the file's header says how and when).  gl_start_screen_shader
 * before shader index of total of the set compiles (rhi_create_shader;
 * index 0: not of the set, nothing); gl_start_screen_wait between the
 * compile's wait slices (gl_compile.c); gl_start_screen_end at the device's
 * first command list or pipeline (the set's line; no screen after it). */
void gl_start_screen_shader(uint32_t index, uint32_t total);
/* heldNs: the compile in hand so far; idleNs: the time without progress in
 * it (gl_cpu_clock.h), for the screen's second line */
void gl_start_screen_wait(uint64_t heldNs, uint64_t idleNs);
void gl_start_screen_end(void);
/* gl_cmd.c: colour attachment 0's write mask opened through the command
 * code's raster cache (the start screen's clears of framebuffer 0) */
void gl_cmd_open_colour_mask(void);

/* gl_cmd.c: the backend is about to draw on its own (gl_es_read.c's depth
 * read): the program pipeline and vertex array the command code shadows
 * become unknown, the raster state OpenGL's defaults (no blend, every
 * channel, no depth or stencil test), rasterizer discard off, the active
 * list's viewport and scissor given again at its next use. */
void gl_cmd_backend_draw(void);

/* ------------------------------------------------------- OpenGL ES reads
 * gl_es_read.c (its header says how).  gl_es_depth_draw: the depth texture
 * (w x h, single-sampled) drawn into the backend's RGBA8 target as the
 * float's bytes; true leaves that target bound as GL_READ_FRAMEBUFFER for a
 * glReadPixels(GL_RGBA, GL_UNSIGNED_BYTE) of any region inside w x h.
 * gl_es_read_colour / _to_buffer: a colour region of the bound read
 * framebuffer, of RhiFormat f, into client memory (rows dstPitch apart) or
 * a buffer (rows rowPitch apart from offset), tight where OpenGL ES allows,
 * else wide and narrowed.  gl_es_viewport: viewport 0 (GL_OES_viewport_array,
 * else whole pixels, a fraction logged once).  gl_es_read_shutdown: its
 * objects, the context current. */
bool gl_es_depth_draw(GLuint depthTex, uint32_t w, uint32_t h);
/* gl_es_read.c: the storage read self-test (OpenGL ES), logged */
void gl_es_storage_read_test(uint32_t presentNo);
/* gl_es_read.c: the record copy self-test (OpenGL ES), logged; sets
   g_gl.esPackBarrier */
void gl_es_record_copy_test(uint32_t presentNo);
void gl_es_read_impl(GLenum *format, GLenum *type);
/* gl_es_local.c: OpenGL ES's local read (the framebuffer fetch, coherent)
   held to its start-up self-test: true where taken, else why not in why */
bool gl_es_local_read_test(char *why, size_t whySize);
/* gl_es_fix.c: an ES text's rewrite, ICO_RHI_GL_TEXT_FIX's and the
 * module's own (RhiShaderDesc.textFix, RHI_TEXT_FIX_*), and the tests'
 * ICO_GL_FAKE_FETCH_OFFSET (the text freed and a new one returned, or the
 * text itself; NULL: no memory) */
char *gl_es_text_fix(char *text, const char *name, uint32_t asked);
bool gl_es_read_colour(RhiFormat f, int32_t x, int32_t y, uint32_t w, uint32_t h, void *dst,
                       size_t dstPitch);
bool gl_es_read_colour_to_buffer(RhiFormat f, int32_t x, int32_t y, uint32_t w, uint32_t h,
                                 GLuint buffer, uint64_t offset, uint32_t rowPitch);
void gl_es_viewport(float x, float y, float w, float h);

/* gl_resource.c: the stencil read through a view (RhiLimits.stencilView)
 * probed on a 1x1 depth-stencil texture at the device's start, each step's
 * error read apart: false with the refusing step and its error in why
 * (no GL error left behind, none counted as the device's) */
bool gl_stencil_view_probe(char *why, size_t whySize);
void gl_es_read_shutdown(void);

/* OpenGL ES read copies (gl_es_readcopy.c, its header says why and how):
 *   gl_es_read_copy_test  at the device's start (gl_device.c, ES alone):
 *       the self-test, ICO_RHI_GL_READ_COPY=0's off line; logged once;
 *   gl_es_read_copy  an RGBA8 colour region into a persistently mapped
 *       READBACK buffer by a compute dispatch (no glReadPixels, no CPU
 *       wait); false where not taken (the caller reads by glReadPixels);
 *   gl_es_read_copy_depth  the same for a depth texture's region (D32F,
 *       D32F_S8: the floats' bits, as the depth's draw and glReadPixels
 *       give), behind its own self-test; false where not taken (the
 *       caller takes the depth's draw);
 *   gl_es_read_note  a read-back call's time by its source texture's name
 *       (gl_cmd.c, gl_resource.c), t0 from gl_calls_begin, cpu0 the
 *       calling thread's CPU clock from gl_es_read_cpu0 (0: none): the
 *       wall time against the thread's own CPU says whether the call
 *       slept in the driver or worked;
 *   gl_es_read_names_line  the 10 s line beside the GL calls' line. */
void gl_es_read_copy_test(void);
bool gl_es_read_copy(const GlTexture *t, RhiRect region, const GlBuffer *db, uint64_t dstOffset,
                     uint32_t rowPitch);
uint64_t gl_es_read_cpu0(void);
void gl_es_read_note(RhiTexture src, uint64_t t0, uint64_t cpu0, uint32_t w, uint32_t h);
void gl_es_read_names_line(double pics);
void gl_es_read_copy_shutdown(void);
bool gl_es_read_copy_depth(GlTexture *t, RhiRect region, const GlBuffer *db, uint64_t dstOffset,
                           uint32_t rowPitch);

/* gl_pipeline.c, OpenGL ES: the programs a pipeline of the vertex shader
 * vsId and the fragment shader fsId (0: none) draws with, their varyings
 * made to match (gl_es_iface.h; the pairs kept until a shader of theirs
 * goes); false when a padded program was not made, or when the two texts'
 * #version lines differ (gl_es_iface.h gl_es_text_version: OpenGL ES's one
 * version rule; logged); *vsVer and *fsVer the texts' versions.
 * gl_es_pairs_forget: the pairs of a shader being destroyed, their own
 * programs deferred; gl_es_pairs_release: every pair (rhi_shutdown, the
 * context current). */
bool gl_es_pair_programs(uint32_t vsId, const GlShader *vs, uint32_t fsId, const GlShader *fs,
                         const char *name, GLuint *vsProg, GLuint *fsProg, int *vsVer, int *fsVer);
void gl_es_pairs_forget(uint32_t shaderId);
/* the version rule's check (gl_pipeline.c, logged when they differ) */
bool gl_es_versions_agree(const char *name, int vsVer, int fsVer, const char *fsName);
/* gl_pipeline.c: the program pipeline of two programs and the VAO of a vertex layout, shared by
 * every pipeline with the same ones (made at the first, counted by reference); a release
 * deletes the object with its last pipeline (deferred: past the frames in flight); the
 * shutdown's (gl_resource.c) at once; the counts for the GL binds line (gl_cmd.c) */
GLuint gl_share_ppo(GLuint vsProg, GLuint fsProg);
GLuint gl_share_vao(const RhiPipelineDesc *d, bool *made);
void gl_unshare_ppo(GLuint ppo, bool deferred);
void gl_unshare_vao(GLuint vao, bool deferred);
void gl_share_release(GLuint ppo, GLuint vao);
void gl_share_counts(uint64_t *ppoShared, uint64_t *vaoShared, uint64_t *made, uint32_t *ppos,
                     uint32_t *vaos);
void gl_es_pairs_release(void);

/* gl_swapchain.c: the default framebuffer's back buffer as the draw buffer
 * (glDrawBuffer(GL_BACK); glDrawBuffers on OpenGL ES) */
void gl_draw_back(void);

/* gl_binprog.c: the program cache (gl_bincache.h; docs/port/
 * RHI_GL_COMPILES.md, "Between runs").  A separable program of one stage
 * is made in two steps on the thread that compiles it, with the entry
 * points of GlProgFns (a compile thread keeps its own copy: glf is cleared
 * at rhi_shutdown):
 *  - gl_prog_begin: with the cache on, the program loaded from the cache
 *    by the key of its final text, stage and link word, whatever build
 *    made it (glProgramBinary; hit true), a
 *    binary the driver refuses dropped, counted and logged (the first 8),
 *    else compiled by hand (glCreateShader, glCompileShader, a program
 *    separable with GL_PROGRAM_BINARY_RETRIEVABLE_HINT, attached and
 *    linked: glCreateShaderProgramv links inside, too late for the hint);
 *    with the cache off, glCreateShaderProgramv as before;
 *  - between the two the driver may still compile (KHR_parallel_shader_
 *    compile: GL_COMPLETION_STATUS_KHR polled);
 *  - gl_prog_end: the link status, the log (the shader's and the
 *    program's, as glCreateShaderProgramv gives them) where not linked, and
 *    a linked program's binary kept in the cache; the program (0 none).
 * gl_binprog_open (rhi_init, the context current: the driver's strings and
 * formats read, the file loaded, its line), gl_binprog_save (rhi.h
 * rhi_pipeline_cache_save), gl_binprog_close (rhi_shutdown after the compile
 * threads: written when anything is new, then freed). */
typedef struct GlProgFns {
    PFNGLCREATESHADERPROGRAMVPROC CreateShaderProgramv;
    PFNGLCREATESHADERPROC CreateShader;
    PFNGLSHADERSOURCEPROC ShaderSource;
    PFNGLCOMPILESHADERPROC CompileShader;
    PFNGLGETSHADERIVPROC GetShaderiv;
    PFNGLGETSHADERINFOLOGPROC GetShaderInfoLog;
    PFNGLDELETESHADERPROC DeleteShader;
    PFNGLCREATEPROGRAMPROC CreateProgram;
    PFNGLATTACHSHADERPROC AttachShader;
    PFNGLDETACHSHADERPROC DetachShader;
    PFNGLLINKPROGRAMPROC LinkProgram;
    PFNGLPROGRAMPARAMETERIPROC ProgramParameteri;
    PFNGLGETPROGRAMIVPROC GetProgramiv;
    PFNGLGETPROGRAMINFOLOGPROC GetProgramInfoLog;
    PFNGLDELETEPROGRAMPROC DeleteProgram;
    PFNGLGETPROGRAMBINARYPROC GetProgramBinary;
    PFNGLPROGRAMBINARYPROC ProgramBinary;
    PFNGLGETERRORPROC GetError;
} GlProgFns;

typedef struct GlProgBuild {
    GLuint program, shader;
    bool hit;   /* loaded from the cache */
    bool keyed; /* the cache was on at the begin: the key and gen hold */
    uint64_t h1, h2;
    uint32_t len, stage, gen;
    uint64_t t0;
    char name[96];
    uint32_t link; /* the key's link word (gl_bincache.h) */
} GlProgBuild;

void gl_prog_fns(GlProgFns *f);
void gl_prog_begin(const GlProgFns *f, GLenum type, const char *text, const char *name,
                   GlProgBuild *b);
GLuint gl_prog_end(const GlProgFns *f, GlProgBuild *b, GLint *linked, char *log, size_t logSize);
/* the cache holds a binary for this text (a compile thread's slow line
   then says it loads one) */
bool gl_binprog_has(GLenum type, const char *text);
void gl_binprog_set_path(const char *path);
/* formats: GL_NUM_PROGRAM_BINARY_FORMATS (0: the cache is off) */
void gl_binprog_open(int formats);
bool gl_binprog_save(bool atExit);
void gl_binprog_close(void);
bool gl_binprog_loaded(void);
uint64_t gl_binprog_size(void);
bool gl_binprog_on(void);

/* gl_es_fall.c: the OpenGL ES replacements for a device that lacks a
 * feature (docs/port/BACKENDS.md, "OpenGL ES", "Replacements"), each used
 * only where the requirement check found it missing (gl_es_needs.h
 * CLS_REPLACE), no setting:
 *   GL_ES_FALL_NOPERSPECTIVE, _VERTEX_BLOCKS  the shader text
 *       rewrites (gl_glsl.h rhi_gl_glsl_es_fall), at rhi_create_shader;
 *   GL_ES_FALL_BUFFER_COPIES  no GL_EXT_buffer_storage: mutable buffers,
 *       a CPU copy per UPLOAD and READBACK buffer, the written ranges sent
 *       (glBufferSubData) before the draws and copies that read them, a
 *       READBACK buffer copied out at each rhi_map_buffer.
 * The vertex textures (_VERTEX_BLOCKS) hold each buffer a rewritten vertex
 * program reads, kept to the buffer's bytes by copies from the buffer
 * (glTexSubImage2D from GL_PIXEL_UNPACK_BUFFER) of the ranges written since,
 * before each draw that reads them.  The bytes sent either way are counted
 * in RhiStats.uploadWriteBytes. */
#define GL_ES_FALL_NOPERSPECTIVE RHI_GL_ES_FALL_NOPERSPECTIVE
#define GL_ES_FALL_VERTEX_BLOCKS RHI_GL_ES_FALL_VERTEX_BLOCKS
#define GL_ES_FALL_BUFFER_COPIES (1u << 8)
/* the vertex textures as buffer textures over the buffers themselves (no
 * copies: where the blocks are replaced and the context has texture
 * buffers), and the VU
 * record alone read through one where the vertex storage blocks suffice
 * (ICO_RHI_GL_RECORD_TEX=1); gl_es_fall.c gl_es_fall_switches */
#define GL_ES_FALL_BUFFER_TEX (1u << 9)
#define GL_ES_FALL_RECORD_TEX (1u << 10)
/* at the start (the requirements judged): what the device lacks, logged a
 * line each; false when a replacement cannot run on this device (the
 * line says why: the start is refused) */
bool gl_es_fall_start(unsigned what);
/* the ES text's rewrites for this device (rhi_create_shader): *points the
 * vertex texture points, *wrapped whether the y negation is in it; NULL
 * (the text freed, a line) when the text cannot be rewritten */
char *gl_es_fall_text(char *text, bool vertex, const char *name, uint32_t *points, bool *wrapped);
/* buffers: made without buffer storage (false: not made, the caller
 * releases), made (any profile: registered by name), destroyed, mapped,
 * noted (rhi_buffer_note_written) */
bool gl_es_fall_buffer_make(GlBuffer *b, uint64_t size);
void gl_es_fall_buffer_made(GlBuffer *b, uint32_t id);
void gl_es_fall_buffer_gone(GlBuffer *b);
void gl_es_fall_map(GlBuffer *b);
void gl_es_fall_note(GlBuffer *b, uint64_t hi);
/* gl_cmd.c: a storage range bound at an ES point; a draw's buffers (after
 * its binds: the CPU copies' new bytes sent, the vertex textures filled and
 * bound, their bases set); a copy's source read and destination written */
void gl_es_fall_storage_bound(uint32_t point, GLuint name, uint64_t offset, uint64_t size);
void gl_es_fall_draw(const GlCmdList *c, const GlPipeline *p);
/* a draw's vertex and index bytes, from its counts (before the draw call;
 * indexCount 0: not indexed) */
void gl_es_fall_vertices(const GlCmdList *c, const GlPipeline *p, uint32_t first, uint32_t count,
                         uint32_t instances, uint32_t indexCount, int32_t vertexOffset);
void gl_es_fall_read(const GlCmdList *c, GlBuffer *b, uint64_t lo, uint64_t hi);
void gl_es_fall_wrote(GlBuffer *b, uint64_t lo, uint64_t hi);
/* rhi_shutdown: every buffer's copy and texture released (the context
 * current) */
void gl_es_fall_shutdown(void);

/* gl_upload.c: the form of the uploads into textures, measured.  _start: at
 * the device's start, before the first rhi_create_buffer; _map_read: the
 * start chose client memory, so an UPLOAD buffer's mapping is made readable;
 * _form: this upload's, timed from here; _done: to here, a texel format's in one call;
 * _tally: any upload, for the 10 s line, with its whole cost */
enum {
    GL_UPLOAD_NONE = -1,    /* refused: none made */
    GL_UPLOAD_BUFFER,       /* the unpack buffer */
    GL_UPLOAD_CLIENT,       /* client memory, chosen */
    GL_UPLOAD_TRIAL_BUFFER, /* timed for the choice, either form */
    GL_UPLOAD_TRIAL_CLIENT
};

static inline bool gl_upload_client(int form)
{
    return form == GL_UPLOAD_CLIENT || form == GL_UPLOAD_TRIAL_CLIENT;
}

void gl_upload_start(void);
bool gl_upload_map_read(void);
int gl_upload_form(const GlBuffer *sb, const GlFormat *fm, uint32_t rowPitch, uint64_t bytes);
void gl_upload_done(int form);
void gl_upload_tally(int form, uint64_t ns, uint64_t bytes, const GlTexture *t);
/* a picture presented: the uploads' line every 10 s (gl_upload_tally.h) */
void gl_upload_picture_end(void);

/* the tests' ICO_GL_FAKE_POISON_TEXTURES=1 (gl_resource.c): a new texture's colour storage, and
 * the uploads' fresh name (gl_texture_storage_again), cleared to a value no picture holds
 * (magenta at half alpha, the integer words 0xDEAD), so a read of texels nothing wrote differs
 * from the reference on llvmpipe, whose new storage often holds zeros or an old texture's bytes */
void gl_poison_texture(GLuint name, GLenum target, RhiFormat format, uint32_t mips);

#endif /* PORT_RHI_GL_GL_INTERNAL_H */
