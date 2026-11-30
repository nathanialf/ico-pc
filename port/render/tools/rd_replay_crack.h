/* rd_replay_crack.h: rd_replay_tool's --crack-model (rd_replay_crack.c): a
 * CPU model of SCENE's depth after lists 0-6 at a scale above 1x, drawn
 * twice (the VU's X and Y on the GS's 1/16 grid as today, and off it), the
 * crack filler's own test (blit.hlsl crack_at) run over each, and every
 * crack of the snapped depth classed by the two draws at its ends. */
#ifndef PORT_RENDER_TOOLS_RD_REPLAY_CRACK_H
#define PORT_RENDER_TOOLS_RD_REPLAY_CRACK_H

#include <stdbool.h>

#include "rd_internal.h"

/* the scales the model runs at, from --crack-model's SPEC[,SPEC...]: "Nx"
   or "N.Nx" (texels per GS pixel on both axes) or "WxH" (SCENE's texels:
   W over the frame's GS width, H over its GS height) */
#define RD_CRACK_MODEL_MAX 4

typedef struct RdCrackModelOpts {
    int n;
    double sx[RD_CRACK_MODEL_MAX], sy[RD_CRACK_MODEL_MAX];
    /* the texels W x H given (0: from the scale) */
    unsigned tw[RD_CRACK_MODEL_MAX], th[RD_CRACK_MODEL_MAX];
    int subBits; /* the GPU's sub-pixel bits (8; --crack-model-sub N) */
} RdCrackModelOpts;

/* parses SPEC[,SPEC...] into o (o->subBits kept); false on a bad spec */
bool rd_crack_model_parse(const char *spec, RdCrackModelOpts *o);

/* Prints the model's lines for frame f at each scale of o; false when no
   scale could be modelled (no memory) */
bool rd_replay_crack_model(const char *dump, const RdFrame *f, const RdCrackModelOpts *o);

#endif
