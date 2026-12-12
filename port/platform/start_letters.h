/* start_letters.h: the title letters on the start-up screen, drawn from the
 * disc (docs/port/PLATFORM.md, "The start-up screen").
 *
 * The title's lettering is three models of the title stage, "I", "C" and
 * "O" (port/game/title_logo.c's list), each placed by a screen node of its
 * name in the title's stage animations (title_start.bga, title_loop.bga
 * and title_end.bga in the European disc's STGLOG.DF: the same places in
 * all three).  The letters are flat white: their one texture "white" is
 * 32 x 32 texels of one CLUT colour (255 255 255) and every vertex colour
 * is 255; the TM mark is part of "O", and the O's middle is a hole.  The
 * title adds two more models a letter, left out here (no glow): "<L>_f",
 * a square carrying the letter's flare texture (I_frare, C_frare,
 * O_frare_tm: a blurred letter, the greenish glow the title fades over the
 * letters), and "<L>_sd", in one material a soft rim along the letter's
 * edges (vertex colours from 153 at the edge to 0 outside, inside the O's
 * hole too) and in another a wide faint halo (63 and less), on "white".
 * The grey seen inside the O on the title is the backdrop through the
 * hole with the rim's and the flare's light on it.  Nothing of the game
 * runs when the start-up screen shows, so the port reads them itself, on a
 * worker, from the disc the port already knows (the image or the archive
 * of the last start), and draws them on the CPU into one picture for
 * start_screen_offer_picture:
 *
 *   1. the title's pack: the disc's boot ELF read for one record of its
 *      stage table, stageData[stage_title] (port/core/region.h
 *      stage_title; port/data/tables.h ico_tables_peek, the row's CRC-32
 *      checked), whose dataFile names the pack ("<name>" -> <name>.DF in
 *      DATA.DF's directory, as access.c GetDataFileName2 spells it); no
 *      table of the game is written;
 *   2. the models: the pack's members named I.p2o, C.p2o and O.p2o (any
 *      folder; the first of each in the pack's order), read through an
 *      IcoDfIndex of the worker's own (df_pack.h, the texture export's
 *      path) over the mount the start-up screen's readers share
 *      (port/data/early_disc.h); if the title's pack has none of them, the
 *      first folder of the whole index that holds all three (the rule
 *      ico_df_find_member answers by, which rd_mesh_test's strip order
 *      case checks against the European disc: object/sdf/st26a/model);
 *   3. the placement: in the same pack's BGA files, the first screen node
 *      (type 10: the model drawn unrotated at its position in the
 *      camera's view space, BgAnimation.c) named after each letter: its
 *      last key's position and scale, through its parents, LettersPlace
 *      (the rotation is reported, not applied).  A letter without one
 *      fails the step (the letters would be drawn on each other);
 *   4. the geometry (start_letters_parse_p2o): every strip of every part
 *      of the model as Packet.c pac_makeNormalStrip writes it (the
 *      position, the texture coordinates times the texture's scale, the
 *      vertex colour, 128 for none), in the order pac_HostStripOrder reads
 *      the title logo's five reordered strips (an order callback: the
 *      game's own table in the program, ico2/seki/src/Packet.c);
 *   5. the textures: each strip's texture by the name its part's texture
 *      table gives (the pack's *.tm2 member of that name), level 0 decoded
 *      as the renderer decodes it (texpack_walk_tim2, rdtex_decode);
 *   6. the picture (start_letters_draw): the title's view (below), the
 *      letters fitted into the centre box's shape (start_screen_layout
 *      at START_LETTERS_REF_W x _H) and capped at START_LETTERS_MAX_W x _H
 *      pixels, each pixel's coverage by
 *      port/ui's rasteriser (ui__raster_polys, the triangles turned to one
 *      winding so overlaps unite), its colour the texel times the vertex
 *      colour over 128 (the GS's modulate) sampled at the pixel's centre.
 *      The title draws the letters with an additive blend (Packet.c:
 *      Cs * FIX + Cd), so on the screen's black they are that colour: the
 *      picture holds it as straight alpha (alpha the brightest channel
 *      times the coverage, the colour divided by it), which over black
 *      is the same.  No flare, rim, backdrop or shadow; nothing invented.
 *
 * The view: a screen node's position is in the title camera's view space,
 * x to the right, y down (the GS's screen y: the letters sit at y -0.42,
 * above the screen's middle, as the title shows them, and the TM mark,
 * at the O's +x +y, at its lower right), z away from the camera; the
 * picture is that view's projection, x / z and y / z (the camera's focal
 * length scales the whole picture alike, so it is not read).  On the
 * European disc the letters stand at x -2.6, -0.1 and 2.4, y -0.42, z 6.25,
 * scale 1, each about 1 high: 5.75 : 1 from the I's left to the TM's
 * right, the padding alike (1024 x 178; the title spreads them so over its
 * 16:9 view; the centre box scales the picture down to fit).
 *
 * The cache: the picture in the user folder beside the application icon
 * (app_icon.h's icon/ folder), icon/letters-<disc id>.bin, keyed by the
 * disc id, START_LETTERS_VERSION and the size (the size rule's constants,
 * start_letters_size_rule, and the picture's w x h); a later start
 * loads it on the worker instead of reading the disc.  A file that is
 * damaged or of another key is ignored and written again.  It is the
 * user's own game-derived data, like the icon.
 *
 * Failure of any step (no disc known, a disc whose pack or models differ,
 * a read error, a model this reader does not understand) leaves the word
 * "ICO", with one log line naming the step and why; success logs one line
 * (from the disc or the cache, the size, the time taken).
 *
 * Threads: start_letters_begin, _reap, _screen_over and _shutdown on the
 * main thread, which also takes and gives back the worker's mount
 * (early_disc.h: mounting is not thread-safe, vfs.h); the reading, drawing
 * and caching on the
 * worker (ico_thread.h), which never blocks the start-up screen: the
 * picture is offered when it is ready (start_screen.h, any thread).
 */
#ifndef PORT_PLATFORM_START_LETTERS_H
#define PORT_PLATFORM_START_LETTERS_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus

extern "C" {
#endif

/* the picture's version: raised whenever the drawing changes, so the
   cache holds no picture an older drawing made */
#define START_LETTERS_VERSION 2u

/* the picture's size: the letters' shape fitted into the centre box of a
   START_LETTERS_REF_W x START_LETTERS_REF_H surface (the largest common
   screen: the renderer scales it down to the box of a smaller one), then
   capped at START_LETTERS_MAX_W x START_LETTERS_MAX_H; START_LETTERS_PAD
   of the letters' size is left clear on each side */
#define START_LETTERS_REF_W 3840
#define START_LETTERS_REF_H 2160
#define START_LETTERS_MAX_W 1024
#define START_LETTERS_MAX_H 512
#define START_LETTERS_PAD 0.02

/* a model with more than this is not the lettering (refused) */
#define START_LETTERS_MAX_VERTS 65536u
#define START_LETTERS_MAX_TEX 16

/* the three letters, in the picture's order */
#define START_LETTERS_COUNT 3
extern const char *const start_letters_names[START_LETTERS_COUNT];

/* --- the geometry ----------------------------------------------------------- */
typedef struct LettersVert {
    float x, y, z;  /* the model's position */
    float u, v;     /* the texture coordinates times the texture's scale */
    uint8_t rgb[3]; /* the vertex colour, 128 the GS's 1.0 */
    int16_t tex;    /* the texture slot, -1 none */
} LettersVert;

typedef struct LettersMesh {
    LettersVert *verts; /* malloc'd; three a triangle (no sharing) */
    uint32_t nTris;
    int nTex;
    char texName[START_LETTERS_MAX_TEX][132]; /* the part's texture table's names */
} LettersMesh;

/* Where the title's animation puts a letter: view = place + scale * model */
typedef struct LettersPlace {
    int found; /* a node of the letter's name was found */
    float pos[3], scale[3];
    float rot[3]; /* the last key's rotation, degrees: not applied (logged) */
} LettersPlace;

/* The reordered strips' rule (ico2/seki/include/Packet.h
   pac_HostStripOrder): the entry of a strip of num entries (position
   indices index[k * stride]) that vertex i reads; NULL: the disc's order */
typedef int (*LettersOrderFn)(const char *model, const short *index, int stride, int num, int i);

/* The p2o model file f (size bytes, as on the disc: offsets from its
   start; ico2/seki/include/DisplayP2O.h ObjHdr, ObjRec) into *out: 0, or
   -1 with the reason in why (not a p2o, an offset or index outside the
   file, too many vertices, no triangle).  out->verts is malloc'd
   (start_letters_mesh_free). */
int start_letters_parse_p2o(const uint8_t *f, size_t size, const char *model, LettersOrderFn order,
                            LettersMesh *out, char *why, size_t whySize);
void start_letters_mesh_free(LettersMesh *m);

/* The BGA file b (size bytes, ico2/seki/include/BgAnimation.h): for each
   name of names[0..n) not yet found in places[], its first screen node
   (type 10) of that name, placed by its last key through its parents.
   Returns the places found by this file; -1 when b is no BGA. */
int start_letters_parse_bga(const uint8_t *b, size_t size, const char *const *names, int n,
                            LettersPlace *places);

/* --- the picture ------------------------------------------------------------ */
typedef struct LettersImage {
    uint32_t w, h;
    uint8_t *rgba; /* w * h * 4, as rdtex_decode gives it (the alpha not read) */
} LettersImage;

/* the picture's size for letters whose view spans spanW x spanH
   world units (the centre box's shape, the cap, the padding) */
void start_letters_size(double spanW, double spanH, uint32_t *w, uint32_t *h);

/* The letters (meshes[i] placed by places[i], its texture slots' images
   images[i][slot], an image with rgba NULL: the slot untextured) drawn into
   a malloc'd w x h RGBA picture (straight alpha, rows from the top), its
   size from start_letters_size.  NULL with why when nothing would show (no
   triangle in view) or memory runs out.  *coverage (may be NULL): the
   pixels with any coverage. */
uint8_t *start_letters_draw(const LettersMesh *meshes, const LettersPlace *places,
                            const LettersImage (*images)[START_LETTERS_MAX_TEX], int n, uint32_t *w,
                            uint32_t *h, uint32_t *coverage, char *why, size_t whySize);

/* --- the cache -------------------------------------------------------------- */
/* "ICOLTRS1", u32 version (START_LETTERS_VERSION), u32 size rule
   (start_letters_size_rule), char discId[24], u32 w, u32 h, u64 XXH3-64 of
   the pixels, the pixels; little-endian.  The key: the disc, the version
   and the size (the size rule and the picture's w x h, which the rule
   gives from the disc's letters) */
#define START_LETTERS_CACHE_MAGIC "ICOLTRS1"
#define START_LETTERS_CACHE_HEAD 56u

/* a hash of the size rule's constants (START_LETTERS_REF_*, _MAX_*, _PAD) */
uint32_t start_letters_size_rule(void);

/* the file's bytes for a picture (malloc'd, *n its size), NULL on no memory */
uint8_t *start_letters_cache_encode(const char *discId, uint32_t w, uint32_t h, const uint8_t *rgba,
                                    size_t *n);
/* A file's bytes checked: 0 and *w, *h, *rgba (pointing into buf) when it
   is a picture of this disc, version and size rule; else -1 with why
   ("damaged", "another disc's", "another version's", "another size").
   wantW / wantH 0: any size the rule allows. */
int start_letters_cache_decode(const uint8_t *buf, size_t n, const char *discId, uint32_t wantW,
                               uint32_t wantH, uint32_t *w, uint32_t *h, const uint8_t **rgba,
                               char *why, size_t whySize);
/* <dir>/icon/letters-<discId>.bin into out: 0, or -1 when it does not fit */
int start_letters_cache_path(char *out, size_t size, const char *dir, const char *discId);

/* --- the disc ---------------------------------------------------------------- */
struct IcoVfs;

/* What a read gave, for the log and the tool */
typedef struct LettersReport {
    char step[24];  /* the failing step ("pack", "models", ...), "" on success */
    char why[200];  /* its reason */
    char pack[40];  /* the pack the models came from */
    char where[16]; /* "title pack" or "index" */
    int placed;     /* letters placed by the title's animation */
    float maxRot;   /* the largest settled rotation of a placed letter, degrees */
    uint32_t coverage;
} LettersReport;

/* Step 1: the title's pack ("STGLOG.DF"), named by the boot ELF's stage
   table (the region's table set, StgPre.dataFile of row stage_title of
   config/regions.txt's row `region`): 0, or -1 with rep's step and why.
   start_letters_pack.c: it links the table loader (port/data/tables.c and
   the descriptor sets). */
int start_letters_title_pack(struct IcoVfs *vfs, int region, char *pack, size_t size,
                             LettersReport *rep);

/* Steps 2 to 6 on a mount the caller holds (vfs; other threads may read it
   meanwhile: each read takes the mount's lock, vfs.h): the models in pack (a DATA.DF entry; NULL or not holding all three:
   the first folder of the index that does, reported as "index"), their
   places, textures and the picture (malloc'd, w x h straight alpha), or
   NULL with rep->step and rep->why set.  cancel (may be NULL) is read
   between the steps. */
uint8_t *start_letters_read_disc(struct IcoVfs *vfs, const char *pack, LettersOrderFn order,
                                 const volatile int *cancel, uint32_t *w, uint32_t *h,
                                 LettersReport *rep);

/* --- the job (the window build) ---------------------------------------------- */
/* Starts the worker once a run on the disc early_disc.h names, through the
   mount the start-up screen's readers share (ico_early_disc_acquire: the
   game's own when it is of that disc, else the one early mount the music
   shares; main_host.c: on Android before the window when the disc is
   already named, on every system after the game's mount).  userDir: the
   user folder (the cache).  No disc named, or the mount failing: one line,
   the word stays.  Any call after the first is ignored. */
void start_letters_begin(const char *userDir);
/* A finished worker joined and its mount given back (each draw of the
   renderer's start-up screen, window_start_view); nothing while it runs. */
void start_letters_reap(void);
/* The start-up screen is over (window_start_finish): a picture finished
   after this is dropped, not offered; a finished worker is joined and its
   mount given back. */
void start_letters_screen_over(void);
/* Asks a running worker to stop at its next step, waits for it and gives
   its mount back. */
void start_letters_shutdown(void);

#ifdef __cplusplus
}

#endif
#endif /* PORT_PLATFORM_START_LETTERS_H */
