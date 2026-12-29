/*
 * port/render/rd_hold.h
 *
 * The paused scene's hold (issue 123; docs/port/RENDER.md "The paused
 * scene's hold"): while the game is paused and its scene (lists 0-10) is
 * the one the last full replay drew, the replay draws lists 11-12 alone
 * over a copy of SCENE taken at the start of list 11 in that replay.
 *
 * rd_hold_key.c (CPU, pure):
 *   the change counters: rd__hold_mesh_changed (a mesh change the lists
 *     key does not read), rd__hold_mesh_written (a mesh stream made, freed
 *     or rewritten with other bytes, rd_mesh.c: counted only) and
 *     rd__hold_tex_changed (a texture made, given new texels, its levels or
 *     text page made again, or destroyed: rd_core.c, rd_tex.c, rd_replay.c),
 *     each texture slot's last change kept for rd__hold_upload_facts;
 *   rd__hold_scan: the frame's rules: lists 0-10 do not read the picture
 *     before (DISPLAY, DISPLAY_HELD, the display layer's slots: the motion
 *     blur, a keep sprite); the targets lists 0-10 carry from one replay to
 *     the next (FEED128, FEED_HELD, WORK3_HELD), whose bytes the settling
 *     compares; lists 11-12 draw only into SCENE and DISPLAY, read no
 *     target but SCENE's colour, and test no depth, DATE or PRIM.AA1;
 *   rd__hold_lists_key: lists 0-10 hashed with every payload byte they
 *     name (the payload offsets themselves left out, so a menu that records
 *     its payload first does not move the key), the head's scalars, start
 *     state, camera, VU block and tick cameras; not the frame's number;
 *   rd__hold_state_key: what the frame does not carry: the settings, the
 *     filter, the fog path, the blend mode, SCENE's and DISPLAY's textures,
 *     sizes and formats;
 *   rd__hold_why: the decision from those facts (RD_HOLD_*).
 * rd_hold.c (the device): the chain of full replays with one key, the
 *   copy at list 11 (the take), the feedback's readbacks, the held replay's
 *   frame (lists 0-10's actions as RDC_NOP: every ordinal, state command
 *   and scan as in the full replay) and its copy back, the first held
 *   picture's self-test, the lines and the counters.
 */
#ifndef PORT_RENDER_RD_HOLD_H
#define PORT_RENDER_RD_HOLD_H

#include <stdbool.h>
#include <stdint.h>

#include "rd_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

struct Replay;

/* the list whose start the copy is taken at and restored at */
#define RD_HOLD_LIST 11

/* ------------------------------------------------------------- counters */
/* What a change does to the hold.  A texture's change (t: its record, what:
 * RD_HOLD_TEX_*) gives its slot a new serial; the decision reads the
 * serials of the image textures lists 0-10 read (rd__hold_upload_facts), so
 * a texture only lists 11-12 read (the pause menu's text) or one destroyed
 * (a frame temporary's view, freed with it at every tick) never refuses the
 * hold.  A texture write of the same texels is no change: rd_update_texture
 * and rd_update_texture_rect compare the bytes and call nothing.  A mesh
 * made, freed or its stream rewritten with other bytes (rd__hold_mesh_written)
 * is read by the lists key (a draw's mesh by its stream's bytes, rd_hold_key.c
 * meshKey); the changes it does not read (a part hidden or extended, a
 * facing table, the bench's hidden triangles: rd__hold_mesh_changed) refuse
 * the hold until the next take. */
enum {
    RD_HOLD_TEX_MADE = 0, /* made (or the slot's first change under this id) */
    RD_HOLD_TEX_TEXELS,   /* new texels: an update whose bytes differ */
    RD_HOLD_TEX_LEVELS,   /* its levels made again (the replay's mip use) */
    RD_HOLD_TEX_SHEET,    /* a menu text page baked again (its style) */
    RD_HOLD_TEX_GONE,     /* destroyed */
    RD_HOLD_TEX_KINDS
};

void rd__hold_mesh_changed(void);
void rd__hold_mesh_written(void);
void rd__hold_tex_changed(const RdTexRec *t, int what);
uint64_t rd__hold_mesh_gen(void);
uint64_t rd__hold_mesh_writes(void);
uint64_t rd__hold_tex_gen(void);
/* the texture changes by kind (RD_HOLD_TEX_*) since the start */
uint64_t rd__hold_tex_count(int what);
/* a texture slot's last change: its serial (0: none under this id) and kind */
uint64_t rd__hold_tex_serial(uint32_t id, int *what);
const char *rd__hold_tex_what_text(int what);

/* ------------------------------------------------------------ the rules */
/* the targets lists 0-10 may carry across replays (FEED128, FEED_HELD,
 * WORK3_HELD): at most one entry each */
#define RD_HOLD_CROSS_MAX 3

enum {
    RD_HOLD_RULE_OK = 0,
    RD_HOLD_RULE_KEEP,    /* a keep frame (lists 11-12 alone already) */
    RD_HOLD_RULE_PICTURE, /* lists 0-10 read or write the picture before (DISPLAY,
                             DISPLAY_HELD, the display layer's slots) */
    RD_HOLD_RULE_PAYLOAD, /* a command names payload bytes outside the payload */
    RD_HOLD_RULE_MENU,    /* lists 11-12 draw elsewhere than SCENE or DISPLAY, read another
                             target, test the depth, DATE or PRIM.AA1, or hold a command the
                             hold does not take (a copy, a fog, a shadow, an upscale point) */
    RD_HOLD_RULE_COUNT
};

typedef struct RdHoldScan {
    uint32_t cross[RD_HOLD_CROSS_MAX]; /* target ids, in the order first touched */
    uint32_t crossN;
    uint32_t menuDraws; /* list 11's actions (not NOP or overlay text) */
    /* RD_HOLD_RULE_MENU: the first list 11-12 command refused (list, index) */
    int8_t badList;
    uint32_t badCmd;
    /* lists 0-10 copy FEED128 into FEED_HELD or back (the interpolation's
       head copy, rd_interp.c feedback: one direction at a tick's first
       present, the other at the later ones); the key takes the two as one,
       so a chain settles only where the pair holds the same bytes */
    bool feedPair;
} RdHoldScan;

int rd__hold_scan(const RdFrame *f, RdHoldScan *s);
const char *rd__hold_rule_text(int rule);

/* ------------------------------------------------------------- the keys */
uint64_t rd__hold_lists_key(const RdFrame *f);
uint64_t rd__hold_state_key(void);
/* the interpolation's scratch mesh m by what a draw reads from it: its
 * stream, indices, batches, marks and the counts and flags beside them
 * (rd_hold_key.c cmdKey; ~0 for none) */
uint64_t rd__hold_scratch_key(const RdMeshRec *m);

/* A carried target's rows in a readback: its id, where they start, how many
 * bytes (pitch padding left out) */
typedef struct RdHoldPart {
    uint32_t id;
    uint64_t off, bytes;
} RdHoldPart;

/* FEED128's and FEED_HELD's rows among parts the same bytes (false when
 * either is not among them; pure) */
bool rd__hold_pair_equal(const uint8_t *rows, const RdHoldPart *parts, uint32_t n);

/* What moved the lists key from one paused picture to the next (the 10 s
 * line's clause and the first lines; rd_hold_moved.c keeps the picture
 * before's parts).  The key's parts: each command's key in list order
 * (cap of them kept; valid false when more), each list's length, and the
 * head's five (start state, camera, VU block, tick cameras, the scalars) */
typedef struct RdHoldKeyParts {
    uint64_t *cmd;
    uint32_t cap, n;
    uint32_t count[RD_HOLD_LIST];
    uint64_t head[5];
    bool valid;
} RdHoldKeyParts;

enum {
    RD_HOLD_MOVED_NONE = 0,
    RD_HOLD_MOVED_UNKNOWN, /* a picture's parts not kept (over the cap) */
    RD_HOLD_MOVED_CMD,     /* a command or the payload bytes it names */
    RD_HOLD_MOVED_SCRATCH, /* that command draws the interpolation's scratch mesh */
    RD_HOLD_MOVED_LENGTH,  /* a list's command count */
    RD_HOLD_MOVED_START,   /* then the head's five, in the key's order */
    RD_HOLD_MOVED_CAMERA,
    RD_HOLD_MOVED_VU,
    RD_HOLD_MOVED_TICKCAMS,
    RD_HOLD_MOVED_HEAD,
    RD_HOLD_MOVED_COUNT
};

/* the key with its parts into p (NULL: rd__hold_lists_key) */
uint64_t rd__hold_lists_key_parts(const RdFrame *f, RdHoldKeyParts *p);
/* the first part a and b differ at (RD_HOLD_MOVED_*; never SCRATCH: the
 * caller tells a scratch mesh's command from its frame), the list and the
 * command index there for CMD and LENGTH (pure) */
int rd__hold_moved_where(const RdHoldKeyParts *a, const RdHoldKeyParts *b, int *list,
                         uint32_t *index);
const char *rd__hold_moved_text_of(int why);
/* rd_hold_moved.c: a paused picture's key parts against the picture
 * before's (known false: none this picture, the one before forgotten);
 * the block's clause for the 10 s line ("" when nothing moved), counters
 * reset */
uint64_t rd__hold_moved_key(const RdFrame *f);
/* the first field of command b that differs from a's, with both values
 * ("u[0] 0x10014 then 0x20015"; "its fields the same: ..." when only what
 * it names moved), for the moved line (pure) */
void rd__hold_cmd_diff(const RdCmd *a, const RdCmd *b, char *out, size_t cap);
/* the camera's first word that differs, named, with both values
 * ("view[4] 00000000 (0) then a43ffb15 (-4.2e-17)") (pure) */
void rd__hold_camera_diff(const RdCamera *a, const RdCamera *b, char *out, size_t cap);
void rd__hold_moved_forget(void);
void rd__hold_moved_text(char *out, size_t cap);
void rd__hold_moved_shutdown(void);

/* ---------------------------------------------------------- the decision */
enum {
    RD_HOLD_HELD = 0,   /* drawn from the held scene */
    RD_HOLD_NOT_PAUSED, /* the game not paused (not counted as replayed) */
    RD_HOLD_OFF,        /* ICO_RD_SCENE_HOLD=0, or its self-test refused it for the run */
    RD_HOLD_DEVICE,     /* the device or the settings (see rd_hold.c deviceWhy) */
    RD_HOLD_PICTURE,    /* the scene reads the picture before (the motion blur) */
    RD_HOLD_MENU,       /* lists 11-12 do what the hold cannot keep */
    RD_HOLD_FIRST,      /* no copy of this scene yet */
    RD_HOLD_LISTS,      /* lists 0-10 differ from the copy's */
    RD_HOLD_SETTINGS,   /* the settings, the targets or the filter differ */
    RD_HOLD_UPLOADS,    /* a mesh or a texture changed, or a texture waits for its upload */
    RD_HOLD_FEEDBACK,   /* the carried targets not settled (equal over two replays) yet */
    RD_HOLD_OWED,       /* the copy was not taken: scene work owed at list 11 */
    RD_HOLD_COUNT
};

typedef struct RdHoldIn {
    bool paused, on, device;
    int rule;  /* RD_HOLD_RULE_* */
    bool take; /* a copy of the chain's scene is held */
    uint64_t lists, refLists;
    uint64_t state, refState;
    /* meshGen: the mesh changes the lists key does not read
       (rd__hold_mesh_changed); texGen: the highest change serial of the
       image textures lists 0-10 read (rd__hold_tex_changed), texId the one
       that has it, at list texList command texIndex */
    uint64_t meshGen, refMeshGen, texGen, refTexGen;
    uint32_t texId, texList, texIndex;
    /* a texture lists 0-10 read marked for upload, not uploaded yet (texId
       names it), or the levels' filter not walked yet */
    bool texWaiting;
    bool settled;
} RdHoldIn;

int rd__hold_why(const RdHoldIn *in);
/* the uploads' facts of frame f (meshGen, texGen, texId, texList,
 * texIndex, texWaiting) into in, as rd_hold.c's decision reads them (the
 * tests apply the same) */
void rd__hold_upload_facts(const RdFrame *f, RdHoldIn *in);

/* the "uploads" refusal of in, named ("a texture lists 0-10 read changed:
 * \"name\" (id 0x..., WxH, list L command I): new texels"); its kind
 * (RD_HOLD_UP_*) returned */
enum { RD_HOLD_UP_NONE = 0, RD_HOLD_UP_TEXTURE, RD_HOLD_UP_WAITING, RD_HOLD_UP_MESH };

int rd__hold_upload_text(const RdHoldIn *in, char *out, size_t cap);
const char *rd__hold_why_text(int why);

/* The copy while the scene moves under the menu.  A take copies SCENE at
 * list 11 (16.7 MB at the Pixel 4 XL's 3042 x 1440) for the held pictures of
 * its chain; while each picture's lists key differs from the one before, no
 * chain lives past its first picture and the copy holds nothing.  A take
 * copies unless this picture's key differs from the picture before's AND
 * that one's differed from the one before it; once the key repeats the
 * chain's take copies again.  Only the copy is left out: the take's pass
 * still ends at list 11 and the softening stays in SCENE (rd__hold_active),
 * so the picture is the take's.  RdHoldMotion keeps the two keys before;
 * rd__hold_motion_step reads this picture's key (known false: no key this
 * picture, the history forgotten) and says whether a take may copy, pure */
typedef struct RdHoldMotion {
    uint64_t key[2]; /* the picture before's, the one before that */
    uint8_t n;       /* how many of them are known */
} RdHoldMotion;

bool rd__hold_motion_step(RdHoldMotion *m, bool known, uint64_t key);
/* ICO_RD_HOLD_MOVING (the tests only): -1 unset (on), 0 off (every take
 * copies, as before), 1 on; env NULL reads the environment */
int rd__hold_moving_env(const char *env);
/* the bench's row: 0 off, 1 on, -1 the environment's again */
void rd__hold_moving_force(int v);
bool rd__hold_moving_on(void);
/* the copies at list 11 taken and left out while the scene moved, since the
 * start (the tests; the 10 s line reads its own block's) */
void rd__hold_copies(uint64_t *taken, uint64_t *skipped);

/* ------------------------------------------------------------ rd_hold.c */
/* replayFrame (rd_replay.c), after the slot's wait: the frame to walk (f,
 * or the held frame) and this replay's kind */
const RdFrame *rd__hold_frame(const RdFrame *f, int keep, bool present);
/* the walk at the start of list l (rd_replay.c's list loop): the copy
 * (a full replay of a paused scene) or its copy back (a held replay) */
void rd__hold_list(struct Replay *r, int l);
/* this replay is a take (SCENE copied at list 11) or a held one (the copy
 * drawn back there): rd_soft_fold.c leaves the softening in SCENE then */
bool rd__hold_active(void);
/* rd__late_pass_join (OpenGL and OpenGL ES): this replay is a take or a held one whose take
   found list 11's start in an open pass on SCENE without the depth, which the take ended: list
   11's draws that join that pass in a full picture join the pass they begin on SCENE */
bool rd__hold_join_open(void);
/* rd__replay_frame_here: the first held picture of the run is made twice
 * (rd__hold_selftest_due true once: the held one without a present, then
 * this one in full, rd__hold_selftest_end compares their pictures) */
bool rd__hold_selftest_due(const RdFrame *f, int keep, bool present);
void rd__hold_selftest_mid(void);
/* the replay tool's ICO_RD_HOLD_FAKE_TICK: fn runs on the replaying thread
 * between the self-test's two pictures (at 0) and after the full picture,
 * before the self-test's second read-back (at 1) (NULL: none) */
void rd__hold_selftest_between(void (*fn)(int at));
void rd__hold_selftest_end(bool ok);
/* The self-test's two pictures hold the renderer's state for both
 * (rd_thread.h rd__reads_hold): the held replay's reads do not end the
 * hand-over, so what the game thread's next calls change (its next tick: a
 * frame slot reset, its temporaries freed, meshes and textures written) is
 * kept (rd_beside.h; under ICO_RD_DECOUPLE=0 the calls wait) until the full
 * picture's reads and the self-test's second read-back end too; both
 * pictures are made and read from the state the game thread posted. */

/* the self-test's difference (rd_hold_diff.c), on a failure only */
#define RD_HOLD_DIFF_FIRST 4

typedef struct RdHoldDiff {
    uint64_t bytes, pixels;  /* bytes and pixels apart */
    uint64_t chan[4];        /* bytes apart per channel (R, G, B, A as read back) */
    uint8_t maxd[4];         /* the largest difference per channel */
    uint32_t x0, y0, x1, y1; /* the box around them (inclusive; 0 when none) */
    uint64_t centre, sides;  /* pixels apart in the 4:3 centre and beside it */
    uint32_t firstN;

    struct {
        uint32_t x, y;
        uint8_t a[4], b[4]; /* the held picture's and the full one's */
    } first[RD_HOLD_DIFF_FIRST];
} RdHoldDiff;

void rd__hold_diff(const uint8_t *a, const uint8_t *b, uint32_t w, uint32_t h, RdHoldDiff *d);
size_t rd__hold_diff_text(const RdHoldDiff *d, char *out, size_t cap);
/* dir/hold-selftest-NAME-{held,full,diff}.png (4x smaller); their names
 * into files */
bool rd__hold_diff_write(const char *dir, const char *name, const uint8_t *a, const uint8_t *b,
                         uint32_t w, uint32_t h, char *files, size_t cap);

/* rd_perf.c rd__perf_collect_gpu: the feedback's readback of slot */
void rd__hold_collect(uint32_t slot);
/* what the walk leaves owed at list 11, read at the copy: rd_replay.c
 * rd__replay_owed (1 a clear not recorded yet, 2 a shadow reset), rd_crack_fill.c
 * rd__crack_fill_owed (a crack fill held to a paste or to list 11's pass) */
uint32_t rd__replay_owed(void);
bool rd__crack_fill_owed(void);
/* rd_blur_border.c: SCENE's border repeat armed for this replay (a held
 * replay whose take found it still due at list 11: drawn at the same later
 * command as in the full replay) */
void rd__scene_border_rearm(void);

/* the window's stall lines: what replay `replay` was (RD_HOLD_KIND_*) */
enum { RD_HOLD_KIND_NONE = 0, RD_HOLD_KIND_HELD, RD_HOLD_KIND_REPLAYED };

/* rd_shutdown, before the device goes: the held copy and the readbacks
 * destroyed, the chain, the self-test and the device's verdict forgotten
 * (a renderer made again, as rd_replay_tool's --present pass, starts
 * afresh) */
void rd__hold_shutdown(void);
/* the 10 s line's counts (tests) */
uint64_t rd__hold_count(int why);

#ifdef __cplusplus
}
#endif

#endif
