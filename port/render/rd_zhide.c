/* rd_zhide.c: the hook of the rc bench's rows that leave out what SCENE's
 * depth hides wholly (rd_zhide.h).  In every build, off unless the bench's
 * row arms it (rd_zhide_model.c rd__zhide_bench_set, which a release does
 * not link): rd_replay_vu.c doVuDraw asks it for every VU command. */
#include "rd_zhide.h"

static struct {
    int mode;
    const RdZhideCmd *cmd;
    uint32_t n;
} s_zh;

void rd__zhide_arm(int mode, const RdZhideCmd *cmd, uint32_t n)
{
    s_zh.mode = cmd && n ? mode : RD_ZHIDE_OFF;
    s_zh.cmd = cmd;
    s_zh.n = s_zh.mode != RD_ZHIDE_OFF ? n : 0u;
}

bool rd__zhide_skip(const RdCmd *c)
{
    if (s_zh.mode == RD_ZHIDE_OFF || c->type != RDC_MESH) {
        return false;
    }
    const uint64_t key = rd__zhide_key(c);
    uint32_t lo = 0, hi = s_zh.n;
    while (lo < hi) {
        const uint32_t mid = lo + (hi - lo) / 2u;
        if (s_zh.cmd[mid].key < key) {
            lo = mid + 1u;
        } else {
            hi = mid;
        }
    }
    if (lo >= s_zh.n || s_zh.cmd[lo].key != key) {
        return false;
    }
    const RdZhideCmd *k = &s_zh.cmd[lo];
    if (s_zh.mode == RD_ZHIDE_DRAWS) {
        g_rdPerf.rowReplaced += k->hidden; /* the bench's row: a draw left out */
        return k->hidden != 0u;
    }
    g_rdPerf.rowReplaced += k->points; /* the bench's row: triangles drawn as points */
    return false;
}
