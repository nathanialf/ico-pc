/*
 * port/rhi/test/rhi_cache_seal_test.c: the pipeline cache file's seal
 * (port/rhi/rhi_cache_seal.c; docs/port/RHI.md, "The pipeline cache's
 * seal").  CPU only.
 *
 * Cases: FNV-1a's published vectors (the empty string, "a", "foobar"); a
 * sealed blob read back whole with its size; every way a file can fail
 * refused by its own reason and never with a size: no seal (the driver's
 * data alone, as a file written without one), shorter than a seal, one byte
 * cut from the data, one byte added before the seal, one byte of the data
 * changed, the seal's hash changed; an empty blob sealed reads back as size
 * 0 (refused by the backend's own header check, not here); every reason has
 * words.
 */
#include "rhi_cache_seal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int s_fail;

#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);                                    \
            s_fail++;                                                                              \
        }                                                                                          \
    } while (0)

/* a made-up driver blob: a version one header's first words, then bytes */
static size_t makeBlob(uint8_t *b, size_t n)
{
    for (size_t i = 0; i < n; i++) {
        b[i] = (uint8_t)(i * 131u + 7u);
    }
    if (n >= 8) {
        b[0] = 32; /* header size 32 */
        b[1] = b[2] = b[3] = 0;
        b[4] = 1; /* VK_PIPELINE_CACHE_HEADER_VERSION_ONE */
        b[5] = b[6] = b[7] = 0;
    }
    return n;
}

int main(void)
{
    /* FNV-1a 64 test vectors (Fowler, Noll, Vo: the reference's test suite) */
    CHECK(rhi_cache_seal_hash("", 0) == 0xcbf29ce484222325ull);
    CHECK(rhi_cache_seal_hash("a", 1) == 0xaf63dc4c8601ec8cull);
    CHECK(rhi_cache_seal_hash("foobar", 6) == 0x85944171f73967e8ull);

    enum { N = 4096 };

    static uint8_t file[N + RHI_CACHE_SEAL_BYTES + 1];
    size_t got = 99;
    const size_t n = makeBlob(file, N);
    rhi_cache_seal_make(file, n, file + n);
    const size_t whole = n + RHI_CACHE_SEAL_BYTES;

    /* sealed: read back whole */
    CHECK(rhi_cache_seal_check(file, whole, &got) == RHI_CACHE_SEAL_OK && got == n);

    /* the driver's data alone (a file written without a seal) */
    CHECK(rhi_cache_seal_check(file, n, &got) == RHI_CACHE_SEAL_NONE && got == 0);
    /* shorter than a seal, and NULL */
    CHECK(rhi_cache_seal_check(file, RHI_CACHE_SEAL_BYTES - 1, &got) == RHI_CACHE_SEAL_NONE &&
          got == 0);
    CHECK(rhi_cache_seal_check(NULL, whole, &got) == RHI_CACHE_SEAL_NONE && got == 0);

    /* one byte of the data cut (the seal moved down over it) */
    {
        static uint8_t cut[N + RHI_CACHE_SEAL_BYTES];
        memcpy(cut, file, n - 1);
        memcpy(cut + n - 1, file + n, RHI_CACHE_SEAL_BYTES);
        CHECK(rhi_cache_seal_check(cut, whole - 1, &got) == RHI_CACHE_SEAL_SIZE && got == 0);
    }
    /* one byte added before the seal */
    {
        static uint8_t grown[N + RHI_CACHE_SEAL_BYTES + 1];
        memcpy(grown, file, n);
        grown[n] = 0x5a;
        memcpy(grown + n + 1, file + n, RHI_CACHE_SEAL_BYTES);
        CHECK(rhi_cache_seal_check(grown, whole + 1, &got) == RHI_CACHE_SEAL_SIZE && got == 0);
    }
    /* one byte of the data changed, in the header and past it */
    {
        static uint8_t bad[N + RHI_CACHE_SEAL_BYTES];
        const size_t at[3] = {4, 40, N - 1};
        for (int i = 0; i < 3; i++) {
            memcpy(bad, file, whole);
            bad[at[i]] ^= 0x01;
            CHECK(rhi_cache_seal_check(bad, whole, &got) == RHI_CACHE_SEAL_HASH && got == 0);
        }
        /* the seal's own hash changed */
        memcpy(bad, file, whole);
        bad[whole - 1] ^= 0x80;
        CHECK(rhi_cache_seal_check(bad, whole, &got) == RHI_CACHE_SEAL_HASH && got == 0);
    }
    /* an empty blob's seal: size 0 (the backend's header check refuses it) */
    {
        uint8_t s[RHI_CACHE_SEAL_BYTES];
        rhi_cache_seal_make(NULL, 0, s);
        CHECK(rhi_cache_seal_check(s, sizeof s, &got) == RHI_CACHE_SEAL_OK && got == 0);
    }
    /* words for every reason */
    for (int v = RHI_CACHE_SEAL_OK; v <= RHI_CACHE_SEAL_HASH; v++) {
        CHECK(strcmp(rhi_cache_seal_words((RhiCacheSeal)v), "?") != 0);
    }
    if (s_fail == 0) {
        printf("rhi_cache_seal: all passed\n");
    }
    return s_fail ? 1 : 0;
}
