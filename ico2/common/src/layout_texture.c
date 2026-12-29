#include "typedef.h"
#include "layout_texture.h"
#include "debug.h"
#include "StageManager.h"
#include "gflag.h"
#include "layout_action.h"
#include <string.h>
#include <stdlib.h>
#include "debug_exception.h"
#include "tableSin.h"
#include "s_init.h"
#include <assert.h>
#include "charFileManager.h"
#include "main.h"

typedef struct { /* field names derived */
    unsigned char r;
    unsigned char g;
    unsigned char b;
    unsigned char a;
} SprCol; /* derived name */

/* .sdata: the continue screen's decided flag, which
   layout_action sets and op's countdown waits on; the two highlight colours;
   the current layout; the selected item; the item-select handler's flag; the
   fade state and type; lt_item_select_disable; the fade-end handler; the
   highlight blink's count and length. */
int lt_continue_selected = 0; /* derived name */

static unsigned char ltCursorColor[4] = {128, 128, 128, 127}; /* derived name */

static SprCol ltHighlightColor = {128, 128, 128, 127}; /* derived name */

int current_layout_id = 0;

static unsigned int ltCurrentItem = -1; /* derived name */

static int ltSelectFlag = 1; /* derived name */

static int fadeState = 0; /* derived name */

static int fadeType = 0; /* derived name */

int lt_item_select_disable = 0;

static ICO_WORD_PTR(LtSelectFn) fadeCallback = 0; /* derived name */

static unsigned int ltBlinkCount = 0; /* derived name */

static unsigned int ltBlinkLength = 0; /* derived name */

/* .sbss, nine words: the pad buttons of the last
   frame, the layout switched to and the fade state that follows the switch,
   the selection glow's flag, count and length, the frame of the last
   selection, and the switch fade's length and count. */
static int lastButton; /* derived name */

static int nextLayout; /* derived name */

static int nextFadeState; /* derived name */

static signed char glowOn; /* derived name */

static unsigned int glowCount; /* derived name */

static unsigned int glowLength; /* derived name */

static int selectFrame; /* derived name */

static unsigned int fadeLength; /* derived name */

static unsigned int fadeCount; /* derived name */

/* PC port: lt_item_select_disable as the last exec_layout_texture
   left it just before clearing it (lt_host_select_disabled) */
static int ltHostSelectDisabled;

#include "Texture.h"

/* PC port: the rows past the game's tables.  texLayout[80] and
   texProperty[436] are fixed-size runtime-loaded arrays with no free
   property row; the port's Settings rows live in an extension past their
   ends (port/ui/layout_ext.h), which this file's lookups fall through to.
   The texture initialisation below walks the stages' layout ranges, which
   never reach an extension index, and keeps the plain arrays. */

#include "layout_ext.h"
#include "frameDependSequence.h"

/* PC port: the Settings menu's port layouts and the game rows that lead
   to them (port/ui/settings.h), built once the tables are loaded */
void ui_settings_install(void);

#define LT_LAYOUT(i) (*lt_ext_layout(i))
#define LT_PROP(i) (*lt_ext_prop(i))
/* PC port: Triangle follows the selected row's left link back; with
   [game] circle_back on, Circle does too (layout_ext.h lt_ext_back_buttons;
   0x10 alone when it is off) */
#define LT_BACK_BUTTONS lt_ext_back_buttons()

static void default_item_select(int no);

/* The sprite rectangle the gif helpers take: origin and size, in 1/16 pixels. */
typedef struct { /* field names derived */
    int x;
    int y;
    int w;
    int h;
} SprRect; /* derived name */

/* the screen rectangle lt_draw_primary_sprite draws, in 1/16 pixels: 640 x 226
   pixels centred on the origin */
static const SprRect primarySpriteRect = {-5120, -1808, 10240, 3616}; /* derived name */

#ifdef ICO_RD

/* PC port: the 2D layer is a centred 4:3 box, but a layout's
   primary sprite is a full-frame backdrop and so is an item whose 640-grid
   rect spans the grid (the pause and End Game bars).  Both are drawn between
   gif_FullFrameBegin and gif_FullFrameEnd (GifPacket.h): the 640-grid helpers
   then scale x by the native frame width / 640 and the window build tags the
   primitives RD_SPACE_FULLFRAME.  Decided on the layout's data, never on
   pixels.  Only x is scaled and the UV kept, which is the picture
   extended: every spanning item of the shipped tables (the bars at grid
   lines 0 and 200, 640 x 70 and 640 x 60, texProperty 178/179 to 431/432
   in layouts 17 to 64) samples the single texel (10, 110) of
   text/menu_*_01.tm2 (texW = texH = 1), a flat colour, so stretching it
   is drawing more of it; the primary sprite is untextured. */
extern void gif_FullFrameBegin(void);
extern void gif_FullFrameEnd(void);
/* PC port: GifHost.h's key of the decoder's primitives, so the
   presenter matches a row's sprites between ticks by the row (its
   texProperty entry) and blends their moves and fades */
extern void gif_HostDrawKey(const void *obj, int part, int ordinal);

#define LT_HOST_KEY(obj, part) gif_HostDrawKey((obj), (part), 0)
#define LT_FULL_BEGIN(full)                                                                        \
    if (full)                                                                                      \
    gif_FullFrameBegin()
#define LT_FULL_END(full)                                                                          \
    if (full)                                                                                      \
    gif_FullFrameEnd()
#else
#define LT_HOST_KEY(obj, part) ((void)0)
#define LT_FULL_BEGIN(full) ((void)0)
#define LT_FULL_END(full) ((void)0)
#endif

static void display_texture_fade_cancel_chk(int from, int to)
{
    short list1[256];
    short list2[256];
    int i, j;
    int k, l;
    int n1 = 0;
    int n2 = 0;

    for (i = from; i >= 0; i = LT_LAYOUT(i).link) {
        for (j = LT_LAYOUT(i).first; j < LT_LAYOUT(i).last; j++) {
            LtProperty *pr = &LT_PROP(j);

            pr->fade_cancel = 0;
            list1[n1++] = j;
        }
    }
    for (i = to; i >= 0; i = LT_LAYOUT(i).link) {
        for (j = LT_LAYOUT(i).first; j < LT_LAYOUT(i).last; j++) {
            LtProperty *pr = &LT_PROP(j);

            pr->fade_cancel = 0;
            list2[n2++] = j;
        }
    }
    for (k = 0; k < n1; k++) {
        LtProperty *p = &LT_PROP(list1[k]);

        for (l = 0; l < n2; l++) {
            LtProperty *q = &LT_PROP(list2[l]);

            if (p->texFileNo == q->texFileNo && p->texU == q->texU && p->texV == q->texV &&
                p->texW == q->texW && p->texH == q->texH && p->dispX == q->dispX &&
                p->dispY == q->dispY && p->dispW == q->dispW && p->dispH == q->dispH) {
                q->fade_cancel = 1;
                p->fade_cancel = 1;
            }
        }
    }
}

/* PC port: port/input/pad_host.c (Mirror mode: the menus' view of the stick) */
unsigned char ico_pad_menu_stick_x(unsigned char x);

void lt_analog2Pad(void)
{
    /* PC port: Mirror mode negates the stick's x for the flipped 3D
       picture, but the layouts are drawn unflipped, so their Left and
       Right take the stick as it was pushed (input.h ico_pad_menu_stick_x;
       the stick's byte itself is left as the frame gave it) */
    const unsigned char x = ico_pad_menu_stick_x(pad[0].ana[2]);

    if (pad[0].ana[3] < 20) {
        pad[0].now |= 0x1000;
        if ((lastButton & 0x1000) == 0) {
            pad[0].flags |= 0x1000;
        }
    }
    if (pad[0].ana[3] >= 236) {
        pad[0].now |= 0x4000;
        if ((lastButton & 0x4000) == 0) {
            pad[0].flags |= 0x4000;
        }
    }
    if (x < 20) {
        pad[0].now |= 0x8000;
        if ((lastButton & 0x8000) == 0) {
            pad[0].flags |= 0x8000;
        }
    }
    if (x >= 236) {
        pad[0].now |= 0x2000;
        if ((lastButton & 0x2000) == 0) {
            pad[0].flags |= 0x2000;
        }
    }
    lastButton = pad[0].now;
}

/* a file static (src/jimaku has a global of the same name and src/kanban a
   file static) */
static void display_texture(int no, LtProperty *e);

/* whether property item no is shown; the second range is a conditional
   expression */
static inline int lt_property_visible(int no) /* derived name */
{
    int vis = 1;

    if (PAL_JPNCNCHN_KOR(gFlagGameClear == 0 && current_layout_id == 58 && no >= 300 &&
                             (no < 308 || (no < 330 ? no >= 325 : 0)),
                         gFlagGameClear == 0 && current_layout_id == 55 && no >= 277 &&
                             (no < 285 || (no < 307 ? no >= 302 : 0)),
                         gFlagGameClear == 0 && current_layout_id == 55 && no >= 271 &&
                             (no < 279 || (no < 301 ? no >= 296 : 0)))) {
        vis = 0;
    }
    return vis;
}

static inline void lt_draw_layout(int no) /* derived name */
{
    int i = LT_LAYOUT(no).first;
    int last = LT_LAYOUT(no).last;

    for (; i < last; i++) {
        if (ICO_NTSCAUG6JUN26) {
            display_texture(no, &LT_PROP(i));
        } else {
            if (lt_property_visible(i)) {
                display_texture(no, &LT_PROP(i));
            }
        }
    }
}

/* lt_switch_layout's body as default_item_select's two call sites have it.
   The copies differ: the first site's else arm sets fadeState to 7 where the
   out-of-line function and the second site set 3. */
static inline void lt_switch_layout_7(int no) /* derived name */
{
    if ((fadeState == 2 && no != current_layout_id) || no == PAL_JPNKORCNCHN(62, 59)) {
        nextLayout = no;
        display_texture_fade_cancel_chk(current_layout_id, no);
        if (fadeType == 1) {
            fadeState = 5;
        } else {
            nextFadeState = 3;
            fadeState = 7;
        }
    }
}

static inline void lt_switch_layout_3_ntscaug6jun26(int no) /* derived name */
{
    if ((fadeState == 2 && no != current_layout_id) || no == 58) {
        nextLayout = no;
        display_texture_fade_cancel_chk(current_layout_id, no);
        if (fadeType == 1) {
            fadeState = 5;
        } else {
            fadeState = 3;
        }
    }
}

static inline void lt_switch_layout_3(int no) /* derived name */
{
    if (ICO_NTSCAUG6JUN26) {
        lt_switch_layout_3_ntscaug6jun26(no);
        return;
    }
    if ((fadeState == 2 && no != current_layout_id) || no == PAL_JPNKORCNCHN(62, 59)) {
        nextLayout = no;
        display_texture_fade_cancel_chk(current_layout_id, no);
        if (fadeType == 1) {
            fadeState = 5;
        } else {
            nextFadeState = 3;
            fadeState = 3;
        }
    }
}

static void default_item_select_ntsc(int no)
{
    LtProp *p = &LT_LAYOUT(no);
    LtProperty *e = &LT_PROP(p->curItem);
    int prev;

    if (p->curItem < 0) {
        return;
    }
    if (lt_item_select_disable != 0) {
        return;
    }
    if (fadeState != 2) {
        return;
    }
    if (fadeCallback == 0) {
        lt_analog2Pad();
        prev = p->curItem;
        if ((pad[0].flags & 0x1000) && e->upItem >= 0) {
            p->curItem = e->upItem;
        } else if ((pad[0].flags & 0x4000) && e->downItem >= 0) {
            p->curItem = e->downItem;
        } else if ((pad[0].flags & 0x8000) && e->leftItem >= 0) {
            p->curItem = e->leftItem;
        } else if ((pad[0].flags & 0x2000) && e->rightItem >= 0) {
            p->curItem = e->rightItem;
        }
        if (p->curItem != prev) {
            soundSeDefPlay(399, 0xFFFFFFFE, 0, 0);
        }
    } else {
        p->curItem = ((int (*)(int))fadeCallback)(p->curItem);
        fadeCallback = 0;
    }
    if (pad[0].flags & 0x40) {
        if (e->right >= 0) {
            if (fadeState == 2) {
                soundSeDefPlay(400, 0xFFFFFFFE, 0, 0);
                lt_switch_layout_3(e->right);
                return;
            }
        }
    }
    if (pad[0].flags & PAL_JPNKORCNCHN(LT_BACK_BUTTONS, 0x40)) {
        if (e->left >= 0) {
            if (fadeState == 2) {
                soundSeDefPlay(401, 0xFFFFFFFE, 0, 0);
                lt_switch_layout_3(e->left);
            }
        }
    }
}

static void default_item_select_jun26(int no)
{
    LtProp *p = &LT_LAYOUT(no);
    LtProperty *e = &LT_PROP(p->curItem);

    if (p->curItem < 0) {
        return;
    }
    if (lt_item_select_disable != 0) {
        return;
    }
    if (fadeCallback == 0) {
        if ((pad[0].flags & 0x1000) && e->upItem >= 0) {
            p->curItem = e->upItem;
        } else if ((pad[0].flags & 0x4000) && e->downItem >= 0) {
            p->curItem = e->downItem;
        } else if ((pad[0].flags & 0x8000) && e->leftItem >= 0) {
            p->curItem = e->leftItem;
        } else if ((pad[0].flags & 0x2000) && e->rightItem >= 0) {
            p->curItem = e->rightItem;
        }
    } else {
        p->curItem = ((int (*)(int))fadeCallback)(p->curItem);
        fadeCallback = 0;
    }

    if (pad[0].flags & 0x40) {
        if (e->right >= 0) {
            if (fadeState == 2) {
                ExecuteSEPackage(0, 91);
                lt_switch_layout_3(e->right);
                return;
            }
        }
    }
    if (pad[0].flags & LT_BACK_BUTTONS) {
        if (e->left >= 0) {
            if (fadeState == 2) {
                ExecuteSEPackage(0, 92);
                lt_switch_layout_3(e->left);
            }
        }
    }
}

static void default_item_select_aug6(int no)
{
    LtProp *p = &LT_LAYOUT(no);
    LtProperty *e = &LT_PROP(p->curItem);
    int prev;

    if (p->curItem < 0) {
        return;
    }
    if (lt_item_select_disable != 0) {
        return;
    }
    if (fadeState != 2) {
        return;
    }
    if (fadeCallback == 0) {
        lt_analog2Pad();
        prev = p->curItem;
        if ((pad[0].flags & 0x1000) && e->upItem >= 0) {
            p->curItem = e->upItem;
        } else if ((pad[0].flags & 0x4000) && e->downItem >= 0) {
            p->curItem = e->downItem;
        } else if ((pad[0].flags & 0x8000) && e->leftItem >= 0) {
            p->curItem = e->leftItem;
        } else if ((pad[0].flags & 0x2000) && e->rightItem >= 0) {
            p->curItem = e->rightItem;
        }
        if (p->curItem != prev) {
            soundSeDefPlay(399, 0xFFFFFFFE, 0, 0);
        }
    } else {
        p->curItem = ((int (*)(int))fadeCallback)(p->curItem);
        fadeCallback = 0;
    }

    if (pad[0].flags & 0x40) {
        if (e->right >= 0) {
            if (fadeState == 2) {
                soundSeDefPlay(400, 0xFFFFFFFE, 0, 0);
                lt_switch_layout_3(e->right);
                return;
            }
        }
    }
    if (pad[0].flags & PAL_JPNKORCNCHN(LT_BACK_BUTTONS, 0x40)) {
        if (e->left >= 0) {
            if (fadeState == 2) {
                soundSeDefPlay(401, 0xFFFFFFFE, 0, 0);
                lt_switch_layout_3(e->left);
            }
        }
    }
}

static void default_item_select(int no)
{
    if (ICO_JUN26) {
        default_item_select_jun26(no);
        return;
    }
    if (ICO_NTSC) {
        default_item_select_ntsc(no);
        return;
    }
    if (ICO_AUG6) {
        default_item_select_aug6(no);
        return;
    }
    LtProp *p = &LT_LAYOUT(no);
    LtProperty *e = &LT_PROP(p->curItem);
    int prev;

    if (p->curItem < 0) {
        return;
    }
    if (lt_item_select_disable != 0) {
        return;
    }
    if (fadeState != 2) {
        return;
    }
    if (fadeCallback == 0) {
        lt_analog2Pad();
        prev = p->curItem;
        if ((pad[0].flags & PAL_JPNKORCNCHN(0x50, 0x60)) == 0) {
            if ((pad[0].flags & 0x1000) && e->upItem >= 0) {
                p->curItem = e->upItem;
                while (!lt_property_visible(p->curItem)) {
                    p->curItem = LT_PROP(p->curItem).upItem;
                }
            } else if ((pad[0].flags & 0x4000) && e->downItem >= 0) {
                p->curItem = e->downItem;
                while (!lt_property_visible(p->curItem)) {
                    p->curItem = LT_PROP(p->curItem).downItem;
                }
            } else if ((pad[0].flags & 0x8000) && e->leftItem >= 0) {
                p->curItem = e->leftItem;
            } else if ((pad[0].flags & 0x2000) && e->rightItem >= 0) {
                p->curItem = e->rightItem;
            }
        }
        if (p->curItem != prev) {
            soundSeDefPlay(411, 0xFFFFFFFE, 0, 0);
            glowOn = 1;
            glowLength = (unsigned int)((60 - systemStatus[0] * 10) / systemStatus[1] * 0.25f);
            selectFrame = frame_count;
            glowCount = 0;
        }
    } else {
        p->curItem = ((int (*)(int))fadeCallback)(p->curItem);
        fadeCallback = 0;
    }

    e = &LT_PROP(p->curItem);
    if (pad[0].flags & PAL_JPNKORCNCHN(0x40, 0x20)) {
        if (e->right >= 0) {
            if (fadeState == 2) {
                soundSeDefPlay(412, 0xFFFFFFFE, 0, 0);
                lt_switch_layout_7(e->right);
                return;
            }
        }
    }
    if (pad[0].flags & PAL_JPNKORCNCHN(LT_BACK_BUTTONS, 0x40)) {
        if (e->left >= 0) {
            if (fadeState == 2) {
                soundSeDefPlay(413, 0xFFFFFFFE, 0, 0);
                lt_switch_layout_3(e->left);
            }
        }
    }
}

static inline void lt_reset_property_chain(int no) /* derived name */
{
    LtProp *p = &LT_LAYOUT(no);
    int i = p->link;

    while (i >= 0) {
        p = &LT_LAYOUT(i);
        p->curItem = p->defaultItem;
        p->procFirst = 1;
        i = p->link;
    }
}

/* the layout fade's state machine; fadeState is read and written as the
   file static itself, as in the rest of this TU */
static void texture_fading_ntscaug6jun26(LtProp *p)
{
    unsigned char *col = ltCursorColor;
    int *cur;

    switch (fadeType) {
    case 1:
        if (fadeState < 2) {
            if (fadeState >= 0) {
                fadeState = 2;
            }
        }
        break;
    case 0:
        switch (fadeState) {
        case 0:
            if (p->fadeInTime == 0.0f) {
                fadeState = 2;
            }
            break;
        case 3:
            if (p->fadeOutTime == 0.0f) {
                fadeState = 6;
                col[3] = 127;
            }
            break;
        }
        break;
    }
    switch (fadeState) {
    case 0:
        fadeState = 1;
        ltBlinkLength = (int)(p->fadeInTime * ((60 - systemStatus[0] * 10) / systemStatus[1]));
        ltBlinkCount = ltBlinkLength;
        /* fall through */
    case 1:
        col[3] = (ltBlinkLength - ltBlinkCount) * 127 / ltBlinkLength;
        ltBlinkCount--;
        if (ltBlinkCount == 0) {
            fadeState = 2;
        }
        break;
    case 2:
        col[3] = 127;
        break;
    case 3:
        fadeState = 4;
        ltBlinkLength = (int)(p->fadeOutTime * ((60 - systemStatus[0] * 10) / systemStatus[1]));
        ltBlinkCount = ltBlinkLength;
        break;
    case 4:
        col[3] = ltBlinkCount * 127 / ltBlinkLength;
        ltBlinkCount--;
        if (ltBlinkCount == 0) {
            fadeState = 5;
        }
        break;
    case 5:
        col[3] = 0;
        /* fall through */
    case 6:
        current_layout_id = nextLayout;
        cur = &LT_LAYOUT(current_layout_id).curItem;
        *cur = LT_LAYOUT(current_layout_id).defaultItem;
        ltSelectFlag = 1;
        fadeState = 0;
        if (LT_LAYOUT(current_layout_id).fadeInTime == 0.0f) {
            lt_item_select_disable = 1;
            fadeState = 2;
        }
        lt_reset_property_chain(current_layout_id);
        break;
    }
}

static void texture_fading(LtProp *p)
{
    if (ICO_NTSCAUG6JUN26) {
        texture_fading_ntscaug6jun26(p);
        return;
    }
    unsigned char *col = ltCursorColor;
    int *cur;

    switch (fadeType) {
    case 1:
        if (fadeState < 2) {
            if (fadeState >= 0) {
                fadeState = 2;
            }
        }
        break;
    case 0:
        switch (fadeState) {
        case 0:
            if (p->fadeInTime == 0.0f) {
                fadeState = 2;
            }
            break;
        case 3:
            if (p->fadeOutTime == 0.0f) {
                fadeState = 6;
                col[3] = 127;
            }
            break;
        }
        break;
    }
    switch (fadeState) {
    case 0:
        fadeState = 1;
        ltBlinkLength = (int)(p->fadeInTime * ((60 - systemStatus[0] * 10) / systemStatus[1]));
        ltBlinkCount = ltBlinkLength;
        /* fall through */
    case 1:
        col[3] = (ltBlinkLength - ltBlinkCount) * 127 / ltBlinkLength;
        ltBlinkCount--;
        if (ltBlinkCount == 0) {
            fadeState = 2;
        }
        break;
    case 2:
        col[3] = 127;
        break;
    case 7:
        fadeState = 8;
        fadeLength = (unsigned int)((60 - systemStatus[0] * 10) / systemStatus[1] * 0.25f);
        fadeCount = 0;
        /* fall through */
    case 8:
        if (++fadeCount >= fadeLength) {
            fadeState = nextFadeState;
        }
        break;
    case 3:
        fadeState = 4;
        ltBlinkLength = (int)(p->fadeOutTime * ((60 - systemStatus[0] * 10) / systemStatus[1]));
        ltBlinkCount = ltBlinkLength;
        break;
    case 4:
        col[3] = ltBlinkCount * 127 / ltBlinkLength;
        ltBlinkCount--;
        if (ltBlinkCount == 0) {
            fadeState = 5;
        }
        break;
    case 5:
        col[3] = 0;
        /* fall through */
    case 6:
        current_layout_id = nextLayout;
        cur = &LT_LAYOUT(current_layout_id).curItem;
        *cur = LT_LAYOUT(current_layout_id).defaultItem;
        ltSelectFlag = 1;
        fadeState = 0;
        if (LT_LAYOUT(current_layout_id).fadeInTime == 0.0f) {
            lt_item_select_disable = 1;
            fadeState = 2;
        }
        lt_reset_property_chain(current_layout_id);
        break;
    }
    if (glowOn != 0) {
        if (glowCount++ >= glowLength) {
            glowOn = 0;
        }
    }
}

/* GifPacket.h's entry points, which this TU does not include: its calls pass
   the sprites' z as a 32-bit unsigned int, where the header takes a long
   long */
extern void gif_StartPacketPri(int pri);
extern void gif_SetZTest(int on);
extern void gif_SetZWrite(int on);
extern void gif_SetAlpha(long long alpha, long long mode, long long fix);
/* The host passes z as GifPacket.c defines it: on the EE each argument has
   its own 64-bit register, so the narrower declaration only changed how the
   constant was loaded; on a host that passes arguments on the stack (i386)
   it shifts uv, col and prim by a word.  Only z's low 32 bits are used
   (GIF_XY), so the value is the same. */
extern void gif_SpriteSensitive(SprRect *r, long long z, SprRect *uv, SprCol *col, int prim);
extern void gif_EndPacket(void);
extern void gif_SpriteSensitiveOffset(SprRect *r, long long z, SprRect *uv, SprCol *col, int prim);
extern void gif_PointOffset(int *v, long long z, SprCol *col, int prim);
extern void gif_SetGsReg(long long reg, long long data);

/* PC port: the port row display_texture is drawing, whose glow is its
   label stretched like the texture sprite (port/ui/layout_ext.h), or a
   game row of the menu text table, whose words are drawn in
   the sheets' look where the sprite would be (port/ui/menu_text.h) */
static LtProperty *ltHostTextRow;

/* the pulsing highlight sprite, inlined three times by display_texture */
static inline void lt_glow_sprite(SprRect *box, SprRect *ofs, int r, int g, int b, float t, int dx,
                                  int dy, int full) /* derived name */
{
    SprRect rr = *box;
    SprCol c = {r, g, b, 127};
    float s = GetTableSin((short)ico_d2i(
        ico_dmul(ico_dmul(ico_f2d(t), ICO_D(3.1415926535897932)), ICO_D(10430.3779296875))));

    c.r = c.r * s;
    c.g = c.g * s;
    c.b = c.b * s;
    rr.x = rr.x - s * dx;
    rr.y = rr.y - s * dy;
    rr.w = rr.w + s * dx * 2;
    rr.h = rr.h + s * dy * 2;
    gif_SetAlpha(1, 5, 0);
    if (ltHostTextRow != 0) {
        lt_ext_draw_text_row(ltHostTextRow, (const int *)&rr, (const int *)ofs,
                             (const unsigned char *)&c, 1);
        return;
    }
    LT_FULL_BEGIN(full);
    gif_SpriteSensitiveOffset(&rr, 0xFFFFFF9B, ofs, &c, 1);
    LT_FULL_END(full);
}

/* a file static */
static void display_texture(int no, LtProperty *e)
{
    SprRect ofs;
    SprRect box;

    union { /* field names derived */
        int pt[2];
        SprCol col;
    } u;

    int sel;
    int i;
    int full; /* the item spans the grid: a full-frame item */
    /* PC port: a port row in a layout chained after the current one
       with no cursor of its own (the Settings entry rows after the Options
       and title rows) is selected and dimmed by the current layout's
       cursor, which the item links move onto it */
    int curNo = lt_ext_is_port_prop(e) && LT_LAYOUT(no).curItem < 0 ? current_layout_id : no;
#define LT_CUR_NO curNo

    ofs.x = (e->texU << 4) + 8;
    ofs.y = (e->texV << 4) + 8;
    ofs.w = e->texW << 4;
    ofs.h = e->texH << 4;

    box.w = e->dispW << 4;
    box.h = e->dispH << 3;
    if (box.w == 0) {
        box.w = ofs.w;
    }
    if (box.h == 0) {
        box.h = ofs.h >> 1;
    }
    if (e->centerX != 0) {
        box.x = (10240 - box.w) / 2 - 5120;
    } else {
        box.x = (e->dispX - 320) * 16;
    }
    box.y = (e->dispY - 113) * 16;
    full = lt_rect_spans_grid(box.x, box.w);

    sel = (e == &LT_PROP(LT_LAYOUT(LT_CUR_NO).curItem));
    /* the USA disc and the August 2001 preview sparkle every selected item, in grey */
    if (sel && lt_item_select_disable == 0 && fadeState == 2 &&
        (ICO_NTSCAUG6JUN26 || e->selectable == 0)) {
        SprCol pcol;

        memset(&pcol, 0, sizeof(pcol));
        if (ICO_NTSCAUG6JUN26) {
            pcol.r = 128;
            pcol.g = 128;
            pcol.b = 128;
        }
        pcol.a = 127;
        gif_StartPacketPri(11);
        gif_SetZTest(0);
        /* PC port: a full-frame item's sparkle points are scattered over
           the item as it is drawn, the native frame's width (the same
           count; at 4:3 the frame is the 4:3 box) */
        LT_FULL_BEGIN(full);
        for (i = 0; i < box.w * box.h / 1200; i++) {
            u.pt[0] = box.x + rand() % box.w;
            u.pt[1] = box.y + rand() % box.h;
            pcol.a = rand() % 127 + PAL_NTSCAUG6JUN26(0, 32);
            gif_PointOffset(u.pt, 0x800000, &pcol, 1);
        }
        LT_FULL_END(full);
        gif_EndPacket();
    }
    if (e->masked == 0) {
        int flag;

        flag = (e->upItem >= 0 || e->downItem >= 0 || e->leftItem >= 0 || e->rightItem >= 0 ||
                e->right >= 0 || e->left >= 0 || e->down >= 0 || e->up >= 0);
        /* PC port: a port row has no texture; its label is drawn where
           the sprite would be, with the same colour.  A port glyph row is
           the exception: it draws a game texture as the game's rows do.
           A game row of the menu text table is drawn the same way
           as text, its texture still transferred so the VRAM and packets
           are the texture path's */
        ltHostTextRow = lt_ext_is_text_row(e) ? e : 0;
        if (!lt_ext_is_port_prop(e))
            tex_TransTexture(e->texNo, 11);
        else if (ltHostTextRow == 0)
            /* a port glyph row: a game texture (layout_ext.h, the button
               glyphs), drawn as the game's own rows are */
            tex_TransTexture(lt_ext_glyph_tex_no(e), 11);

        gif_StartPacketPri(11);
        gif_SetZTest(0);
        gif_SetZWrite(0);
        gif_SetAlpha(1, 7, 0);
        if (ICO_NTSCAUG6JUN26) {
            /* the 2001 builds' sprite: inset at the top only, no filter register */
            box.y = box.y + 8;
            box.h = box.h - 8;
            ofs.h = ofs.h - 8;
        } else {
            box.y = box.y + 4;
            box.x = box.x + 4;
            gif_SetGsReg(20, 96);
            box.h = box.h - 16;
            ofs.h = ofs.h - 16;
            box.w = box.w - 16;
            ofs.w = ofs.w - 16;
        }
        if (e->fade_cancel == 0) {
            u.col = *(SprCol *)ltCursorColor;
        } else {
            u.col = *(SprCol *)&ltHighlightColor;
        }
        u.col.r = ~GlobalStageSetting.reductionCol[0];
        u.col.g = ~GlobalStageSetting.reductionCol[1];
        u.col.b = ~GlobalStageSetting.reductionCol[2];
        if (ICO_NTSCAUG6JUN26) {
            /* the 2001 builds store the reduced colour into the cursor or highlight
               colour itself and draw with it: no darkening, no dimming, no glow */
            if (e->fade_cancel == 0) {
                ltCursorColor[0] = u.col.r;
                ltCursorColor[1] = u.col.g;
                ltCursorColor[2] = u.col.b;
            } else {
                ltHighlightColor.r = u.col.r;
                ltHighlightColor.g = u.col.g;
                ltHighlightColor.b = u.col.b;
            }
        } else if (u.col.r < 120 || u.col.g < 120 || u.col.b < 120) {
            if (u.col.r >= 17) {
                u.col.r = u.col.r - 16;
            } else {
                u.col.r = 0;
            }
            if (u.col.g >= 17) {
                u.col.g = u.col.g - 16;
            } else {
                u.col.g = 0;
            }
            if (u.col.b >= 17) {
                u.col.b = u.col.b - 16;
            } else {
                u.col.b = 0;
            }
        }
        if (!ICO_NTSCAUG6JUN26 && LT_LAYOUT(LT_CUR_NO).curItem != e->ownerItem) {
            if (e->selectable != 0 && sel == 0 && (flag != 0 || e->ownerItem >= 0)) {
                u.col.r = u.col.r * 0.5f;
                u.col.g = u.col.g * 0.5f;
                u.col.b = u.col.b * 0.5f;
            }
        }
        LT_HOST_KEY(e, 0);
        if (ltHostTextRow != 0) {
            lt_ext_draw_text_row(e, (const int *)&box, (const int *)&ofs,
                                 (const unsigned char *)&u.col, 0);
        } else {
            LT_FULL_BEGIN(full);
            gif_SpriteSensitiveOffset(&box, 0xFFFFFF9B, &ofs, &u.col, 1);
            LT_FULL_END(full);
        }
        LT_HOST_KEY(e, 1); /* the glow sprites */

#undef LT_CUR_NO
        if (ICO_NTSCAUG6JUN26) {
        } else if (e->selectable != 0 && sel != 0 && fadeState == 8) {
            float t = (float)fadeCount / (float)fadeLength;

            lt_glow_sprite(&box, &ofs, 80, 80, 80, t, 55, 50, full);
            lt_glow_sprite(&box, &ofs, 30, 30, 30, t, 110, 100, full);
        } else if (e->selectable != 0 && sel != 0 && glowOn != 0) {
            lt_glow_sprite(&box, &ofs, 54, 80, 115, (float)glowCount / (float)glowLength, 32, 32,
                           full);
        }
        ltHostTextRow = 0;
        LT_HOST_KEY(0, 0);
        gif_SetZWrite(1);
        gif_EndPacket();
    }
}

static inline void lt_draw_primary_sprite(SprCol *col) /* derived name */
{
    SprRect r;

    gif_StartPacketPri(11);
    gif_SetZTest(0);
    gif_SetZWrite(0);
    gif_SetAlpha(1, 7, 0);
    r = primarySpriteRect;
#ifdef ICO_RD
    gif_FullFrameBegin();
#endif
    LT_HOST_KEY(&primarySpriteRect, 0);
    gif_SpriteSensitive(&r, 0xFFFFFFFF, (void *)0, col, 1);
    LT_HOST_KEY(0, 0);
#ifdef ICO_RD
    gif_FullFrameEnd();
#endif
    gif_SetZWrite(1);
    gif_SetZTest(1);
    gif_EndPacket();
}

static void display_primary_texture_layout_ntscaug6jun26(int no, int sel)
{
    SprCol col;
    LtProp *p = &LT_LAYOUT(no);

    col.r = (int)(p->colR * 255.0f);
    col.g = (int)(p->colG * 255.0f);
    col.b = (int)(p->colB * 255.0f);
    col.a = (int)(p->colA * 127.0f);
    lt_draw_primary_sprite(&col);
    if (p->proc != 0 && (fadeState == 1 || fadeState == 2)) {
        sel = p->proc(ltSelectFlag, sel);
        if (sel != -1) {
            lt_switch_layout_3(sel);
        }
        ltSelectFlag = 0;
    }
    texture_fading(p);
    lt_draw_layout(no);
}

static void display_primary_texture_layout(int no, int sel)
{
    if (ICO_NTSCAUG6JUN26) {
        display_primary_texture_layout_ntscaug6jun26(no, sel);
        return;
    }
    SprCol col;
    LtProp *p = &LT_LAYOUT(no);
    int m;
    int flag;

    col.r = (int)(p->colR * 255.0f);
    col.g = (int)(p->colG * 255.0f);
    col.b = (int)(p->colB * 255.0f);
    col.a = (int)(p->colA * 127.0f);
    lt_draw_primary_sprite(&col);
    if (p->proc != 0 && (fadeState == 1 || fadeState == 2)) {
        if (p->curItem >= 0) {
            m = LT_PROP(p->curItem).selectMode;
        } else {
            m = 0;
        }
        sel = p->proc(ltSelectFlag, sel);
        if (sel != -1) {
            flag = 0;
            if ((pad[0].flags & PAL_JPNKORCNCHN(0x40, 0x20)) != 0) {
                flag = m == 1;
            }
            if ((fadeState == 2 && sel != current_layout_id) || sel == PAL_JPNKORCNCHN(62, 59)) {
                nextLayout = sel;
                display_texture_fade_cancel_chk(current_layout_id, sel);
                if (fadeType == 1) {
                    fadeState = 5;
                } else {
                    nextFadeState = 3;
                    fadeState = flag ? 7 : 3;
                }
            }
        } else if ((pad[0].flags & PAL_JPNKORCNCHN(0x40, 0x20)) != 0) {
            if (m == 2) {
                nextFadeState = m;
                fadeState = 7;
            }
        }
        ltSelectFlag = 0;
    }
    texture_fading(p);
    lt_draw_layout(no);
}

void exec_layout_texture(void)
{
    int n = 0;
    int list[16];
    int ret = -1;
    LtProp *p;
    int v;
    int j;
    int k;

    if (!ICO_NTSCAUG6JUN26) {
        if (frame_count - selectFrame == 0 || frame_count - selectFrame == 1) {
            pad[0].flags = 0;
        }
    }
    p = &LT_LAYOUT(current_layout_id);
    for (;;) {
        for (j = p->first; j < p->last; j++) {
            LtProperty *e = &LT_PROP(j);

            e->masked = e->defaultMask;
        }
        if (p->link >= 0) {
            list[n++] = p->link;
            p = &LT_LAYOUT(p->link);
        } else {
            break;
        }
    }
    list[n] = -1;
    for (n--; n != -1; n--) {
        p = &LT_LAYOUT(list[n]);
        v = p->curItem;
        ltCurrentItem = v;
        if (p->proc != 0 && (fadeState == 1 || fadeState == 2)) {
            ret = p->proc(p->procFirst, ret);
            p->procFirst = 0;
            v = p->curItem;
        } else {
            ret = -1;
        }
        if (v >= 0 && lt_item_select_disable == 0) {
            default_item_select(list[n]);
        }
    }
    p = &LT_LAYOUT(current_layout_id);
    ltCurrentItem = p->curItem;
    display_primary_texture_layout(current_layout_id, ret);
    if (p->curItem >= 0 && lt_item_select_disable == 0) {
        default_item_select(current_layout_id);
    }
    for (k = 0; list[k] >= 0; k++) {
        lt_draw_layout(list[k]);
    }
    /* PC port: what this tick's procs decided, for the mouse
       pointer's tick before the next one (lt_host_select_disabled) */
    ltHostSelectDisabled = lt_item_select_disable;
    lt_item_select_disable = 0;
}

/* PC port: the menus' mouse pointer (port/ui/ui_mouse.c), which runs
   once a Main tick before the layouts.  Whether property row no is shown
   (lt_property_visible); whether the last tick's procs had the item select
   off (the title's card check, a list's wrap, a layout that switched with
   no fade-in): lt_item_select_disable itself is always 0 between ticks;
   and the cursor of layout no put on item, as default_item_select's pad
   move does (its sound and glow), without the frame of the move, so a
   click in the same tick is not cleared with the move's pad flags. */
int lt_host_property_visible(int no)
{
    return lt_property_visible(no);
}

int lt_host_select_disabled(void)
{
    return ltHostSelectDisabled;
}

void lt_host_point_item(int no, int item)
{
    LtProp *p = &LT_LAYOUT(no);

    if (item < 0 || p->curItem == item) {
        return;
    }
    p->curItem = item;
    soundSeDefPlay(411, 0xFFFFFFFE, 0, 0);
    glowOn = 1;
    glowLength = (unsigned int)((60 - systemStatus[0] * 10) / systemStatus[1] * 0.25f);
    glowCount = 0;
}

/* PC port: Skip the opening (ico2/script/src/op.c actOpDemo01, GL-14).
   Whether the boot's layout (PAL 7, la_boot_memory_card_check) has handed
   over to the scene layout it returns once kanbanBootEnd is set (PAL 55,
   la_game_demo: the switch is made in the tick after the end, the boot's
   layout having no fade-out) and that layout's fade-in (1 s) is done, so a
   lt_switch_layout asked for now is taken.  lt_switch_layout drops a
   request while a fade runs (fadeState != 2); the Start skip of the opening
   always finds this state, since the scene waits for its stream and 30
   ticks before it reads Start.  The boot layout is init_layout_texture's:
   7 on the European disc, 4 on every other (the Japanese program's discs
   and the North American disc and the 2001 previews alike).  Comparing
   against the Japanese program's 4 alone left the 2001 discs' check true
   while their boot layout was still up, so actOpDemo01_ntsc's title request
   came before the boot's hand-over and was dropped: the title without its
   menu (issue 160). */
int lt_host_boot_settled(void)
{
    return current_layout_id != PAL_JPNKORNTSCAUG6JUN26CNCHN(7, 4) && fadeState == 2;
}

/* init_textures_of_specified_property is a file static, as is
   ico2/common/src/kanban's function of the same name */
/* texProperty's texNo column, &texProperty[0].texNo */
#define D_0030D014 ((char *)&texProperty[0].texNo)

/* sce/'s string.h does not declare it */
extern char *strtok(char *s, const char *sep);

/* the Japanese build takes a const char *: the same code */
static inline char *lt_texture_base_name(char *src) /* derived name */
{
    /* the result points into it, so on the host it outlives the call */
    static char buf[256];
    char *p;
    char *t;

    p = buf;

    strcpy(buf, src);

    t = strtok(buf, "/");
    if (t != 0) {
        do {
            p = t;
            t = strtok(0, "/");
        } while (t != 0);
    }
    if ((t = strrchr(p, '.')) != 0) {
        *t = 0;
    }
    return p;
}

static inline int lt_texture_no_of_property_ntscaug6jun26(int idx) /* derived name */
{
    int n;
    const char *src; /* const in the Japanese build: the same code */
    char *name;
    int no;

    n = texProperty[idx].texFileNo;
    src = texFile[n].path;
    name = lt_texture_base_name(src);

    no = tex_GetTextureNo(name);

    if (no < 0) {
        debug_StdPrintfDummy("no texture loaded.(%s)\n", src);
        debug_assert(__FILE__, PAL_JUN26(1054, 981));
        __assert(__FILE__, PAL_JUN26(1054, 981), "0");
    }
    return no;
}

static inline int lt_texture_no_of_property(int idx) /* derived name */
{
    if (ICO_NTSCAUG6JUN26) {
        return lt_texture_no_of_property_ntscaug6jun26(idx);
    }
    int n;
    char *src; /* const in the Japanese build: the same code */
    char *name;
    int no;

    n = texProperty[idx].texFileNo;
    src = texFile[n].path;
    name = lt_texture_base_name(src);

    no = tex_GetTextureNo(name);

    if (no < 0) {
        debug_StdPrintfDummy("no texture loaded.(%s)\n", src);
        debug_assert(__FILE__, 1287);
        __assert(__FILE__, 1287, "0");
    }
    return no;
}

static void init_textures_of_specified_property(int first, int last)
{
    int i;
    int no;

    for (i = first; i < last; i++) {
        no = lt_texture_no_of_property(i);
        /* the EE's stride and texData-before-texNo offset are 32-bit only */
        texProperty[i].texNo = no;
        texProperty[i].texData = tex_GetTextureData(no);
        tex_SetSamplingType(texProperty[i].texData, 1, 1);
    }
}

static inline void lt_init_stage_textures(int stage) /* derived name */
{
    int i = stageData[stage].layoutFirst;
    int last = stageData[stage].layoutLast;

    for (; i < last; i++) {
        init_textures_of_specified_property(texLayout[i].first, texLayout[i].last);
    }
    ltCurrentItem = LT_LAYOUT(current_layout_id).defaultItem;
}

void init_layout_texture(int stage)
{
    ui_settings_install();
    fadeCallback = 0;
    if (stage == 1) {
        gflagInit();
        if (layout_boot_flag == 0) {
            current_layout_id = PAL_JPNKORNTSCAUG6JUN26CNCHN(7, 4);
        } else if (mpegPlayReturnStage == stage) {
            mpegPlayReturnStage = 0;
            if (stage_after_skipping_demo == 0xFFFFFFFE) {
                title_demo_mode = title_demo_mode ^ 1;
                current_layout_id = PAL_JPNKORNTSCAUG6JUN26CNCHN(13, 10);
            } else if (stage_after_skipping_demo == 0xFFFFFFFF) {
                current_layout_id = PAL_JPNKORNTSCAUG6JUN26CNCHN(10, 7);
                title_demo_mode = title_demo_mode ^ 1;
            } else {
                current_layout_id = PAL_JPNKORNTSCAUG6JUN26CNCHN(13, 10);
            }
        } else {
            current_layout_id = PAL_JPNKORNTSCAUG6JUN26CNCHN(13, 10);
        }
    } else {
        current_layout_id = PAL_JPNKORCNCHN_NTSCAUG6JUN26(54, 51, 50);
    }
    lt_init_stage_textures(stage);
    LT_LAYOUT(current_layout_id).curItem = LT_LAYOUT(current_layout_id).defaultItem;
    ltSelectFlag = 1;
    fadeState = 0;
    lt_reset_property_chain(current_layout_id);
}

inline void lt_switch_layout(int no)
{
    if ((fadeState == 2 && no != current_layout_id) ||
        no == PAL_JPNKORCNCHN_NTSCAUG6JUN26(62, 59, 58)) {
        nextLayout = no;
        display_texture_fade_cancel_chk(current_layout_id, no);
        if (fadeType == 1) {
            fadeState = 5;
        } else {
            if (!ICO_NTSCAUG6JUN26) {
                nextFadeState = 3;
            }
            fadeState = 3;
        }
    }
}

inline int lt_current_property_item(void)
{
    return ltCurrentItem;
}

inline int lt_link_layout(int dir)
{
    switch (dir) {
    case 0:
        return LT_PROP(lt_current_property_item()).right;
    case 1:
        return LT_PROP(lt_current_property_item()).left;
    case 2:
        return LT_PROP(lt_current_property_item()).down;
    case 3:
        return LT_PROP(lt_current_property_item()).up;
    }
    return -1;
}

inline int lt_prev_layout(int stage)
{
    current_layout_id = current_layout_id - 1;
    if (current_layout_id < stageData[stage].layoutFirst) {
        current_layout_id = stageData[stage].layoutLast - 1;
    }
    lt_switch_layout(current_layout_id);
    return current_layout_id;
}

inline int lt_next_layout(int stage)
{
    current_layout_id = current_layout_id + 1;
    if (current_layout_id >= stageData[stage].layoutLast) {
        current_layout_id = stageData[stage].layoutFirst;
    }
    lt_switch_layout(current_layout_id);
    return current_layout_id;
}

inline void lt_mask_property(int idx, int flag)
{
    LtProperty *p = &LT_PROP(idx);
    p->masked = flag & 1;
}

inline void lt_default_mask_property(int idx, int flag)
{
    LtProperty *p = &LT_PROP(idx);
    p->defaultMask = flag & 1;
}

inline int lt_fade_status(void)
{
    return fadeState;
}

inline void lt_set_item_select_func(ICO_WORD_PTR(LtSelectFn) val)
{
    fadeCallback = val;
}

inline void lt_set_fade_mode(int val)
{
    fadeType = val;
}
