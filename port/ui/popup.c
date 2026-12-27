/*
 * port/ui/popup.c
 *
 * The popup queue and its drawing (popup.h).
 */
#include "popup.h"

#include <stdint.h>
#include <string.h>

#ifdef ICO_RD
#include "rd.h"
#endif

#include "font.h"
#include "menu_font.h"
#include "strings.h"

/* the panel, in the layout grid (font.h): popup.h's UI_POPUP_* sizes */
#define TITLE_SIZE UI_POPUP_TITLE_SIZE
#define BODY_SIZE UI_POPUP_BODY_SIZE
#define PAD_X UI_POPUP_PAD_X
#define PAD_Y UI_POPUP_PAD_Y
#define GAP_Y UI_POPUP_GAP_Y
#define MARGIN_X UI_POPUP_MARGIN_X
#define TOP_Y 30.0f
#define MIN_W UI_POPUP_MIN_W
#define MAX_W (UI_GRID_W - 2.0f * MARGIN_X)
#define DEV_TEST_TICK 100u
#define DEV_TEST_PERIOD 150u /* ticks: 6 s at 25 Hz, longer than one popup */

typedef struct Popup {
    char asked[UI_POPUP_TEXT]; /* the title as it was pushed (ui_popup_has_title) */
    char title[UI_POPUP_TEXT]; /* as shown: with the line breaks of a title wider than the box */
    char body[UI_POPUP_TEXT];
    int holdSeconds; /* ui_popup_push_held's, else UI_POPUP_HOLD_SECONDS */
    int wall;        /* ui_popup_push_held's: timed by the clock when there is one */
    int tag;         /* ui_popup_push_tagged's, 0 none */
    int gone;        /* withdrawn: never drawn again, out of the queue at the next vsync */
} Popup;

static Popup s_queue[UI_POPUP_QUEUE];
static int s_head, s_count;
static unsigned int s_age;             /* vsyncs the head popup has been shown */
static int s_hz = UI_POPUP_DEFAULT_HZ; /* the rate ui_popup_vsync runs at */
/* the clock a held popup is timed by (ui_popup_set_clock), and when the
   head one was first advanced on it (s_wallOn 0: not yet) */
static uint64_t (*s_clock)(void);
static uint64_t s_wallT0;
static int s_wallOn;
static int s_devTest;
static unsigned int s_devNext = DEV_TEST_TICK;

static void copyText(char *dst, const char *src)
{
    size_t n = src ? strlen(src) : 0;
    if (n >= UI_POPUP_TEXT) {
        n = UI_POPUP_TEXT - 1;
        while (n > 0 && ((unsigned char)src[n] & 0xC0) == 0x80) {
            n--;
        }
    }
    if (n) {
        memcpy(dst, src, n);
    }
    dst[n] = '\0';
}

/* The Japanese and Korean text's line breaks in a title or a body
   (UI_POPUP_TEXT bytes, measured at its size): a line wider than the panel's widest body takes a line break at
   the last place between two characters where one may go (strings.h
   ui_break_before), or, Korean, at the last space after a Hangul character
   (the space becomes the break), or, a Korean word alone wider than the
   panel, between two of its Hangul characters (ui_hangul_char).  A space
   becomes the break in place, so it needs no room; an inserted break needs
   a byte the text has room for.  Latin text keeps its lines as written:
   ui_break_before gives no place between two Latin characters. */
static void wrapWide(char *s, float size)
{
    const float width = MAX_W - 2.0f * PAD_X;
    size_t n = strlen(s), lineStart = 0, lastBreak = 0, lastSpace = 0, lastInWord = 0;
    uint32_t prev = 0;
    for (size_t i = 0; i < n;) {
        const char *q = s + i;
        const uint32_t cp = ui_utf8_next(&q);
        const size_t len = (size_t)(q - (s + i));
        if (cp == '\n') {
            lineStart = i + 1;
            prev = 0;
            i += len;
            continue;
        }
        if (i > lineStart && ui_break_before(prev, cp)) {
            lastBreak = i;
        }
        if (i > lineStart && cp == ' ' && ui_hangul_char(prev)) {
            lastSpace = i;
        }
        if (i > lineStart && ui_hangul_char(prev) && ui_hangul_char(cp)) {
            lastInWord = i;
        }
        prev = cp;
        i += len;
        if (lastBreak > lineStart || lastSpace > lineStart || lastInWord > lineStart) {
            const char saved = s[i];
            s[i] = '\0';
            const float w = ui_measure_menu_text(size, s + lineStart);
            s[i] = saved;
            if (w > width && lastSpace > lineStart && lastSpace >= lastBreak) {
                s[lastSpace] = '\n';
                lineStart = lastSpace + 1;
            } else if (w > width && n + 1 < UI_POPUP_TEXT) {
                const size_t at = lastBreak > lineStart ? lastBreak : lastInWord;
                memmove(s + at + 1, s + at, n - at + 1);
                s[at] = '\n';
                n++;
                i++;
                lineStart = at + 1;
            }
        }
    }
}

/* Any text's line breaks after wrapWide: a line still wider than the
   panel's widest (Latin, Cyrillic: a sentence pushed as the title, a body
   line written longer than the panel in one language, a name or a path a
   caller put in) is broken at its last space that fits, the space becoming
   the break.  A line that fits is left as written, so a text that was
   inside its panel has the lines it had; a word alone wider than the panel
   stays whole. */
static void wrapSpaces(char *s, float size)
{
    const float width = MAX_W - 2.0f * PAD_X;
    size_t lineStart = 0, lastSpace = 0;
    for (size_t i = 0;;) {
        const char *q = s + i;
        const uint32_t cp = s[i] != '\0' ? ui_utf8_next(&q) : 0;
        if ((cp == ' ' || cp == '\n' || cp == 0) && i > lineStart && lastSpace > lineStart) {
            /* the line up to here, a word's end: when it is too wide the
               space before this word is the break */
            const char saved = s[i];
            s[i] = '\0';
            const float w = ui_measure_menu_text(size, s + lineStart);
            s[i] = saved;
            if (w > width) {
                s[lastSpace] = '\n';
                lineStart = lastSpace + 1;
            }
        }
        if (cp == 0) {
            break;
        }
        if (cp == ' ' && i > lineStart) {
            lastSpace = i;
        } else if (cp == '\n') {
            lineStart = i + 1;
        }
        i = (size_t)(q - s);
    }
}

static int push(const char *title, const char *body, int seconds, int wall, int tag)
{
    if (s_count == UI_POPUP_QUEUE) {
        return -1;
    }
    Popup *p = &s_queue[(s_head + s_count) % UI_POPUP_QUEUE];
    copyText(p->asked, title);
    copyText(p->title, title);
    copyText(p->body, body);
    wrapWide(p->title, TITLE_SIZE);
    wrapSpaces(p->title, TITLE_SIZE);
    wrapWide(p->body, BODY_SIZE);
    wrapSpaces(p->body, BODY_SIZE);
    p->holdSeconds = seconds > 0 ? seconds : UI_POPUP_HOLD_SECONDS;
    p->wall = wall;
    p->tag = tag;
    p->gone = 0;
    if (s_count == 0) {
        s_age = 0;
        s_wallOn = 0;
    }
    s_count++;
    return 0;
}

int ui_popup_push(const char *title, const char *body)
{
    return push(title, body, UI_POPUP_HOLD_SECONDS, 0, 0);
}

int ui_popup_push_held(const char *title, const char *body, int seconds)
{
    return push(title, body, seconds, seconds > 0, 0);
}

int ui_popup_push_tagged(const char *title, const char *body, int tag, int seconds)
{
    (void)ui_popup_withdraw(tag);
    return push(title, body, seconds, seconds > 0, tag);
}

/* marked, not moved: the presenter may be drawing the queue's head on its
   own thread (dropWithdrawn takes them out where ui_popup_vsync drops an old one) */
int ui_popup_withdraw(int tag)
{
    int n = 0;
    for (int i = 0; tag != 0 && i < s_count; i++) {
        Popup *p = &s_queue[(s_head + i) % UI_POPUP_QUEUE];
        if (p->tag == tag && !p->gone) {
            p->gone = 1;
            n++;
        }
    }
    return n;
}

/* the withdrawn popups out of the queue; a new head one starts its slide */
static void dropWithdrawn(void)
{
    int kept = 0;
    const int headGone = s_count > 0 && s_queue[s_head].gone;
    for (int i = 0; i < s_count; i++) {
        const Popup *from = &s_queue[(s_head + i) % UI_POPUP_QUEUE];
        if (!from->gone) {
            if (kept != i) {
                s_queue[(s_head + kept) % UI_POPUP_QUEUE] = *from;
            }
            kept++;
        }
    }
    s_count = kept;
    if (headGone) {
        s_age = 0;
        s_wallOn = 0;
    }
}

void ui_popup_set_clock(uint64_t (*nowNs)(void))
{
    s_clock = nowNs;
    s_wallOn = 0; /* the head one's time starts again on the new clock */
}

void ui_popup_reset(void)
{
    s_head = s_count = 0;
    s_age = 0;
    s_wallOn = 0;
    s_devNext = DEV_TEST_TICK;
}

int ui_popup_active(void)
{
    for (int i = 0; i < s_count; i++) {
        if (!s_queue[(s_head + i) % UI_POPUP_QUEUE].gone) {
            return 1;
        }
    }
    return 0;
}

void ui_popup_set_vsync_hz(int hz)
{
    s_hz = hz > 0 ? hz : UI_POPUP_DEFAULT_HZ;
}

int ui_popup_vsync_hz(void)
{
    return s_hz;
}

int ui_popup_slide_vsyncs(void)
{
    return (s_hz * UI_POPUP_SLIDE_TENTHS + 5) / 10;
}

int ui_popup_hold_vsyncs(void)
{
    return s_hz * UI_POPUP_HOLD_SECONDS;
}

/* the head popup's hold in vsyncs */
static int headHold(void)
{
    return s_count > 0 ? s_hz * s_queue[s_head].holdSeconds : ui_popup_hold_vsyncs();
}

void ui_popup_vsync(void)
{
    dropWithdrawn();
    if (s_count == 0) {
        return;
    }
    if (s_clock != NULL && s_queue[s_head].wall) {
        /* a held popup's age is the real time since its first vsync, in
           vsyncs at the rate: a device that steps the game a few times a
           second (the one the 20 s notice is for) still shows it for its
           seconds and slides it in 0.3 s, and one that steps faster than
           the rate does not end it early */
        const uint64_t now = s_clock();
        if (!s_wallOn) {
            s_wallOn = 1;
            s_wallT0 = now;
        }
        const uint64_t ns = now >= s_wallT0 ? now - s_wallT0 : 0;
        const uint64_t byClock = ns / 1000000u * (uint64_t)s_hz / 1000u;
        s_age = byClock > 0x7fffffffu ? 0x7fffffffu : (unsigned int)byClock;
    } else {
        s_age++;
    }
    if (s_age >= (unsigned int)(2 * ui_popup_slide_vsyncs() + headHold())) {
        s_head = (s_head + 1) % UI_POPUP_QUEUE;
        s_count--;
        s_age = 0;
        s_wallOn = 0;
    }
}

void ui_popup_set_dev_test(int on)
{
    s_devTest = on != 0;
}

void ui_popup_dev_tick(unsigned int mainTick)
{
    if (s_devTest && mainTick >= s_devNext) {
        while (s_devNext <= mainTick) {
            s_devNext += DEV_TEST_PERIOD;
        }
        ui_popup_push(ui_str(UI_STR_POPUP_TEST_TITLE), ui_str(UI_STR_POPUP_TEST_BODY));
    }
}

/* 0 .. 1: how far in the panel is (smoothstep in, hold, smoothstep out) */
static float shown(void)
{
    const int slide = ui_popup_slide_vsyncs(), hold = headHold();
    const int age = (int)s_age;
    float t;
    if (age < slide) {
        t = (float)age / (float)slide;
    } else if (age < slide + hold) {
        t = 1.0f;
    } else {
        t = (float)(2 * slide + hold - age) / (float)slide;
    }
    if (t < 0.0f) {
        t = 0.0f;
    }
    return t * t * (3.0f - 2.0f * t);
}

typedef struct Panel {
    float x0, y0, x1, y1;
    float titleBase, bodyTop;
    float alpha;
} Panel;

/* the popup on screen, NULL none */
static const Popup *headShown(void)
{
    return s_count > 0 && !s_queue[s_head].gone ? &s_queue[s_head] : NULL;
}

static int panel(Panel *pn)
{
    const Popup *p = headShown();
    if (p == NULL) {
        return 0;
    }
    float ta, td, ba, bd;
    /* the menus' text (menu_font.h), measured as its
       strips lay it out */
    ui_menu_font_metrics(TITLE_SIZE, &ta, &td, NULL);
    ui_menu_font_metrics(BODY_SIZE, &ba, &bd, NULL);
    float w = ui_measure_menu_text(TITLE_SIZE, p->title);
    float bw = ui_measure_menu_text(BODY_SIZE, p->body);
    if (bw > w) {
        w = bw;
    }
    w += 2.0f * PAD_X;
    if (w < MIN_W) {
        w = MIN_W;
    }
    if (w > MAX_W) {
        w = MAX_W;
    }
    int bodyLines = p->body[0] ? 1 : 0;
    for (const char *c = p->body; *c; c++) {
        bodyLines += *c == '\n';
    }
    /* a title of more than one line (a sentence wider than the panel,
       broken at the push): the lines under the first, as the strip steps
       them; none for a title of one line */
    float more = 0.0f, titleEnd = 0.0f;
    if (strchr(p->title, '\n') != NULL &&
        ui_menu_text_span(TITLE_SIZE, p->title, UI_VALIGN_BASELINE, NULL, &titleEnd) > 1 &&
        titleEnd > td) {
        more = titleEnd - td;
    }
    const float h =
        PAD_Y + ta + td + more + (bodyLines ? GAP_Y + (float)bodyLines * (ba + bd) : 0.0f) + PAD_Y;
    const float k = shown();
    const float right = UI_GRID_W - MARGIN_X + (1.0f - k) * (w + MARGIN_X + 4.0f);
    pn->x1 = right;
    pn->x0 = right - w;
    pn->y0 = TOP_Y;
    pn->y1 = TOP_Y + h;
    pn->titleBase = TOP_Y + PAD_Y + ta;
    pn->bodyTop = pn->titleBase + td + more + GAP_Y;
    pn->alpha = k;
    return 1;
}

int ui_popup_has_title(const char *title)
{
    for (int i = 0; title != NULL && i < s_count; i++) {
        const Popup *p = &s_queue[(s_head + i) % UI_POPUP_QUEUE];
        if (!p->gone && strcmp(p->asked, title) == 0) {
            return 1;
        }
    }
    return 0;
}

const char *ui_popup_title(void)
{
    return headShown() != NULL ? headShown()->asked : "";
}

const char *ui_popup_title_shown(void)
{
    return headShown() != NULL ? headShown()->title : "";
}

const char *ui_popup_body(void)
{
    return headShown() != NULL ? headShown()->body : "";
}

int ui_popup_panel(float rect[4])
{
    Panel pn;
    if (!panel(&pn)) {
        return 0;
    }
    rect[0] = pn.x0;
    rect[1] = pn.y0;
    rect[2] = pn.x1;
    rect[3] = pn.y1;
    return 1;
}

#ifdef ICO_RD
static void scaled(uint8_t out[4], uint8_t r, uint8_t g, uint8_t b, uint8_t a, float k)
{
    out[0] = r;
    out[1] = g;
    out[2] = b;
    out[3] = (uint8_t)((float)a * k + 0.5f);
}
#endif

void ui_popup_draw_overlay(const struct RdOverlayCtx *ctx)
{
#ifdef ICO_RD
    if (s_count == 0 || !ctx || !ui_font_init()) {
        return;
    }
    /* on the output (font.h ui_begin_overlay), at this present;
       measured at the overlay's scale, so the panel fits its text */
    ui_begin_overlay(ctx);
    Panel pn;
    if (panel(&pn) && pn.alpha > 0.0f) {
        const Popup *p = &s_queue[s_head];
        uint8_t c[4];
        /* the panel: dark, translucent, a hairline in the menu's warm grey
           on top */
        scaled(c, 6, 6, 9, 0x5C, pn.alpha);
        ui_draw_rect(pn.x0, pn.y0, pn.x1, pn.y1, c);
        scaled(c, 0x5E, 0x58, 0x4C, 0x80, pn.alpha);
        ui_draw_rect(pn.x0, pn.y0, pn.x1, pn.y0 + 1.5f, c);
        /* in the menus' look, the same 1x strip as
           the scene's text magnified onto the output */
        scaled(c, 0x80, 0x7C, 0x70, 0x80, pn.alpha);
        ui_draw_menu_text(pn.x0 + PAD_X, pn.titleBase, TITLE_SIZE, c, p->title, UI_VALIGN_BASELINE,
                          UI_INK_LIGHT, NULL);
        if (p->body[0]) {
            scaled(c, 0x66, 0x64, 0x5E, 0x80, pn.alpha);
            ui_draw_menu_text(pn.x0 + PAD_X, pn.bodyTop, BODY_SIZE, c, p->body, UI_VALIGN_TOP,
                              UI_INK_LIGHT, NULL);
        }
    }
    ui_end_overlay();
#else
    (void)ctx;
#endif
}
