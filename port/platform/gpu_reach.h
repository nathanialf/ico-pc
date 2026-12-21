/*
 * port/platform/gpu_reach.h
 *
 * What a renderer's or device's name says of who draws (issue 243), one
 * rule for the game's way to the graphics chip on ChromeOS's Linux
 * (card_route.h) and for every row of the Linux diagnostic
 * (port/diagnose/dg_verdict.h):
 *  - Mesa's virtual graphics device ("virgl (<host renderer>)",
 *    "Virtio-GPU Venus (<host device>)") is reached whatever is behind it;
 *    when the host's name in it is a processor renderer (llvmpipe,
 *    softpipe, swiftshader, lavapipe, swrast, "software rasterizer", any
 *    case of letters) the host draws with the processor: reached, and said
 *    as a fact of its own;
 *  - any other name with one of those words is the processor;
 *  - any other name is a graphics chip.
 * The backends' own software flag (port/rhi/rhi_start_note.h rhi_soft_name)
 * answers another question, whether the pictures are drawn by a processor
 * anywhere, and calls the virtual device on a processor host software.
 * Pure: the C library only.
 */
#ifndef ICO_PLATFORM_GPU_REACH_H
#define ICO_PLATFORM_GPU_REACH_H

enum {
    ICO_GPU_REACH_UNKNOWN = -1,  /* no name */
    ICO_GPU_REACH_PROCESSOR = 0, /* drawn by this system's processor */
    ICO_GPU_REACH_CHIP = 1,      /* a graphics chip */
    ICO_GPU_REACH_HOST_SOFT =
        2, /* the virtual graphics device, its host drawing with a processor */
};

int ico_gpu_reach_of(const char *name);
/* CHIP or HOST_SOFT: the device was reached */
int ico_gpu_reach_reached(int reach);

#endif /* ICO_PLATFORM_GPU_REACH_H */
