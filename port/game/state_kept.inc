/* port/game/state_kept.inc: the moment a load by the Load state shortcut
 * replaces, included by state_host.c, and by test/state_keys_test.c over a
 * game of the test's.  Before it the file includes state_keys.h,
 * state_rules.h and host_fs.h, has state_shot.inc's
 * shot_from_slot, shot_none and shot_move, and declares Copy with copy_live and copy_free, SEC_COUNT and SEC_SYMS, sample, now_header and
 * s_now, ico_gs_play_frames and the clocks.
 *
 * Held in memory, not written: the way back is open only while the game has
 * not gone on from the load (state_keys.h), so it never outlives the run,
 * nothing waits for a file, and no other version ever reads one.  It is a
 * copy like a save's (every section but the symbols record, which only
 * another build needs), taken at the load's own quiescent point, so it goes
 * back through perform_load like any state of this run. */

static struct {
    int held;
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

/* every refusal of the load is past and nothing has changed yet; back: the
   load is the way back, its moment handed over already (kept_stage) */
static void kept_before_load(int back)
{
    const double t0 = ico_thread_now_ms();
    IcoStateConds c;

    if (back) {
        return;
    }
    kept_drop("another load");
    if (!s_key_load) {
        return;
    }
    sample(&c);
    if (c.stage <= c.stage_title) {
        return; /* no game to go back to */
    }
    if (copy_live(&s_kept.copy, NULL) != 0) {
        fprintf(stderr, "state: the moment before the load could not be kept (memory ran out, or "
                        "the scheduler is not at rest): the load goes on without a way back\n");
        return;
    }
    (void)now_header();
    s_kept.h = s_now;
    s_kept.h.saved_at = (int64_t)time(NULL);
    s_kept.h.play_frames = ico_gs_play_frames();
    s_kept.h.stage_no = c.stage;
    s_kept.h.main_tick = ico_host_main_ticks();
    s_kept.h.vsync = ico_host_vsync_count();
    s_kept.held = 1;
    fprintf(stderr,
            "state: the moment before the load kept in memory (stage %d, Main tick %u, %s): %.1f "
            "ms\n",
            c.stage, s_kept.h.main_tick, c.paused ? "paused" : "in play", ico_thread_now_ms() - t0);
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
    if (s_kept.held) {
        char path[ICO_PATH_MAX];

        s_kept.picture = ico_state_slot_path(path, sizeof path, ico_state_dir(),
                                             ICO_STATE_SLOT_KEPT, ".png") == 0 &&
                         shot_move(path);
    }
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
    in.now_ms = ico_thread_now_ms();
    why = ico_state_back_step(&s_back, &in);
    if (why != NULL) {
        kept_drop(why);
    }
}

int ico_state_last_load_kept(void)
{
    return s_back.open && s_kept.held && __atomic_load_n(&s_key_again, __ATOMIC_ACQUIRE);
}
