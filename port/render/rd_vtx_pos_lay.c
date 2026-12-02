/* rd_vtx_pos_lay.c: the position-only stream's and the grids' shared
 * lists' layouts, pure (rd_vtx_pos.h: no device, no log). */
#include <string.h>

#include "rd_vtx_pos.h"
#include "shader_consts.h" /* ICO_VU_INDEX */

uint32_t rd_vtx_pos_qw_of(uint32_t qwPerVertex)
{
    /* rd_mesh.h RD_VU_QW_PRELIT 3, _LIT 4: the position; _SKIN 5: the
       position and the weights (the cluster program's position reads both) */
    return qwPerVertex == 3u || qwPerVertex == 4u ? 1u : qwPerVertex == 5u ? 2u : 0u;
}

uint64_t rd_vtx_pos_at(uint64_t listBytes)
{
    return (listBytes + 15u) / 16u * 16u;
}

uint64_t rd_vtx_pos_bytes(uint32_t vertexCount, uint32_t posQw)
{
    return (uint64_t)vertexCount * posQw * 16u;
}

void rd_vtx_pos_fill(const float (*stream)[4], uint32_t vertexCount, uint32_t qwPerVertex,
                     uint32_t posQw, bool sabotage, float (*out)[4])
{
    for (uint32_t v = 0; v < vertexCount; v++) {
        const uint32_t from = sabotage ? (v + 1u < vertexCount ? v + 1u : 0u) : v;
        memcpy(out[(size_t)v * posQw], stream[(size_t)from * qwPerVertex], 16);
        if (posQw == 2u) {
            /* the weight qword (rd_mesh.h: a skinned vertex's qword 2), the
               vertex's own: its bones' addresses are integers as written */
            memcpy(out[(size_t)v * 2u + 1u], stream[(size_t)v * qwPerVertex + 2u], 16);
        }
    }
}

uint32_t rd_vtx_pos_grid_value(uint32_t b, uint32_t vpb, uint32_t v, uint32_t c, bool sabotage)
{
    uint32_t k = v - 2u + c; /* the corner's vertex in its strip */
    if (sabotage && (k ^ 1u) < vpb) {
        k ^= 1u;
    }
    return ICO_VU_INDEX(b * vpb + k + 2u, 0u);
}

void rd_vtx_pos_grid_list(uint32_t batches, uint32_t vpb, bool sabotage, uint32_t *out)
{
    uint32_t n = 0;
    for (uint32_t b = 0; b < batches; b++) {
        for (uint32_t v = 2; v < vpb; v++) {
            for (uint32_t c = 0; c < 3u; c++) {
                out[n++] = rd_vtx_pos_grid_value(b, vpb, v, c, sabotage);
            }
        }
    }
}

uint32_t rd_vtx_pos_grid_hi(uint32_t batches, uint32_t vpb)
{
    /* the last strip's last vertex b vpb + vpb - 1 */
    return ICO_VU_INDEX(batches * vpb + 1u, 0u);
}

bool rd_vtx_pos_place(uint64_t bufSize, uint64_t maxRange, uint64_t streamOff, uint64_t streamSize,
                      uint64_t posOff, uint64_t posBytes, uint32_t *qw)
{
    *qw = 0;
    uint64_t range = bufSize;
    if (maxRange && range > maxRange) {
        range = maxRange & ~(uint64_t)15u;
    }
    /* vuGroup's own test of the stream: else it binds the stream's range
       alone, and nothing past it can be read */
    if (streamOff + (streamSize ? streamSize : 16u) > range || (streamOff & 15u) ||
        streamOff / 16u > UINT32_MAX) {
        return false;
    }
    if (posBytes == 0u || (posOff & 15u) || posOff + posBytes > range ||
        posOff / 16u > UINT32_MAX) {
        return false;
    }
    *qw = (uint32_t)(posOff / 16u);
    return true;
}
