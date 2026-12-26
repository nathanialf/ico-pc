/* gl_swap_note.h: what the window's swaps waited for, in numbers.
 *
 * SDL_GL_SwapWindow may block for two different things: the GPU (the driver
 * keeps the pictures queued to a bound and waits for an earlier one's end) or
 * the window system (the compositor's word that it took the picture before,
 * with a swap interval).  The call's time alone does not tell them apart.
 * The frame slots' fences read without a wait before and after it do: a swap
 * begun with both pictures' submitted work finished waited for the window
 * system, or for the window's own blit: rhi_present draws it after the
 * picture's last fence, so no fence here tells those two apart; one that
 * began with an earlier picture unfinished and came back with it finished
 * waited for the GPU, or for a window system that waits for the GPU itself.
 *
 * Pure C, no OpenGL call and no clock (gl_cmd.c reads the fences).  One
 * thread. */
#ifndef PORT_RHI_GL_SWAP_NOTE_H
#define PORT_RHI_GL_SWAP_NOTE_H

#include <stddef.h>
#include <stdint.h>

/* a swap this long is one that waited; the fences are read again after it */
#define GL_SWAP_NOTE_NS 1000000ull

typedef struct GlSwapNote {
    uint32_t n, beforeRunning; /* the swaps; those begun with the picture before unfinished */
    uint32_t unknown;          /* a fence that could not be read, at the start */
    /* the swaps of GL_SWAP_NOTE_NS or more, their time and the longest */
    uint32_t waited;
    uint64_t waitedNs, worstNs;
    /* of them, by what the fences said: begun with both pictures finished;
       the picture before finished meanwhile; its own finished meanwhile (the
       picture before finished at the start); neither ended meanwhile */
    uint32_t idle, before, own, neither;
    uint64_t idleNs, beforeNs, ownNs, neitherNs;
} GlSwapNote;

/* a swap of ns: the picture before and this one, 1 finished, 0 not, -1 not
   known, at its start (0) and its return (1; read only for a long one) */
void gl_swap_note(GlSwapNote *t, uint64_t ns, int before0, int own0, int before1, int own1);

/* the 10 s line, 0 with no swap */
int gl_swap_note_text(const GlSwapNote *t, char *out, size_t size);

#endif
