/*
 * port/ui/settings_pads.c
 *
 * Options > Controls > Button pictures and the set in force once a frame
 * (settings_pads.h).
 */
#include "settings_pads.h"

#include <stdio.h>

#include "input.h"   /* ico_input_last_pad_kind */
#include "options.h" /* [input] button_pictures */
#include "pad_glyphs.h"
#include "strings.h"

_Static_assert(ICO_BUTTON_PICTURES_PLAYSTATION == ICO_PAD_GLYPHS_PLAYSTATION &&
                   ICO_BUTTON_PICTURES_XBOX == ICO_PAD_GLYPHS_XBOX &&
                   ICO_BUTTON_PICTURES_NINTENDO == ICO_PAD_GLYPHS_NINTENDO &&
                   ICO_BUTTON_PICTURES_WII_CLASSIC == ICO_PAD_GLYPHS_WII_CLASSIC &&
                   ICO_BUTTON_PICTURES_GAMECUBE == ICO_PAD_GLYPHS_GAMECUBE &&
                   ICO_BUTTON_PICTURES_JOYCON == ICO_PAD_GLYPHS_JOYCON &&
                   ICO_BUTTON_PICTURES_OUYA == ICO_PAD_GLYPHS_OUYA &&
                   ICO_BUTTON_PICTURES_DREAMCAST == ICO_PAD_GLYPHS_DREAMCAST &&
                   ICO_BUTTON_PICTURES_FIRST_XBOX == ICO_PAD_GLYPHS_FIRST_XBOX &&
                   ICO_BUTTON_PICTURES_PSP_VITA == ICO_PAD_GLYPHS_PSP_VITA &&
                   ICO_BUTTON_PICTURES_WII_REMOTE == ICO_PAD_GLYPHS_WII_REMOTE &&
                   ICO_BUTTON_PICTURES_WII_CLASSIC_PRO == ICO_PAD_GLYPHS_WII_CLASSIC_PRO &&
                   ICO_BUTTON_PICTURES_N64 == ICO_PAD_GLYPHS_N64 &&
                   ICO_BUTTON_PICTURES_XBOX_ONE == ICO_PAD_GLYPHS_XBOX_ONE &&
                   ICO_BUTTON_PICTURES_STADIA == ICO_PAD_GLYPHS_STADIA &&
                   ICO_BUTTON_PICTURES_LUNA == ICO_PAD_GLYPHS_LUNA &&
                   ICO_BUTTON_PICTURES_FIRE == ICO_PAD_GLYPHS_FIRE &&
                   ICO_BUTTON_PICTURES_PS4 == ICO_PAD_GLYPHS_PS4 &&
                   ICO_BUTTON_PICTURES_SHIELD == ICO_PAD_GLYPHS_SHIELD &&
                   ICO_BUTTON_PICTURES_COUNT == ICO_PAD_GLYPHS_COUNT,
               "the option's numbers are the pictures' styles");

static struct {
    int style;    /* the style last resolved, -1 before the first */
    int fromAuto; /* and whether Auto chose it */
    unsigned changes;
    unsigned char refusedLogged[ICO_BUTTON_PICTURES_COUNT];
} s_pads = {-1, 0, 0, {0}};

/* kept at the file's end (the full-pull pictures) */
static void fullPullFrame(void);
static void fullPullReset(void);
/* kept at the file's end (the buttons the pad lacks): 1 when they changed */
static int absentFrame(int style, int fromAuto);

int ui__pads_choice(void)
{
    const int c = ico_opt_button_pictures();

    if (c > ICO_BUTTON_PICTURES_PLAYSTATION && c < ICO_BUTTON_PICTURES_COUNT &&
        !pad_glyphs_set_complete(c)) {
        if (!s_pads.refusedLogged[c]) {
            s_pads.refusedLogged[c] = 1;
            fprintf(stderr, "controls: button pictures: %s is not a complete set: Auto\n",
                    pad_glyphs_style_name(c));
        }
        return ICO_BUTTON_PICTURES_AUTO;
    }
    return c;
}

/* Whether the controller bindings in force give Select to the touchpad's
   click (the default row is Back and the touchpad; a file that names
   [input.pad] select keeps its own sources, input_config.c) */
static int touchpadIsSelect(void)
{
    const IcoBindings *b = ico_input_live_bindings();

    for (int i = 0; i < ICO_BIND_MAX; i++) {
        if (b->gp[ICO_T_SELECT][i] == ICO_GP_TOUCHPAD) {
            return 1;
        }
    }
    return 0;
}

/* Auto's style: the last controller's kind (SDL's type tells five apart
   and the PlayStation 4 / 5 pads; the Stadia, Luna and NVIDIA SHIELD pads
   by their ids,
   pad_kind.h ico_pad_kind_of_ids); the Wii Classic Controller, Ouya,
   Dreamcast, first Xbox, PSP/Vita, Wii Remote, Wii Classic Controller Pro,
   Nintendo 64 and Amazon Fire sets never, they are chosen in Options (SDL
   has no type for them and no ids are known); nor the Xbox One / Series
   set (every Xbox pad is Auto's Xbox set).  The PlayStation 4 / 5 set is
   the disc's pictures with the touchpad on Select, so Auto takes it only
   while the touchpad is one of Select's controller buttons: with a Select
   row that leaves it out (Share or Create alone, another button) the
   touchpad would be pictured for a press that does nothing, and the pad
   gets the PlayStation set, whose Select is the disc's own picture
   (*ps45Plain 1 then, for the log) */
static int autoStyle(int *ps45Plain)
{
    const int k = ico_input_last_pad_kind();
    const int plain = k == ICO_PAD_KIND_PS45 && !touchpadIsSelect();
    const int s = k == ICO_PAD_KIND_XBOX                  ? ICO_PAD_GLYPHS_XBOX
                  : k == ICO_PAD_KIND_NINTENDO            ? ICO_PAD_GLYPHS_NINTENDO
                  : k == ICO_PAD_KIND_GAMECUBE            ? ICO_PAD_GLYPHS_GAMECUBE
                  : k == ICO_PAD_KIND_JOYCON              ? ICO_PAD_GLYPHS_JOYCON
                  : k == ICO_PAD_KIND_JOYCON_NO_SHOULDERS ? ICO_PAD_GLYPHS_JOYCON
                  : k == ICO_PAD_KIND_PS45 && !plain      ? ICO_PAD_GLYPHS_PS4
                  : k == ICO_PAD_KIND_STADIA              ? ICO_PAD_GLYPHS_STADIA
                  : k == ICO_PAD_KIND_LUNA                ? ICO_PAD_GLYPHS_LUNA
                  : k == ICO_PAD_KIND_SHIELD              ? ICO_PAD_GLYPHS_SHIELD
                                                          : ICO_PAD_GLYPHS_PLAYSTATION;

    if (ps45Plain != NULL) {
        *ps45Plain = plain;
    }
    return pad_glyphs_set_complete(s) ? s : ICO_PAD_GLYPHS_PLAYSTATION;
}

int ui_settings_pads_frame(void)
{
    const int c = ui__pads_choice();
    const int fromAuto = c == ICO_BUTTON_PICTURES_AUTO;
    int ps45Plain = 0;
    const int style = fromAuto ? autoStyle(&ps45Plain) : c;

    pad_glyphs_set_style(style);
    fullPullFrame();
    const int absentChanged = absentFrame(style, fromAuto);
    if (style != s_pads.style || fromAuto != s_pads.fromAuto || absentChanged) {
        s_pads.style = style;
        s_pads.fromAuto = fromAuto;
        s_pads.changes++;
        if (s_pads.changes <= 8 || s_pads.changes % 100 == 0) {
            fprintf(stderr, "controls: button pictures: %s (%s)%s%s, change %u\n",
                    pad_glyphs_style_name(style),
                    fromAuto ? "Auto, the last pad used" : "chosen in Options",
                    ps45Plain ? ": a PlayStation 4 / 5 pad whose touchpad is not one of Select's "
                                "controller buttons, so Select keeps the disc's picture"
                              : "",
                    pad_glyphs_absent() ? " without L1 and R1 (the Joy-Con's SL and SR are not "
                                          "shoulder buttons in its mapping: the disc's pictures)"
                                        : "",
                    s_pads.changes);
        }
    }
    return style;
}

const char *ui__pads_text(char *buf, unsigned size)
{
    const int c = ui__pads_choice();

    if (c == ICO_BUTTON_PICTURES_AUTO) {
        snprintf(buf, size, "%s (%s)", ui_str(UI_STR_VAL_AUTO),
                 pad_glyphs_style_name(autoStyle(NULL)));
        return buf;
    }
    return pad_glyphs_style_name(c);
}

void ui__pads_step(int dir)
{
    /* the row's order: Auto, then the styles in their order */
    enum { N = ICO_BUTTON_PICTURES_COUNT + 1 };

    int i = ui__pads_choice() + 1; /* Auto (-1) is 0 */

    for (int tries = 0; tries < N; tries++) {
        i = ((i + (dir < 0 ? -1 : 1)) % N + N) % N;
        if (i == 0 || pad_glyphs_set_complete(i - 1)) {
            break;
        }
    }
    ico_opt_set_button_pictures(i - 1);
    if (ico_opt_button_pictures_store() != 0) {
        fprintf(stderr, "controls: cannot write [input] button_pictures\n");
    }
    ui_settings_pads_frame();
}

unsigned ui__pads_changes(void)
{
    return s_pads.changes;
}

void ui__pads_reset(void)
{
    s_pads.style = -1;
    s_pads.fromAuto = 0;
    s_pads.changes = 0;
    for (int i = 0; i < ICO_BUTTON_PICTURES_COUNT; i++) {
        s_pads.refusedLogged[i] = 0;
    }
    fullPullReset();
}

/* ------------------------------------------------ the full-pull pictures

   A piece shows the picture of a trigger's full pull (pad_glyphs.h
   PAD_GLYPHS_SRC_L_FULL / _R_FULL) when Trigger stages is On, the last
   press came from a controller (input.h ico_input_last_press_from_pad: a
   key, a mouse button or a touch ends it) and the first controller source
   of the PS2 button the piece stands for is that trigger's full pull
   (lefttrigger_full / righttrigger_full); whatever the style in force and
   whatever the controller.  Otherwise the piece's override is cleared. */

/* each piece's PS2 button (pad_glyphs.h's order: LtExtGlyph's eight, then
   the stick presses and Select) and its name for the log */
static const struct {
    int target;
    const char *name;
} kFullPiece[PAD_GLYPHS_PIECES] = {
    {ICO_T_CROSS, "Cross"},   {ICO_T_CIRCLE, "Circle"},
    {ICO_T_SQUARE, "Square"}, {ICO_T_TRIANGLE, "Triangle"},
    {ICO_T_L1, "L1"},         {ICO_T_R1, "R1"},
    {ICO_T_L2, "L2"},         {ICO_T_R2, "R2"},
    {ICO_T_L3, "L3"},         {ICO_T_R3, "R3"},
    {ICO_T_SELECT, "Select"},
};

/* the log lines a run writes: the first UI_PADS_FULL_LOG_FIRST changes,
   then every UI_PADS_FULL_LOG_EVERY-th (a player who goes from the
   keyboard to the controller and back changes it at each switch) */
#define UI_PADS_FULL_LOG_FIRST 16u
#define UI_PADS_FULL_LOG_EVERY 100u

static struct {
    unsigned char src[PAD_GLYPHS_PIECES]; /* the override set, PAD_GLYPHS_SRC_* */
    unsigned changes;
    char line[192]; /* the last change's text (tests) */
} s_full;

/* why piece g shows no full-pull picture now: NULL when it shows src */
static const char *fullPullWhy(const IcoBindings *b, int g, int *src)
{
    const int first = ico_bindings_pad_first_source(b, kFullPiece[g].target);
    *src = first == ICO_GP_LTRIGGER_FULL   ? PAD_GLYPHS_SRC_L_FULL
           : first == ICO_GP_RTRIGGER_FULL ? PAD_GLYPHS_SRC_R_FULL
                                           : PAD_GLYPHS_SRC_NONE;
    if (*src == PAD_GLYPHS_SRC_NONE) {
        return "its first controller button is no full pull";
    }
    if (!b->trigger_stages) {
        return "Trigger stages Off";
    }
    if (!ico_input_last_press_from_pad()) {
        return "the keyboard, the mouse or the touch screen was used last";
    }
    return NULL;
}

static void fullPullFrame(void)
{
    const IcoBindings *b = ico_input_live_bindings();

    for (int g = 0; g < PAD_GLYPHS_PIECES; g++) {
        int src = PAD_GLYPHS_SRC_NONE;
        const char *why = fullPullWhy(b, g, &src);
        const int want = why == NULL ? src : PAD_GLYPHS_SRC_NONE;

        pad_glyphs_set_source_override(g, want);
        if (want == s_full.src[g]) {
            continue;
        }
        const int was = s_full.src[g];
        s_full.src[g] = (unsigned char)want;
        s_full.changes++;
        if (want != PAD_GLYPHS_SRC_NONE) {
            snprintf(s_full.line, sizeof(s_full.line),
                     "controls: button pictures: %s shows the full-pull %c picture (%s is its "
                     "first controller button, Trigger stages On)",
                     kFullPiece[g].name, want == PAD_GLYPHS_SRC_L_FULL ? 'L' : 'R',
                     want == PAD_GLYPHS_SRC_L_FULL ? "lefttrigger_full" : "righttrigger_full");
        } else {
            snprintf(s_full.line, sizeof(s_full.line),
                     "controls: button pictures: %s shows its own picture again, not the "
                     "full-pull %c picture (%s)",
                     kFullPiece[g].name, was == PAD_GLYPHS_SRC_L_FULL ? 'L' : 'R', why);
        }
        if (s_full.changes <= UI_PADS_FULL_LOG_FIRST ||
            s_full.changes % UI_PADS_FULL_LOG_EVERY == 0) {
            fprintf(stderr, "%s, change %u\n", s_full.line, s_full.changes);
        }
    }
}

static void fullPullReset(void)
{
    for (int g = 0; g < PAD_GLYPHS_PIECES; g++) {
        s_full.src[g] = PAD_GLYPHS_SRC_NONE;
        pad_glyphs_set_source_override(g, PAD_GLYPHS_SRC_NONE);
    }
    s_full.changes = 0;
    s_full.line[0] = '\0';
}

int ui__pads_full_pull(int glyph)
{
    return glyph >= 0 && glyph < PAD_GLYPHS_PIECES ? s_full.src[glyph] : PAD_GLYPHS_SRC_NONE;
}

unsigned ui__pads_full_changes(void)
{
    return s_full.changes;
}

const char *ui__pads_full_line(void)
{
    return s_full.line;
}

/* The buttons the pad in use lacks (pad_glyphs_set_absent): Auto's single
   Joy-Con whose mapping has no shoulder buttons (input.h
   ICO_PAD_KIND_JOYCON_NO_SHOULDERS: Android's SDL puts SL and SR on
   paddles, which the game does not read) shows no SL or SR picture on L1
   and R1, which no button of it presses; chosen in Options, the set shows
   every file it has.  1 when the mask changed. */
static int absentFrame(int style, int fromAuto)
{
    static unsigned s_was;
    const unsigned mask = fromAuto && style == ICO_PAD_GLYPHS_JOYCON &&
                                  ico_input_last_pad_kind() == ICO_PAD_KIND_JOYCON_NO_SHOULDERS
                              ? (1u << PAD_GLYPHS_L1) | (1u << PAD_GLYPHS_R1)
                              : 0u;

    pad_glyphs_set_absent(mask);
    if (mask == s_was) {
        return 0;
    }
    s_was = mask;
    return 1;
}
