/* rd_vu_native_arm.h: the native draw's arm (rd_native.h) for the replay's
 * VU draws: what rd_replay_vu.c doVuDraw arms for a command's draws and
 * vuDraw and vuNativeTake read, the arms of code 36's forms, and the index
 * list a VU draw takes (VuIdx).  Moved out of rd_replay_vu.c for its file
 * cap; the replay's thread only. */
#ifndef PORT_RENDER_RD_VU_NATIVE_ARM_H
#define PORT_RENDER_RD_VU_NATIVE_ARM_H

#include <stdbool.h>
#include <stdint.h>

#include "rd_internal.h"
#include "rd_native_share.h" /* RD_NATIVE_FORM_SHARE_NEW, the forms' counts */
#include "rd_vu_compact.h"
#include "shader_consts.h"

/* A VU draw's index list: the bound list (buf at off; id 0: not indexed),
 * the same values on the CPU (a mesh's RdMeshRec.index) or, cpu NULL, a
 * grid's shape (ICO_VU_INDEX(b * vpb + v, c) for v 2 .. vpb - 1 of each
 * batch b, doVuDraw; with RD_VU_GRID_SHARED in gridVpb the native draw's
 * shared values of the same corners, rd_vtx_pos.h rd_vtx_pos_grid_value) */
typedef struct VuIdx VuIdx;

/* gridVpb's top bit: the grid's shape holds shared values (rd_vtx_pos.h);
   the strip length is gridVpb without it */
#define RD_VU_GRID_SHARED 0x80000000u

struct VuIdx {
    RhiBuffer buf;
    uint64_t off;
    const uint32_t *cpu;
    uint32_t gridBatches, gridVpb;
    /* the index compaction's list (rd_vu_compact.h): buf the slot's record
       buffer, off its fourth plane's lists, the draw's first index the
       call's at; its values raised by the call's raise (NULL: the list as
       above) */
    const RdVuCmpCall *cmp;
    /* the shared vertices' list (rd_vu_share.h): plain the same draw's
       original list, which vuDraw takes where the shared one may not be
       drawn (NULL: this is no shared list); saved the vertex invocations
       its values save */
    const VuIdx *plain;
    uint32_t saved;
};

/* the native draw (rd_native.h) of the command doVuDraw draws: on for a
   world mesh command's draws (off for every other command, not counted),
   the command's verdict (-1 taken, else RD_NATIVE_NO_*), its list (the
   mesh's shared list or its list), the invocations the shared list's
   values save, whether the draw is a code 36 batch drawn once (joined), the
   mesh's name for the bisect's line, its vertex shader (RD_VS_VU_NATIVE, or
   _MARKS for the marks form: rd_native.h RD_NATIVE_FORM_MARKS); cut: a draw
   of the exact cut form (RD_NATIVE_FORM_CUT: code 36's cut or kick draw,
   the fused pair's kick taken too); uncut: a code 36 command proved uncut
   (RD_NATIVE_FORM_UNCUT: every corner at its GS position) */
typedef struct RdVun {
    bool on, joined, lit, cut, uncut;
    /* shareNew: the draw takes the shared list's skinned or later form
       (rd_native_share.h; counted at the draw) */
    bool shareNew;
    /* fusedOk: ICO_VU_FUSED taken; only: drawn only if taken (taken) */
    bool fusedOk, only, taken;
    /* code 36's form of the draw (RD_NATIVE_C36_*: proved uncut, once
       within the gate, twice in the exact cut form; 0 another code) */
    uint8_t c36;
    /* left: the command was left out of the pre-pass (a refusal now is
       late); mesh: its mesh record (the late bit), NULL for a grid */
    bool left;
    RdMeshRec *rec;
    uint8_t vs, kind; /* kind: RD_NATIVE_KIND_* */
    int why;
    VuIdx ix;
    uint32_t saved;
    const char *mesh;
    uint32_t cmdOff; /* the command's payload offset (rd_native.h rd__native_fault) */
} RdVun;

extern RdVun g_rdVun;
/* a grid's draw refused late (no mesh record to mark): every grid stays in
   the pre-pass from then on */
extern bool g_rdVunGridLate;

/* the mesh programs the native draw takes: normal_c, normal_l's entries,
   cluster's and the grids'; a command it asks for (a mesh command of
   normal_c or normal_l, a skinned one of cluster, a grid); its kind
   (RD_NATIVE_KIND_*); the native vertex shader of a program's form (the
   marks form or not) */
bool rd__vun_prog(uint8_t prog);
bool rd__vun_cmd(uint8_t type, uint8_t prog);
uint8_t rd__vun_kind(uint8_t prog);
uint8_t rd__vun_vs(uint8_t prog, bool marks);

/* the arm for one code 36 batch [firstIndex, end) of mesh m drawn once
   (counted under =count, refused by why where held): its shared list where
   it has one and the batch carries no later mark, else the marks form where
   the mesh has marks, else its list */
void rd__vun_batch(const RdMeshRec *m, uint32_t b, uint32_t firstIndex, uint32_t end,
                   uint64_t indexOff, const VuIdx *mix);
/* the exact cut form's arm for a cut or kick draw */
void rd__vun_cut_arm(const VuIdx *mix, uint8_t prog);
/* code 36 drawn within the gate once (a command, or a batch of a split
   plan): the marks form on the mesh's own list, drawn only where the native
   path takes it (its VuCB carries both the cut and kick flags: each
   triangle by its own verdict, a kicked one at its GS position; second
   review L3) */
void rd__vun_once_arm(const VuIdx *mix, uint8_t prog);
/* the one fused draw's arm (rd_native.h RD_NATIVE_C36_FUSED); only: drawn
   only where the native path takes it */
void rd__vun_fused_arm(const VuIdx *mix, uint8_t prog, bool only);
/* batch b of mesh id m without a clip flag this picture under vcb's VU
   memory 20..23 (rd__native_scissor_proof over the culler's per-batch box) */
bool rd__vun_batch_uncut(uint32_t id, const RdMeshRec *m, uint32_t b, const IcoVuCB *vcb);
/* the arm of a run of uncut batches b0 .. b1 - 1 over [firstIndex, end):
   drawn once at the GS positions, the shared list where it has one */
void rd__vun_uncut_arm(const RdMeshRec *m, uint32_t b0, uint32_t b1, uint32_t firstIndex,
                       uint32_t end, uint64_t indexOff, const VuIdx *mix, uint8_t prog);
/* the tests' ICO_RD_NATIVE_TWICE=1 (read once): the one fused draw refused
   on every exact cut form command ("forced" among its verdicts), so the
   two-draw form and its uncut runs draw (rd_native_ab's twice runs, second
   review M4); no player setting, no config key */
bool rd__vun_twice_forced(void);
/* the tests' ICO_RD_NATIVE_SPLIT_EXACT=1 (read once): code 36 of a split
   plan drawn a batch at a time (the reference's pass order exactly) instead
   of joined (pass A over the joined batches, then pass B: looks the same,
   rd_native.h RD_NATIVE_SPLIT_*), the owner's other choice one switch away;
   no player setting, no config key */
bool rd__vun_split_exact(void);

#endif
