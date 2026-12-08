/*
 * port/platform/state_grown.h
 *
 * The port's named data that grew AT ITS END since a release, every byte
 * it had before keeping its place and meaning (fields added after the last
 * one, nothing moved, nothing removed or reused).  A save state of that
 * release which holds a pointer into such a variable resumes exactly: the
 * pointer lies in the old bytes, which are where they were (ico_xb_check;
 * without a row, "the variable X changed size" sends the state to its
 * checkpoint).
 *
 * One row per variable and pair of sizes: its name, its size in the
 * release's build, its size now (both as the symbol file gives them, so a
 * platform whose sizes differ matches no row and keeps the refusal).  The
 * Android package gate (tools/state_legacy_table.py gate) reads the rows by
 * this format and accepts the size change they name; add a row only after
 * checking the struct's diff, and say in the row's comment why the old
 * bytes kept their meaning.
 */
#ifndef ICO_PLATFORM_STATE_GROWN_H
#define ICO_PLATFORM_STATE_GROWN_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

typedef struct IcoXbGrown {
    const char *name;
    uint64_t old_size, new_size;
} IcoXbGrown;

static const IcoXbGrown ico_xb_grown[] = {
    /* v0.12.1 -> v0.12.2: IcoRegionInfo (port/core/region.h) gained
       gflag_ckpt_spot and ach_flags after its last field; the retired
       achievements' eleven stage numbers stay as unused space
       (layout_v0121_ach_stages), so every field v0.12.1 had keeps its
       offset (560 + 4 + 27 * 4 = 672) */
    {"ico_region_info_pal", 560, 672},   {"ico_region_info_jpn", 560, 672},
    {"ico_region_info_kor", 560, 672},   {"ico_region_info_cn", 560, 672},
    {"ico_region_info_ntsc", 560, 672},  {"ico_region_info_aug6", 560, 672},
    {"ico_region_info_jun26", 560, 672},
};

/* 1 when name grew at its end from old_size to new_size (a row above) */
static inline int ico_xb_grown_kept(const char *name, uint64_t old_size, uint64_t new_size)
{
    size_t i;

    for (i = 0; i < sizeof ico_xb_grown / sizeof ico_xb_grown[0]; i++) {
        if (ico_xb_grown[i].old_size == old_size && ico_xb_grown[i].new_size == new_size &&
            strcmp(ico_xb_grown[i].name, name) == 0) {
            return 1;
        }
    }
    return 0;
}

#endif /* ICO_PLATFORM_STATE_GROWN_H */
