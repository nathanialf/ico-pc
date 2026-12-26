/* rd_tex_phases.h: a game texture whose content comes back is uploaded once
 * a state (docs/port/RENDER.md, "What is uploaded").
 *
 * A palette scroll (Texture.c tex_scrollClut) gives its texture new texels
 * on nearly every game frame and goes round: the PAL disc has 57 such
 * textures, of 6 to 180 states a round.  Each change was an upload of the
 * whole texture, for ever.  Here the RHI texture of each state is kept
 * under the XXH3-64 of what it was made from (the texels, the TIM2's own
 * levels), and a change to a content held already takes that RHI texture:
 * no upload.  The key is the content, not the scroll: nothing here knows
 * what a palette is, a state skipped by a slow picture is made when it is
 * first drawn, and a scroll set back or stopped finds its states too.
 *
 * Whose content: the textures the cache updates in place (rd_tex.c
 * rdtex__job_finish, rd__update_texture_phases).  Text pages, films and a
 * texture pack's pictures are not among them.  The RdTex and its record
 * stay the same; only RdTexRec.rhi changes, between two replays, at the
 * place the upload would have rewritten it, so every draw reads the texels
 * it read before.
 *
 * The bound, asked again for every RD_PHASES_ASK bytes kept and once a 10 s
 * block: the states kept may take half of the memory that is free without
 * them (the system's above the free-memory floor, the adapter's where it
 * says: rd_early_plan.h's rule) and half of the memory objects the device
 * has left (RhiStats.memoryLimit: a texture is one on Vulkan), and a texture
 * at most RD_PHASES_MAX states, past which its content is not taken to come
 * back.  A texture that meets the bound gives its states up and is uploaded
 * at every change as before, until it is loaded again; the log says so.
 *
 * All but rd_tex_phases_block on the thread that has the textures (the
 * replay's, or the game's under the texture lock). */
#ifndef PORT_RENDER_RD_TEX_PHASES_H
#define PORT_RENDER_RD_TEX_PHASES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rd_tex.h"
#include "rd_vu_rec_early.h" /* RdEarlyMemoryFn */
#include "rhi.h"

/* The most states of one texture: a loop's end, not a memory limit.  The
   discs' longest round is 180 (15 palette entries, 12 steps of fade each) */
#define RD_PHASES_MAX 512u
/* the bytes kept between two questions about the free memory */
#define RD_PHASES_ASK (4u << 20)

struct RdTexRec;

/* how the free memory is read (window_pipe_finish.c); NULL: not known */
void rd_tex_phases_memory(RdEarlyMemoryFn memory);
/* the 10 s block's line, "" (0) when no texture's content changed and none
   is kept (any thread) */
int rd_tex_phases_block(char *out, size_t size);

/* ---- the renderer's own ---- */
/* rd_update_texture for a texture whose contents are kept (rd_core.c) */
void rd__update_texture_phases(RdTex tex, const void *rgba8);
/* t is about to get other texels by an update in place: what the device
   holds is a state from here on */
void rd__tex_phases_note(struct RdTexRec *t);
/* once a replay, before its ring is sized: a bound asked again */
void rd__tex_phases_replay(void);
/* t, dirty, to be uploaded with `levels` levels: true when that content is
   kept, t->rhi then being it (*scan its alpha, *scanned whether there is
   one): the caller clears the dirty flag */
bool rd__tex_phases_find(struct RdTexRec *t, uint8_t levels, RdTexAlphaScan *scan, bool *scanned);
/* before the upload of a content not kept: t->rhi put aside as a state, so
   the caller makes a new one (t->rhi empty); nothing where t keeps none */
void rd__tex_phases_aside(struct RdTexRec *t);
/* that upload could not be made: the state before in its place again */
void rd__tex_phases_undo(struct RdTexRec *t);
/* the graphics card refused the new texture: the same, and t gives its
   states up; true when t->rhi is there again to be rewritten */
bool rd__tex_phases_refused(struct RdTexRec *t);
/* t->rhi holds the content find was asked for; whole: every level was
   copied; scan: its alpha, NULL none */
void rd__tex_phases_made(struct RdTexRec *t, bool whole, const RdTexAlphaScan *scan);
/* t->rhi is about to be made again in another layout: every state goes but
   t->rhi, which the caller destroys */
void rd__tex_phases_relayout(struct RdTexRec *t);
/* t keeps states now */
bool rd__tex_phases_keeps(const struct RdTexRec *t);
/* t is destroyed: every state goes but t->rhi; retire: how */
void rd__tex_phases_free(struct RdTexRec *t, void (*retire)(RhiTexture));
/* the tests': off, every change is uploaded; the states kept now */
void rd__tex_phases_off(bool off);
uint32_t rd__tex_phases_kept(uint64_t *bytes);

#endif
