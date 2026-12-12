/* rd_replay_layers.h: rd_replay_tool's --layers (rd_replay_layers.c): the
 * picture's full-screen layers, draw by draw and by unit (the pixels each
 * draw writes or blends, counted by an occlusion query of its own, against
 * the 3040x1440 picture's 4,377,600 pixels; docs/port/RENDER_PERF_4.md,
 * "Full-screen layers") */
#ifndef PORT_RENDER_TOOLS_RD_REPLAY_LAYERS_H
#define PORT_RENDER_TOOLS_RD_REPLAY_LAYERS_H

#include <stdbool.h>
#include <stdint.h>

#include "rd_internal.h"

/* the queries on (with the ledger, before the device is made) */
void rd_replay_layers_arm(void);
bool rd_replay_layers_armed(void);
/* after the analysed picture's replay (picture 1 of the ledger), before
   another: the frame slots waited for and the counts read */
void rd_replay_layers_take(void);
/* the report as "<dump>: layers: ..." lines (after rhi_ledger_print); rf
   the frame replayed: each draw's line ends ", command L:I", the command
   that drew it as --list numbers it (rd_layers_tag.h: "L:end" after the
   list's last command, "-" outside the lists; with the VU draw merge on a
   merged run's draw carries the command after the run, so a join of every
   draw runs under ICO_RD_VU_MERGE=0) */
void rd_replay_layers_print(const char *dump, const RdFrame *rf);

/* the unit a draw belongs to, from its pass's piece label, its fragment
   shader's entry and the list replayed (pure: rd_layers_test) */
typedef enum RdLayerUnit {
    RD_LU_LIST0 = 0,
    RD_LU_LISTS12,
    RD_LU_VOLUMES,      /* the shadow volumes: stencil alone, no colour */
    RD_LU_SHADOW_CHAIN, /* the count, the levels, the DATE snapshot */
    RD_LU_SHADOW_COMP,
    RD_LU_FOG,
    RD_LU_LIST3_OTHER,
    RD_LU_SHEETS, /* lists 4-6 */
    RD_LU_CRACK,
    RD_LU_AURA,
    RD_LU_GLOW,
    RD_LU_MOTION_BLUR,
    RD_LU_SOFTEN,
    RD_LU_LIST7_10, /* lists 7-10 other than the effects named */
    RD_LU_LIST11,
    RD_LU_REDUCTION,
    RD_LU_PRESENT,
    RD_LU_2D,
    RD_LU_OTHER,
    RD_LU_COUNT
} RdLayerUnit;

int rd_layers_unit(const char *label, const char *fs, int list);
const char *rd_layers_unit_name(int unit);

#endif
