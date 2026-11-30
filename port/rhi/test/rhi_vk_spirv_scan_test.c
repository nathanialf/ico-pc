/* rhi_vk_spirv_scan_test.c: vk_spirv_scan.h over real and hand-built
 * modules (pure: no device).
 *
 *   - the RHI tests' own modules (rhi_test_spv.h): every fragment shader
 *     is a fragment module that declares no storage buffer (ps_rov's
 *     storage image is not one); vs_store and cs_store declare one; vs_main
 *     neither;
 *   - a fragment shader that reads a StructuredBuffer (rhi_vk_ps_storage.h,
 *     DXC's SPIR-V 1.0 form: a block decorated BufferBlock) is found; its
 *     vertex shader (vs_tri) declares none;
 *   - hand-built modules: the StorageBuffer storage class on a pointer and
 *     on a variable, the PhysicalStorageBuffer class, the
 *     PhysicalStorageBufferAddresses capability, BufferBlock on a member
 *     decoration; the Fragment model among several entry points;
 *   - modules that cannot be read whole (no magic, a header only short of
 *     its five words, an instruction of length 0, one running past the
 *     end, NULL) return false with nothing found, which the backend counts
 *     as a module that may read storage buffers (vk_resource.c);
 *   - vkr_spirv_opaque (the stores of an image or sampler): the RHI tests'
 *     modules store none, and ps_tex declares its texture's types; the
 *     hand-built mutations a store through a Function variable of an image
 *     (glslang's form of a texture handed to a helper) and one through an
 *     access chain into a Private array of samplers are each found, with
 *     their variable; a store to a float variable beside an image only
 *     read is not; an id past the header's bound and a truncated module
 *     are refused.
 * Exit 0 on success, 1 on any mismatch. */
#include "rhi_test_spv.h"
#include "rhi_vk_ps_storage.h"
#include "vk/vk_spirv_scan.h"
#include <stdio.h>
#include <string.h>

static int s_failures;

static void expect(const char *what, const uint32_t *w, size_t n, bool ok, bool fragment,
                   bool storage)
{
    VkrSpirvUse u = {true, true}; /* the scan must clear what it does not find */
    const bool got = vkr_spirv_scan(w, n, &u);
    if (got != ok || u.fragment != fragment || u.storageBuffers != storage) {
        printf("FAIL %s: read %d fragment %d storage buffers %d, want %d %d %d\n", what, (int)got,
               (int)u.fragment, (int)u.storageBuffers, (int)ok, (int)fragment, (int)storage);
        s_failures++;
    }
}

#define REAL(a, frag, storage) expect(#a, a, sizeof(a) / sizeof(a[0]), true, frag, storage)

/* vkr_spirv_opaque: types < 0 asks for at least one opaque type declared */
static void expectOpaque(const char *what, const uint32_t *w, size_t n, bool ok, int types,
                         uint32_t stores, uint32_t vars)
{
    VkrSpirvOpaque o = {7u, 7u, 7u}; /* the scan must clear what it does not find */
    const bool got = vkr_spirv_opaque(w, n, &o);
    const bool typesOk = types < 0 ? o.types >= 1u : o.types == (uint32_t)types;
    if (got != ok || !typesOk || o.stores != stores || o.vars != vars) {
        printf("FAIL %s (opaque): read %d types %u stores %u variables %u, want %d %d %u %u\n",
               what, (int)got, (unsigned)o.types, (unsigned)o.stores, (unsigned)o.vars, (int)ok,
               types, (unsigned)stores, (unsigned)vars);
        s_failures++;
    }
}

#define REAL_OPAQUE(a, types) expectOpaque(#a, a, sizeof(a) / sizeof(a[0]), true, types, 0u, 0u)

/* an instruction's first word */
#define OP(words, op) (((uint32_t)(words) << 16) | (uint32_t)(op))

int main(void)
{
    REAL(spv_vs_main, false, false);
    REAL(spv_ps_dual, true, false);
    REAL(spv_ps_color, true, false);
    REAL(spv_ps_tex, true, false);
    REAL(spv_ps_uint, true, false);
    REAL(spv_ps_depth_resolve, true, false);
    REAL(spv_ps_rov, true, false);
    REAL(spv_ps_subpass, true, false);
    REAL(spv_vs_store, false, true);
    REAL(spv_cs_store, false, true);
    REAL(spv_ps_storage, true, true);
    REAL(spv_vs_tri, false, false);

    /* header: magic, version 1.0, generator, bound, schema */
    enum { H0 = 0x07230203u, H1 = 0x00010000u, H2 = 0u, H3 = 16u, H4 = 0u };

    /* OpCapability Shader; OpEntryPoint Vertex %1 "v"; OpEntryPoint Fragment
       %2 "f" (the name a word each: "v\0\0\0", "f\0\0\0") */
    const uint32_t frag[] = {H0, H1, H2,    H3,        H4, OP(2, 17), 1u,   OP(4, 15),
                             0u, 1u, 0x76u, OP(4, 15), 4u, 2u,        0x66u};
    expect("two entry points, one Fragment", frag, sizeof(frag) / 4, true, true, false);
    /* OpTypePointer %3 StorageBuffer %4 */
    const uint32_t ptr[] = {H0, H1, H2, H3, H4, OP(4, 32), 3u, 12u, 4u};
    expect("a StorageBuffer pointer", ptr, sizeof(ptr) / 4, true, false, true);
    /* OpVariable %3 %5 StorageBuffer */
    const uint32_t var[] = {H0, H1, H2, H3, H4, OP(4, 59), 3u, 5u, 12u};
    expect("a StorageBuffer variable", var, sizeof(var) / 4, true, false, true);
    /* OpTypePointer %3 PhysicalStorageBuffer %4 */
    const uint32_t psb[] = {H0, H1, H2, H3, H4, OP(4, 32), 3u, 5349u, 4u};
    expect("a PhysicalStorageBuffer pointer", psb, sizeof(psb) / 4, true, false, true);
    /* OpCapability PhysicalStorageBufferAddresses */
    const uint32_t cap[] = {H0, H1, H2, H3, H4, OP(2, 17), 5347u};
    expect("the buffer device address capability", cap, sizeof(cap) / 4, true, false, true);
    /* OpMemberDecorate %6 0 BufferBlock (not a valid placement, counted
       all the same) */
    const uint32_t mem[] = {H0, H1, H2, H3, H4, OP(4, 72), 6u, 0u, 3u};
    expect("BufferBlock as a member decoration", mem, sizeof(mem) / 4, true, false, true);
    /* OpDecorate %6 Block (a uniform block: not a storage buffer);
       OpTypePointer %7 Uniform %6 */
    const uint32_t ubo[] = {H0, H1, H2, H3, H4, OP(3, 71), 6u, 2u, OP(4, 32), 7u, 2u, 6u};
    expect("a uniform block", ubo, sizeof(ubo) / 4, true, false, false);

    const uint32_t notSpirv[] = {0x12345678u, H1, H2, H3, H4};
    expect("no magic", notSpirv, 5, false, false, false);
    expect("a short header", frag, 4, false, false, false);
    const uint32_t zero[] = {H0, H1, H2, H3, H4, OP(0, 17)};
    expect("an instruction of length 0", zero, sizeof(zero) / 4, false, false, false);
    expect("an instruction past the end", ptr, sizeof(ptr) / 4 - 1, false, false, false);
    expect("NULL", NULL, 0, false, false, false);
    if (vkr_spirv_scan(frag, sizeof(frag) / 4, NULL)) {
        printf("FAIL no output: read\n");
        s_failures++;
    }

    /* the stores of an image or sampler (vkr_spirv_opaque) */
    REAL_OPAQUE(spv_vs_main, 0);
    REAL_OPAQUE(spv_ps_color, 0);
    REAL_OPAQUE(spv_ps_tex, 3);
    REAL_OPAQUE(spv_ps_storage, 0);
    REAL_OPAQUE(spv_ps_rov, 1);
    REAL_OPAQUE(spv_cs_store, 0);
    /* OpTypeFloat %2 32; OpTypeImage %3 %2 2D 0 0 0 1 Unknown; OpTypePointer
       %4 UniformConstant %3; OpTypePointer %5 Function %3; OpVariable %4 %6
       UniformConstant; OpVariable %5 %7 Function; OpLoad %3 %8 %6; OpStore
       %7 %8 (glslang's copy of a texture parameter) */
    const uint32_t imgStore[] = {H0,        H1,        H2, H3, H4, OP(3, 22), 2u, 32u,
                                 OP(9, 25), 3u,        2u, 1u, 0u, 0u,        0u, 1u,
                                 0u,        OP(4, 32), 4u, 0u, 3u, OP(4, 32), 5u, 7u,
                                 3u,        OP(4, 59), 4u, 6u, 0u, OP(4, 59), 5u, 7u,
                                 7u,        OP(4, 61), 3u, 8u, 6u, OP(3, 62), 7u, 8u};
    expectOpaque("an image stored through a Function variable", imgStore, sizeof(imgStore) / 4,
                 true, 1, 1u, 1u);
    /* OpTypeSampler %3; OpTypeInt %9 32 0; OpConstant %9 %10 4; OpTypeArray
       %11 %3 %10; OpTypePointer %12 Private %11; OpTypePointer %13 Private
       %3; OpVariable %12 %14 Private; OpAccessChain %13 %15 %14 %10;
       OpStore %15 %1 */
    const uint32_t smpStore[] = {H0,  H1,  H2,  H3,        H4,        OP(2, 26), 3u,  OP(4, 21),
                                 9u,  32u, 0u,  OP(4, 43), 9u,        10u,       4u,  OP(4, 28),
                                 11u, 3u,  10u, OP(4, 32), 12u,       6u,        11u, OP(4, 32),
                                 13u, 6u,  3u,  OP(4, 59), 12u,       14u,       6u,  OP(5, 65),
                                 13u, 15u, 14u, 10u,       OP(3, 62), 15u,       1u};
    expectOpaque("a sampler stored through a chain into a Private array", smpStore,
                 sizeof(smpStore) / 4, true, 1, 1u, 1u);
    /* the image of imgStore only declared and read; OpTypePointer %5
       Function %2 (a float); OpVariable %5 %7 Function; OpStore %7 %1 */
    const uint32_t fltStore[] = {
        H0, H1,        H2, H3, H4, OP(3, 22), 2u, 32u, OP(9, 25), 3u,        2u, 1u,
        0u, 0u,        0u, 1u, 0u, OP(4, 32), 4u, 0u,  3u,        OP(4, 32), 5u, 7u,
        2u, OP(4, 59), 4u, 6u, 0u, OP(4, 59), 5u, 7u,  7u,        OP(3, 62), 7u, 1u};
    expectOpaque("a float stored beside an image read", fltStore, sizeof(fltStore) / 4, true, 1, 0u,
                 0u);
    /* OpTypeSampler %20 with the header's bound 16 */
    const uint32_t pastBound[] = {H0, H1, H2, H3, H4, OP(2, 26), 20u};
    expectOpaque("an id past the bound", pastBound, sizeof(pastBound) / 4, false, 0, 0u, 0u);
    expectOpaque("a truncated module", imgStore, sizeof(imgStore) / 4 - 1, false, 0, 0u, 0u);
    expectOpaque("NULL", NULL, 0, false, 0, 0u, 0u);

    if (s_failures) {
        printf("rhi_vk_spirv_scan: %d failure(s)\n", s_failures);
        return 1;
    }
    printf("rhi_vk_spirv_scan: ok (the RHI tests' 10 modules, the storage fragment shader and "
           "its vertex shader as expected; 7 hand-built modules; 6 unreadable ones refused; "
           "opaque stores: 6 real modules with none, 2 hand-built stores found, 1 float store "
           "left, 3 modules refused)\n");
    return 0;
}
