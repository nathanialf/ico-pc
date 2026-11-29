/* rhi_fold.h: the tests' fold of the command stream and of the bytes the
 * CPU wrote for the GPU (docs/port/RHI.md "The tests' command fold").
 *
 * Under the tests' ICO_RHI_FOLD=1 (read once, at the first rhi_init) the
 * forwarders of rhi_backend.c fold every recorded command into a 64-bit
 * FNV-1a with its arguments by value (a handle by its id; a description
 * field by field, so no padding byte is read), and every list's end folds
 * the bytes of each upload buffer its frame said it wrote
 * (rhi_buffer_note_written: the renderer's ring, its uniform blocks, VU
 * blocks, streams and lists) up to the highest byte said; an upload buffer
 * made under the word starts zeroed, so its unwritten bytes fold alike in
 * every run.  A pipeline is folded by whether it exists, not by its id (the
 * pipelines are made by worker threads in no fixed order): its caller folds
 * what names it (port/render rd__set_pipeline: its key), through
 * rhi_fold_words.  rhi_replay_tool --stats prints the two folds and their
 * counts; two runs of the same frame that record the same commands over
 * the same bytes print the same line.  Off (the default) each forwarder
 * reads one bool.  Counting only: nothing changes what is recorded.
 * Single-threaded use (the replay tool's tests): the fold is not locked. */
#ifndef ICO_RHI_FOLD_H
#define ICO_RHI_FOLD_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rhi.h"

extern bool g_rhiFoldOn;

/* reads ICO_RHI_FOLD once (rhi_init) */
void rhi_fold_setup(void);
/* a command: its operation and its words */
void rhi_fold_call(uint32_t op, const uint32_t *w, uint32_t n);
/* words its caller adds to the command stream (rd__set_pipeline's key) */
void rhi_fold_words(const uint32_t *w, uint32_t n);
/* an upload buffer's bytes written up to hi this frame */
void rhi_fold_written(RhiBuffer b, uint64_t hi);
/* a list ended: the written buffers' bytes folded through map (the
   backend's mapping), the notes cleared */
void rhi_fold_list_end(void *(*map)(RhiBuffer));

typedef struct RhiFoldSums {
    uint64_t cmdFold, cmdCalls;
    uint64_t byteFold, bytes;
} RhiFoldSums;

void rhi_fold_take(RhiFoldSums *out);

#endif /* ICO_RHI_FOLD_H */
