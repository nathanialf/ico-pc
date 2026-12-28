/* rd_tex_need.h: a changed texture is uploaded when a draw needs it
 * (docs/port/RENDER.md, "Changed, but not drawn").
 *
 * The game binds the texture of a draw whether or not the draw is kept: one
 * the draw filter leaves out (photo mode, the model viewer) and one the
 * visibility test drops still name theirs, and a texture whose palette goes
 * round then changed, and was uploaded, for every picture without a texel of
 * it drawn.  Here a replay looks, before its ring is sized, which textures
 * the draws it will make sample (the texture in force at each command that
 * draws, texturing on, and the overlay's), and a changed one that is not
 * among them keeps its change: it stays dirty, takes no ring bytes and no
 * upload, and is looked at again at every replay.  The replay that draws it
 * uploads the texels of that moment, before its first pass, where every
 * upload goes: no draw ever samples a texture that waits.
 *
 * Which textures: those the device holds already and the texture cache has
 * rewritten in place (rd_tex.c rdtex__job_finish: the palette scrolls), and
 * the baked pages of menu text whose ink a change of language alters
 * (rd_set_texture_sheet_style).  A texture's first upload keeps its place, so
 * an area's textures still go up with its first picture and not one by one as
 * the camera turns.  A text page's new strips, films and a texture pack's
 * pictures are not among them.
 *
 * One that no draw of the recorded frame names either is not decoded: the
 * store keeps its job with a copy of the bytes (RdTexRec.late), a later store
 * replaces it, and it runs in the replay whose frame names the texture,
 * before the paused scene's hold and the visibility test read it.  One that
 * is named and only dropped by the visibility test is decoded at each change,
 * for that test reads its alpha.
 *
 * A replay of part of a frame (a picture shown again, the paused scene held)
 * leaves lists out, so it never begins a wait: a texture waits from a replay
 * of the whole frame on.
 *
 * What it costs: the frame's close marks the texture of each draw in the walk
 * it makes anyway, so a changed texture no draw names is told from the mark
 * alone; for one that is named, the walk that sizes the ring looks at the
 * commands left after the visibility test.  No walk of its own, and where
 * every changed texture waits the texture table is not walked either.
 *
 * A picture made outside a replay (a film's, a self-test's) uploads every
 * changed texture, as it always has.
 *
 * On the thread that has the textures but rd__tex_need_mark, _marked and
 * _marks (the recorder's) and rd_tex_need_block. */
#ifndef PORT_RENDER_RD_TEX_NEED_H
#define PORT_RENDER_RD_TEX_NEED_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

struct RdCmd;
struct RdFrame;
struct RdTexRec;

/* the 10 s block's line, "" (0) when no change was left (any thread) */
int rd_tex_need_block(char *out, size_t size);

/* a draw of the frame of this number samples the texture (its close) */
void rd__tex_need_mark(uint32_t id, uint32_t frame);
/* that close made n marks (draws in a row with one texture make one); the
   marks since the start, the recorder's thread alone (the tests') */
void rd__tex_need_marked(uint32_t n);
uint32_t rd__tex_need_marks(void);
/* a replay's start, before anything reads a texture: the decodes kept back
   of the textures f names are run */
void rd__tex_need_named(const struct RdFrame *f);
/* after the overlay's collect: asked the frame as given, f as it will be
   drawn, whole: every list of asked is replayed.  True: rd__tex_need_cmd wants
   each command f draws, in order; then rd__tex_need_end, before the textures
   are counted into the ring */
bool rd__tex_need_begin(const struct RdFrame *asked, const struct RdFrame *f, bool whole);
void rd__tex_need_cmd(const struct RdCmd *c);
void rd__tex_need_end(void);
/* t's change waits, and this replay does not upload it; every changed texture
   does */
bool rd__tex_need_waits(const struct RdTexRec *t);
bool rd__tex_need_all_wait(void);
/* a dirty texture that is not waiting for a draw */
bool rd__tex_need_uploads_owed(void);
/* the cache gave t other texels, or a decode of them kept back; or a baked
   page of menu text got another ink */
void rd__tex_need_changed(struct RdTexRec *t);
/* t is destroyed; every texture is */
void rd__tex_need_gone(const struct RdTexRec *t);
void rd__tex_need_reset(void);
/* a picture outside a replay is about to size its ring: nothing waits */
void rd__tex_need_all(void);
/* a draw is about to sample t: said once if it waits (it never should), and
   from then on nothing is kept waiting */
void rd__tex_need_sampled(const struct RdTexRec *t);
/* the tests': off, every change is uploaded at once; the draws that sampled
   a texture that waited; the replays that looked at the commands */
void rd__tex_need_off(bool off);
uint32_t rd__tex_need_missed(void);
uint32_t rd__tex_need_looks(void);

#endif
