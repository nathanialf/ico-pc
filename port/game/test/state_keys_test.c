/* state_keys_test.c: the Load state shortcut's way back (../state_keys.h)
 * and the moment it goes back to (../state_kept.inc, the code state_host.c
 * includes) over a game of the test's, a few bytes, a room, a pause flag.
 *
 * The rules: a press loads; pressed again while the game has not gone on
 * from the load it goes back, however long the pause lasts; once the game
 * went on (or the room changed) it loads again, however soon; a bounce does
 * neither; a load from a checkpoint has its ten seconds of the new room.
 * The moment: every byte comes back, the pause picture with it; from the
 * title nothing is kept, a page's load keeps nothing and lets an older
 * moment go, no memory leaves the load to go on without one, and nothing is
 * left in the folder.  The moment is the load's own backup, handed over, so a
 * load has no copy to make for it; a device with too little available keeps
 * none.  What a notice may say of the press (ico_state_way_back) at each poll
 * of a checkpoint load.
 *
 * And by their text, state_host.c's load (it makes its backup, hands it to
 * the moment before it changes anything and keeps it once it is done), its
 * Quick save's order, its low-memory signal, and main_host.c's word to the
 * notice once a step.
 * CPU only. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "../../test/ico_check.h"
#include "host_config.h"
#include "host_fs.h"
#include "state.h"
#include "state_file.h"
#include "state_keys.h"
#include "state_rules.h"

/* ------------------------------------------------- what state_host.c has */

enum { SEC_GAME, SEC_SYMS, SEC_COUNT };

typedef struct Copy {
    void *p[SEC_COUNT];
    uint64_t n[SEC_COUNT];
} Copy;

enum { TITLE = 1 };

static unsigned char s_game[64];
static int stage_no;
static int s_paused, s_switch, s_no_memory;
static int s_copies;         /* copies of the game made */
static int s_disc;           /* the disc is busy: a load is refused */
static long s_avail_kb = -1; /* what the device has free (-1: unknown) */
static double s_ms = 5000.0;
static IcoStateHeader s_now;
static char s_dir[512];
static int s_frees;

#define ico_thread_now_ms() (s_ms)
#define ico_host_main_ticks() (7u)
#define ico_host_vsync_count() (7u)
#define ico_gs_play_frames() (7u)

const char *ico_state_dir(void)
{
    return s_dir;
}

static int device_memory(long *avail, long *total)
{
    *avail = s_avail_kb;
    *total = s_avail_kb < 0 ? -1 : 4096;
    return s_avail_kb < 0 ? -1 : 0;
}

#define ico_diag_device_memory device_memory

/* 3 MB as far as the device is asked, the size a copy says */
enum { SAID_BYTES = 3 << 20 };

static uint64_t live_bytes(void)
{
    return SAID_BYTES;
}

static int copy_rest(Copy *c)
{
    (void)c;
    return s_no_memory ? -1 : 0;
}

static int copy_live(Copy *c, const uint64_t *cap)
{
    (void)cap;
    s_copies++;
    memset(c, 0, sizeof *c);
    if (s_no_memory) {
        return -1;
    }
    c->p[SEC_GAME] = malloc(sizeof s_game);
    c->n[SEC_GAME] = SAID_BYTES;
    memcpy(c->p[SEC_GAME], s_game, sizeof s_game);
    return 0;
}

static void copy_free(Copy *c)
{
    s_frees += c->p[SEC_GAME] != NULL;
    for (int i = 0; i < SEC_COUNT; i++) {
        free(c->p[i]);
    }
    memset(c, 0, sizeof *c);
}

static const IcoStateHeader *now_header(void)
{
    return &s_now;
}

static void sample(IcoStateConds *c)
{
    memset(c, 0, sizeof *c);
    c->paused = s_paused;
    c->stage = stage_no;
    c->stage_title = TITLE;
    c->stage_switch = s_switch;
    c->available = 1;
    c->disc_idle = !s_disc;
}

/* state_shot.inc's three, on a pause picture that is a file or not */
static int s_from, s_none;

static void shot_from_slot(int slot)
{
    s_from = slot;
}

static void shot_none(const char *why)
{
    (void)why;
    s_none++;
}

static int shot_move(const char *to)
{
    char p[700];
    snprintf(p, sizeof p, "%s/pause.png", s_dir);
    return ico_rename_replace(p, to) == 0;
}

#include "../state_kept.inc"

/* ------------------------------------------------------------- the test's */

static int there(const char *name)
{
    char p[700];
    unsigned long long size;
    long long mtime;
    snprintf(p, sizeof p, "%s/%s", s_dir, name);
    return ico_path_kind(p, &size, &mtime) == 0;
}

static void picture(void)
{
    char p[700];
    snprintf(p, sizeof p, "%s/pause.png", s_dir);
    FILE *f = fopen(p, "wb");
    if (f != NULL) {
        fputs("x", f);
        fclose(f);
    }
}

/* perform_load's order: the backup, the moment noted, the memory replaced, the
   backup kept as the moment or freed, then the rest; a loaded state is on the
   pause menu */
static void load(int slot)
{
    Copy stage, backup;
    int keep, no_memory = s_no_memory;
    const int kept = slot == ICO_STATE_SLOT_KEPT;
    const IcoStateHeader h = s_kept.h;

    if (kept) {
        CHECK(kept_stage(&stage) == ICO_STATE_OK && stage.p[SEC_SYMS] != NULL,
              "every section is there");
    } else {
        kept_drop("another load");
    }
    s_no_memory = 0; /* the backup is the load's own need */
    (void)copy_live(&backup, NULL);
    s_no_memory = no_memory;
    keep = kept_before_load(&backup, kept);
    if (kept) {
        memcpy(s_game, stage.p[SEC_GAME], sizeof s_game);
        copy_free(&stage);
        stage_no = h.stage_no;
        s_paused = 0;
    } else {
        memset(s_game, 0x40 + slot, sizeof s_game);
        stage_no = 20 + slot;
        s_paused = 1;
    }
    kept_take(&backup, keep);
    copy_free(&backup);
    shot_after_load(slot);
    kept_after_load(kept);
}

/* a load that continues from a checkpoint: armed, then the game's own load
   begins (ckpt_done); from the shortcut */
static void loadCheckpoint(void)
{
    s_key_load = 1;
    kept_before_checkpoint();
    s_key_load = 0;
    if (s_kept.held) {
        kept_picture();
        ico_state_back_opened(&s_back, 1, 0, s_ms);
    }
}

/* the Load state shortcut, as perform_load_key */
static IcoStateKeyDoes key(void)
{
    const IcoStateKeyDoes d = ico_state_load_key_does(&s_back, s_kept.held, s_ms);
    if (d == ICO_STATE_KEY_LOADS) {
        s_key_load = 1;
        load(1);
        s_key_load = 0;
    } else if (d == ICO_STATE_KEY_GOES_BACK) {
        load(ICO_STATE_SLOT_KEPT);
    }
    return d;
}

static void after(double ms)
{
    s_ms += ms;
    kept_poll();
}

static void play(int stage)
{
    stage_no = stage;
    s_paused = 0;
    s_switch = 0;
    for (size_t i = 0; i < sizeof s_game; i++) {
        s_game[i] = (unsigned char)(i * 7 + (size_t)stage);
    }
    kept_poll();
    s_ms += 10000.0;
}

static void testMoment(void)
{
    unsigned char was[sizeof s_game];

    play(5);
    memcpy(was, s_game, sizeof was);
    CHECK(key() == ICO_STATE_KEY_LOADS && stage_no == 21 && s_from == 1, "the first press loads");
    CHECK(ico_state_way_back() == ICO_STATE_WAY_OPEN, "and keeps the moment");
    s_key_again = 0;
    CHECK(ico_state_way_back() == ICO_STATE_WAY_NONE && s_kept.held,
          "a face button cannot be pressed again on the menu: kept, not told");
    s_key_again = 1;
    after(100.0);
    CHECK(key() == ICO_STATE_KEY_NOTHING && stage_no == 21, "a bounce does nothing");
    after(300000.0);
    CHECK(ico_state_way_back() == ICO_STATE_WAY_OPEN, "still open after five minutes of pause");
    CHECK(key() == ICO_STATE_KEY_GOES_BACK && stage_no == 5 && memcmp(was, s_game, sizeof was) == 0,
          "pressed again: the moment, every byte");
    CHECK(s_none == 1 && ico_state_way_back() == ICO_STATE_WAY_NONE,
          "a moment in play has no pause picture");
    after(1000.0);
    CHECK(key() == ICO_STATE_KEY_LOADS && stage_no == 21, "and again: the slot");

    /* a retry: the game went on, a moment later the slot again */
    s_paused = 0;
    after(700.0);
    CHECK(!s_kept.held && !s_back.open, "the game went on: the moment is let go");
    memset(s_game, 1, sizeof s_game);
    CHECK(key() == ICO_STATE_KEY_LOADS && s_game[0] == 0x41, "a quick retry loads, one press");
    s_paused = 0;
    after(1000.0);
}

static void testPicture(void)
{
    play(6);
    s_paused = 1;
    picture();
    CHECK(key() == ICO_STATE_KEY_LOADS && there("undo.png") && !there("pause.png"),
          "loaded from the pause menu: its picture kept beside the moment");
    after(1000.0);
    s_from = 0;
    CHECK(key() == ICO_STATE_KEY_GOES_BACK && s_from == ICO_STATE_SLOT_KEPT,
          "and it comes back with it");
    kept_drop("the game closes");
    CHECK(!there("undo.png"), "nothing is left in the folder");
}

static void testNotKept(void)
{
    play(TITLE);
    CHECK(key() == ICO_STATE_KEY_LOADS && ico_state_way_back() == ICO_STATE_WAY_NONE,
          "from the title: none");
    after(1000.0);
    CHECK(key() == ICO_STATE_KEY_LOADS, "so the next press loads");

    play(7);
    s_no_memory = 1;
    CHECK(key() == ICO_STATE_KEY_LOADS && stage_no == 21 &&
              ico_state_way_back() == ICO_STATE_WAY_NONE,
          "no memory: the load goes on without a way back");
    s_no_memory = 0;

    play(8);
    (void)key();
    CHECK(ico_state_way_back() == ICO_STATE_WAY_OPEN, "kept");
    const int frees = s_frees;
    load(3); /* the Save states page's */
    CHECK(!s_kept.held && !s_back.open && s_frees == frees + 2,
          "a page's load lets it go, and its own backup");
    after(1000.0);
    CHECK(key() == ICO_STATE_KEY_LOADS && stage_no == 21, "the shortcut is slot 1's again");
    kept_drop("the test ends");
}

/* what the way back costs: no copy of its own, and nothing on a device that
   is short */
static void testMemory(void)
{
    play(9);
    s_copies = 0;
    (void)key();
    CHECK(s_copies == 1 && ico_state_way_back() == ICO_STATE_WAY_OPEN,
          "the load's one copy is the moment (%d)", s_copies);
    s_paused = 0;
    after(1000.0);

    /* twice the moment must stay free beside it: the next load's two copies */
    play(9);
    s_ms += 1000.0;
    s_avail_kb = 2 * (SAID_BYTES / 1024) - 1;
    CHECK(key() == ICO_STATE_KEY_LOADS && !s_kept.held, "a kilobyte short: nothing kept");
    play(9);
    s_avail_kb = 2 * (SAID_BYTES / 1024);
    CHECK(key() == ICO_STATE_KEY_LOADS && ico_state_way_back() == ICO_STATE_WAY_OPEN,
          "enough: kept");
    s_paused = 0;
    after(1000.0);
    /* a checkpoint's has the copy still to make */
    play(9);
    s_copies = 0;
    loadCheckpoint();
    CHECK(!s_kept.held && s_copies == 0, "a checkpoint's: not enough for the copy, none tried");
    s_avail_kb = 3 * (SAID_BYTES / 1024);
    loadCheckpoint();
    CHECK(s_kept.held && s_copies == 1, "enough: copied");
    s_avail_kb = -1;
    kept_drop("the test ends");
}

/* a checkpoint load from the pause menu: its picture waits beside the moment */
static void testCheckpointPicture(void)
{
    play(6);
    s_paused = 1;
    picture();
    loadCheckpoint();
    CHECK(there("undo.png") && !there("pause.png"), "the pause picture kept beside it");
    s_from = 0;
    after(1000.0);
    CHECK(key() == ICO_STATE_KEY_GOES_BACK && s_from == ICO_STATE_SLOT_KEPT,
          "and it comes back with it");
    kept_drop("the test ends");
}

/* what the notice may say, at each poll of a checkpoint load: the press goes
   back only once the new room stands and a load is not refused there, and for
   ten seconds from then */
static void testWay(void)
{
    play(6);
    s_paused = 1;
    loadCheckpoint();
    CHECK(ico_state_way_back() == ICO_STATE_WAY_COMING, "the old room: not yet");
    s_paused = 0;
    after(40.0);
    CHECK(ico_state_way_back() == ICO_STATE_WAY_COMING, "in play, before the change");
    s_switch = 1;
    after(6000.0);
    CHECK(ico_state_way_back() == ICO_STATE_WAY_COMING, "the change under way");
    s_switch = 0;
    s_disc = 1;
    stage_no = 12;
    after(3000.0);
    CHECK(ico_state_way_back() == ICO_STATE_WAY_COMING && s_back.stage == 0,
          "the room is there and the disc still busy: a press would be refused");
    s_disc = 0;
    after(20.0);
    CHECK(ico_state_way_back() == ICO_STATE_WAY_OPEN, "now it goes back");
    s_disc = 1;
    CHECK(ico_state_way_back() == ICO_STATE_WAY_COMING, "not while the disc is busy again");
    s_disc = 0;
    after(ICO_STATE_BACK_MS - 40.0);
    CHECK(ico_state_way_back() == ICO_STATE_WAY_OPEN, "ten seconds from there, all of them");
    after(60.0);
    CHECK(ico_state_way_back() == ICO_STATE_WAY_NONE && !s_kept.held, "then over");
    /* a load that comes back on the pause menu */
    play(6);
    (void)key();
    s_disc = 1;
    CHECK(ico_state_way_back() == ICO_STATE_WAY_COMING, "paused, the disc busy: not yet");
    s_disc = 0;
    CHECK(ico_state_way_back() == ICO_STATE_WAY_OPEN, "then open");
    kept_drop("the test ends");
}

/* a source file, without a Windows checkout's \r; to be freed */
static char *text(const char *path)
{
    FILE *f = fopen(path, "rb");
    char *t = (char *)calloc(1, 1u << 20);

    CHECK(f != NULL && t != NULL, "%s", path);
    if (t != NULL && f != NULL) {
        (void)!fread(t, 1, (1u << 20) - 1, f);
        for (char *q = t, *w = t; (*w = *q) != '\0'; q++) {
            w += *q != '\r';
        }
    }
    if (f != NULL) {
        fclose(f);
    }
    return t;
}

/* from where the function with this first line begins, the texts in this
   order, before its end */
static void inOrder(const char *t, const char *head, const char *const *want, size_t n)
{
    const char *p = strstr(t, head);
    const char *end = p != NULL ? strstr(p, "\n}\n") : NULL;

    CHECK(end != NULL, "%s: there", head + 1);
    for (size_t i = 0; end != NULL && i < n; i++) {
        const char *at = strstr(p, want[i]);

        CHECK(at != NULL && at < end, "%s: \"%s\" after the one before", head + 1, want[i]);
        if (at == NULL || at >= end) {
            break;
        }
        p = at + 1;
    }
}

/* the texts, each once, in this order */
static void testLoadText(void)
{
    static const char *const calls[] = {
        "kept_drop(\"another load\")",
        "backup.p[SEC_ARENA] = dup_bytes(",
        "keep = kept_before_load(&backup, kept);",
        "put_memory(&stage,",
        "ico_sched_state_restore(&img, &rel)",
        /* no render between the restored SPU2 and what the driver makes again */
        "gsb_HostSceneRelatch();\n#endif\n",
        ("(void)ico_audio_gain_loaded();\n    ico_sndn2_host_loaded();\n"
         "    ico_audio_unlock();\n    ico_audio_host_flush();"),
        "copy_free(&stage);\n    kept_take(&backup, keep);\n    copy_free(&backup);",
        "shot_after_load(slot);",
        "kept_after_load(kept);",
        "done(1, slot, ICO_STATE_OK, \"\");",
    };
    /* the shortcut's load is marked as its own, or no moment is kept */
    static const char *const keyed[] = {"case ICO_STATE_KEY_LOADS:", "s_key_load = 1;",
                                        "perform_load(slot);", "s_key_load = 0;"};
    /* the picture is aside, its place recorded, before the writer can move a
       file; back where it was when there is no writer */
    static const char *const saves[] = {
        "(void)ico_state_swap_recover(",
        "(void)ico_state_picture_orphan(ico_state_dir(), slot);",
        "ico_state_file_keep_old(s_save.keeps ? old : NULL);",
        "replaced_picture(slot, ICO_STATE_PICTURE_ASIDE);",
        "r = ico_state_file_write_with(",
        "replaced_picture(slot, ICO_STATE_PICTURE_BACK);",
        "s_save.slot = slot;",
        "shot_to_slot(slot, keep, ui_state_key_busy());",
    };
    /* a load waits for Quick save's picture; Quick save's own pause does not
       (what it does wait for names no picture but the last save's) */
    static const char *const loads[] = {
        "(req >> 8) - 1 == REQ_LOAD_KEY) && thumb_holds_load(req & 0xFF)) {",
        "return;",
        "req = __atomic_exchange_n(&s_req, 0, __ATOMIC_ACQ_REL);",
        "perform_load(req & 0xFF);",
        "perform_load_key(req & 0xFF);",
    };
    static const char *const waits[] = {
        "ico_state_conditions(&c, 1, NULL)",
        "s_save.slot != 0 || ico_state_file_busy()",
        "s_thumb.slot != 0 ? \"the last save's picture\" : NULL;",
    };
    /* a state not written, a slot deleted: no picture of it later */
    static const char *const fails[] = {
        "if (w->result == ICO_STATE_OK) {",
        "} else {\n        thumb_failed(s_save.keeps);",
        "replaced_picture(s_save.slot, ICO_STATE_PICTURE_BACK);",
    };
    static const char *const deletes[] = {"if (s_thumb.slot == slot) {", "thumb_drop();",
                                          "ico_remove(path)"};
    static const char *const closes[] = {"collect_save(1);", "thumb_owed_end();", "shot_join();"};
    static const char *const signal[] = {"kept_drop(\"the system is low on memory\");",
                                         "anchor_release(\"the system is low on memory\");",
                                         "kept_drop(\"the system is low on memory\");"};
    char *t = text(ICO_STATE_HOST_SRC);
    char *m = text(ICO_MAIN_HOST_SRC);
    const char *p;

    if (t == NULL || m == NULL) {
        free(t);
        free(m);
        return;
    }
    inOrder(t, "\nstatic void perform_load(int slot)\n{", calls, sizeof calls / sizeof calls[0]);
    inOrder(t, "\nstatic void perform_load_key(int slot)\n{", keyed,
            sizeof keyed / sizeof keyed[0]);
    inOrder(t, "\nstatic void perform_save(int slot, int keep)\n{", saves,
            sizeof saves / sizeof saves[0]);
    inOrder(t, "\nvoid ico_state_host_poll(void)\n{", loads, sizeof loads / sizeof loads[0]);
    inOrder(t, "\nstatic void save_finished(const IcoStateWriteResult *w)\n{", fails,
            sizeof fails / sizeof fails[0]);
    inOrder(t, "\nstatic void perform_delete(int slot)\n{", deletes,
            sizeof deletes / sizeof deletes[0]);
    inOrder(t, "\nstatic void flush_at_exit(void)\n{", closes, sizeof closes / sizeof closes[0]);
    {
        static const char head[] = "\nconst char *ico_state_save_key_waits(void)\n{";
        const char *from = strstr(t, head), *end = from ? strstr(from, "\n}\n") : NULL;
        const char *shot = from ? strstr(from, "s_shot") : NULL;

        inOrder(t, head, waits, sizeof waits / sizeof waits[0]);
        CHECK(end != NULL && (shot == NULL || shot > end), "its own picture is not waited for");
    }
    inOrder(t, "\nstatic void anchor_poll(void)\n{", signal, sizeof signal / sizeof signal[0]);
    /* the notice hears of the way back once a host step, right after the poll
       that may have closed it */
    p = strstr(m, "        ico_state_host_poll();\n");
    CHECK(p != NULL && strncmp(p + strlen("        ico_state_host_poll();\n"),
                               "#ifndef ICO_HEADLESS\n"
                               "        ui_states_notice_tick(ico_state_way_back());\n#endif\n",
                               strlen("#ifndef ICO_HEADLESS\n"
                                      "        ui_states_notice_tick(ico_state_way_back());\n"
                                      "#endif\n")) == 0,
          "the main loop withdraws a notice that is no longer true");
    /* and its other way, on from a checkpoint */
    p = strstr(t, "    kept_before_checkpoint();\n    ico_ckpt_live_arm(&ap);");
    CHECK(p != NULL, "a checkpoint load keeps the moment first");
    CHECK(strstr(t, "    if (s_kept.held) {\n        kept_picture();") != NULL,
          "and its picture once it is done");
    /* a Quick save says what its write did with the state it replaced */
    CHECK(strstr(t, "s_no_back = !w->kept_old;") != NULL &&
              strstr(t, "w->kept_old ? ICO_STATE_PICTURE_KEPT : ICO_STATE_PICTURE_GONE") != NULL &&
              strstr(t, ".replaced &= !s_no_back;") != NULL,
          "the writer's word decides the log, the picture and Bring back");
    free(t);
    free(m);
}

static void testRules(void)
{
    IcoStateBack b;
    IcoStateBackSeen in = {1, 9, TITLE, 0, 0, 0.0};

    memset(&b, 0, sizeof b);
    CHECK(ico_state_load_key_does(&b, 0, 0.0) == ICO_STATE_KEY_LOADS, "the program's first press");
    ico_state_back_opened(&b, 0, 9, 1000.0);
    in.now_ms = 1100.0;
    CHECK(ico_state_back_step(&b, &in) == NULL && b.open, "on the loaded pause");
    in.stage_switch = 1;
    CHECK(ico_state_back_step(&b, &in) != NULL && !b.open, "a room change closes it");
    CHECK(ico_state_back_step(&b, &in) == NULL, "once");

    /* a checkpoint's load: the old room, the change, the new room */
    ico_state_back_opened(&b, 1, 0, 10000.0);
    in = (IcoStateBackSeen){0, 9, TITLE, 0, 0, 10010.0};
    CHECK(ico_state_back_step(&b, &in) == NULL && b.stage == 0, "before the change: not the room");
    in.stage_switch = 1;
    CHECK(ico_state_back_step(&b, &in) == NULL, "the change under way");
    in = (IcoStateBackSeen){0, 12, TITLE, 0, 0, 20000.0};
    CHECK(ico_state_back_step(&b, &in) == NULL && b.stage == 12, "the room stands");
    in.now_ms = 20000.0 + ICO_STATE_BACK_MS - 1.0;
    CHECK(ico_state_back_step(&b, &in) == NULL && b.open, "ten seconds of it");
    in.now_ms += 2.0;
    CHECK(ico_state_back_step(&b, &in) != NULL && !b.open, "then closed");
    ico_state_back_opened(&b, 1, 0, 0.0);
    in = (IcoStateBackSeen){0, 9, TITLE, 0, 0, ICO_STATE_BACK_ROOM_MS + 1.0};
    CHECK(ico_state_back_step(&b, &in) != NULL, "a room that never comes");
}

int main(int argc, char **argv)
{
    snprintf(s_dir, sizeof s_dir, "%s", argc > 1 ? argv[1] : ".");
    s_key_again = 1;
    testRules();
    testMoment();
    testPicture();
    testNotKept();
    testMemory();
    testCheckpointPicture();
    testWay();
    testLoadText();
    return ico_check_summary("state_keys");
}
