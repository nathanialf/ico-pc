/* port/game/state_shot.inc: a save state's picture and the pause picture,
 * included by state_host.c, and by test/state_shot_test.c over a renderer of
 * the test's.  Before it the file includes state_rules.h, state_file.h,
 * host_fs.h, ico_thread.h, region.h and the renderer's headers, and declares
 * current_layout_id, s_on (states offered) and s_list_gen. */

static struct {
    int slot;      /* waiting for a picture (0: none) */
    int polls;     /* polls since the save */
    IcoThread *th; /* the PNG's writer, or the pause picture's copy */
    int done;      /* set by the writer (__atomic) */
    int ok;
    int copy;   /* the picture is the pause picture's copy (no frame waited for) */
    int quick;  /* Quick save's: the game goes on before its picture is written */
    int owed;   /* the pause picture, still being read or written, is its picture */
    int play;   /* a frame for it is one of play (PLAY_*), not a menu's */
    int landed; /* the last save's picture is in its slot */
    int held;   /* steps a load has waited for it (thumb_holds_load) */
    int w, h;
    unsigned char *px;
    char path[ICO_PATH_MAX];
    char from[ICO_PATH_MAX]; /* the copy's source (the pause picture) */
} s_thumb;

/* The pause picture (state_rules.h ico_state_shot_step): the frame before
   the pause menu's dark backdrop, taken from the present by rd_capture_shot
   when the menu opens from play, written to <dir>/pause.png on its own
   thread and copied to slot<n>.png by a save made before the game goes
   back to play.  A load puts the loaded slot's own picture there
   (shot_from_slot), so a save in the same pause keeps the game as loaded.
   Without one a save takes the frame after it (the DISPLAY frame, menu and
   all: ico_state_thumbnail).
   Quick save does not wait for it: the picture is owed to the slot (s_thumb
   owed) and goes there when it is written, the game in play by then.  While
   it is owed the pause picture is not dropped by play, and is that slot's
   alone: once the game has been in play it goes with the copy made (s_shot
   past), and a pause opened in that time has none.  Where none comes the
   slot has the next frame of play, never the menu's, or none once a pause
   opens before it.  (Quick save pressed on the pause menu itself: the frame
   after it, as any save there.) */
#ifndef ICO_HEADLESS
enum { SHOT_NONE, SHOT_ARMED, SHOT_WRITING, SHOT_READY };

static struct {
    int state;
    int last;      /* the layout at the last poll (ico_state_shot_step) */
    int stale;     /* dropped while being written: none once written */
    int past;      /* the game has been in play since: only for the slot it is owed */
    IcoThread *th; /* the writer */
    int done;      /* set by the writer (__atomic) */
    int ok;
    unsigned char *px; /* the box as taken (w x h), freed after the write */
    int w, h, dw, dh;
    double ms; /* the writer's time */
    unsigned taken;
    int from_slot; /* n: the writer copies slot<n>.png, the loaded state's (0: a frame) */
    char path[ICO_PATH_MAX];
    char why[96]; /* why there is none, for the save's line */
} s_shot = {.last = -1};

static void shot_to_slot(int slot, int quick, int inPlay);
static void shot_join(void);
static void shot_forget(const char *why);
#endif
static void shot_from_slot(int slot);

/* --- the thumbnail ------------------------------------------------------------ */

/* host steps a save waits for its picture before it goes without: two
   seconds for a present (a minimized window), four for the pause picture's
   read (its write is waited for to its end) */
enum { THUMB_POLLS = 120, THUMB_POLLS_OWED = 240 };

/* s_thumb.play: any frame; one of play, still to come; play has been there */
enum { PLAY_ANY, PLAY_WAITED, PLAY_SEEN };

/* 1 while Quick save's picture is being read or written: a load waits for it
   (state_host.c ico_state_host_poll), so the slot it may read is whole and
   the picture is not lost with the game it shows */
static int thumb_quick_pending(void)
{
    return s_thumb.slot > 0 && s_thumb.quick && (s_thumb.owed || s_thumb.th != NULL);
}

/* a load of `slot` is asked for: 1 when it stays asked for until Quick save's
   picture is written, with a line as it begins and as it ends */
static int thumb_holds_load(int slot)
{
    if (!thumb_quick_pending()) {
        if (s_thumb.held != 0) {
            fprintf(stderr, "state: the load goes on after %d steps\n", s_thumb.held);
            s_thumb.held = 0;
        }
        return 0;
    }
    if (s_thumb.held++ == 0) {
        fprintf(stderr,
                "state: slot %d's load waits for the picture of the Quick save before it (%s)\n",
                slot, s_thumb.owed ? "still being read or written" : "being copied to its slot");
    }
    return 1;
}

/* the picture still to come goes, its writer waited for */
static void thumb_drop(void)
{
    if (s_thumb.th != NULL) {
        ico_thread_join(s_thumb.th);
        s_thumb.th = NULL;
        s_thumb.landed |= s_thumb.ok;
    }
    free(s_thumb.px);
    s_thumb.px = NULL;
    s_thumb.slot = s_thumb.copy = s_thumb.owed = 0;
}

/* the state's file was not written: its picture is no other state's.  With
   keeps the old picture comes back over it (state_rules.h
   ico_state_picture_aside); else the slot has none */
static void thumb_failed(int keeps)
{
    thumb_drop();
    if (s_thumb.landed && !keeps) {
        (void)ico_remove(s_thumb.path);
    }
    s_thumb.landed = 0;
}

int ico_state_wants_thumbnail(void)
{
    if (s_thumb.play != PLAY_ANY && current_layout_id != ico_region_cur()->layout_play) {
        return 0; /* the frame of play it is to have, not a menu's */
    }
    return s_thumb.slot > 0 && s_thumb.polls >= 1 && s_thumb.th == NULL && !s_thumb.copy &&
           !s_thumb.owed;
}

#ifndef ICO_HEADLESS
static int thumb_owed(void)
{
    return s_thumb.slot > 0 && s_thumb.owed;
}

static void thumb_write(void *arg)
{
    char tmp[ICO_PATH_MAX + 8];
    int ok;

    (void)arg;
    snprintf(tmp, sizeof tmp, "%s.tmp", s_thumb.path);
    ok = rd_write_png(tmp, s_thumb.px, (uint32_t)s_thumb.w, (uint32_t)s_thumb.h,
                      (uint32_t)s_thumb.w * 4u, 0) &&
         ico_rename_replace(tmp, s_thumb.path) == 0;
    if (!ok) {
        (void)ico_remove(tmp);
    }
    s_thumb.ok = ok;
    __atomic_store_n(&s_thumb.done, 1, __ATOMIC_RELEASE);
}
#endif

void ico_state_thumbnail(const unsigned char *rgba, int w, int h)
{
#ifndef ICO_HEADLESS
    uint32_t bw = 0, bh = 0;
    int dw, dh;

    if (!ico_state_wants_thumbnail() || rgba == NULL || w < 1 || h < 1) {
        return;
    }
    if (ico_state_slot_path(s_thumb.path, sizeof s_thumb.path, ico_state_dir(), s_thumb.slot,
                            ".png") != 0) {
        s_thumb.slot = 0;
        return;
    }
    /* DISPLAY has half the lines it is shown with (and a wide frame's
       columns): the picture's shape is the presentation box's */
    ico_state_thumb_size(w, h, rd_present_box_size(&bw, &bh) ? (double)bw / (double)bh : 0.0, &dw,
                         &dh);
    s_thumb.px = (unsigned char *)malloc((size_t)dw * (size_t)dh * 4);
    if (s_thumb.px == NULL) {
        s_thumb.slot = 0;
        return;
    }
    ico_state_thumb_scale(rgba, w, h, s_thumb.px, dw, dh);
    s_thumb.w = dw;
    s_thumb.h = dh;
    s_thumb.done = 0;
    s_thumb.ok = 0;
    rd_png_prepare();
    s_thumb.th = ico_thread_create(thumb_write, NULL);
    if (s_thumb.th == NULL) {
        thumb_write(NULL);
    }
#else
    (void)rgba;
    (void)w;
    (void)h;
#endif
}

static void thumb_poll(void)
{
    if (s_thumb.slot == 0) {
        return;
    }
    if (s_thumb.th == NULL && s_thumb.px == NULL && !s_thumb.copy) {
#ifndef ICO_HEADLESS
        if (current_layout_id == ico_region_cur()->layout_play && s_thumb.play != PLAY_ANY) {
            s_thumb.play = PLAY_SEEN;
        } else if (s_thumb.play == PLAY_SEEN && !s_thumb.owed) {
            /* left again before a frame was shown: a later one is another
               moment's, and the next save would be refused until then */
            fprintf(stderr, "state: slot %d has no picture (play was left before its frame)\n",
                    s_thumb.slot);
            s_thumb.slot = 0;
            return;
        }
        if (thumb_owed() && s_shot.state == SHOT_WRITING) {
            return; /* its writer ends by itself, however slow the storage */
        }
#endif
        if (++s_thumb.polls > (s_thumb.owed ? THUMB_POLLS_OWED : THUMB_POLLS)) {
            fprintf(stderr, "state: slot %d has no picture (%s)\n", s_thumb.slot,
                    s_thumb.owed ? "the pause picture did not come" : "no frame was presented");
            s_thumb.slot = 0;
        }
        return;
    }
    if (s_thumb.th != NULL && !__atomic_load_n(&s_thumb.done, __ATOMIC_ACQUIRE)) {
        return;
    }
    if (s_thumb.th != NULL) {
        ico_thread_join(s_thumb.th);
        s_thumb.th = NULL;
    }
    s_thumb.landed = s_thumb.ok;
    if (s_thumb.ok) {
        fprintf(stderr, "state: slot %d's picture written (%s, %dx%d%s)\n", s_thumb.slot,
                s_thumb.path, s_thumb.w, s_thumb.h,
                s_thumb.copy ? ", the pause picture" : ", the frame after the save");
    } else {
        fprintf(stderr, "state: slot %d's picture could not be written (%s)\n", s_thumb.slot,
                s_thumb.path);
    }
    free(s_thumb.px);
    s_thumb.px = NULL;
    s_thumb.slot = 0;
    s_thumb.copy = 0;
    s_list_gen++;
}

/* --- the pause picture ---------------------------------------------------------- */

#ifndef ICO_HEADLESS
/* the pause picture's line: the first 8, then every 100th */
static int shot_log_now(void)
{
    s_shot.taken++;
    return s_shot.taken <= 8 || s_shot.taken % 100 == 0;
}

static void shot_write(void *arg)
{
    char tmp[ICO_PATH_MAX + 8];
    unsigned char *small;
    const double t0 = ico_thread_now_ms();
    int ok = 0;

    (void)arg;
    small = (unsigned char *)malloc((size_t)s_shot.dw * (size_t)s_shot.dh * 4);
    if (small != NULL) {
        ico_state_thumb_scale(s_shot.px, s_shot.w, s_shot.h, small, s_shot.dw, s_shot.dh);
        snprintf(tmp, sizeof tmp, "%s.tmp", s_shot.path);
        ok = rd_write_png(tmp, small, (uint32_t)s_shot.dw, (uint32_t)s_shot.dh,
                          (uint32_t)s_shot.dw * 4u, 0) &&
             ico_rename_replace(tmp, s_shot.path) == 0;
        if (!ok) {
            (void)ico_remove(tmp);
        }
        free(small);
    }
    s_shot.ms = ico_thread_now_ms() - t0;
    s_shot.ok = ok;
    __atomic_store_n(&s_shot.done, 1, __ATOMIC_RELEASE);
}

/* rd_capture_shot_arm's answer, after the present that took it (or dropped
   it), taken here on the game thread (shot_poll) */
static void shot_taken(uint8_t *rgba, uint32_t w, uint32_t h, void *user)
{
    (void)user;
    if (s_shot.state != SHOT_ARMED || rgba == NULL) {
        free(rgba);
        if (s_shot.state == SHOT_ARMED) {
            s_shot.state = SHOT_NONE;
            snprintf(s_shot.why, sizeof s_shot.why,
                     "the frame before the pause menu was not presented");
        }
        return;
    }
    s_shot.px = rgba;
    s_shot.w = (int)w;
    s_shot.h = (int)h;
    s_shot.from_slot = 0;
    ico_state_thumb_size(s_shot.w, s_shot.h, 0.0, &s_shot.dw, &s_shot.dh);
    s_shot.done = 0;
    s_shot.ok = 0;
    s_shot.stale = 0;
    s_shot.state = SHOT_WRITING; /* past as it was: the game may be in play by now */
    rd_png_prepare();
    s_shot.th = ico_thread_create(shot_write, NULL);
    if (s_shot.th == NULL) {
        shot_write(NULL);
    }
}

static void shot_join(void)
{
    if (s_shot.th != NULL) {
        ico_thread_join(s_shot.th);
        s_shot.th = NULL;
    }
}

static void thumb_copy(void *arg)
{
    (void)arg;
    s_thumb.ok = ico_state_copy_file(s_thumb.from, s_thumb.path) == 0;
    __atomic_store_n(&s_thumb.done, 1, __ATOMIC_RELEASE);
}

/* the pause picture, written, copied to the slot's (s_thumb.path set) */
static void thumb_from_shot(void)
{
    snprintf(s_thumb.from, sizeof s_thumb.from, "%s", s_shot.path);
    s_thumb.owed = 0;
    s_thumb.copy = 1;
    s_thumb.w = s_shot.dw;
    s_thumb.h = s_shot.dh;
    s_thumb.done = 0;
    s_thumb.ok = 0;
    s_thumb.th = ico_thread_create(thumb_copy, NULL);
    if (s_thumb.th == NULL) {
        thumb_copy(NULL);
        thumb_poll(); /* collected now: no thread to wait for */
    }
}

/* the picture Quick save's slot is owed: come, or not to come */
static void thumb_owed_step(void)
{
    if (!thumb_owed()) {
        return;
    }
    if (s_shot.state == SHOT_READY) {
        thumb_from_shot();
    } else if (s_shot.state == SHOT_NONE) {
        s_thumb.owed = 0;
        s_thumb.polls = 0;
        fprintf(stderr, "state: slot %d's picture: %s (no pause picture: %s)\n", s_thumb.slot,
                s_thumb.play != PLAY_ANY ? "the next frame of play" : "the next frame", s_shot.why);
    }
}

/* the program closes: an owed picture already read is written now */
static void thumb_owed_end(void)
{
    if (thumb_owed() && s_shot.state == SHOT_WRITING) {
        shot_join();
        if (s_shot.ok) {
            snprintf(s_thumb.from, sizeof s_thumb.from, "%s", s_shot.path);
            thumb_copy(NULL);
        }
    }
    s_thumb.owed = 0;
}

/* once a host step: the writer collected, then the game's layout */
static void shot_poll(void)
{
    const IcoRegionInfo *rg = ico_region_cur();
    uint8_t *rgba = NULL;
    uint32_t rw = 0, rh = 0;

    /* the present's answer, deferred: the window's render thread presents
       and hands nothing to this file's state itself */
    if (rd_capture_shot_take(&rgba, &rw, &rh)) {
        shot_taken(rgba, rw, rh, NULL);
    }

    if (s_shot.state == SHOT_WRITING && __atomic_load_n(&s_shot.done, __ATOMIC_ACQUIRE)) {
        shot_join();
        free(s_shot.px);
        s_shot.px = NULL;
        if (!s_shot.ok && s_shot.from_slot > 0) {
            s_shot.state = SHOT_NONE;
            snprintf(s_shot.why, sizeof s_shot.why, "the loaded slot %d has no picture to keep",
                     s_shot.from_slot);
            fprintf(stderr,
                    "state: the pause picture: slot %d's picture could not be copied (none, or "
                    "unreadable): a save before going back to play takes the frame after it\n",
                    s_shot.from_slot);
        } else if (!s_shot.ok) {
            s_shot.state = SHOT_NONE;
            snprintf(s_shot.why, sizeof s_shot.why, "the pause picture could not be written");
            fprintf(stderr, "state: the pause picture could not be written (%s)\n", s_shot.path);
        } else if (s_shot.stale) {
            s_shot.state = SHOT_NONE;
        } else if (s_shot.from_slot > 0) {
            s_shot.state = SHOT_READY;
            fprintf(stderr,
                    "state: the pause picture: slot %d's own, the game as loaded, %dx%d, copied in "
                    "%.1f ms (%s)\n",
                    s_shot.from_slot, s_shot.dw, s_shot.dh, s_shot.ms, s_shot.path);
        } else {
            s_shot.state = SHOT_READY;
            if (shot_log_now()) {
                fprintf(stderr,
                        "state: the pause picture: the game before the pause menu, %dx%d "
                        "from the %dx%d picture, written in %.1f ms (%s; picture %u)\n",
                        s_shot.dw, s_shot.dh, s_shot.w, s_shot.h, s_shot.ms, s_shot.path,
                        s_shot.taken);
            }
        }
    }
    thumb_owed_step();
    if (s_shot.past && !thumb_owed() && s_shot.state != SHOT_NONE) {
        /* copied to the slot it was owed (or that save failed, or its slot
           was deleted): the game has moved on, so it is no later save's */
        shot_forget("the last Quick save's was still being written as the pause menu opened");
    }
    switch (
        ico_state_shot_step(&s_shot.last, current_layout_id, rg->layout_play, rg->layout_pause)) {
    case ICO_STATE_SHOT_TAKE:
        if (!s_on || thumb_owed()) {
            break; /* owed: the renderer holds one at a time, so this pause has none */
        }
        if (s_shot.state == SHOT_WRITING) {
            /* the last one still being written (a pause, play, a pause
               within its write): this pause has none */
            s_shot.stale = 1;
            snprintf(s_shot.why, sizeof s_shot.why,
                     "the last pause picture was still being written");
            break;
        }
        rd_capture_shot_cancel();
        if (ico_state_pause_path(s_shot.path, sizeof s_shot.path, ico_state_dir()) != 0) {
            s_shot.state = SHOT_NONE;
            snprintf(s_shot.why, sizeof s_shot.why, "the pause picture's path does not fit");
        } else if (rd_capture_shot_arm()) {
            s_shot.state = SHOT_ARMED;
            s_shot.past = 0;
        } else {
            s_shot.state = SHOT_NONE;
            snprintf(s_shot.why, sizeof s_shot.why, "no renderer for the pause picture");
        }
        break;
    case ICO_STATE_SHOT_DROP:
        if (thumb_owed()) {
            s_shot.past = 1;
        } else if (s_shot.state != SHOT_NONE) {
            shot_forget("the game went back to play since the pause menu opened");
        }
        break;
    case ICO_STATE_SHOT_KEEP:
        break;
    }
}

/* a save's picture: the pause picture copied to slot<n>.png, now or (quick:
   Quick save, which does not wait) once it is written, or (none) the frame
   after the save, as the line says: of play where it was pressed in play
   (inPlay), whose pause menu goes as the save is made */
static void shot_to_slot(int slot, int quick, int inPlay)
{
    s_thumb.quick = quick;
    s_thumb.play = inPlay ? PLAY_WAITED : PLAY_ANY;
    s_thumb.owed = s_thumb.copy = s_thumb.landed = 0;
    if (quick && (s_shot.state == SHOT_ARMED || (s_shot.state == SHOT_WRITING && !s_shot.stale)) &&
        ico_state_slot_path(s_thumb.path, sizeof s_thumb.path, ico_state_dir(), slot, ".png") ==
            0) {
        s_thumb.owed = 1;
        return;
    }
    if (s_shot.state != SHOT_READY || ico_state_slot_path(s_thumb.path, sizeof s_thumb.path,
                                                          ico_state_dir(), slot, ".png") != 0) {
        fprintf(stderr, "state: slot %d's picture: %s (no pause picture: %s)\n", slot,
                inPlay ? "the next frame of play" : "the frame after the save",
                s_shot.state == SHOT_ARMED     ? "the frame before the pause menu is still to come"
                : s_shot.state == SHOT_WRITING ? "the pause picture is still being written"
                : s_shot.why[0] != '\0'        ? s_shot.why
                                               : "none was taken since the program started");
        return;
    }
    thumb_from_shot();
}

/* the writer's copy of the loaded slot's picture to pause.png */
static void shot_copy(void *arg)
{
    const double t0 = ico_thread_now_ms();

    (void)arg;
    s_shot.ok =
        ico_state_picture_to_pause(ico_state_dir(), s_shot.from_slot, &s_shot.dw, &s_shot.dh) == 0;
    s_shot.ms = ico_thread_now_ms() - t0;
    __atomic_store_n(&s_shot.done, 1, __ATOMIC_RELEASE);
}

/* after a load: the pause picture before it showed the game as it was, so
   it goes; the loaded slot's own picture takes its place (copied on the
   writer), so the next save in the same pause keeps the game as loaded */
static void shot_from_slot(int slot)
{
    /* the load, not the player, brought the pause menu up: the next poll
       takes no picture of it (the menu would be in it) */
    s_shot.last = current_layout_id;
    if (s_shot.state == SHOT_ARMED) {
        rd_capture_shot_cancel();
    }
    if (s_shot.state == SHOT_WRITING) {
        /* the last pause's still being written: it is the game before the
           load, so it is waited for and dropped */
        shot_join();
        free(s_shot.px);
        s_shot.px = NULL;
    }
    s_shot.state = SHOT_NONE;
    snprintf(s_shot.why, sizeof s_shot.why, "a state was loaded since the pause menu opened");
    if (ico_state_pause_path(s_shot.path, sizeof s_shot.path, ico_state_dir()) != 0) {
        return;
    }
    s_shot.from_slot = slot;
    s_shot.dw = s_shot.dh = 0;
    s_shot.done = 0;
    s_shot.ok = 0;
    s_shot.stale = s_shot.past = 0;
    s_shot.state = SHOT_WRITING;
    s_shot.th = ico_thread_create(shot_copy, NULL);
    if (s_shot.th == NULL) {
        shot_copy(NULL);
    }
}

/* no pause picture any more (the game played on, a state was loaded): why
   for the next save's line */
static void shot_forget(const char *why)
{
    if (s_shot.state == SHOT_ARMED) {
        rd_capture_shot_cancel();
    }
    if (s_shot.state == SHOT_WRITING) {
        s_shot.stale = 1;
    } else {
        s_shot.state = SHOT_NONE;
    }
    s_shot.past = 0;
    snprintf(s_shot.why, sizeof s_shot.why, "%s", why);
}

/* the pause picture to path (over what is there): 1, else 0 and nothing at
   path; one still being written is waited for */
static int shot_move(const char *path)
{
    if (s_shot.state == SHOT_WRITING) {
        shot_join();
        free(s_shot.px);
        s_shot.px = NULL;
        s_shot.state = s_shot.ok && !s_shot.stale ? SHOT_READY : SHOT_NONE;
    }
    if (s_shot.state != SHOT_READY || ico_rename_replace(s_shot.path, path) != 0) {
        (void)ico_remove(path);
        return 0;
    }
    s_shot.state = SHOT_NONE;
    return 1;
}

/* the game as it is now has no pause picture, and none is to be taken of
   the menu it may be on */
static void shot_none(const char *why)
{
    s_shot.last = current_layout_id;
    shot_forget(why);
}
#else
static void shot_poll(void) {}

static int shot_move(const char *path)
{
    (void)path;
    return 0;
}

static void shot_none(const char *why)
{
    (void)why;
}

static void shot_from_slot(int slot)
{
    (void)slot;
}
#endif
