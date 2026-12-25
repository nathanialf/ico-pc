/* rd_check_state.h: the state a start-up check's verdict is judged in, by its
 * parts, and which parts each check's verdict depends on.
 *
 * The verdicts kept within a run (rd_check_kept.h) are filed under a state,
 * and a display change that asks for no check may leave a verdict standing
 * for another state (rd_change_plan.h).  Both need more than "the same" and
 * "another": which parts differ, for the log, and whether a check looks at
 * them (rd__cs_carries). */
#ifndef RD_CHECK_STATE_H
#define RD_CHECK_STATE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* the parts, a bit each (RdCheckState's order) */
enum {
    RD_CS_SCENE = 1u << 0, /* a target's size, scale and left edge */
    RD_CS_DISPLAY = 1u << 1,
    RD_CS_AA0 = 1u << 2,
    RD_CS_WORK0 = 1u << 3,
    RD_CS_WORK2 = 1u << 4,
    RD_CS_PRESET = 1u << 5,
    RD_CS_FILTER = 1u << 6,
    RD_CS_DISC = 1u << 7,   /* the disc's shadow step */
    RD_CS_NODUAL = 1u << 8, /* the two-pass blend */
    RD_CS_SAMPLES = 1u << 9,
    RD_CS_LOCAL = 1u << 10, /* the fog's local read offered */
    /* what the checks themselves leave, no part of the state's number (the
       checks' digest holds them: rd_start_checks.h) */
    RD_CS_DST = 1u << 11, /* the destination read's form */
    RD_CS_FOG_PATH = 1u << 12,
    RD_CS_BLOCKED = 1u << 13, /* MSAA held off */
    /* not in the record: a check before it in the table stands otherwise */
    RD_CS_VERDICTS = 1u << 14,
    RD_CS_ALL = (1u << 15) - 1u
};

#define RD_CS_TARGETS 5
#define RD_CS_WORDS 9

typedef struct RdCheckState {
    uint32_t size[RD_CS_TARGETS][4]; /* GS pixels, texels */
    float scale[RD_CS_TARGETS][3];   /* across, down, the left edge's texels */
    uint32_t word[RD_CS_WORDS];
} RdCheckState;

/* the state now */
void rd__cs_read(RdCheckState *s);

/* the parts that differ.  Two scales that put no point of the target 1/256 of
 * a texel apart are one (exact false): that is the step a device's rasteriser
 * snaps a corner to at best (Vulkan's subPixelPrecisionBits, 8 on the devices
 * met), and the same picture size worked out from the window twice can differ
 * by a float's last places.  A whole scale is the same as itself alone: the
 * renderer draws some passes by other entries at one */
uint32_t rd__cs_diff(const RdCheckState *a, const RdCheckState *b, bool exact);

/* the state now as a number: the one of the state of this run it is equal to
 * (rd__cs_diff), else its own.  rd__cs_find: that state, NULL when it was
 * given up for a newer one */
uint64_t rd__cs_now(void);
const RdCheckState *rd__cs_find(uint64_t id);
void rd__cs_forget(void);

/* the parts by name: "DISPLAY's size, the texture filter"; and with both
 * values, every digit a float has: "SCENE's scale 2.8125 x 2.41071 -> ..." */
void rd__cs_names(uint32_t parts, char *out, size_t cap);
void rd__cs_values(uint32_t parts, const RdCheckState *was, const RdCheckState *now, char *out,
                   size_t cap);

/* whether check's verdict (rd_start_checks.h RdCheckId) says the same in two
 * states that differ in these parts alone: rd_check_state.c's table, a check
 * without a row there depending on every part */
bool rd__cs_carries(int check, uint32_t parts);
/* whether the table has a row for it: the checks a display change can ask for
 * more than once */
bool rd__cs_row(int check);

#endif
