/* rd_sheet_add_int.h: the additive sheets unit's state, shared by
 * rd_sheet_add.c (the scan, the plan, the take) and rd_sheet_add_check.c
 * (the start-up self-test).  Not for other units: rd_sheet_add.h is the
 * interface. */
#ifndef PORT_RENDER_RD_SHEET_ADD_INT_H
#define PORT_RENDER_RD_SHEET_ADD_INT_H

#include "rd_alpha_drop.h"
#include "rd_sheet_add.h"

enum { SADD_OFF = 0, SADD_HELD, SADD_ON };

/* why a candidate was drawn: the alpha proof's (rd_alpha_drop.h
   RD_ADROP_WHY_*, 1 .. RD_ADROP_WHY_COUNT - 1), then the plan's */
enum {
    SADD_WHY_DEPTH = RD_ADROP_WHY_COUNT,
    SADD_WHY_TEXTURE,
    SADD_WHY_VERTEX,
    SADD_WHY_BUDGET,
    SADD_WHY_MOVED,
    SADD_WHY_ROUND,
    SADD_WHY_FULL,
    SADD_WHY_ZERO, /* a FIX 0 mesh: the zero cut's while it is on (drawn in its bench row) */
    SADD_WHY_COUNT
};

#define SADD_TEX_MEMO 64

typedef struct SaddCand {
    uint32_t ord;
    const RdCmd *cmd;
    RdStateBlock st;
    const RdMeshRec *mesh;
    uint64_t serial;
    RdSaddPick pick;
    uint8_t verdict, taken;
} SaddCand;

typedef struct RdSaddState {
    int env, state, force, test, round;
    bool forced, testing, holding;
    char why[1000];
    /* the replay's candidates and plan */
    uint32_t n, open0, scanReplay, nTex, largest;
    bool valid, full, planned;
    SaddCand c[RD_SADD_MAX];
    RdSaddPick pick[RD_SADD_MAX];
    uint32_t pickOf[RD_SADD_MAX];
    uint8_t chosen[RD_SADD_MAX];
    uint8_t acc[RD_SADD_GRID * RD_SADD_GRID];

    struct {
        uint32_t id;
        int32_t max;
    } tex[SADD_TEX_MEMO];

    /* the run's counts; the self-test's */
    uint64_t taken, exact, kept[SADD_WHY_COUNT];
    uint64_t selfTaken, selfExact;
    uint32_t pictureAt;
} RdSaddState;

typedef struct RdSaddBlk {
    uint64_t taken, exact, pictures, kept[SADD_WHY_COUNT];
    uint32_t largest;
} RdSaddBlk;

extern RdSaddState g_rdSadd;
extern RdSaddBlk g_rdSaddBlk;

const char *rd__sadd_why_text(int why);
void rd__sadd_state_line(void);

#endif
