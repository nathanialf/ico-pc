/* port/game/state_kept.inc: the moment a load by the Load state shortcut
 * replaces, included by state_host.c, and by test/state_keys_test.c over a
 * game of the test's.  Before it the file includes state_keys.h,
 * state_rules.h and host_fs.h, has state_shot.inc's
 * shot_from_slot, shot_none and shot_move, and declares Copy with copy_live and copy_free, SEC_COUNT and SEC_SYMS, sample, now_header and
 * s_now, ico_gs_play_frames, the clocks, copy_rest and live_bytes, the
 * device's memory (ico_diag_device_memory).
 *
 * Held in memory, not written: the way back is open only while the game has
 * not gone on from the load (state_keys.h), so it never outlives the run,
 * nothing waits for a file, and no other version ever reads one.  It is a
 * copy like a save's (every section but the symbols record, which only
 * another build needs), taken at the load's own quiescent point, so it goes
 * back through perform_load like any state of this run.  It is the load's own
 * backup, not a second copy (kept_take); freed when the way back closes. */

static struct {
    int held;
    int paused;  /* it was taken on the pause menu */
    int picture; /* undo.png is the pause picture that went with it */
    Copy copy;
    IcoStateHeader h;
} s_kept;

static IcoStateBack s_back;
static int s_key_load;  /* the load being made is the shortcut's */
static int s_key_again; /* its button can be pressed again on the pause menu (state.h) */

static void kept_picture_remove(void)
{
    char path[ICO_PATH_MAX];

    if (s_kept.picture &&
        ico_state_slot_path(path, sizeof path, ico_state_dir(), ICO_STATE_SLOT_KEPT, ".png") == 0) {
        (void)ico_remove(path);
    }
    s_kept.picture = 0;
}

static void kept_drop(const char *why)
{
    ico_state_back_close(&s_back);
    kept_picture_remove();
    if (!s_kept.held) {
        return;
    }
    copy_free(&s_kept.copy);
    s_kept.held = 0;
    fprintf(stderr, "state: the moment before the load is let go: %s\n", why);
}

/* Whether the device has the memory for the moment (bytes long): nothing is
   known against it, or why not.  What holding it must not cost is the next
   load, which reads its state into memory and copies the game before it
   changes anything, both as large as the moment, so as much must still be
   free beside it.  own: how much of the moment is still to be allocated.
   The figures are the device's at this moment (Linux, Android: MemAvailable;
   unknown elsewhere, where a failed allocation decides).  The system's
   low-memory signal is not asked here: it lets a held moment go at the next
   poll (anchor_poll), and a later load goes by what is available then. */
static int kept_room(uint64_t bytes, uint64_t own, char *why, size_t n)
{
    const uint64_t want = own + 2 * bytes;
    long avail = -1, total = -1;

    if (ico_diag_device_memory(&avail, &total) == 0 && avail >= 0 &&
        (uint64_t)avail * 1024u < want) {
        snprintf(why, n, "%ld MB available of %ld MB, and it needs %llu MB with the next load's",
                 avail / 1024, total / 1024, (unsigned long long)(want >> 20));
        return 0;
    }
    return 1;
}

static uint64_t kept_bytes(const Copy *c)
{
    uint64_t n = 0;
    int i;

    for (i = 0; i < SEC_COUNT; i++) {
        n += c->n[i];
    }
    return n;
}

static void kept_not(const char *why)
{
    fprintf(stderr,
            "state: the moment before the load is not kept (%s): the load goes on without a way "
            "back\n",
            why);
}

/* what goes with the moment's memory; read before the load changes it */
static void kept_note(const IcoStateConds *c)
{
    (void)now_header();
    s_kept.h = s_now;
    s_kept.h.saved_at = (int64_t)time(NULL);
    s_kept.h.play_frames = ico_gs_play_frames();
    s_kept.h.stage_no = c->stage;
    s_kept.h.main_tick = ico_host_main_ticks();
    s_kept.h.vsync = ico_host_vsync_count();
    s_kept.paused = c->paused;
}

static void kept_hold(void)
{
    s_kept.held = 1;
    fprintf(stderr,
            "state: the moment before the load kept in memory (stage %d, Main tick %u, %s): %.1f "
            "MB, until the game goes on from the load\n",
            s_kept.h.stage_no, s_kept.h.main_tick, s_kept.paused ? "paused" : "in play",
            (double)kept_bytes(&s_kept.copy) / 1048576.0);
}

/* A load that puts memory back: every refusal is past, backup is its own copy
   of the game as it is (what a load that fails goes back to), nothing has
   changed yet.  That copy is the moment: once the load is done it is kept
   instead of freed (kept_take), so the way back makes no second copy and
   takes nothing the load needs.  Here the small sections only a state has
   are added to it.  1: to be kept.  back: the load is the way back, its
   moment handed over already (kept_stage). */
static int kept_before_load(Copy *backup, int back)
{
    IcoStateConds c;

    if (back) {
        return 0;
    }
    if (!s_key_load) {
        return 0;
    }
    sample(&c);
    if (c.stage <= c.stage_title) {
        return 0; /* no game to go back to */
    }
    if (copy_rest(backup) != 0) {
        kept_not("memory ran out");
        return 0;
    }
    kept_note(&c);
    return 1;
}

/* that load is done, what it read freed: its backup becomes the moment */
static void kept_take(Copy *backup, int keep)
{
    char why[160];

    if (!keep) {
        return;
    }
    if (!kept_room(kept_bytes(backup), 0, why, sizeof why)) {
        kept_not(why);
        return;
    }
    s_kept.copy = *backup;
    memset(backup, 0, sizeof *backup);
    kept_hold();
}

/* A load that continues from a checkpoint is the game's own, with no backup:
   a copy of the moment is made, with the pause picture that goes with it */
static void kept_before_checkpoint(void)
{
    const double t0 = ico_thread_now_ms();
    IcoStateConds c;
    char why[160];
    uint64_t bytes;

    kept_drop("another load");
    if (!s_key_load) {
        return;
    }
    sample(&c);
    if (c.stage <= c.stage_title) {
        return;
    }
    bytes = live_bytes();
    if (!kept_room(bytes, bytes, why, sizeof why)) {
        kept_not(why);
        return;
    }
    if (copy_live(&s_kept.copy, NULL) != 0) {
        kept_not("memory ran out, or the scheduler is not at rest");
        return;
    }
    kept_note(&c);
    kept_hold();
    fprintf(stderr, "state: ... copied in %.1f ms\n", ico_thread_now_ms() - t0);
}

/* the way back's sections, handed over: the moment is no longer held.
   check_sizes wants every section there; the symbols record is empty. */
static IcoStateResult kept_stage(Copy *stage)
{
    *stage = s_kept.copy;
    memset(&s_kept.copy, 0, sizeof s_kept.copy);
    s_kept.held = 0;
    if (stage->p[SEC_SYMS] == NULL) {
        stage->p[SEC_SYMS] = malloc(1);
        stage->n[SEC_SYMS] = 0;
    }
    return ICO_STATE_OK;
}

/* the pause picture that goes with the moment, beside it */
static void kept_picture(void)
{
    char path[ICO_PATH_MAX];

    if (s_kept.held) {
        s_kept.picture = ico_state_slot_path(path, sizeof path, ico_state_dir(),
                                             ICO_STATE_SLOT_KEPT, ".png") == 0 &&
                         shot_move(path);
    }
}

/* the load is done: the pause menu's pictures.  The game's own before the
   menu goes beside the kept moment and comes back with it. */
static void shot_after_load(int slot)
{
    if (slot == ICO_STATE_SLOT_KEPT) {
        if (s_kept.picture) {
            shot_from_slot(slot);
        } else {
            shot_none("the game went back to the moment before a load");
        }
        return;
    }
    kept_picture();
    shot_from_slot(slot);
}

/* back: the load was the way back */
static void kept_after_load(int back)
{
    const double now = ico_thread_now_ms();

    if (back) {
        ico_state_back_taken(&s_back, now);
        fprintf(stderr,
                "state: back at the moment the last load replaced (stage %d, Main tick %u)\n",
                s_kept.h.stage_no, s_kept.h.main_tick);
        return;
    }
    if (s_key_load && s_kept.held) {
        ico_state_back_opened(&s_back, 0, stage_no, now);
    }
}

/* once a host step: the way back closes when the game goes on */
static void kept_poll(void)
{
    IcoStateConds c;
    IcoStateBackSeen in;
    const char *why;

    if (!s_back.open) {
        return;
    }
    sample(&c);
    in.paused = c.paused;
    in.stage = c.stage;
    in.stage_title = c.stage_title;
    in.stage_switch = c.stage_switch;
    in.refused = ico_state_conditions(&c, 0, NULL) != ICO_STATE_OK;
    in.now_ms = ico_thread_now_ms();
    why = ico_state_back_step(&s_back, &in);
    if (why != NULL) {
        kept_drop(why);
    }
}

IcoStateWay ico_state_way_back(void)
{
    IcoStateConds c;

    if (!s_back.open || !s_kept.held || !__atomic_load_n(&s_key_again, __ATOMIC_ACQUIRE)) {
        return ICO_STATE_WAY_NONE;
    }
    sample(&c);
    return ico_state_back_way(&s_back, ico_state_conditions(&c, 0, NULL) != ICO_STATE_OK);
}
