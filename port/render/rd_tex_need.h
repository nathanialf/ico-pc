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
 * rewritten in place (rd_tex.c rdtex__job_finish: the palette scrolls).  A
 * texture's first upload keeps its place, so an area's textures still go up
 * with its first picture and not one by one as the camera turns.  Text
 * pages, films and a texture pack's pictures are not among them.
 *
 * One that no draw of the recorded frame names either is not decoded: the
 * store keeps its job with a copy of the bytes (RdTexRec.late), a later store
 * replaces it, and it runs in the replay whose frame names the texture,
 * before the paused scene's hold and the visibility test read it.  One that
 * is named and only dropped by the visibility test is decoded at each change,
 * for that test reads its alpha.
 *
 * A replay of part of a frame (a picture shown again, the paused scene held)
 * names no texture of the lists it leaves out, so it never begins a wait: a
 * texture waits from a replay of the whole frame on.
 *
 * On the thread that has the textures but rd_tex_need_block. */
#ifndef PORT_RENDER_RD_TEX_NEED_H
#define PORT_RENDER_RD_TEX_NEED_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

struct RdFrame;
struct RdTexRec;

/* the 10 s block's line, "" (0) when no change was left (any thread) */
int rd_tex_need_block(char *out, size_t size);

/* a replay's start, before anything reads a texture: the decodes kept back
   of the textures f names are run */
void rd__tex_need_named(const struct RdFrame *f);
/* after the overlay's collect, before the ring is sized: asked the frame as
   given, f as it will be drawn, whole: every list of asked is replayed */
void rd__tex_need(const struct RdFrame *asked, const struct RdFrame *f, int keep, bool whole);
/* t's change waits, and this replay does not upload it */
bool rd__tex_need_waits(const struct RdTexRec *t);
/* a dirty texture that is not waiting for a draw */
bool rd__tex_need_uploads_owed(void);
/* t, dirty, has got other texels: the change before was never uploaded */
void rd__tex_need_passed(struct RdTexRec *t);
/* t's decode kept back was replaced before it ran */
void rd__tex_need_undecoded(struct RdTexRec *t);
/* a draw is about to sample t: said once if it waits (it never should), and
   from then on nothing is kept waiting */
void rd__tex_need_sampled(const struct RdTexRec *t);
/* the tests': off, every change is uploaded at once; the draws that sampled
   a texture that waited; the changes left without an upload since the start */
void rd__tex_need_off(bool off);
uint32_t rd__tex_need_missed(void);
uint32_t rd__tex_need_left(void);

#endif
