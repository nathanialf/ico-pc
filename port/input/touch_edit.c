/*
 * port/input/touch_edit.c
 *
 * The touch overlay's layout edits and the layout editor (touch_edit.h):
 * the config text of one control's edit and back, the rails, and the
 * editor's state machine (fingers queued by the device layer and drained
 * once a Main tick, then the gamepad word). Plain C: no SDL, no libm, no
 * locale (the numbers are read and written by hand), nothing printed.
 *
 * The toolbar's spot: a strip along the region's top edge, over the
 * scene's sky rather than its middle. The offsets are place()'s table
 * (touch.c; L, T, Rt, B the region's edges, c its centre x, all in q),
 * checked on the smallest region fit() allows (W >= 114 and H >= 64;
 * SPLIT >= 58 left of the band and >= 40 right of it):
 *
 *   FULL and TABLETOP (TABLETOP's T is the band's bottom): ten cells of
 *   equal width, x L+3..Rt-3, y T+0.5..T+5.5: 10.8 q wide at W = 114,
 *   13.5 on a 141 q phone.
 *     - the top row of controls, L2 (L+3..L+15), the D-pad's Up key
 *       (L+25..L+33), Select (c-13..c-1), Start (c+1..c+13) and R2
 *       (Rt-15..Rt-3), all at y T+3..T+11: the strip covers 2.5 q of
 *       each and leaves 5.5 q below it to grab (the toolbar wins the hit
 *       test where they meet);
 *     - everything else starts at y T+11 or lower: L1 at T+13, the D-pad's
 *       Left and Right keys at T+11, R1's disc at B-50 >= T+14, the
 *       stick's ring at B-32; the look pad lies under the strip by design
 *       (an area, not a control).
 *   SPLIT: cut at the band, 3 q clear of it each side. The left side's
 *   span is >= 58 - 6 = 52 q, so it holds the six first cells (Done ..
 *   All) at >= 8.67 q each over L2, Up and Select. The right side's span
 *   is >= 40 - 6 = 34 q, so its four cells (the size readout .. Opacity
 *   +) are >= 8.5 q each in one row over Start and R2, the same 2.5 q
 *   deep. The second row (T+6..T+11, for a right side under 4 x 8 + 6 =
 *   38 q) is never needed on a region fit() allows; it would cover Start
 *   and R2 to their bottoms.
 *   The confirm strip of Reset takes Done .. All's span (SPLIT: the left
 *   side's cells) as three equal cells, so it is as clear.
 *   The hint line sits at the bottom, y B-4..B-1, below every control
 *   (Cross ends at B-4.5, the stick's ring at B-10): FULL and TABLETOP
 *   x L+35..Rt-35 (44 q at the minimum) between the stick's ring and
 *   Square; SPLIT on the wider side of the band, 3 q in from its edges.
 * test_toolbar_clear (test/touch_edit_test.c) asserts all of it over the
 * shape table and the smallest regions.
 *
 * The editor's rules: a finger down on the toolbar (or the strip) acts on
 * the key under it at once and does nothing more; on a control it selects
 * it (on nothing: deselects); moved ICO_TOUCH_EDIT_DRAG_MM q it drags the
 * control (clamped live as the layout clamps it), released it drops: the
 * anchors become the nearer edge on each axis, snapped to the grid's
 * multiples when Snap is on, and a drop whose shape covers the centre of
 * another control that takes touches (shown or Hidden; an Off one is left
 * out) springs back (refused). A second finger, anywhere,
 * while the first is down on a control pinches that control (selected
 * already by the first finger's down, no tap needed): scale x (distance
 * now / distance at the second finger's down), clamped, snapped to 0.05
 * on the release. The strip has no size keys (its size cell is a
 * readout); the gamepad's L2/R2 step the size by 0.1. Opacity steps are
 * 10 % down to 10 %, then Hidden, then Off (alpha_step; up the reverse,
 * Hidden coming back at 10 %). Size and opacity steps act on the selected
 * control, or with All on every one; a Hidden or Off control stays
 * selectable (its box is the layout's, drawn dashed) so it can be brought
 * back. A control the layout leaves out (L3 or R3 with its setting Off,
 * IcoTouchLayout.absent) is not in the editor at all: no box, no state in
 * the view, passed over by L1/R1, All's steps and the nudge, its edit kept
 * as it was (Reset still clears it, as it clears every control). Every change pushes the work before it on the undo stack
 * (8 deep, the oldest dropped); Undo pops. The look pad is outside the overlap and
 * refuse rules (it lies under buttons by design). A cancel (focus lost)
 * or a posture change drops a drag or pinch (the control back where the
 * gesture found it) and keeps every other edit.
 */
#include "touch_edit.h"

#include <string.h>

const float ico_touch_edit_grids[3] = {2.0f, 4.0f, 8.0f};

static const char *const s_ctlNames[ICO_TOUCH_CTL_COUNT] = {
    "dpad", "cross",  "circle", "square", "triangle", "r1",    "l1",  "l2",
    "r2",   "select", "start",  "l3",     "r3",       "stick", "look"};
static const char *const s_postureNames[ICO_TOUCH_POSTURES] = {"full", "split", "tabletop"};

void ico_touch_edits_defaults(IcoTouchEdits *e)
{
    memset(e, 0, sizeof(*e));
    e->snap = 1;
    e->grid = ICO_TOUCH_EDIT_GRID_DEFAULT;
}

int ico_touch_ctl_hideable(int ctl)
{
    return ctl >= 0 && ctl < ICO_TOUCH_CTL_COUNT;
}

const char *ico_touch_ctl_name(int ctl)
{
    return ctl >= 0 && ctl < ICO_TOUCH_CTL_COUNT ? s_ctlNames[ctl] : NULL;
}

int ico_touch_ctl_from_name(const char *name)
{
    int i;

    for (i = 0; name != NULL && i < ICO_TOUCH_CTL_COUNT; i++) {
        if (strcmp(name, s_ctlNames[i]) == 0) {
            return i;
        }
    }
    return -1;
}

const char *ico_touch_posture_name(int rule)
{
    return rule >= 0 && rule < ICO_TOUCH_POSTURES ? s_postureNames[rule] : NULL;
}

int ico_touch_posture_from_name(const char *name)
{
    int i;

    for (i = 0; name != NULL && i < ICO_TOUCH_POSTURES; i++) {
        if (strcmp(name, s_postureNames[i]) == 0) {
            return i;
        }
    }
    return -1;
}

unsigned int ico_touch_ctl_zones(int ctl)
{
    switch (ctl) {
    case ICO_TOUCH_CTL_DPAD:
        return (1u << ICO_TOUCH_B_UP) | (1u << ICO_TOUCH_B_DOWN) | (1u << ICO_TOUCH_B_LEFT) |
               (1u << ICO_TOUCH_B_RIGHT);
    case ICO_TOUCH_CTL_CROSS:
        return 1u << ICO_TOUCH_B_CROSS;
    case ICO_TOUCH_CTL_CIRCLE:
        return 1u << ICO_TOUCH_B_CIRCLE;
    case ICO_TOUCH_CTL_SQUARE:
        return 1u << ICO_TOUCH_B_SQUARE;
    case ICO_TOUCH_CTL_TRIANGLE:
        return 1u << ICO_TOUCH_B_TRIANGLE;
    case ICO_TOUCH_CTL_R1:
        return 1u << ICO_TOUCH_B_R1;
    case ICO_TOUCH_CTL_L1:
        return 1u << ICO_TOUCH_B_L1;
    case ICO_TOUCH_CTL_L2:
        return 1u << ICO_TOUCH_B_L2;
    case ICO_TOUCH_CTL_R2:
        return 1u << ICO_TOUCH_B_R2;
    case ICO_TOUCH_CTL_SELECT:
        return 1u << ICO_TOUCH_B_SELECT;
    case ICO_TOUCH_CTL_START:
        return 1u << ICO_TOUCH_B_START;
    case ICO_TOUCH_CTL_L3:
        return 1u << ICO_TOUCH_B_L3;
    case ICO_TOUCH_CTL_R3:
        return 1u << ICO_TOUCH_B_R3;
    default:
        return 0;
    }
}

/* --- numbers -------------------------------------------------------------- */

static long round_l(float v)
{
    return v >= 0.0f ? (long)(v + 0.5f) : -(long)(-v + 0.5f);
}

/* lo for a NaN */
static float clampf(float v, float lo, float hi)
{
    if (!(v >= lo)) {
        return lo;
    }
    return v > hi ? hi : v;
}

/* v to the nearest multiple of g (g > 0) */
static float snap_to(float v, float g)
{
    return g > 0.0f ? (float)round_l(v / g) * g : v;
}

/* --- the text ------------------------------------------------------------- */

typedef struct Out {
    char *buf;
    unsigned size, n;
} Out;

static void put_c(Out *o, char c)
{
    if (o->n + 1 < o->size) {
        o->buf[o->n++] = c;
        o->buf[o->n] = '\0';
    }
}

static void put_s(Out *o, const char *s)
{
    while (*s != '\0') {
        put_c(o, *s++);
    }
}

static void put_u(Out *o, unsigned long v)
{
    char d[24];
    int n = 0;

    do {
        d[n++] = (char)('0' + (int)(v % 10u));
        v /= 10u;
    } while (v != 0u && n < (int)sizeof(d));
    while (n > 0) {
        put_c(o, d[--n]);
    }
}

/* a token: its letter and v to hundredths, the fraction always two digits
   (fixed) or without its trailing zeros; a negative v writes a minus sign
   when neg (an offset out past the safe area), else it is written as 0 */
static void put_num(Out *o, char key, float v, int fixed, int neg)
{
    long h = round_l(v * 100.0f);
    long f;
    int minus = 0;

    if (h < 0) {
        if (neg) {
            h = -h;
            minus = 1;
        } else {
            h = 0;
        }
    }
    f = h % 100;
    if (o->n > 0) {
        put_c(o, ' ');
    }
    put_c(o, key);
    if (minus) {
        put_c(o, '-');
    }
    put_u(o, (unsigned long)(h / 100));
    if (fixed || f != 0) {
        put_c(o, '.');
        put_c(o, (char)('0' + (int)(f / 10)));
        if (fixed || f % 10 != 0) {
            put_c(o, (char)('0' + (int)(f % 10)));
        }
    }
}

const char *ico_touch_edit_text(const IcoTouchCtlEdit *c, char *buf, unsigned size)
{
    Out o;
    long pct;
    int sized;

    if (buf == NULL || size == 0) {
        return buf;
    }
    o.buf = buf;
    o.size = size;
    o.n = 0;
    buf[0] = '\0';
    if (c == NULL || !c->set) {
        put_s(&o, "default");
        return buf;
    }
    if (c->ax > ICO_TOUCH_ANCHOR_R || c->ay > ICO_TOUCH_ANCHOR_B) {
        /* no position to write: Hidden or Off at the default place, else
           nothing */
        put_s(&o, c->alpha > 0.0f ? "default" : c->active ? "hidden" : "off");
        return buf;
    }
    /* a Hidden or Off control with a position keeps it ("l4 t6 s1.00
       hidden"): shown again, it is where the player put it */
    put_num(&o, c->ax == ICO_TOUCH_ANCHOR_L ? 'l' : 'r', c->dx, 0, 1);
    put_num(&o, c->ay == ICO_TOUCH_ANCHOR_T ? 't' : 'b', c->dy, 0, 1);
    sized = c->w > 0.0f || c->h > 0.0f;
    if (c->w > 0.0f) {
        put_num(&o, 'w', c->w, 0, 0);
    }
    if (c->h > 0.0f) {
        put_num(&o, 'h', c->h, 0, 0);
    }
    if (!sized || round_l(c->scale * 100.0f) != 100) {
        put_num(&o, 's', c->scale, 1, 0);
    }
    pct = round_l(c->alpha * 100.0f);
    if (pct > 100) {
        pct = 100;
    }
    if (o.n > 0) {
        put_c(&o, ' ');
    }
    if (pct <= 0) {
        /* the word, never "o0" (which v0.8.5 and before wrote for Off) */
        put_s(&o, c->active || c->alpha > 0.0f ? "hidden" : "off");
        return buf;
    }
    put_c(&o, 'o');
    put_u(&o, (unsigned long)pct);
    return buf;
}

/* a plain decimal: digits, an optional point and digits; the whole string */
static int parse_num(const char *s, float *out)
{
    float v = 0.0f, scale = 1.0f;
    int digits = 0, ints = 0, point = 0;

    for (; *s != '\0'; s++) {
        if (*s >= '0' && *s <= '9') {
            if (point) {
                if (scale > 1e-6f) {
                    scale *= 0.1f;
                    v += (float)(*s - '0') * scale;
                }
            } else {
                if (++ints > 6) {
                    return -1; /* far out of every range */
                }
                v = v * 10.0f + (float)(*s - '0');
            }
            digits++;
        } else if (*s == '.' && !point) {
            point = 1;
        } else {
            return -1;
        }
    }
    if (digits == 0) {
        return -1;
    }
    *out = v;
    return 0;
}

#define RANGE_EPS 0.005f /* a value written to two decimals stays in range */

int ico_touch_edit_parse(IcoTouchCtlEdit *c, int ctl, const char *text)
{
    return ico_touch_edit_parse_format(c, ctl, text, ICO_TOUCH_EDIT_FORMAT);
}

enum { WORD_NONE = 0, WORD_DEFAULT, WORD_HIDDEN, WORD_OFF };

int ico_touch_edit_parse_format(IcoTouchCtlEdit *c, int ctl, const char *text, int format)
{
    IcoTouchCtlEdit e;
    char tok[32];
    int haveX = 0, haveY = 0, haveS = 0, haveO = 0, haveW = 0, haveH = 0, ntok = 0, word = 0;
    int nwords = 0, active;
    const int look = ctl == ICO_TOUCH_CTL_LOOK;
    const char *p = text;

    if (c == NULL) {
        return -1;
    }
    memset(c, 0, sizeof(*c));
    if (text == NULL || ctl < 0 || ctl >= ICO_TOUCH_CTL_COUNT) {
        return -1;
    }
    memset(&e, 0, sizeof(e));
    e.scale = 1.0f;
    e.alpha = 1.0f;
    for (;;) {
        unsigned n = 0;
        float v = 0.0f;
        int neg;

        while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') {
            p++;
        }
        if (*p == '\0') {
            break;
        }
        while (*p != '\0' && *p != ' ' && *p != '\t' && *p != '\r' && *p != '\n') {
            if (n + 1 >= sizeof(tok)) {
                return -1;
            }
            tok[n++] = *p++;
        }
        tok[n] = '\0';
        ntok++;
        if (strcmp(tok, "default") == 0 || strcmp(tok, "hidden") == 0 || strcmp(tok, "off") == 0) {
            word = tok[0] == 'd' ? WORD_DEFAULT : tok[0] == 'h' ? WORD_HIDDEN : WORD_OFF;
            nwords++;
            continue;
        }
        /* an offset may carry a minus sign (out past the safe area) */
        neg = (tok[0] == 'l' || tok[0] == 'r' || tok[0] == 't' || tok[0] == 'b') && tok[1] == '-';
        if (parse_num(tok + 1 + neg, &v) != 0) {
            return -1;
        }
        if (neg) {
            v = -v;
        }
        switch (tok[0]) {
        case 'l':
        case 'r':
            if (haveX++ || v < -ICO_TOUCH_EDIT_OFFSET_MAX || v > ICO_TOUCH_EDIT_OFFSET_MAX) {
                return -1;
            }
            e.ax = tok[0] == 'l' ? ICO_TOUCH_ANCHOR_L : ICO_TOUCH_ANCHOR_R;
            e.dx = v;
            break;
        case 't':
        case 'b':
            if (haveY++ || v < -ICO_TOUCH_EDIT_OFFSET_MAX || v > ICO_TOUCH_EDIT_OFFSET_MAX) {
                return -1;
            }
            e.ay = tok[0] == 't' ? ICO_TOUCH_ANCHOR_T : ICO_TOUCH_ANCHOR_B;
            e.dy = v;
            break;
        case 's':
            if (haveS++ || v < ICO_TOUCH_EDIT_SCALE_MIN - RANGE_EPS ||
                v > ICO_TOUCH_EDIT_SCALE_MAX + RANGE_EPS) {
                return -1;
            }
            e.scale = v;
            break;
        case 'o':
            if (haveO++ || v > 100.0f) {
                return -1;
            }
            e.alpha = v / 100.0f;
            break;
        case 'w':
        case 'h':
            if (!look || (tok[0] == 'w' ? haveW++ : haveH++) ||
                v < ICO_TOUCH_EDIT_LOOK_MIN - RANGE_EPS || v > ICO_TOUCH_EDIT_OFFSET_MAX) {
                return -1;
            }
            if (tok[0] == 'w') {
                e.w = v;
            } else {
                e.h = v;
            }
            break;
        default:
            return -1;
        }
    }
    if (ntok == 0 || nwords > 1 || (word == WORD_DEFAULT && ntok != 1) || (word != 0 && haveO)) {
        return -1; /* "default" stands alone; "hidden" or "off" once, with no o */
    }
    /* the state at opacity 0: format 2 (written since v0.8.6) reads "hidden"
       and "o0" as Hidden, "off" as Off; an older file's "hidden" and "o0"
       meant a control that was not drawn and did not work, so they read as
       Off there */
    active = format >= ICO_TOUCH_EDIT_FORMAT && word != WORD_OFF;
    if (word == WORD_DEFAULT) {
        return 0;
    }
    if (word != 0 && ntok == 1) {
        /* alone: at the default place */
        c->set = 1;
        c->ax = c->ay = ICO_TOUCH_ANCHOR_DEFAULT;
        c->scale = 1.0f;
        c->alpha = 0.0f;
        c->active = (unsigned char)active;
        return 0;
    }
    if (!haveX || !haveY) {
        return -1;
    }
    e.set = 1;
    if (word != 0) {
        e.alpha = 0.0f;
    }
    e.active = (unsigned char)(e.alpha > 0.0f || active);
    ico_touch_edit_sanitize(&e, ctl);
    *c = e;
    return 0;
}

void ico_touch_edit_sanitize(IcoTouchCtlEdit *c, int ctl)
{
    if (c == NULL || !c->set) {
        return;
    }
    c->set = 1;
    if (c->ax > ICO_TOUCH_ANCHOR_R) {
        c->ax = ICO_TOUCH_ANCHOR_DEFAULT;
    }
    if (c->ay > ICO_TOUCH_ANCHOR_B) {
        c->ay = ICO_TOUCH_ANCHOR_DEFAULT;
    }
    /* a negative offset lies past the safe area (the camera hole); a NaN is 0 */
    c->dx = clampf(c->dx != c->dx ? 0.0f : c->dx, -ICO_TOUCH_EDIT_OFFSET_MAX,
                   ICO_TOUCH_EDIT_OFFSET_MAX);
    c->dy = clampf(c->dy != c->dy ? 0.0f : c->dy, -ICO_TOUCH_EDIT_OFFSET_MAX,
                   ICO_TOUCH_EDIT_OFFSET_MAX);
    if (c->scale != c->scale) {
        c->scale = 1.0f; /* not a number */
    }
    c->scale = clampf(c->scale, ICO_TOUCH_EDIT_SCALE_MIN, ICO_TOUCH_EDIT_SCALE_MAX);
    if (c->alpha != c->alpha) {
        c->alpha = 1.0f; /* not a number */
    }
    /* a control that is drawn takes touches; one that is not is Hidden
       (active) or Off */
    c->active = c->alpha > 0.0f || c->active != 0;
    c->alpha = clampf(c->alpha, 0.0f, 1.0f);
    if (ctl == ICO_TOUCH_CTL_LOOK) {
        c->w =
            c->w > 0.0f ? clampf(c->w, ICO_TOUCH_EDIT_LOOK_MIN, ICO_TOUCH_EDIT_OFFSET_MAX) : 0.0f;
        c->h =
            c->h > 0.0f ? clampf(c->h, ICO_TOUCH_EDIT_LOOK_MIN, ICO_TOUCH_EDIT_OFFSET_MAX) : 0.0f;
    } else {
        c->w = c->h = 0.0f;
    }
}

void ico_touch_edits_reset(IcoTouchEdits *e, int rule)
{
    if (rule < 0) {
        memset(e->ctl, 0, sizeof(e->ctl));
    } else if (rule < ICO_TOUCH_POSTURES) {
        memset(e->ctl[rule], 0, sizeof(e->ctl[rule]));
    }
    e->gen++;
}

int ico_touch_edits_any(const IcoTouchEdits *e, int rule)
{
    int r, c;

    for (r = 0; r < ICO_TOUCH_POSTURES; r++) {
        if (rule >= 0 && r != rule) {
            continue;
        }
        for (c = 0; c < ICO_TOUCH_CTL_COUNT; c++) {
            if (e->ctl[r][c].set) {
                return 1;
            }
        }
    }
    return 0;
}

/* --- the toolbar ---------------------------------------------------------- */

static IcoTouchRect mkrect(float x, float y, float w, float h)
{
    IcoTouchRect r;

    r.x = x;
    r.y = y;
    r.w = w;
    r.h = h;
    return r;
}

_Static_assert(sizeof(((IcoTouchEditView *)0)->tb) == ICO_TOUCH_ED_TB_COUNT * sizeof(IcoTouchRect),
               "IcoTouchEditView.tb holds every toolbar cell");

#define TB_TOP 0.5f    /* the strip's top below the region's, q */
#define TB_H 5.0f      /* a cell's height, q */
#define TB_ROW2 6.0f   /* SPLIT's second row's top below the region's, q */
#define TB_MARGIN 3.0f /* from the region's sides and the band, q */
#define TB_CONFIRM 6   /* the toolbar cells the confirm strip lies over */

/* n strip cells from cell `from`, of equal width across x0..x1 at y */
static void strip_row(IcoTouchRect tb[ICO_TOUCH_ED_TB_COUNT], int from, int n, float x0, float x1,
                      float y, float h)
{
    const float w = n > 0 ? (x1 - x0) / (float)n : 0.0f;
    int i;

    for (i = 0; i < n; i++) {
        tb[from + i] = mkrect(x0 + (float)i * w, y, w, h);
    }
}

void ico_touch_edit_toolbar(const IcoTouchLayout *l, IcoTouchRect tb[ICO_TOUCH_ED_TB_COUNT],
                            IcoTouchRect confirm[ICO_TOUCH_ED_CF_COUNT])
{
    const IcoTouchRect R = l->region;
    const float q = l->unit, y0 = R.y + TB_TOP * q, h = TB_H * q, m = TB_MARGIN * q;
    float x0, x1, cw;
    int i, first = TB_CONFIRM;

    if (l->rule == ICO_TOUCH_RULE_SPLIT) {
        const float lx0 = R.x + m, lx1 = l->band.x - m;
        const float rx0 = l->band.x + l->band.w + m, rx1 = R.x + R.w - m;
        const float minW = ICO_TOUCH_ED_CELL_MIN * q;
        int nl = minW > 0.0f ? (int)((lx1 - lx0) / minW) : TB_CONFIRM, nr;

        /* the actions and All on the left side, size and opacity on the right */
        nl = nl > TB_CONFIRM ? TB_CONFIRM : nl < 1 ? 1 : nl;
        nr = ICO_TOUCH_ED_TB_COUNT - nl;
        strip_row(tb, 0, nl, lx0, lx1, y0, h);
        if (rx1 - rx0 >= (float)nr * minW) {
            strip_row(tb, nl, nr, rx0, rx1, y0, h);
        } else {
            const int n0 = (nr + 1) / 2;

            strip_row(tb, nl, n0, rx0, rx1, y0, h);
            strip_row(tb, nl + n0, nr - n0, rx0, rx1, R.y + TB_ROW2 * q, h);
        }
        first = nl;
    } else {
        strip_row(tb, 0, ICO_TOUCH_ED_TB_COUNT, R.x + m, R.x + R.w - m, y0, h);
    }
    /* Reset's three choices across the first cells */
    x0 = tb[0].x;
    x1 = tb[first - 1].x + tb[first - 1].w;
    cw = (x1 - x0) / (float)ICO_TOUCH_ED_CF_COUNT;
    for (i = 0; i < ICO_TOUCH_ED_CF_COUNT; i++) {
        confirm[i] = mkrect(x0 + (float)i * cw, y0, cw, h);
    }
}

void ico_touch_edit_hint_rect(const IcoTouchLayout *l, IcoTouchRect *hint)
{
    const IcoTouchRect R = l->region;
    const float q = l->unit, y = R.y + R.h - 4.0f * q, h = 3.0f * q;

    if (l->rule == ICO_TOUCH_RULE_SPLIT) {
        const float left = l->band.x - R.x, right = R.x + R.w - (l->band.x + l->band.w);

        if (left >= right) {
            *hint = mkrect(R.x + TB_MARGIN * q, y, left - 2.0f * TB_MARGIN * q, h);
        } else {
            *hint =
                mkrect(l->band.x + l->band.w + TB_MARGIN * q, y, right - 2.0f * TB_MARGIN * q, h);
        }
    } else {
        *hint = mkrect(R.x + 35.0f * q, y, R.w - 70.0f * q, h);
    }
}

/* --- shapes --------------------------------------------------------------- */

static int in_box(IcoTouchRect r, float x, float y)
{
    return x >= r.x && x <= r.x + r.w && y >= r.y && y <= r.y + r.h;
}

/* the smallest rect holding a and b */
static IcoTouchRect span(IcoTouchRect a, IcoTouchRect b)
{
    float x0 = a.x < b.x ? a.x : b.x, y0 = a.y < b.y ? a.y : b.y;
    float x1 = a.x + a.w > b.x + b.w ? a.x + a.w : b.x + b.w;
    float y1 = a.y + a.h > b.y + b.h ? a.y + a.h : b.y + b.h;

    return mkrect(x0, y0, x1 - x0, y1 - y0);
}

/* the one button zone a control is, -1 for the D-pad, the stick, the look pad */
static int zone_of(int ctl)
{
    unsigned int m = ico_touch_ctl_zones(ctl);
    int z;

    if (ctl == ICO_TOUCH_CTL_DPAD) {
        return -1;
    }
    for (z = 0; z < ICO_TOUCH_BUTTONS; z++) {
        if (m == 1u << z) {
            return z;
        }
    }
    return -1;
}

static int is_round(int ctl)
{
    return (ctl >= ICO_TOUCH_CTL_CROSS && ctl <= ICO_TOUCH_CTL_R1) || ctl == ICO_TOUCH_CTL_L3 ||
           ctl == ICO_TOUCH_CTL_R3;
}

/* a control the layout leaves out (its setting Off, touch.h
   ico_touch_gate_absent): no box to pick, no step or nudge reaches it, so
   its edit stays as the file has it */
static int ctl_absent(const IcoTouchLayout *l, int ctl)
{
    return ctl >= 0 && ctl < ICO_TOUCH_CTL_COUNT && (l->absent & (1u << ctl)) != 0;
}

/* each control's bounding box on l: the D-pad's cross, a round button's
   square, the stick's 2 R square at home, the look pad's rect */
static IcoTouchRect ctl_box(const IcoTouchLayout *l, int ctl)
{
    const int z = zone_of(ctl);

    if (ctl == ICO_TOUCH_CTL_DPAD) {
        return span(span(l->button[ICO_TOUCH_B_UP].rect, l->button[ICO_TOUCH_B_DOWN].rect),
                    span(l->button[ICO_TOUCH_B_LEFT].rect, l->button[ICO_TOUCH_B_RIGHT].rect));
    }
    if (ctl == ICO_TOUCH_CTL_STICK) {
        return mkrect(l->stickHomeX - l->stickR, l->stickHomeY - l->stickR, 2.0f * l->stickR,
                      2.0f * l->stickR);
    }
    if (ctl == ICO_TOUCH_CTL_LOOK) {
        return l->lookArea;
    }
    return z >= 0 ? l->button[z].rect : mkrect(0.0f, 0.0f, 0.0f, 0.0f);
}

/* an Off control: outside the overlap and refuse rules (a Hidden one is
   inside them: it still takes touches, so covering it would press it) */
static int ctl_off(const IcoTouchLayout *l, int ctl)
{
    return ico_touch_ctl_state(l, ctl) == ICO_TOUCH_OFF;
}

/* a disc (x, y the centre, w the radius) or a rect */
typedef struct Prim {
    int disc;
    float x, y, w, h;
} Prim;

/* a control's shape in its box: the D-pad two bars (its cross, the hole in
   the middle counted in), a round button or the stick a disc, the rest the
   rect */
static int prims(int ctl, IcoTouchRect b, Prim p[2])
{
    memset(p, 0, 2 * sizeof(Prim));
    if (ctl == ICO_TOUCH_CTL_DPAD) {
        const float k = b.w / 3.0f;

        p[0].x = b.x;
        p[0].y = b.y + k;
        p[0].w = b.w;
        p[0].h = k;
        p[1].x = b.x + k;
        p[1].y = b.y;
        p[1].w = k;
        p[1].h = b.h;
        return 2;
    }
    if (is_round(ctl) || ctl == ICO_TOUCH_CTL_STICK) {
        p[0].disc = 1;
        p[0].x = b.x + 0.5f * b.w;
        p[0].y = b.y + 0.5f * b.h;
        p[0].w = 0.5f * b.w;
        return 1;
    }
    p[0].x = b.x;
    p[0].y = b.y;
    p[0].w = b.w;
    p[0].h = b.h;
    return 1;
}

static int prim_has(const Prim *p, float x, float y)
{
    if (p->disc) {
        return (x - p->x) * (x - p->x) + (y - p->y) * (y - p->y) <= p->w * p->w;
    }
    return in_box(mkrect(p->x, p->y, p->w, p->h), x, y);
}

/* the two share a point */
static int prim_touch(const Prim *a, const Prim *b)
{
    if (a->disc && b->disc) {
        const float dx = a->x - b->x, dy = a->y - b->y, r = a->w + b->w;

        return dx * dx + dy * dy <= r * r;
    }
    if (a->disc || b->disc) {
        const Prim *d = a->disc ? a : b, *r = a->disc ? b : a;
        const float px = clampf(d->x, r->x, r->x + r->w), py = clampf(d->y, r->y, r->y + r->h);

        return (px - d->x) * (px - d->x) + (py - d->y) * (py - d->y) <= d->w * d->w;
    }
    return a->x <= b->x + b->w && b->x <= a->x + a->w && a->y <= b->y + b->h && b->y <= a->y + a->h;
}

static int shapes_touch(int ca, IcoTouchRect a, int cb, IcoTouchRect b)
{
    Prim pa[2], pb[2];
    int na = prims(ca, a, pa), nb = prims(cb, b, pb), i, j;

    for (i = 0; i < na; i++) {
        for (j = 0; j < nb; j++) {
            if (prim_touch(&pa[i], &pb[j])) {
                return 1;
            }
        }
    }
    return 0;
}

/* 1 << ctl for each control that takes touches (shown or Hidden) whose
   shape shares a point with another such control's (the look pad left out) */
static unsigned int overlap_mask(const IcoTouchLayout *l)
{
    IcoTouchRect b[ICO_TOUCH_CTL_COUNT];
    unsigned int m = 0;
    int i, j;

    for (i = 0; i < ICO_TOUCH_CTL_COUNT; i++) {
        b[i] = ctl_box(l, i);
    }
    for (i = 0; i < ICO_TOUCH_CTL_LOOK; i++) {
        if (ctl_off(l, i)) {
            continue;
        }
        for (j = i + 1; j < ICO_TOUCH_CTL_LOOK; j++) {
            if (!ctl_off(l, j) && shapes_touch(i, b[i], j, b[j])) {
                m |= (1u << i) | (1u << j);
            }
        }
    }
    return m;
}

/* the shape of ctl centred at (cx, cy) in a w x h box covers the centre of
   another control of l that takes touches (shown or Hidden; the look pad on
   neither side) */
static int covers(const IcoTouchLayout *l, int ctl, float cx, float cy, float w, float h)
{
    Prim p[2];
    int n, i, o;

    if (ctl == ICO_TOUCH_CTL_LOOK) {
        return 0;
    }
    n = prims(ctl, mkrect(cx - 0.5f * w, cy - 0.5f * h, w, h), p);
    for (o = 0; o < ICO_TOUCH_CTL_LOOK; o++) {
        IcoTouchRect b;

        if (o == ctl || ctl_off(l, o)) {
            continue;
        }
        b = ctl_box(l, o);
        for (i = 0; i < n; i++) {
            if (prim_has(&p[i], b.x + 0.5f * b.w, b.y + 0.5f * b.h)) {
                return 1;
            }
        }
    }
    return 0;
}

/* --- placing an edit ------------------------------------------------------ */

static int edits_differ(const IcoTouchEdits *a, const IcoTouchEdits *b)
{
    int r, c;

    if (a->snap != b->snap || a->grid != b->grid) {
        return 1;
    }
    for (r = 0; r < ICO_TOUCH_POSTURES; r++) {
        for (c = 0; c < ICO_TOUCH_CTL_COUNT; c++) {
            const IcoTouchCtlEdit *x = &a->ctl[r][c], *y = &b->ctl[r][c];

            if (x->set != y->set) {
                return 1;
            }
            if (x->set && (x->ax != y->ax || x->ay != y->ay || x->dx != y->dx || x->dy != y->dy ||
                           x->scale != y->scale || x->alpha != y->alpha || x->active != y->active ||
                           x->w != y->w || x->h != y->h)) {
                return 1;
            }
        }
    }
    return 0;
}

/* where the edit puts ctl's centre on l (the layout's clamp; the box size
   in *w, *h) */
static void edit_centre(const IcoTouchLayout *l, int ctl, const IcoTouchCtlEdit *c, float *cx,
                        float *cy, float *w, float *h)
{
    const IcoTouchRect R = l->region, b = ctl_box(l, ctl);
    const float q = l->unit;
    const int look = ctl == ICO_TOUCH_CTL_LOOK;

    ico_touch_edit_box_size(l, ctl, c, w, h);
    *cx = b.x + 0.5f * b.w;
    *cy = b.y + 0.5f * b.h;
    if (c->set && c->ax == ICO_TOUCH_ANCHOR_L) {
        *cx = R.x + c->dx * q + (look ? 0.5f * *w : 0.0f);
    } else if (c->set && c->ax == ICO_TOUCH_ANCHOR_R) {
        *cx = R.x + R.w - c->dx * q - (look ? 0.5f * *w : 0.0f);
    }
    if (c->set && c->ay == ICO_TOUCH_ANCHOR_T) {
        *cy = R.y + c->dy * q + (look ? 0.5f * *h : 0.0f);
    } else if (c->set && c->ay == ICO_TOUCH_ANCHOR_B) {
        *cy = R.y + R.h - c->dy * q - (look ? 0.5f * *h : 0.0f);
    }
    ico_touch_edit_clamp_ctl(l, c, cx, cy, *w, *h); /* as apply_one clamps it */
}

/* c's anchors and offsets for a w x h box centred at (cx, cy): the nearer
   edge of R on each axis, snapped to grid with snap */
static void set_offsets(IcoTouchCtlEdit *c, IcoTouchRect R, float q, float cx, float cy, float ex,
                        float ey, int snap, float grid)
{
    const float dl = (cx - ex - R.x) / q, dr = (R.x + R.w - cx - ex) / q;
    const float dt = (cy - ey - R.y) / q, db = (R.y + R.h - cy - ey) / q;

    c->ax = dl <= dr ? ICO_TOUCH_ANCHOR_L : ICO_TOUCH_ANCHOR_R;
    c->dx = dl <= dr ? dl : dr;
    c->ay = dt <= db ? ICO_TOUCH_ANCHOR_T : ICO_TOUCH_ANCHOR_B;
    c->dy = dt <= db ? dt : db;
    if (snap) {
        c->dx = snap_to(c->dx, grid);
        c->dy = snap_to(c->dy, grid);
    }
}

/* ctl of e's posture rule placed with its w x h box centred at (cx, cy):
   clamped inside the bounds (the drop may lie past the safe area),
   anchored to the nearer edge on each axis, the offsets snapped to the grid
   with snap; offsets that come out at or inside the safe area are taken
   again from the box clamped inside the region, as the layout then clamps
   it (touch.c apply_one: v0.8.4's clamp), so the file holds where it shows;
   an unset control becomes set at scale 1, opacity 1 */
static void set_place(IcoTouchEdits *e, int rule, const IcoTouchLayout *l, int ctl, float cx,
                      float cy, float w, float h, int snap)
{
    IcoTouchCtlEdit *c = &e->ctl[rule][ctl];
    const IcoTouchRect R = l->region;
    const float q = l->unit;
    const int look = ctl == ICO_TOUCH_CTL_LOOK;
    const float ex = look ? 0.5f * w : 0.0f, ey = look ? 0.5f * h : 0.0f;

    if (!(q > 0.0f)) {
        return;
    }
    ico_touch_edit_clamp(l, &cx, &cy, w, h);
    if (!c->set) {
        memset(c, 0, sizeof(*c));
        c->set = 1;
        c->scale = 1.0f;
        c->alpha = 1.0f;
        c->active = 1;
    }
    if (look) {
        c->w = w / (q * c->scale);
        c->h = h / (q * c->scale);
    }
    set_offsets(c, R, q, cx, cy, ex, ey, snap, e->grid);
    if (!ico_touch_edit_outside(c)) {
        ico_touch_edit_clamp_ctl(l, c, &cx, &cy, w, h); /* the region's clamp */
        set_offsets(c, R, q, cx, cy, ex, ey, snap, e->grid);
    }
    ico_touch_edit_sanitize(c, ctl);
}

/* an unset control of e, or one set without a place (the file's "hidden"),
   set where l shows it (no snap): a change made to it then has a position
   to keep (a "hidden" control brought back would otherwise write "default"
   and come back at 100 %) */
static void ensure_set(IcoTouchEdits *e, int rule, const IcoTouchLayout *l, int ctl)
{
    const IcoTouchCtlEdit *c = &e->ctl[rule][ctl];

    if (!c->set || c->ax > ICO_TOUCH_ANCHOR_R || c->ay > ICO_TOUCH_ANCHOR_B) {
        const IcoTouchRect b = ctl_box(l, ctl);

        set_place(e, rule, l, ctl, b.x + 0.5f * b.w, b.y + 0.5f * b.h, b.w, b.h, 0);
    }
}

/* --- the undo stack and changes ------------------------------------------- */

static void push_undo(IcoTouchEditor *ed)
{
    if (ed->undos >= ICO_TOUCH_EDIT_UNDO) {
        memmove(&ed->undo[0], &ed->undo[1], sizeof(ed->undo[0]) * (ICO_TOUCH_EDIT_UNDO - 1));
        ed->undos = ICO_TOUCH_EDIT_UNDO - 1;
    }
    ed->undo[ed->undos++] = ed->work;
}

static int pop_undo(IcoTouchEditor *ed)
{
    unsigned int g = ed->work.gen;

    if (ed->undos <= 0) {
        return 0;
    }
    ed->work = ed->undo[--ed->undos];
    ed->work.gen = g + 1; /* newer than every layout built so far */
    return 1;
}

/* the work becomes *next when it differs: the old work pushed first */
static void commit(IcoTouchEditor *ed, const IcoTouchEdits *next)
{
    unsigned int g = ed->work.gen;

    if (!edits_differ(next, &ed->work)) {
        return;
    }
    push_undo(ed);
    ed->work = *next;
    ed->work.gen = g + 1;
    ed->lastChange = 1;
}

/* a change inside a gesture that pushed at its start */
static void touched(IcoTouchEditor *ed)
{
    ed->work.gen++;
    ed->lastChange = 1;
}

/* the controls a size or opacity step acts on: every one on l with All,
   else the selected one (none left out) */
static int targets(const IcoTouchEditor *ed, const IcoTouchLayout *l, int out[ICO_TOUCH_CTL_COUNT])
{
    int i, n = 0;

    if (ed->all) {
        for (i = 0; i < ICO_TOUCH_CTL_COUNT; i++) {
            if (!ctl_absent(l, i)) {
                out[n++] = i;
            }
        }
        return n;
    }
    if (ed->selected >= 0 && ed->selected < ICO_TOUCH_CTL_COUNT && !ctl_absent(l, ed->selected)) {
        out[0] = ed->selected;
        return 1;
    }
    return 0;
}

static void step_size(IcoTouchEditor *ed, const IcoTouchLayout *l, int dir)
{
    IcoTouchEdits next = ed->work;
    const long lo = round_l(ICO_TOUCH_EDIT_SCALE_MIN * 100.0f),
               hi = round_l(ICO_TOUCH_EDIT_SCALE_MAX * 100.0f);
    int t[ICO_TOUCH_CTL_COUNT], n = targets(ed, l, t), i;

    for (i = 0; i < n; i++) {
        IcoTouchCtlEdit *c = &next.ctl[ed->rule][t[i]];
        long p;

        ensure_set(&next, ed->rule, l, t[i]);
        p = round_l(c->scale * 100.0f) + 10 * dir;
        p = p < lo ? lo : p > hi ? hi : p;
        c->scale = (float)p / 100.0f;
        ico_touch_edit_sanitize(c, t[i]);
    }
    commit(ed, &next);
}

/* One opacity step of c. Down: 100 % .. 10 % by 10 (an opacity between
   the steps to the next one down, at least 10 %), then Hidden (alpha 0,
   still taking touches), then Off (neither), where it stays. Up the
   reverse: Off to Hidden, Hidden to 10 % (not the opacity it had before:
   the file keeps none for a control at 0), then by 10 up to 100 %. */
static void alpha_step(IcoTouchCtlEdit *c, int dir)
{
    long p = round_l(c->alpha * 100.0f);

    if (dir < 0) {
        if (!(c->alpha > 0.0f)) {
            c->active = 0; /* Hidden -> Off; Off stays */
            return;
        }
        if (p <= 10) {
            c->alpha = 0.0f; /* -> Hidden */
            c->active = 1;
            return;
        }
        p = p - 10 < 10 ? 10 : p - 10;
    } else {
        if (!(c->alpha > 0.0f) && !c->active) {
            c->active = 1; /* Off -> Hidden */
            return;
        }
        p = !(c->alpha > 0.0f) ? 10 : p + 10 > 100 ? 100 : p + 10;
    }
    c->alpha = (float)p / 100.0f;
    c->active = 1;
}

static void step_alpha(IcoTouchEditor *ed, const IcoTouchLayout *l, int dir)
{
    IcoTouchEdits next = ed->work;
    int t[ICO_TOUCH_CTL_COUNT], n = targets(ed, l, t), i;

    for (i = 0; i < n; i++) {
        IcoTouchCtlEdit *c = &next.ctl[ed->rule][t[i]];

        ensure_set(&next, ed->rule, l, t[i]);
        alpha_step(c, dir);
        ico_touch_edit_sanitize(c, t[i]);
    }
    commit(ed, &next);
}

/* the gamepad's nudge: the selected control one grid step along (sx, sy),
   across a vertical band in one step when the band stops it */
static void nudge(IcoTouchEditor *ed, const IcoTouchLayout *l, int sx, int sy)
{
    IcoTouchEdits next = ed->work;
    const int ctl = ed->selected;
    const IcoTouchRect band = ico_touch_clamp_band(l);
    float cx, cy, w, h, nx, ny;

    if (ctl < 0 || ctl >= ICO_TOUCH_CTL_COUNT || ctl_absent(l, ctl) || !(l->unit > 0.0f)) {
        return;
    }
    ensure_set(&next, ed->rule, l, ctl);
    edit_centre(l, ctl, &next.ctl[ed->rule][ctl], &cx, &cy, &w, &h);
    nx = cx + (float)sx * next.grid * l->unit;
    ny = cy + (float)sy * next.grid * l->unit;
    set_place(&next, ed->rule, l, ctl, nx, ny, w, h, next.snap);
    edit_centre(l, ctl, &next.ctl[ed->rule][ctl], &nx, &ny, &w, &h);
    if (sx != 0 && band.w > 0.0f && band.y <= l->bounds.y &&
        band.y + band.h >= l->bounds.y + l->bounds.h && (sx > 0 ? nx <= cx : nx >= cx)) {
        /* held at the hinge: to its far side */
        nx = sx > 0 ? band.x + band.w + 0.5f * w : band.x - 0.5f * w;
        if ((sx > 0) == (cx < band.x + 0.5f * band.w)) {
            set_place(&next, ed->rule, l, ctl, nx, cy, w, h, next.snap);
            edit_centre(l, ctl, &next.ctl[ed->rule][ctl], &nx, &ny, &w, &h);
        }
    }
    /* held at the safe area's edge with the bounds past it (a camera hole):
       the centre a grid step past that edge, so the offset comes out below 0
       and the control goes under the hole (a control whose offsets are at or
       inside the safe area stays inside it, touch.c apply_one) */
    if (sx != 0 && (sx > 0 ? nx <= cx : nx >= cx) &&
        (sx < 0 ? l->bounds.x < l->region.x - 0.5f
                : l->bounds.x + l->bounds.w > l->region.x + l->region.w + 0.5f)) {
        nx = (sx < 0 ? l->region.x : l->region.x + l->region.w) + (float)sx * next.grid * l->unit;
        set_place(&next, ed->rule, l, ctl, nx, ny, w, h, next.snap);
        edit_centre(l, ctl, &next.ctl[ed->rule][ctl], &nx, &ny, &w, &h);
    }
    if (sy != 0 && (sy > 0 ? ny <= cy : ny >= cy) &&
        (sy < 0 ? l->bounds.y < l->region.y - 0.5f
                : l->bounds.y + l->bounds.h > l->region.y + l->region.h + 0.5f)) {
        ny = (sy < 0 ? l->region.y : l->region.y + l->region.h) + (float)sy * next.grid * l->unit;
        set_place(&next, ed->rule, l, ctl, nx, ny, w, h, next.snap);
        edit_centre(l, ctl, &next.ctl[ed->rule][ctl], &nx, &ny, &w, &h);
    }
    if (covers(l, ctl, nx, ny, w, h)) {
        ed->refused = ICO_TOUCH_EDIT_REFUSED;
        return;
    }
    commit(ed, &next);
}

/* --- the editor ----------------------------------------------------------- */

void ico_touch_edit_begin(IcoTouchEditor *ed, IcoTouchEdits *live, int rule)
{
    memset(ed, 0, sizeof(*ed));
    ed->live = live;
    if (live != NULL) {
        ed->work = *live;
    } else {
        ico_touch_edits_defaults(&ed->work);
    }
    ed->rule = rule >= 0 && rule < ICO_TOUCH_POSTURES ? rule : ICO_TOUCH_RULE_FULL;
    ed->selected = -1;
    ed->grab = -1;
    ed->confirmSel = ICO_TOUCH_ED_CF_CANCEL;
    ed->active = 1;
}

void ico_touch_edit_event(IcoTouchEditor *ed, uint64_t finger, float nx, float ny, int kind,
                          uint64_t nowNs)
{
    IcoTouchEditEvent *ev;

    if (!ed->active) {
        return;
    }
    if (kind == ICO_TOUCH_CANCEL) {
        ed->qn = 0; /* what came before it is moot */
    }
    if (ed->qn >= ICO_TOUCH_ED_QUEUE) {
        /* a full queue keeps its last slot for a lift or a cancel, so no
           finger stays down for ever */
        if (kind == ICO_TOUCH_MOVE || kind == ICO_TOUCH_DOWN) {
            return;
        }
        ed->qn = ICO_TOUCH_ED_QUEUE - 1;
    }
    ev = &ed->queue[ed->qn++];
    ev->id = finger;
    ev->nx = nx;
    ev->ny = ny;
    ev->kind = kind;
    ev->ns = nowNs;
}

/* the gesture forgotten; with revert, a drag or pinch that pushed is undone */
static void cancel_gesture(IcoTouchEditor *ed, int revert)
{
    if (revert && ed->pushed &&
        (ed->state == ICO_TOUCH_ED_DRAG || ed->state == ICO_TOUCH_ED_PINCH)) {
        pop_undo(ed);
    }
    if (ed->state == ICO_TOUCH_ED_DRAG || ed->state == ICO_TOUCH_ED_PINCH) {
        ed->state = ICO_TOUCH_ED_IDLE;
    }
    ed->fingers = 0;
    ed->grab = -1;
    ed->consumed = 0;
    ed->moved = 0;
    ed->pushed = 0;
}

static int finger_slot(const IcoTouchEditor *ed, uint64_t id)
{
    int i;

    for (i = 0; i < ed->fingers && i < 2; i++) {
        if (ed->finger[i] == id) {
            return i;
        }
    }
    return -1;
}

static float fdist(float ax, float ay, float bx, float by)
{
    float d2 = (ax - bx) * (ax - bx) + (ay - by) * (ay - by), x, prev;
    int i;

    if (!(d2 > 0.0f)) {
        return 0.0f;
    }
    x = d2 > 1.0f ? d2 : 1.0f;
    for (i = 0; i < 40; i++) { /* Newton from above, as touch.c's sqrtf_ */
        prev = x;
        x = 0.5f * (x + d2 / x);
        if (x >= prev) {
            return prev;
        }
    }
    return x;
}

/* the control under (x, y): the nearest centre among the boxes holding it,
   the look pad only when no other box does */
static int pick(const IcoTouchEditor *ed, float x, float y)
{
    float best = 0.0f;
    int i, found = -1;

    for (i = 0; i < ICO_TOUCH_CTL_LOOK; i++) {
        const IcoTouchRect b = ed->ctl[i];
        const float dx = x - (b.x + 0.5f * b.w), dy = y - (b.y + 0.5f * b.h);

        if (b.w > 0.0f && in_box(b, x, y) && (found < 0 || dx * dx + dy * dy < best)) {
            found = i;
            best = dx * dx + dy * dy;
        }
    }
    if (found < 0 && in_box(ed->ctl[ICO_TOUCH_CTL_LOOK], x, y)) {
        found = ICO_TOUCH_CTL_LOOK;
    }
    return found;
}

static int key_at(const IcoTouchRect *keys, int n, float x, float y)
{
    int i;

    for (i = 0; i < n; i++) {
        if (in_box(keys[i], x, y)) {
            return i;
        }
    }
    return -1;
}

static int confirm_act(IcoTouchEditor *ed, int k)
{
    IcoTouchEdits next = ed->work;

    if (k == ICO_TOUCH_ED_CF_THIS || k == ICO_TOUCH_ED_CF_ALL) {
        ico_touch_edits_reset(&next, k == ICO_TOUCH_ED_CF_THIS ? ed->rule : -1);
        commit(ed, &next);
    }
    ed->state = ICO_TOUCH_ED_IDLE;
    ed->confirmSel = ICO_TOUCH_ED_CF_CANCEL;
    return ICO_TOUCH_ED_NONE;
}

static int key_act(IcoTouchEditor *ed, const IcoTouchLayout *l, int k)
{
    IcoTouchEdits next = ed->work;
    int i;

    switch (k) {
    case ICO_TOUCH_ED_TB_DONE:
        return ICO_TOUCH_ED_LEAVE;
    case ICO_TOUCH_ED_TB_UNDO:
        pop_undo(ed);
        break;
    case ICO_TOUCH_ED_TB_RESET:
        ed->state = ICO_TOUCH_ED_CONFIRM_RESET;
        ed->confirmSel = ICO_TOUCH_ED_CF_CANCEL;
        break;
    case ICO_TOUCH_ED_TB_SNAP:
        next.snap = !next.snap;
        commit(ed, &next);
        break;
    case ICO_TOUCH_ED_TB_GRID:
        for (i = 0; i < 3 && ico_touch_edit_grids[i] != next.grid; i++) {}
        next.grid = ico_touch_edit_grids[i < 3 ? (i + 1) % 3 : 1];
        commit(ed, &next);
        break;
    case ICO_TOUCH_ED_TB_OP_DN:
    case ICO_TOUCH_ED_TB_OP_UP:
        step_alpha(ed, l, k == ICO_TOUCH_ED_TB_OP_UP ? 1 : -1);
        break;
    case ICO_TOUCH_ED_TB_ALL:
        ed->all = !ed->all;
        break;
    default:
        break;
    }
    return ICO_TOUCH_ED_NONE;
}

/* the drop of the grabbed control where the work has it: snapped with
   Snap, refused (the gesture's push undone) when it covers another's
   centre */
static void drop(IcoTouchEditor *ed, const IcoTouchLayout *l)
{
    const int ctl = ed->grab;
    float cx, cy, w, h;

    if (ctl < 0) {
        return;
    }
    edit_centre(l, ctl, &ed->work.ctl[ed->rule][ctl], &cx, &cy, &w, &h);
    set_place(&ed->work, ed->rule, l, ctl, cx, cy, w, h, ed->work.snap);
    edit_centre(l, ctl, &ed->work.ctl[ed->rule][ctl], &cx, &cy, &w, &h);
    if (covers(l, ctl, cx, cy, w, h)) {
        if (ed->pushed) {
            pop_undo(ed);
        }
        ed->refused = ICO_TOUCH_EDIT_REFUSED;
    } else {
        touched(ed);
    }
}

/* the pinch's scale from the fingers now */
static void pinch_update(IcoTouchEditor *ed)
{
    IcoTouchCtlEdit *c = &ed->work.ctl[ed->rule][ed->grab];
    const float d = fdist(ed->fx[0], ed->fy[0], ed->fx[1], ed->fy[1]);

    c->scale = clampf(ed->scale0 * d / ed->d0, ICO_TOUCH_EDIT_SCALE_MIN, ICO_TOUCH_EDIT_SCALE_MAX);
    touched(ed);
}

static int handle_event(IcoTouchEditor *ed, const IcoTouchLayout *l, const IcoTouchEditEvent *ev)
{
    const float x = clampf(ev->nx, 0.0f, 1.0f) * (float)l->outW;
    const float y = clampf(ev->ny, 0.0f, 1.0f) * (float)l->outH;
    const int s = finger_slot(ed, ev->id);

    switch (ev->kind) {
    case ICO_TOUCH_DOWN:
        if (ed->fingers == 0) {
            ed->finger[0] = ev->id;
            ed->x0[0] = ed->fx[0] = x;
            ed->y0[0] = ed->fy[0] = y;
            ed->fingers = 1;
            ed->grab = -1;
            ed->consumed = 0;
            ed->moved = 0;
            ed->pushed = 0;
            if (ed->state == ICO_TOUCH_ED_CONFIRM_RESET) {
                const int k = key_at(ed->confirm, ICO_TOUCH_ED_CF_COUNT, x, y);

                ed->consumed = 1;
                return confirm_act(ed, k >= 0 ? k : ICO_TOUCH_ED_CF_CANCEL);
            }
            {
                /* the toolbar wins over any control under it (a value cell
                   too: it does nothing) */
                const int k = key_at(ed->tb, ICO_TOUCH_ED_TB_COUNT, x, y);

                if (k >= 0) {
                    ed->consumed = 1;
                    return key_act(ed, l, k);
                }
            }
            ed->selected = ed->grab = pick(ed, x, y);
            if (ed->grab >= 0) {
                const IcoTouchRect b = ed->ctl[ed->grab];

                ed->cx0 = b.x + 0.5f * b.w;
                ed->cy0 = b.y + 0.5f * b.h;
            }
        } else if (ed->fingers == 1 && s < 0 && ed->grab >= 0 && !ed->consumed &&
                   (ed->state == ICO_TOUCH_ED_IDLE || ed->state == ICO_TOUCH_ED_DRAG)) {
            /* a second finger: the pinch */
            ed->finger[1] = ev->id;
            ed->x0[1] = ed->fx[1] = x;
            ed->y0[1] = ed->fy[1] = y;
            ed->fingers = 2;
            if (!ed->pushed) {
                push_undo(ed);
                ed->pushed = 1;
            }
            ensure_set(&ed->work, ed->rule, l, ed->grab);
            ed->scale0 = ed->work.ctl[ed->rule][ed->grab].scale;
            ed->d0 = fdist(ed->fx[0], ed->fy[0], x, y);
            if (ed->d0 < 1.0f) {
                ed->d0 = 1.0f;
            }
            ed->state = ICO_TOUCH_ED_PINCH;
        }
        return ICO_TOUCH_ED_NONE;
    case ICO_TOUCH_MOVE:
    case ICO_TOUCH_UP:
        if (s < 0) {
            return ICO_TOUCH_ED_NONE;
        }
        ed->fx[s] = x;
        ed->fy[s] = y;
        if (ed->state == ICO_TOUCH_ED_PINCH) {
            pinch_update(ed);
            if (ev->kind == ICO_TOUCH_UP) {
                IcoTouchCtlEdit *c = &ed->work.ctl[ed->rule][ed->grab];

                /* snapped to 0.05, then the drop rules if it was dragged */
                c->scale = clampf((float)round_l(c->scale * 20.0f) / 20.0f,
                                  ICO_TOUCH_EDIT_SCALE_MIN, ICO_TOUCH_EDIT_SCALE_MAX);
                if (ed->moved) {
                    drop(ed, l);
                } else {
                    touched(ed);
                }
                ed->state = ICO_TOUCH_ED_IDLE;
                /* the other finger does nothing more */
                ed->finger[0] = ed->finger[1 - s];
                ed->x0[0] = ed->x0[1 - s];
                ed->y0[0] = ed->y0[1 - s];
                ed->fx[0] = ed->fx[1 - s];
                ed->fy[0] = ed->fy[1 - s];
                ed->fingers = 1;
                ed->consumed = 1;
                ed->pushed = 0;
            }
            return ICO_TOUCH_ED_NONE;
        }
        if (s != 0) {
            return ICO_TOUCH_ED_NONE;
        }
        if (ed->grab >= 0 && !ed->consumed) {
            if (!ed->moved &&
                fdist(x, y, ed->x0[0], ed->y0[0]) >= ICO_TOUCH_EDIT_DRAG_MM * l->unit) {
                ed->moved = 1;
                ed->state = ICO_TOUCH_ED_DRAG;
                push_undo(ed);
                ed->pushed = 1;
            }
            if (ed->state == ICO_TOUCH_ED_DRAG) {
                float w, h;

                ico_touch_edit_box_size(l, ed->grab, &ed->work.ctl[ed->rule][ed->grab], &w, &h);
                set_place(&ed->work, ed->rule, l, ed->grab, ed->cx0 + x - ed->x0[0],
                          ed->cy0 + y - ed->y0[0], w, h, 0);
                touched(ed);
            }
        }
        if (ev->kind == ICO_TOUCH_UP) {
            if (ed->state == ICO_TOUCH_ED_DRAG) {
                drop(ed, l);
                ed->state = ICO_TOUCH_ED_IDLE;
            }
            ed->fingers = 0;
            ed->grab = -1;
            ed->consumed = 0;
            ed->moved = 0;
            ed->pushed = 0;
        }
        return ICO_TOUCH_ED_NONE;
    case ICO_TOUCH_CANCEL:
        cancel_gesture(ed, 1);
        return ICO_TOUCH_ED_NONE;
    default:
        return ICO_TOUCH_ED_NONE;
    }
}

#define PAD_DIRS (ICO_PAD_UP | ICO_PAD_DOWN | ICO_PAD_LEFT | ICO_PAD_RIGHT)

static int handle_pad(IcoTouchEditor *ed, const IcoTouchLayout *l, unsigned int held)
{
    const unsigned int pressed = held & ~ed->padHeld;
    unsigned int dirs = held & PAD_DIRS;

    if (ed->state == ICO_TOUCH_ED_DRAG || ed->state == ICO_TOUCH_ED_PINCH) {
        ed->padTicks = 0;
        return ICO_TOUCH_ED_NONE; /* the fingers have it */
    }
    if (ed->state == ICO_TOUCH_ED_CONFIRM_RESET) {
        if (pressed & ICO_PAD_LEFT) {
            ed->confirmSel = (ed->confirmSel + ICO_TOUCH_ED_CF_COUNT - 1) % ICO_TOUCH_ED_CF_COUNT;
        }
        if (pressed & ICO_PAD_RIGHT) {
            ed->confirmSel = (ed->confirmSel + 1) % ICO_TOUCH_ED_CF_COUNT;
        }
        if (pressed & ICO_PAD_CROSS) {
            return confirm_act(ed, ed->confirmSel);
        }
        if (pressed & (ICO_PAD_CIRCLE | ICO_PAD_TRIANGLE | ICO_PAD_START)) {
            return confirm_act(ed, ICO_TOUCH_ED_CF_CANCEL);
        }
        return ICO_TOUCH_ED_NONE;
    }
    if (pressed & (ICO_PAD_TRIANGLE | ICO_PAD_CIRCLE)) {
        return ICO_TOUCH_ED_LEAVE;
    }
    if (pressed & ICO_PAD_START) {
        ed->state = ICO_TOUCH_ED_CONFIRM_RESET;
        ed->confirmSel = ICO_TOUCH_ED_CF_CANCEL;
        return ICO_TOUCH_ED_NONE;
    }
    if (pressed & ICO_PAD_SELECT) {
        pop_undo(ed);
    }
    if (pressed & (ICO_PAD_R1 | ICO_PAD_L1)) {
        /* the next (R1) or previous (L1) control on the layout: one left
           out is passed over */
        const int dir = (pressed & ICO_PAD_R1) ? 1 : -1;
        int i;

        for (i = 0; i < ICO_TOUCH_CTL_COUNT; i++) {
            if (dir > 0) {
                ed->selected = ed->selected < 0 ? 0 : (ed->selected + 1) % ICO_TOUCH_CTL_COUNT;
            } else {
                ed->selected = ed->selected <= 0 ? ICO_TOUCH_CTL_COUNT - 1 : ed->selected - 1;
            }
            if (!ctl_absent(l, ed->selected)) {
                break;
            }
        }
    }
    if (pressed & ICO_PAD_L2) {
        step_size(ed, l, -1);
    }
    if (pressed & ICO_PAD_R2) {
        step_size(ed, l, 1);
    }
    if (pressed & ICO_PAD_SQUARE) {
        step_alpha(ed, l, -1);
    }
    if (pressed & ICO_PAD_CROSS) {
        if (ed->selected < 0) {
            ed->all = !ed->all;
        } else {
            step_alpha(ed, l, 1);
        }
    }
    /* the D-pad nudges: at once, then repeating while held */
    if (dirs == 0) {
        ed->padTicks = 0;
    } else {
        int fire;

        if (pressed & PAD_DIRS) {
            ed->padTicks = 0;
            fire = 1;
        } else {
            ed->padTicks++;
            fire = ed->padTicks >= ICO_TOUCH_EDIT_REPEAT_DELAY &&
                   (ed->padTicks - ICO_TOUCH_EDIT_REPEAT_DELAY) % ICO_TOUCH_EDIT_REPEAT == 0;
        }
        if (fire) {
            nudge(ed, l, (dirs & ICO_PAD_RIGHT ? 1 : 0) - (dirs & ICO_PAD_LEFT ? 1 : 0),
                  (dirs & ICO_PAD_DOWN ? 1 : 0) - (dirs & ICO_PAD_UP ? 1 : 0));
        }
    }
    return ICO_TOUCH_ED_NONE;
}

int ico_touch_edit_tick(IcoTouchEditor *ed, const IcoTouchLayout *l, unsigned int padHeld)
{
    int ret = ICO_TOUCH_ED_NONE, i, wasChange;

    if (!ed->active || l == NULL) {
        ed->qn = 0;
        ed->padHeld = padHeld;
        return ICO_TOUCH_ED_NONE;
    }
    if (ed->refused > 0) {
        ed->refused--;
    }
    wasChange = ed->lastChange;
    ed->lastChange = 0;
    for (i = 0; i < ICO_TOUCH_CTL_COUNT; i++) {
        ed->ctl[i] = ctl_absent(l, i) ? mkrect(0.0f, 0.0f, 0.0f, 0.0f) : ctl_box(l, i);
    }
    if (ctl_absent(l, ed->selected)) {
        ed->selected = -1; /* its setting went Off */
    }
    ico_touch_edit_toolbar(l, ed->tb, ed->confirm);
    if (l->rule != ed->rule) {
        if (wasChange && ed->rule == ICO_TOUCH_RULE_FULL && l->rule == ICO_TOUCH_RULE_TABLETOP) {
            /* the last change put a control on a flat crease (touch.c lays
               the controls out below it then): undone, refused */
            cancel_gesture(ed, 0);
            pop_undo(ed);
            ed->refused = ICO_TOUCH_EDIT_REFUSED;
            ed->qn = 0;
            ed->padHeld = padHeld;
            return ICO_TOUCH_ED_NONE;
        }
        /* the phone folded: that posture's own arrangement from now */
        cancel_gesture(ed, 1);
        if (ed->state == ICO_TOUCH_ED_CONFIRM_RESET) {
            ed->state = ICO_TOUCH_ED_IDLE;
        }
        ed->rule = l->rule >= 0 && l->rule < ICO_TOUCH_POSTURES ? l->rule : ICO_TOUCH_RULE_FULL;
    }
    for (i = 0; i < ed->qn && ret == ICO_TOUCH_ED_NONE; i++) {
        ret = handle_event(ed, l, &ed->queue[i]);
    }
    ed->qn = 0;
    if (ret == ICO_TOUCH_ED_NONE) {
        ret = handle_pad(ed, l, padHeld);
    }
    ed->padHeld = padHeld;
    ed->overlap = overlap_mask(l);
    ed->changed = ed->live != NULL ? (unsigned int)edits_differ(&ed->work, ed->live) : 1u;
    return ret;
}

void ico_touch_edit_end(IcoTouchEditor *ed, int keep)
{
    if (keep && ed->live != NULL) {
        const unsigned int g = ed->work.gen > ed->live->gen ? ed->work.gen : ed->live->gen;

        *ed->live = ed->work;
        ed->live->gen = g + 1;
    }
    ed->active = 0;
    ed->state = ICO_TOUCH_ED_IDLE;
    ed->fingers = 0;
    ed->qn = 0;
}

void ico_touch_edit_view(const IcoTouchEditor *ed, const IcoTouchLayout *l, IcoTouchEditView *out)
{
    int i;

    memset(out, 0, sizeof(*out));
    out->selected = -1;
    if (!ed->active || l == NULL) {
        return;
    }
    out->active = 1;
    out->rule = ed->rule;
    out->state = ed->state;
    out->selected = ed->selected;
    out->all = ed->all;
    out->snap = ed->work.snap;
    out->grid = ed->work.grid;
    out->overlap = overlap_mask(l);
    for (i = 0; i < ICO_TOUCH_CTL_COUNT; i++) {
        if (ctl_absent(l, i)) {
            continue; /* not on the layout: no box, no state */
        }
        out->ctl[i] = ctl_box(l, i);
        switch (ico_touch_ctl_state(l, i)) {
        case ICO_TOUCH_HIDDEN:
            out->hidden |= 1u << i;
            break;
        case ICO_TOUCH_OFF:
            out->off |= 1u << i;
            break;
        default:
            break;
        }
    }
    out->refused = ed->refused;
    out->selScale = out->selAlpha = 1.0f;
    out->selActive = 1;
    if (ed->selected >= 0 && ed->selected < ICO_TOUCH_CTL_COUNT && ed->rule >= 0 &&
        ed->rule < ICO_TOUCH_POSTURES) {
        const IcoTouchCtlEdit *c = &ed->work.ctl[ed->rule][ed->selected];

        if (c->set) {
            out->selScale = c->scale;
            out->selAlpha = c->alpha;
            out->selActive = c->active != 0;
        }
    }
    ico_touch_edit_toolbar(l, out->tb, out->confirm);
    ico_touch_edit_hint_rect(l, &out->hint);
    out->confirmSel = ed->confirmSel;
    out->undos = ed->undos;
    out->changed = (int)ed->changed;
}
