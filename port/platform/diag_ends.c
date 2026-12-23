/* port/platform/diag_ends.c: the starts in a row that ended while preparing
   the graphics or lost the graphics device (diag_ends.h). */
#include "diag_ends.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "diag_host.h"
#include "gpu_hang.h"
#include "host_fs.h"
#include "startup_retry.h"

char diag_ends_path[1024 + 16];
int diag_prev_background;
int diag_saw_vu_pre;

/* the counts by kind (ICO_DIAG_END_*), 0 when none or unreadable; an
   older version's "vu_ext <n>" (the retired extended VU kind) is dropped */
static void ends_read(unsigned int n[ACT_END_SLOTS])
{
    char line[64];
    FILE *f;
    memset(n, 0, sizeof(unsigned int) * ACT_END_SLOTS);
    if (diag_ends_path[0] == '\0' || (f = ico_fopen(diag_ends_path, "rb")) == NULL) {
        return;
    }
    while (fgets(line, sizeof line, f) != NULL) {
        unsigned int v;
        if (sscanf(line, "pipelines %u", &v) == 1) {
            n[ICO_DIAG_END_PIPELINES] = v > 9 ? 9 : v;
        } else if (sscanf(line, "vu_pre %u", &v) == 1) {
            n[ICO_DIAG_END_VU_PRE] = v > 9 ? 9 : v;
        } else if (sscanf(line, "loss_chain %u", &v) == 1) {
            n[ACT_END_LOSS_CHAIN] = v > 9 ? 9 : v;
        } else if (sscanf(line, "loss_row %u", &v) == 1) {
            n[ACT_END_LOSS_ROW] = v > 9 ? 9 : v;
        } else if (sscanf(line, "loss_robust %u", &v) == 1) {
            n[ACT_END_ROBUST_ONCE] = v != 0;
        } else if (sscanf(line, "loss %u", &v) == 1) {
            n[ICO_DIAG_END_LOSS] = v > 9 ? 9 : v;
        }
    }
    fclose(f);
}

/* the counts written (all 0: the file deleted); a write that fails is
   logged once a run */
static void ends_write(const unsigned int n[ACT_END_SLOTS])
{
    static int logged;
    FILE *f;
    int ok;
    if (diag_ends_path[0] == '\0') {
        return;
    }
    if (n[0] == 0 && n[1] == 0 && n[2] == 0 && n[3] == 0 && n[4] == 0 && n[5] == 0) {
        (void)ico_remove(diag_ends_path);
        return;
    }
    f = ico_fopen(diag_ends_path, "wb");
    /* loss_chain and loss_row only when set (a file an older version reads
       the same) */
    ok = f != NULL &&
         fprintf(f, "pipelines %u\nvu_pre %u\nloss %u\nloss_robust %u\n", n[ICO_DIAG_END_PIPELINES],
                 n[ICO_DIAG_END_VU_PRE], n[ICO_DIAG_END_LOSS], n[ACT_END_ROBUST_ONCE]) > 0 &&
         (n[ACT_END_LOSS_CHAIN] == 0 || fprintf(f, "loss_chain %u\n", n[ACT_END_LOSS_CHAIN]) > 0) &&
         (n[ACT_END_LOSS_ROW] == 0 || fprintf(f, "loss_row %u\n", n[ACT_END_LOSS_ROW]) > 0);
    if (f != NULL && fclose(f) != 0) {
        ok = 0;
    }
    if (!ok && !logged) {
        logged = 1;
        ico_diag_log("ico_pc: the count of starts that ended while preparing the graphics could "
                     "not be written to %s (pipelines %u, vertex pre-pass %u, device losses %u)",
                     diag_ends_path, n[ICO_DIAG_END_PIPELINES], n[ICO_DIAG_END_VU_PRE],
                     n[ICO_DIAG_END_LOSS]);
    }
}

/* one kind's count set to 0 in the file (its setting was written, or the
   device table already rules it) */
void diag_ends_clear_kind(int kind)
{
    unsigned int n[ACT_END_SLOTS];
    ends_read(n);
    if (n[kind] != 0) {
        n[kind] = 0;
        ends_write(n);
    }
}

/* one slot set to v in the file */
void diag_ends_set_slot(int slot, unsigned int v)
{
    unsigned int n[ACT_END_SLOTS];
    ends_read(n);
    if (n[slot] != v) {
        n[slot] = v;
        ends_write(n);
    }
}

/* Whether a note names a pipeline being made: one ("creating pipeline
   ..."), a batch of the start-up set ("creating pipelines ...") or the set
   between two ("creating the start-up pipelines") */
int diag_note_is_pipelines(const char *note)
{
    return note != NULL && (strncmp(note, "creating pipeline", 17) == 0 ||
                            strncmp(note, "creating the start-up pipelines", 31) == 0);
}

static void first_draw_skip(const char *name)
{
#ifdef _WIN32
    _putenv_s("ICO_GL_FIRST_DRAW_SKIP", name);
#else
    if (name[0] != '\0') {
        setenv("ICO_GL_FIRST_DRAW_SKIP", name, 1);
    } else {
        unsetenv("ICO_GL_FIRST_DRAW_SKIP");
    }
#endif
}

void diag_first_draw_count_prev(const char *path, const char *version, const char *prev)
{
    static const char mark[] = ICO_FIRST_DRAW_NOTE ICO_FIRST_DRAW_PAIR;
    char line[256], name[128] = "", now[128] = "";
    unsigned n = 0;
    int mine = 0;
    first_draw_skip("");
    if (path[0] == '\0') {
        return;
    }
    FILE *f = ico_fopen(path, "rb");
    if (f != NULL) {
        for (int i = 0; i < 3 && fgets(line, sizeof line, f) != NULL; i++) {
            line[strcspn(line, "\r\n")] = '\0';
            if (i == 0) {
                mine = strncmp(line, version, sizeof line - 1) == 0;
            } else if (i == 1) {
                n = (unsigned)strtoul(line, NULL, 10);
            } else {
                snprintf(name, sizeof name, "%.*s", (int)sizeof name - 1, line);
            }
        }
        fclose(f);
    }
    if (!mine || name[0] == '\0') {
        n = 0;
    }
    if (strncmp(prev, mark, sizeof mark - 1) == 0) {
        snprintf(now, sizeof now, "%.*s", (int)sizeof now - 1, prev + sizeof mark - 1);
        n = n > 0 && strcmp(now, name) == 0 ? (n < 9 ? n + 1 : 9) : 1;
        snprintf(name, sizeof name, "%s", now);
        ico_diag_log("ico_pc: starts in a row that ended inside the first draw of the pipeline "
                     "%s: %u",
                     name, n);
    } else if (n < DIAG_FIRST_DRAW_MAX) {
        if (f != NULL) {
            (void)ico_remove(path);
        }
        return;
    }
    if (now[0] != '\0') {
        f = ico_fopen(path, "wb");
        if (f == NULL || fprintf(f, "%s\n%u\n%s\n", version, n, name) < 0) {
            ico_diag_log("ico_pc: that count could not be written to %s", path);
        }
        if (f != NULL) {
            fclose(f);
        }
    }
    if (n >= DIAG_FIRST_DRAW_MAX) {
        first_draw_skip(name);
        ico_diag_log("ico_pc: the pipeline %s is not drawn with when it is made on this version: "
                     "the driver compiles it at its first use, which can stand still in play",
                     name);
    }
}

/* the count the previous run's end reached, by kind (0: that kind's end
   was not counted), set once by ico_diag_startup_activity_begin */
unsigned int diag_end_n[ACT_END_KINDS];

static const char *end_kind_name(int kind)
{
    return kind == ICO_DIAG_END_VU_PRE ? "the vertex pre-pass" : "the pipelines";
}

/* ico_diag_startup_activity_begin: the previous run's end into the counts
   (its note prev, read whatever its version). An end of a kind in the
   foreground counts one more; the second in a row is due, and the count
   stays until ico_diag_startup_end_persist writes the setting (or finds
   the device table rules it) and sets it to 0, so a start that fails
   before the device is made leaves it for the next end. An end of a kind
   in the background breaks the row of that kind. Any other note (the run ended outside a creation)
   breaks the row of ends while making the pipelines; the row of ends
   inside the vertex pre-pass stays across the runs that build none of its
   pipelines (the run without it its first end gives), and is cleared by a
   run that built one and finished (diag_ends_clean). A restart after a crash
   report counts nothing: its own step decides. The losses are
   diag_loss_count_prev's. */
void diag_ends_count_prev(const char *prev, int relaunched)
{
    unsigned int n[ACT_END_SLOTS], was[ACT_END_SLOTS];
    int kind = -1;
    diag_end_n[ICO_DIAG_END_PIPELINES] = diag_end_n[ICO_DIAG_END_VU_PRE] = 0;
    if (relaunched || diag_ends_path[0] == '\0' || prev[0] == '\0') {
        return;
    }
    /* a pipeline of the vertex pre-pass or the record path first (the
       next start draws without them), then any other; the skin check's
       start-up probe is neither (the next start runs without the check,
       window_host.c): it breaks the row */
    if (startup_retry_note_has_skin_probe(prev)) {
        kind = -1;
    } else if (startup_retry_note_has_vu_pre(prev)) {
        kind = ICO_DIAG_END_VU_PRE;
    } else if (diag_note_is_pipelines(prev)) {
        kind = ICO_DIAG_END_PIPELINES;
    }
    ends_read(n);
    memcpy(was, n, sizeof was);
    if (kind < 0) {
        n[ICO_DIAG_END_PIPELINES] = 0;
    } else if (diag_prev_background) {
        n[kind] = 0;
    } else {
        n[kind]++;
        diag_end_n[kind] = n[kind];
        ico_diag_log("ico_pc: starts in a row that ended while preparing the graphics (%s): %u",
                     end_kind_name(kind), n[kind]);
    }
    if (memcmp(n, was, sizeof was) != 0) {
        ends_write(n);
    }
}

int ico_diag_startup_end_count(int kind)
{
    if (kind < 0 || kind >= ACT_END_KINDS) {
        return 0;
    }
    return diag_end_n[kind] > 2 ? 2 : (int)diag_end_n[kind];
}

/* a clean end of this run (the start-up set finished, a lazy run's normal
   exit): the row of ends while making the pipelines is broken, and the row
   of ends inside the vertex pre-pass's when this run built one of its */
void diag_ends_clean(void)
{
    unsigned int n[ACT_END_SLOTS];
    ends_read(n);
    if (n[ICO_DIAG_END_PIPELINES] != 0 || (diag_saw_vu_pre && n[ICO_DIAG_END_VU_PRE] != 0)) {
        n[ICO_DIAG_END_PIPELINES] = 0;
        if (diag_saw_vu_pre) {
            n[ICO_DIAG_END_VU_PRE] = 0;
        }
        ends_write(n);
    }
}

/* The loss ladder (port/rhi/rhi_tile_rule.h, issues 179 and 211): the lost
   starts in a row before this one, on every device, whatever robust access
   is (a hand-set gpu_robust no longer clears the row,
   ico_diag_startup_end_persist): Android's and a fresh start's from the
   loss slot, a run of the desktop's loss order (relaunched) from the chain
   slot.  Handed to the graphics backend as ICO_LOSS_ROW (unset when 0):
   after one, the v0.11.2 barrier scopes, after two the single submission
   wait too; the backend's lines say which ran.  Nothing is written to the settings. */
unsigned int diag_loss_row;

/* the ladder line's words for a phone (Android, iOS: every GPU there is a
   tile-based phone GPU to rhi_tile_rule.h); ICO_TEST_LADDER_PHONE gives
   them to diag_test on a desktop */
static int ladder_phone(void)
{
#if defined(__ANDROID__) || defined(ICO_IOS)
    return 1;
#else
    const char *t = getenv("ICO_TEST_LADDER_PHONE");
    return t != NULL && t[0] == '1';
#endif
}

static void loss_ladder_export(int relaunched)
{
    char v[16];
    if (diag_loss_row == 0) {
#ifdef _WIN32
        _putenv_s("ICO_LOSS_ROW", "");
#else
        unsetenv("ICO_LOSS_ROW");
#endif
        return;
    }
    snprintf(v, sizeof v, "%u", diag_loss_row);
#ifdef _WIN32
    _putenv_s("ICO_LOSS_ROW", v);
#else
    setenv("ICO_LOSS_ROW", v, 1);
#endif
    if (ladder_phone()) {
        /* a tile-based phone GPU (rhi_tile_rule.h): its scopes and wait are
           the wide and single ones already, the rung is the pre-pass */
        ico_diag_log("ico_pc: loss ladder: %u start%s in a row lost the graphics device before "
                     "this one: on Vulkan every attempt is off this start%s (a tile-based phone "
                     "GPU; the backend's VU pre-pass line says what ran; OpenGL ES changes "
                     "nothing); nothing is written to the settings",
                     diag_loss_row, diag_loss_row == 1 ? "" : "s",
                     diag_loss_row >= 2 ? ", the VU pre-pass too" : ", the VU pre-pass kept");
        return;
    }
    ico_diag_log("ico_pc: loss ladder: %u start%s in a row lost the graphics device before this "
                 "one%s: on Vulkan this start runs the wide barrier scopes%s (the graphics "
                 "backend's barriers%s line says what ran; Direct3D and OpenGL change nothing); "
                 "nothing is written to the settings",
                 diag_loss_row, diag_loss_row == 1 ? "" : "s",
                 relaunched ? " (this game's restarts after a loss)" : "",
                 diag_loss_row >= 2 ? " and the single submission wait" : "",
                 diag_loss_row >= 2 ? " and submission wait" : "");
}

unsigned int ico_diag_startup_loss_row(void)
{
    return diag_loss_row;
}

/* ico_diag_startup_activity_begin: the previous run's device loss
   (prev_loss: its file's loss line) into the row of starts that lost it.
   A loss counts one more, whatever the version or the note; a start
   without one breaks the row, except the start that ran with robust access
   on because of the row (its mark, ACT_END_ROBUST_ONCE, set by
   ico_diag_startup_end_persist), which leaves it: the start after that
   one, with robust access off again, losing the device is the second in a
   row. A restart after a crash report or a loss (relaunched: the desktop's
   loss order took its own step) counts nothing. */
void diag_loss_count_prev(int prev_loss, int relaunched)
{
    unsigned int n[ACT_END_SLOTS], was[ACT_END_SLOTS];
    diag_end_n[ICO_DIAG_END_LOSS] = 0;
    diag_loss_row = 0;
    if (diag_ends_path[0] == '\0') {
        loss_ladder_export(relaunched);
        return;
    }
    ends_read(n);
    memcpy(was, n, sizeof was);
    if (relaunched) {
        /* the desktop's loss order: the chain of its restarts (the loss
           slot is a fresh start's, as before) */
        n[ACT_END_LOSS_CHAIN] =
            prev_loss ? (n[ACT_END_LOSS_CHAIN] < 9 ? n[ACT_END_LOSS_CHAIN] + 1 : 9) : 0;
        /* the row: the fresh start's own row (the losses before it) and the
           chain's losses since */
        diag_loss_row = n[ACT_END_LOSS_CHAIN] == 0 ? 0u
                        : n[ACT_END_LOSS_ROW] + n[ACT_END_LOSS_CHAIN] > 9u
                            ? 9u
                            : n[ACT_END_LOSS_ROW] + n[ACT_END_LOSS_CHAIN];
        if (memcmp(n, was, sizeof was) != 0) {
            ends_write(n);
        }
        loss_ladder_export(relaunched);
        return;
    }
    /* the ladder's row (its own slot: the loss slot is the robust step's
       count, kept across a start that ran robust without a loss, which is
       no row): a loss after a restart chain of the desktop's loss order
       counts the chain's losses too (1 + chain), so the ladder does not fall
       back to its first rung when the loss order runs out */
    const unsigned int chain = n[ACT_END_LOSS_CHAIN];
    n[ACT_END_LOSS_CHAIN] = 0;
    unsigned int row = 0;
    if (prev_loss) {
        const unsigned int sum = n[ACT_END_LOSS_ROW] + 1u + chain;
        row = sum > 9u ? 9u : sum;
        n[ICO_DIAG_END_LOSS]++;
        diag_end_n[ICO_DIAG_END_LOSS] = n[ICO_DIAG_END_LOSS];
        if (row != n[ICO_DIAG_END_LOSS]) {
            ico_diag_log("ico_pc: starts in a row that lost the graphics device: %u (%u counted "
                         "for robust access)",
                         row, n[ICO_DIAG_END_LOSS]);
        } else {
            ico_diag_log("ico_pc: starts in a row that lost the graphics device: %u", row);
        }
    } else if (!n[ACT_END_ROBUST_ONCE]) {
        n[ICO_DIAG_END_LOSS] = 0;
    }
    n[ACT_END_LOSS_ROW] = row;
    n[ACT_END_ROBUST_ONCE] = 0;
    if (memcmp(n, was, sizeof was) != 0) {
        ends_write(n);
    }
    /* the ladder: the losses in a row before this start (a start that ran
       robust because of the row and did not lose it ends the ladder's row,
       and is not a loss: 0 here) */
    diag_loss_row = row;
    loss_ladder_export(relaunched);
}
