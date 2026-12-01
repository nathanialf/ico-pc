/*
 * port/rhi/rhi_cache_seal.h
 *
 * The pipeline cache file's seal (rhi_cache_seal.c; docs/port/RHI.md, "The
 * pipeline cache's seal").  The Vulkan backend writes the driver's cache
 * data (vkGetPipelineCacheData) to pipelines-<key>.vkcache and hands it back
 * to the driver at the next start (vkCreatePipelineCache's initial data).
 * The file's name says which shader set and pipeline format it is for
 * (port/render/rd_cache_name.h) and the data's own header which device and
 * driver (VkPipelineCacheHeaderVersionOne), but neither says the bytes after
 * the header are the bytes the driver gave: a file cut short, damaged on the
 * disk, or written by a build that stored no seal would reach the driver.
 *
 * The seal: RHI_CACHE_SEAL_BYTES appended after the driver's data, the
 * eight bytes "ICOPSEAL", the data's size and its 64-bit FNV-1a hash (both
 * little-endian).  A file is fed to the driver only when its last
 * RHI_CACHE_SEAL_BYTES are a seal whose size is the rest of the file and
 * whose hash is the rest's hash; otherwise the cache starts empty and the
 * log says why.  Pure C: no Vulkan, no file access (the host test
 * rhi_cache_seal).
 */
#ifndef ICO_RHI_CACHE_SEAL_H
#define ICO_RHI_CACHE_SEAL_H

#include <stddef.h>
#include <stdint.h>

#define RHI_CACHE_SEAL_BYTES 24u

typedef enum RhiCacheSeal {
    RHI_CACHE_SEAL_OK = 0,   /* sealed: the data is the driver's, whole */
    RHI_CACHE_SEAL_NONE = 1, /* no seal at the end (no "ICOPSEAL"; or a file too short) */
    RHI_CACHE_SEAL_SIZE = 2, /* a seal whose size is not the rest of the file */
    RHI_CACHE_SEAL_HASH = 3, /* a seal whose hash is not the rest's */
} RhiCacheSeal;

/* FNV-1a, 64 bits, over n bytes */
uint64_t rhi_cache_seal_hash(const void *data, size_t n);
/* the seal of n bytes of data into out */
void rhi_cache_seal_make(const void *data, size_t n, uint8_t out[RHI_CACHE_SEAL_BYTES]);
/* a file's n bytes: RHI_CACHE_SEAL_OK with *dataSize the driver's part,
   else the reason (*dataSize 0) */
RhiCacheSeal rhi_cache_seal_check(const void *file, size_t n, size_t *dataSize);
/* the reason in the log's words */
const char *rhi_cache_seal_words(RhiCacheSeal v);

#endif /* ICO_RHI_CACHE_SEAL_H */
