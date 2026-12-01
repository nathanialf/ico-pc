/* rd_rc_paths.c: the rc paths' start-up states (rd_rc_paths.h). */
#include "rd_rc_paths.h"

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "rd_aa0_pairs.h"
#include "rd_aura_move.h"
#include "rd_fog_early.h"
#include "rd_fog_one.h"
#include "rd_mblur_local.h"
#include "rd_mblur_pass.h"
#include "rd_native.h"
#include "rd_soft_fold.h"
#include "rd_turn_all.h"

/* the self-tests' two ways of saying it (each header's comment): A is -1
   not run, 0 failed, 1 passed, 2 not applicable; B is 0 not run, 1 passed,
   2 failed or not run with a reason, 3 not applicable */
enum { RUN_NOT, RUN_FAILED, RUN_PASSED, RUN_NA };

static int norm_a(int v)
{
    return v == 0 ? RUN_FAILED : v == 1 ? RUN_PASSED : v == 2 ? RUN_NA : RUN_NOT;
}

static int norm_b(int v)
{
    return v == 1 ? RUN_PASSED : v == 2 ? RUN_FAILED : v == 3 ? RUN_NA : RUN_NOT;
}

typedef struct Path {
    const char *name;
    bool (*on)(void);
    int (*test)(const char **words);
    int styleB;
} Path;

static const Path k_paths[RD_RC_PATHS - 1] = {
    {"fog-fill", rd__fog_fill_on, rd__fog_fill_test_state, 1},
    {"fog-early", rd__fog_early_on, rd__fog_early_test_state, 0},
    {"mblur-pass", rd__mblur_pass_on, rd__mblur_pass_test_state, 0},
    {"mblur-local", rd__mblur_local_on, rd__mblur_local_test_state, 0},
    {"soft-fold", rd__soft_fold_on, rd__soft_fold_test_state, 1},
    {"aura-move", rd__aura_move_on, rd__aura_move_test_state, 0},
    {"aa0-pairs", rd__aa0_pairs_on, rd__aa0_pairs_test_state, 0},
    {"turn-all", rd__turn_all_on, rd__turn_all_test_state, 0},
};

int rd_rc_path(int i, char *name, size_t nameSize, char *state, size_t stateSize)
{
    if (i < 0 || i >= RD_RC_PATHS) {
        return -1;
    }
    if (i == RD_RC_PATHS - 1) {
        const int m = rd_native_draw_mode();
        snprintf(name, nameSize, "native-draw");
        snprintf(state, stateSize, "%s",
                 m == RD_NATIVE_DRAW_ON      ? (rd_native_draw_on() ? "on" : "off (not made)")
                 : m == RD_NATIVE_DRAW_COUNT ? "counting only"
                                             : "off");
        return 0;
    }
    {
        const Path *p = &k_paths[i];
        const char *words = NULL;
        const int raw = p->test(&words);
        const int run = p->styleB ? norm_b(raw) : norm_a(raw);
        const bool on = p->on();

        snprintf(name, nameSize, "%s", p->name);
        if (words == NULL) {
            words = "";
        }
        if (on) {
            snprintf(state, stateSize, "on");
        } else if (run == RUN_FAILED) {
            snprintf(state, stateSize, "failed: %s", words);
        } else if (run == RUN_NA) {
            snprintf(state, stateSize, "not applicable: %s", words);
        } else if (run == RUN_PASSED) {
            snprintf(state, stateSize, "off (its self-test passed: not asked here, or held off)");
        } else if (words[0] != '\0' && strcmp(words, "not run") != 0) {
            snprintf(state, stateSize, "off: %s", words);
        } else {
            snprintf(state, stateSize, "not run yet");
        }
    }
    return 0;
}
