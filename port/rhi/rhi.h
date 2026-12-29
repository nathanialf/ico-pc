/* rhi.h: the thin render hardware interface the backends implement.
 *
 * Backends: port/rhi/vk, port/rhi/d3d12; macOS and iOS run the Vulkan one
 * over MoltenVK (cmake/IcoMoltenVK.cmake).  A build may link
 * more than one (Windows: Vulkan and D3D12); rhi_create_backend at the end
 * picks the one the calls below go to (port/rhi/rhi_backend.h).
 * The surface is deliberately small: the game needs about a dozen shader
 * programs, under a hundred pipelines, about fifteen render targets, ring
 * buffers for per-frame vertex and uniform data, and one compute use: the
 * VU record's dispatches (RhiPipelineDesc.compute, rhi_cmd_dispatch,
 * rhi_cmd_buffer_compute_begin / _end; port/render/rd_vu_record.h) on a
 * device whose vertex shaders cannot store (docs/port/RHI.md, "Compute
 * dispatch (the VU record)").
 *
 * Rules for additions:
 *  - Nothing Vulkan-only: no input attachments, no framebuffer feedback
 *    loops, no push descriptors.  Anything added must be expressible in
 *    D3D12 and Metal.
 *  - Resource state transitions are explicit (rhi_cmd_barrier).  The caller
 *    (rd_core) knows the frame graph; backends do not track state.
 *  - All handles are opaque 32-bit ids with a generation; 0 is null.
 *  - Byte layouts (vertex formats, uniform blocks) are fixed by rd_core
 *    and shared with the shaders through port/shaders/shader_consts.h and
 *    its HLSL twins (common.hlsli, vu_common.hlsli).
 */
#ifndef PORT_RHI_RHI_H
#define PORT_RHI_RHI_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "rhi_driver_version.h"
#include "rhi_pipeline_pool.h"

#ifdef RHI_BACKEND_PREFIX

/* compiling a backend: its rhi_* definitions get the backend's prefix */
#include "rhi_backend_names.h"

#endif
#ifdef __cplusplus

extern "C" {
#endif

/* ------------------------------------------------------------- handles */
typedef struct {
    uint32_t id;
} RhiBuffer;

typedef struct {
    uint32_t id;
} RhiTexture;

typedef struct {
    uint32_t id;
} RhiSampler;

typedef struct {
    uint32_t id;
} RhiShader;

typedef struct {
    uint32_t id;
} RhiPipeline;

typedef struct {
    uint32_t id;
} RhiBindGroupLayout;

typedef struct {
    uint32_t id;
} RhiBindGroup;

typedef struct {
    uint32_t id;
} RhiCommandList;

typedef struct {
    uint32_t id;
} RhiFence;

#define RHI_NULL_ID 0u
/* the colour targets of one pass or pipeline: the VU vertex pre-pass's
 * three record planes (port/render/rd_replay_vu.c rd__vu_prepass); every other
 * pass draws into one */
#define RHI_MAX_COLOR_TARGETS 3
#define RHI_MAX_BIND_SLOTS 8
#define RHI_MAX_VERTEX_ATTRS 16 /* the screen-prim planes' vertex has 11 (rd_pipeline.c) */
#define RHI_FRAMES_IN_FLIGHT 2

/* ------------------------------------------------------------- formats */
typedef enum RhiFormat {
    RHI_FMT_UNKNOWN = 0,
    RHI_FMT_RGBA8_UNORM, /* colour targets, textures; alpha holds raw GS alpha (0x80 = 1.0) */
    RHI_FMT_RGBA8_UINT,  /* colour targets for the exact integer blend path (ping-pong passes) */
    RHI_FMT_R8_UNORM,    /* DATE snapshot, font atlas, fog LUT index textures */
    RHI_FMT_R8_UINT,
    RHI_FMT_R16_UINT,
    RHI_FMT_RGBA16F,
    RHI_FMT_D32F,        /* reversed-Z depth */
    RHI_FMT_D32F_S8,     /* reversed-Z depth + stencil (scene target).  The logical scene
                          * depth-stencil format: the Vulkan backend may back it with
                          * D24_UNORM_S8_UINT (24-bit depth) on a device without
                          * D32_SFLOAT_S8_UINT; see RhiLimits.depthStencilFormatName and
                          * depthReadback */
    RHI_FMT_BGRA8_UNORM, /* swapchain */
    /* Texture packs: block-compressed sampled textures (4x4 texel blocks,
     * 8 bytes a block for BC1, 16 for BC2/BC3/BC7), created only when
     * RhiLimits.bcTextures is true (rhi_create_texture refuses them
     * otherwise).  Copy-destination and sampled only, never targets. */
    RHI_FMT_BC1_UNORM,
    RHI_FMT_BC2_UNORM,
    RHI_FMT_BC3_UNORM,
    RHI_FMT_BC7_UNORM,
    /* 32-bit unsigned words: the scene depth's bits copied out of its depth
     * aspect through a buffer, for the fog to read where a depth read fails
     * (rd_fog_path.c).  Sampled (Load only) and copied, never a target. */
    RHI_FMT_R32_UINT,
    /* four 32-bit unsigned words a texel: the VU vertex pre-pass's record
     * planes (port/render/rd_replay_vu.c rd__vu_prepass), a colour target and a
     * copy source, never blended (Vulkan: a colour attachment and sampled
     * on every device, the specification's required format support;
     * D3D12: a render target at feature level 11_0) */
    RHI_FMT_RGBA32_UINT,
    /* four 16-bit unsigned words a texel: the aura's row sums
     * (port/render/rd_aura_box.c, ROWBOX), a colour target and sampled
     * (Load only), never blended (Vulkan: a colour attachment and sampled
     * on every device, the specification's required format support;
     * D3D11 and D3D12 at feature level 10_0 and up; OpenGL 3.0 and
     * OpenGL ES 3.0 colour-renderable) */
    RHI_FMT_RGBA16_UINT,
    RHI_FMT_COUNT
} RhiFormat;

/* The block-compressed formats above. */
static inline bool rhi_format_is_block(RhiFormat f)
{
    return f == RHI_FMT_BC1_UNORM || f == RHI_FMT_BC2_UNORM || f == RHI_FMT_BC3_UNORM ||
           f == RHI_FMT_BC7_UNORM;
}

typedef enum RhiVertexFormat {
    RHI_VTX_F32x1,
    RHI_VTX_F32x2,
    RHI_VTX_F32x3,
    RHI_VTX_F32x4,
    RHI_VTX_U8x4_UNORM,
    RHI_VTX_U8x4_UINT,
    RHI_VTX_U16x2_UINT,
    RHI_VTX_U32x1,
    RHI_VTX_COUNT
} RhiVertexFormat;

/* ------------------------------------------------------------ resources */
typedef enum RhiBufferUsage {
    RHI_BUF_VERTEX = 1 << 0,
    RHI_BUF_INDEX = 1 << 1,
    RHI_BUF_UNIFORM = 1 << 2,
    RHI_BUF_STORAGE_READ = 1 << 3, /* bone matrices, particle arrays */
    RHI_BUF_COPY_SRC = 1 << 4,
    RHI_BUF_COPY_DST = 1 << 5,
    RHI_BUF_READBACK = 1 << 6, /* host-visible, for frame dumps */
    /* written by vertex shaders (RHI_BIND_STORAGE_BUFFER_RW: the VU
     * record's stores, only where RhiLimits.vertexStores) as well as read
     * as RHI_BIND_STORAGE_BUFFER.  Vulkan: the same STORAGE_BUFFER usage
     * (counted as a buffer shaders read); D3D12: ALLOW_UNORDERED_ACCESS */
    RHI_BUF_STORAGE_WRITE = 1 << 7
} RhiBufferUsage;

typedef enum RhiMemory {
    RHI_MEM_DEVICE = 0, /* static: meshes built once at load */
    RHI_MEM_UPLOAD = 1, /* per-frame ring: mapped persistently, written by the CPU */
    RHI_MEM_READBACK = 2
} RhiMemory;

typedef struct RhiBufferDesc {
    uint64_t size;
    uint32_t usage; /* RhiBufferUsage bits */
    RhiMemory memory;
    const char *debugName;
} RhiBufferDesc;

typedef enum RhiTextureUsage {
    RHI_TEX_SAMPLED = 1 << 0,
    RHI_TEX_RENDER_TARGET = 1 << 1,
    RHI_TEX_DEPTH_STENCIL = 1 << 2,
    RHI_TEX_COPY_SRC = 1 << 3,
    RHI_TEX_COPY_DST = 1 << 4,
    /* The destination read (RhiPipelineDesc.dstRead).  STORAGE: the
     * texture can be bound as RHI_BIND_STORAGE_TEXTURE (Vulkan storage
     * image, D3D12 UAV; RGBA8_UNORM only, single-sampled), only with
     * RhiLimits.fragmentInterlock or .rov.  INPUT_ATTACHMENT: a colour
     * target a pass can read as RHI_BIND_INPUT_ATTACHMENT (Vulkan, only
     * with RhiLimits.rasterOrderAttachment; ignored by D3D12). */
    RHI_TEX_STORAGE = 1 << 5,
    RHI_TEX_INPUT_ATTACHMENT = 1 << 6,
    /* an RGBA8_UNORM texture also viewed as RGBA8_UINT (RHI_ASPECT_UINT: the
     * integer texel without a float conversion; Vulkan a mutable-format
     * image with a second view, D3D12 a typeless resource).  A backend
     * without the view leaves RhiLimits.uintView false and ignores the bit. */
    RHI_TEX_UINT_VIEW = 1 << 7,
    /* an attachment that lives inside its passes only: never loaded (its
     * passes CLEAR or DONT_CARE it), never stored (DONT_CARE), never sampled,
     * copied or read back (the bits above but RENDER_TARGET and
     * DEPTH_STENCIL are refused with it), its contents undefined between
     * passes.  Vulkan: VK_IMAGE_USAGE_TRANSIENT_ATTACHMENT_BIT in memory
     * that is lazily allocated where the device has such (a tile-based GPU
     * keeps it in tile memory), refused without RhiLimits.resolveInPass;
     * OpenGL, D3D11 and D3D12 have no such texture (the caller asks for it
     * only where resolveInPass is true). */
    RHI_TEX_TRANSIENT = 1 << 8,
    /* a render target made without the subpass read's shape where the
     * device has it on (RhiLimits.localReadSubpass: Vulkan gives every
     * single-sampled RGBA8_UNORM render target the input-attachment usage
     * and keeps it in GENERAL; vk_resource.c): the usage and layout of a
     * device without the read.  Only for a texture never drawn with a depth
     * target (a pass of the read's class needs the shape); the subpass
     * read's probe's plain twin (port/render/rd_subpass_probe.c).  Ignored
     * everywhere else */
    RHI_TEX_NO_SUBPASS_READ = 1 << 9,
    /* a depth-stencil texture whose stencil nothing reads (a copy of a
     * depth that is only ever sampled as depth: port/render/rd_depth_alone.c):
     * rhi_cmd_copy_texture into it copies its source's depth aspect alone,
     * its stencil left undefined (Vulkan: VkImageCopy's aspect mask DEPTH
     * on both sides).  The other backends ignore the bit and copy both
     * aspects (the same depth).  Only with RHI_FMT_D32F_S8 and COPY_DST */
    RHI_TEX_DEPTH_ALONE = 1 << 10,
    /* one of many small textures of a size (the states of a texture whose
     * content comes back, port/render/rd_tex_phases.c): Vulkan gives up to
     * 16 of them one memory allocation, each its range (vk_resource.c
     * vkr_block_take).  The other backends ignore the bit: their driver or
     * runtime places a texture */
    RHI_TEX_SHARED_MEMORY = 1 << 11
} RhiTextureUsage;

typedef struct RhiTextureDesc {
    uint32_t width, height;
    uint32_t mipLevels; /* levels in the chain (0 or 1: one); the caller uploads each */
    RhiFormat format;
    uint32_t usage; /* RhiTextureUsage bits */
    const char *debugName;
    /* 0 or 1: single-sampled.  2, 4 or 8: multisampled (a count in
     * RhiLimits.msaaCounts), a colour target or depth-stencil with one mip;
     * a shader reads it as Texture2DMS (Load at a sample).  It is never
     * copied (rhi_cmd_copy_texture*) or read back: its colour is resolved
     * (rhi_cmd_resolve_color), its depth read by a shader. */
    uint32_t samples;
} RhiTextureDesc;

/* Views: a depth-stencil texture is sampled as depth (fog, DoF) or, where
 * RhiLimits.stencilView says so, as stencil (the shadow count read in one
 * draw, port/render/rd_replay.c); an RGBA8 target can be viewed as
 * RGB24-with-TA0 by the shader, which is a shader concern, not a view. */
typedef enum RhiViewAspect {
    RHI_ASPECT_COLOR = 0,
    RHI_ASPECT_DEPTH = 1,
    RHI_ASPECT_UINT = 2, /* the RGBA8_UINT view of an RHI_TEX_UINT_VIEW texture */
    /* the stencil of a single-sampled RHI_FMT_D32F_S8 texture made with
     * RHI_TEX_SAMPLED, as unsigned integers (HLSL Texture2D<uint4>, read
     * with Load; no sampler filters it), in RHI_STATE_DEPTH_READ: the 8-bit
     * value in the channel RhiLimits.stencilViewChannel names.  Only where
     * RhiLimits.stencilView; a sampled-texture binding only (never a copy
     * or a readback aspect) */
    RHI_ASPECT_STENCIL = 3
} RhiViewAspect;

typedef enum RhiFilter { RHI_FILTER_NEAREST = 0, RHI_FILTER_LINEAR = 1 } RhiFilter;

typedef enum RhiWrap { RHI_WRAP_REPEAT = 0, RHI_WRAP_CLAMP = 1 } RhiWrap;

typedef struct RhiSamplerDesc {
    RhiFilter mag, min, mip;
    RhiWrap s, t;
    float maxAnisotropy; /* 1.0 in Original */
    float lodBias;       /* Enhanced trilinear only; Original fixes the mip per texture */
    float minLod, maxLod;
} RhiSamplerDesc;

/* ---------------------------------------------------- resource states */
typedef enum RhiState {
    RHI_STATE_UNDEFINED = 0,
    RHI_STATE_RENDER_TARGET,
    RHI_STATE_DEPTH_WRITE,
    RHI_STATE_DEPTH_READ, /* depth test on, no write, also sampleable as depth; stencil is
                           * read-only too: a pass that writes stencil without writing depth
                           * (shadow volumes) uses DEPTH_WRITE with depthWrite = false */
    RHI_STATE_SHADER_READ,
    RHI_STATE_COPY_SRC,
    RHI_STATE_COPY_DST,
    RHI_STATE_PRESENT,
    /* bound as RHI_BIND_STORAGE_TEXTURE (read and written by fragment
     * shaders: Vulkan GENERAL, D3D12 UNORDERED_ACCESS); the texture is no
     * colour attachment while in it */
    RHI_STATE_STORAGE,
    /* a colour attachment the pass's fragment shaders also read as
     * RHI_BIND_INPUT_ATTACHMENT (Vulkan RENDERING_LOCAL_READ; D3D12 the
     * same as RENDER_TARGET).  Begin the pass with
     * RhiColorAttachment.readable. */
    RHI_STATE_RENDER_TARGET_READ,
    RHI_STATE_COUNT
} RhiState;

typedef struct RhiTextureBarrier {
    RhiTexture texture;
    RhiState before, after;
} RhiTextureBarrier;

/* ------------------------------------------------------------- shaders */
/* RHI_STAGE_COMPUTE: the VU record's compute builds alone (the one compute
 * use, above); a bind slot naming it is visible to compute pipelines, which
 * the backends without compute dispatches ignore (their slots read the
 * vertex and fragment bits) */
typedef enum RhiShaderStage {
    RHI_STAGE_VERTEX = 0,
    RHI_STAGE_FRAGMENT = 1,
    RHI_STAGE_COMPUTE = 2
} RhiShaderStage;

/* Shaders are precompiled at build time by DXC from one HLSL source to
 * SPIR-V (Vulkan) and DXIL (D3D12), translated to GLSL (OpenGL) from the
 * SPIR-V, and embedded as byte arrays; the backend receives whichever blob
 * it understands (port/render/rd_gpu_init.c rd__make_shader picks it by
 * rhi_backend).  The Direct3D 11 backend compiles the HLSL itself at run
 * time (shader model 5.0 has no build-time compiler on the build hosts):
 * it receives the source file's name, the entry, the macros and the table
 * of embedded sources instead of a blob. */
/* The most embedded sources a caller hands over (rd_replay.c's copy of the
 * table); rhi_d3d11_shader_plan fails when port/shaders and the vendored
 * headers hold more, as the table would past it. */
#define RHI_SHADER_SOURCES_MAX 256

typedef struct RhiShaderSource {
    const char *name; /* the file name as the sources include it ("common.hlsli") */
    const char *text;
    size_t len;
} RhiShaderSource;

typedef struct RhiShaderDesc {
    RhiShaderStage stage;
    const void *bytecode; /* SPIR-V (Vulkan), DXIL (D3D12), or deflated GLSL (OpenGL) */
    size_t bytecodeSize;
    /* OpenGL: the GLSL's inflated length (the table's zlib stream); 0 with
     * plain GLSL text in bytecode, starting "#version" (the RHI tests) */
    size_t textSize;
    const char *entryPoint; /* the entry's name (IcoShaderBlob.entry); Vulkan and D3D11 */
    const char *debugName;
    /* Direct3D 11 only: the HLSL file the entry is in, the -D macros of its
     * table entry ("A=1,B=2", "" for none) and the embedded sources the
     * includes resolve against */
    const char *hlslFile;
    const char *defines;
    const RhiShaderSource *sources;
    unsigned sourceCount;
    /* Filled in by the dispatcher (callers leave them 0): this shader's
     * number in the device's start-up set (1 the first) and the set's size,
     * as the renderer planned it (rhi_plan_shaders); 0 and 0 outside the
     * set.  OpenGL draws its own progress screen from them while it
     * compiles (gl_start_screen.c); the other backends ignore them. */
    uint32_t planIndex, planTotal;
    /* The caller draws with it only later (the VU program entries under
     * the vertex pre-pass, port/render/rd_replay.c): the backend may return
     * the handle at once and compile the module while the start goes on,
     * the first pipeline that names it waiting for it (OpenGL with its
     * compile thread, gl_compile.c; issue 233).  The other backends ignore
     * it; a failed compile then shows as that pipeline's failure. */
    bool later;
    /* OpenGL ES: rewrites of the text before it is compiled, RHI_TEXT_FIX_*
     * (gl/gl_es_fix.c), each one a form the GLSL ES specification gives the
     * same value: a module whose start-up self-test failed with the text as
     * written is made again with them (rd_crack_straight.c).  The other
     * backends ignore it. */
    uint32_t textFix;
} RhiShaderDesc;

/* RhiShaderDesc.textFix: texelFetchOffset(s, P, lod, offset) written as
 * texelFetch(s, (P) + (offset), lod) */
#define RHI_TEXT_FIX_FETCH 1u

/* --------------------------------------------------------- bind groups
 * Fixed slot model shared by all programs (see port/shaders/common.hlsli):
 *  group 0: per-frame uniforms   (b0)
 *  group 1: per-draw uniforms    (b1; the VU programs' b2, b3), the VU
 *           vertex stream (t0)
 *  group 2: textures t1..t4 and samplers s1..s4
 * Backends map these onto descriptor sets / root parameters / argument
 * buffers; rd_core never sees the mapping. */
typedef enum RhiBindType {
    RHI_BIND_UNIFORM_BUFFER = 0,
    RHI_BIND_STORAGE_BUFFER,
    RHI_BIND_SAMPLED_TEXTURE,
    RHI_BIND_SAMPLER,
    /* A uniform buffer whose offset is given when the group is
     * bound (rhi_cmd_set_bind_group_offsets), so one group serves every draw
     * that reads a block of the same size from the same buffer.  The
     * binding's offset is the base and its size (required) the range each
     * draw sees; base + bind-time offset + size must lie in the buffer.
     * Vulkan: VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC.  D3D12: a root CBV
     * per slot.  Same b register
     * class as RHI_BIND_UNIFORM_BUFFER: the shader does not change. */
    RHI_BIND_UNIFORM_BUFFER_DYNAMIC,
    /* The destination read (RhiPipelineDesc.dstRead).  STORAGE_TEXTURE: a
     * u register (HLSL RasterizerOrderedTexture2D: a D3D12 ROV; DXC makes
     * a Vulkan storage image with fragment shader interlock), the texture
     * in RHI_STATE_STORAGE, made with RHI_TEX_STORAGE.  INPUT_ATTACHMENT
     * (Vulkan only): colour attachment 0 of the pass the group is used in,
     * read with subpassLoad (HLSL SubpassInput, input attachment index 0;
     * the t-register binding: slot + 16), the texture in
     * RHI_STATE_RENDER_TARGET_READ, made with RHI_TEX_INPUT_ATTACHMENT. */
    RHI_BIND_STORAGE_TEXTURE,
    RHI_BIND_INPUT_ATTACHMENT,
    /* A storage buffer vertex shaders write (HLSL RWStructuredBuffer, a u
     * register: the VU record's stores, port/render/rd_vu_record.c), the
     * buffer made with RHI_BUF_STORAGE_WRITE, only where
     * RhiLimits.vertexStores.  The writes are ordered against the buffer's
     * other uses by rhi_cmd_buffer_store_begin / _end.  Vulkan:
     * VK_DESCRIPTOR_TYPE_STORAGE_BUFFER at the u binding (slot + 48); D3D12
     * a UAV range; OpenGL the SSBO binding 16 + slot (the GLSL translation
     * moves the SPIR-V's 48 + u there); Direct3D 11 refuses the layout. */
    RHI_BIND_STORAGE_BUFFER_RW,
    RHI_BIND_COUNT
} RhiBindType;

/* Dynamic uniform slots in one bind group layout, at most. */
#define RHI_MAX_DYNAMIC_OFFSETS 4

typedef struct RhiBindSlot {
    uint32_t slot;
    RhiBindType type;
    uint32_t stages; /* bitmask of (1 << RhiShaderStage) */
} RhiBindSlot;

typedef struct RhiBindGroupLayoutDesc {
    const RhiBindSlot *slots;
    uint32_t slotCount;
    const char *debugName;
} RhiBindGroupLayoutDesc;

typedef struct RhiBinding {
    uint32_t slot;
    RhiBindType type;
    RhiBuffer buffer;      /* for buffer types */
    uint64_t offset, size; /* buffer range; uniform ranges respect rhi_limits().uniformAlign;
                            * a dynamic uniform's base and per-draw range */
    RhiTexture texture;    /* for sampled textures */
    RhiViewAspect aspect;
    RhiSampler sampler; /* for samplers */
} RhiBinding;

typedef struct RhiBindGroupDesc {
    RhiBindGroupLayout layout;
    const RhiBinding *bindings;
    uint32_t bindingCount;
} RhiBindGroupDesc;

/* ------------------------------------------------------------ pipelines */
typedef enum RhiTopology {
    RHI_TOPO_TRIANGLE_LIST = 0,
    RHI_TOPO_TRIANGLE_STRIP, /* GS strips; rd_core emits restart-free strips per GIF packet */
    RHI_TOPO_LINE_LIST,
    RHI_TOPO_POINT_LIST,
    RHI_TOPO_COUNT
} RhiTopology;

typedef enum RhiCompare {
    RHI_CMP_NEVER = 0,
    RHI_CMP_LESS,
    RHI_CMP_EQUAL,
    RHI_CMP_LEQUAL,
    RHI_CMP_GREATER,
    RHI_CMP_NOTEQUAL,
    RHI_CMP_GEQUAL,
    RHI_CMP_ALWAYS,
    RHI_CMP_COUNT
} RhiCompare;

typedef enum RhiBlendFactor {
    RHI_BF_ZERO = 0,
    RHI_BF_ONE,
    RHI_BF_SRC_COLOR,
    RHI_BF_ONE_MINUS_SRC_COLOR,
    RHI_BF_DST_COLOR,
    RHI_BF_ONE_MINUS_DST_COLOR,
    RHI_BF_SRC_ALPHA,
    RHI_BF_ONE_MINUS_SRC_ALPHA,
    RHI_BF_DST_ALPHA,
    RHI_BF_ONE_MINUS_DST_ALPHA,
    RHI_BF_CONSTANT,
    RHI_BF_ONE_MINUS_CONSTANT,
    /* dual-source: the fragment shader's second output carries the GS blend
     * factor (As/128 or FIX/128), so alpha above 1.0 and the 0x80 scale are
     * exact.  Only with RhiLimits.dualSourceBlend (Vulkan dualSrcBlend,
     * optional; D3D12 always, Metal always). */
    RHI_BF_SRC1_COLOR,
    RHI_BF_ONE_MINUS_SRC1_COLOR,
    RHI_BF_SRC1_ALPHA,
    RHI_BF_ONE_MINUS_SRC1_ALPHA,
    RHI_BF_COUNT
} RhiBlendFactor;

typedef enum RhiBlendOp {
    RHI_BO_ADD = 0,
    RHI_BO_SUBTRACT,
    RHI_BO_REVERSE_SUBTRACT,
    RHI_BO_COUNT
} RhiBlendOp;

typedef struct RhiBlendState {
    bool enable;
    RhiBlendFactor srcColor, dstColor;
    RhiBlendOp colorOp;
    RhiBlendFactor srcAlpha, dstAlpha;
    RhiBlendOp alphaOp;
    uint8_t writeMask; /* bits 0..3 = R G B A */
} RhiBlendState;

typedef enum RhiStencilOp {
    RHI_SO_KEEP = 0,
    RHI_SO_ZERO,
    RHI_SO_REPLACE,
    RHI_SO_INCR_WRAP,
    RHI_SO_DECR_WRAP, /* shadow volume count: sign picks one */
    RHI_SO_INCR_CLAMP,
    RHI_SO_DECR_CLAMP,
    RHI_SO_INVERT,
    RHI_SO_COUNT
} RhiStencilOp;

typedef struct RhiStencilFace {
    RhiCompare compare;
    RhiStencilOp pass, fail, depthFail;
} RhiStencilFace;

typedef struct RhiDepthStencilState {
    bool depthTest;
    bool depthWrite;
    RhiCompare
        depthCompare; /* depth grows with GS Z: GS GEQUAL is RHI_CMP_GEQUAL (rd_pipeline.c) */
    bool stencilTest;
    uint8_t stencilReadMask, stencilWriteMask;
    RhiStencilFace front,
        back; /* both faces identical for the game; two-sided kept for the shadow pass */
    /* the depth bounds test on, its range dynamic (rhi_cmd_set_depth_bounds);
     * only where RhiLimits.depthBounds (a pipeline asking for it elsewhere
     * is refused) */
    bool depthBounds;
} RhiDepthStencilState;

typedef struct RhiVertexAttr {
    uint32_t location;
    uint32_t binding;
    RhiVertexFormat format;
    uint32_t offset;
} RhiVertexAttr;

typedef struct RhiVertexBinding {
    uint32_t binding;
    uint32_t stride;
    bool perInstance;
} RhiVertexBinding;

/* How a pipeline's fragment shader reads its own pixel of the target
 * (the exact GS blend, port/render/rd_dst_read.c).  STORAGE: through an
 * RHI_BIND_STORAGE_TEXTURE in rasterization order (the shader's
 * RasterizerOrderedTexture2D); the pipeline has no colour target
 * (colorCount 0) and draws in a pass without one.  ATTACHMENT: colour
 * attachment 0 read as an input attachment in rasterization order (Vulkan
 * VK_EXT/ARM_rasterization_order_attachment_access over
 * VK_KHR_dynamic_rendering_local_read); the pass begins it readable.
 * Either needs the RhiLimits bit of its kind; rhi_create_pipeline fails
 * without it. */
typedef enum RhiDstRead {
    RHI_DST_READ_NONE = 0,
    RHI_DST_READ_STORAGE,
    RHI_DST_READ_ATTACHMENT,
    RHI_DST_READ_COUNT
} RhiDstRead;

typedef struct RhiPipelineDesc {
    RhiShader vertex, fragment;
    const RhiBindGroupLayout *layouts;
    uint32_t layoutCount;
    const RhiVertexBinding *vertexBindings;
    uint32_t vertexBindingCount;
    const RhiVertexAttr *vertexAttrs;
    uint32_t vertexAttrCount;
    RhiTopology topology;
    bool cullNone; /* the game never culls: GS has no culling; always true */
    RhiBlendState blend[RHI_MAX_COLOR_TARGETS];
    RhiDepthStencilState depthStencil;
    RhiFormat colorFormats[RHI_MAX_COLOR_TARGETS];
    uint32_t colorCount;
    RhiFormat depthFormat; /* RHI_FMT_UNKNOWN for none */
    const char *debugName;
    /* the attachments' sample count: 0 or 1 single-sampled, else the
     * RhiTextureDesc.samples of the targets it draws into */
    uint32_t samples;
    RhiDstRead dstRead; /* RHI_DST_READ_NONE (0) for every ordinary pipeline */
    /* RHI_DYN_* bits: the fixed-function state the pipeline leaves to
     * rhi_cmd_set_depth_state / rhi_cmd_set_blend_state (only where
     * RhiLimits.dynamicDepth / dynamicBlend); the static values are the
     * defaults until a set.  0 for a pipeline with every state static. */
    uint32_t dynamic;
    /* uniform-buffer robustness off for this pipeline's uniform reads
     * (VK_EXT_pipeline_robustness, only where RhiLimits.uniformRobustOff:
     * robust access on and the extension offered; ignored elsewhere): the
     * skin check's variant (port/render/rd_vu_skin_check.h, issue 163).
     * In-range reads are the same either way. */
    bool uniformRobustOff;
    /* no rasterization: the vertex shader's stores are the pipeline's whole
     * work (the VU record, RHI_BIND_STORAGE_BUFFER_RW), no fragment shader
     * (fragment 0), colorCount 0, drawn in a pass without attachments.
     * Vulkan rasterizerDiscardEnable; OpenGL GL_RASTERIZER_DISCARD while
     * the pipeline is bound; D3D12 and Direct3D 11 ignore it (they never
     * report RhiLimits.vertexStores: the shader's position lies outside the
     * clip volume, so nothing would be drawn there either) */
    bool noRaster;
    /* drawn with once when it is made, whatever its programs' size, where
     * RhiLimits.firstDrawCompiles (OpenGL on a virtual device, gl/gl_warm.c:
     * otherwise only the large ones are); ignored elsewhere */
    bool drawOnce;
    /* a compute pipeline: this shader (RHI_STAGE_COMPUTE) and the layouts
     * alone; vertex, fragment and every fixed-function field are ignored
     * (left zero).  The same RhiPipeline handle, cache and naming as a
     * graphics pipeline; dispatched outside render passes by
     * rhi_cmd_dispatch.  Only where RhiLimits.computeStores (the VU
     * record's compute builds, port/render/rd_vu_record.c); a backend
     * without it fails the creation */
    RhiShader compute;
} RhiPipelineDesc;

enum { RHI_DYN_DEPTH = 1u, RHI_DYN_BLEND = 2u };

/* ------------------------------------------------------------- passes */
typedef enum RhiLoadOp {
    RHI_LOAD_LOAD = 0,
    RHI_LOAD_CLEAR,
    RHI_LOAD_DONT_CARE,
    RHI_LOAD_COUNT
} RhiLoadOp;

/* What the pass leaves in an attachment.  STORE (0, the
 * default of a zeroed desc) keeps what the pass drew; DONT_CARE lets a
 * tile-based GPU skip writing the attachment back to memory, for contents
 * nothing reads afterwards (the attachment is then undefined).  A
 * read-only depth attachment (readOnlyDepth) is never stored whatever this
 * says.  D3D12 (no render pass objects) keeps the contents either way, a
 * valid DONT_CARE. */
typedef enum RhiStoreOp { RHI_STORE_STORE = 0, RHI_STORE_DONT_CARE, RHI_STORE_COUNT } RhiStoreOp;

typedef struct RhiColorAttachment {
    RhiTexture texture;
    RhiLoadOp load;
    float clear[4]; /* integer formats (RGBA8_UINT...): the integer value per channel, 0..255 */
    RhiStoreOp store;
    /* the texture is in RHI_STATE_RENDER_TARGET_READ: the pass's
     * RHI_DST_READ_ATTACHMENT pipelines read it (Vulkan: the attachment in
     * RENDERING_LOCAL_READ; D3D12 ignores it) */
    bool readable;
    /* resolve (id 0: none): a multisampled colour texture resolved INSIDE
     * the pass into this single-sampled texture of the same format and
     * size, each pixel the mean of its samples, at the pass's end, within
     * its render area (Vulkan dynamic rendering resolveImageView,
     * VK_RESOLVE_MODE_AVERAGE_BIT).  The resolve texture is in
     * RHI_STATE_RENDER_TARGET before and after; the multisampled one
     * may then be RHI_STORE_DONT_CARE (RHI_TEX_TRANSIENT).  Only where
     * RhiLimits.resolveInPass; not with readable */
    RhiTexture resolve;
} RhiColorAttachment;

typedef struct RhiDepthAttachment {
    RhiTexture texture; /* id 0 = no depth */
    RhiLoadOp depthLoad, stencilLoad;
    float clearDepth;
    uint8_t clearStencil;
    /* the pass neither writes the depth nor the stencil (the texture in
     * RHI_STATE_DEPTH_READ: Vulkan DEPTH_STENCIL_READ_ONLY_OPTIMAL; D3D the
     * read-only view), stored by no store op where the device has one.
     * Its fragment shaders may sample the same texture's depth
     * (RHI_ASPECT_DEPTH, RHI_STATE_DEPTH_READ) only where
     * RhiLimits.depthSampledReadOnly says so, and then only with every one
     * of these: both aspects loaded (RHI_LOAD_LOAD: a CLEAR or DONT_CARE
     * load is a write), no pipeline of the pass writing depth or stencil.
     * Elsewhere the caller samples a copy.  (Until the capability the rule
     * was "not allowed; use a copy", from the RHI's first headers with no
     * reason given; the backends without the capability keep that rule.) */
    bool readOnlyDepth;
    /* with readOnlyDepth, where RhiLimits.loadOpNone: the stencil aspect
     * neither loaded nor stored (Vulkan LOAD_OP_NONE and STORE_OP_NONE: no
     * access, its contents in memory kept), stencilLoad and stencilStore
     * ignored.  The stencil is undefined to the pass: no pipeline drawn in
     * it may test it.  Ignored (the stencil loaded) without loadOpNone */
    bool stencilUntouched;
    /* with readOnlyDepth, where RhiLimits.stencilAttachRo (the form for a
     * device without loadOpNone): the stencil aspect a writable attachment
     * (Vulkan DEPTH_READ_ONLY_STENCIL_ATTACHMENT_OPTIMAL, Vulkan 1.1 or
     * VK_KHR_maintenance2), its load DONT_CARE and its store NONE where the
     * device has the store op, else DONT_CARE: its contents undefined to
     * the pass and AFTER it (the caller has proved no later reader before
     * a write).  The depth aspect read-only and sampled as with
     * readOnlyDepth (a depth-only view's descriptor in DEPTH_READ matches:
     * Vulkan's layout matching rule for one aspect).  stencilUntouched
     * wins where both are set; ignored (the stencil loaded) without the
     * limit */
    bool stencilDiscard;
    RhiStoreOp store;        /* the depth aspect */
    RhiStoreOp stencilStore; /* the stencil aspect (a format with one); zero stores it */
    /* the depth can be read by the pass's own fragment shaders as an input
     * attachment after rhi_cmd_local_read_barrier (Vulkan dynamic rendering
     * local read, RhiLimits.localRead; D3D12 ignores it) */
    bool readable;
} RhiDepthAttachment;

typedef struct RhiRect {
    int32_t x, y;
    uint32_t w, h;
} RhiRect;

/* width x height: the pass's size (its default viewport, and its render
 * area unless `area` says otherwise).  area: the part of it the pass loads,
 * draws and stores, in pixels from the top-left corner; w or h 0 (a zeroed
 * desc) is the whole size.  On a tile-based GPU only the tiles inside it
 * are loaded and stored; the pixels outside it are not accessed and keep
 * their contents (Vulkan: load and store operations apply within the
 * render area only), whatever the load and store ops say, so a CLEAR load
 * clears the area alone.  Every draw of the pass must lie inside it:
 * rendering outside the render area is undefined in Vulkan, so the
 * default scissor is the area and every rhi_cmd_set_scissor in the pass is
 * cut to it; the default viewport stays width x height (the draws'
 * coordinates do not move).  Vulkan: VkRenderingInfo /
 * VkRenderPassBeginInfo renderArea (offset and extent), clamped to the
 * attachments (an area that leaves nothing is the whole size).  D3D11,
 * D3D12 and OpenGL have no tiles to spare: they ignore it (the pass covers
 * the whole size, and the caller's draws lie inside the area anyway). */
typedef struct RhiRenderPassDesc {
    RhiColorAttachment color[RHI_MAX_COLOR_TARGETS];
    uint32_t colorCount;
    RhiDepthAttachment depth;
    uint32_t width, height;
    RhiRect area;
} RhiRenderPassDesc;

typedef struct RhiViewport {
    float x, y, w, h, minDepth, maxDepth;
} RhiViewport;

/* ------------------------------------------------------------- device */
typedef struct RhiLimits {
    uint32_t uniformAlign; /* 256 on D3D12, usually 64..256 on Vulkan: rd_core aligns to this */
    uint32_t maxTextureSize;
    /* the largest width or height of a render target: the smallest of the
     * image, framebuffer and viewport limits (16384 on D3D12).  Can be below
     * maxTextureSize; the scene is held to it. */
    uint32_t maxRenderTargetSize;
    bool dualSourceBlend; /* optional; without it rd blends in two passes */
    bool stencilWrap;     /* must be true */
    /* the depth bounds test (Vulkan's optional depthBounds feature, enabled
     * where offered; false on Direct3D and OpenGL): a pipeline with
     * RhiDepthStencilState.depthBounds takes its range from
     * rhi_cmd_set_depth_bounds (rd: the shadow volumes' closed groups,
     * port/render/rd_volume_bounds.c) */
    bool depthBounds;
    /* D32F (RHI_FMT_D32F, depth alone) can be a depth attachment: false on a
     * Vulkan driver without the attachment bit; the effects depth is then off */
    bool depth32Attachment;
    /* true when rhi_readback_texture(RHI_ASPECT_DEPTH) of a D32F_S8 texture
     * returns float depth (frame dumps and tests that compare depth); false
     * on D24S8, where that readback fails (returns false) */
    bool depthReadback;
    /* what backs RHI_FMT_D32F_S8: "D32S8", or "D24S8" (Vulkan fallback) */
    const char *depthStencilFormatName;
    /* RHI_FMT_D32F_S8 textures can be created with RHI_TEX_SAMPLED (the
     * format the device chose has the sampled-image feature) */
    bool depthSampled;
    /* Buffer<->texture copies: the row pitch and the buffer offset must be
     * multiples of these (D3D12: 256 and 512; Vulkan: 1 and 4).  rd_core
     * rounds the pitch up to copyRowPitchAlign from width * texel size. */
    uint32_t copyRowPitchAlign;
    uint32_t copyOffsetAlign;
    /* The Enhanced texture filter.  textureMips:
     * rhi_create_texture honours mipLevels > 1 for sampled RGBA8 textures,
     * rhi_cmd_copy_buffer_to_texture's mip selects the level (each level is
     * uploaded by the caller; no GPU mip generation), and samplers apply
     * RhiSamplerDesc.mip, minLod/maxLod and maxAnisotropy.  maxAnisotropy:
     * the largest RhiSamplerDesc.maxAnisotropy that takes effect (1 = none).
     * Both backends set them; a backend that leaves
     * textureMips false gets one level per texture from rd. */
    bool textureMips;
    float maxAnisotropy;
    /* Dynamic uniforms.  uniformAlign above is also the alignment of every
     * dynamic offset (Vulkan minUniformBufferOffsetAlignment, D3D12 256).
     * maxDynamicUniforms: the RHI_BIND_UNIFORM_BUFFER_DYNAMIC slots one
     * pipeline's layouts may have together (Vulkan
     * maxDescriptorSetUniformBuffersDynamic, at least 8; D3D12 8, a budget
     * of the 64-DWORD root signature).  maxStorageRange: the largest range
     * of an RHI_BIND_STORAGE_BUFFER binding (Vulkan maxStorageBufferRange,
     * at least 2^27; D3D12 2^27 elements of 16 bytes). */
    uint32_t maxDynamicUniforms;
    uint64_t maxStorageRange;
    /* Texture packs: rhi_create_texture takes the RHI_FMT_BC* formats
     * (Vulkan textureCompressionBC with the formats' sampled and copy
     * features, every D3D12 device) and refuses them while this is false.
     * Their buffer-to-texture copies: rowPitch is the bytes of one row of
     * 4x4 blocks (ceil(w / 4) * 8 or 16, rounded up to copyRowPitchAlign),
     * srcOffset a multiple of the block bytes and of copyOffsetAlign, the
     * region in texels with x, y multiples of 4 and w, h either multiples
     * of 4 or reaching the level's edge (a level under 4 x 4 passes its
     * real size). */
    bool bcTextures;
    /* A tile-based phone GPU (Vulkan vendor Qualcomm, ARM, Imagination,
     * Samsung, Apple or Broadcom, and every Android device; false on
     * D3D12).  The fog then reads a copy of the scene depth first, before
     * the depth itself (rd_fog_path.c). */
    bool tiler;
    /* Multisampling.  msaaCounts: the sample counts every
     * multisampled target the renderer makes takes (colour RGBA8_UNORM and
     * RGBA8_UINT, depth-stencil D32F_S8 as created, all sampled), a bit
     * per count with the count's value (1 | 2 | 4 | 8: bit 2 = 2 samples;
     * Vulkan's VkSampleCountFlags), 1 at least.  Vulkan:
     * framebufferColorSampleCounts & framebufferDepthSampleCounts &
     * sampledImageColorSampleCounts & sampledImageDepthSampleCounts &
     * framebufferStencilSampleCounts.  D3D12: CheckFeatureSupport
     * MULTISAMPLE_QUALITY_LEVELS > 0 for each format.
     * sampleRateShading: a fragment shader reading SV_SampleIndex runs per
     * sample (Vulkan sampleRateShading; D3D12 always). */
    uint32_t msaaCounts;
    bool sampleRateShading;
    /* resolveInPass: RhiColorAttachment.resolve and RHI_TEX_TRANSIENT (a
     * multisampled colour and depth drawn, the colour resolved inside the
     * pass, neither stored): Vulkan with dynamic rendering and 4 samples
     * in msaaCounts; false on a VkRenderPass device (the legacy path has no
     * resolve attachments), OpenGL, D3D11 and D3D12.  standardSampleLocations:
     * the device places a multisampled pixel's samples where Vulkan's
     * standard locations say (VkPhysicalDeviceLimits.standardSampleLocations;
     * 4 samples at (0.375, 0.125), (0.875, 0.375), (0.125, 0.625), (0.625,
     * 0.875) of the pixel) */
    bool resolveInPass;
    bool standardSampleLocations;
    /* depthSampledReadOnly: a pass whose depth is RhiDepthAttachment
     * .readOnlyDepth may sample that texture's depth in its own fragment
     * shaders (the conditions at readOnlyDepth).  Vulkan where the depth's
     * store op NONE is offered (core 1.3 on dynamic rendering;
     * VK_KHR/EXT_load_store_op_none or VK_QCOM_render_pass_store_ops on a
     * VkRenderPass): the attachment and the sampled image both in
     * DEPTH_STENCIL_READ_ONLY_OPTIMAL, the pass loading both aspects and
     * storing neither, so the pass reads the image and writes nothing
     * (the Vulkan registry's validusage.json, 1.4.357: VUID-vkCmdDraw-
     * None-06886 and -06887, no depth or stencil write under a read-only
     * layout; -10796 and -10797, a depth or stencil attachment written by
     * an earlier draw of the subpass or by its load or store operations is
     * accessed only as an attachment; -12339 and -12340, one read other
     * than as an attachment is not written).  False where a read-only depth would
     * still be stored (a store is a write), on OpenGL (a sampled texture
     * attached to the bound framebuffer is a feedback loop), D3D11 and
     * D3D12 (not wired: they keep the copy) */
    bool depthSampledReadOnly;
    /* loadOpNone: RhiDepthAttachment.stencilUntouched is honoured (Vulkan
     * VK_ATTACHMENT_LOAD_OP_NONE: VK_KHR or VK_EXT_load_store_op_none,
     * enabled also on a 1.4 device since the instance is 1.3 at most; the
     * QCOM extension has the store op alone), on a device that also has depthSampledReadOnly.  False on
     * OpenGL, D3D11 and D3D12 (not wired) */
    bool loadOpNone;
    /* stencilAttachRo: RhiDepthAttachment.stencilDiscard is honoured
     * (Vulkan 1.1, or VK_KHR_maintenance2 on 1.0: the layout
     * DEPTH_READ_ONLY_STENCIL_ATTACHMENT_OPTIMAL), on a device that also
     * has depthSampledReadOnly.  False on OpenGL, D3D11 and D3D12 */
    bool stencilAttachRo;
    /* The destination read (RhiDstRead), each false where the device
     * lacks it:
     *   fragmentInterlock      Vulkan fragmentShaderPixelInterlock
     *                          (VK_EXT_fragment_shader_interlock) with
     *                          RGBA8_UNORM storage images that load and
     *                          store: RHI_DST_READ_STORAGE
     *   rov                    D3D12 ROVsSupported with typed UAV loads of
     *                          R8G8B8A8_UNORM: RHI_DST_READ_STORAGE
     *   rasterOrderAttachment  Vulkan rasterizationOrderColorAttachmentAccess
     *                          (VK_EXT_ or VK_ARM_rasterization_order_
     *                          attachment_access) and
     *                          dynamicRenderingLocalRead
     *                          (VK_KHR_dynamic_rendering_local_read or
     *                          Vulkan 1.4): RHI_DST_READ_ATTACHMENT
     * ICO_VK_FAKE_NO_DST=1 (Vulkan) reports all of them false.
     * rasterOrderOff: why rasterOrderAttachment is false on a device that
     * has it ("attachment read off: Qualcomm driver 512.800.72": the
     * Adreno driver's read returns wrong colours, issue 89; Vulkan,
     * overridden by ICO_VK_ATTACHMENT_READ=1), NULL otherwise. */
    bool fragmentInterlock;
    bool rov;
    bool rasterOrderAttachment;
    const char *rasterOrderOff;
    /* Vertex shaders may store to storage buffers (RHI_BIND_STORAGE_BUFFER_RW,
     * RhiPipelineDesc.noRaster, rhi_cmd_buffer_store_begin / _end): Vulkan
     * vertexPipelineStoresAndAtomics, enabled with it (ICO_VK_FAKE_NO_VERTEX_STORES=1
     * reports it absent); OpenGL ES where the vertex stage takes the store
     * builds' 3 storage blocks (GL_MAX_VERTEX_SHADER_STORAGE_BLOCKS, ES 3.1
     * lets it be 0; ICO_GL_FAKE_NO_VERTEX_STORES=1 reports it absent); false
     * on D3D12 and desktop OpenGL in this release (the bracket is a no-op
     * there), and on Direct3D 11 always (feature level 11_0 has no vertex
     * shader UAVs).  The VU record is written by the vertex shaders where
     * it is true (port/render/rd_vu_record.c). */
    bool vertexStores;
    /* Compute pipelines may store to storage buffers (RhiPipelineDesc.compute,
     * RHI_BIND_STORAGE_BUFFER_RW visible to RHI_STAGE_COMPUTE,
     * rhi_cmd_dispatch, rhi_cmd_buffer_compute_begin / _end): Vulkan, where
     * the graphics queue's family takes compute work (no feature bit: a
     * compute shader's storage writes need none), never gated on the
     * external compute's RhiComputeCaps.ok; ICO_VK_FAKE_NO_COMPUTE_STORES=1
     * reports it absent.  False on D3D12, Direct3D 11 and OpenGL in this
     * release.  The VU record is written by compute dispatches where it is
     * true and vertexStores is not (port/render/rd_vu_record.c).
     * computeStoresOff: why it is false ("ICO_VK_FAKE_NO_COMPUTE_STORES",
     * "Direct3D 12: not in this release", ...), NULL when it is true */
    bool computeStores;
    const char *computeStoresOff;
    /* The Khronos validation layer is loaded (Vulkan: ICO_VK_VALIDATION,
     * the debug layers; false elsewhere): the renderer then adds the
     * ordering only its synchronisation checks need, which a release run
     * leaves out (port/render/rd_replay_vu.c recDrawGap: a pass of its own
     * for each record store draw) */
    bool validationLayer;
    /* The device is MoltenVK (Vulkan over Metal: macOS, iOS): the exact
     * blend's pass switching costs 3 to 4 times the frame there (issue
     * 102), so the renderer's default blend is the fixed-function one
     * (port/render/rd_dst_read.c; [dev] blend still forces any mode).
     * ICO_VK_FAKE_LIMITS=moltenvk reports it on any device. */
    bool moltenvk;
    /* Vulkan: the barrier scopes and the submission wait the device runs
     * (rhi_tile_rule.h; issues 179 and 211).  wideBarriers: v0.11.2's
     * scopes, and the renderer then records the texture uploads and the
     * fog's table before the mesh uploads and the VU pre-pass, as v0.11.2
     * did (port/render/rd_upload.c rd__upload_late_reserve); false: v0.11.3's
     * narrow scopes and the uploads after the pre-pass.  polledWait: the
     * frame slot's polled recycle wait and the calibrated timestamps
     * (v0.11.3); false the single wait (v0.11.2).  barrierWords, waitWords:
     * the summary's words ("wide (tile-based phone)", "single (tile-based
     * phone)").
     * false / NULL on the other backends (v0.11.3's order) */
    bool wideBarriers;
    bool polledWait;
    const char *barrierWords;
    const char *waitWords;
    /* Vulkan: a tile-based phone GPU (rhi_tile_rule.h rhi_tile_phone: every
     * Android GPU, iOS through MoltenVK; the tests' ICO_VK_FAKE_VENDOR):
     * the renderer's parts that v0.11.3 changed run as v0.11.2 ran them
     * there (port/render/rd_vu_skin_check.c).  vuPrepassLoss: the phones'
     * loss rung, why this start draws without the VU pre-pass (a start
     * after a lost one; rd__vu_prepass_init, as vuPrepassOff), NULL
     * otherwise.  false / NULL on the other backends */
    bool tilePhone;
    const char *vuPrepassLoss;
    /* The VU record's store passes begin on a throwaway colour target
     * (port/render/rd_vu_rec_sink.h): Vulkan on the Intel driver row
     * (rhi_pass_row.h, the crash inside Intel's vkCmdBeginRendering) or
     * with the subpass read on (RhiLimits.localReadSubpass's path); false
     * elsewhere and on the other backends: the passes begin without an
     * attachment, as v0.11.2's did */
    bool storePassTarget;
    /* Vulkan on Qualcomm's own driver (rhi_pass_row.h
     * rhi_vk_pass_row_qualcomm, issue 123): the row's reason when it put the
     * device's passes on VkRenderPass objects, for the attempt's line; NULL
     * elsewhere (another row, the override, a device without dynamic
     * rendering) and on the other backends.  RhiStats.passObjects counts
     * the passes begun so */
    const char *passObjectsRow;
    /* (docs/port/RENDER.md, the device profile).  localRead: Vulkan
     * dynamicRenderingLocalRead (VK_KHR_dynamic_rendering_local_read, or
     * VkPhysicalDeviceVulkan14Features on a 1.4 device without the
     * extension), enabled wherever offered, whatever the destination read
     * says (vk_device.c; the device line's "local read yes|no"): a pass's
     * own attachments can be read as input attachments after
     * rhi_cmd_local_read_barrier; OpenGL ES: the coherent framebuffer
     * fetch (colour by GL_EXT_shader_framebuffer_fetch, depth by
     * GL_ARM_shader_framebuffer_fetch_depth_stencil), held to its start-up
     * self-test (gl/gl_es_local.c), the layouts' input-attachment slots
     * left out (the shader reads the attachment itself).  vendorId: the PCI vendor id (0 where
     * unknown).  dynamicDepth: pipelines may leave the depth test, write and
     * compare to rhi_cmd_set_depth_state (Vulkan 1.3 or
     * VK_EXT_extended_dynamic_state); dynamicBlend: the blend enable,
     * equation and write mask to rhi_cmd_set_blend_state
     * (VK_EXT_extended_dynamic_state3); both false on D3D12.  uintView:
     * RHI_TEX_UINT_VIEW textures get their RGBA8_UINT view (localRead's
     * subpass form: localReadSubpass, at the end). */
    bool localRead;
    uint32_t vendorId;
    bool dynamicDepth;
    bool dynamicBlend;
    bool uintView;
    /* RHI_ASPECT_STENCIL bindings of a sampled D32F_S8 texture read its
     * stencil (Vulkan a VK_IMAGE_ASPECT_STENCIL_BIT view, D3D12 and D3D11 an
     * X32_TYPELESS_G8X24_UINT view, OpenGL a texture view with
     * GL_DEPTH_STENCIL_TEXTURE_MODE GL_STENCIL_INDEX); stencilViewChannel the
     * channel the value arrives in, 0 red (Vulkan, OpenGL) or 1 green
     * (Direct3D's G8 plane).  false: the binding reads what the default
     * view reads, and the renderer keeps its stencil-tested draws.  The
     * view is optional: a backend that cannot make it for a texture keeps
     * the texture and sets this false for the device from then on (logged
     * once); the renderer then turns its one draw off (rd_shadow_one.c). */
    bool stencilView;
    uint8_t stencilViewChannel;
    /* whether a shader may read the stencil view by Gather (four texels a
     * read) as well as by Load.  Vulkan (a stencil-aspect view of an image
     * with the sampled-image feature) and OpenGL (an unsigned-integer
     * texture view in the stencil-index mode) take it; Direct3D does not:
     * DXGI_FORMAT_X32_TYPELESS_G8X24_UINT has no shader-gather support, and
     * the D3D11 debug layer stops every draw whose pixel shader holds a
     * gather on such a view (error 416, the v0.10.0 tag's WARP run of
     * rd_msaa), whether or not the shader's branch reaches it.  false: the
     * renderer binds a build of its stencil reader with no gather in it
     * (rd_shadow_one.c, shadow_count_load_ps) */
    bool stencilGather;
    /* Why the VU fallback's program entries are the plain ones on this
     * device ("Adreno 740, issue 107": the driver hung the whole device
     * compiling the extended ones; Vulkan, the device table's row), NULL
     * otherwise: the draws the record path cannot take draw through
     * vu_X_plain_vs there (port/render/rd_pipeline.c rd__vu_policy_init,
     * g_rd.vsFallback); the record path is the same on every device.
     * compilerVersion: the driver's own compiler line as it writes it
     * ("Compiler Version: E031.41.03.47" on Qualcomm's Adreno driver), NULL
     * when it names none (logged at rd_init). */
    const char *vuFallbackPlain;
    const char *compilerVersion;
    /* Why this device gets its start-up set under the careful policy
     * ("Adreno 740, issues 93 and 107": the driver died inside the blind
     * set; Vulkan, the device table's CAREFUL_PIPELINES), NULL
     * otherwise: the window then passes rd_pipeline_policy_careful() to
     * rd_set_pipeline_policy (small batches on one thread, the cache written
     * after each, the set stopped past a memory budget; port/render/rd.h). */
    const char *carefulPipelines;
    /* Why this device draws without the VU vertex pre-pass ("Adreno 740 on
     * Qualcomm's driver, issue 123": its first scene drew noise and hung;
     * Vulkan, the device table's VU_PREPASS_OFF), NULL otherwise
     * (every other backend: their fill functions zero the limits).  The
     * renderer's rd__vu_prepass_init turns the pre-pass off with it unless
     * [dev] vu_prepass = true is written in config.toml (ICO_RD_VU_PREPASS=on). */
    const char *vuPrepassOff;
    /* Why this device's pipelines are compiled one at a time ("PowerVR
     * B-Series": the driver's compiler is not thread-safe, issue 188;
     * rhi_driver_version.h rhi_driver_compiler_serial), NULL otherwise:
     * Vulkan then compiles on one thread, under one lock with shader module
     * creation, and the window's pre-game pipeline limit is 60 s
     * (port/platform/gpu_hang.h ico_pipe_stall_limit_s). */
    const char *serialPipelines;
    /* Indexed draws: the largest index value a draw may use (Vulkan
     * maxDrawIndexedIndexValue: 2^32 - 1 with fullDrawIndexUint32, at
     * least 2^24 - 1 without; D3D12 every 32-bit value), and whether the
     * device has the full 32-bit range.  The renderer's index values stay
     * below 2^28 (shader_consts.h ICO_VU_INDEX: kick * 4 + corner, the
     * marks in the stream since v0.8.0, issue 95) */
    uint32_t maxDrawIndexedIndexValue;
    bool fullDrawIndexUint32;
    /* The bytes one pixel of a pass's colour targets may take together
     * (their formats' texel sizes summed), 0 where the device states no
     * bound beyond its colour target count (D3D12; Vulkan, whose
     * specification has none).  Under MoltenVK, Metal's implicit image
     * block a pixel on an Apple GPU (rhi_driver_version.h
     * rhi_metal_color_bytes): 32 on the A9 and A10, 64 on the A11 to A13,
     * 128 from the A14 and the M1; the VU vertex pre-pass's 48 bytes need
     * the second (port/render/rd_replay_vu.c rd__vu_prepass_init). */
    uint32_t colorBytesPerPixel;
    /* For the start's summary line (diag_host.h ico_diag_set_summary),
     * NULL where unknown: driverText, the device line's driver part
     * ("device 10de:1b81; driver NVIDIA 566.36, version 566.36.0.0";
     * D3D12 "driver version 32.0.15.8157"); robustText, the robust access
     * in force (Vulkan: "off (the default; gpu_robust = true turns it on)",
     * the default on every platform, "off (gpu_robust)", or "on, buffers
     * (robustness2) ... (gpu_robust)"; D3D12 NULL: its own bounds rules
     * always apply). robustDefaultOff: robustText's "off (the default; ...)"
     * as a flag, made where that text is (Vulkan; D3D12 false): robust access
     * off by the platform's default, not by gpu_robust, so a device loss can
     * take the loss order's robust step (port/platform/window_host.c
     * ico_diag_set_robust_off_default) whatever the text's wording. */
    const char *driverText;
    /* What the driver says of itself, for the Graphics driver page's
     * last-seen line and the start-up lines (Vulkan only; the others leave
     * these empty): driverName (VkPhysicalDeviceDriverProperties.driverName,
     * "turnip Mesa driver", "Qualcomm Technologies Inc. Adreno Vulkan
     * Driver"), driverVersion (the number as its vendor writes it,
     * rhi_driver_version_text: "512.676.1", "25.3.0"), driverId (VkDriverId,
     * 0 unknown), apiMajor and apiMinor (the Vulkan version the device is
     * used at; 0 off Vulkan), and mesa, the version out of the driver's
     * driverInfo when it is a Mesa driver (rhi_mesa_version_parse). */
    const char *driverName;
    const char *driverVersion;
    uint32_t driverId;
    uint32_t apiMajor, apiMinor;
    RhiMesaVersion mesa;
    const char *robustText;
    bool robustDefaultOff;
    /* Every RHI call must come from one thread: OpenGL runs each rhi_cmd_*
     * at once on the context bound to the calling thread, Direct3D 11 on
     * its immediate context (true there).  Vulkan and D3D12 (false) take a
     * command list recorded on one thread and submitted and presented on
     * another, the calls never at the same time (rhi_set_call_guard).  The
     * window's render thread makes every call where this is true, the
     * OpenGL context moved to a game-thread call's thread for it
     * (port/platform/render_thread.c). */
    bool singleThreadCommands;
    /* The frame slots are apart (Vulkan with the timeline sync; false
     * elsewhere and under ICO_VK_SLOT_OVERLAP=0): a list of slot A ended,
     * submitted and its image presented on one thread while another
     * recycles slot B, acquires B's image and records B's lists.  The call
     * guard then lets the slot calls (rhi_set_slot_guard) of the thread
     * that records run beside the other thread's work of another slot. */
    bool slotOverlap;
    /* The backend reads a submission's end at once (rhi_submitted_finished
     * answers 1 or 0 while the device works): Vulkan with the timeline
     * sync, whatever ICO_VK_SLOT_OVERLAP says; false with the fence sync,
     * OpenGL, Direct3D 11 and 12 (every read -1 there).  A -1 where this is
     * true is a lost device or a counter read that failed. */
    bool progressRead;
    /* RhiPipelineDesc.uniformRobustOff takes effect: robust access is on
     * and the device offers VK_EXT_pipeline_robustness's pipelineRobustness
     * (Vulkan; false elsewhere) */
    bool uniformRobustOff;
    /* The occlusion queries count samples exactly (Vulkan's
     * occlusionQueryPrecise); without it a count is exact only as zero or
     * not zero (rhi_cmd_begin_occlusion; false elsewhere) */
    bool occlusionPrecise;
    /* localRead is the Vulkan VkRenderPass path's subpass read (Vulkan 1.0
     * input attachments with a subpass self-dependency, on a device without
     * dynamic rendering: vk_renderpass.c): a pass's colour can be read in
     * the pass only where the pass has one RGBA8_UNORM colour target,
     * single-sampled, and a depth target, and never its depth (no fog local
     * read); rhi_cmd_local_read_barrier in another pass is skipped (logged).
     * False elsewhere */
    bool localReadSubpass;
    /* The subpass read's decision (Vulkan, vk_device.c
     * vkr_subpass_read_decide; port/rhi/rhi_subpass_verdict.h; false and
     * NULL elsewhere).  subpassRoute: the device's passes are VkRenderPass
     * objects without dynamic rendering's local read, the one route the
     * read serves.  subpassProbe: the read's shape is on for this start's
     * probe (no verdict kept for this driver yet): the renderer checks DATE
     * through the read, times it (port/render/rd_subpass_probe.c) and
     * writes the verdict to subpassVerdictFile under subpassVerdictKey
     * (the device and driver).  subpassWhy: the decision's words, the
     * device line's ("kept by the probe of an earlier start: ...", "no GPU
     * timestamps: ...") */
    bool subpassRoute;
    bool subpassProbe;
    /* subpassOffDefault: on the route, off by default on this device's
     * class this release (rhi_subpass_verdict.h RHI_SUBPASS_PROBE_*_DEFAULT:
     * the Arm and Qualcomm drivers; subpassWhy says why) */
    bool subpassOffDefault;
    const char *subpassWhy;
    const char *subpassVerdictFile;
    const char *subpassVerdictKey;
    /* vertexStorageBlocks: the storage blocks a vertex shader may name
     * (OpenGL ES GL_MAX_VERTEX_SHADER_STORAGE_BLOCKS, which ES lets be 0;
     * the ES column's vertex shaders name up to 3, gl_es_bind.h); 0 where
     * the backend states no bound (Vulkan, D3D12, Metal, desktop OpenGL take
     * every one the game names).  provokingLast: a flat varying comes from
     * the LAST vertex of a primitive (OpenGL ES has no glProvokingVertex);
     * false for the first (D3D's rule, every other backend) */
    uint32_t vertexStorageBlocks;
    bool provokingLast;
    /* Why vertexStores is false in the backend's own words (OpenGL ES: the
     * device's GL_MAX_VERTEX_SHADER_STORAGE_BLOCKS below the store builds'
     * 3, the vertex blocks replaced, or ICO_GL_FAKE_NO_VERTEX_STORES); NULL
     * where the backend gives none (port/render/rd_vu_record.c then names
     * the backend) */
    const char *vertexStoresOff;
    /* the driver compiles a program at its first draw, on the other side of
     * a virtual graphics device: the backend makes that draw when a pipeline
     * is made (gl/gl_warm.c), so a pipeline may take seconds on the thread
     * that asks for it, with the batch's wait function called between two */
    bool firstDrawCompiles;
} RhiLimits;

/* The window's part in a driver call that may take long (rhi_set_wait_hooks):
 *   pump(ctx, what, heldNs)  about every 50 ms while the calling thread waits
 *                            for the call (what: its name, "shader
 *                            sprite_aa1_ps"; heldNs: the time so far), on the
 *                            calling thread; the window takes its events
 *                            there when that is its own thread;
 *   stalled(ctx, what, heldNs) once, when the call passed limitNs and the
 *                            backend gave up on it (the object is not made,
 *                            the device's start fails);
 *   made(ctx)                after each rhi_create_shader and
 *                            rhi_create_pipeline returned (made or not): a
 *                            sign the device's start moves (the switch's
 *                            watchdog, port/platform/diag_host.h);
 *   moved(ctx)               while a call is waited for, when it made
 *                            progress since the last pump (OpenGL: the
 *                            compile thread used the CPU in a window of
 *                            gl_cpu_clock.h's rule, the rule limitNs is
 *                            judged by), on the calling thread: the
 *                            switch's watchdog moves too, so one compile
 *                            longer than the watch that keeps working does
 *                            not end the run; and while a fence is waited
 *                            for on a driver known to be slow and alive
 *                            (rhi_patience_alive), whose own limit ends it;
 *   limitNs                  how long one such call may take without
 *                            progress, 0 no limit.
 * Any pointer may be NULL.  Only OpenGL waits this way (its shader compiles
 * on a worker thread with a context of the same share group, gl_compile.c,
 * and its fence waits, gl_device.c gl_wait_sync); the dispatcher calls made
 * for every backend. */
typedef struct RhiWaitHooks {
    void (*pump)(void *ctx, const char *what, uint64_t heldNs);
    void (*stalled)(void *ctx, const char *what, uint64_t heldNs);
    void (*made)(void *ctx);
    void *ctx;
    uint64_t limitNs;
    void (*moved)(void *ctx); /* last: the positional initializers stay */
} RhiWaitHooks;

typedef struct RhiDeviceDesc {
    void *sdlWindow; /* SDL_Window*: the backend creates its surface/swapchain from it.
                      * NULL = headless (no swapchain; tests, tools/verify replay). */
    bool vsync;
    bool debugLayers;
    const char *appName;
    /* the hooks of rhi_set_wait_hooks, filled in by the dispatcher's rhi_init
     * when the caller leaves it NULL (a backend copies what it keeps) */
    const RhiWaitHooks *waits;
} RhiDeviceDesc;

/* The wait hooks every later rhi_init hands the backend (RhiDeviceDesc.waits),
 * copied; NULL clears them.  Kept by the dispatcher (rhi_backend.c) across
 * rhi_create_backend, as rhi_set_adapter_wanted is.  The window sets them
 * once before its first rhi_init (port/platform/window_switch.c); the tests
 * and tools set none, and their OpenGL shaders compile on the calling
 * thread as before. */
void rhi_set_wait_hooks(const RhiWaitHooks *hooks);

/* The renderer's watch on what is made outside its own caches
 * (port/render/rd_made_outside.c): called after every rhi_create_pipeline
 * and rhi_create_buffer that made one, on the thread that made it, with the
 * kind (RHI_CREATE_PIPELINE, RHI_CREATE_BUFFER), the description's
 * debugName (NULL when it has none) and a buffer's size (0 for a pipeline).
 * Not for the batches (rhi_create_pipelines, _begin): the start-up set's and
 * the background compiles', whose own lines say them.  NULL: none (the
 * default).  The hook makes no RHI call. */
enum { RHI_CREATE_PIPELINE = 1, RHI_CREATE_BUFFER = 2 };

typedef void (*RhiCreateHook)(int kind, const char *name, uint64_t bytes);
void rhi_set_create_hook(RhiCreateHook fn);

/* The device's start-up shader set, as the renderer is about to make it
 * (port/render/rd_gpu_init.c rd__gpu_init, rd_shader_plan.c): count more
 * shaders of the set to come; rhi_init starts the device with none.  The
 * dispatcher numbers each rhi_create_shader against it (RhiShaderDesc.
 * planIndex, planTotal; the size grows with a later count, and never
 * reads below the number made) until rhi_plan_end or the first
 * rhi_begin_commands, which end it (a line when the count was not the
 * number made).  rhi_plan_progress: the set's shaders made so far and its
 * size (0 and 0 when none is planned or once it ended), for the window's
 * lines from RhiWaitHooks.made.  Dispatcher-only (rhi_backend.c), on the
 * thread that makes the shaders. */
void rhi_plan_shaders(uint32_t count);
void rhi_plan_progress(uint32_t *made, uint32_t *total);
/* The set over (port/render/rd_core.c after rd__gpu_init): the made hook
 * runs once more with rhi_plan_progress at 0 and 0, so the window writes
 * the set's last line. */
void rhi_plan_end(void);

/* The backends' leftovers of an earlier device released where they can be
 * by now, on the window's thread (elsewhere nothing): OpenGL's compile
 * threads given up on whose compiles have since returned (their contexts,
 * their own windows and the library loads they held, gl_compile.c; issue
 * 233), a line for each.  Called by the window's pump (port/platform/
 * window_switch.c ico_window_switch_pump), and by rhi_init and rhi_shutdown
 * themselves, before the backend's. */
void rhi_release_leftovers(void);

/* A texture's top left w x h texels read without a wait on the caller's
 * thread, where a copy into a readback buffer is not enough: OpenGL's reads
 * wait whatever they read into (gl/gl_read_later.h), so its compile thread
 * makes this one.  Called after the submission that wrote t, which must live
 * until the answer; one at a time.  false: not here (another graphics API,
 * no compile thread): copy it into a buffer (rhi_cmd_copy_texture_to_buffer)
 * and map that at its frame slot's recycle.
 * rhi_read_later_take: 0 not done, 1 done (*rgba the caller's to free, R G B
 * A, w * 4 bytes a row; *ms the read's time on its thread), -1 failed or
 * none asked for.  rhi_read_later_drop forgets it. */
bool rhi_read_later(RhiTexture t, uint32_t w, uint32_t h);
int rhi_read_later_take(uint8_t **rgba, double *ms);
/* rhi_read_later would take one now */
bool rhi_read_later_ok(void);
void rhi_read_later_drop(void);
/* The threads a backend left inside the driver that are still there
 * (OpenGL's compile threads given up on, after a release pass; 0 for every
 * other backend), on the window's thread.  *holdsWindow (may be NULL): one
 * of them has its context current on window.  The window's close leaves
 * SDL's video to the process's end while any is (port/platform/
 * window_host.c): SDL_Quit destroys every window, unloads the OpenGL
 * library whatever its load count and closes the display connection, all
 * of which such a thread still uses should its driver call return. */
uint32_t rhi_left_in_driver(const void *window, bool *holdsWindow);

typedef enum RhiBackendKind {
    RHI_BACKEND_VULKAN = 0,
    RHI_BACKEND_D3D12 = 1,
    RHI_BACKEND_METAL = 2, /* no backend of its own: Vulkan over MoltenVK */
    RHI_BACKEND_OPENGL = 3,
    RHI_BACKEND_D3D11 = 4,
    /* the OpenGL library (port/rhi/gl) with its OpenGL ES profile: config
       name "opengles" ("gles"), chosen by the player only, never by the
       automatic pick (docs/port/BACKENDS.md) */
    RHI_BACKEND_OPENGL_ES = 5
} RhiBackendKind;

/* The kind is one of the OpenGL library's (port/rhi/gl): OpenGL or OpenGL
 * ES.  Behaviour that belongs to that library as a whole (one context
 * current on one thread, GL error codes, the deferred compiles) tests this,
 * not RHI_BACKEND_OPENGL alone (tools/check_gl_kind.py). */
static inline bool rhi_backend_is_gl(RhiBackendKind kind)
{
    return kind == RHI_BACKEND_OPENGL || kind == RHI_BACKEND_OPENGL_ES;
}

bool rhi_init(const RhiDeviceDesc *desc);
void rhi_shutdown(void);
RhiBackendKind rhi_backend(void);
/* "Vulkan", "D3D12", "Metal", "OpenGL", "D3D11", "OpenGL ES": the kind's
 * name for log lines and summaries (not a backend entry point:
 * rhi_backend.c) */
const char *rhi_backend_kind_name(RhiBackendKind kind);
const RhiLimits *rhi_limits(void);
const char *rhi_adapter_name(void);

/* The graphics cards the backend's last rhi_init looked at, in its own
 * order (Vulkan's vkEnumeratePhysicalDevices, DXGI's high-performance
 * order on Direct3D; OpenGL lists the one GL_RENDERER names), at most
 * RHI_MAX_ADAPTERS.  suitable: hardware that can run the renderer (the
 * Options > Graphics > Graphics card row lists these; a software renderer
 * such as WARP or lavapipe is listed unsuitable, though the automatic
 * pick still takes one when nothing else runs); current: the device in
 * use; automatic: the one the automatic rule picks (Vulkan: the highest
 * score; Direct3D: the first suitable); score: Vulkan's rating
 * (vk_device.c vkr_rate_device), 0 where the backend has none, -1 for a
 * device that cannot run the renderer; why: what makes it unsuitable, NULL
 * when suitable. */
#define RHI_MAX_ADAPTERS 8

typedef struct RhiAdapterInfo {
    char name[256];
    bool suitable;
    bool current;
    bool automatic;
    int score;
    const char *why;
    /* a software renderer: the processor draws (Vulkan's device type CPU;
       issue 243, rhi_adapter_refuse_software) */
    bool software;
} RhiAdapterInfo;

/* Copies up to max entries into out; returns how many the list holds
 * (0 before the first rhi_init). */
uint32_t rhi_adapter_list(RhiAdapterInfo *out, uint32_t max);
/* [video] adapter: the card the next rhi_init takes, by its exact name as
 * rhi_adapter_list gives it; NULL or "" is automatic.  The backend's own
 * environment variable (ICO_VK_DEVICE, ICO_D3D12_ADAPTER, ICO_D3D11_ADAPTER)
 * wins over it; a name no runnable device has is logged and the pick is
 * automatic; OpenGL takes the device the system gives it.  Kept by the
 * dispatcher (rhi_backend.c) across rhi_create_backend; rhi_adapter_wanted
 * returns it ("" automatic). */
void rhi_set_adapter_wanted(const char *name);
const char *rhi_adapter_wanted(void);
/* True once the device is gone (Vulkan VK_ERROR_DEVICE_LOST; D3D12
 * DXGI_ERROR_DEVICE_REMOVED, _RESET or _HUNG).  The backend logged the
 * reason once; every later call is a no-op or fails, and the caller ends
 * the session (port/platform/window_host.c). */
bool rhi_device_lost(void);
/* Tests only (no setting): while on, rhi_device_lost reports a lost device
 * as the backend would, so a caller's real query is what a test drives
 * (rd_vuprepass_selftest.c attemptTest under ICO_RD_ATTEMPTS_FAKE_LOST). */
void rhi__test_lost_fake(bool on);

/* Swapchain.  Resize is driven by rd_present from SDL window events. */
bool rhi_resize_swapchain(uint32_t width, uint32_t height, bool vsync);
RhiFormat rhi_swapchain_format(void);
/* The current swapchain's image size.  The backend rebuilds
 * the swapchain on its own (Vulkan: out of date, an Android suboptimal
 * present at another size, a lost or recreated surface; D3D12: a present
 * after the window's size changed) at the surface's size, which can differ
 * from the size the renderer last asked for; the renderer compares its
 * output size with this one at each acquire and follows it.  False (and
 * *w, *h left alone) when there is no swapchain (headless, the surface
 * released). */
bool rhi_swapchain_size(uint32_t *w, uint32_t *h);
/* The quarter turns clockwise (0 to 3) the picture is drawn with into the
 * swapchain's images: Vulkan on a surface the system shows turned (an
 * Android phone held sideways reports VkSurfaceCapabilitiesKHR.
 * currentTransform ROTATE_90, 180 or 270) makes its swapchain with that
 * transform as preTransform, so the compositor shows the images as they are
 * instead of turning each one on the GPU; the images are then
 * rhi_swapchain_size's size turned (width and height swapped at 1 and 3),
 * and the renderer draws its picture at rhi_swapchain_size's size and turns
 * it into the image last (port/render/rd_prerotate.c).  0 on every other
 * surface and backend, and with ICO_VK_PREROTATE=0 ([dev] prerotate =
 * false).  A headless Vulkan device answers ICO_VK_FAKE_TRANSFORM's 90, 180
 * or 270 as 1, 2 or 3 (the tests' twin of the turned present, which has no
 * swapchain to turn), else 0. */
uint32_t rhi_swapchain_rotation(void);
/* The surface-size poll runs at every present again for a
 * while (as it does after a swapchain is made); called at the first game
 * frame, which can come long after the window opened (the disc import and
 * extraction on a first start), so the opening scene is covered.  A no-op
 * on backends that do not poll. */
void rhi_surface_poll_restart(void);
/* Acquire the next backbuffer image for this frame; returns id 0 when the
 * swapchain must be recreated. */
RhiTexture rhi_acquire_backbuffer(void);
/* The backbuffer's state after acquire is UNDEFINED; before rhi_present the
 * caller moves it to RHI_STATE_PRESENT. */
void rhi_present(void);
/* Whether the last rhi_present reached the display: false after an acquire
 * or a present that did nothing (no swapchain, as at a 0x0 window, a
 * failed acquire, a lost surface) and after a D3D12 present that reported
 * DXGI_STATUS_OCCLUDED (the window minimised or covered: the present did
 * not wait for a vblank). */
bool rhi_present_shown(void);

/* Where the calling thread's last rhi_present spent its time (issue 123: a
 * present that blocks for 350 ms on Qualcomm's driver), in ns: lockNs the
 * wait for the backend's swapchain lock (the window thread's acquire or
 * rebuild holding it), callNs the driver's present call itself
 * (vkQueuePresentKHR), pollNs the surface-size poll after it.  Per thread
 * (the submit thread's or the render thread's present, read right after it
 * on that thread).  called: the driver's call was made; without it (no
 * present slot, the present-signal submit failed) lockNs is still the
 * lock's wait and callNs, pollNs are 0.  OpenGL: callNs is
 * SDL_GL_SwapWindow, beforeNs the blit before it (0 elsewhere), lockNs and
 * pollNs 0.  False, *out zeroed: the backend does not time them apart
 * (Direct3D 11 and 12), or the calling thread has not presented. */
typedef struct RhiPresentSplit {
    uint64_t lockNs, callNs, pollNs, beforeNs;
    bool called;
    bool logOnly; /* OpenGL: for the log's lines; the pacing's checks keep the whole present */
} RhiPresentSplit;

bool rhi_present_split(RhiPresentSplit *out);
/* The wait for room in the present queue that the next
 * rhi_acquire_backbuffer would make, made now: Direct3D 11's frame latency
 * wait (the waitable swap chain, d3d11_swapchain.c; up to 50 ms, as the
 * acquire's).  The render thread makes it at the end of a picture, after
 * that picture's present, so the next picture's reads do not hold it
 * (port/render/rd_thread.c, the display's wait ahead).  The acquire after
 * it then does not wait again: one wait a present, whichever call makes
 * it.  Its time counts as the acquire's (RhiStats.acquireNs).  True: that
 * wait is behind the next acquire (made now, or already); false: the
 * backend has no such wait (Vulkan, Direct3D 12, OpenGL), no swapchain, a
 * backbuffer still acquired, or a present that queued nothing (nothing to
 * wait for). */
bool rhi_wait_present_room(void);
/* Every submission made so far finished on the GPU: the submit thread's
 * wait before its present (port/render/rd_submit_thread.h "the GPU's end
 * first"), made without the swapchain's lock, so the recording thread's
 * acquire runs beside it.  Only with RhiLimits.slotOverlap (Vulkan's
 * timeline sync: its wait needs no lock against the recording thread's
 * slot calls); the recording thread submits nothing while the submit
 * thread works (the call guard), so "every submission" is the submit
 * thread's job's own.  A watchdog sees the wait (rhi_gpu_progress
 * waitingFor, beside the recording thread's own fence waits), so the GPU
 * hang limit applies to it; a loss found here is noted as any wait's.
 * True: waited (or nothing was left to wait for); false: the backend has
 * no such wait (the fence sync, OpenGL, Direct3D 11 and 12) or the device
 * is lost, nothing done. */
bool rhi_wait_submitted(void);
/* Whether a submission has finished on the GPU, read at once (no wait):
 * *value 0 takes the newest submission made so far (written back, so the
 * caller asks about the same one later); 1 finished, 0 still running, -1
 * the backend cannot tell (the fence sync, OpenGL, Direct3D 11 and 12, a
 * lost device, a counter read that failed).  Vulkan's timeline counter
 * read (vkGetSemaphoreCounterValue) needs no lock against the recording
 * thread, so the call guard does not wait in it (rhi_set_call_guard):
 * any thread may ask it while the submit thread works.  Read only: the submit thread's first 8 samples of the GPU's
 * end first's verdict log it as the driver's present call begins and as it
 * returns (port/render/rd_submit_thread.h); the verdict does not use it
 * (issue 179: v0.11.12's samples, which did, never counted one on the
 * Mali-G52). */
int rhi_submitted_finished(uint64_t *value);
/* The newest submission made so far (its number on the timeline sync's
 * counter: the value rhi_wait_value_ns waits for), 0 none or where the
 * backend has no such number (OpenGL, Direct3D 11 and 12).  The submit
 * thread reads it after its job's submits: the recording thread submits
 * nothing while the submit thread works (the call guard), so it is that
 * job's own. */
uint64_t rhi_last_submitted(void);
/* One unbounded wait until submission `value` (rhi_last_submitted) has
 * finished on the GPU: this device's single-semaphore wait
 * (vkWaitSemaphores, or its KHR entry point, with no timeout: the form the
 * recording thread's fence waits make every picture), with no lock against
 * the recording thread, as rhi_wait_submitted (the timeline sync with the
 * slots apart only).  *ns the time it blocked.  Returns 0 when it waited
 * the submission out (or value 0: nothing to wait for), RHI_WAIT_NONE where
 * the backend has no such wait (the fence sync, a lost device, OpenGL,
 * Direct3D 11 and 12), else the wait's own failure (Vulkan's VkResult; a
 * device loss is noted as any wait's).  The watchdog sees it as
 * rhi_wait_submitted's (rhi_gpu_progress).  The submit thread's samples
 * for the GPU's end first's verdict (port/render/rd_submit_thread.h). */
#define RHI_WAIT_NONE INT32_MIN
int32_t rhi_wait_value_ns(uint64_t value, uint64_t *ns);
/* The window's surface (the Android lifecycle).
 * rhi_release_surface waits for the GPU, destroys the swapchain and the
 * surface and keeps the device and everything made on it: the app goes to
 * the background, where the system takes the window away.  Until a surface
 * is made again rhi_acquire_backbuffer returns id 0 and rhi_present does
 * nothing; rhi_swapchain_format keeps the last swapchain's format.
 * rhi_recreate_surface makes a surface on window (an SDL_Window*; NULL: the
 * one rhi_init was given) and a swapchain at the window's pixel size with
 * the last vsync setting; a surface still there is released first.  False
 * when the window has no native surface yet (the caller tries again later)
 * or the device is headless.  Vulkan also does this itself when an acquire
 * or a present returns VK_ERROR_SURFACE_LOST_KHR (that frame is skipped),
 * and rhi_resize_swapchain without a surface tries to make one.  D3D12: the
 * swapchain stays on its window; release does nothing, recreate returns
 * whether there is a swapchain. */
void rhi_release_surface(void);
bool rhi_recreate_surface(void *window);

/* Resources.  Create/destroy are not frame-safe: destroy defers internally
 * until the frames in flight that may reference the handle have retired. */
RhiBuffer rhi_create_buffer(const RhiBufferDesc *desc);
void rhi_destroy_buffer(RhiBuffer b);
/* UPLOAD and READBACK only; persistently mapped, returns the same pointer
 * each time.  Direct3D 11 refreshes a READBACK buffer's contents only inside
 * this call (its shadow is written from the staging copy here), so read a
 * readback after calling it again past the copy's fence, as every caller
 * does. */
void *rhi_map_buffer(RhiBuffer b);
void rhi_unmap_buffer(RhiBuffer b);
/* UPLOAD only: the CPU has written nothing at or past byte `hi` of the
 * buffer since the current frame slot began (rhi_wait_frame), so a list of
 * this frame reads no byte at or past it that this frame wrote.  The
 * renderer's ring calls it from each allocation with the end of what it has
 * handed out (port/render/rd_replay.c rd__ring_alloc; the ring is
 * append-only within a frame).  The first call of a frame sets the mark,
 * later ones raise it.  Direct3D 11 writes only the bytes under the mark
 * from the buffer's CPU copy at a submit (d3d11_device.c rhi_submit); a
 * buffer never noted is written over every range a list reads, as before.
 * Vulkan, Direct3D 12 and OpenGL read the mapped memory itself: a no-op. */
void rhi_buffer_note_written(RhiBuffer b, uint64_t hi);

RhiTexture rhi_create_texture(const RhiTextureDesc *desc);
void rhi_destroy_texture(RhiTexture t);
RhiSampler rhi_create_sampler(const RhiSamplerDesc *desc);
void rhi_destroy_sampler(RhiSampler s);

RhiShader rhi_create_shader(const RhiShaderDesc *desc);
void rhi_destroy_shader(RhiShader s);
RhiBindGroupLayout rhi_create_bind_group_layout(const RhiBindGroupLayoutDesc *desc);
void rhi_destroy_bind_group_layout(RhiBindGroupLayout l);
RhiBindGroup rhi_create_bind_group(
    const RhiBindGroupDesc *desc); /* transient: valid for the current frame only */
RhiPipeline rhi_create_pipeline(const RhiPipelineDesc *desc);
/* Several pipelines at once (the renderer's start-up set): what
 * the backend keeps in its own tables (pool slots, pipeline layouts, root
 * signatures) is made on the calling thread before and after, and the
 * driver's compiles run on worker threads, each calling
 * vkCreateGraphicsPipelines through the one VkPipelineCache (internally
 * synchronised) or ID3D12Device::CreateGraphicsPipelineState (free
 * threaded).  Workers: the logical cores less one, at least 1, at most 8
 * (RHI_PIPELINE_THREADS_MAX); a single pipeline with no wait function,
 * a build without threads or a failed thread start compiles on the
 * calling thread.  out[i] is descs[i]'s pipeline, {0} where it
 * failed (logged as rhi_create_pipeline logs it).  Returns how many were
 * created.  batch may be NULL; see RhiPipelineBatch. */
#define RHI_PIPELINE_THREADS_MAX 8u

typedef struct RhiPipelineBatch {
    /* in, optional: called on the calling thread about every
     * RHI_PIPELINE_WAIT_MS while the workers compile, with how many of the
     * n are finished; it may use the RHI (present a frame, create a
     * pipeline of its own): the workers touch nothing but the driver */
    void (*wait)(void *ctx, uint32_t finished);
    void *ctx;
    /* out, optional (n entries): each pipeline's compile time in ms, as the
     * worker measured it around the driver call (0 where it failed before) */
    float *ms;
    /* out: the threads that compiled (1: the calling thread) */
    uint32_t threads;
    /* in, optional: at most this many worker threads (0: the backend's
     * choice); a device whose driver dies compiling in parallel takes 1 */
    uint32_t maxThreads;
    /* in, optional: called on the compiling thread (a worker, or the
     * calling thread) right before and right after the driver's call for
     * descs[index] (issue 161: the renderer keeps which pipelines are inside
     * the driver, so the start-up activity note names the one a stall is
     * in).  They must only note it (no RHI, no file).  The Vulkan backend
     * calls them; the others leave them uncalled. */
    void (*begin)(void *ctx, uint32_t index);
    void (*end)(void *ctx, uint32_t index);
} RhiPipelineBatch;

#define RHI_PIPELINE_WAIT_MS 50u
uint32_t rhi_create_pipelines(const RhiPipelineDesc *descs, uint32_t n, RhiPipeline *out,
                              RhiPipelineBatch *batch);
/* Several pipelines compiled while the caller goes on (the renderer's
 * background finisher, port/render/rd.h rd_pipelines_background_start):
 * begin makes on the calling thread what rhi_create_pipelines makes there
 * before its workers start (pool slots, pipeline layouts), starts the
 * workers (at most maxThreads, 0 the backend's choice; lowPriority: each
 * at SDL_THREAD_PRIORITY_LOW) and returns at once; the workers touch only
 * the driver (vkCreateGraphicsPipelines through the internally
 * synchronised pipeline cache).  NULL when the backend has no such call
 * (Direct3D 12, Direct3D 11 and OpenGL: nothing done) or n is 0.  end, on
 * the thread that began (the one that owns the RHI): with wait false it
 * returns false at once while any compile goes on; else (or once all have
 * finished) it waits for the workers, makes the pipelines as
 * rhi_create_pipelines does after its workers (out[i] descs[i]'s pipeline,
 * {0} where it failed; ms[i] its compile time, optional; *threads the
 * workers, optional), frees jobs and returns true.  A begun set is always
 * ended before rhi_shutdown. */
typedef struct RhiPipelineJobs RhiPipelineJobs;
RhiPipelineJobs *rhi_create_pipelines_begin(const RhiPipelineDesc *descs, uint32_t n,
                                            uint32_t maxThreads, bool lowPriority);
bool rhi_create_pipelines_end(RhiPipelineJobs *jobs, bool wait, RhiPipeline *out, float *ms,
                              uint32_t *threads);
void rhi_destroy_pipeline(RhiPipeline p);

/* ------------------------------------------------------------ commands
 * One command list per frame is enough for the game; rd_core may open a
 * second for texture uploads.  Lists are submitted in order.  Barriers are
 * needed only when a texture changes state: two writes in the same state
 * (copy after copy into one texture, render pass after render pass on one
 * target) are ordered by the backend.  RHI_STATE_STORAGE is the exception
 * on every backend: fragment shader stores are ordered within a pass (the
 * interlock or ROV) and by the barrier that takes the texture out of
 * STORAGE, never across two passes that leave it in STORAGE (the Vulkan
 * hazard tracking records attachment and transfer writes only, OpenGL's
 * glMemoryBarrier and D3D12's transition go at the barrier).  A caller
 * moves the texture out of STORAGE between two storage passes on it, as
 * the renderer's endPass does (rd_replay.c). */
RhiCommandList rhi_begin_commands(void);
void rhi_end_commands(RhiCommandList cl);
void rhi_submit(RhiCommandList cl);
/* Block until the GPU has finished the frame submitted RHI_FRAMES_IN_FLIGHT
 * frames ago; rd_core calls it before reusing a ring region.  It is also the
 * frame boundary: it starts a new frame, and the command lists and transient
 * bind groups of the frame that used the same slot are recycled.  Call it
 * once per frame, before recording. */
void rhi_wait_frame(void);
/* The frame-in-flight slot (0 .. RHI_FRAMES_IN_FLIGHT - 1) of the frame
 * rhi_wait_frame last started: the slot whose previous use the GPU has
 * finished.  Per-frame resources outside the RHI (upload buffers, query
 * results) are keyed by it, not by a counter of their own. */
uint32_t rhi_frame_slot(void);
/* true when rhi_begin_commands can give one more list in the current slot
 * (Vulkan: fewer than its lists a slot are begun; the others always).  The
 * renderer asks before it ends a picture's list to begin the present's own
 * (rd_submit.c): with no list left the present's pass shares the scene's
 * list instead, so the picture is still presented and no acquired image is
 * left waiting for a present that never comes. */
bool rhi_commands_left(void);
/* Full GPU idle, for shutdown, resize and verification readbacks. */
void rhi_wait_idle(void);
/* Full GPU idle, then every deferred destroy is carried out now, the current
 * frame's included (rhi_wait_idle leaves that slot's).  For a caller that is
 * about to ask for a large allocation after freeing textures, so the memory is
 * really back.  Only with no command list open (between frames). */
void rhi_collect_garbage_now(void);

void rhi_cmd_barrier(RhiCommandList cl, const RhiTextureBarrier *barriers, uint32_t count);
void rhi_cmd_begin_render_pass(RhiCommandList cl, const RhiRenderPassDesc *pass);
void rhi_cmd_end_render_pass(RhiCommandList cl);
void rhi_cmd_set_viewport(RhiCommandList cl, const RhiViewport *vp);
void rhi_cmd_set_scissor(RhiCommandList cl, const RhiRect *rect);
void rhi_cmd_set_pipeline(RhiCommandList cl, RhiPipeline p);
void rhi_cmd_set_bind_group(RhiCommandList cl, uint32_t group, RhiBindGroup bg);
/* Binds a group with the offsets of its layout's
 * RHI_BIND_UNIFORM_BUFFER_DYNAMIC slots, one per such slot in ascending slot
 * order (count = their number), each a multiple of rhi_limits()->uniformAlign
 * and added to the binding's base offset.  rhi_cmd_set_bind_group is this call
 * with every offset 0.  Binding the group already bound with the same
 * offsets records nothing on any backend (the bind cache: docs/port/RHI.md
 * "The bind cache"; RhiStats.bindGroupBindsSkipped), nor does a bind of
 * the pipeline bound (by its id) or a set of the viewport, scissor, vertex
 * or index buffer, stencil reference or blend constant in force. */
void rhi_cmd_set_bind_group_offsets(RhiCommandList cl, uint32_t group, RhiBindGroup bg,
                                    const uint32_t *offsets, uint32_t count);
void rhi_cmd_set_vertex_buffer(RhiCommandList cl, uint32_t binding, RhiBuffer b, uint64_t offset);
void rhi_cmd_set_index_buffer(RhiCommandList cl, RhiBuffer b, uint64_t offset, bool u32);
void rhi_cmd_set_stencil_ref(RhiCommandList cl, uint8_t ref);
void rhi_cmd_set_blend_constant(RhiCommandList cl, const float rgba[4]);
/* Dynamic state (RhiPipelineDesc.dynamic): the depth test, write
 * and compare of a RHI_DYN_DEPTH pipeline, the attachment-0 blend of a
 * RHI_DYN_BLEND one; a no-op on a backend whose limits say false.  The
 * backend skips a set equal to the last one and re-emits after a bind. */
void rhi_cmd_set_depth_state(RhiCommandList cl, bool test, bool write, RhiCompare cmp);
/* The depth bounds of the bound pipeline (RhiDepthStencilState.depthBounds):
 * a fragment is kept only where the depth already stored at its sample lies
 * in [min, max].  Set after each bind of such a pipeline, before its draws;
 * a no-op for a pipeline without the test and on a backend without
 * RhiLimits.depthBounds. */
void rhi_cmd_set_depth_bounds(RhiCommandList cl, float min, float max);
void rhi_cmd_set_blend_state(RhiCommandList cl, const RhiBlendState *blend);

/* A by-region barrier inside the open pass between the attachments'
 * writes so far and their reads as input attachments by the draws that
 * follow (RHI_LOCAL_READ_COLOR: colour writes -> fragment reads;
 * RHI_LOCAL_READ_DEPTH: depth writes -> fragment reads; RHI_LOCAL_READ_BACK:
 * fragment reads -> the next draws' depth writes).  Vulkan dynamic
 * rendering local read; a no-op on D3D12. */
enum { RHI_LOCAL_READ_COLOR = 1u, RHI_LOCAL_READ_DEPTH = 2u, RHI_LOCAL_READ_BACK = 4u };

void rhi_cmd_local_read_barrier(RhiCommandList cl, uint32_t mask);
void rhi_cmd_draw(RhiCommandList cl, uint32_t vertexCount, uint32_t firstVertex,
                  uint32_t instanceCount);
void rhi_cmd_draw_indexed(RhiCommandList cl, uint32_t indexCount, uint32_t firstIndex,
                          int32_t vertexOffset, uint32_t instanceCount);

/* Copies, outside render passes.  Texture<->texture copies replace the
 * game's VRAM-to-VRAM moves (gif_MoveImage, ZFog's Z copy, queen barrier's
 * framebuffer grab).  Textures must be in COPY_SRC / COPY_DST state. */
/* Buffer copy: fills RHI_MEM_DEVICE buffers (meshes) from an UPLOAD buffer.
 * Buffers have no rhi_cmd_barrier (a vertex shader's stores have their own
 * bracket, rhi_cmd_buffer_store_begin / _end below); the backend makes the written range
 * visible to every later vertex, index, uniform, storage and copy read, and
 * the copy waits for every earlier read or copy of the
 * destination recorded or submitted before it, so a range the GPU may still
 * be reading for an earlier frame can be rewritten by a copy. */
void rhi_cmd_copy_buffer(RhiCommandList cl, RhiBuffer src, uint64_t srcOffset, RhiBuffer dst,
                         uint64_t dstOffset, uint64_t size);
void rhi_cmd_copy_buffer_to_texture(RhiCommandList cl, RhiBuffer src, uint64_t srcOffset,
                                    uint32_t rowPitch, RhiTexture dst, uint32_t mip,
                                    RhiRect region);
void rhi_cmd_copy_texture(RhiCommandList cl, RhiTexture src, RhiRect srcRegion, RhiTexture dst,
                          int32_t dstX, int32_t dstY);
/* A texture's region into a buffer (the texture in COPY_SRC), rows
 * rowPitch bytes apart from dstOffset.  Into a device buffer a shader can
 * read (made with RHI_BUF_VERTEX, _INDEX, _UNIFORM or _STORAGE_READ) the
 * copy is ordered as rhi_cmd_copy_buffer's: it waits for every earlier
 * read of the buffer, and the written range is visible to every later
 * vertex, index, uniform, storage and copy read (the VU vertex pre-pass's
 * record, port/render/rd_replay_vu.c rd__vu_prepass).  Into any other buffer (a
 * readback, a copy staging buffer) only later copies and the host see it. */
void rhi_cmd_copy_texture_to_buffer(RhiCommandList cl, RhiTexture src, RhiViewAspect aspect,
                                    RhiRect region, RhiBuffer dst, uint64_t dstOffset,
                                    uint32_t rowPitch);

/* The bracket around the passes whose vertex shaders store to buf
 * (RHI_BIND_STORAGE_BUFFER_RW; the VU record, port/render/rd_replay_vu.c
 * vuRecPassBegin), outside render passes: _begin before the first such
 * pass, _end after the last.  _begin orders the stores after every
 * earlier read, copy and store of the buffer (recorded or submitted
 * before it); _end makes them visible to every later vertex, index,
 * uniform, storage and copy read, as a copy into the buffer would be
 * (rhi_cmd_copy_texture_to_buffer).  Vulkan: memory barriers from the read
 * stages to the vertex shader's stores and back, the second held back with
 * the next pass's or copy's barriers.  OpenGL ES: glMemoryBarrier with the
 * storage bit at _begin, with every read's bit at _end.  Both return false
 * and do nothing where the backend has no vertex stores
 * (RhiLimits.vertexStores false: D3D12, Direct3D 11 and desktop OpenGL in
 * this release), so a caller never stores there. */
bool rhi_cmd_buffer_store_begin(RhiCommandList cl, RhiBuffer buf);
bool rhi_cmd_buffer_store_end(RhiCommandList cl, RhiBuffer buf);

/* The compute twin of the store bracket: around the dispatches whose
 * compute shaders store to buf (the VU record's compute builds), outside
 * render passes: _begin orders the stores after every earlier read, copy
 * and store of the buffer; _end makes them visible to every later vertex,
 * index, uniform, storage (compute ones too) and copy read.  Vulkan: memory
 * barriers from the read stages to the compute shader and back, held back
 * with the next pass's, copy's or dispatch's barriers.  Both return false
 * and do nothing where RhiLimits.computeStores is false. */
bool rhi_cmd_buffer_compute_begin(RhiCommandList cl, RhiBuffer buf);
bool rhi_cmd_buffer_compute_end(RhiCommandList cl, RhiBuffer buf);

/* gx x gy x gz workgroups of the bound compute pipeline
 * (RhiPipelineDesc.compute; its bind groups as a draw's), outside render
 * passes, inside the compute bracket above.  Refused (logged, the first
 * few) inside a pass or without a compute pipeline bound; a no-op where
 * RhiLimits.computeStores is false.  Counted in RhiStats.dispatches. */
void rhi_cmd_dispatch(RhiCommandList cl, uint32_t gx, uint32_t gy, uint32_t gz);

/* Multisampling: src, a multisampled RGBA8_UNORM texture in
 * RHI_STATE_COPY_SRC, into dst, a single-sampled one of its size and format
 * in RHI_STATE_COPY_DST, each pixel the mean of its samples (Vulkan
 * vkCmdResolveImage; D3D12 ResolveSubresource, the backend moving both to
 * the resolve states and back).  Outside render passes; both stay in their
 * states.  A depth is resolved by a shader (the renderer's own pass). */
void rhi_cmd_resolve_color(RhiCommandList cl, RhiTexture src, RhiTexture dst);

/* Debug markers: no-ops without debug layers. */
void rhi_cmd_begin_label(RhiCommandList cl, const char *name);
void rhi_cmd_end_label(RhiCommandList cl);

/* GPU loss diagnostics (docs/port/RHI.md, "Device loss").
 *
 * rhi_cmd_checkpoint: a marker the GPU writes when it gets there, read back
 * after a device loss to say how far the work went.  The marker is an
 * opaque value the caller can name later (the renderer passes its pass
 * ring's sequence numbers, port/render/rd_passring.h).  Vulkan with
 * VK_NV_device_diagnostic_checkpoints and the switch on
 * (ICO_GPU_CHECKPOINTS=1, ico-pc.ini gpu_checkpoints); on D3D12 under the
 * same switch, a DRED marker "pass #N" kept as the breadcrumb context of
 * the next operation (d3d12_cmd.c rhi_cmd_checkpoint); a no-op otherwise.
 * Inside or outside a render pass.
 *
 * rhi_set_submit_tag: the replay and frame numbers the next submissions
 * belong to, kept with each submission's timeline or fence value so the
 * loss report names the frame a wait was stuck on. */
void rhi_cmd_checkpoint(RhiCommandList cl, const void *marker);
void rhi_set_submit_tag(uint32_t replay, uint32_t frame);

/* The second-source guard, for a device whose driver blends a command
 * list's first pass without a depth attachment by the first output where
 * the factors name the second (found on the Adreno 640's OpenGL ES by the
 * renderer's flat self-test, rd_flat_hw.c; docs/port/RENDER_PERF_4.md "The
 * guard").  level 0: off.  1: a scratch pass before a list's first pass
 * where that pass has no depth.  2: such a first pass takes a scratch depth
 * (never loaded, cleared, tested, written or stored).  3: every pass
 * without a depth that blends by the second source takes it.  4: level 3
 * with a D32F depth cleared at its attachment.  Every other draw and pass
 * is untouched, and the picture is the same bytes at every level on a
 * driver without the fault.  Returns the level in force: the OpenGL
 * backend's alone (0 elsewhere, where nothing changes).  0 at rhi_init. */
int rhi_guard_dual_no_depth(int level);

/* The GPU's progress as the submitting thread last saw it, for a watchdog
 * on another thread while that thread may be blocked inside the driver
 * (port/platform/diag_host.h ico_diag_set_gpu_hang): no call into the
 * driver, plain reads of values the submitting thread stores atomically.
 *   submitted     the newest submission's number (Vulkan: the timeline
 *                 value it signals), 0 before the first;
 *   finished      the newest number the submitting thread saw finished
 *                 (a wait that returned, a read of the counter before one);
 *   waitingFor    the number a wait in progress blocks on (rhi_wait_frame,
 *                 rhi_wait_idle, a readback), 0 when none is in progress;
 *   waitingNs     how long that wait has blocked so far;
 *   submittedAgoNs how long ago the newest submission was made;
 *   replay, frame the newest submission's rhi_set_submit_tag;
 *   openReplay, openFrame
 *                 the tag of the oldest submission of the last seven made
 *                 (the eighth slot is the one a submit in progress
 *                 overwrites) that is above `finished` (the first the GPU had not been
 *                 seen to finish), 0 and 0 when none is (or the backend
 *                 keeps no history); `finished` is as the submitting
 *                 thread last saw it, so an old one may be listed that the
 *                 GPU did finish;
 *   lostReplay, lostFrame
 *                 the tag of the submission whose wait failed with the
 *                 device lost (the loss report's "the wait that failed"), 0
 *                 and 0 when no wait failed (a vkQueueSubmit that failed
 *                 has no number yet) or it is no longer in the eight;
 *   bgPipesDone   the compiles of rhi_create_pipelines_begin's sets that
 *                 have returned since rhi_init (a count that only grows:
 *                 the background set's own heartbeat while nothing takes
 *                 its batch), bgPipesLeft those begun and not returned
 *                 (0 when none is in progress, a set whose compiles have
 *                 all returned and is not ended yet included); 0 and 0 on
 *                 a backend with no background creation;
 *   headKnown, headNs
 *                 with a wait in progress above `finished`: how long ago
 *                 the submitting threads last saw the GPU finish a
 *                 submission (the time `finished` last moved), so how long
 *                 the GPU's current submission has been its current one at
 *                 most (a finish seen late makes it shorter by that lag; a
 *                 finish not seen at all longer).  0 with no wait in
 *                 progress or one at or below `finished`.  headKnown false
 *                 (headNs 0) when no finish has been seen since the device
 *                 came up, and on every backend but Vulkan.
 * A wait in progress whose number is above finished is work the GPU has
 * not finished: while the wait has not returned, it is still running.
 * False (and *out zeroed) when the backend does not track it (Direct3D 12)
 * or no device is up. */
typedef struct RhiGpuProgress {
    uint64_t submitted, finished, waitingFor;
    uint64_t waitingNs, submittedAgoNs;
    uint32_t replay, frame;
    uint32_t openReplay, openFrame, lostReplay, lostFrame;
    uint32_t bgPipesDone, bgPipesLeft;
    bool headKnown;
    uint64_t headNs;
} RhiGpuProgress;

bool rhi_gpu_progress(RhiGpuProgress *out);

/* -------------------------------------------------- verification helpers
 * Synchronous readback of a whole texture into caller memory as tightly
 * packed rows (RGBA8 or R32F for depth).  Slow; only used by the frame-dump
 * path and the headless replayer (tools/verify).  Mip 0 only; texels are
 * the format's raw bytes (BGRA order for the swapchain format).  The caller
 * puts the texture in RHI_STATE_COPY_SRC first (backends do not track
 * state); it stays there.  Work already submitted completes first. */
bool rhi_readback_texture(RhiTexture t, RhiViewAspect aspect, void *dst, size_t dstSize,
                          uint32_t *outRowPitch);

/* ------------------------------------------------------------- performance
 * Counters since rhi_init, cumulative: the caller takes differences
 * (rd_core's per-replay records).  D3D12 keeps the counts at the Vulkan
 * backend's points (d3d12_device.c rhi_get_stats; its bind group counts
 * differ, docs/port/RHI.md) and reads 0 in the memory gauges,
 * memoryAllocs, memoryFrees, memoryFallbacks and orderBarriers.  The
 * *Ns fields are CPU time in the backend: fenceWaitNs blocked on GPU
 * completion (rhi_wait_frame, rhi_wait_idle, readbacks), acquireNs in the
 * swapchain acquire, presentNs in the present call, createNs in
 * rhi_create_buffer and rhi_create_texture (the memory allocation and the
 * object's creation). */
/* The kinds of the driver's recording calls RhiStats.driverNs and
 * driverCalls are kept by (Vulkan: port/rhi/vk/vk_drv_time.h names the
 * vkCmd* calls of each) */
enum {
    RHI_DRV_DRAW,     /* the draws */
    RHI_DRV_PIPELINE, /* the pipeline binds */
    RHI_DRV_SETS,     /* the descriptor set binds */
    RHI_DRV_STATE,    /* viewport, scissor, stencil reference, blend constant,
                         dynamic depth and blend, vertex and index buffers */
    RHI_DRV_PASS,     /* the render passes' begins and ends */
    RHI_DRV_BARRIER,  /* the pipeline barriers */
    RHI_DRV_COPY,     /* copies, clears, fills, resolves, dispatches */
    RHI_DRV_OTHER,    /* queries, timestamps, labels, checkpoints */
    RHI_DRV_KINDS
};

typedef struct RhiStats {
    uint64_t buffersCreated, buffersDestroyed;
    uint64_t texturesCreated, texturesDestroyed;
    uint64_t memoryAllocs, memoryFrees; /* device memory allocations (VkDeviceMemory, heaps) */
    /* of memoryAllocs, those shared by RHI_TEX_SHARED_MEMORY textures (Vulkan) */
    uint64_t sharedAllocs;
    uint64_t bindGroups;    /* transient bind groups created */
    uint64_t pipelineBinds; /* pipeline changes recorded (a repeat of the bound one is not) */
    /* dynamic depth and blend commands recorded (vkCmdSetDepthTestEnable
     * and the five others, each one): a value equal to the one in force is
     * not (Vulkan, vk_cmd.c vkr_flush_dynamic; 0 on D3D12) */
    uint64_t dynamicSets;
    /* of those, the blend equation commands recorded for a draw with
     * blending off (blendEqOffSets), and of these the ones whose replaced
     * equation held a SRC1 factor (dualLeftovers): RADV on Mesa 25 reads a
     * SRC1 factor as dual-source blending even with blending off, which on
     * RDNA3 cards loses every other column of a one-output draw (issues 146
     * and 154; vk_cmd.c vkr_flush_dynamic; OpenGL counts the same, 0 on
     * Direct3D 11 and 12) */
    uint64_t blendEqOffSets, dualLeftovers;
    uint64_t bindGroupBinds; /* bind group changes recorded (likewise) */
    /* Vulkan: the vkCmdBindDescriptorSets calls that bound them (fewer
     * than bindGroupBinds where consecutive changed sets went in one call,
     * rhi_bind_cache.h rhi_bind_join_enabled), and of bindGroupBinds those
     * of a set the slot already held with other dynamic offsets alone (the
     * binds per-draw words passed another way would leave out).  0 on the
     * other backends */
    uint64_t bindGroupCalls, bindGroupOffsetBinds;
    /* The bind cache (docs/port/RHI.md "The bind cache"): the calls that
     * found the command list already holding what they asked for and so
     * recorded nothing.  pipelineBindsSkipped: rhi_cmd_set_pipeline with
     * the pipeline bound (the same id); bindGroupBindsSkipped:
     * rhi_cmd_set_bind_group(_offsets) with the group and dynamic offsets
     * the slot holds; stateSetsSkipped: rhi_cmd_set_viewport, _scissor,
     * _vertex_buffer, _index_buffer, _stencil_ref and _blend_constant equal
     * to the value in force, the dynamic depth and blend commands a draw
     * did not record because rhi_cmd_set_depth_state / _blend_state since
     * the last draw asked for the value in force (Vulkan, OpenGL), and on
     * Direct3D 11 the objects of a pipeline change that the list already
     * had bound (its shaders, input layout, topology, rasterizer, blend
     * and depth-stencil state) */
    uint64_t pipelineBindsSkipped, bindGroupBindsSkipped, stateSetsSkipped;
    /* OpenGL: the entries of the groups bound (one bind each: a buffer
     * range, a texture and its sampler, an image) and of them those skipped
     * because their binding point already held the same (gl_cmd.c
     * gl_bind_groups); 0 on the other backends, which bind a group whole */
    uint64_t entryBinds, entryBindsSkipped;
    uint64_t draws, renderPasses, barriers, copies;
    /* Vulkan: of renderPasses, those begun as VkRenderPass objects
     * (vkCmdBeginRenderPass: a device without dynamic rendering, a driver
     * row of rhi_pass_row.h, [dev] legacy_passes; RhiLimits.passObjectsRow
     * names Qualcomm's row, issue 123's attempt); 0 elsewhere */
    uint64_t passObjects;
    /* compute dispatches recorded (rhi_cmd_dispatch: the VU record's under
     * the compute builds; Vulkan, 0 elsewhere); not in draws */
    uint64_t dispatches;
    uint64_t submits, presents;
    uint64_t fenceWaits, fenceWaitNs;
    uint64_t waitIdles, readbacks;
    uint64_t acquireNs, presentNs;
    /* Vulkan: the pictures whose present list's submit found the acquired
     * image already free (the acquire's fence signalled) and those it did
     * not; the acquires of the ahead form (no wait) are in neither.  0 on
     * the other backends (window_scene_acquire_text prints nothing) */
    uint64_t acquireReadyAtSubmit, acquireNotReady;
    uint64_t createNs;
    /* OpenGL and OpenGL ES: the CPU's time in the texture uploads' calls (a
     * driver over a virtual graphics device answers each only once the host
     * has the bytes, and the GPU's span covers that wait); 0 on the others,
     * whose uploads are commands */
    uint64_t textureUploadNs;
    /* swapchains made (rhi_resize_swapchain, a surface made again, a
     * rebuild a present found necessary): the first present on a new one
     * carries its warm-up (window_host.c, pace_first_present_pause) */
    uint64_t swapchains;
    /* the by-region barriers before destination-read draws that only the
     * validation layer's synchronisation checks need (Vulkan, under the
     * layer or ICO_VK_STORAGE_BARRIERS=1; vk_cmd.c vkr_dst_order): not in
     * barriers, which counts what a release build records */
    uint64_t orderBarriers;
    /* Vulkan: of barriers, those whose first scope holds fragment work and
     * whose second holds the vertex, compute or copy stages (vk_cmd.c
     * vkr_hold_note): each makes every later vertex, compute and copy
     * command, the next picture's too, wait for the fragment work before it,
     * so a picture's uploads, VU record and vertex work cannot overlap the
     * picture before's fragment work across it (issue 179).  A texture
     * upload over a sampled texture is one by its nature (the copy waits
     * for the earlier sampling); 0 on the other backends */
    uint64_t fragmentHolds;
    /* gauges, not counts: the device memory objects alive now and
     * the most ever, their bytes, and the device's limit on their number
     * (Vulkan; 0 elsewhere) */
    uint64_t memoryLive, memoryPeak, memoryLiveBytes, memoryPeakBytes, memoryLimit;
    /* allocations a memory type of their kind refused that another took
     * (Vulkan: a full PCIe BAR window, uploads then in system memory) */
    uint64_t memoryFallbacks;
    /* a gauge: the current swapchain's images (Vulkan; 0 elsewhere), for
     * the FIFO fallback's line (window_host.c present_fallback_switch) */
    uint64_t swapImages;
    /* a gauge: of them, those acquired and not yet handed back by a
     * present (Vulkan; 0 elsewhere), for the 10 s line's "images: 10, in
     * use 1"; while the call guard is busy the hand-over's count, as every
     * counter here */
    uint64_t swapAcquired;
    /* The pipeline pool (both backends): its size (RHI_PIPELINE_POOL_MAX),
     * the pipelines alive now and the most alive at once (gauges); the
     * creations refused because the pool was full (pipelinePoolFull) and
     * those that failed otherwise (pipelineFailures: the driver's error,
     * or a description the backend refused, its line in the log), counts;
     * pipelineLastError: the driver's error of the last failure that had
     * one (a VkResult or an HRESULT), 0 when the last failure was the
     * description's.  The renderer reads them around a creation to say
     * why it failed (rd_pipeline.c failReason). */
    uint64_t pipelinePoolSize, pipelinesLive, pipelinesPeak;
    uint64_t pipelinePoolFull, pipelineFailures;
    int64_t pipelineLastError;
    /* A property of the backend, not a count: its fence waits (fenceWaitNs)
     * hold the display's wait as well as the GPU's (OpenGL: under FIFO a
     * driver may block in glClientWaitSync for the display's queue, not in the
     * swap; not on Wayland, where its swaps never wait for the display).  Vulkan, D3D12 and D3D11 keep the display's wait in acquireNs
     * and presentNs alone (false).  The window's present allowance then
     * takes the whole wait as the display's (port/platform/window_host.c
     * present_once, pace_policy.h PaceBudget) */
    bool fenceWaitsHoldDisplay;
    /* Direct3D 11 (d3d11_cmd.c d11_last_draw_text): a function giving the
     * last draw recorded as one line of text (the viewport, scissor,
     * targets, topology, the pipeline's blend, depth and rasterizer state,
     * the constant buffer windows, the feature level and options; NULL
     * before the first draw), which the self-tests' failure lines append
     * (rd_blend_selftest.c, rd_fog_path.c: issue 126, both read back the
     * cleared target).  A function, so the text is made only when a line
     * wants it; NULL on the other backends */
    const char *(*lastDrawText)(void);
    /* OpenGL on a virtual graphics device (RhiLimits.firstDrawCompiles;
     * gl_warm.c): the longest single draw or copy call since the function
     * was last called, in ms, with its words into out: the pipeline's two
     * shaders and whether it was drawn with when it was made (out NULL:
     * forgotten).  NULL on every other device */
    double (*slowCallTake)(char *out, size_t size);
    /* Direct3D 11: the bytes the submits wrote from upload buffers' CPU
     * copies into their GPU buffers (UpdateSubresource1 and the mapped
     * constant buffers; d3d11_resource.c d11_buffer_flush), a count; 0 on
     * the other backends, whose GPU reads the mapped memory itself */
    uint64_t uploadWriteBytes;
    /* Direct3D 11 and 12: the adapter's local video memory segment
     * (IDXGIAdapter3::QueryVideoMemoryInfo): the budget the system gives
     * this process, what it uses now, and what it can still reserve, bytes.
     * Read at most four times a second.  0 where the adapter does not say
     * (a Windows without IDXGIAdapter3).  Vulkan: the device-local heaps'
     * budget and use from VK_EXT_memory_budget where offered (free = budget
     * less use), not on a tile-based phone GPU (vk_device.c); 0 there and on
     * OpenGL */
    uint64_t videoMemBudget, videoMemUsage, videoMemAvailable;
    /* Vulkan: fragmentHolds by kind and site (vk_cmd.c vkr_hold_note):
     * holdSites[RHI_HOLD_KIND_VERTEX] those whose second scope holds vertex or
     * compute work (the top of the pipe, indirect, vertex input, the
     * pre-rasterisation shaders, compute: a picture's VU record and vertex
     * work wait behind the fragment work before it), holdSites
     * [RHI_HOLD_KIND_COPY] those whose second scope holds only the transfer
     * stage (later copies wait; vertex work only where a copy's own
     * barrier passes the wait on); the site index RHI_HOLD_SITE_* (the
     * list's opening barrier, the held-back barriers, a pass's or copy's
     * own, a buffer copy's wait, the global barriers, the external
     * compute's bracket).  Counts, summed over both: fragmentHolds; 0 on
     * the other backends */
    uint64_t holdSites[2][8];
    /* Every backend (rhi_traffic.h, counted in rhi_backend.c's forwarders,
     * no backend call): the attachment bytes the render passes ask a
     * tile-based GPU to load (LOAD) and store (STORE), colour and
     * depth-stencil apart, those cleared in tile memory (CLEAR: no read),
     * the passes' render-area texels, the texture copies' bytes (each copy
     * once: the bytes read, as many written), and the passes with an attachment the table did not know
     * (counted at 4 bytes a texel).  Uncompressed: a driver that compresses
     * or drops a store moves fewer.  Counts for the whole run (a new device
     * does not set them back) */
    uint64_t passColorLoadBytes, passColorStoreBytes, passDepthLoadBytes, passDepthStoreBytes;
    uint64_t passClearBytes, passPixels, copyTextureBytes, passUntracked;
    /* Vulkan (port/rhi/vk/vk_drv_time.h; docs/port/RHI.md "The driver's
     * recording time"): the time the recording thread spent inside the
     * driver's vkCmd* calls (driverNs, CLOCK_MONOTONIC ns) and their number
     * (driverCalls), by RHI_DRV_* kind, in the timed frame slots alone: one
     * slot in VKR_DRV_EVERY, the first after each rhi_init among them
     * (driverFrames of driverFramesSeen, the rhi_wait_frame calls).  Each
     * timed slot also times driverTimerSpans empty spans (two clock reads
     * back to back, driverTimerNs in all): the timer's own cost a call,
     * which a reader takes off.  A list's end on the submit thread and every
     * call of another thread than the one that began the timed slot are
     * never timed.  Counting only: every call is made as when untimed.  0 on
     * the other backends */
    uint64_t driverNs[RHI_DRV_KINDS], driverCalls[RHI_DRV_KINDS];
    uint64_t driverFrames, driverFramesSeen, driverTimerNs, driverTimerSpans;
    /* the passes without a depth attachment that drew with a blend naming
     * the second source, counted once the second-source guard was ever
     * asked for on the device (rhi_guard_dual_no_depth: whatever its level
     * since, 0 too); 0 before, and on the other backends */
    uint64_t dualNoDepthPasses;
} RhiStats;

#define RHI_HOLD_KIND_VERTEX 0
#define RHI_HOLD_KIND_COPY 1

enum {
    RHI_HOLD_SITE_OPEN,
    RHI_HOLD_SITE_DEFERRED,
    RHI_HOLD_SITE_HAZARD,
    RHI_HOLD_SITE_COPY,
    RHI_HOLD_SITE_GLOBAL,
    RHI_HOLD_SITE_EXTERNAL,
    RHI_HOLD_SITES
};

void rhi_get_stats(RhiStats *out);

/* The call guard (the window's render thread, port/platform/render_thread.c):
 * a thread that submits and presents work recorded on another.  busy(user):
 * work was handed to that thread and has not finished, and the calling
 * thread is not it; wait(user) returns once it has finished.  Every rhi.h
 * entry point that changes the device's state (every one but the queries
 * below and the rhi_cmd_* recording calls, which only the thread that
 * began the list makes, before it hands the list over) first waits while
 * busy, so two threads never run inside the backend at once, but for the
 * slot calls the slot guard lets through with the frame slots apart
 * (rhi_set_slot_guard, RhiLimits.slotOverlap), which run beside the other
 * thread's end, submit and present of another slot.  The queries
 * that do not wait: rhi_limits, rhi_backend, the adapter calls,
 * rhi_device_lost, rhi_gpu_progress, rhi_frame_slot, rhi_swapchain_format,
 * rhi_swapchain_size, rhi_present_mailbox, rhi_present_mode_name,
 * rhi_present_shown, rhi_present_split, rhi_present_timing, rhi_present_last_id,
 * rhi_present_timing_next, rhi_present_statistics (the display line's
 * counts: a present's last, at worst one present old), rhi_present_fifo_fallback_on,
 * rhi_timestamps_supported, rhi_occlusion_supported,
 * rhi_pipeline_cache_loaded, rhi_pipeline_cache_size, rhi_injector_name,
 * rhi_overlay_name, rhi_submitted_finished (a counter read, from any
 * thread) and rhi_get_stats, which while busy gives the counters
 * as rhi_call_guard_snapshot took them (the hand-over's) instead of the
 * ones the other thread is writing.  NULL: no guard (the default; every
 * call runs at once).  Set and cleared on the thread that records, with
 * the other thread idle.  stale(user) (NULL: busy's answer) is what
 * rhi_get_stats asks instead of busy: another thread may be writing the
 * counters now; a thread whose busy is true only for work of its own still
 * to hand over (the render thread's list kept for the submit thread,
 * port/render/rd_submit_thread.h) reads them live. */
typedef struct RhiCallGuard {
    void *user;
    bool (*busy)(void *user);
    void (*wait)(void *user);
    bool (*stale)(void *user);
} RhiCallGuard;

void rhi_set_call_guard(const RhiCallGuard *guard);

/* The slot guard (port/render/rd_submit_thread.c; docs/port/RHI.md "Frame
 * slots and the submit thread"): with RhiLimits.slotOverlap, the call
 * guard's wait is skipped for a slot call when free(user, slot) says the
 * calling thread may make it beside the other thread's work: the thread
 * that records (the render thread), no list of its own kept for the other
 * thread, and none of the other thread's jobs of that frame slot queued or
 * running.  The slot calls and their slot: rhi_wait_frame (the slot it
 * recycles: (rhi_frame_slot() + 1) % RHI_FRAMES_IN_FLIGHT),
 * rhi_begin_commands, rhi_end_commands, rhi_create_bind_group, rhi_map_buffer,
 * rhi_unmap_buffer, rhi_read_timestamps, rhi_read_timestamps_busy,
 * rhi_read_occlusion and rhi_acquire_backbuffer (rhi_frame_slot()).  Each
 * touches the recording thread's slot and nothing the other thread's end,
 * submit and present of another slot write (the backend's partition,
 * port/rhi/vk/vk_cmd.c "Frame slots"); every other call that changes the
 * device's state waits as before, so the queue, the swapchain's making,
 * the object pools, the pipeline cache and the deferred destroys stay one
 * thread's at a time.  pending(user, slot): the other thread has work of
 * that slot (any thread may ask; the backend's acquire, which takes an
 * image a failed replay gave up only from a slot with none); worker(user):
 * the calling thread is that other thread (its present leaves a swapchain
 * rebuild to the next acquire).  Set and cleared with the other thread
 * idle; NULL: none (every slot call waits as the call guard says). */
typedef struct RhiSlotGuard {
    void *user;
    bool (*free)(void *user, uint32_t slot);
    bool (*pending)(void *user, uint32_t slot);
    bool (*worker)(void *user);
} RhiSlotGuard;

void rhi_set_slot_guard(const RhiSlotGuard *guard);
/* The slot guard's answers for a backend (false with none) */
bool rhi_slot_guard_pending(uint32_t slot);
bool rhi_slot_guard_worker(void);
/* The window's rule for a thread a backend makes (Vulkan's pipeline
 * workers and its present-wait thread, OpenGL's compile thread): fn runs
 * at the thread's entry, on it.  The Android window puts such a thread
 * back on the process's cores there (port/platform/cpu_place.h
 * cpu_place_thread_free): a new thread starts with its creator's cores,
 * and the game or render thread that makes it may be kept to the faster
 * ones.  NULL: nothing (the tests and tools).  rhi_thread_begin is the
 * backend's call. */
void rhi_set_thread_begin(void (*fn)(void));
void rhi_thread_begin(void);
/* The counters now, for rhi_get_stats while the guard is busy: called by
 * the recording thread right before it hands work over, the other thread
 * idle */
void rhi_call_guard_snapshot(void);
/* The guard's wait made now, as an entry point makes it: for a backend
 * that calls back into its caller in the middle of an entry point
 * (RhiPipelineBatch.wait), whose callback may have handed work to the
 * guard's other thread (a progress screen's picture), so the backend is
 * the calling thread's again (OpenGL: its context current here) before
 * the entry point goes on */
void rhi_call_guard_settle(void);

/* GPU timestamps.  Each frame slot (rhi_wait_frame) has RHI_MAX_TIMESTAMPS
 * of them; rhi_cmd_write_timestamp(cl, i) records slot i when the GPU has
 * finished everything submitted or recorded before it (inside or outside a
 * render pass).  rhi_read_timestamps hands back the slot rhi_wait_frame last
 * recycled, i.e. the frame RHI_FRAMES_IN_FLIGHT frames ago, which has
 * completed, so reading never waits: ns[i] in nanoseconds from an arbitrary
 * origin, 0 for an index that frame did not write; returns 1 + the highest
 * index written (0 = none, or timestamps unsupported).
 * Vulkan: query pools.  D3D12: a timestamp query heap and a readback
 * buffer per slot (rhi_timestamps_supported is false when the queue has no
 * tick frequency or the heap fails; the calls then do nothing and read 0).
 * 256 a slot: the renderer's list and effect stamps (the first 32) and one
 * per pass of the replays it times pass by pass (port/render/rd_perf.c,
 * RD_PERF_TS_PASS0); a pool or heap of 256 queries is 2 KB a slot, and a
 * slot's results are read only up to the highest index written.  The
 * indices written are kept as bit sets of RHI_TIMESTAMP_WORDS words
 * (rhi_ts_has, rhi_ts_add).
 *
 * RHI_TIMESTAMP_KEEP_BARRIERS or-ed into the index: the image barriers the
 * backend holds back to send with the next command (vk_cmd.c
 * vkr_image_barrier) stay held back, as a timestamp needs none of them; so
 * the barriers recorded are those of a list without the timestamp.  Without
 * it they go out before the timestamp. */
#define RHI_MAX_TIMESTAMPS 256
#define RHI_TIMESTAMP_WORDS (RHI_MAX_TIMESTAMPS / 32)
#define RHI_TIMESTAMP_KEEP_BARRIERS 0x80000000u
/* RHI_TIMESTAMP_ISSUE_TIME or-ed into the index: the backend also notes
 * when the stamp was handed over, for the busy clock below
 * (rhi_read_timestamps_busy); ignored by a backend without one.  Reading
 * that time may hold the CPU until the driver has taken the commands
 * before it (OpenGL glGetInteger64v(GL_TIMESTAMP)), so the renderer asks
 * for it only in the replays it times pass by pass and those of a trial
 * that weighs the render thread against the GPU (rd_perf.c). */
#define RHI_TIMESTAMP_ISSUE_TIME 0x40000000u
/* RHI_TIMESTAMP_COMPUTE_STAGE or-ed into the index (Vulkan alone): the stamp
 * is written once every command before it has finished its compute shader
 * stage, not every stage (VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT for
 * vkCmdWriteTimestamp), so it can land before earlier fragment work ends; a
 * driver may write it later, at the pipeline's end, which reads as no
 * overlap.  The renderer writes it on Vulkan under the narrow barrier
 * scopes alone (rd_perf.c, the VU pre-pass's end); the other backends write
 * no stamp for an index that carries it. */
#define RHI_TIMESTAMP_COMPUTE_STAGE 0x20000000u

/* index i in a bit set of timestamp indices (uint32_t[RHI_TIMESTAMP_WORDS]) */
static inline bool rhi_ts_has(const uint32_t *set, uint32_t i)
{
    return i < RHI_MAX_TIMESTAMPS && ((set[i >> 5] >> (i & 31u)) & 1u) != 0;
}

static inline void rhi_ts_add(uint32_t *set, uint32_t i)
{
    if (i < RHI_MAX_TIMESTAMPS) {
        set[i >> 5] |= 1u << (i & 31u);
    }
}

bool rhi_timestamps_supported(void);
void rhi_cmd_write_timestamp(RhiCommandList cl, uint32_t index);
uint32_t rhi_read_timestamps(uint64_t *ns, uint32_t max);

/* The same slot's busy clock: for each index written, a time in ns that
 * advances only while the GPU had the work handed to it, so the difference
 * of two indices is the GPU time of the work between them apart from the
 * time the GPU waited for the CPU to hand it over (the timestamps'
 * difference counts both).  For each stretch from one stamp to the next in
 * the order written, the clock advances by the stretch's span less the
 * part before the stretch's last command had been handed over:
 * max(0, ts[b] - max(ts[a], issued[b])), where issued[b] is the GPU's
 * clock when stamp b was recorded.  So it is a lower bound of the GPU's
 * own time: work the GPU ran while the CPU was still handing the stretch
 * over does not count.  0 for an index not written; returns as
 * rhi_read_timestamps, or 0 when the backend does not measure it, a
 * stamp of the slot was written without RHI_TIMESTAMP_ISSUE_TIME, or the
 * driver's current time is not of the stamps' clock (a virtual GPU's).
 * OpenGL only (gl_device.c: a command list executes while it is recorded,
 * so a slow walk starves the GPU inside the timestamps' span); Vulkan,
 * D3D12 and D3D11 return 0 (their lists are submitted whole). */
uint32_t rhi_read_timestamps_busy(uint64_t *ns, uint32_t max);

/* The same slot's clock and what its GPU work did while the CPU waited for
 * it (issue 123: presents that blocked about 340 ms on an Adreno while the
 * GPU finished nothing and its timestamp counter restarted).  CPU times are
 * the backend's monotonic clock in ns (Vulkan: CLOCK_MONOTONIC, the
 * performance counter on Windows; the clock of rhi_gpu_progress), 0 when
 * not known.
 *   calibrated    gpuNs (the timestamps' clock, as rhi_read_timestamps
 *                 gives it) and cpuNs were read together at the slot's
 *                 recycle, within deviationNs (Vulkan
 *                 VK_KHR/EXT_calibrated_timestamps): stamp t of the slot
 *                 was written at cpuNs - (gpuNs - t) on the CPU's clock,
 *                 unless the counter restarted between them;
 *   submits, firstSubmitNs, lastSubmitNs: the slot's submissions and when
 *                 the first and the last were made;
 *   waitBeginNs, waitEndNs: the recycle's wait for the slot's last
 *                 submission, when it blocked (0 and 0 when the work had
 *                 finished already);
 *   recorded, available: the indices the slot's lists recorded, and those
 *                 whose results came back available (a recorded index not
 *                 available after the wait: the GPU signalled the work
 *                 finished without writing it);
 *   trace, traceN: while the wait blocked past RHI_TS_TRACE_AFTER_MS, the
 *                 slot's stamps polled every RHI_TS_TRACE_STEP_MS, one point
 *                 at each change: when (us since waitBeginNs), how many of
 *                 the recorded indices were available and which, the value
 *                 of the lowest recorded index then (0 not available),
 *                 whether those results were still the slot's previous use
 *                 (stale: its reset had not run yet), and how far the
 *                 slot's submissions had finished (0 none, 1 some, 2 all);
 *                 traceMore counts the changes past RHI_TS_TRACE_MAX (the
 *                 last point is then the latest change);
 *   again         during the wait the available count fell after the
 *                 slot's own results had begun to come: its queries were
 *                 reset a second time, so the slot's first list ran again
 *                 (a driver's reset and replay of the work in flight);
 *   againAtUs, againFrom: when the first such fall was seen (us since
 *                 waitBeginNs) and the available count before it;
 *   stillUs, stillFromUs, stillAvail, stillStale: the longest stretch of the
 *                 wait in which the poll saw nothing change, from when, how
 *                 many stamps were available through it and whether they
 *                 were the previous use's (the GPU had not begun the slot);
 *   validBits     the queue's timestampValidBits.
 *   sub, subN     the slot's first RHI_TS_SUBMITS submissions one by one
 *                 (issue 123: which of a stalled replay's submissions held
 *                 the stamps the GPU never wrote): when each was made, its
 *                 command lists (0: an empty batch), whether it signalled
 *                 the present's semaphore (the present waits on it), and
 *                 the stamp indices its lists recorded.  The CPU's times
 *                 only, kept at each submit; no Vulkan call is made for
 *                 them, and no submission's own signal is read: the
 *                 slot's last one's is the recycle's wait (waitEndNs when
 *                 it blocked), the earlier ones' at or before it (the
 *                 port's counter is reached in submission order).
 * False (and *out zeroed) where the backend keeps none of it (OpenGL,
 * Direct3D 11 and 12) or timestamps are off. */
#define RHI_TS_SUBMITS 4

typedef struct RhiTsSubmit {
    uint64_t submitNs;
    uint8_t lists, present;
    uint32_t stamps[RHI_TIMESTAMP_WORDS];
} RhiTsSubmit;

#define RHI_TS_TRACE_MAX 24
#define RHI_TS_TRACE_AFTER_MS 50u
#define RHI_TS_TRACE_STEP_MS 4u

typedef struct RhiTsTracePoint {
    uint32_t atUs;
    uint16_t avail;
    uint8_t stale, finished;
    uint64_t firstNs;
    uint32_t bits[RHI_TIMESTAMP_WORDS];
} RhiTsTracePoint;

typedef struct RhiTimestampClock {
    bool calibrated, again;
    uint32_t validBits;
    uint64_t gpuNs, cpuNs, deviationNs;
    uint32_t submits;
    uint64_t firstSubmitNs, lastSubmitNs;
    uint64_t waitBeginNs, waitEndNs;
    uint32_t recorded[RHI_TIMESTAMP_WORDS], available[RHI_TIMESTAMP_WORDS];
    uint32_t againAtUs, againFrom;
    uint32_t stillUs, stillFromUs, stillAvail;
    bool stillStale;
    uint32_t traceN, traceMore;
    RhiTsTracePoint trace[RHI_TS_TRACE_MAX];
    /* the slot's command lists with stamps that were recorded and not
     * submitted (their stamps are not in recorded) */
    uint32_t listsUnsubmitted;
    uint32_t subN; /* sub[] kept: the slot's submissions up to RHI_TS_SUBMITS */
    RhiTsSubmit sub[RHI_TS_SUBMITS];
} RhiTimestampClock;

bool rhi_read_timestamp_clock(RhiTimestampClock *out);

/* Occlusion queries (the replay tool's hidden-draw measurement,
 * port/render/rd_occlusion.c).  Each frame slot has RHI_MAX_OCCLUSION of
 * them, apart from the timestamps; rhi_cmd_begin_occlusion(cl, i) and
 * rhi_cmd_end_occlusion(cl, i) around draws inside ONE render pass count the
 * samples that passed the depth and stencil tests between them (query i
 * once a slot; one query open at a time; a begin outside a pass, a second
 * begin of i or an index past the count is dropped, and its end with it).
 * rhi_read_occlusion hands back the slot rhi_wait_frame last recycled, as
 * rhi_read_timestamps does: samples[i] the count, RHI_OCCLUSION_NONE for an
 * index that frame did not write (or whose result was not available);
 * returns 1 + the highest index written (0 = none, or not supported).
 * Vulkan: a VK_QUERY_TYPE_OCCLUSION pool per slot, made at the first begin
 * (the game never asks for one), reset in the slot's first command list from
 * then on (the first slot by a one-time submit at that begin, after the
 * call guard's wait like any call that submits), precise where
 * the device offers occlusionQueryPrecise; without it a count is exact only
 * as zero or not zero.  Direct3D 12, Direct3D 11 and OpenGL: not supported
 * (false, the calls do nothing, reads 0); their forms would be an occlusion
 * query heap resolved like the timestamps, D3D11_QUERY_OCCLUSION and
 * GL_SAMPLES_PASSED. */
#define RHI_MAX_OCCLUSION 8192
#define RHI_OCCLUSION_WORDS (RHI_MAX_OCCLUSION / 32)
#define RHI_OCCLUSION_NONE UINT64_MAX

bool rhi_occlusion_supported(void);
/* The pools made now, outside any recording, for queries 0 .. count - 1
 * (Vulkan: the call guard's wait and the one-time reset submit and wait
 * that a first begin would make in the middle of a frame), and from then on
 * each slot's first list resets only that range (at least count; a later
 * call can widen it), so a user of a few queries (the skin check's box
 * check, port/render/rd_vu_skin_check.c) neither stalls a frame nor resets
 * and reads RHI_MAX_OCCLUSION of them a frame.  A begin of an index past
 * the slot's reset range is dropped and widens the range to the whole pool
 * from each slot's next use.  Without a call the first begin makes the
 * pools for the whole pool (the replay tool's measurement).  Returns
 * whether the queries are on.  Elsewhere false. */
bool rhi_occlusion_prepare(uint32_t count);
void rhi_cmd_begin_occlusion(RhiCommandList cl, uint32_t index);
void rhi_cmd_end_occlusion(RhiCommandList cl, uint32_t index);
uint32_t rhi_read_occlusion(uint64_t *samples, uint32_t max);

/* Swapchain present mode with vsync on: mailbox (the newest
 * finished image is shown at each refresh, older ones are dropped; a present
 * never waits for the display) instead of FIFO.  Applies from the next
 * swapchain (re)creation; rhi_present_mailbox says whether the current one
 * uses it (false when the surface does not offer it: FIFO is kept).  D3D12:
 * not offered (false).  OpenGL: nothing to prefer; true with vsync on under
 * Wayland, whatever was asked (the swaps at interval 0, whole pictures
 * shown), false elsewhere. */
void rhi_prefer_mailbox(bool on);
bool rhi_present_mailbox(void);
/* The FIFO fallback: every later swapchain (re)creation presents FIFO with
 * the surface's fewest images, whatever vsync and rhi_prefer_mailbox ask
 * for; set by the window when presents keep blocking in the driver under
 * mailbox (port/platform/present_fallback.c).  Kept across rhi_init like the
 * mailbox preference; rhi_present_fifo_fallback_on returns the flag.
 * Vulkan only: D3D12, D3D11 and OpenGL ignore it (false). */
void rhi_present_fifo_fallback(bool on);
bool rhi_present_fifo_fallback_on(void);
/* FIFO from the first swapchain on a driver the window names: with vsync
 * off, a swapchain (re)creation asks eligible(vendorId, driverText) with the
 * device's PCI vendor id and driver text (RhiLimits.vendorId, .driverText)
 * and, when it answers non-zero, presents FIFO with the surface's fewest images
 * as rhi_present_fifo_fallback does, so no mailbox to FIFO switch happens
 * mid-run.  NULL (the default) asks nothing.  Kept across rhi_init like the
 * mailbox preference.  Vsync on is unchanged.  Vulkan only: D3D12, D3D11 and
 * OpenGL ignore it. */
typedef int (*RhiFifoStartFn)(unsigned vendorId, const char *driverText);
void rhi_present_fifo_start(RhiFifoStartFn eligible);
/* Whether the driver may take exclusive fullscreen presentation of the
 * window (true, the default: the driver decides) or must keep it a
 * composed window that other programs can draw over or capture (false:
 * the Windowed and Borderless window modes).  A stored flag: the next
 * swapchain creation reads it.  Vulkan on Windows: the swapchain's
 * VkSurfaceFullScreenExclusiveInfoEXT (VK_EXT_full_screen_exclusive,
 * DEFAULT or DISALLOWED) where the driver offers the extension; elsewhere
 * nothing changes.  D3D12: ignored for now (a flip-model swapchain in a
 * window; the window's own fullscreen is DXGI's to decide). */
void rhi_set_exclusive_fullscreen(bool allowed);
/* The current swapchain's present mode, for the logs: "fifo",
 * "mailbox", "immediate", "fifo_relaxed", or "none" without a swapchain.
 * Vulkan: the mode it was created with (vsync off prefers immediate, then
 * mailbox).  D3D12: "fifo" with vsync; without, "immediate" when DXGI
 * allows tearing, else "mailbox" (a flip-model present at sync interval 0
 * replaces the queued frame). */
const char *rhi_present_mode_name(void);
/* The display's timing of presents (VK_KHR_present_id and
 * VK_KHR_present_wait): a thread of the backend's waits on each present and
 * notes when the display showed it, on SDL_GetTicksNS's clock (the window's
 * vsync lock keeps its grid on it, port/platform/pace_policy.h).  Off
 * unless asked for with ICO_VK_PRESENT_WAIT=1 (an RTX 3090 on Windows gave
 * nothing usable with presents in mailbox mode).  rhi_present_timing: available (asked for, both
 * extensions on a window, SDL, no wait failed).  rhi_present_timing_use:
 * presents carry ids only while on (the window: under its vsync lock), so
 * every other present is made as without the timing.
 * rhi_present_last_id: the id of the last present that queued an image (0:
 * none, or not in use).  rhi_present_timing_next: the next present the
 * display showed, oldest first: its id and when (*ns 0: on the screen
 * before its wait began, at a time not known; a present passed over in
 * mailbox mode is noted when the one after it was shown); 1 one taken, 0
 * none yet, -1 the timing stopped (a wait failed or did not end).  The
 * thread never holds up a present or the swapchain: its waits are a few ms
 * long, and a swapchain change or rhi_shutdown waits 100 ms for it at most.
 * D3D12, no window: false, nothing, 0, -1. */
bool rhi_present_timing(void);
void rhi_present_timing_use(bool on);
uint64_t rhi_present_last_id(void);
int rhi_present_timing_next(uint64_t *id, uint64_t *ns);

/* The display's own times of past presents, read back (read only).  Vulkan
 * with VK_GOOGLE_display_timing on a window (vk_glass.c): every present
 * chains an id and a desired time of 0 ("any time": nothing is asked of the
 * display, so which pictures are shown and when is as without it); after
 * each present, on the presenting thread under the swapchain's lock and
 * with no wait, the times the driver has of past presents are read into a
 * ring.  rhi_present_glass: *lastId the id the calling thread's last
 * present carried (0: none, or not in use), *refreshNs the display's
 * refresh as the driver gives it (0 not known), and up to max past times
 * taken, oldest first, into out (the count; one reader: the times are
 * taken by one thread alone, and a call with max 0 or out NULL, which any
 * thread may make for its last id, takes none and leaves the ring as it
 * was).  A present the
 * display never showed (replaced in mailbox mode) has no time.  Elsewhere
 * (no extension, OpenGL, Direct3D): 0, 0 and 0. */
typedef struct RhiGlassTime {
    uint32_t id;
    uint64_t actualNs;   /* when the display showed it (the driver's clock) */
    uint64_t earliestNs; /* the earliest it could have been shown */
    uint64_t marginNs;   /* how early its work was done for that */
    uint64_t desiredNs;  /* as asked: 0 */
} RhiGlassTime;

uint32_t rhi_present_glass(uint64_t *lastId, uint64_t *refreshNs, RhiGlassTime *out, uint32_t max);
/* The desired present time of the calling thread's next present
 * (VK_GOOGLE_display_timing's desiredPresentTime, on the clock of
 * RhiGlassTime.actualNs: the display's; 0 "any time"), taken by that
 * present and then 0 again.  The even cadence's (port/render/rd_pace_even.h):
 * the compositor does not show the picture before that time.  Elsewhere,
 * and on Vulkan without the extension: nothing. */
void rhi_present_desire(uint64_t desiredNs);
/* The display's times in use (the renderer's rd_present_as_made: pictures
 * presented as made, vsync off with Uncapped and the render thread on, the
 * one mode the screen's rule and the on-glass line serve): while off,
 * Vulkan chains nothing into the presents and reads no past times (every
 * capped or vsync mode presents as v0.11.5 did); the extension itself is
 * enabled on Android alone.  Any thread (one atomic flag; each present
 * reads it once, its id says which way it went).  Elsewhere: nothing. */
void rhi_present_glass_use(bool on);
/* The swapchain's own count of the pictures it showed, read after each
 * present (D3D12: IDXGISwapChain::GetFrameStatistics; diagnostics for the
 * window's log): *presentCount the present count of the last picture
 * shown, *presentRefresh the refresh count it was shown at, *syncRefresh
 * and *syncNs the last vblank the statistics saw (*syncNs on
 * SDL_GetTicksNS's clock, 0 when not known).  false: none (Vulkan; D3D12
 * before the first picture is shown, without a window, or while DXGI says
 * the counts are disjoint: a mode change, the window off the screen). */
bool rhi_present_statistics(uint64_t *presentCount, uint64_t *presentRefresh, uint64_t *syncRefresh,
                            uint64_t *syncNs);

/* A pipeline cache kept across runs: Vulkan loads a VkPipelineCache
 * blob from path at rhi_init when its header names this device (header
 * version one, vendor and device ids, pipelineCacheUUID; anything else
 * starts empty), creates every pipeline through it, and writes it back at
 * rhi_shutdown (path.tmp, then renamed over path), so a later start compiles
 * nothing a driver without its own disk cache already compiled.  NULL or ""
 * (the default; the tests): no file.  Call before rhi_init; the path is
 * copied.  OpenGL and OpenGL ES: the program cache beside it,
 * programs.glcache or programs.glescache (the linked programs' binaries,
 * each found by its own inputs whatever the build,
 * port/rhi/gl/gl_bincache.h).  D3D12: ignored (its drivers keep their own
 * shader cache). */
void rhi_set_pipeline_cache_path(const char *path);
/* true when the last rhi_init created its pipeline cache from that file's
 * blob (Vulkan) or loaded program binaries from it (OpenGL); false when it
 * started empty, and always on D3D12 */
bool rhi_pipeline_cache_loaded(void);
/* Writes the pipeline cache to the file now, as rhi_shutdown does (path.tmp,
 * then renamed over path), keeping the cache; logs its size and the time
 * taken; data of the size the file already holds (as this run read or
 * wrote it) is not written again.  The window calls it after the start-up
 * set, so the file holds the set even when the run never reaches
 * rhi_shutdown (a phone's system ends it, or the device is lost).  Returns
 * whether the file holds the cache now (false with no path, after a device
 * loss, and always on D3D12).  OpenGL: the program cache written when an
 * entry was made, dropped or evicted since the last write. */
bool rhi_pipeline_cache_save(void);
/* The pipeline cache's data size in bytes now (Vulkan
 * vkGetPipelineCacheData's size: what a save would write), for the start-up
 * set's and the lazy batches' lines (issues 93 and 107: whether the driver's
 * memory grows with it); OpenGL: the program cache's binaries; 0 with no
 * cache, after a device loss, and always on D3D12. */
uint64_t rhi_pipeline_cache_size(void);

/* The Vulkan loader rhi_init uses, as its
 * vkGetInstanceProcAddr: a graphics driver the Android build loaded itself
 * (port/platform/android/gpu_driver_android.c, through libadrenotools).
 * NULL (the default) uses SDL's, the system's loader.  Call before rhi_init;
 * kept across rhi_shutdown.  On Android the window's surface is then made
 * through the same function (vk_surface_android.c). MoltenVK builds use the
 * linked driver; rhi_init rejects a different loader. D3D12: ignored. */
void rhi_set_vulkan_loader(void *getInstanceProcAddr);

/* Programs that hook the graphics API from outside,
 * for the logs and the pacing; valid after rhi_init, NULL when none (and
 * before rhi_init).
 * rhi_injector_name: an effects program, "ReShade" or "vkBasalt".  Vulkan:
 * an instance layer of the loader (rhi_injector_from_layer_name) switched on
 * (rhi_layer_switched_on); ReShade's layer is implicit, loaded whenever it is
 * installed, and ReShade itself decides whether it draws in this program.
 * D3D12: a dxgi.dll or d3d12.dll loaded from outside the system directory
 * (ReShade's dxgi.dll beside the program), "ReShade".
 * rhi_overlay_name: an overlay layer, "Steam overlay" or "Mesa overlay"
 * (Vulkan only; D3D12: NULL). */
const char *rhi_injector_name(void);
const char *rhi_overlay_name(void);
/* The classifiers behind them (pure, any backend, tests): an instance layer
 * name to the injector or overlay it belongs to, NULL for any other layer:
 * VK_LAYER_reshade (ReShade), VK_LAYER_VKBASALT_post_processing (vkBasalt);
 * VK_LAYER_VALVE_steam_overlay_* (Steam overlay), VK_LAYER_MESA_overlay
 * (Mesa overlay). */
const char *rhi_injector_from_layer_name(const char *layer);
const char *rhi_overlay_from_layer_name(const char *layer);
/* The loader lists every installed layer (implicit or explicit, switched on
 * or not), so a listed layer is in this program only when the environment
 * leaves it on: vkBasalt (implicit) needs ENABLE_VKBASALT=1, its manifest's
 * enable_environment; the Mesa overlay (explicit) needs VK_INSTANCE_LAYERS
 * or VK_LOADER_LAYERS_ENABLE to name it; VK_LOADER_LAYERS_DISABLE naming a
 * layer switches it off, as does the layer's own disable variable set to
 * anything (its manifest's disable_environment: DISABLE_VK_LAYER_reshade_1,
 * DISABLE_VKBASALT, DISABLE_VK_LAYER_VALVE_steam_overlay_1).  The other layers above are implicit without an
 * enable variable: on.  env reads a variable (getenv; a table in tests). */
bool rhi_layer_switched_on(const char *layer, const char *(*env)(const char *name));

/* --------------------------------------------------- backend selection
 * rhi_create_backend selects the backend every call
 * above goes to: "vulkan" ("vk"), "d3d12", "opengl" ("gl"), "d3d11" or
 * "opengles" ("gles") (case-insensitive), NULL or "" for the default.  The
 * default is the ICO_RHI_BACKEND environment variable when it names a
 * linked backend, else the first linked one that is not OpenGL ES (Vulkan
 * when it is linked; OpenGL ES is never a default).  Call it before rhi_init; without a call the default is used.
 * Returns false, selection unchanged, for a name that is not linked into
 * this build or while a device is up (between rhi_init and rhi_shutdown).
 * rhi_backend_name lists the linked backends: index 0, 1, ... until NULL. */
bool rhi_create_backend(const char *name);
const char *rhi_backend_name(uint32_t index);

#ifdef __cplusplus
}

#endif
#endif /* PORT_RHI_RHI_H */
