/* shaders_opaque_store_test.c: no embedded SPIR-V module stores an image, a
 * sampler or a sampled image (port/rhi/vk/vk_spirv_scan.h vkr_spirv_opaque).
 *
 * Vulkan forbids storing an opaque object (VUID-StandaloneSpirv-OpTypeImage-06924);
 * a compiler that hands a texture or sampler to a helper through a Function
 * variable writes one.  One reference port (Conflict: Global Terror's Android
 * backend) saw a Mali GPU sample garbage through such a copy where Adreno
 * drew right.  DXC legalises the HLSL's texture and sampler parameters away;
 * this holds every module of the table to that: no store through a pointer
 * to an opaque type, no Function or Private variable of one.  The run counts
 * the opaque types the scan met, so a scan that saw no image at all (a table
 * without textured shaders, or a scan that reads nothing) fails as well: the
 * path ran.  Exit 0 on success, 1 on any module that stores one, is not
 * readable, or a table with no opaque type. */
#include "shaders_gen.h"
#include "vk/vk_spirv_scan.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(void)
{
    int failures = 0;
    unsigned modules = 0, withTypes = 0;
    unsigned long types = 0;

    for (unsigned i = 0; i < g_icoShaderCount; i++) {
        const IcoShaderBlob *b = &g_icoShaders[i];
        if (b->spirv == NULL || b->spirv_len < 20u || b->spirv_len % 4u != 0u) {
            printf("FAIL %s: no SPIR-V of whole words (%zu bytes)\n", b->name, b->spirv_len);
            failures++;
            continue;
        }
        /* the blob's bytes as words (little-endian, as DXC writes them and
           the backend hands them to the driver) */
        const size_t n = b->spirv_len / 4u;
        uint32_t *w = malloc(b->spirv_len);
        if (w == NULL) {
            printf("FAIL %s: out of memory\n", b->name);
            return 1;
        }
        for (size_t k = 0; k < n; k++) {
            const uint8_t *p = b->spirv + k * 4u;
            w[k] =
                (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
        }
        VkrSpirvOpaque o;
        const bool ok = vkr_spirv_opaque(w, n, &o);
        free(w);
        modules++;
        if (!ok) {
            printf("FAIL %s: the module could not be read whole\n", b->name);
            failures++;
            continue;
        }
        if (o.stores != 0u || o.vars != 0u) {
            printf("FAIL %s (%s, %s): %u stores through a pointer to an image or sampler, %u "
                   "Function or Private variables of one\n",
                   b->name, b->hlslFile ? b->hlslFile : "?", b->entry ? b->entry : "?",
                   (unsigned)o.stores, (unsigned)o.vars);
            failures++;
        }
        types += o.types;
        withTypes += o.types != 0u ? 1u : 0u;
    }
    if (modules == 0u || types == 0u) {
        printf("FAIL the scan met %u modules and %lu image or sampler types: nothing was read\n",
               modules, types);
        failures++;
    }
    if (failures) {
        printf("shaders_opaque_store: %d failure(s) over %u modules\n", failures, modules);
        return 1;
    }
    printf("shaders_opaque_store: ok (%u modules, %u of them with %lu image or sampler types; no "
           "store of one, no Function or Private variable of one)\n",
           modules, withTypes, types);
    return 0;
}
