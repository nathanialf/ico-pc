/* rd_gpu_init.h: what rd_gpu_init.c (the renderer's device start and end,
 * moved out of rd_replay.c) shares with rd_replay.c: the slots of every
 * bind group layout rd__gpu_init made, so rd_replay.c's bindGroup can
 * count a group that leaves one without a binding
 * (RdPerfRecord.unboundSlots).  Written by rd__gpu_init alone, before any
 * replay.
 */
#ifndef RD_GPU_INIT_H
#define RD_GPU_INIT_H

#include <stdint.h>
#include "rhi.h"

typedef struct RdLayoutSlots {
    uint32_t id, count;
    const RhiBindSlot *slots;
} RdLayoutSlots;

#define RD_LAYOUT_SLOTS_MAX 9
extern RdLayoutSlots rd__layout_slots[RD_LAYOUT_SLOTS_MAX];
extern uint32_t rd__layout_slot_count;

#endif
