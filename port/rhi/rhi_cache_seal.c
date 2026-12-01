/*
 * port/rhi/rhi_cache_seal.c: the pipeline cache file's seal
 * (rhi_cache_seal.h).
 */
#include "rhi_cache_seal.h"

#include <string.h>

static const uint8_t k_magic[8] = {'I', 'C', 'O', 'P', 'S', 'E', 'A', 'L'};

uint64_t rhi_cache_seal_hash(const void *data, size_t n)
{
    const uint8_t *p = (const uint8_t *)data;
    uint64_t h = 0xcbf29ce484222325ull;
    for (size_t i = 0; i < n; i++) {
        h ^= p[i];
        h *= 0x100000001b3ull;
    }
    return h;
}

static void put64(uint8_t *o, uint64_t v)
{
    for (int i = 0; i < 8; i++) {
        o[i] = (uint8_t)(v >> (8 * i));
    }
}

static uint64_t get64(const uint8_t *o)
{
    uint64_t v = 0;
    for (int i = 7; i >= 0; i--) {
        v = (v << 8) | o[i];
    }
    return v;
}

void rhi_cache_seal_make(const void *data, size_t n, uint8_t out[RHI_CACHE_SEAL_BYTES])
{
    memcpy(out, k_magic, sizeof k_magic);
    put64(out + 8, (uint64_t)n);
    put64(out + 16, rhi_cache_seal_hash(data, n));
}

RhiCacheSeal rhi_cache_seal_check(const void *file, size_t n, size_t *dataSize)
{
    *dataSize = 0;
    if (file == NULL || n < RHI_CACHE_SEAL_BYTES) {
        return RHI_CACHE_SEAL_NONE;
    }
    const uint8_t *seal = (const uint8_t *)file + (n - RHI_CACHE_SEAL_BYTES);
    if (memcmp(seal, k_magic, sizeof k_magic) != 0) {
        return RHI_CACHE_SEAL_NONE;
    }
    const size_t rest = n - RHI_CACHE_SEAL_BYTES;
    if (get64(seal + 8) != (uint64_t)rest) {
        return RHI_CACHE_SEAL_SIZE;
    }
    if (get64(seal + 16) != rhi_cache_seal_hash(file, rest)) {
        return RHI_CACHE_SEAL_HASH;
    }
    *dataSize = rest;
    return RHI_CACHE_SEAL_OK;
}

const char *rhi_cache_seal_words(RhiCacheSeal v)
{
    switch (v) {
    case RHI_CACHE_SEAL_OK:
        return "sealed: the driver's own bytes, whole";
    case RHI_CACHE_SEAL_NONE:
        return "no seal at its end (a file this game's seal never closed: written without one, "
               "or cut short)";
    case RHI_CACHE_SEAL_SIZE:
        return "its seal's size is not the file's (a file cut short or grown after its write)";
    case RHI_CACHE_SEAL_HASH:
        return "its bytes are not the ones sealed (a file changed after its write)";
    }
    return "?";
}
