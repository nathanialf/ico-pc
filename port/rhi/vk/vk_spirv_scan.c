/* vk_spirv_scan.c: vk_spirv_scan.h.  The module is walked instruction by
 * instruction (each word's high half its word count, the low half its
 * opcode; SPIR-V 1.6 section 2.3); the header is five words. */
#include "vk_spirv_scan.h"

#include <stdlib.h>
#include <string.h>

enum {
    SPV_MAGIC = 0x07230203u,
    SPV_OP_CAPABILITY = 17,
    SPV_OP_ENTRY_POINT = 15,
    SPV_OP_TYPE_POINTER = 32,
    SPV_OP_VARIABLE = 59,
    SPV_OP_UNDEF = 1,
    SPV_OP_TYPE_IMAGE = 25,
    SPV_OP_TYPE_SAMPLER = 26,
    SPV_OP_TYPE_SAMPLED_IMAGE = 27,
    SPV_OP_TYPE_ARRAY = 28,
    SPV_OP_TYPE_RUNTIME_ARRAY = 29,
    SPV_OP_FUNCTION_PARAMETER = 55,
    SPV_OP_FUNCTION_CALL = 57,
    SPV_OP_LOAD = 61,
    SPV_OP_STORE = 62,
    SPV_OP_COPY_MEMORY = 63,
    SPV_OP_ACCESS_CHAIN = 65,
    SPV_OP_IN_BOUNDS_ACCESS_CHAIN = 66,
    SPV_OP_PTR_ACCESS_CHAIN = 67,
    SPV_OP_IN_BOUNDS_PTR_ACCESS_CHAIN = 70,
    SPV_OP_COPY_OBJECT = 83,
    SPV_OP_SELECT = 169,
    SPV_OP_PHI = 245,
    SPV_CLASS_PRIVATE = 6,
    SPV_CLASS_FUNCTION = 7,
    SPV_OP_DECORATE = 71,
    SPV_OP_MEMBER_DECORATE = 72,
    SPV_MODEL_FRAGMENT = 4,
    SPV_CLASS_STORAGE_BUFFER = 12,
    SPV_CLASS_PHYSICAL_STORAGE_BUFFER = 5349,
    SPV_DECORATION_BUFFER_BLOCK = 3,
    SPV_CAP_PHYSICAL_STORAGE_BUFFER_ADDRESSES = 5347
};

static bool storageClass(uint32_t c)
{
    return c == SPV_CLASS_STORAGE_BUFFER || c == SPV_CLASS_PHYSICAL_STORAGE_BUFFER;
}

bool vkr_spirv_scan(const uint32_t *words, size_t count, VkrSpirvUse *out)
{
    VkrSpirvUse use;
    memset(&use, 0, sizeof(use));
    if (out) {
        *out = use;
    }
    if (!words || !out || count < 5 || words[0] != SPV_MAGIC) {
        return false;
    }
    size_t i = 5;
    while (i < count) {
        const uint32_t n = words[i] >> 16;
        const uint32_t op = words[i] & 0xFFFFu;
        if (n == 0 || n > count - i) {
            return false; /* a zero length or past the module's end */
        }
        switch (op) {
        case SPV_OP_CAPABILITY:
            if (n >= 2 && words[i + 1] == SPV_CAP_PHYSICAL_STORAGE_BUFFER_ADDRESSES) {
                use.storageBuffers = true;
            }
            break;
        case SPV_OP_ENTRY_POINT:
            if (n >= 2 && words[i + 1] == SPV_MODEL_FRAGMENT) {
                use.fragment = true;
            }
            break;
        case SPV_OP_TYPE_POINTER: /* result, storage class, type */
            if (n >= 3 && storageClass(words[i + 2])) {
                use.storageBuffers = true;
            }
            break;
        case SPV_OP_VARIABLE: /* result type, result, storage class */
            if (n >= 4 && storageClass(words[i + 3])) {
                use.storageBuffers = true;
            }
            break;
        case SPV_OP_DECORATE: /* target, decoration */
            if (n >= 3 && words[i + 2] == SPV_DECORATION_BUFFER_BLOCK) {
                use.storageBuffers = true;
            }
            break;
        case SPV_OP_MEMBER_DECORATE: /* structure, member, decoration */
            if (n >= 4 && words[i + 3] == SPV_DECORATION_BUFFER_BLOCK) {
                use.storageBuffers = true;
            }
            break;
        default:
            break;
        }
        i += n;
    }
    *out = use;
    return true;
}

/* vkr_spirv_opaque's id table: what each id is, as far as the walk needs */
enum {
    OPQ_TYPE = 1u,    /* an image, sampler or sampled image type, or an array of one */
    OPQ_POINTER = 2u, /* a pointer type to such a type */
    OPQ_POINTED = 4u  /* a value whose type is such a pointer (a variable, a chain, ...) */
};

/* the instructions that give a result id a type: result type, result
 * (SPIR-V 1.6 section 3.49), those that can yield a pointer */
static bool typedResult(uint32_t op)
{
    switch (op) {
    case SPV_OP_UNDEF:
    case SPV_OP_FUNCTION_PARAMETER:
    case SPV_OP_FUNCTION_CALL:
    case SPV_OP_VARIABLE:
    case SPV_OP_LOAD:
    case SPV_OP_ACCESS_CHAIN:
    case SPV_OP_IN_BOUNDS_ACCESS_CHAIN:
    case SPV_OP_PTR_ACCESS_CHAIN:
    case SPV_OP_IN_BOUNDS_PTR_ACCESS_CHAIN:
    case SPV_OP_COPY_OBJECT:
    case SPV_OP_SELECT:
    case SPV_OP_PHI:
        return true;
    default:
        return false;
    }
}

bool vkr_spirv_opaque(const uint32_t *words, size_t count, VkrSpirvOpaque *out)
{
    VkrSpirvOpaque r;
    memset(&r, 0, sizeof(r));
    if (out) {
        *out = r;
    }
    if (!words || !out || count < 5 || words[0] != SPV_MAGIC) {
        return false;
    }
    const uint32_t bound = words[3];
    if (bound == 0 || bound > (1u << 22)) {
        return false; /* the header's id bound: 4 M ids is far past any module here */
    }
    uint8_t *kind = calloc(bound, 1);
    bool ok = kind != NULL;
    size_t i = 5;
    /* one walk: types precede their uses, and a value precedes every use
       in a block order where each definition dominates its uses (section
       2.16.1), so each id's kind is known when an instruction names it */
    while (ok && i < count) {
        const uint32_t n = words[i] >> 16;
        const uint32_t op = words[i] & 0xFFFFu;
        if (n == 0 || n > count - i) {
            ok = false; /* a zero length or past the module's end */
            break;
        }
        const uint32_t *a = &words[i + 1];
        switch (op) {
        case SPV_OP_TYPE_IMAGE:
        case SPV_OP_TYPE_SAMPLER:
        case SPV_OP_TYPE_SAMPLED_IMAGE:
            if (n < 2 || a[0] >= bound) {
                ok = false;
                break;
            }
            kind[a[0]] |= OPQ_TYPE;
            r.types++;
            break;
        case SPV_OP_TYPE_ARRAY:
        case SPV_OP_TYPE_RUNTIME_ARRAY: /* result, element type */
            if (n < 3 || a[0] >= bound || a[1] >= bound) {
                ok = false;
                break;
            }
            kind[a[0]] |= (uint8_t)(kind[a[1]] & OPQ_TYPE); /* an array of one is one */
            break;
        case SPV_OP_TYPE_POINTER: /* result, storage class, type */
            if (n < 4 || a[0] >= bound || a[2] >= bound) {
                ok = false;
                break;
            }
            if (kind[a[2]] & OPQ_TYPE) {
                kind[a[0]] |= OPQ_POINTER;
            }
            break;
        case SPV_OP_STORE:       /* pointer, object */
        case SPV_OP_COPY_MEMORY: /* target, source */
            if (n < 3 || a[0] >= bound) {
                ok = false;
                break;
            }
            if (kind[a[0]] & OPQ_POINTED) {
                r.stores++;
            }
            break;
        default:
            break;
        }
        if (ok && typedResult(op)) {
            if (n < 3 || a[0] >= bound || a[1] >= bound) {
                ok = false;
            } else if (kind[a[0]] & OPQ_POINTER) {
                kind[a[1]] |= OPQ_POINTED;
                if (op == SPV_OP_VARIABLE && n >= 4 &&
                    (a[2] == SPV_CLASS_FUNCTION || a[2] == SPV_CLASS_PRIVATE)) {
                    r.vars++;
                }
            }
        }
        i += n;
    }
    free(kind);
    if (!ok) {
        return false;
    }
    *out = r;
    return true;
}
