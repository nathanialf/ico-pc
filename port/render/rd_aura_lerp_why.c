/* rd_aura_lerp_why.c: the moved paste's own entry, its pure gate
 * (rd_aura_lerp.h says what, why and why exact): no device, no log, so the
 * unit test builds it alone. */
#include "rd_aura_lerp.h"

#include "shader_consts.h"

static const char *const kWhy[RD_ALP_WHY_COUNT] = {
    "by fx_aura_lerp_ps",
    "off",
    "not fx_frame_ps's key, or a multisampled pass",
    ("not the paste's flags (another texture function, the nearest texel, REPEAT, a kernel "
     "above 1x, the blend in the shader, the destination read, DATE, FBA)"),
    "not an RGBA32 source, or an alpha test",
    "a Full pixel crop on the source, or a size under one texel",
    "its pipeline missing",
};

const char *rd__aura_lerp_why_text(int why)
{
    return why >= 0 && why < RD_ALP_WHY_COUNT ? kWhy[why] : "?";
}

bool rd__aura_lerp_seen(const IcoDrawCB *cb)
{
    return cb && (cb->mode[0] & (uint32_t)RD_FXF_AS_FACTOR) != 0u;
}

int rd__aura_lerp_why(const IcoDrawCB *cb, const RdPipeKeyInt *key)
{
    if (!cb || !key || key->fs != RD_FS_FX_FRAME) {
        return RD_ALP_WHY_KEY;
    }
    if (cb->mode[0] != RD_AURA_LERP_FLAGS) {
        return RD_ALP_WHY_FLAGS; /* TFX 0 (MODULATE) among the clear bits */
    }
    if ((cb->mode[1] >> 8) != (uint32_t)ICO_TEXFMT_RGBA32 || ((cb->mode[2] >> 8) & 1u) != 0u) {
        return RD_ALP_WHY_TEXA; /* gs_texa_expand leaves RGBA32 as it is; ATE off */
    }
    /* fx_axis_x's crop k = fx_src_crop16() >> 4 is 0 (and su takes none off)
       only where scale.z is 0; fx_axis's clamps need lsz (aux1.zw) and asz
       (int(tex.zw)) at least 1 */
    if (cb->scale[2] != 0.0f || !(cb->tex[2] >= 1.0f) || !(cb->tex[2] < 65536.0f) ||
        !(cb->tex[3] >= 1.0f) || !(cb->tex[3] < 65536.0f) || cb->aux1[2] < 1u || cb->aux1[3] < 1u ||
        cb->aux1[2] > 65535u || cb->aux1[3] > 65535u) {
        return RD_ALP_WHY_FORM;
    }
    return RD_ALP_WHY_NONE;
}
