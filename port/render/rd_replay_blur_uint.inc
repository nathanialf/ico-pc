/* rd_replay_blur_uint.inc: blurUintGroup, moved out of rd_replay.c (at its
 * size cap) with its bytes unchanged and included where it stood. */
/* fx_sprite_u_ps's texture group: t1 and t2 through their RGBA8_UINT views
 * (RHI_ASPECT_UINT), the sampler slot filled and unused; one per pair of
 * textures and bind epoch, as rd__tex_group_date caches its own */
static RhiBindGroup blurUintGroup(RhiTexture t1, RhiTexture t2)
{
    static struct {
        uint32_t epoch, t1, t2;
        RhiBindGroup group;
    } cache[16];

    const uint32_t h = ((t1.id * 2654435761u) ^ (t2.id * 2246822519u)) >> 28;
    if (cache[h].epoch == s_bindEpoch && cache[h].t1 == t1.id && cache[h].t2 == t2.id) {
        return cache[h].group;
    }
    RhiBinding b[3];
    memset(b, 0, sizeof(b));
    b[0].slot = 1;
    b[0].type = RHI_BIND_SAMPLED_TEXTURE;
    b[0].texture = t1;
    b[0].aspect = RHI_ASPECT_UINT;
    b[1].slot = 1;
    b[1].type = RHI_BIND_SAMPLER;
    b[1].sampler = g_rd.samplers[0];
    b[2].slot = 2;
    b[2].type = RHI_BIND_SAMPLED_TEXTURE;
    b[2].texture = t2;
    b[2].aspect = RHI_ASPECT_UINT;
    const RhiBindGroup g = bindGroup(g_rd.layoutTex, b, 3);
    if (g.id) {
        cache[h].epoch = s_bindEpoch;
        cache[h].t1 = t1.id;
        cache[h].t2 = t2.id;
        cache[h].group = g;
    }
    return g;
}
