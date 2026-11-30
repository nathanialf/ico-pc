/* vk_spirv_scan.h: what a SPIR-V module may touch, read from its words
 * (pure: no Vulkan, no device).
 *
 * The Vulkan backend's buffer barriers wait for the earlier reads of a
 * buffer at the stages that may read it (vk_cmd.c vkr_buf_earlier_stages).
 * A fragment shader can read a storage buffer only through a resource it
 * declares: a variable or pointer in the StorageBuffer (or
 * PhysicalStorageBuffer) storage class, a block decorated BufferBlock (the
 * SPIR-V 1.0 form DXC emits for a StructuredBuffer under vulkan1.0), or a
 * buffer device address (the PhysicalStorageBufferAddresses capability).
 * vkr_spirv_scan reports whether the module has a fragment entry point and
 * whether it declares any of those; rhi_create_shader (vk_resource.c) notes
 * the first fragment module that does, and from then on the barriers wait
 * for fragment work too.  Before it no fragment shader of the run can read a
 * storage buffer, so no barrier has to wait for one.
 *
 * Every word is checked against the module's length: a truncated or
 * malformed module (or one that is not SPIR-V) returns false, and the caller
 * then counts it as one that may read storage buffers. */
#ifndef PORT_RHI_VK_VK_SPIRV_SCAN_H
#define PORT_RHI_VK_VK_SPIRV_SCAN_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct VkrSpirvUse {
    bool fragment;       /* an OpEntryPoint with the Fragment execution model */
    bool storageBuffers; /* a storage buffer declared (above) */
} VkrSpirvUse;

/* words: the module (words[0] the magic 0x07230203), count: its length in
 * words.  False (and *out all false) when the module cannot be read whole. */
bool vkr_spirv_scan(const uint32_t *words, size_t count, VkrSpirvUse *out);

/* What a module does with opaque objects (an image, a sampler or a sampled
 * image, or an array of them): a store of one is a store through a pointer
 * to such a type (OpStore or OpCopyMemory whose target's type is one), and
 * a variable of one in the Function or Private storage class is where a
 * compiler puts a texture or sampler handed to a helper by value (glslang
 * without its optimiser does; the Vulkan rule that no opaque object is ever
 * stored, VUID-StandaloneSpirv-OpTypeImage-06924, forbids it, and one
 * reference port (Conflict: Global Terror's Android backend,
 * vk_shader.cpp) saw a Mali sample garbage through such a copy where
 * Adreno drew right).  Not called by the backend: the shaders_opaque_store
 * test holds every embedded module to none (DXC legalises the HLSL's
 * texture and sampler parameters away).  types counts the opaque type
 * declarations, so a test can show the scan met them. */
typedef struct VkrSpirvOpaque {
    uint32_t types;  /* OpTypeImage, OpTypeSampler and OpTypeSampledImage declared */
    uint32_t stores; /* stores through a pointer to an opaque type */
    uint32_t vars;   /* Function or Private variables of an opaque type */
} VkrSpirvOpaque;

/* words, count: as vkr_spirv_scan.  False (and *out all 0) when the module
 * cannot be read whole, an id is past the header's bound, or the id table
 * (one byte an id) cannot be allocated. */
bool vkr_spirv_opaque(const uint32_t *words, size_t count, VkrSpirvOpaque *out);

#endif
