/* rd_layers_tag.h: the word the replay tool's --layers records with each
 * draw (rd_replay_layers.c's tagger, rhi_ledger_set_tagger): the list the
 * walk is in and the command that drew it, so a layers line joins the
 * --list line of its command by its place, not by its index count
 * (docs/port/RENDER_PERF_4.md, "The lamps' shadow strips and list 0's
 * layers, by object").  Pure: rd_layers_tag_test.
 *
 * The word: the list (0 .. 15) in bits 0-3 and the walk's ordinal + 1 in
 * bits 4-30 (rd_replay.c: g_rdStoreOrd, the lists' commands counted in
 * order from the first list replayed, state commands included, past a
 * list's last after it; a screen-prim run's draw the command that opened
 * it, g_rdDrawOwner); -1 outside the lists (the VU pre-pass, the present)
 * or for an ordinal past the bits.  The command's index in its list is the
 * ordinal less the counts of the lists replayed before it; an index at or
 * past the list's count is a draw recorded after the list's last command
 * (a run flushed at the list's end).  With the VU draw merge on, a merged
 * run is drawn when the walk reaches the command after it, so its draw
 * carries that command: with ICO_RD_VU_MERGE=0 (one GPU draw a command, as
 * --occlusion runs) every draw carries its own. */
#ifndef PORT_RENDER_TOOLS_RD_LAYERS_TAG_H
#define PORT_RENDER_TOOLS_RD_LAYERS_TAG_H

#include <stdint.h>

#define RD_LAYERS_TAG_LISTS 16u
#define RD_LAYERS_TAG_ORD_MAX 0x07FFFFFEu /* the largest ordinal the word holds */

/* the word for a draw in list `list` at ordinal ord; -1 outside the lists */
static inline int32_t rd_layers_tag(int list, uint32_t ord)
{
    if (list < 0 || (uint32_t)list >= RD_LAYERS_TAG_LISTS || ord > RD_LAYERS_TAG_ORD_MAX) {
        return -1;
    }
    return (int32_t)((uint32_t)list | ((ord + 1u) << 4));
}

/* the word's list, -1 for none */
static inline int rd_layers_tag_list(int32_t tag)
{
    return tag < 0 ? -1 : (int)((uint32_t)tag & 0xFu);
}

/* the word's command: its index in its list (counts: each list's command
   count, `lists` of them; first: the first list the replay walked), -1
   where the word holds none or names a list outside first .. lists - 1 */
static inline int64_t rd_layers_tag_cmd(int32_t tag, const uint32_t *counts, int lists, int first)
{
    const int l = rd_layers_tag_list(tag);
    if (l < 0 || l < first || l >= lists || ((uint32_t)tag >> 4) == 0u) {
        return -1;
    }
    uint64_t base = 0;
    for (int k = first; k < l; k++) {
        base += counts[k];
    }
    const uint64_t ord = ((uint32_t)tag >> 4) - 1u;
    return ord < base ? -1 : (int64_t)(ord - base);
}

#endif
