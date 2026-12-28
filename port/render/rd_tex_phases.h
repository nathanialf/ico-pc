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
 * The bound: an eighth of the memory available without the states kept
 * (MemAvailable: Android, Linux), half of the video memory free without
 * them where the adapter says, half of the memory objects the device has
 * left, and two table sizes, RD_PHASES_ALL states in all and RD_PHASES_MAX
 * of one texture.  Asked for every RD_PHASES_ASK bytes kept and once a 10 s
 * block.  The start-up set's free-memory floor is not asked: it is there for
 * the drivers' pipeline compilers, and a Chromebook with 675 of 6580 MB
 * available sits under it all the time it plays.
 *
 * At the bound the states of textures not changed for RD_PHASES_IDLE
 * replays go first (another stage's), the ones changed longest ago before
 * the others; then no state is added: a texture keeps those it has and its
 * other contents are uploaded into one more texture.  When the bound falls
 * a quarter below what is kept, or the system says that memory is short
 * (every state goes at once), no state is added for a while: 10 s after the
 * first time, twice as long after each further one up to 640 s, at least 60 s
 * after a signal, and then only with a quarter more memory available than
 * at the signal.  So the states are dropped and made again a number of times
 * that grows with the logarithm of the time played, whatever the memory does.
 * Past RD_PHASES_MAX states a texture's content is taken for one without
 * end, and one the graphics card refused a texture for is not tried again:
 * both are uploaded at every change until they are loaded again.
 *
 * All but rd_tex_phases_block on the thread that has the textures (the
 * replay's, or the game's under the texture lock). */
#ifndef PORT_RENDER_RD_TEX_PHASES_H
#define PORT_RENDER_RD_TEX_PHASES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rd_tex.h"
#include "rhi.h"

/* The most states of one texture: a loop's end, not a memory limit.  The
   discs' longest round is 180 (15 palette entries, 12 steps of fade each) */
#define RD_PHASES_MAX 512u
/* The most states of all textures: a table's size (a quarter of
   RD_MAX_TEXTURES: the RHI's texture pools hold as many), not a memory
   limit.  The discs' largest stage has 460 */
#define RD_PHASES_ALL (RD_MAX_TEXTURES / 4u)
/* the bytes kept between two questions about the free memory */
#define RD_PHASES_ASK (4u << 20)
/* the replays without a change after which a texture's states make room */
#define RD_PHASES_IDLE 600u

struct RdTexRec;

/* The system's available memory in bytes, false where it does not say;
   the run's low-memory signals counted (window_pipe_finish.c).  NULL: not
   known, no signal */
typedef bool (*RdPhasesMemoryFn)(uint64_t *available);
typedef unsigned int (*RdPhasesSignalsFn)(void);
void rd_tex_phases_memory(RdPhasesMemoryFn memory, RdPhasesSignalsFn signals);
/* the same figure for the renderer's others (rd_sheet_pages.c) */
bool rd__tex_phases_available(uint64_t *available);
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
/* before the upload of a content not kept: t->rhi put aside as a state, and
   the caller makes a new one (t->rhi empty) or writes the one for contents
   not kept; nothing where t keeps none */
void rd__tex_phases_aside(struct RdTexRec *t);
/* that upload could not be made: the state before in its place again */
void rd__tex_phases_undo(struct RdTexRec *t);
/* the graphics card refused the new texture: the same, and t gives its
   states up; true when t->rhi is there again to be rewritten */
bool rd__tex_phases_refused(struct RdTexRec *t);
/* the usage bits of the texture the caller makes for t, and that it was
   made in ms */
uint32_t rd__tex_phases_usage(const struct RdTexRec *t);
void rd__tex_phases_created(const struct RdTexRec *t, double ms);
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
/* the tests': off, every change is uploaded; the most states of one texture
   and the idle replays (0: as built); the states kept now; the times the
   states kept were cut for memory */
void rd__tex_phases_off(bool off);
void rd__tex_phases_limits(uint32_t max, uint32_t idle);
uint32_t rd__tex_phases_cuts(void);
uint32_t rd__tex_phases_kept(uint64_t *bytes);

#endif
