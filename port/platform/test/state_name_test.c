/*
 * port/platform/test/state_name_test.c
 *
 * Save states across versions: every address a state holds is named
 * (state_xbuild.h, issue 217).  Two synthetic "builds" of one program, each
 * an image in memory with headers, read-only data (a sized constant, string
 * literals, an anonymous constant table), code, port data and the game's
 * data ranges at other places, and its own nm symbol table.  Nothing of the
 * game starts.
 *
 *   android  the image as Android's library maps it: one read and execute
 *            range from the headers through the code, no read-only range;
 *            the symbol file's section lines place the code.  A state's
 *            words (a return address, a game table's start-up pointer to a
 *            literal, a run-time literal at a sized constant's end address,
 *            a 60-byte literal, an EUC-JP literal, a pointer into an
 *            anonymous constant table, two statics of one name in two
 *            files, a game data pointer) carry over into a build where each
 *            moved, every one translated to its place, nothing unnamed.
 *            Without the section lines (the code range the loader's) the
 *            literals are code no unit holds: this is the case issue 217's
 *            states were pinned by.
 *   linux    read-only data in its own range (ELF R, R+X, R loads), no
 *            section lines: the same words carry over.
 *   windows  PE sections at Windows' fixed base (an upper half of 1): the
 *            texts, the long one in a suspended fiber's stack included,
 *            carry over; the anonymous table's word, no text, is kept as a
 *            number (a float next to the integer 1 lands in read-only data
 *            too) and the state still loads.
 *   refuse   a text twice in the later build with other neighbours, a text
 *            the later build lacks, a code word no unit holds (pinned, its
 *            list entry: the reason, the section, the nearest symbol, where
 *            it was found), the list bounded by ICO_XB_LIST.
 *   unwind   words in .eh_frame, .eh_frame_hdr and .gcc_except_table are
 *            numbers: kept as plain points, the state resumes exactly; a
 *            v0.12.5 record that listed such a word unnamed resumes too;
 *            code and data words nothing names still refuse.
 *   hashed   a window longer than the record's pool holds: named by its
 *            length, hash and first bytes, found again; missing refused.
 *   kept     the windows kept between a run's saves: a second save searches
 *            the read-only data for nothing the first one did, one more
 *            word alone is searched for, another image's windows are not
 *            used, and every record's bytes are those of a save that
 *            searches for them all.
 *   index    many words' windows found through the index of the read-only
 *            data are those found by reading it all: small windows, three
 *            ranges of odd lengths, 6 bytes at a range's very end.
 *   format   a version 2 record (a text point of at most 24 bytes) loads
 *            as before; a version 2 record's unnamed words refuse with the
 *            words they always had and no list; a damaged version 3 window.
 *   sections a GNU ld map's output sections (a long name's numbers on the
 *            next line), the code range from them, the image they make.
 *   local    a word inside a compiler-private switch table no symbol names
 *            (ICO_XB_LOCAL_RULE): its window grown into the constant before
 *            it is lost when the table moves by padding; the saving build's
 *            objects (its legacy table's locals.z) find it by the object at
 *            its key and ordinal, or by its bytes among its key's objects,
 *            and refuse it changed, gone or twice (an object of no given size
 *            at its ordinal is never taken).  A build that names such
 *            objects saves the word by the object's ordinal and contents
 *            though its name is held once, and finds it numbered otherwise.
 *   namesake a function pointer to a changed static of a repeated name
 *            (ICO_XB_NAMESAKE_RULE): refused without the saving version's
 *            functions, loaded with them when its namesake is unchanged,
 *            refused when both changed, when the changed one holds its
 *            namesake's code, when this build holds one of the name, and
 *            for a return address inside it; every refusal of the rule
 *            a case of its own (test_namesake_cases): two old namesakes of
 *            one code swapped and changed, two of three of one code, a
 *            namesake added in front, the record's start not the table's,
 *            a namesake's row or the changed one's own row missing.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../test/ico_check.h"
#include "code_hash.h"
#include "miniz.h"
#include "state_legacy.h"
#include "state_legacy_judge.h"
#include "state_reloc.h"
#include "state_frames.h"
#include "state_syms.h"
#include "state_xbuild.h"
#include "xxh3.h"

enum { LAY_ANDROID, LAY_LINUX, LAY_WINDOWS };

static const char *const kLayName[3] = {"android", "linux", "windows"};

#define IMG_BYTES 0xA000u
#define HDR_BYTES 0x200u /* the headers; .rodata starts here */
#define TEXT_BYTES 0x4000u
#define GDATA_BYTES 0x400u
#define GBSS_BYTES 0x800u
/* Nb.unwind: .gcc_except_table, .eh_frame_hdr and .eh_frame between
   .rodata and the code, as Android's library lays them out */
#define UNW_LO 0x1700u
#define UNW_HDR 0x1780u
#define UNW_EH 0x1800u

/* the literals (kLong longer than a version 2 text point's 24 bytes) */
static const char kSleep[] = "SleepThread";
static const char kOn[] = "On";
static const char kLong[] = "iosMcMgrDelete: request busy, the card manager waits for it\n";
static const unsigned char kEuc[] = {0xa5, 0xb5, 0xa5, 0xa6, 0xa5, 0xf3, 0xa5, 0xc9,
                                     0x20, 0xa5, 0xb9, 0xa5, 0xec, 0xa5, 0xc3, 0xa5,
                                     0xc9, 0x20, 0xb3, 0xab, 0xbb, 0xcf, '\n', 0x00};

typedef struct Nb {
    uint8_t *mem;
    uint64_t lo, hi;
    uint64_t o_text; /* .rodata is [HDR_BYTES, o_text) */
    uint64_t o_names, o_after, o_sleep, o_on, o_long, o_euc, o_tab;
    uint64_t o_data_a, o_data_b, o_gdata, o_gbss;
    uint64_t o_dup;   /* 0, or a second "SleepThread" */
    uint64_t o_relro; /* two "t.c:kTab" and a private table, read-only once loaded */
    int relro_tweak;  /* the second kTab's contents changed */
    int no_long;
    int unwind; /* the section lines end .rodata at UNW_LO: the unwinder's tables after it */
    uint64_t snap[GDATA_BYTES / 8];
    IcoSymTab *tab;
} Nb;

static void put32le(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

static uint32_t get32le(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static void put64le(uint8_t *p, uint64_t v)
{
    put32le(p, (uint32_t)v);
    put32le(p + 4, (uint32_t)(v >> 32));
}

/* which: 0 the saving build, 1 the later one (everything moved) */
static void nb_make(Nb *b, int which)
{
    memset(b, 0, sizeof *b);
    b->mem = (uint8_t *)calloc(1, IMG_BYTES);
    b->lo = (uint64_t)(uintptr_t)b->mem;
    b->hi = b->lo + IMG_BYTES;
    if (which == 0) {
        b->o_text = 0x2000;
        b->o_names = 0x300;
        b->o_after = 0; /* the sized constant's end: "SleepThread" itself */
        b->o_sleep = 0x320;
        b->o_on = 0x340;
        b->o_long = 0x400;
        b->o_euc = 0x480;
        b->o_tab = 0x500;
        b->o_data_a = 0x8000;
        b->o_data_b = 0x8010;
        b->o_gdata = 0x9000;
        b->o_gbss = 0x9400;
        b->o_relro = 0x8800;
    } else {
        b->o_text = 0x2400;
        b->o_names = 0x600;
        b->o_after = 0x620; /* another literal at the constant's end */
        b->o_sleep = 0x700;
        b->o_on = 0x380;
        b->o_long = 0x900;
        b->o_euc = 0x800;
        b->o_tab = 0xA00;
        b->o_data_a = 0x8100;
        b->o_data_b = 0x8120;
        b->o_gdata = 0x9100;
        b->o_gbss = 0x9500;
        b->o_relro = 0x8900;
    }
}

static void nb_fill(Nb *b)
{
    uint8_t *m = b->mem;
    uint32_t i;
    static const uint8_t f_main[7] = {0x55, 0x48, 0x89, 0xE5, 0x90, 0xC9, 0xC3};

    memset(m, 0, IMG_BYTES);
    /* headers: bytes no constant of the test holds */
    m[0] = 0x7F;
    m[1] = 'E';
    m[2] = 'L';
    m[3] = 'F';
    for (i = 4; i < HDR_BYTES; i++) {
        m[i] = (uint8_t)(0xA0 + (i * 7u) % 0x3Fu);
    }
    memcpy(m + b->o_names, "NAMESNAMESNAMESNAMESNAMESNAMESNA", 32);
    if (b->o_after != 0) {
        memcpy(m + b->o_after, "XYZ", 4);
    }
    memcpy(m + b->o_sleep, kSleep, sizeof kSleep);
    memcpy(m + b->o_on, kOn, sizeof kOn);
    if (!b->no_long) {
        memcpy(m + b->o_long, kLong, sizeof kLong);
    }
    memcpy(m + b->o_euc, kEuc, sizeof kEuc);
    for (i = 0; i < 8; i++) {
        put32le(m + b->o_tab + 4u * i, i + 1u);
    }
    if (b->o_dup != 0) {
        m[b->o_dup - 1] = 'Q';
        memcpy(m + b->o_dup, kSleep, sizeof kSleep);
    }
    memset(m + b->o_text, 0xCC, TEXT_BYTES);
    m[b->o_text + 0x20] = 0xC3;  /* ico_diag_init */
    m[b->o_text + 0x100] = 0xC3; /* ico_diag_log */
    memcpy(m + b->o_text + 0x200, f_main, sizeof f_main);
    m[b->o_text + 0x3F00] = 0xC3; /* f_last */
    /* .data.rel.ro: each object a relocated pointer (this build's own
       address) and constants */
    put64le(m + b->o_relro, b->lo + b->o_on);
    put64le(m + b->o_relro + 8, 0x11);
    put64le(m + b->o_relro + 16, 0x12);
    put64le(m + b->o_relro + 24, 0x13);
    put64le(m + b->o_relro + 0x20, b->lo + b->o_long);
    put64le(m + b->o_relro + 0x28, 0x21);
    put64le(m + b->o_relro + 0x30, b->relro_tweak ? 0x99 : 0x22);
    put64le(m + b->o_relro + 0x38, 0x23);
    put64le(m + b->o_relro + 0x40, b->lo + b->o_euc);
    put64le(m + b->o_relro + 0x48, 0x31);
    /* tableA[0] (gdata + 0x40) holds a pointer to "On" at start-up */
    memset(b->snap, 0, sizeof b->snap);
    b->snap[0x40 / 8] = b->lo + b->o_on;
}

static size_t nb_nm(const Nb *b, int sections, char *out, size_t size)
{
    size_t n = 0;

#define LINE3(off, ty, name)                                                                       \
    n += (size_t)snprintf(out + n, size - n, "%016llx %c %s\n", (unsigned long long)(off), ty, name)
#define LINE4(off, sz, ty, name)                                                                   \
    n += (size_t)snprintf(out + n, size - n, "%016llx %016llx %c %s\n", (unsigned long long)(off), \
                          (unsigned long long)(sz), ty, name)
#define LINE5(off, sz, ty, name, file)                                                             \
    n += (size_t)snprintf(out + n, size - n, "%016llx %016llx %c %s %s\n",                         \
                          (unsigned long long)(off), (unsigned long long)(sz), ty, name, file)
#define SECTION(off, sz, fl, name)                                                                 \
    n += (size_t)snprintf(out + n, size - n, "section %016llx %06llx %s %s\n",                     \
                          (unsigned long long)(off), (unsigned long long)(sz), fl, name)
    LINE3(b->o_text + 0x20, 'T', "ico_diag_init");
    LINE3(b->o_text + 0x100, 'T', "ico_diag_log");
    LINE3(b->o_text + 0x200, 'T', "f_main");
    LINE3(b->o_text + 0x3F00, 'T', "f_last");
    LINE4(b->o_names, 0x20, 'r', "kNames");
    LINE5(b->o_data_a, 8, 'd', "s_count", "a.c");
    LINE5(b->o_data_b, 8, 'd', "s_count", "b.c");
    /* two statics of one name in two files of one name, and a compiler's
       private table as tools/android_syms_lines.py names it from the map */
    LINE5(b->o_relro, 0x20, 'd', "kTab", "t.c");
    LINE5(b->o_relro + 0x20, 0x20, 'd', "kTab", "t.c");
    LINE5(b->o_relro + 0x40, 0x10, 'd', ".Lswitch.table.f_main", "t");
    LINE4(b->o_gdata, 0x40, 'D', "systemStatus");
    LINE4(b->o_gdata + 0x40, 0x40, 'D', "tableA");
    LINE4(b->o_gbss + 0x10, 4, 'B', "stage_no");
    if (sections) {
        /* as tools/package_android.sh writes them from the section headers */
        if (b->unwind) {
            SECTION(HDR_BYTES, UNW_LO - HDR_BYTES, "AMS", ".rodata");
            SECTION(UNW_LO, UNW_HDR - UNW_LO, "A", ".gcc_except_table");
            SECTION(UNW_HDR, UNW_EH - UNW_HDR, "A", ".eh_frame_hdr");
            SECTION(UNW_EH, b->o_text - UNW_EH, "A", ".eh_frame");
        } else {
            SECTION(HDR_BYTES, b->o_text - HDR_BYTES, "AMS", ".rodata");
        }
        SECTION(b->o_text, TEXT_BYTES, "AX", ".text");
        SECTION(0x8000, 0x800, "WA", ".data");
        SECTION(0x8800, 0x800, "WA", ".data.rel.ro");
        SECTION(b->o_gdata, GDATA_BYTES, "WA", "ico_gdata");
        SECTION(b->o_gbss, GBSS_BYTES, "WA", "ico_gbss");
    }
#undef LINE3
#undef LINE4
#undef LINE5
#undef SECTION
    return n;
}

/* the image as ico_state_image_range reports it for the layout */
static void nb_image(const Nb *b, int lay, IcoStateImage *im)
{
    memset(im, 0, sizeof *im);
    im->lo = b->lo;
    im->hi = b->hi;
    im->text_hi = b->lo + b->o_text + TEXT_BYTES;
    if (lay == LAY_ANDROID) {
        /* one R+X load from the headers: no read-only load */
        im->text_lo = b->lo;
        return;
    }
    im->text_lo = b->lo + b->o_text;
    im->n_ro = 1;
    im->ro_lo[0] = b->lo + (lay == LAY_WINDOWS ? HDR_BYTES : 0u); /* .rdata; ELF's R load */
    im->ro_hi[0] = b->lo + b->o_text;
}

/* the image start the number rule and the load's pin rule judge by */
static uint64_t judge(int lay)
{
    return lay == LAY_WINDOWS ? 0x0000000140000000ull
           : lay == LAY_LINUX ? 0x0000555555554000ull
                              : 0x0000007400000000ull;
}

static void nb_parse(Nb *b, int lay, int sections)
{
    char text[4096], why[160];
    IcoSymTabEnv e;
    IcoStateImage im;
    const size_t n = nb_nm(b, sections, text, sizeof text);

    nb_image(b, lay, &im);
    memset(&e, 0, sizeof e);
    e.anchor = "ico_diag_init";
    e.anchor_addr = b->lo + b->o_text + 0x20;
    e.check = "ico_diag_log";
    e.check_addr = b->lo + b->o_text + 0x100;
    e.image_lo = b->lo;
    e.image_hi = b->hi;
    e.text_lo = im.text_lo;
    e.text_hi = im.text_hi;
    e.game_lo[0] = b->lo + b->o_gdata;
    e.game_hi[0] = e.game_lo[0] + GDATA_BYTES;
    e.game_lo[1] = b->lo + b->o_gbss;
    e.game_hi[1] = e.game_lo[1] + GBSS_BYTES;
    e.arch = ICO_CODE_RAW;
    ico_symtab_free(b->tab);
    b->tab = ico_symtab_parse(text, n, &e, why, sizeof why);
    CHECK(b->tab != NULL, "%s: the synthetic build's table: %s", kLayName[lay], why);
}

static void nb_free(Nb *b)
{
    ico_symtab_free(b->tab);
    free(b->mem);
    b->tab = NULL;
    b->mem = NULL;
}

/* A saves the n words (strict), read from `where`; the section */
static void *save_words(const Nb *a, int lay, const uint64_t *w, int n, const char *where,
                        size_t *bytes, IcoXbStats *st)
{
    IcoXbProc p;
    IcoXbRefs *r;
    void *sec = NULL;

    memset(&p, 0, sizeof p);
    p.tab = a->tab;
    nb_image(a, lay, &p.image);
    p.game_lo[0] = a->lo + a->o_gdata;
    p.game_hi[0] = p.game_lo[0] + GDATA_BYTES;
    p.game_lo[1] = a->lo + a->o_gbss;
    p.game_hi[1] = p.game_lo[1] + GBSS_BYTES;
    p.snap = a->snap;
    p.snap_words = GDATA_BYTES / 8;
    p.any_address = 1;
    p.judge_lo = judge(lay);
    *bytes = 0;
    memset(st, 0, sizeof *st);
    r = ico_xb_begin(&p);
    CHECK(r != NULL, "ico_xb_begin");
    if (r == NULL) {
        return NULL;
    }
    ico_xb_where(r, where);
    ico_xb_scan(r, w, (size_t)n * 8u, (uint64_t)(uintptr_t)w, 1);
    CHECK(ico_xb_finish(r, &sec, bytes, st) == 0, "ico_xb_finish");
    return sec;
}

static int check_words(const void *sec, size_t n, const Nb *b, const Nb *a, int lay,
                       IcoXbVerdict *v)
{
    IcoXbNow now;

    memset(&now, 0, sizeof now);
    now.tab = b->tab;
    nb_image(b, lay, &now.image);
    now.game_lo[0] = b->lo + b->o_gdata;
    now.game_hi[0] = now.game_lo[0] + GDATA_BYTES;
    now.game_lo[1] = b->lo + b->o_gbss;
    now.game_hi[1] = now.game_lo[1] + GBSS_BYTES;
    now.snap = b->snap;
    now.snap_words = GDATA_BYTES / 8;
    now.old_game_lo[0] = a->lo + a->o_gdata;
    now.old_game_hi[0] = now.old_game_lo[0] + GDATA_BYTES;
    now.old_game_lo[1] = a->lo + a->o_gbss;
    now.old_game_hi[1] = now.old_game_lo[1] + GBSS_BYTES;
    now.old_image_lo = judge(lay);
    now.android = lay == LAY_ANDROID; /* forward placement and page places: Android's alone */
    return ico_xb_check(sec, n, &now, v);
}

/* the verdict's translation over the n words (A's MODULE range); the
   words without one counted in *missed */
static void translate(const IcoXbVerdict *v, const Nb *a, const Nb *b, uint64_t *w, int n,
                      uint64_t *missed)
{
    IcoStateReloc rel;
    IcoStateXlate xl;
    uint64_t first = 0;

    memset(&rel, 0, sizeof rel);
    rel.range[ICO_RELOC_MODULE].lo = a->lo;
    rel.range[ICO_RELOC_MODULE].hi = a->hi;
    rel.range[ICO_RELOC_MODULE].delta = (int64_t)(b->lo - a->lo);
    memset(&xl, 0, sizeof xl);
    xl.span = v->span;
    xl.n_span = v->n_span;
    xl.point = v->point;
    xl.n_point = v->n_point;
    xl.missed = missed;
    xl.first_missed = &first;
    rel.xlate = &xl;
    *missed = 0;
    (void)ico_state_reloc_scan(&rel, w, (size_t)n * 8u, NULL);
}

/* the words a state of A holds */
enum { W_RET, W_SNAP, W_SLEEP, W_LONG, W_EUC, W_TAB, W_A, W_B, W_GAME, W_COUNT };

static void state_words(const Nb *a, uint64_t w[W_COUNT])
{
    w[W_RET] = a->lo + a->o_text + 0x200 + 4; /* inside f_main */
    w[W_SNAP] = a->lo + a->o_on;              /* tableA[0]'s start-up value */
    w[W_SLEEP] = a->lo + a->o_sleep;          /* at kNames' end address */
    w[W_LONG] = a->lo + a->o_long;
    w[W_EUC] = a->lo + a->o_euc;
    w[W_TAB] = a->lo + a->o_tab + 12; /* the table's fourth entry */
    w[W_A] = a->lo + a->o_data_a + 4; /* a.c's s_count */
    w[W_B] = a->lo + a->o_data_b;     /* b.c's s_count */
    w[W_GAME] = a->lo + a->o_gdata + 8;
}

static void want_words(const Nb *b, uint64_t w[W_COUNT])
{
    state_words(b, w);
}

static void test_carry(int lay)
{
    const char *const L = kLayName[lay];
    const int sections = lay == LAY_ANDROID;
    Nb a, b;
    IcoXbStats st;
    IcoXbVerdict v;
    uint64_t w[W_COUNT], want[W_COUNT], missed = 0;
    void *sec;
    size_t n = 0;
    int k, i;

    CHECK(sizeof kLong > ICO_XB_CONTENT + 30, "the long literal is past a version 2 point");
    nb_make(&a, 0);
    nb_make(&b, 1);
    nb_fill(&a);
    nb_fill(&b);
    nb_parse(&a, lay, sections);
    nb_parse(&b, lay, sections);
    if (a.tab == NULL || b.tab == NULL) {
        nb_free(&a);
        nb_free(&b);
        return;
    }
    if (sections) {
        CHECK(a.tab->code_from == 1 && a.tab->code_lo == a.lo + a.o_text &&
                  a.tab->code_hi == a.lo + a.o_text + TEXT_BYTES,
              "%s: the code range from the .text line", L);
        CHECK(ico_symtab_data_named(a.tab, ico_symtab_name_hash("kNames"), "kNames", 0) != NULL,
              "%s: kNames, in the executable range, is data", L);
    } else {
        CHECK(a.tab->code_from == 0, "%s: no section line: the loader's code range", L);
    }
    CHECK(ico_symtab_data_named(a.tab, ico_symtab_name_hash("a.c:s_count"), "a.c:s_count", 0) !=
                  NULL &&
              ico_symtab_data_named(a.tab, ico_symtab_name_hash("a.c:s_count"), "a.c:s_count", 0)
                  ->unique,
          "%s: a static of a repeated name, named by its file", L);
    state_words(&a, w);
    /* Windows: the long text as a suspended fiber's stack holds it */
    sec = save_words(&a, lay, w, W_COUNT,
                     lay == LAY_WINDOWS ? "fiber slot 5's stack" : "the test's words", &n, &st);
    if (lay == LAY_WINDOWS) {
        CHECK(sec != NULL && (st.flags & ICO_XB_UNNAMED) != 0 && st.left == 1 &&
                  st.first_unnamed == w[W_TAB] && st.listed == 1 &&
                  st.list[0].reason == ICO_XB_WHY_NUMBER,
              "%s: the table's word, no text, is kept as a number (%u left, flags %#x)", L, st.left,
              st.flags);
        CHECK(st.windows == 3 && st.texts == 3 && st.points == 4,
              "%s: three texts by their windows, the start-up value (%u windows, %u texts, %u "
              "points)",
              L, st.windows, st.texts, st.points);
    } else {
        CHECK(sec != NULL && (st.flags & ICO_XB_UNNAMED) == 0 && st.left == 0,
              "%s: nothing unnamed (%u left, first 0x%llx, flags %#x)", L, st.left,
              (unsigned long long)st.first_unnamed, st.flags);
        CHECK(
            st.windows == 4 && st.texts == 3 && st.points == 5,
            "%s: four windows (three texts), the start-up value (%u windows, %u texts, %u points)",
            L, st.windows, st.texts, st.points);
    }
    CHECK(st.units == 1 && st.positions == 1 && st.data == 2,
          "%s: f_main with a frame inside, the two statics (%u units, %u data)", L, st.units,
          st.data);
    CHECK(st.code_from == sections, "%s: the record's code range source", L);
    k = sec != NULL ? check_words(sec, n, &b, &a, lay, &v) : ICO_XB_BAD;
    CHECK(k == ICO_XB_OK && v.version == ICO_XB_VERSION, "%s: B loads A's state: %d %s", L, k,
          v.why);
    if (k == ICO_XB_OK) {
        CHECK(v.windows == (lay == LAY_WINDOWS ? 3u : 4u), "%s: the windows found again (%u)", L,
              v.windows);
        translate(&v, &a, &b, w, W_COUNT, &missed);
        want_words(&b, want);
        if (lay == LAY_WINDOWS) {
            want[W_TAB] = a.lo + a.o_tab + 12; /* kept as the number it may be */
        }
        for (i = 0; i < W_COUNT; i++) {
            CHECK(w[i] == want[i], "%s: word %d translated to 0x%llx, wanted 0x%llx", L, i,
                  (unsigned long long)w[i], (unsigned long long)want[i]);
        }
        CHECK(missed == (lay == LAY_WINDOWS ? 1u : 0u), "%s: words without a translation: %llu", L,
              (unsigned long long)missed);
    }
    ico_xb_verdict_free(&v);
    free(sec);
    nb_free(&a);
    nb_free(&b);
}

static void test_refuse(void)
{
    Nb a, b;
    IcoXbStats st;
    IcoXbVerdict v;
    uint64_t w[W_COUNT], code[20];
    void *sec;
    size_t n = 0;
    int k, i;

    nb_make(&a, 0);
    nb_make(&b, 1);
    nb_fill(&a);
    b.o_dup = 0x1000; /* a second "SleepThread", after a 'Q' */
    nb_fill(&b);
    nb_parse(&a, LAY_ANDROID, 1);
    nb_parse(&b, LAY_ANDROID, 1);
    if (a.tab == NULL || b.tab == NULL) {
        nb_free(&a);
        nb_free(&b);
        return;
    }
    state_words(&a, w);
    sec = save_words(&a, LAY_ANDROID, w, W_COUNT, "the test's words", &n, &st);
    k = sec != NULL ? check_words(sec, n, &b, &a, LAY_ANDROID, &v) : ICO_XB_BAD;
    CHECK(k == ICO_XB_DATA && strstr(v.why, "the text \"SleepThread\" is in more than one place "
                                            "here") != NULL,
          "a text twice in the later build: %d %s", k, v.why);
    ico_xb_verdict_free(&v);
    b.o_dup = 0;
    b.no_long = 1;
    nb_fill(&b);
    k = sec != NULL ? check_words(sec, n, &b, &a, LAY_ANDROID, &v) : ICO_XB_BAD;
    CHECK(k == ICO_XB_DATA && strstr(v.why, "\"iosMcMgrDelete: request busy") != NULL &&
              strstr(v.why, "is missing here") != NULL,
          "a text the later build lacks: %d %s", k, v.why);
    ico_xb_verdict_free(&v);
    b.no_long = 0;
    nb_fill(&b);
    free(sec);

    /* a code word no unit holds (.text before ico_diag_init): pinned, listed */
    code[0] = a.lo + a.o_text + 8;
    sec = save_words(&a, LAY_ANDROID, code, 1, "the test's words", &n, &st);
    CHECK(sec != NULL && (st.flags & ICO_XB_UNNAMED) != 0 && st.left == 1 && st.listed == 1,
          "a code word no unit holds: unnamed (%u)", st.left);
    if (st.listed == 1) {
        const IcoXbUnnamed *u = &st.list[0];

        CHECK(u->word == code[0] && u->reason == ICO_XB_WHY_CODE &&
                  strcmp(u->section, ".text") == 0 && strcmp(u->sym, "kNames") == 0 &&
                  u->sym_off == code[0] - (a.lo + a.o_names) &&
                  strcmp(u->where, "the test's words") == 0 &&
                  u->at == (uint64_t)(uintptr_t)&code[0],
              "the save's list: 0x%llx %u %s %s+0x%llx %s at 0x%llx", (unsigned long long)u->word,
              u->reason, u->section, u->sym, (unsigned long long)u->sym_off, u->where,
              (unsigned long long)u->at);
    }
    k = sec != NULL ? check_words(sec, n, &b, &a, LAY_ANDROID, &v) : ICO_XB_BAD;
    CHECK(k == ICO_XB_PINNED && v.by_unnamed && strstr(v.why, "no symbol names") != NULL &&
              v.listed == 1 && v.list[0].word == code[0] && v.list[0].reason == ICO_XB_WHY_CODE &&
              strcmp(v.list[0].section, ".text") == 0 &&
              strcmp(v.list[0].where, "the test's words") == 0,
          "the load's refusal and the state's list: %d %s (%u listed)", k, v.why, v.listed);
    ico_xb_verdict_free(&v);
    free(sec);

    /* more such words than the list holds: all counted, ICO_XB_LIST listed */
    for (i = 0; i < 20; i++) {
        code[i] = a.lo + a.o_text + (uint64_t)i; /* [.text, ico_diag_init) */
    }
    sec = save_words(&a, LAY_ANDROID, code, 20, "the test's words", &n, &st);
    CHECK(sec != NULL && st.left == 20 && st.listed == ICO_XB_LIST,
          "twenty unnamed words: %u counted, %u listed", st.left, st.listed);
    k = sec != NULL ? check_words(sec, n, &b, &a, LAY_ANDROID, &v) : ICO_XB_BAD;
    CHECK(k == ICO_XB_PINNED && v.left == 20 && v.listed == ICO_XB_LIST,
          "the load reads the bounded list: %u of %u", v.listed, v.left);
    ico_xb_verdict_free(&v);
    free(sec);
    nb_free(&a);
    nb_free(&b);
}

/* --- words in the unwinder's tables -------------------------------------------------- */

/* a version 3 record as builds up to v0.12.5 wrote one whose words nothing
   names lie in the image: no units, data or points, the n listed words
   (each with its section's name and reason, found in "the game's bss") and
   `left` counted */
static size_t v3_unnamed_record(uint8_t *out, size_t cap, uint64_t layout, int arch,
                                const uint64_t *word, const char *const *section,
                                const unsigned *reason, unsigned n, unsigned left)
{
    static const char kWhere[] = "the game's bss";
    size_t ns = 1u + sizeof kWhere, total;
    uint32_t at_where = 1u, at_sec[4];
    uint8_t *str;
    unsigned i;

    for (i = 0; i < n && i < 4u; i++) {
        at_sec[i] = (uint32_t)ns;
        ns += strlen(section[i]) + 1u;
    }
    total = 80u + (size_t)n * 40u + ns;
    if (n > 4u || total > cap) {
        return 0;
    }
    memset(out, 0, total);
    put32le(out, ICO_XB_MAGIC);
    put32le(out + 4, 3);
    put32le(out + 8, ICO_XB_TABLE | ICO_XB_UNNAMED);
    put32le(out + 12, ICO_CODE_HASH_RULES);
    put32le(out + 16, (uint32_t)arch);
    put32le(out + 36, (uint32_t)ns);
    put64le(out + 40, layout);
    put64le(out + 48, n > 0 ? word[0] : 0);
    put32le(out + 56, n);
    put32le(out + 60, left);
    put32le(out + 68, n);
    str = out + 80u + (size_t)n * 40u;
    memcpy(str + at_where, kWhere, sizeof kWhere);
    for (i = 0; i < n; i++) {
        uint8_t *q = out + 80u + (size_t)i * 40u;

        put64le(q, word[i]);
        put64le(q + 8, 0x0000007400009398ull + 8u * i); /* where it was found */
        put32le(q + 24, at_where);
        put32le(q + 28, at_sec[i]);
        put32le(q + 36, reason[i]);
        memcpy(str + at_sec[i], section[i], strlen(section[i]) + 1u);
    }
    return total;
}

/* A word whose address lies in .eh_frame, .eh_frame_hdr or
   .gcc_except_table is a number (a stage's name "proto" in the game's bss
   was 0x6f746f7270, inside v0.12.5's .eh_frame on a phone): the save keeps
   it as a plain point and the state carries over exactly, the word as it
   was.  A record that left such words unnamed (v0.12.5's) carries over
   too when its list names each one there.  A word in the code or in
   writable data that nothing names still refuses, with the words it
   always had. */
static void test_unwind(void)
{
    Nb a, b;
    IcoXbStats st;
    IcoXbVerdict v;
    uint64_t w[4], orig[4], missed = 0;
    uint8_t rec[512];
    void *sec;
    size_t n = 0;
    int k, i;

    nb_make(&a, 0);
    nb_make(&b, 1);
    a.unwind = 1;
    b.unwind = 1;
    nb_fill(&a);
    nb_fill(&b);
    nb_parse(&a, LAY_ANDROID, 1);
    nb_parse(&b, LAY_ANDROID, 1);
    if (a.tab == NULL || b.tab == NULL) {
        nb_free(&a);
        nb_free(&b);
        return;
    }
    CHECK(ico_xb_plain_section(".eh_frame") && ico_xb_plain_section(".eh_frame_hdr") &&
              ico_xb_plain_section(".gcc_except_table") && !ico_xb_plain_section(".rodata") &&
              !ico_xb_plain_section(".text") && !ico_xb_plain_section(".data") &&
              !ico_xb_plain_section(".eh_frame.x") && !ico_xb_plain_section("") &&
              !ico_xb_plain_section(NULL),
          "the unwinder's tables by their exact names");

    /* this build's save: three numbers in the three tables, a static */
    w[0] = a.lo + UNW_EH + 0x10;
    w[1] = a.lo + UNW_HDR + 4;
    w[2] = a.lo + UNW_LO + 8;
    w[3] = a.lo + a.o_data_b; /* b.c's s_count */
    memcpy(orig, w, sizeof w);
    sec = save_words(&a, LAY_ANDROID, w, 4, "the game's bss", &n, &st);
    CHECK(sec != NULL && (st.flags & ICO_XB_UNNAMED) == 0 && st.left == 0 && st.plain == 3 &&
              st.points == 0 && st.data == 1 &&
              (st.first_plain == w[0] || st.first_plain == w[1] || st.first_plain == w[2]) &&
              ico_xb_plain_section(st.plain_section),
          "the save keeps the unwind tables' words as numbers (%u plain, first 0x%llx in %s; %u "
          "left, %u points, %u data, flags %#x)",
          st.plain, (unsigned long long)st.first_plain, st.plain_section, st.left, st.points,
          st.data, st.flags);
    k = sec != NULL ? check_words(sec, n, &b, &a, LAY_ANDROID, &v) : ICO_XB_BAD;
    CHECK(k == ICO_XB_OK && v.plain == 3 && v.points == 0 && ico_xb_plain_section(v.plain_section),
          "the later build resumes it exactly: %d %s (%u plain, %u points)", k, v.why, v.plain,
          v.points);
    if (k == ICO_XB_OK) {
        translate(&v, &a, &b, w, 4, &missed);
        for (i = 0; i < 3; i++) {
            CHECK(w[i] == orig[i], "the number %d kept as it was: 0x%llx, wanted 0x%llx", i,
                  (unsigned long long)w[i], (unsigned long long)orig[i]);
        }
        CHECK(w[3] == b.lo + b.o_data_b, "the static translated: 0x%llx", (unsigned long long)w[3]);
        CHECK(missed == 0, "words without a translation: %llu", (unsigned long long)missed);
    }
    ico_xb_verdict_free(&v);
    free(sec);

    /* beside a word in writable data that nothing names: still refused */
    w[0] = a.lo + UNW_EH + 0x10;
    w[1] = a.lo + 0x8400; /* .data, no symbol there */
    sec = save_words(&a, LAY_ANDROID, w, 2, "the game's bss", &n, &st);
    CHECK(sec != NULL && st.plain == 1 && st.left == 1 && st.listed == 1 &&
              st.list[0].word == w[1] && st.list[0].reason == ICO_XB_WHY_DATA &&
              strcmp(st.list[0].section, ".data") == 0,
          "a data word nothing names stays unnamed (%u plain, %u left)", st.plain, st.left);
    k = sec != NULL ? check_words(sec, n, &b, &a, LAY_ANDROID, &v) : ICO_XB_BAD;
    CHECK(k == ICO_XB_PINNED && v.by_unnamed && strstr(v.why, "no symbol names") != NULL,
          "and refuses: %d %s", k, v.why);
    ico_xb_verdict_free(&v);
    free(sec);
    /* a code word no unit holds: still refused */
    w[0] = a.lo + a.o_text + 8;
    sec = save_words(&a, LAY_ANDROID, w, 1, "the game's bss", &n, &st);
    CHECK(sec != NULL && st.plain == 0 && st.left == 1 && st.list[0].reason == ICO_XB_WHY_CODE,
          "a code word no unit holds stays unnamed (%u plain, %u left)", st.plain, st.left);
    k = sec != NULL ? check_words(sec, n, &b, &a, LAY_ANDROID, &v) : ICO_XB_BAD;
    CHECK(k == ICO_XB_PINNED && v.by_unnamed, "and refuses: %d %s", k, v.why);
    ico_xb_verdict_free(&v);
    free(sec);

    /* v0.12.5's record: the word left unnamed, listed in .eh_frame */
    {
        const uint64_t old = 0x0000007400001810ull; /* above judge(LAY_ANDROID) */
        const uint64_t two[2] = {old, 0x0000007400008400ull};
        static const char *const kEh[2] = {".eh_frame", ".eh_frame"};
        static const char *const kEhData[2] = {".eh_frame", ".data"};
        static const char *const kText[1] = {".text"};
        static const unsigned kData[2] = {ICO_XB_WHY_DATA, ICO_XB_WHY_DATA};
        static const unsigned kCode[1] = {ICO_XB_WHY_CODE};
        const uint64_t lay = b.tab->layout_hash;
        const int arch = b.tab->env.arch;
        IcoStateXlate xl;
        uint64_t to = 0;

        n = v3_unnamed_record(rec, sizeof rec, lay, arch, two, kEh, kData, 1, 1);
        k = n > 0 ? check_words(rec, n, &b, &a, LAY_ANDROID, &v) : ICO_XB_BAD;
        CHECK(k == ICO_XB_OK && !v.by_unnamed && v.left == 1 && v.plain == 1 &&
                  v.first_plain == old && strcmp(v.plain_section, ".eh_frame") == 0,
              "v0.12.5's state with a number in .eh_frame resumes exactly: %d %s (%u plain)", k,
              v.why, v.plain);
        if (k == ICO_XB_OK) {
            memset(&xl, 0, sizeof xl);
            xl.span = v.span;
            xl.n_span = v.n_span;
            xl.point = v.point;
            xl.n_point = v.n_point;
            CHECK(ico_state_xlate(&xl, old, &to) && to == old, "the number kept as it was: 0x%llx",
                  (unsigned long long)to);
        }
        ico_xb_verdict_free(&v);
        /* one of them in writable data: refused as before */
        n = v3_unnamed_record(rec, sizeof rec, lay, arch, two, kEhData, kData, 2, 2);
        k = n > 0 ? check_words(rec, n, &b, &a, LAY_ANDROID, &v) : ICO_XB_BAD;
        CHECK(k == ICO_XB_PINNED && v.by_unnamed && v.plain == 0 &&
                  strcmp(v.why, "it holds a program address no symbol names (0x7400001810, 2 such "
                                "words): the version that saved it left them unnamed") == 0,
              "a word in .data beside it refuses: %d %s", k, v.why);
        ico_xb_verdict_free(&v);
        /* more counted than listed: refused */
        n = v3_unnamed_record(rec, sizeof rec, lay, arch, two, kEh, kData, 1, 2);
        k = n > 0 ? check_words(rec, n, &b, &a, LAY_ANDROID, &v) : ICO_XB_BAD;
        CHECK(k == ICO_XB_PINNED && v.by_unnamed, "a word the list does not show refuses: %d %s", k,
              v.why);
        ico_xb_verdict_free(&v);
        /* in the code, or in .eh_frame for a code reason: refused */
        n = v3_unnamed_record(rec, sizeof rec, lay, arch, two, kText, kCode, 1, 1);
        k = n > 0 ? check_words(rec, n, &b, &a, LAY_ANDROID, &v) : ICO_XB_BAD;
        CHECK(k == ICO_XB_PINNED && v.by_unnamed, "a code word refuses: %d %s", k, v.why);
        ico_xb_verdict_free(&v);
        n = v3_unnamed_record(rec, sizeof rec, lay, arch, two, kEh, kCode, 1, 1);
        k = n > 0 ? check_words(rec, n, &b, &a, LAY_ANDROID, &v) : ICO_XB_BAD;
        CHECK(k == ICO_XB_PINNED && v.by_unnamed, "a code reason in .eh_frame refuses: %d %s", k,
              v.why);
        ico_xb_verdict_free(&v);
    }
    nb_free(&a);
    nb_free(&b);
}

/* --- a window longer than the pool ------------------------------------------------- */

#define BIG_RO 0x500000u /* above ICO_XB_POOL_BYTES less every point's prefix */
#define BIG_TEXT 0x1000u

typedef struct Big {
    uint8_t *mem;
    uint64_t lo, hi, ro_bytes;
    IcoSymTab *tab;
} Big;

/* read-only zeros with one marker at their end, `lead` more zeros ahead;
   the code after them */
static int big_make(Big *g, uint64_t lead, int marker)
{
    char nm[160], why[160];
    IcoSymTabEnv e;

    memset(g, 0, sizeof *g);
    g->ro_bytes = BIG_RO + lead;
    g->mem = (uint8_t *)calloc(1, g->ro_bytes + BIG_TEXT);
    if (g->mem == NULL) {
        return -1;
    }
    g->lo = (uint64_t)(uintptr_t)g->mem;
    g->hi = g->lo + g->ro_bytes + BIG_TEXT;
    if (marker) {
        g->mem[g->ro_bytes - 1] = 0x5A;
    }
    memset(g->mem + g->ro_bytes, 0xCC, BIG_TEXT);
    g->mem[g->ro_bytes + 0x20] = 0xC3;
    g->mem[g->ro_bytes + 0x100] = 0xC3;
    snprintf(nm, sizeof nm, "%016llx T ico_diag_init\n%016llx T ico_diag_log\n",
             (unsigned long long)(g->ro_bytes + 0x20), (unsigned long long)(g->ro_bytes + 0x100));
    memset(&e, 0, sizeof e);
    e.anchor = "ico_diag_init";
    e.anchor_addr = g->lo + g->ro_bytes + 0x20;
    e.check = "ico_diag_log";
    e.check_addr = g->lo + g->ro_bytes + 0x100;
    e.image_lo = g->lo;
    e.image_hi = g->hi;
    e.text_lo = g->lo + g->ro_bytes;
    e.text_hi = g->hi;
    e.arch = ICO_CODE_RAW;
    g->tab = ico_symtab_parse(nm, strlen(nm), &e, why, sizeof why);
    CHECK(g->tab != NULL, "the big table: %s", why);
    return g->tab != NULL ? 0 : -1;
}

static void big_image(const Big *g, IcoStateImage *im)
{
    memset(im, 0, sizeof *im);
    im->lo = g->lo;
    im->hi = g->hi;
    im->text_lo = g->lo + g->ro_bytes;
    im->text_hi = g->hi;
    im->n_ro = 1;
    im->ro_lo[0] = g->lo;
    im->ro_hi[0] = g->lo + g->ro_bytes;
}

static void big_free(Big *g)
{
    ico_symtab_free(g->tab);
    free(g->mem);
}

static void test_hashed(void)
{
    Big a, b;
    IcoXbProc p;
    IcoXbRefs *r;
    IcoXbStats st;
    IcoXbNow now;
    IcoXbVerdict v;
    uint64_t w[1], missed = 0;
    void *sec = NULL;
    size_t n = 0;
    int k;

    if (big_make(&a, 0, 1) != 0 || big_make(&b, 16, 1) != 0) {
        big_free(&a);
        big_free(&b);
        return;
    }
    memset(&p, 0, sizeof p);
    p.tab = a.tab;
    big_image(&a, &p.image);
    p.any_address = 1;
    p.judge_lo = 0x0000007400000000ull;
    w[0] = a.lo + 8; /* in the zeros: unique only with the marker */
    r = ico_xb_begin(&p);
    if (r != NULL) {
        ico_xb_scan(r, w, sizeof w, (uint64_t)(uintptr_t)w, 1);
        CHECK(ico_xb_finish(r, &sec, &n, &st) == 0, "ico_xb_finish");
    }
    CHECK(sec != NULL && st.windows == 1 && (st.flags & ICO_XB_UNNAMED) == 0 && n < BIG_RO / 4,
          "a window of the whole range, its bytes not stored (%u windows, %zu bytes)", st.windows,
          n);
    memset(&now, 0, sizeof now);
    now.tab = b.tab;
    big_image(&b, &now.image);
    now.old_image_lo = 0x0000007400000000ull;
    k = sec != NULL ? ico_xb_check(sec, n, &now, &v) : ICO_XB_BAD;
    CHECK(k == ICO_XB_OK && v.windows == 1, "found again by its hash: %d %s", k, v.why);
    if (k == ICO_XB_OK) {
        IcoStateReloc rel;
        IcoStateXlate xl;
        uint64_t first = 0;

        memset(&rel, 0, sizeof rel);
        rel.range[ICO_RELOC_MODULE].lo = a.lo;
        rel.range[ICO_RELOC_MODULE].hi = a.hi;
        memset(&xl, 0, sizeof xl);
        xl.point = v.point;
        xl.n_point = v.n_point;
        xl.span = v.span;
        xl.n_span = v.n_span;
        xl.missed = &missed;
        xl.first_missed = &first;
        rel.xlate = &xl;
        (void)ico_state_reloc_scan(&rel, w, sizeof w, NULL);
        CHECK(w[0] == b.lo + 16 + 8, "the word at its place past the 16 more zeros");
    }
    ico_xb_verdict_free(&v);
    /* a damaged record: the hashed window storing 1 byte (a save stores
       min(len, ICO_XB_CONTENT)): the search would hash the whole length at
       every place of that byte */
    if (sec != NULL) {
        uint8_t *d = (uint8_t *)malloc(n);

        if (d != NULL) {
            const size_t pts = 80u + (size_t)get32le((const uint8_t *)sec + 20) * 48u +
                               (size_t)get32le((const uint8_t *)sec + 24) * 48u;
            unsigned i, hit = 0;

            memcpy(d, sec, n);
            for (i = 0; i < get32le(d + 28) && !hit; i++) {
                uint8_t *q = d + pts + (size_t)i * 64u;

                if (get32le(q + 8) == 3 && (get32le(q + 20) & 2u) != 0) {
                    put32le(q + 36, 1u);
                    hit = 1;
                }
            }
            CHECK(hit, "the record holds a hashed window");
            k = ico_xb_check(d, n, &now, &v);
            CHECK(k == ICO_XB_BAD && strstr(v.why, "window is damaged") != NULL,
                  "a hashed window of 1 stored byte: refused: %d %s", k, v.why);
            ico_xb_verdict_free(&v);
            free(d);
        }
    }
    b.mem[b.ro_bytes - 1] = 0; /* no marker: missing */
    k = sec != NULL ? ico_xb_check(sec, n, &now, &v) : ICO_XB_BAD;
    CHECK(k == ICO_XB_DATA && strstr(v.why, "is missing here") != NULL, "hashed, missing: %d %s", k,
          v.why);
    ico_xb_verdict_free(&v);
    free(sec);
    big_free(&a);
    big_free(&b);
}

/* --- the windows kept between saves -------------------------------------------------- */

#define KW_WORDS 48

/* one save's record of n words with the windows in k (NULL: none kept) */
static void *kw_save(const Big *g, IcoXbWindows *k, const uint64_t *w, int n, size_t *sn,
                     IcoXbStats *st)
{
    IcoXbProc p;
    IcoXbRefs *r;
    void *sec = NULL;

    *sn = 0;
    memset(st, 0, sizeof *st);
    memset(&p, 0, sizeof p);
    p.tab = g->tab;
    big_image(g, &p.image);
    p.any_address = 1;
    p.judge_lo = 0x0000007400000000ull;
    p.kept = k;
    r = ico_xb_begin(&p);
    if (r != NULL) {
        ico_xb_where(r, "the arena");
        ico_xb_scan(r, w, (size_t)n * sizeof w[0], 0x3C00000000ull, 1);
        CHECK(ico_xb_finish(r, &sec, sn, st) == 0, "ico_xb_finish");
    }
    return sec;
}

/* A save searches the read-only data for each word's window (its cost is
   the data's size times the words, seconds on a slow processor with the
   shaders in the data), so a later save of the run must search only for the
   words no save held yet, and write the same bytes as a save that searches
   for them all. */
static void test_kept_windows(void)
{
    Big a, b;
    IcoXbWindows *k;
    IcoXbStats st, plain;
    uint64_t w[KW_WORDS];
    void *s0, *s1, *s2;
    size_t n0, n1, n2;
    int i;

    if (big_make(&a, 0, 1) != 0 || big_make(&b, 0, 1) != 0) {
        big_free(&a);
        big_free(&b);
        return;
    }
    k = ico_xb_windows_create();
    CHECK(k != NULL, "ico_xb_windows_create");
    for (i = 0; i < KW_WORDS; i++) {
        /* 24 distinct bytes around each word, texts and others */
        const uint64_t at = 0x1000u + (uint64_t)i * 0x100u;
        int j;

        for (j = 0; j < 24; j++) {
            a.mem[at - 12 + (uint64_t)j] = (uint8_t)(j == 20        ? 0
                                                     : (i & 1) != 0 ? 0x21 + (i + j) % 90
                                                                    : 0x80 + (i * 5 + j));
        }
        a.mem[at - 9] = (uint8_t)(i + 1);
        w[i] = a.lo + at;
    }
    memcpy(b.mem, a.mem, a.ro_bytes);
    b.mem[0x1000] ^= 0x40; /* another program: another window at the first word */

    s0 = kw_save(&a, NULL, w, KW_WORDS - 1, &n0, &plain);
    CHECK(plain.windows == KW_WORDS - 1 && plain.searched == KW_WORDS - 1 && plain.known == 0,
          "nothing kept: %u windows, %u searched for, %u known", plain.windows, plain.searched,
          plain.known);
    s1 = kw_save(&a, k, w, KW_WORDS - 1, &n1, &st);
    CHECK(st.searched == KW_WORDS - 1 && st.known == 0, "the first save: %u searched for, %u known",
          st.searched, st.known);
    CHECK(s0 != NULL && s1 != NULL && n0 == n1 && memcmp(s0, s1, n0) == 0,
          "the first save's bytes (%zu, %zu)", n0, n1);
    s2 = kw_save(&a, k, w, KW_WORDS - 1, &n2, &st);
    CHECK(st.searched == 0 && st.known == KW_WORDS - 1,
          "the second save of a run searches for nothing again: %u searched for, %u known",
          st.searched, st.known);
    CHECK(s0 != NULL && s2 != NULL && n0 == n2 && memcmp(s0, s2, n0) == 0,
          "the second save's bytes (%zu, %zu)", n0, n2);
    free(s0);
    free(s2);
    /* one word more: it alone */
    s0 = kw_save(&a, NULL, w, KW_WORDS, &n0, &plain);
    s2 = kw_save(&a, k, w, KW_WORDS, &n2, &st);
    CHECK(st.searched == 1 && st.known == KW_WORDS - 1, "a new word: %u searched for, %u known",
          st.searched, st.known);
    CHECK(s0 != NULL && s2 != NULL && n0 == n2 && memcmp(s0, s2, n0) == 0,
          "the bytes with a new word (%zu, %zu)", n0, n2);
    free(s0);
    free(s2);
    /* another image: nothing kept is used */
    for (i = 0; i < KW_WORDS; i++) {
        w[i] = w[i] - a.lo + b.lo;
    }
    s0 = kw_save(&b, NULL, w, KW_WORDS, &n0, &plain);
    s2 = kw_save(&b, k, w, KW_WORDS, &n2, &st);
    CHECK(st.searched == KW_WORDS && st.known == 0, "another image: %u searched for, %u known",
          st.searched, st.known);
    CHECK(s0 != NULL && s2 != NULL && n0 == n2 && memcmp(s0, s2, n0) == 0,
          "another image's bytes (%zu, %zu)", n0, n2);
    free(s0);
    free(s2);
    free(s1);
    /* more words than the table's first size: it grows, all are known */
    {
        static uint64_t many[1500];

        for (i = 0; i < 1500; i++) {
            const uint64_t at = 0x10000u + (uint64_t)i * 16u;

            snprintf((char *)a.mem + at, 16, "text %d", i);
            many[i] = a.lo + at;
        }
        s1 = kw_save(&a, k, many, 1500, &n1, &st);
        CHECK(st.searched == 1500, "1500 texts: %u searched for", st.searched);
        /* the run's first save: the data is read a few times, not once or
           more for each word */
        CHECK(st.passes <= 64, "1500 texts: the read-only data read %u times", st.passes);
        s2 = kw_save(&a, k, many, 1500, &n2, &st);
        CHECK(st.searched == 0 && st.known == 1500, "1500 texts again: %u searched for, %u known",
              st.searched, st.known);
        CHECK(s1 != NULL && s2 != NULL && n1 == n2 && memcmp(s1, s2, n1) == 0,
              "the 1500 texts' bytes (%zu, %zu)", n1, n2);
        free(s1);
        free(s2);
    }
    ico_xb_windows_free(k);
    big_free(&a);
    big_free(&b);
}

/* --- the index of the read-only data ------------------------------------------------- */

#define IX_WORDS 400
#define IX_RANGES 3

static void *ix_save(const Big *g, const IcoStateImage *im, const uint64_t *w, int n, size_t *sn,
                     IcoXbStats *st)
{
    IcoXbProc p;
    IcoXbRefs *r;
    void *sec = NULL;

    memset(&p, 0, sizeof p);
    p.tab = g->tab;
    p.image = *im;
    p.any_address = 1;
    p.judge_lo = 0x0000007400000000ull;
    r = ico_xb_begin(&p);
    if (r != NULL) {
        ico_xb_scan(r, w, (size_t)n * sizeof w[0], 0x3C00000000ull, 1);
        CHECK(ico_xb_finish(r, &sec, sn, st) == 0, "ico_xb_finish");
    }
    return sec;
}

/* the point of word w in a record, or NULL */
static const uint8_t *ix_point(const void *sec, uint64_t w)
{
    const uint8_t *s = (const uint8_t *)sec;
    const uint8_t *q = s + 80u + (size_t)get32le(s + 20) * 48u + (size_t)get32le(s + 24) * 48u;
    uint32_t i;

    for (i = 0; i < get32le(s + 28); i++, q += 64) {
        if ((get32le(q) | (uint64_t)get32le(q + 4) << 32) == w) {
            return q;
        }
    }
    return NULL;
}

/* Many words together are found through the index, a few alone by reading
   the data (state_xbuild.c window_of): every word's window must be the same
   both ways.  The data is made to trip the index: few different bytes, so
   windows of every small size, in three ranges of odd lengths, two of them
   ending 3 bytes past a whole 4-byte block with 6 bytes that lie nowhere
   else, or in the other's end too. */
static void test_index(void)
{
    static const uint64_t k_lo[IX_RANGES] = {0x1000, 0x9001, 0x20002};
    static const uint64_t k_hi[IX_RANGES] = {0x8003, 0x1F004, 0x24005};
    Big g;
    IcoStateImage im;
    IcoXbStats st;
    uint64_t w[IX_WORDS];
    uint32_t rnd = 20261224u;
    void *all, *few;
    size_t n;
    int round, i, r;

    if (big_make(&g, 0, 0) != 0) {
        big_free(&g);
        return;
    }
    for (round = 0; round < 4; round++) {
        /* round 0 and 1: 3 letters and NUL; 2 and 3: 12 values */
        const uint32_t kinds = round < 2 ? 4u : 12u;
        unsigned windows = 0;

        big_image(&g, &im);
        im.n_ro = IX_RANGES;
        for (i = 0; i < 0x25000; i++) {
            rnd = rnd * 1103515245u + 12345u;
            g.mem[i] = (uint8_t)((rnd >> 16) % kinds == 0 ? 0 : 0x60 + (rnd >> 16) % kinds);
        }
        for (r = 0; r < IX_RANGES; r++) {
            im.ro_lo[r] = g.lo + k_lo[r];
            im.ro_hi[r] = g.lo + k_hi[r];
        }
        /* "x\0" 2 bytes in: its second window is the range's last 6 bytes */
        memcpy(g.mem + k_hi[0] - 6, "QRx\0TU", 6);
        memcpy(g.mem + k_hi[2] - 6, (round & 1) != 0 ? "QRx\0TU" : "qrx\0tu", 6);
        for (i = 0; i < IX_WORDS; i++) {
            r = i % IX_RANGES;
            rnd = rnd * 1103515245u + 12345u;
            w[i] = im.ro_lo[r] + (rnd >> 4) % (im.ro_hi[r] - im.ro_lo[r]);
        }
        w[0] = im.ro_hi[0] - 4;
        w[1] = im.ro_hi[2] - 4;
        w[2] = im.ro_lo[1];
        w[3] = im.ro_hi[1] - 1;
        all = ix_save(&g, &im, w, IX_WORDS, &n, &st);
        CHECK(st.passes < st.searched / 2, "the index is used: %u readings for %u words", st.passes,
              st.searched);
        for (i = 0; i < IX_WORDS && all != NULL; i += 8) {
            int j;

            few = ix_save(&g, &im, w + i, 8, &n, &st);
            for (j = i; j < i + 8 && few != NULL; j++) {
                const uint8_t *a = ix_point(all, w[j]), *b = ix_point(few, w[j]);

                /* the word, its kind, the window's length, place, flags and hash */
                CHECK((a == NULL) == (b == NULL) && (a == NULL || memcmp(a, b, 32) == 0),
                      "round %d word %d (+0x%llx): the same window both ways (%u and %u bytes)",
                      round, j, (unsigned long long)(w[j] - g.lo), a != NULL ? get32le(a + 12) : 0u,
                      b != NULL ? get32le(b + 12) : 0u);
                windows += b != NULL;
            }
            free(few);
        }
        CHECK(windows > IX_WORDS / 2, "round %d: %u windows compared", round, windows);
        free(all);
    }
    big_free(&g);
}

/* --- the format --------------------------------------------------------------------- */

/* a version 2 record: one text point and the flags and words given */
static size_t v2_record(uint8_t *out, unsigned flags, uint64_t layout, int arch, uint64_t old,
                        const char *text, uint64_t first_unnamed, unsigned left)
{
    const unsigned np = text != NULL ? 1u : 0u;
    const size_t total = 64u + np * 48u + 1u;

    memset(out, 0, total);
    put32le(out, ICO_XB_MAGIC);
    put32le(out + 4, 2);
    put32le(out + 8, flags);
    put32le(out + 12, 1); /* the rules every version 2 record was made under */
    put32le(out + 16, (uint32_t)arch);
    put32le(out + 28, np);
    put32le(out + 36, 1); /* the names: "" */
    put64le(out + 40, layout);
    put64le(out + 48, first_unnamed);
    put32le(out + 56, 1);
    put32le(out + 60, left);
    if (np != 0) {
        uint8_t *q = out + 64;

        put64le(q, old);
        put32le(q + 8, 2); /* a text */
        put32le(q + 12, (uint32_t)strlen(text) + 1u);
        memcpy(q + 24, text, strlen(text) + 1u);
    }
    return total;
}

static void test_format(void)
{
    Nb a, b;
    IcoXbStats st;
    IcoXbVerdict v;
    uint8_t rec[160];
    uint64_t w[W_COUNT];
    void *sec;
    size_t n;
    int k;

    nb_make(&a, 0);
    nb_make(&b, 1);
    nb_fill(&a);
    nb_fill(&b);
    nb_parse(&a, LAY_LINUX, 0);
    nb_parse(&b, LAY_LINUX, 0);
    if (a.tab == NULL || b.tab == NULL) {
        nb_free(&a);
        nb_free(&b);
        return;
    }
    /* version 2: a text point, found at the first place that holds it */
    n = v2_record(rec, ICO_XB_TABLE, b.tab->layout_hash, b.tab->env.arch, a.lo + a.o_sleep, kSleep,
                  0, 0);
    k = check_words(rec, n, &b, &a, LAY_LINUX, &v);
    CHECK(k == ICO_XB_OK && v.version == 2 && v.points == 1 && v.windows == 0 && v.listed == 0,
          "a version 2 record loads: %d %s", k, v.why);
    if (k == ICO_XB_OK) {
        uint64_t to = 0;
        IcoStateXlate xl;

        memset(&xl, 0, sizeof xl);
        xl.point = v.point;
        xl.n_point = v.n_point;
        CHECK(ico_state_xlate(&xl, a.lo + a.o_sleep, &to) && to == b.lo + b.o_sleep,
              "the version 2 text point translated");
    }
    ico_xb_verdict_free(&v);
    /* version 2: unnamed words above an upper half of 1, as v0.10.0 to
       v0.11.8 saved every Android state: the same refusal, no list */
    n = v2_record(rec, ICO_XB_TABLE | ICO_XB_UNNAMED, b.tab->layout_hash, b.tab->env.arch, 0, NULL,
                  0x0000007400001234ull, 3);
    k = check_words(rec, n, &b, &a, LAY_ANDROID, &v);
    CHECK(k == ICO_XB_PINNED && v.by_unnamed && v.listed == 0 &&
              strcmp(v.why, "it holds a program address no symbol names (0x7400001234, 3 such "
                            "words): the version that saved it left them unnamed") == 0,
          "a version 2 state with unnamed words: %d %s", k, v.why);
    ico_xb_verdict_free(&v);
    /* the reporter's v0.11.2 and v0.11.5 states (issue 217): unnamed words
       and another game data layout: the layout is the reason given */
    n = v2_record(rec, ICO_XB_TABLE | ICO_XB_UNNAMED, b.tab->layout_hash ^ 1u, ICO_CODE_A64, 0,
                  NULL, 0x0000007400001234ull, 3);
    k = check_words(rec, n, &b, &a, LAY_ANDROID, &v);
    CHECK(k == ICO_XB_DATA && strcmp(v.why, "the game's data layout changed") == 0,
          "another layout is named before the unnamed words: %d %s", k, v.why);
    ico_xb_verdict_free(&v);
    /* an arm64 record made without the page words: refused */
    n = v2_record(rec, ICO_XB_TABLE, b.tab->layout_hash, ICO_CODE_A64, a.lo + a.o_sleep, kSleep, 0,
                  0);
    k = check_words(rec, n, &b, &a, LAY_LINUX, &v);
    CHECK(k == ICO_XB_PINNED && strstr(v.why, "pages its threads keep in registers") != NULL,
          "an arm64 record without page words: %d %s", k, v.why);
    ico_xb_verdict_free(&v);
    /* version 2: a text point longer than it can be */
    n = v2_record(rec, ICO_XB_TABLE, b.tab->layout_hash, b.tab->env.arch, a.lo + a.o_sleep, kSleep,
                  0, 0);
    put32le(rec + 64 + 12, ICO_XB_CONTENT + 1u);
    k = check_words(rec, n, &b, &a, LAY_LINUX, &v);
    CHECK(k == ICO_XB_BAD && strstr(v.why, "text is damaged") != NULL,
          "a damaged version 2 text: %s", v.why);
    ico_xb_verdict_free(&v);
    /* version 3: a window that says it stored more than its length */
    state_words(&a, w);
    sec = save_words(&a, LAY_LINUX, w, W_COUNT, "the test's words", &n, &st);
    if (sec != NULL) {
        uint8_t *s = (uint8_t *)sec;
        const size_t pts = 80u + (size_t)get32le(s + 20) * 48u + (size_t)get32le(s + 24) * 48u;
        const unsigned np = get32le(s + 28);
        unsigned i, hit = 0;

        CHECK(get32le(s + 4) == 3 && n >= 80, "the record is version 3");
        for (i = 0; i < np && !hit; i++) {
            uint8_t *q = s + pts + (size_t)i * 64u;

            if (get32le(q + 8) == 3) {
                put32le(q + 36, get32le(q + 12) + 1u);
                hit = 1;
            }
        }
        CHECK(hit, "the record holds a window");
        k = check_words(sec, n, &b, &a, LAY_LINUX, &v);
        CHECK(k == ICO_XB_BAD && strstr(v.why, "window is damaged") != NULL,
              "a damaged version 3 window: %d %s", k, v.why);
        ico_xb_verdict_free(&v);
        free(sec);
    }
    nb_free(&a);
    nb_free(&b);
}

/* --- a GNU ld map's output sections ------------------------------------------------- */

static void test_sections(void)
{
    static const char map[] = "Memory Configuration\n"
                              "\n"
                              "*default*        0x0000000000000000 0xffffffffffffffff\n"
                              "\n"
                              "Linker script and memory map\n"
                              "\n"
                              ".text           0x0000000000401000     0x2000\n"
                              " .text          0x0000000000401000      0x100 main.c.o\n"
                              "                0x0000000000401000                ico_diag_init\n"
                              "                0x0000000000401080                ico_diag_log\n"
                              ".gcc_except_table\n"
                              "                0x0000000000403000       0x40\n"
                              ".rdata          0x0000000000404000      0x200\n"
                              " .rdata         0x0000000000404000      0x200 main.c.o\n";
    IcoSymTabEnv e;
    IcoSymTab *t;
    IcoStateImage im;
    const IcoSymSec *s;
    const char *nm;
    uint64_t off = 0;
    char why[160];

    memset(&e, 0, sizeof e);
    e.anchor = "ico_diag_init";
    e.anchor_addr = 0x401000;
    e.check = "ico_diag_log";
    e.check_addr = 0x401080;
    e.image_lo = 0x400000;
    e.image_hi = 0x500000;
    e.text_lo = 0x401000; /* the executable range runs past .text */
    e.text_hi = 0x404000;
    e.arch = ICO_CODE_RAW;
    t = ico_symtab_parse(map, sizeof map - 1, &e, why, sizeof why);
    CHECK(t != NULL, "the map parses: %s", why);
    if (t == NULL) {
        return;
    }
    CHECK(t->n_sec == 3 && t->code_from == 1 && t->code_lo == 0x401000 && t->code_hi == 0x403000,
          "three output sections (*default* is not one), the code .text's: %zu %d 0x%llx-0x%llx",
          t->n_sec, t->code_from, (unsigned long long)t->code_lo, (unsigned long long)t->code_hi);
    s = ico_symtab_section_at(t, 0x403010);
    CHECK(s != NULL && strcmp(ico_symtab_name(t, s->name), ".gcc_except_table") == 0 && !s->code,
          "a long section name with its numbers on the next line");
    s = ico_symtab_section_at(t, 0x4041ff);
    CHECK(s != NULL && strcmp(ico_symtab_name(t, s->name), ".rdata") == 0, ".rdata");
    CHECK(ico_symtab_section_at(t, 0x403800) == NULL, "between sections: none");
    nm = ico_symtab_nearest(t, 0x401090, &off);
    CHECK(nm != NULL && strcmp(nm, "ico_diag_log") == 0 && off == 0x10, "the nearest symbol");
    memset(&im, 0, sizeof im);
    im.lo = e.image_lo;
    im.hi = e.image_hi;
    im.text_lo = e.text_lo;
    im.text_hi = e.text_hi;
    ico_xb_image(t, &im);
    CHECK(im.text_lo == 0x401000 && im.text_hi == 0x403000 && im.n_ro == 1 &&
              im.ro_lo[0] == 0x403000 && im.ro_hi[0] == 0x404000,
          "the image: the code .text's, the rest of the executable range read-only data");
    ico_xb_image(t, &im);
    CHECK(im.n_ro == 1, "placed twice: unchanged");
    ico_symtab_free(t);
}

/* --- the layout hash: the game's variables, their own names ----------------------- */

static uint64_t layout_of(const char *game_lines)
{
    char nm[1024], why[160];
    IcoSymTabEnv e;
    IcoSymTab *t;
    uint64_t h = 0;

    snprintf(nm, sizeof nm, "0000000000001000 T ico_diag_init\n0000000000001080 T ico_diag_log\n%s",
             game_lines);
    memset(&e, 0, sizeof e);
    e.anchor = "ico_diag_init";
    e.anchor_addr = 0x7400001000ull;
    e.check = "ico_diag_log";
    e.check_addr = 0x7400001080ull;
    e.image_lo = 0x7400000000ull;
    e.image_hi = 0x7400040000ull;
    e.text_lo = 0x7400001000ull;
    e.text_hi = 0x7400008000ull;
    e.game_lo[0] = 0x7400009000ull;
    e.game_hi[0] = 0x7400009400ull;
    e.arch = ICO_CODE_RAW;
    t = ico_symtab_parse(nm, strlen(nm), &e, why, sizeof why);
    CHECK(t != NULL && t->n_layout == 3, "the layout table: %s", why);
    if (t != NULL) {
        h = t->layout_hash;
    }
    ico_symtab_free(t);
    return h;
}

static void test_layout(void)
{
    /* two statics of one name: with the file column (a library where the
       name repeats) and without it (one where it does not) */
    const uint64_t a = layout_of("0000000000009000 0000000000000040 D systemStatus\n"
                                 "0000000000009040 0000000000000008 b count Matrix.c\n"
                                 "0000000000009048 0000000000000008 b count matrixDrive.c\n");
    const uint64_t b = layout_of("0000000000009000 0000000000000040 D systemStatus\n"
                                 "0000000000009040 0000000000000008 b count\n"
                                 "0000000000009048 0000000000000008 b count\n");
    const uint64_t moved = layout_of("0000000000009000 0000000000000040 D systemStatus\n"
                                     "0000000000009040 0000000000000008 b count Matrix.c\n"
                                     "0000000000009050 0000000000000008 b count matrixDrive.c\n");
    const uint64_t resized = layout_of("0000000000009000 0000000000000040 D systemStatus\n"
                                       "0000000000009040 0000000000000008 b count Matrix.c\n"
                                       "0000000000009048 0000000000000010 b count matrixDrive.c\n");

    CHECK(a != 0 && a == b, "the file column leaves the layout hash alone");
    CHECK(moved != a, "a moved game variable: another layout hash");
    CHECK(resized != a, "a resized game variable: another layout hash");
}

/* --- read-only once loaded: names that repeat ----------------------------------------- */

static void test_masked(void)
{
    Nb a, b;
    IcoXbStats st;
    IcoXbVerdict v;
    uint64_t w[3], want[3], missed = 0;
    void *sec;
    size_t n = 0;
    int k, i;

    nb_make(&a, 0);
    nb_make(&b, 1);
    nb_fill(&a);
    nb_fill(&b);
    nb_parse(&a, LAY_ANDROID, 1);
    nb_parse(&b, LAY_ANDROID, 1);
    if (a.tab == NULL || b.tab == NULL) {
        nb_free(&a);
        nb_free(&b);
        return;
    }
    CHECK(
        ico_symtab_data_named(a.tab, ico_symtab_name_hash("t.c:kTab"), "t.c:kTab", 1) != NULL &&
            !ico_symtab_data_named(a.tab, ico_symtab_name_hash("t.c:kTab"), "t.c:kTab", 1)->unique,
        "two t.c:kTab");
    w[0] = a.lo + a.o_relro + 8;    /* into the first kTab */
    w[1] = a.lo + a.o_relro + 0x30; /* into the second */
    w[2] = a.lo + a.o_relro + 0x40; /* the private table's start */
    want[0] = b.lo + b.o_relro + 8;
    want[1] = b.lo + b.o_relro + 0x30;
    want[2] = b.lo + b.o_relro + 0x40;
    sec = save_words(&a, LAY_ANDROID, w, 3, "the test's words", &n, &st);
    CHECK(sec != NULL && st.left == 0 && st.data == 3 && st.data_masked == 3,
          "the two of one name and the private table (held once: ICO_XB_LOCAL_RULE) by their "
          "contents (%u data, %u by contents, %u left)",
          st.data, st.data_masked, st.left);
    k = sec != NULL ? check_words(sec, n, &b, &a, LAY_ANDROID, &v) : ICO_XB_BAD;
    CHECK(k == ICO_XB_OK && v.data_masked == 3,
          "B, its pointers its own: the masked contents match: %d %s", k, v.why);
    if (k == ICO_XB_OK) {
        translate(&v, &a, &b, w, 3, &missed);
        for (i = 0; i < 3; i++) {
            CHECK(w[i] == want[i], "relro word %d translated to 0x%llx, wanted 0x%llx", i,
                  (unsigned long long)w[i], (unsigned long long)want[i]);
        }
    }
    ico_xb_verdict_free(&v);
    b.relro_tweak = 1;
    nb_fill(&b);
    k = sec != NULL ? check_words(sec, n, &b, &a, LAY_ANDROID, &v) : ICO_XB_BAD;
    CHECK(k == ICO_XB_DATA &&
              strstr(v.why, "the read-only data t.c:kTab (number 2 of its name) changed") != NULL,
          "the second kTab's constant changed: %d %s", k, v.why);
    ico_xb_verdict_free(&v);
    free(sec);
    /* writable as far as the table knows (no section lines, not in the
       read-only range): a repeated name stays unnamed */
    nb_parse(&a, LAY_LINUX, 0);
    w[0] = a.lo + a.o_relro + 8;
    w[1] = a.lo + a.o_relro + 0x30;
    w[2] = a.lo + a.o_relro + 0x40;
    sec = save_words(&a, LAY_LINUX, w, 3, "the test's words", &n, &st);
    CHECK(sec != NULL && st.left == 2 && st.data_masked == 0 && st.listed == 2 &&
              st.list[0].reason == ICO_XB_WHY_DATA,
          "writable data of a repeated name: unnamed (%u left)", st.left);
    free(sec);
    nb_free(&a);
    nb_free(&b);
}

/* --- arm64 page words ---------------------------------------------------------------- */

#define PG_IMG 0x20000u
#define PG_BSS 0x10000u /* the game bss range's place in A (a page's start) */
#define PG_BSS_N 0x2000u
#define PG_VAR1 0x10u /* in the bss: VAR1 and VAR2 share a page in A */
#define PG_VAR2 0x800u
#define PG_VAR3 0x1020u /* the next page */

#define PG_RO 0x6000u  /* the legacy read's .rodata: [PG_RO, PG_RO + 0x1000) */
#define PG_DUP 0x7000u /* two data symbols "dup" (0x100 apart) */
static const char kLegacy[] = "legacy text";

typedef struct Pg {
    uint8_t *raw; /* malloc'd; mem is its first page start */
    uint8_t *mem;
    uint64_t lo, hi;
    uint64_t f_a, f_b, bss, buf;
    IcoSymTab *tab;
    /* the legacy read's additions (s_pg_legacy): f_e at f_a + 0xC0 (an
       ADRP of VAR3 whose one user comes before it, reached by a branch
       back), kLegacy at o_text in .rodata (twice: and at PG_RO + 0x800), the
       two "dup" from o_dup */
    uint64_t o_text, o_dup;
    char nm[1400];
    size_t nm_n;
} Pg;

static int s_pg_legacy, s_pg_twice;
static const char *s_pg_extra; /* more symbol lines (test_window_page) */
/* test_pages_plain: s_big's offset in the image (0: none), a data object
   across a page start, and f_s (f_b + 0x40): an ADRP of s_big + 0x180 */
static uint64_t s_pg_big;

static uint32_t adrp(uint64_t pc, uint64_t target, unsigned rd)
{
    const int64_t imm = (int64_t)((target & ~(uint64_t)0xFFF) - (pc & ~(uint64_t)0xFFF)) / 4096;
    const uint32_t u = (uint32_t)imm & 0x1FFFFFu;

    return 0x90000000u | (u & 3u) << 29 | (u >> 2) << 5 | rd;
}

/* f_a: ADRP x19 of VAR1, ADRP x20 of VAR2 (one page in A), f_b: ADRP x21 of
   VAR3; the bss at `bss`, the functions at f_a and f_b (moved in B) */
static int pg_make(Pg *g, uint64_t f_a, uint64_t f_b, uint64_t bss, uint64_t buf)
{
    char nm[1024], why[160];
    IcoSymTabEnv e;
    size_t n = 0;
    uint64_t at;

    memset(g, 0, sizeof *g);
    g->raw = (uint8_t *)malloc(PG_IMG + 4096u);
    if (g->raw == NULL) {
        return -1;
    }
    g->mem = g->raw + ((4096u - ((uintptr_t)g->raw & 4095u)) & 4095u);
    memset(g->mem, 0, PG_IMG);
    g->lo = (uint64_t)(uintptr_t)g->mem;
    g->hi = g->lo + PG_IMG;
    g->f_a = f_a;
    g->f_b = f_b;
    g->bss = bss;
    g->buf = buf;
    at = g->lo + f_a;
    put32le(g->mem + f_a, adrp(at, g->lo + bss + PG_VAR1, 19));
    put32le(g->mem + f_a + 4, 0xD503201Fu); /* nop */
    put32le(g->mem + f_a + 8, adrp(at + 8, g->lo + bss + PG_VAR2, 20));
    put32le(g->mem + f_a + 12, 0xD65F03C0u); /* ret */
    /* f_c (f_a + 0x40): an ADRP of VAR1 alone; f_d (f_a + 0x80): of VAR2 alone */
    at = g->lo + f_a + 0x40;
    put32le(g->mem + f_a + 0x40, adrp(at, g->lo + bss + PG_VAR1, 22));
    put32le(g->mem + f_a + 0x44, 0xD65F03C0u);
    at = g->lo + f_a + 0x80;
    put32le(g->mem + f_a + 0x80, adrp(at, g->lo + bss + PG_VAR2, 23));
    put32le(g->mem + f_a + 0x84, 0xD65F03C0u);
    at = g->lo + f_b;
    put32le(g->mem + f_b, adrp(at, g->lo + bss + PG_VAR3, 21));
    put32le(g->mem + f_b + 4, 0xD65F03C0u);
    put32le(g->mem + 0x1800, 0xD65F03C0u);
    put32le(g->mem + 0x1880, 0xD65F03C0u);
    if (s_pg_big != 0) {
        at = g->lo + f_b + 0x40;
        put32le(g->mem + f_b + 0x40, adrp(at, g->lo + s_pg_big + 0x180, 25));
        put32le(g->mem + f_b + 0x44, 0xD503201Fu); /* nop */
        put32le(g->mem + f_b + 0x48, 0xD65F03C0u);
    }
    if (s_pg_legacy) {
        const uint64_t e = f_a + 0xC0, var3 = bss + PG_VAR3;

        put32le(g->mem + e, 0x14000003u); /* b +12 */
        put32le(g->mem + e + 4, 0xF9400000u | (uint32_t)((var3 & 0xFFFu) / 8u) << 10 | 24u << 5 |
                                    1u);      /* ldr x1, [x24, #lo12(VAR3)] */
        put32le(g->mem + e + 8, 0xD65F03C0u); /* ret */
        put32le(g->mem + e + 12, adrp(g->lo + e + 12, g->lo + var3, 24));
        put32le(g->mem + e + 16, 0x17FFFFFDu); /* b -12 */
        g->o_text = PG_RO + 0x10 + (f_a - 0x1000);
        memcpy(g->mem + g->o_text, kLegacy, sizeof kLegacy);
        if (s_pg_twice) {
            memcpy(g->mem + PG_RO + 0x800, kLegacy, sizeof kLegacy);
        }
        g->o_dup = PG_DUP + (f_a - 0x1000);
    }
#define L3(off, ty, name)                                                                          \
    n += (size_t)snprintf(nm + n, sizeof nm - n, "%016llx %c %s\n", (unsigned long long)(off), ty, \
                          name)
#define L4(off, sz, ty, name)                                                                      \
    n += (size_t)snprintf(nm + n, sizeof nm - n, "%016llx %016llx %c %s\n",                        \
                          (unsigned long long)(off), (unsigned long long)(sz), ty, name)
    L3(f_a, 'T', "f_a");
    L3(f_a + 0x40, 'T', "f_c");
    L3(f_a + 0x80, 'T', "f_d");
    L3(f_b, 'T', "f_b");
    L3(0x1800, 'T', "ico_diag_init");
    L3(0x1880, 'T', "ico_diag_log");
    L3(0x4F00, 'T', "f_last");
    L4(bss + PG_VAR1, 8, 'b', "var1");
    L4(bss + PG_VAR2, 8, 'b', "var2");
    L4(bss + PG_VAR3, 8, 'b', "var3");
    L4(buf, 0x100, 'b', "s_buf");
    if (s_pg_big != 0) {
        L3(f_b + 0x40, 'T', "f_s");
        L4(s_pg_big, 0x200, 'b', "s_big");
    }
    if (s_pg_legacy) {
        L3(f_a + 0xC0, 'T', "f_e");
        L4(g->o_dup, 8, 'd', "dup");
        L4(g->o_dup + 0x100, 8, 'd', "dup");
    }
#undef L3
#undef L4
    if (s_pg_extra != NULL) {
        n += (size_t)snprintf(nm + n, sizeof nm - n, "%s", s_pg_extra);
    }
    memcpy(g->nm, nm, n);
    g->nm_n = n;
    memset(&e, 0, sizeof e);
    e.anchor = "ico_diag_init";
    e.anchor_addr = g->lo + 0x1800;
    e.check = "ico_diag_log";
    e.check_addr = g->lo + 0x1880;
    e.image_lo = g->lo;
    e.image_hi = g->hi;
    e.text_lo = g->lo + 0x1000;
    e.text_hi = g->lo + 0x5000;
    e.game_lo[1] = g->lo + bss;
    e.game_hi[1] = e.game_lo[1] + PG_BSS_N;
    e.arch = ICO_CODE_A64;
    g->tab = ico_symtab_parse(nm, n, &e, why, sizeof why);
    CHECK(g->tab != NULL, "the arm64 table: %s", why);
    return g->tab != NULL ? 0 : -1;
}

static void pg_free(Pg *g)
{
    ico_symtab_free(g->tab);
    free(g->raw);
    memset(g, 0, sizeof *g);
}

static void pg_image(const Pg *g, IcoStateImage *im)
{
    memset(im, 0, sizeof *im);
    im->lo = g->lo;
    im->hi = g->hi;
    im->text_lo = g->lo + 0x1000;
    im->text_hi = g->lo + 0x5000;
}

/* fiber 1's control page (saved registers) and live stack, fiber 2's
   registers, and the arena */
static void *pg_save2(const Pg *a, const uint64_t *regs, int nr, const uint64_t *stack, int ns,
                      const uint64_t *regs2, int nr2, const uint64_t *arena, int na, size_t *n,
                      IcoXbStats *st)
{
    IcoXbProc p;
    IcoXbRefs *r;
    void *sec = NULL;

    memset(&p, 0, sizeof p);
    p.tab = a->tab;
    pg_image(a, &p.image);
    p.game_lo[1] = a->lo + a->bss;
    p.game_hi[1] = p.game_lo[1] + PG_BSS_N;
    p.any_address = 1;
    p.judge_lo = 0x0000007400000000ull;
    *n = 0;
    memset(st, 0, sizeof *st);
    r = ico_xb_begin(&p);
    if (r == NULL) {
        return NULL;
    }
    ico_xb_frames(r, 1);
    ico_xb_where(r, "fiber slot 0's control page");
    ico_xb_scan(r, regs, (size_t)nr * 8u, (uint64_t)(uintptr_t)regs, 1);
    ico_xb_where(r, "fiber slot 0's stack");
    ico_xb_scan(r, stack, (size_t)ns * 8u, (uint64_t)(uintptr_t)stack, 1);
    if (nr2 > 0) {
        ico_xb_frames(r, 2);
        ico_xb_where(r, "fiber slot 1's control page");
        ico_xb_scan(r, regs2, (size_t)nr2 * 8u, (uint64_t)(uintptr_t)regs2, 1);
    }
    ico_xb_frames(r, 0);
    ico_xb_where(r, "the arena");
    ico_xb_scan(r, arena, (size_t)na * 8u, (uint64_t)(uintptr_t)arena, 1);
    CHECK(ico_xb_finish(r, &sec, n, st) == 0, "ico_xb_finish");
    return sec;
}

static void *pg_save(const Pg *a, const uint64_t *regs, int nr, const uint64_t *stack, int ns,
                     const uint64_t *arena, int na, size_t *n, IcoXbStats *st)
{
    return pg_save2(a, regs, nr, stack, ns, NULL, 0, arena, na, n, st);
}

static int pg_check(const void *sec, size_t n, const Pg *b, const Pg *a, IcoXbVerdict *v)
{
    IcoXbNow now;

    memset(&now, 0, sizeof now);
    now.tab = b->tab;
    pg_image(b, &now.image);
    now.game_lo[1] = b->lo + b->bss;
    now.game_hi[1] = now.game_lo[1] + PG_BSS_N;
    now.old_game_lo[1] = a->lo + a->bss;
    now.old_game_hi[1] = now.old_game_lo[1] + PG_BSS_N;
    now.old_image_lo = 0x0000007400000000ull;
    now.android = 1; /* an Android state (the synthetic arm64 builds) */
    return ico_xb_check(sec, n, &now, v);
}

/* w translated as fiber `fiber` (its slot + 1; 0: outside the fibers)
   holds it */
static uint64_t pg_xlate(const IcoXbVerdict *v, uint64_t w, int fiber)
{
    IcoStateXlate xl;
    uint64_t to = 0;

    memset(&xl, 0, sizeof xl);
    xl.span = v->span;
    xl.n_span = v->n_span;
    xl.point = v->point;
    xl.n_point = v->n_point;
    xl.fiber_point = (const IcoStateSpan *const *)v->fiber_point;
    xl.fiber_n_point = v->fiber_n_point;
    xl.n_fiber = v->n_fiber;
    xl.fiber = fiber;
    return ico_state_xlate(&xl, w, &to) ? to : w;
}

/* a copy of a version 3 record into d, and the offset of its producers
   (state_xbuild.c's layout: the header, units, data, points, blocks, the
   unnamed list, the page words, then the producers) */
static size_t rec3_prods(uint8_t *d, const void *sec, size_t n)
{
    memcpy(d, sec, n);
    return 80u + (size_t)get32le(d + 20) * 48u + (size_t)get32le(d + 24) * 48u +
           (size_t)get32le(d + 28) * 64u + (size_t)get32le(d + 32) * 40u +
           (size_t)get32le(d + 68) * 40u + (size_t)get32le(d + 72) * 16u;
}

static void test_pages(void)
{
    Pg a, b;
    IcoXbStats st;
    IcoXbVerdict v;
    uint64_t regs[4], stack[2], arena[1];
    void *sec = NULL;
    size_t n = 0;
    int k;

    if (pg_make(&a, 0x1000, 0x1100, PG_BSS, 0x13000) != 0) {
        pg_free(&a);
        return;
    }
    regs[0] = a.lo + a.f_a + 8;         /* a return address in f_a */
    regs[1] = a.lo + a.f_b + 4;         /* one in f_b */
    regs[2] = a.lo + PG_BSS;            /* x19: VAR1's (and VAR2's) page */
    regs[3] = a.lo + PG_BSS + 0x1000;   /* x21: VAR3's page */
    stack[0] = a.lo + PG_BSS + 0x1000;  /* VAR3's page spilled */
    stack[1] = a.lo + PG_BSS + PG_VAR1; /* an ordinary address of VAR1 */
    arena[0] = a.lo + 0x13000;          /* s_buf: page-aligned, ordinary */
    sec = pg_save(&a, regs, 4, stack, 2, arena, 1, &n, &st);
    CHECK(sec != NULL && st.pages == 2 && st.producers == 3 && st.left == 0,
          "two page words of fiber 1, three ADRPs make them (%u, %u; %u unnamed)", st.pages,
          st.producers, st.left);
    /* B: the functions elsewhere, the bss 0x400 into its page (VAR1 and VAR2
       still share one page), s_buf at a page's start too */
    if (pg_make(&b, 0x1200, 0x1300, PG_BSS + 0x400, 0x14000) == 0 && sec != NULL) {
        k = pg_check(sec, n, &b, &a, &v);
        CHECK(k == ICO_XB_OK && v.pages == 2, "B loads, two page words by their ADRPs: %d %s", k,
              v.why);
        if (k == ICO_XB_OK) {
            CHECK(pg_xlate(&v, regs[2], 1) == b.lo + PG_BSS,
                  "VAR1's page is B's page of VAR1 (not the range's move, +0x400): 0x%llx",
                  (unsigned long long)(pg_xlate(&v, regs[2], 1) - b.lo));
            CHECK(pg_xlate(&v, regs[3], 1) == b.lo + PG_BSS + 0x1000, "VAR3's page in B");
            CHECK(pg_xlate(&v, regs[2], 0) == b.lo + PG_BSS + 0x400,
                  "outside the fiber the same value is the range's address");
            CHECK(pg_xlate(&v, stack[1], 1) == b.lo + PG_BSS + 0x400 + PG_VAR1,
                  "an ordinary address of VAR1 moves with the range");
            CHECK(pg_xlate(&v, arena[0], 0) == b.lo + 0x14000,
                  "the arena's page-aligned s_buf: an ordinary address, by its symbol");
            CHECK(pg_xlate(&v, regs[0], 1) == b.lo + 0x1200 + 8, "the return address in f_a");
        }
        ico_xb_verdict_free(&v);
    }
    pg_free(&b);
    /* a damaged record: every producer's offset far past its function (a
       load once decoded this process's code there) */
    if (pg_make(&b, 0x1200, 0x1300, PG_BSS + 0x400, 0x14000) == 0 && sec != NULL) {
        uint8_t *d = (uint8_t *)malloc(n);

        if (d != NULL) {
            const size_t prd = rec3_prods(d, sec, n);
            unsigned i;

            for (i = 0; i < get32le(d + 76); i++) {
                put32le(d + prd + (size_t)i * 24u + 16u, 0x7FFFFFF0u);
            }
            k = pg_check(d, n, &b, &a, &v);
            CHECK(k == ICO_XB_BAD && strstr(v.why, "lies outside the function") != NULL,
                  "a producer's offset past its function: refused: %d %s", k, v.why);
            ico_xb_verdict_free(&v);
            free(d);
        }
    }
    pg_free(&b);
    /* B2: the bss 0x900 into a page: VAR1 stays on the first page, VAR2
       moves to the next: f_a's two ADRPs make two pages */
    if (pg_make(&b, 0x1200, 0x1300, PG_BSS + 0x900, 0x14000) == 0 && sec != NULL) {
        k = pg_check(sec, n, &b, &a, &v);
        CHECK(k == ICO_XB_DATA &&
                  strstr(v.why, "2 ADRPs (f_a+0x0, f_a+0x8) make: here they make two pages") !=
                      NULL,
              "the two producers disagree: refused: %d %s", k, v.why);
        ico_xb_verdict_free(&v);
    }
    pg_free(&b);
    free(sec);
    /* one page word on two fibers whose frames' ADRPs aim at VAR1 (f_c) and
       VAR2 (f_d): in B2 the two variables lie on two pages, and each fiber
       gets its own (the owner's rc4 state holds such a word: 0x2589000 on
       fibers 87, 90 and 94) */
    {
        uint64_t r1[2], r2[2];

        r1[0] = a.lo + a.f_a + 0x44; /* a return address in f_c */
        r1[1] = a.lo + PG_BSS;
        r2[0] = a.lo + a.f_a + 0x84; /* in f_d */
        r2[1] = a.lo + PG_BSS;
        sec = pg_save2(&a, r1, 2, NULL, 0, r2, 2, NULL, 0, &n, &st);
        CHECK(sec != NULL && st.pages == 2 && st.producers == 2 && st.left == 0,
              "one page word on two fibers (%u entries, %u producers)", st.pages, st.producers);
        if (pg_make(&b, 0x1200, 0x1300, PG_BSS + 0x900, 0x14000) == 0 && sec != NULL) {
            k = pg_check(sec, n, &b, &a, &v);
            CHECK(k == ICO_XB_OK && v.pages == 2, "B2 loads it: %d %s", k, v.why);
            if (k == ICO_XB_OK) {
                CHECK(pg_xlate(&v, r1[1], 1) == b.lo + PG_BSS, "fiber 1: VAR1's page");
                CHECK(pg_xlate(&v, r2[1], 2) == b.lo + PG_BSS + 0x1000, "fiber 2: VAR2's page");
            }
            ico_xb_verdict_free(&v);
        }
        pg_free(&b);
        free(sec);
    }
    /* a page word also seen outside the frames (the arena holds VAR3's page
       as an address): the two readings differ in B, refused */
    arena[0] = a.lo + PG_BSS + 0x1000;
    sec = pg_save(&a, regs, 4, stack, 1, arena, 1, &n, &st);
    if (pg_make(&b, 0x1200, 0x1300, PG_BSS + 0x400, 0x14000) == 0 && sec != NULL) {
        k = pg_check(sec, n, &b, &a, &v);
        /* the reason's words, not its length: the addresses in it are
           this run's (8 digits on one host, 12 under asan or on arm64) */
        CHECK(
            k == ICO_XB_DATA && strstr(v.why, "both the page an ADRP in f_b+0x0 makes") != NULL &&
                strstr(v.why, "; nor by where it is held: not tried (the fibers were not read)") !=
                    NULL &&
                strlen(v.why) + 1 < sizeof v.why && v.want_fibers == 1,
            "a page word that is an ordinary address too: tried by its places, refused without "
            "the fibers: %d %s",
            k, v.why);
        ico_xb_verdict_free(&v);
    }
    pg_free(&b);
    free(sec);
    /* a page-aligned word on the fiber that no ADRP there makes (s_buf's
       start), which B's s_buf moves into a page: an ordinary address */
    regs[2] = a.lo + 0x13000;
    sec = pg_save(&a, regs, 3, stack, 0, arena, 0, &n, &st);
    CHECK(sec != NULL && st.pages == 0 && st.producers == 0 && st.left == 0,
          "a page-aligned word no ADRP on its fiber makes: no page word (%u)", st.pages);
    if (pg_make(&b, 0x1200, 0x1300, PG_BSS + 0x400, 0x14040) == 0 && sec != NULL) {
        k = pg_check(sec, n, &b, &a, &v);
        CHECK(k == ICO_XB_OK && pg_xlate(&v, regs[2], 1) == b.lo + 0x14040,
              "translated as the ordinary address of s_buf, into a page: %d %s", k, v.why);
        ico_xb_verdict_free(&v);
    }
    pg_free(&b);
    free(sec);
    pg_free(&a);
}

/* --- a legacy read (issue 217) ------------------------------------------------------- */

/* A's legacy table, as tools/state_legacy_table.py makes one from a
   release: its symbol file, its .rodata's one text run, its functions'
   code hashes under rules 1 and the current rules (hashes read from A's
   code here; A's code and read-only data are wiped after, so the read
   uses the table alone) */
typedef struct Lg {
    IcoLegacyTable lt;
    uint64_t hash[3 * 16];
    uint64_t hash2[16]; /* the units' rules-2 hashes (a table kept at rules 2) */
    uint32_t run[2];
    uint8_t lstart[1];
    uint8_t v2[64 + 16 * 48];
    size_t v2_n;
    IcoSymTab *ot;
} Lg;

static int lg_make(Lg *g, Pg *a)
{
    IcoSymTabEnv e;
    char why[160];
    size_t i, nu = 0;

    memset(g, 0, sizeof *g);
    snprintf(g->lt.name, sizeof g->lt.name, "v0.0.1-test");
    snprintf(g->lt.commit, sizeof g->lt.commit, "v0.0.0-1-g0000000000");
    g->lt.syms = a->nm;
    g->lt.syms_n = a->nm_n;
    g->lt.ro_lo = PG_RO;
    g->lt.ro_hi = PG_RO + 0x1000u;
    g->lt.ro = (uint8_t *)malloc(0x1000u);
    if (g->lt.ro == NULL) {
        return -1;
    }
    memcpy(g->lt.ro, a->mem + PG_RO, 0x1000u);
    g->run[0] = (uint32_t)a->o_text;
    g->run[1] = (uint32_t)sizeof kLegacy;
    /* the run starts a literal as the tool records it: the byte before it is zero */
    g->lstart[0] = a->mem[a->o_text - 1] == 0;
    g->lt.run = g->run;
    g->lt.lstart = g->lstart;
    g->lt.n_run = 1;
    g->lt.hash_rules = ICO_CODE_HASH_RULES;
    g->lt.verify_rules = 1;
    g->lt.record = 2;
    /* the version 2 record its saver made: its units with their rules-1
       hashes, the unnamed words it could not name */
    put32le(g->v2, ICO_XB_MAGIC);
    put32le(g->v2 + 4, 2);
    put32le(g->v2 + 8, ICO_XB_TABLE | ICO_XB_UNNAMED);
    put32le(g->v2 + 12, 1);
    put32le(g->v2 + 16, ICO_CODE_A64);
    put32le(g->v2 + 36, 1);
    put64le(g->v2 + 40, a->tab->layout_hash);
    for (i = 0; i < a->tab->n_unit && nu < 16; i++) {
        const IcoSymUnit *u = &a->tab->unit[i];
        uint8_t *q = g->v2 + 64 + nu * 48;

        g->hash[3 * nu] = u->start - a->lo;
        g->hash[3 * nu + 1] = ico_symtab_unit_hash_rules(a->tab, u, 1);
        g->hash[3 * nu + 2] = ico_symtab_unit_hash_rules(a->tab, u, ICO_CODE_HASH_RULES);
        g->hash2[nu] = ico_symtab_unit_hash_rules(a->tab, u, 2);
        put64le(q, u->start);
        put64le(q + 8, u->size);
        put64le(q + 24, g->hash[3 * nu + 1]);
        nu++;
    }
    put32le(g->v2 + 20, (uint32_t)nu);
    g->v2_n = 64 + nu * 48 + 1;
    g->lt.hash = g->hash;
    g->lt.n_hash = nu;
    /* A's code and read-only data gone: the table stands for them */
    memset(a->mem + 0x1000, 0, 0x4000);
    memset(a->mem + PG_RO, 0, 0x1000);
    memset(&e, 0, sizeof e);
    e.image_lo = a->lo;
    e.image_hi = a->hi;
    e.text_lo = a->lo + 0x1000;
    e.text_hi = a->lo + 0x5000;
    e.game_lo[1] = a->lo + a->bss;
    e.game_hi[1] = e.game_lo[1] + PG_BSS_N;
    e.arch = ICO_CODE_A64;
    g->ot = ico_legacy_symtab(&g->lt, &e, why, sizeof why);
    CHECK(g->ot != NULL, "the legacy table's symbol file places: %s", why);
    return g->ot != NULL ? 0 : -1;
}

static void lg_free(Lg *g)
{
    ico_symtab_free(g->ot);
    free(g->lt.ro);
    memset(g, 0, sizeof *g);
}

/* A's state read again with its table against B (state_host.c
   legacy_record): fiber 1's registers, the arena */
static void *lg_read(const Lg *g, const Pg *a, const Pg *b, const uint64_t *snap, size_t snap_n,
                     const uint64_t *regs, int nr, const uint64_t *arena, int na, size_t *n,
                     IcoXbStats *st)
{
    IcoXbLegacy lg;
    IcoXbProc p;
    IcoXbRefs *r;
    void *sec = NULL;

    memset(&lg, 0, sizeof lg);
    lg.lt = &g->lt;
    lg.old_lo = a->lo;
    lg.v2 = g->v2;
    lg.v2_n = g->v2_n;
    lg.now_tab = b->tab;
    lg.now_game_lo[1] = b->lo + b->bss;
    lg.now_game_hi[1] = lg.now_game_lo[1] + PG_BSS_N;
    lg.now_snap = snap;
    lg.now_snap_words = snap_n;
    memset(&p, 0, sizeof p);
    p.tab = g->ot;
    pg_image(a, &p.image);
    p.game_lo[1] = a->lo + a->bss;
    p.game_hi[1] = p.game_lo[1] + PG_BSS_N;
    p.any_address = 1;
    p.judge_lo = 0x0000007400000000ull;
    p.legacy = &lg;
    *n = 0;
    memset(st, 0, sizeof *st);
    r = ico_xb_begin(&p);
    if (r == NULL) {
        return NULL;
    }
    ico_xb_frames(r, 1);
    ico_xb_where(r, "fiber slot 0's control page");
    ico_xb_scan(r, regs, (size_t)nr * 8u, (uint64_t)(uintptr_t)regs, 1);
    ico_xb_frames(r, 0);
    ico_xb_where(r, "the arena");
    ico_xb_scan(r, arena, (size_t)na * 8u, (uint64_t)(uintptr_t)arena, 1);
    CHECK(ico_xb_finish(r, &sec, n, st) == 0, "ico_xb_finish (legacy)");
    return sec;
}

static int lg_check(const void *sec, size_t n, const Pg *b, const Pg *a, const uint64_t *snap,
                    size_t snap_n, IcoXbVerdict *v)
{
    IcoXbNow now;

    memset(&now, 0, sizeof now);
    now.tab = b->tab;
    pg_image(b, &now.image);
    now.image.n_ro = 1;
    now.image.ro_lo[0] = b->lo + PG_RO;
    now.image.ro_hi[0] = b->lo + PG_RO + 0x1000u;
    now.game_lo[1] = b->lo + b->bss;
    now.game_hi[1] = now.game_lo[1] + PG_BSS_N;
    now.old_game_lo[1] = a->lo + a->bss;
    now.old_game_hi[1] = now.old_game_lo[1] + PG_BSS_N;
    now.old_image_lo = 0x0000007400000000ull;
    now.snap = snap;
    now.snap_words = snap_n;
    now.android = 1; /* an Android state (the synthetic arm64 builds) */
    return ico_xb_check(sec, n, &now, v);
}

static void test_legacy(void)
{
    Pg a, b;
    Lg g;
    IcoXbStats st;
    IcoXbVerdict v;
    uint64_t regs[2], arena[2], snap[2];
    char why[200];
    void *sec = NULL;
    size_t n = 0;
    int k;

    s_pg_legacy = 1;
    s_pg_twice = 0;
    if (pg_make(&a, 0x1000, 0x1100, PG_BSS, 0x13000) != 0 ||
        pg_make(&b, 0x1200, 0x1300, PG_BSS + 0x400, 0x14000) != 0) {
        pg_free(&a);
        pg_free(&b);
        s_pg_legacy = 0;
        return;
    }
    {
        const IcoSymUnit *ea = ico_symtab_unit_at(a.tab, a.lo + a.f_a + 0xC0);
        const IcoSymUnit *eb = ico_symtab_unit_at(b.tab, b.lo + b.f_a + 0xC0);

        CHECK(ea != NULL && eb != NULL &&
                  ico_symtab_unit_hash_rules(a.tab, ea, 1) !=
                      ico_symtab_unit_hash_rules(b.tab, eb, 1) &&
                  ico_symtab_unit_hash_rules(a.tab, ea, 2) ==
                      ico_symtab_unit_hash_rules(b.tab, eb, 2),
              "f_e: rules 1 tells A's from B's (the page's user before its ADRP), rules 2 not");
    }
    if (lg_make(&g, &a) != 0) {
        pg_free(&a);
        pg_free(&b);
        s_pg_legacy = 0;
        return;
    }
    /* the table proves itself the saver's: every unit's rules-1 hash */
    CHECK(ico_xb_legacy_verify(g.v2, g.v2_n, g.ot, a.lo, g.lt.hash, g.lt.n_hash, 1, why,
                               sizeof why) == 0,
          "the record and its table agree: %s", why);
    /* B's start-up data: its second "dup" at offset 8 */
    snap[0] = 0;
    snap[1] = b.lo + b.o_dup + 0x100;
    regs[0] = a.lo + a.f_a + 0xC4;     /* a return address in f_e */
    regs[1] = a.lo + PG_BSS + 0x1000;  /* x24: VAR3's page */
    arena[0] = a.lo + a.o_text + 3;    /* into "legacy text" */
    arena[1] = a.lo + a.o_dup + 0x100; /* the second "dup" */
    sec = lg_read(&g, &a, &b, snap, 2, regs, 2, arena, 2, &n, &st);
    CHECK(sec != NULL && st.left == 0 && st.pages == 1 && st.windows == 1,
          "the version's words named again with its table (%u unnamed, %u page words, %u "
          "windows)",
          st.left, st.pages, st.windows);
    if (sec != NULL) {
        k = lg_check(sec, n, &b, &a, snap, 2, &v);
        CHECK(k == ICO_XB_OK, "B loads A's legacy state: %d %s", k, v.why);
        if (k == ICO_XB_OK) {
            CHECK(pg_xlate(&v, arena[0], 0) == b.lo + b.o_text + 3,
                  "the text word: B's \"legacy text\" (0x%llx)",
                  (unsigned long long)(pg_xlate(&v, arena[0], 0) - b.lo));
            CHECK(pg_xlate(&v, arena[1], 0) == b.lo + b.o_dup + 0x100,
                  "the second \"dup\": by B's start-up value (0x%llx)",
                  (unsigned long long)(pg_xlate(&v, arena[1], 0) - b.lo));
            CHECK(pg_xlate(&v, regs[1], 1) == b.lo + PG_BSS + 0x1000,
                  "VAR3's page in B, by f_e's ADRP and its user before it (0x%llx)",
                  (unsigned long long)(pg_xlate(&v, regs[1], 1) - b.lo));
            CHECK(pg_xlate(&v, regs[0], 1) == b.lo + b.f_a + 0xC4, "the return address in f_e");
        }
        ico_xb_verdict_free(&v);
        free(sec);
    }
    /* no start-up word for the second "dup" in B: a repeated name, unnamed */
    sec = lg_read(&g, &a, &b, NULL, 0, regs, 2, arena, 2, &n, &st);
    CHECK(sec != NULL && st.left == 1, "a repeated name no start-up word names: unnamed (%u)",
          st.left);
    free(sec);
    /* the text twice in B's read-only data: a word into its middle is
       refused (its tail could be either copy's); a word at its start names
       a whole literal whose twins hold the same bytes: the first taken */
    pg_free(&b);
    s_pg_twice = 1;
    if (pg_make(&b, 0x1200, 0x1300, PG_BSS + 0x400, 0x14000) == 0) {
        snap[1] = b.lo + b.o_dup + 0x100;
        sec = lg_read(&g, &a, &b, snap, 2, regs, 2, arena, 2, &n, &st);
        k = sec != NULL ? lg_check(sec, n, &b, &a, snap, 2, &v) : ICO_XB_BAD;
        CHECK(k == ICO_XB_DATA && strstr(v.why, "more than one place") != NULL,
              "the text twice in B, a word into its middle: refused: %d %s", k, v.why);
        ico_xb_verdict_free(&v);
        free(sec);
        arena[0] = a.lo + a.o_text; /* the literal's start */
        sec = lg_read(&g, &a, &b, snap, 2, regs, 2, arena, 2, &n, &st);
        k = sec != NULL ? lg_check(sec, n, &b, &a, snap, 2, &v) : ICO_XB_BAD;
        CHECK(k == ICO_XB_OK && v.twins == 1 && pg_xlate(&v, arena[0], 0) == b.lo + b.o_text,
              "a whole literal twice in B: the first taken, one twin counted: %d %u %s", k, v.twins,
              v.why);
        ico_xb_verdict_free(&v);
        free(sec);
        arena[0] = a.lo + a.o_text + 3;
    }
    pg_free(&b);
    s_pg_twice = 0;
    if (pg_make(&b, 0x1200, 0x1300, PG_BSS + 0x400, 0x14000) != 0) {
        lg_free(&g);
        pg_free(&a);
        pg_free(&b);
        s_pg_legacy = 0;
        return;
    }
    snap[1] = b.lo + b.o_dup + 0x100;
    /* another build's table: a unit's rules-1 hash not the record's */
    put64le(g.v2 + 64 + 24, g.hash[1] ^ 1u);
    CHECK(ico_xb_legacy_verify(g.v2, g.v2_n, g.ot, a.lo, g.lt.hash, g.lt.n_hash, 1, why,
                               sizeof why) != 0 &&
              strstr(why, "another build's") != NULL,
          "a table of another build: refused: %s", why);
    put64le(g.v2 + 64 + 24, g.hash[1]);
    /* another version's table: another layout */
    put64le(g.v2 + 40, a.tab->layout_hash ^ 1u);
    CHECK(ico_xb_legacy_verify(g.v2, g.v2_n, g.ot, a.lo, g.lt.hash, g.lt.n_hash, 1, why,
                               sizeof why) != 0 &&
              strstr(why, "another version's") != NULL,
          "a table of another layout: refused: %s", why);
    put64le(g.v2 + 40, a.tab->layout_hash);
    /* the table's f_e changed (a thread sits in it): the load refuses */
    {
        size_t i;

        for (i = 0; i < g.lt.n_hash; i++) {
            if (g.hash[3 * i] == a.f_a + 0xC0) {
                g.hash[3 * i + 2] ^= 1u;
            }
        }
        sec = lg_read(&g, &a, &b, snap, 2, regs, 2, arena, 2, &n, &st);
        k = sec != NULL ? lg_check(sec, n, &b, &a, snap, 2, &v) : ICO_XB_BAD;
        CHECK(k == ICO_XB_CODE && strstr(v.why, "f_e") != NULL,
              "f_e's code not the table's: refused: %d %s", k, v.why);
        ico_xb_verdict_free(&v);
        free(sec);
    }
    /* a table kept at rules 2 (its release APK not at hand when the rules
       changed): read, its record says rules 2, and B's code compares under
       them */
    {
        size_t i;

        for (i = 0; i < g.lt.n_hash; i++) {
            g.hash[3 * i + 2] = g.hash2[i];
        }
        g.lt.hash_rules = 2;
        sec = lg_read(&g, &a, &b, snap, 2, regs, 2, arena, 2, &n, &st);
        CHECK(sec != NULL && sec != NULL && n > 16 && ((const uint8_t *)sec)[12] == 2,
              "a table of rules 2: read, its record of rules 2");
        k = sec != NULL ? lg_check(sec, n, &b, &a, snap, 2, &v) : ICO_XB_BAD;
        CHECK(k == ICO_XB_OK, "B loads A's legacy state through a rules 2 table: %d %s", k, v.why);
        ico_xb_verdict_free(&v);
        free(sec);
    }
    /* a table of rules 1 (no current hashes at all): no read (and nothing it
       allocated kept: the leak checker's builds) */
    g.lt.hash_rules = 1;
    sec = lg_read(&g, &a, &b, snap, 2, regs, 2, arena, 2, &n, &st);
    CHECK(sec == NULL, "a table of rules 1: not read");
    free(sec);
    g.lt.hash_rules = ICO_CODE_HASH_RULES;
    lg_free(&g);
    pg_free(&a);
    pg_free(&b);
    s_pg_legacy = 0;
}

/* xt_row sort: by offset */
static int xt_cmp(const void *x, const void *y)
{
    const uint64_t a = ((const uint64_t *)x)[0], b = ((const uint64_t *)y)[0];

    return a < b ? -1 : a > b;
}

/* B's check of A's record with a legacy table's rows (IcoXbNow.xlate) */
static int xt_check(const void *sec, size_t n, const Pg *b, const Pg *a, const uint64_t *rows,
                    size_t nrow, int rules, IcoXbVerdict *v)
{
    IcoXbNow now;

    memset(&now, 0, sizeof now);
    now.tab = b->tab;
    pg_image(b, &now.image);
    now.game_lo[1] = b->lo + b->bss;
    now.game_hi[1] = now.game_lo[1] + PG_BSS_N;
    now.old_game_lo[1] = a->lo + a->bss;
    now.old_game_hi[1] = now.old_game_lo[1] + PG_BSS_N;
    now.old_image_lo = a->lo;
    now.xlate = rows;
    now.n_xlate = nrow;
    now.xlate_rules = rules;
    now.xlate_name = "v0.0.2-test";
    now.android = 1; /* an Android state (the synthetic arm64 builds) */
    return ico_xb_check(sec, n, &now, v);
}

/* a format 3 record of earlier code hash rules (a v0.11.15 state: rules 2)
   whose functions hash apart from B's under those rules but alike under
   the current ones (the linker's patch site): refused by its own rules,
   loaded through its build's legacy table (each function's row: the
   record's hash, then the current rules'); a table of another build (a
   row not the record's hash), one checking by other rules, and a function
   whose current-rules hash differs too (refused, "its instructions
   differ") */
static void test_xlate(void)
{
    Pg a, b;
    IcoXbStats st;
    IcoXbVerdict v;
    uint64_t regs[4], stack[1], rows[3 * 32];
    uint8_t *sec;
    size_t n = 0, nu, i;
    int k;

    if (pg_make(&a, 0x1000, 0x1100, PG_BSS, 0x13000) != 0 ||
        pg_make(&b, 0x1200, 0x1300, PG_BSS + 0x400, 0x14000) != 0) {
        pg_free(&a);
        pg_free(&b);
        return;
    }
    regs[0] = a.lo + a.f_a + 8;       /* a return address in f_a */
    regs[1] = a.lo + a.f_b + 4;       /* one in f_b */
    regs[2] = a.lo + PG_BSS;          /* x19: VAR1's page */
    regs[3] = a.lo + PG_BSS + 0x1000; /* x21: VAR3's page */
    stack[0] = a.lo + PG_BSS + 0x1000;
    sec = (uint8_t *)pg_save(&a, regs, 4, stack, 1, NULL, 0, &n, &st);
    CHECK(sec != NULL && n > 80 && sec[4] == 3 && sec[12] == ICO_CODE_HASH_RULES,
          "A's record: format 3, the current rules");
    if (sec == NULL || n <= 80) {
        free(sec);
        pg_free(&a);
        pg_free(&b);
        return;
    }
    nu = (size_t)sec[20] | (size_t)sec[21] << 8;
    CHECK(nu > 0 && nu <= 32, "A's record holds %zu functions", nu);
    nu = nu > 32 ? 32 : nu;
    /* as rules 2 made it: each function's hash another number */
    sec[12] = 2;
    for (i = 0; i < nu; i++) {
        uint8_t *r = sec + 80 + 48 * i;
        uint64_t start = 0, h = 0;
        int j;

        for (j = 7; j >= 0; j--) {
            start = start << 8 | r[j];
            h = h << 8 | r[24 + j];
        }
        rows[3 * i] = start - a.lo;
        rows[3 * i + 1] = h ^ 0x5A5A5A5A5A5A5A5Aull;
        rows[3 * i + 2] = h;
        put64le(r + 24, rows[3 * i + 1]);
    }
    qsort(rows, nu, 3 * sizeof *rows, xt_cmp);
    k = pg_check(sec, n, &b, &a, &v);
    CHECK(k == ICO_XB_CODE && strstr(v.why, "changed") != NULL && v.xlated == 0,
          "a rules 2 record whose functions hash apart there: refused: %d %s", k, v.why);
    ico_xb_verdict_free(&v);
    k = xt_check(sec, n, &b, &a, rows, nu, 2, &v);
    CHECK(k == ICO_XB_OK && v.xlated == 1 && v.pages == 2,
          "through its build's table: loads (%d, xlated %d, %u page words): %s", k, v.xlated,
          v.pages, v.why);
    if (k == ICO_XB_OK) {
        CHECK(pg_xlate(&v, regs[0], 1) == b.lo + b.f_a + 8, "the return address in f_a");
    }
    ico_xb_verdict_free(&v);
    /* another build's table: one row not the record's hash */
    rows[1] ^= 1u;
    k = xt_check(sec, n, &b, &a, rows, nu, 2, &v);
    CHECK(k == ICO_XB_CODE && v.xlated == -1 && strstr(v.xlate_why, "another build's") != NULL,
          "a table of another build: not used, refused by the record's rules: %d %d %s / %s", k,
          v.xlated, v.xlate_why, v.why);
    ico_xb_verdict_free(&v);
    rows[1] ^= 1u;
    /* a table whose first hashes are of other rules */
    k = xt_check(sec, n, &b, &a, rows, nu, 1, &v);
    CHECK(k == ICO_XB_CODE && v.xlated == -1 && strstr(v.xlate_why, "rules 1") != NULL,
          "a table checking by rules 1: not used: %d %s", k, v.xlate_why);
    ico_xb_verdict_free(&v);
    /* a function a thread sits in whose current-rules hash differs too */
    for (i = 0; i < nu; i++) {
        rows[3 * i + 2] ^= 1u;
    }
    k = xt_check(sec, n, &b, &a, rows, nu, 2, &v);
    CHECK(k == ICO_XB_CODE && v.xlated == 1 && v.code_patch == 2 &&
              strstr(v.why, "(its instructions differ)") != NULL,
          "a function changed under the current rules: refused, said so: %d %d %s", k, v.code_patch,
          v.why);
    ico_xb_verdict_free(&v);
    printf("state_name: a rules 2 record of %zu functions through its legacy table\n", nu);
    free(sec);
    pg_free(&a);
    pg_free(&b);
}

/* --- a changed function of a repeated name held by its start -------------------- */

/* g_sel number `ord` at off in g: mov x0, #imm; ret */
static void ns_put(Pg *g, uint64_t off, unsigned imm)
{
    put32le(g->mem + off, 0xD2800000u | (uint32_t)imm << 5);
    put32le(g->mem + off + 4, 0xD65F03C0u);
}

/* rows: every unit of g's table, (offset, the hash, the hash), sorted (a
   legacy table's hashes under the current rules) */
static size_t ns_rows(const Pg *g, uint64_t *rows, size_t max)
{
    size_t i, n = 0;

    for (i = 0; i < g->tab->n_unit && n < max; i++, n++) {
        rows[3 * n] = g->tab->unit[i].start - g->lo;
        rows[3 * n + 1] = rows[3 * n + 2] =
            ico_symtab_unit_hash_rules(g->tab, &g->tab->unit[i], ICO_CODE_HASH_RULES);
    }
    qsort(rows, n, 3 * sizeof *rows, xt_cmp);
    return n;
}

static const IcoSymTab *s_ns_otab; /* the saving version's table given in place of A's */

static int ns_check(const void *sec, size_t n, const Pg *b, const Pg *a, const uint64_t *rows,
                    size_t nrow, IcoXbVerdict *v)
{
    IcoXbNow now;

    memset(&now, 0, sizeof now);
    now.tab = b->tab;
    pg_image(b, &now.image);
    now.game_lo[1] = b->lo + b->bss;
    now.game_hi[1] = now.game_lo[1] + PG_BSS_N;
    now.old_game_lo[1] = a->lo + a->bss;
    now.old_game_hi[1] = now.old_game_lo[1] + PG_BSS_N;
    now.old_image_lo = a->lo;
    now.android = 1;
    if (rows != NULL) {
        now.old_tab = s_ns_otab != NULL ? s_ns_otab : a->tab;
        now.old_hash = rows;
        now.n_old_hash = nrow;
    }
    return ico_xb_check(sec, n, &now, v);
}

/* --- the package's check of a release's states (state_legacy_judge.h) ---------- */

/* a legacy table's files in memory, read as the game reads its assets */
typedef struct LjFile {
    char path[64];
    void *data;
    size_t n;
} LjFile;

typedef struct LjDir {
    LjFile f[12];
    int n;
} LjDir;

static int lj_read(void *user, const char *path, void **data, size_t *n, char *err, size_t err_n)
{
    const LjDir *d = (const LjDir *)user;
    int i;

    for (i = 0; i < d->n; i++) {
        if (strcmp(d->f[i].path, path) == 0) {
            *data = malloc(d->f[i].n + 1);
            if (*data == NULL) {
                break;
            }
            memcpy(*data, d->f[i].data, d->f[i].n);
            *n = d->f[i].n;
            return 0;
        }
    }
    snprintf(err, err_n, "no such file");
    return -1;
}

static void lj_put(LjDir *d, const char *path, const void *b, size_t n)
{
    LjFile *f = &d->f[d->n++];

    snprintf(f->path, sizeof f->path, "%s", path);
    f->data = malloc(n ? n : 1);
    if (f->data != NULL) {
        memcpy(f->data, b, n);
    }
    f->n = n;
}

static void lj_put_z(LjDir *d, const char *path, const void *b, size_t n)
{
    size_t zn = 0;
    void *z = tdefl_compress_mem_to_heap(b, n, &zn, TDEFL_DEFAULT_MAX_PROBES);

    lj_put(d, path, z, zn);
    free(z);
}

static void lj_free(LjDir *d)
{
    int i;

    for (i = 0; i < d->n; i++) {
        free(d->f[i].data);
    }
    d->n = 0;
}

/* text gzipped into gz (at most 4096 bytes): its size */
static size_t lj_gzip(const char *text, size_t n, uint8_t *gz)
{
    size_t zn = 0, gn;
    void *z = tdefl_compress_mem_to_heap(text, n, &zn, TDEFL_DEFAULT_MAX_PROBES);
    const mz_ulong crc = mz_crc32(MZ_CRC32_INIT, (const unsigned char *)text, n);
    int k;

    static const uint8_t head[10] = {0x1f, 0x8b, 8, 0, 0, 0, 0, 0, 0, 0xff};

    if (z == NULL || zn > 4096 - 18) {
        free(z);
        return 0;
    }
    memcpy(gz, head, sizeof head);
    memcpy(gz + 10, z, zn);
    gn = 10 + zn;
    for (k = 0; k < 4; k++) {
        gz[gn++] = (uint8_t)(crc >> (8 * k));
    }
    for (k = 0; k < 4; k++) {
        gz[gn++] = (uint8_t)(n >> (8 * k));
    }
    free(z);
    return gn;
}

/* the release's legacy table as tools/state_legacy_table.py writes a format 3
   one: its symbol file (A's lines) gzipped and cut in two parts when `split`
   (syms.gzip, syms.gzip.1), its code hashes, taken.z naming the start at
   `taken`, and, when lo_size is not 0, one compiler-private object
   (locals.z) holding a window its states hold (rohold.z).  `syms`: 0 lists
   no symbol file, 1 lists it, 2 lists both parts and leaves the second out,
   3 lists an earlier release's namesakes.gzip in its place (A's lines of
   g_sel and ico_diag_init, as namesakes_text keeps them) with taken.z
   naming f_after (0x200 past `taken`, its name held once) too */
static void lj_table(LjDir *d, const Pg *a, const uint64_t *rows, size_t nrow, uint64_t taken,
                     int split, int syms, uint64_t lo_off, uint64_t lo_size, uint64_t lo_hash)
{
    char man[512], line[160], keep[1400];
    uint8_t gz[4096], hz[20 * 32];
    size_t gn, i, cut, kn = 0;
    const char *p = a->nm, *end = a->nm + a->nm_n;
    int k;

    if (syms == 3) {
        while (p < end) {
            const char *nl = (const char *)memchr(p, '\n', (size_t)(end - p));
            const size_t ln = (size_t)((nl != NULL ? nl + 1 : end) - p);

            if (ln < sizeof line) {
                memcpy(line, p, ln);
                line[ln] = '\0';
                if (ln < sizeof keep - kn && (strstr(line, " g_sel\n") != NULL ||
                                              strstr(line, " ico_diag_init\n") != NULL)) {
                    memcpy(keep + kn, p, ln);
                    kn += ln;
                }
            }
            p += ln;
        }
        gn = lj_gzip(keep, kn, gz);
    } else {
        gn = lj_gzip(a->nm, a->nm_n, gz);
    }
    cut = split ? gn / 2 : gn;
    lj_put(d, "index.txt", "android-arm64 release v9.9.9-android v9.9.8-1-gtest\n", 52);
    snprintf(man, sizeof man,
             "commit v9.9.8-1-gtest\nplatform android-arm64\nkind release\nrecord 3\n"
             "hash_rules %d\nhash_verify_rules 2\nhashes %zu\n%s%s"
             "file hashes.z 1 x\nfile taken.z 1 x\n%s",
             ICO_CODE_HASH_RULES, nrow,
             syms == 3 ? "file namesakes.gzip 1 x\n"
             : syms    ? "file syms.gzip 1 x\n"
                       : "",
             syms && syms != 3 && split ? "file syms.gzip.1 1 x\n" : "",
             lo_size ? "file locals.z 1 x\nfile rohold.z 1 x\n" : "");
    lj_put(d, "v9.9.9-android/manifest.txt", man, strlen(man));
    lj_put(d, syms == 3 ? "v9.9.9-android/namesakes.gzip" : "v9.9.9-android/syms.gzip", gz, cut);
    if (split && syms != 2) {
        lj_put(d, "v9.9.9-android/syms.gzip.1", gz + cut, gn - cut);
    }
    for (i = 0; i < nrow && i < 32; i++) {
        for (k = 0; k < 4; k++) {
            hz[20 * i + k] = (uint8_t)(rows[3 * i] >> (8 * k));
        }
        for (k = 0; k < 8; k++) {
            hz[20 * i + 4 + k] = (uint8_t)(rows[3 * i + 1] >> (8 * k));
            hz[20 * i + 12 + k] = (uint8_t)(rows[3 * i + 2] >> (8 * k));
        }
    }
    lj_put_z(d, "v9.9.9-android/hashes.z", hz, 20 * (nrow < 32 ? nrow : 32));
    if (syms == 3) {
        snprintf(line, sizeof line, "%llx g - g_sel\n%llx d - f_after\n", (unsigned long long)taken,
                 (unsigned long long)(taken + 0x200));
    } else {
        snprintf(line, sizeof line, "%llx g 1 g_sel\n", (unsigned long long)taken);
    }
    lj_put_z(d, "v9.9.9-android/taken.z", line, strlen(line));
    if (lo_size != 0) {
        snprintf(line, sizeof line, "%llx %llx %016llx 0 x.c:.Ltab\n", (unsigned long long)lo_off,
                 (unsigned long long)lo_size, (unsigned long long)lo_hash);
        lj_put_z(d, "v9.9.9-android/locals.z", line, strlen(line));
        snprintf(line, sizeof line, "0 %llx %llx 0 00 a held window\n",
                 (unsigned long long)(lo_off + 8), (unsigned long long)lo_off);
        lj_put_z(d, "v9.9.9-android/rohold.z", line, strlen(line));
    }
}

/* the judge over A's table against B: its status, *res, and its lines in out */
static int lj_judge(LjDir *d, Pg *b, IcoLegacyJudge *res, char *out, size_t out_n)
{
    IcoStateImage im;
    /* in the test's own directory (ctest runs it in the build tree) */
    FILE *f = fopen("state_name_legacy_judge.txt", "w+b");
    size_t got = 0;
    int k;

    out[0] = '\0';
    if (f == NULL) {
        return -100;
    }
    pg_image(b, &im);
    ico_xb_image(b->tab, &im);
    k = ico_legacy_judge(lj_read, d, "android-arm64", "v9.9.8-1-gtest", b->tab, &im, f, res);
    rewind(f);
    got = fread(out, 1, out_n - 1, f);
    out[got] = '\0';
    fclose(f);
    (void)remove("state_name_legacy_judge.txt");
    return k;
}

/* The package's check (tools/state_carry_check.py legacy) runs the load's
   own reading of the release's table and its own verdicts: v0.12.7-rc4's
   load could not read v0.12.6's symbol file (a format 3 table's syms.gzip
   and syms.gzip.1 were never loaded), so the namesake rule refused the
   phone's state holding group_select's start while the Python gate passed
   it.  A's table in two symbol parts: the changed first g_sel told apart;
   both changed: refused; a table listing no symbol file or missing its
   second part: the table cannot be read (status 1); a held window inside a
   compiler-private object found by the object rule, and refused once its
   bytes change.  An earlier release's table with its namesakes file in
   place of the symbol file (namesakes.gzip): the same verdicts on g_sel,
   and a function its taken.z names that the file does not hold judged as
   held once in that release. */
static void test_legacy_judge(void)
{
    static const char ea[] = "0000000000002000 t g_sel\n"
                             "0000000000002100 t g_sel\n"
                             "0000000000002200 T f_after\n"
                             "0000000000006900 0000000000000010 r .Ltab x.c\n";
    static const char eb[] = "0000000000002040 t g_sel\n"
                             "0000000000002140 t g_sel\n"
                             "0000000000002240 T f_after\n"
                             "0000000000006a00 0000000000000010 r .Ltab x.c\n";
    static const uint8_t tab[16] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16};
    Pg a, b;
    LjDir d;
    IcoLegacyJudge r;
    uint64_t rows[3 * 32], lh;
    size_t nrow;
    char out[4096];
    int k, i;

    memset(&d, 0, sizeof d);
    s_pg_extra = ea;
    k = pg_make(&a, 0x1000, 0x1100, PG_BSS, 0x13000);
    s_pg_extra = eb;
    if (k != 0 || pg_make(&b, 0x1200, 0x1300, PG_BSS + 0x400, 0x14000) != 0) {
        s_pg_extra = NULL;
        pg_free(&a);
        pg_free(&b);
        return;
    }
    s_pg_extra = NULL;
    ns_put(&a, 0x2000, 1);
    ns_put(&a, 0x2100, 2);
    ns_put(&a, 0x2200, 9);
    ns_put(&b, 0x2040, 3); /* changed */
    ns_put(&b, 0x2140, 2);
    ns_put(&b, 0x2240, 9);
    memcpy(a.mem + 0x6900, tab, sizeof tab);
    memcpy(b.mem + 0x6a00, tab, sizeof tab);
    lh = xxh3_64(tab, sizeof tab);
    nrow = ns_rows(&a, rows, 32);

    lj_table(&d, &a, rows, nrow, 0x2000, 1, 1, 0x6900, sizeof tab, lh);
    k = lj_judge(&d, &b, &r, out, sizeof out);
    CHECK(k == 0 && r.told == 1 && r.refused == 0 && strstr(out, "start told g_sel#0 g") != NULL,
          "the symbol file in two parts: the changed first g_sel told apart: %d told %llu refused "
          "%llu\n%s",
          k, r.told, r.refused, out);
    CHECK(r.inside == 1 && r.found == 1 && r.local_refused == 0,
          "the held window in .Ltab found by its object: %llu %llu %llu", r.inside, r.found,
          r.local_refused);
    /* a word inside each function, held by the saved data alone: saved,
       checked and restored, the changed g_sel's and the moved ones' too */
    CHECK(r.insides >= 8 && r.inside_refused == 0 && r.repeated == 2 && r.elsewhere == 0 &&
              strstr(out, "inside refused") == NULL,
          "a stored word inside a function never stops the resume: %llu of %llu refused\n%s",
          r.inside_refused, r.insides, out);
    lj_free(&d);

    /* an earlier release's table: its namesakes file in place of the symbol
       file (v0.12.7-rc5 could tell group_select apart for v0.12.6's states
       alone, every earlier release's took its checkpoint), f_after named
       by taken.z alone */
    lj_table(&d, &a, rows, nrow, 0x2000, 0, 3, 0, 0, 0);
    k = lj_judge(&d, &b, &r, out, sizeof out);
    CHECK(k == 0 && r.starts == 2 && r.told == 1 && r.same == 1 && r.refused == 0 &&
              strstr(out, "start told g_sel#0 g") != NULL &&
              strstr(out, "start same f_after d") != NULL,
          "the namesakes file: the changed first g_sel told apart, f_after the same: %d %llu "
          "starts, %llu told, %llu same, %llu refused\n%s",
          k, r.starts, r.told, r.same, r.refused, out);
    lj_free(&d);

    /* the second g_sel changed too: which is which cannot be told (B made
       again: a table keeps its functions' hashes from the first ask) */
    for (i = 0; i < 2; i++) {
        pg_free(&b);
        s_pg_extra = eb;
        k = pg_make(&b, 0x1200, 0x1300, PG_BSS + 0x400, 0x14000);
        s_pg_extra = NULL;
        if (k != 0) {
            pg_free(&a);
            return;
        }
        ns_put(&b, 0x2040, 3);
        ns_put(&b, 0x2140, i == 0 ? 4 : 2);
        ns_put(&b, 0x2240, 9);
        memcpy(b.mem + 0x6a00, tab, sizeof tab);
        if (i == 1) {
            break; /* as before, for the cases below */
        }
        lj_table(&d, &a, rows, nrow, 0x2000, 1, 1, 0, 0, 0);
        k = lj_judge(&d, &b, &r, out, sizeof out);
        CHECK(k == 0 && r.told == 0 && r.refused == 1 &&
                  strstr(out, "start changed g_sel#0") != NULL,
              "both g_sel changed: refused: %d\n%s", k, out);
        lj_free(&d);
        lj_table(&d, &a, rows, nrow, 0x2000, 0, 3, 0, 0, 0);
        k = lj_judge(&d, &b, &r, out, sizeof out);
        CHECK(k == 0 && r.told == 0 && r.refused == 1 &&
                  strstr(out, "start changed g_sel#0") != NULL,
              "both g_sel changed, the namesakes file: refused: %d\n%s", k, out);
        lj_free(&d);
    }

    /* the table cannot be read as the load reads it */
    for (i = 0; i < 2; i++) {
        lj_table(&d, &a, rows, nrow, 0x2000, 1, i == 0 ? 0 : 2, 0, 0, 0);
        k = lj_judge(&d, &b, &r, out, sizeof out);
        CHECK(k == 1 && strstr(out, "legacy refused-table") != NULL,
              "%s: the table refused: %d\n%s",
              i == 0 ? "no symbol file listed" : "its second part missing", k, out);
        lj_free(&d);
    }

    /* the object's bytes changed here */
    b.mem[0x6a00 + 3] ^= 0x40;
    lj_table(&d, &a, rows, nrow, 0x2000, 0, 1, 0x6900, sizeof tab, lh);
    k = lj_judge(&d, &b, &r, out, sizeof out);
    CHECK(k == 0 && r.local_refused == 1 && strstr(out, "local refused 6908 x.c:.Ltab") != NULL,
          "the held window's object changed: refused: %d\n%s", k, out);
    lj_free(&d);
    printf("state_name: the package's check of a release's states runs the load's own code\n");
    pg_free(&a);
    pg_free(&b);
}

/* ICO_XB_NAMESAKE_RULE: the state holds a function pointer to the first of
   two statics "g_sel" in its arena (a menu table's entry), and B changed
   that one's code (issue: the Way Test's group_select, v0.12.6 -> v0.12.7).
   Without the saving version's functions it is refused, asking for them;
   with them it loads and the word names B's first g_sel, since the second
   is unchanged at its ordinal.  Refused still: both changed, B's first
   holding A's second's code (which is which cannot be told), B holding one
   g_sel, and a return address inside the changed one. */
static void test_namesake(void)
{
    static const char ea[] = "0000000000002000 t g_sel\n"
                             "0000000000002100 t g_sel\n"
                             "0000000000002200 T f_after\n";
    static const char eb[] = "0000000000002040 t g_sel\n"
                             "0000000000002140 t g_sel\n"
                             "0000000000002240 T f_after\n";
    static const char eb1[] = "0000000000002040 t g_sel\n"
                              "0000000000002240 T f_after\n";
    static const char *const kCase[] = {"B's second changed too",
                                        "B's first holds A's second's code", "B holds one g_sel"};
    Pg a, b;
    IcoXbStats st;
    IcoXbVerdict v;
    uint64_t arena[1], regs[1], rows[3 * 32];
    size_t n = 0, n2 = 0, nrow;
    void *sec, *sec2;
    int k, i;

    s_pg_extra = ea;
    k = pg_make(&a, 0x1000, 0x1100, PG_BSS, 0x13000);
    s_pg_extra = eb;
    if (k != 0 || pg_make(&b, 0x1200, 0x1300, PG_BSS + 0x400, 0x14000) != 0) {
        s_pg_extra = NULL;
        pg_free(&a);
        pg_free(&b);
        return;
    }
    s_pg_extra = NULL;
    ns_put(&a, 0x2000, 1);
    ns_put(&a, 0x2100, 2);
    ns_put(&a, 0x2200, 9);
    ns_put(&b, 0x2040, 3); /* changed */
    ns_put(&b, 0x2140, 2);
    ns_put(&b, 0x2240, 9);
    arena[0] = a.lo + 0x2000; /* the first g_sel's start: a function pointer */
    sec = pg_save(&a, NULL, 0, NULL, 0, arena, 1, &n, &st);
    regs[0] = a.lo + 0x2004; /* a return address inside it */
    sec2 = pg_save(&a, regs, 1, NULL, 0, arena, 1, &n2, &st);
    nrow = ns_rows(&a, rows, 32);
    CHECK(sec != NULL && sec2 != NULL, "A's records");
    if (sec != NULL && sec2 != NULL) {
        k = ns_check(sec, n, &b, &a, NULL, 0, &v);
        CHECK(k == ICO_XB_CODE && v.want_namesakes && strstr(v.why, "g_sel changed") != NULL,
              "without A's functions: refused, asking for them: %d %d %s", k, v.want_namesakes,
              v.why);
        ico_xb_verdict_free(&v);
        k = ns_check(sec, n, &b, &a, rows, nrow, &v);
        CHECK(k == ICO_XB_OK && v.namesakes == 1 && strstr(v.namesake_txt, "g_sel") != NULL,
              "with them: loads, one told apart (%u, %s): %s", v.namesakes, v.namesake_txt, v.why);
        if (k == ICO_XB_OK) {
            CHECK(pg_xlate(&v, arena[0], 0) == b.lo + 0x2040,
                  "the pointer names B's first g_sel: +0x%llx",
                  (unsigned long long)(pg_xlate(&v, arena[0], 0) - b.lo));
        }
        ico_xb_verdict_free(&v);
        k = ns_check(sec2, n2, &b, &a, rows, nrow, &v);
        CHECK(k == ICO_XB_CODE && strstr(v.why, "g_sel changed") != NULL,
              "a return address inside the changed g_sel: refused: %d %s", k, v.why);
        ico_xb_verdict_free(&v);
    }
    for (i = 0; i < 3 && sec != NULL; i++) {
        pg_free(&b);
        s_pg_extra = i == 2 ? eb1 : eb;
        k = pg_make(&b, 0x1200, 0x1300, PG_BSS + 0x400, 0x14000);
        s_pg_extra = NULL;
        if (k != 0) {
            break;
        }
        ns_put(&b, 0x2040, i == 1 ? 2 : 3);
        ns_put(&b, 0x2140, i == 0 ? 4 : 2);
        ns_put(&b, 0x2240, 9);
        k = ns_check(sec, n, &b, &a, rows, nrow, &v);
        CHECK(k == ICO_XB_CODE && v.namesakes == 0 && strstr(v.why, "g_sel changed") != NULL,
              "%s: refused: %d %s", kCase[i], k, v.why);
        ico_xb_verdict_free(&v);
    }
    printf("state_name: a changed function of a repeated name held by its start\n");
    free(sec);
    free(sec2);
    pg_free(&a);
    pg_free(&b);
}

/* one build of test_namesake_cases: its symbol lines and, per namesake or
   other function, its place and code (mov x0, #imm; ret) */
typedef struct NsSide {
    const char *syms;
    uint64_t at[4];
    unsigned imm[4];
    int n;
} NsSide;

/* A's state holding A's function at `held` in its arena, checked by B with
   A's table rows (all of them but the one at drop, when drop is not 0; with
   the saving version's symbols read from A's own lines where `from` is
   replaced by `to`, when from is not NULL): the verdict's kind */
static int ns_case(const NsSide *as, const NsSide *bs, uint64_t held, uint64_t drop,
                   const char *from, const char *to, IcoXbVerdict *v, uint64_t *xl)
{
    Pg a, b;
    IcoXbStats st;
    IcoSymTab *ot = NULL;
    uint64_t arena[1], rows[3 * 32];
    size_t n = 0, nrow, i, j;
    void *sec;
    int k;

    memset(v, 0, sizeof *v);
    s_pg_extra = as->syms;
    k = pg_make(&a, 0x1000, 0x1100, PG_BSS, 0x13000);
    s_pg_extra = bs->syms;
    k |= pg_make(&b, 0x1200, 0x1300, PG_BSS + 0x400, 0x14000);
    s_pg_extra = NULL;
    if (k != 0) {
        pg_free(&a);
        pg_free(&b);
        return -100;
    }
    for (i = 0; i < (size_t)as->n; i++) {
        ns_put(&a, as->at[i], as->imm[i]);
    }
    for (i = 0; i < (size_t)bs->n; i++) {
        ns_put(&b, bs->at[i], bs->imm[i]);
    }
    arena[0] = a.lo + held;
    sec = pg_save(&a, NULL, 0, NULL, 0, arena, 1, &n, &st);
    nrow = ns_rows(&a, rows, 32);
    for (i = j = 0; i < nrow; i++) {
        if (drop == 0 || rows[3 * i] != drop) {
            memmove(rows + 3 * j++, rows + 3 * i, 3 * sizeof *rows);
        }
    }
    nrow = j;
    if (from != NULL) {
        /* A's lines with one namesake placed otherwise, at A's image */
        char nm[1400], why[160], *p;
        IcoSymTabEnv e;
        uint64_t moved = 0;

        memcpy(nm, a.nm, a.nm_n);
        nm[a.nm_n] = '\0';
        p = strstr(nm, from);
        if (p != NULL && strlen(from) == strlen(to)) {
            memcpy(p, to, strlen(to));
            (void)sscanf(to, "%llx", (unsigned long long *)&moved);
        }
        memset(&e, 0, sizeof e);
        e.anchor = "ico_diag_init";
        e.anchor_addr = a.lo + 0x1800;
        e.check = "ico_diag_log";
        e.check_addr = a.lo + 0x1880;
        e.image_lo = a.lo;
        e.image_hi = a.hi;
        e.text_lo = a.lo + 0x1000;
        e.text_hi = a.lo + 0x5000;
        e.game_lo[1] = a.lo + PG_BSS;
        e.game_hi[1] = e.game_lo[1] + PG_BSS_N;
        e.arch = ICO_CODE_A64;
        ot = ico_symtab_parse(nm, a.nm_n, &e, why, sizeof why);
        CHECK(ot != NULL, "the saving version's table placed otherwise: %s", why);
        /* the moved one's row: the held one's code (only its start differs) */
        for (i = 0; i < nrow && moved != 0; i++) {
            if (rows[3 * i] == held && nrow < 32) {
                rows[3 * nrow] = moved;
                rows[3 * nrow + 1] = rows[3 * i + 1];
                rows[3 * nrow + 2] = rows[3 * i + 2];
                nrow++;
                qsort(rows, nrow, 3 * sizeof *rows, xt_cmp);
                break;
            }
        }
        s_ns_otab = ot;
    }
    k = sec != NULL ? ns_check(sec, n, &b, &a, rows, nrow, v) : -101;
    s_ns_otab = NULL;
    *xl = k == ICO_XB_OK ? pg_xlate(v, arena[0], 0) - b.lo : 0;
    ico_symtab_free(ot);
    free(sec);
    pg_free(&a);
    pg_free(&b);
    return k;
}

/* ICO_XB_NAMESAKE_RULE's refusals, each a check of its own (a mutation
   that drops one is caught by its case): A's two namesakes of one code,
   swapped in B with the one now first changed (which was which is not
   known); three namesakes, two of them of one code; a third namesake
   added in front (the counts differ, every old one still there); the
   record's start not the saving table's start of that number; the saving
   table without a namesake's row, without the changed one's own row.  And
   the base case loads. */
static void test_namesake_cases(void)
{
    static const char e2[] = "0000000000002000 t g_sel\n"
                             "0000000000002100 t g_sel\n"
                             "0000000000002200 T f_after\n";
    static const char e2b[] = "0000000000002040 t g_sel\n"
                              "0000000000002140 t g_sel\n"
                              "0000000000002240 T f_after\n";
    static const char e3[] = "0000000000002000 t g_sel\n"
                             "0000000000002100 t g_sel\n"
                             "0000000000002180 t g_sel\n"
                             "0000000000002200 T f_after\n";
    static const char e3b[] = "0000000000002040 t g_sel\n"
                              "0000000000002140 t g_sel\n"
                              "00000000000021c0 t g_sel\n"
                              "0000000000002240 T f_after\n";
    const NsSide a2 = {e2, {0x2000, 0x2100, 0x2200}, {1, 2, 9}, 3};
    const NsSide b2 = {e2b, {0x2040, 0x2140, 0x2240}, {3, 2, 9}, 3};
    const NsSide a2same = {e2, {0x2000, 0x2100, 0x2200}, {2, 2, 9}, 3};
    const NsSide a3 = {e3, {0x2000, 0x2100, 0x2180, 0x2200}, {1, 2, 2, 9}, 4};
    const NsSide b3 = {e3b, {0x2040, 0x2140, 0x21c0, 0x2240}, {3, 2, 2, 9}, 4};
    /* old A#0 (1), B#1 (2); new X#0 (5), B#1 (2), A'#2 (3) */
    const NsSide bfront = {e3b, {0x2040, 0x2140, 0x21c0, 0x2240}, {5, 2, 3, 9}, 4};
    IcoXbVerdict v;
    uint64_t xl = 0;
    int k;

    k = ns_case(&a2, &b2, 0x2000, 0, NULL, NULL, &v, &xl);
    CHECK(k == ICO_XB_OK && v.namesakes == 1 && xl == 0x2040, "the base case loads: %d +0x%llx %s",
          k, (unsigned long long)xl, v.why);
    ico_xb_verdict_free(&v);
    k = ns_case(&a2same, &b2, 0x2000, 0, NULL, NULL, &v, &xl);
    CHECK(k == ICO_XB_CODE && v.namesakes == 0,
          "A's two namesakes of one code, B's first changed: refused: %d %s", k, v.why);
    ico_xb_verdict_free(&v);
    k = ns_case(&a3, &b3, 0x2000, 0, NULL, NULL, &v, &xl);
    CHECK(k == ICO_XB_CODE && v.namesakes == 0, "three namesakes, two of one code: refused: %d %s",
          k, v.why);
    ico_xb_verdict_free(&v);
    k = ns_case(&a2, &bfront, 0x2000, 0, NULL, NULL, &v, &xl);
    CHECK(k == ICO_XB_CODE && v.namesakes == 0,
          "a namesake added in front (two then three): refused: %d +0x%llx %s", k,
          (unsigned long long)xl, v.why);
    ico_xb_verdict_free(&v);
    k = ns_case(&a2, &b2, 0x2000, 0, "0000000000002000 t g_sel", "0000000000002010 t g_sel", &v,
                &xl);
    CHECK(k == ICO_XB_CODE && v.namesakes == 0,
          "the saving table's first g_sel not at the record's start: refused: %d %s", k, v.why);
    ico_xb_verdict_free(&v);
    k = ns_case(&a2, &b2, 0x2000, 0x2100, NULL, NULL, &v, &xl);
    CHECK(k == ICO_XB_CODE && v.namesakes == 0, "no row for the namesake: refused: %d %s", k,
          v.why);
    ico_xb_verdict_free(&v);
    k = ns_case(&a2, &b2, 0x2000, 0x2000, NULL, NULL, &v, &xl);
    CHECK(k == ICO_XB_CODE && v.namesakes == 0, "no row for the changed one: refused: %d %s", k,
          v.why);
    ico_xb_verdict_free(&v);
    printf("state_name: a changed function of a repeated name: every refusal of the rule\n");
}

/* --- a word at the start of an anonymous constant ---------------------------------- */

#define WP_RO 0x8000u /* this test's read-only range: [WP_RO, WP_RO + 0x2000) */

static void wp_put(Pg *g, uint64_t off, uint8_t seed, size_t n)
{
    size_t i;

    for (i = 0; i < n; i++) {
        g->mem[off + i] = (uint8_t)(seed + 7u * i + 1u);
    }
    g->mem[off] = 0x01; /* no text: a constant's bytes */
}

static void wp_image(const Pg *g, IcoStateImage *im)
{
    pg_image(g, im);
    im->n_ro = 1;
    im->ro_lo[0] = g->lo + WP_RO;
    im->ro_hi[0] = g->lo + WP_RO + 0x2000u;
}

/* A's record of a word on fiber 1's stack and one in the arena */
static void *wp_save(const Pg *a, const uint64_t *stack, int ns, const uint64_t *arena, int na,
                     size_t *n)
{
    IcoXbProc p;
    IcoXbRefs *r;
    IcoXbStats st;
    void *sec = NULL;

    memset(&p, 0, sizeof p);
    p.tab = a->tab;
    wp_image(a, &p.image);
    p.game_lo[1] = a->lo + a->bss;
    p.game_hi[1] = p.game_lo[1] + PG_BSS_N;
    p.any_address = 1;
    p.judge_lo = 0x0000007400000000ull;
    *n = 0;
    r = ico_xb_begin(&p);
    if (r == NULL) {
        return NULL;
    }
    ico_xb_frames(r, 1);
    ico_xb_where(r, "fiber slot 0's stack");
    ico_xb_scan(r, stack, (size_t)ns * 8u, (uint64_t)(uintptr_t)stack, 1);
    ico_xb_frames(r, 0);
    ico_xb_where(r, "the arena");
    ico_xb_scan(r, arena, (size_t)na * 8u, (uint64_t)(uintptr_t)arena, 1);
    CHECK(ico_xb_finish(r, &sec, n, &st) == 0 && st.windows == (unsigned)(ns + na),
          "ico_xb_finish: %u windows", st.windows);
    return sec;
}

/* wp_save without its windows' count (a page word, a return address) */
static void *wp_save2(const Pg *a, const uint64_t *stack, int ns, const uint64_t *arena, int na,
                      size_t *n)
{
    IcoXbProc p;
    IcoXbRefs *r;
    IcoXbStats st;
    void *sec = NULL;

    memset(&p, 0, sizeof p);
    p.tab = a->tab;
    wp_image(a, &p.image);
    p.game_lo[1] = a->lo + a->bss;
    p.game_hi[1] = p.game_lo[1] + PG_BSS_N;
    p.any_address = 1;
    p.judge_lo = 0x0000007400000000ull;
    *n = 0;
    r = ico_xb_begin(&p);
    if (r == NULL) {
        return NULL;
    }
    ico_xb_frames(r, 1);
    ico_xb_where(r, "fiber slot 0's stack");
    ico_xb_scan(r, stack, (size_t)ns * 8u, (uint64_t)(uintptr_t)stack, 1);
    ico_xb_frames(r, 0);
    ico_xb_where(r, "the arena");
    ico_xb_scan(r, arena, (size_t)na * 8u, (uint64_t)(uintptr_t)arena, 1);
    CHECK(ico_xb_finish(r, &sec, n, &st) == 0, "ico_xb_finish");
    return sec;
}

static int s_wp_not_android; /* wp_check as for a state of another platform */

static uint64_t s_wp_old_lo; /* the saving image's start (0: the Android default below) */

static int wp_check(const void *sec, size_t n, const Pg *b, const Pg *a, IcoXbVerdict *v)
{
    IcoXbNow now;

    memset(&now, 0, sizeof now);
    now.tab = b->tab;
    wp_image(b, &now.image);
    now.game_lo[1] = b->lo + b->bss;
    now.game_hi[1] = now.game_lo[1] + PG_BSS_N;
    now.old_game_lo[1] = a->lo + a->bss;
    now.old_game_hi[1] = now.old_game_lo[1] + PG_BSS_N;
    now.old_image_lo = s_wp_old_lo != 0 ? s_wp_old_lo : 0x0000007400000000ull;
    now.android = !s_wp_not_android; /* an Android state (the synthetic arm64 builds) */
    return ico_xb_check(sec, n, &now, v);
}

/* A's ADRP x26 of `page` in f_w (f_b + 0x80), as a function with a live
   frame on fiber 1 holds it */
static void wp_adrp(Pg *g, uint64_t page)
{
    put32le(g->mem + g->f_b + 0x80, adrp(g->lo + g->f_b + 0x80, g->lo + page, 26));
    put32le(g->mem + g->f_b + 0x84, 0xD503201Fu); /* nop */
    put32le(g->mem + g->f_b + 0x88, 0xD65F03C0u); /* ret */
}

/* the owner's v0.11.15-rc6 state rebuilt: a word on a thread's stack at a
   page start between two named objects, the start of a 16-byte anonymous
   constant whose 8-byte neighbour before it the next link put elsewhere
   (merged constants are ordered anew): its two-sided window is found
   nowhere, and its 8 bytes from the word on, found once, place it (the
   owner's choice: by content, not proven), counted and kept for the log.
   Refused instead: those bytes found twice, one repeated byte, and a word
   the record holds as a page word too (an ADRP of a function with a live
   frame makes it; the page rule decides such a word, never the bytes).  A
   page word alone goes by its ADRP.  The two-sided window wins where it is
   found; a word inside an object that moved whole is translated by it; two
   words that block are both named */
static void test_window_page(void)
{
    static const char extra[] = "0000000000008f00 00000000000000f0 r kObjA\n"
                                "0000000000009100 0000000000000040 r kObjB\n"
                                "0000000000001180 T f_w\n";
    static const char extra_b[] = "0000000000008f00 00000000000000f0 r kObjA\n"
                                  "0000000000009100 0000000000000040 r kObjB\n"
                                  "0000000000001380 T f_w\n";
    Pg a, b;
    IcoXbVerdict v;
    uint64_t stack[2], arena[2];
    void *sec;
    size_t n = 0;
    int k;

    s_pg_extra = extra;
    k = pg_make(&a, 0x1000, 0x1100, PG_BSS, 0x13000);
    s_pg_extra = extra_b;
    if (k != 0 || pg_make(&b, 0x1200, 0x1300, PG_BSS + 0x400, 0x14000) != 0) {
        s_pg_extra = NULL;
        pg_free(&a);
        pg_free(&b);
        return;
    }
    s_pg_extra = NULL;
    /* A: the 8-byte constant at 0x8ff8, the 16-byte one at the page start
       0x9000 after it (between kObjA and kObjB); B: the two apart */
    wp_put(&a, WP_RO + 0xFF8u, 0x10, 8);
    wp_put(&a, WP_RO + 0x1000u, 0x60, 16);
    wp_put(&b, WP_RO + 0x1800u, 0x10, 8);
    wp_put(&b, WP_RO + 0x400u, 0x60, 16);
    stack[0] = a.lo + WP_RO + 0x1000u;
    sec = wp_save(&a, stack, 1, NULL, 0, &n);
    k = sec != NULL ? wp_check(sec, n, &b, &a, &v) : ICO_XB_BAD;
    CHECK(k == ICO_XB_OK && v.forward == 1 && pg_xlate(&v, stack[0], 1) == b.lo + WP_RO + 0x400u &&
              v.fwd[0].old == stack[0] && v.fwd[0].now == b.lo + WP_RO + 0x400u &&
              v.fwd[0].n_bytes == 8 && v.fwd[0].bytes[0] == 0x01 && v.fwd[0].places == 1 &&
              strcmp(v.fwd[0].where, "fiber slot 0's stack") == 0 &&
              v.fwd[0].where_at == (uint64_t)(uintptr_t)&stack[0] &&
              strcmp(v.fwd[0].old_sym, "kObjA") == 0 && v.fwd[0].old_off == 0x100,
          "the owner's word: placed by its forward bytes, kept for the log: %d %u %s", k, v.forward,
          v.why);
    ico_xb_verdict_free(&v);
    /* the same state of another platform (Linux or Apple arm64): the owner's
       choice was his Android states', so no placement by forward bytes */
    s_wp_not_android = 1;
    k = sec != NULL ? wp_check(sec, n, &b, &a, &v) : ICO_XB_BAD;
    s_wp_not_android = 0;
    CHECK(k == ICO_XB_DATA && v.forward == 0, "not Android's: no forward placement: %d %u %s", k,
          v.forward, v.why);
    ico_xb_verdict_free(&v);
    /* its forward bytes twice in B: refused, said so */
    wp_put(&b, WP_RO + 0x1C00u, 0x60, 8);
    k = sec != NULL ? wp_check(sec, n, &b, &a, &v) : ICO_XB_BAD;
    CHECK(k == ICO_XB_DATA && v.forward == 0 &&
              strstr(v.why, "(16 bytes) is missing here, a word of fiber slot 0's stack at 0x") !=
                  NULL &&
              strstr(v.why, "its 8 bytes from the word on lie here more than once") != NULL,
          "its forward bytes twice here: refused: %d %s", k, v.why);
    ico_xb_verdict_free(&v);
    /* the owner's slot 3 under v0.12.0: the constant after kObjA again (at
       its end, 0x8ff0, which the save reads as outside it), the decoy past
       kObjB and another inside kObjB (a new shader's words held the 8 bytes
       inside a named array): the one place with the saving build's
       neighbour is taken, the places counted for the log */
    memset(b.mem + WP_RO + 0x400u, 0, 16);
    wp_put(&b, WP_RO + 0xFF0u, 0x60, 16);
    k = sec != NULL ? wp_check(sec, n, &b, &a, &v) : ICO_XB_BAD;
    CHECK(k == ICO_XB_OK && v.forward == 1 && pg_xlate(&v, stack[0], 1) == b.lo + WP_RO + 0xFF0u &&
              v.fwd[0].places == 2 && strcmp(v.fwd[0].now_sym, "kObjA") == 0 &&
              v.fwd[0].now_off == 0xF0,
          "forward bytes twice, one after the saving build's neighbour: placed there: %d %u %s", k,
          v.forward, v.why);
    ico_xb_verdict_free(&v);
    wp_put(&b, WP_RO + 0x1110u, 0x60, 8);
    k = sec != NULL ? wp_check(sec, n, &b, &a, &v) : ICO_XB_BAD;
    CHECK(k == ICO_XB_OK && v.forward == 1 && pg_xlate(&v, stack[0], 1) == b.lo + WP_RO + 0xFF0u &&
              v.fwd[0].places == 3,
          "a third place inside a named item: still the neighbour's: %d %u %s", k, v.forward,
          v.why);
    ico_xb_verdict_free(&v);
    /* two places after kObjA: nothing tells them apart, refused */
    wp_put(&b, WP_RO + 0x1020u, 0x60, 8);
    k = sec != NULL ? wp_check(sec, n, &b, &a, &v) : ICO_XB_BAD;
    CHECK(k == ICO_XB_DATA && v.forward == 0 &&
              strstr(v.why, "its 8 bytes from the word on lie here more than once") != NULL,
          "two places with the saving build's neighbour: refused: %d %s", k, v.why);
    ico_xb_verdict_free(&v);
    memset(b.mem + WP_RO + 0x1020u, 0, 8);
    memset(b.mem + WP_RO + 0x1110u, 0, 8);
    memset(b.mem + WP_RO + 0xFF0u, 0, 16);
    wp_put(&b, WP_RO + 0x400u, 0x60, 16);
    memset(b.mem + WP_RO + 0x1C00u, 0, 8);
    /* the neighbour kept beside it in B: the two-sided window places it */
    wp_put(&b, WP_RO + 0x3F8u, 0x10, 8);
    k = sec != NULL ? wp_check(sec, n, &b, &a, &v) : ICO_XB_BAD;
    CHECK(k == ICO_XB_OK && v.forward == 0 && pg_xlate(&v, stack[0], 1) == b.lo + WP_RO + 0x400u,
          "the two-sided window found: it wins: %d %u %s", k, v.forward, v.why);
    ico_xb_verdict_free(&v);
    memset(b.mem + WP_RO + 0x3F8u, 0, 8);
    free(sec);
    /* one repeated byte from the word on (eight 0x07 after the 8-byte
       constant), found once here: refused all the same */
    wp_put(&a, WP_RO + 0x17F8u, 0x30, 8);
    memset(a.mem + WP_RO + 0x1800u, 0x07, 8);
    wp_put(&b, WP_RO + 0x1A00u, 0x30, 8);
    b.mem[WP_RO + 0x1A08u] = 0x55;            /* B: the window is missing */
    memset(b.mem + WP_RO + 0x1B00u, 0x07, 8); /* and eight 0x07 lie here once */
    stack[0] = a.lo + WP_RO + 0x1800u;        /* 0x9800: eight 0x07 after the constant */
    sec = wp_save(&a, stack, 1, NULL, 0, &n);
    k = sec != NULL ? wp_check(sec, n, &b, &a, &v) : ICO_XB_BAD;
    CHECK(k == ICO_XB_DATA && v.forward == 0 && strstr(v.why, "is missing here") != NULL &&
              strstr(v.why, "lie here") == NULL,
          "one repeated byte from the word on: refused: %d %s", k, v.why);
    ico_xb_verdict_free(&v);
    free(sec);
    /* the word a page word as well (f_w, a function with a live frame on
       fiber 1, makes its page by ADRP) and an ordinary address in the arena:
       the bytes never place it, refused; as a page word alone, the page
       rule translates it by f_w's ADRP here */
    wp_adrp(&a, WP_RO + 0x1000u);
    wp_adrp(&b, WP_RO + 0x1000u);
    stack[0] = a.lo + WP_RO + 0x1000u;
    stack[1] = a.lo + a.f_b + 0x84; /* a return address in f_w */
    arena[0] = a.lo + WP_RO + 0x1000u;
    sec = wp_save2(&a, stack, 2, arena, 1, &n);
    k = sec != NULL ? wp_check(sec, n, &b, &a, &v) : ICO_XB_BAD;
    CHECK(k == ICO_XB_DATA && v.forward == 0 && strstr(v.why, "is missing here") != NULL &&
              strstr(v.why, "a page word too, which its bytes never place") != NULL,
          "a page word that is an ordinary address too: the bytes do not place it: %d %s", k,
          v.why);
    ico_xb_verdict_free(&v);
    free(sec);
    sec = wp_save2(&a, stack, 2, NULL, 0, &n);
    k = sec != NULL ? wp_check(sec, n, &b, &a, &v) : ICO_XB_BAD;
    CHECK(k == ICO_XB_OK && v.forward == 0 && v.pages == 1 &&
              pg_xlate(&v, stack[0], 1) == b.lo + WP_RO + 0x1000u,
          "a page word alone: its ADRP here decides: %d %u %s", k, v.pages, v.why);
    ico_xb_verdict_free(&v);
    free(sec);
    /* a word 8 bytes into a 32-byte object that moved whole, and two words
       that block (the 8-byte constant at 0x8ff8's end, missing both ways;
       the repeated-byte one): both named */
    wp_put(&a, WP_RO + 0x800u, 0xA0, 32);
    wp_put(&b, WP_RO + 0xC00u, 0xA0, 32);
    arena[0] = a.lo + WP_RO + 0x808u;
    sec = wp_save2(&a, stack, 0, arena, 1, &n);
    k = sec != NULL ? wp_check(sec, n, &b, &a, &v) : ICO_XB_BAD;
    CHECK(k == ICO_XB_OK && pg_xlate(&v, arena[0], 0) == b.lo + WP_RO + 0xC08u,
          "a word inside an object that moved whole: translated: %d %s", k, v.why);
    ico_xb_verdict_free(&v);
    free(sec);
    memset(b.mem + WP_RO + 0x1A00u, 0, 9);
    arena[0] = a.lo + WP_RO + 0x1800u;
    arena[1] = a.lo + WP_RO + 0x804u;
    memset(b.mem + WP_RO + 0xC00u, 0, 32);
    sec = wp_save2(&a, stack, 0, arena, 2, &n);
    k = sec != NULL ? wp_check(sec, n, &b, &a, &v) : ICO_XB_BAD;
    CHECK(k == ICO_XB_DATA && v.blocked == 2 && strstr(v.more, "is missing here") != NULL,
          "two words that block: both named: %d %u %s / %s", k, v.blocked, v.why, v.more);
    ico_xb_verdict_free(&v);
    free(sec);
    printf("state_name: a read-only word placed by its forward bytes, the refusals and the page "
           "rule\n");
    pg_free(&a);
    pg_free(&b);
}

/* --- two ADRPs of one page there, two pages here ------------------------------------ */

/* f_p at f_b + 0x100: two ADRPs of the bss's first page (0x100 and 0xe00
   into it; in B, whose bss lies 0x400 on, two pages) and a call (its
   return address the thread's).  kind 0: the first's page dies in place
   (an ADD of its offset), the second, x25, lives across the call;
   1: both live (the first stored to the stack too); 2: both die in place */
static void pp_code(Pg *g, int kind)
{
    const uint64_t f = g->f_b + 0x100, t1 = g->bss + 0x100, t2 = g->bss + 0xE00;
    const uint64_t at = g->lo + f;
    uint32_t w[8];
    int n = 0, i;

    w[n++] = adrp(at, g->lo + t1, 1);
    w[n++] = kind == 1 ? 0xF90007E1u                                  /* str x1, [sp, #8] */
                       : 0x91000021u | (uint32_t)(t1 & 0xFFFu) << 10; /* add x1, x1, #lo */
    w[n++] = adrp(at + 8, g->lo + t2, kind == 2 ? 2 : 25);
    w[n++] = kind == 2 ? 0x91000042u | (uint32_t)(t2 & 0xFFFu) << 10 /* add x2, x2, #lo */
                       : 0xD503201Fu;                                /* nop */
    w[n] = 0x94000000u | (uint32_t)(((int64_t)0x1800 - (int64_t)(f + 4u * (uint64_t)n)) / 4 &
                                    0x3FFFFFF); /* bl ico_diag_init */
    n++;
    w[n++] = kind == 2
                 ? 0xD503201Fu
                 : 0xB9400328u | (uint32_t)((t2 & 0xFFFu) / 4u) << 10; /* ldr w8, [x25, #lo] */
    w[n++] = 0xD65F03C0u;
    for (i = 0; i < n; i++) {
        put32le(g->mem + f + 4u * (uint64_t)i, w[i]);
    }
}

/* a legacy table that judges f_p's two ADRPs (state_legacy.h carry.z): bit 0
   the first's, bit 1 the second's */
typedef struct PpTab {
    IcoLegacyTable lt;
    uint64_t hash[3];
    uint8_t bits[1];
    uint32_t at[1];
    uint16_t n[1];
} PpTab;

static void pp_table(PpTab *t, const Pg *a, unsigned bits)
{
    memset(t, 0, sizeof *t);
    t->hash[0] = a->f_b + 0x100; /* f_p's offset from A's image start */
    t->bits[0] = (uint8_t)bits;
    t->n[0] = 2;
    t->lt.hash = t->hash;
    t->lt.n_hash = 1;
    t->lt.carry = t->bits;
    t->lt.carry_at = t->at;
    t->lt.carry_n = t->n;
}

static int pp_check(const void *sec, size_t n, const Pg *b, const Pg *a, const PpTab *t,
                    IcoXbVerdict *v)
{
    IcoXbNow now;

    memset(&now, 0, sizeof now);
    now.tab = b->tab;
    pg_image(b, &now.image);
    now.game_lo[1] = b->lo + b->bss;
    now.game_hi[1] = now.game_lo[1] + PG_BSS_N;
    now.old_game_lo[1] = a->lo + a->bss;
    now.old_game_hi[1] = now.old_game_lo[1] + PG_BSS_N;
    now.old_image_lo = a->lo;
    now.carry_lt = t != NULL ? &t->lt : NULL;
    now.android = 1; /* an Android state (the synthetic arm64 builds) */
    return ico_xb_check(sec, n, &now, v);
}

/* the producers of a page word (code_hash.h ico_code_a64_page_carried): a
   two-ADRP function f_p whose ADRPs make one page in A and two in B, its
   thread paused in its call.  The save records only the ADRPs whose page a
   paused thread can hold, judged on A's own words: the first's page an ADD
   consumes (not recorded) and x25 kept across the call: the page by x25's
   ADRP here, nothing to resolve; both held (the first stored too): refused
   (the saving build found both held); neither held: no producer, the word
   an ordinary address of the bss.  A record of an earlier build (no
   ICO_XB_CARRIED) whose producers split here goes by its version's table's
   verdicts on its own words, never this build's: the first judged dead
   there (though B stores it), taken from x25's; both held: refused; no
   table: refused.  And more than 16 producers: every one counts (the 17th
   making another page refuses) */
static void test_page_split(void)
{
    static const char ea[] = "0000000000001200 T f_p\n";
    static const char eb[] = "0000000000001400 T f_p\n";
    Pg a, b;
    IcoXbVerdict v;
    uint64_t regs[2];
    uint8_t *sec;
    size_t n = 0;
    IcoXbStats st;
    PpTab tab;
    int k, kind;

    for (kind = 0; kind < 3; kind++) {
        s_pg_extra = ea;
        k = pg_make(&a, 0x1000, 0x1100, PG_BSS, 0x13000);
        s_pg_extra = eb;
        if (k != 0 || pg_make(&b, 0x1200, 0x1300, PG_BSS + 0x400, 0x14000) != 0) {
            s_pg_extra = NULL;
            pg_free(&a);
            pg_free(&b);
            return;
        }
        s_pg_extra = NULL;
        pp_code(&a, kind);
        pp_code(&b, kind);
        regs[0] = a.lo + a.f_b + 0x100 + 20; /* the return address after f_p's call */
        regs[1] = a.lo + PG_BSS;             /* the page both ADRPs make in A */
        sec = (uint8_t *)pg_save(&a, regs, 2, NULL, 0, NULL, 0, &n, &st);
        CHECK(sec != NULL &&
                  st.producers == (kind == 0   ? 1u
                                   : kind == 1 ? 2u
                                               : 0u) &&
                  (sec[8] & ICO_XB_CARRIED) != 0,
              "kind %d: the producers a paused thread can hold (%u of 2), flagged", kind,
              st.producers);
        k = sec != NULL ? pg_check(sec, n, &b, &a, &v) : ICO_XB_BAD;
        if (kind == 0) {
            CHECK(k == ICO_XB_OK && v.page_resolved == 0 &&
                      pg_xlate(&v, regs[1], 1) == b.lo + PG_BSS + 0x1000u,
                  "the first's page consumed in place: x25's ADRP alone made it: %d %s", k, v.why);
        } else if (kind == 1) {
            CHECK(k == ICO_XB_DATA && v.page_resolved == 0 &&
                      strstr(v.why, "2 ADRPs (f_p+0x0, f_p+0x8) make: here they make two pages") !=
                          NULL &&
                      strstr(v.why, "the saving build found each of them can be held") != NULL,
                  "both held: refused: %d %s", k, v.why);
            ico_xb_verdict_free(&v);
            /* as an earlier build's record: its table's verdicts decide */
            sec[8] &= (uint8_t)~ICO_XB_CARRIED;
            pp_table(&tab, &a, 2u); /* the first dead there, x25's held */
            k = pp_check(sec, n, &b, &a, &tab, &v);
            CHECK(k == ICO_XB_OK && v.page_resolved == 1 && v.pres[0].n_prod == 2 &&
                      v.pres[0].n_live == 1 && v.pres[0].n_dead == 1 &&
                      strcmp(v.pres[0].by, "f_p+0x8") == 0 &&
                      pg_xlate(&v, regs[1], 1) == b.lo + PG_BSS + 0x1000u,
                  "an earlier record: by its table, x25's ADRP (this build's store of the first "
                  "never judged): %d %u %s",
                  k, v.page_resolved, v.why);
            ico_xb_verdict_free(&v);
            pp_table(&tab, &a, 3u);
            k = pp_check(sec, n, &b, &a, &tab, &v);
            CHECK(k == ICO_XB_DATA &&
                      strstr(v.why, "2 of them can be held by a paused thread") != NULL,
                  "an earlier record, both held by its table: refused: %d %s", k, v.why);
            ico_xb_verdict_free(&v);
            k = pp_check(sec, n, &b, &a, NULL, &v);
            CHECK(k == ICO_XB_DATA && strstr(v.why, "no legacy table here says") != NULL,
                  "an earlier record, no table: refused: %d %s", k, v.why);
        } else {
            CHECK(k == ICO_XB_OK && pg_xlate(&v, regs[1], 1) == b.lo + PG_BSS + 0x400u,
                  "no producer a paused thread can hold: an ordinary address of the bss: %d %s", k,
                  v.why);
        }
        ico_xb_verdict_free(&v);
        free(sec);
        pg_free(&a);
        pg_free(&b);
    }
    /* 17 producers: f_q's ADRPs of the bss's first page into x19-x28 and
       x0-x6, all held at its call; the 17th 0xe00 into it (in B the next
       page) */
    {
        static const char qa[] = "0000000000001200 T f_q\n";
        static const char qb[] = "0000000000001400 T f_q\n";
        int i;

        s_pg_extra = qa;
        k = pg_make(&a, 0x1000, 0x1100, PG_BSS, 0x13000);
        s_pg_extra = qb;
        if (k != 0 || pg_make(&b, 0x1200, 0x1300, PG_BSS + 0x400, 0x14000) != 0) {
            s_pg_extra = NULL;
            pg_free(&a);
            pg_free(&b);
            return;
        }
        s_pg_extra = NULL;
        for (i = 0; i < 2; i++) {
            Pg *g = i == 0 ? &a : &b;
            const uint64_t f = g->f_b + 0x100;
            int j;

            for (j = 0; j < 17; j++) {
                const uint64_t tg = g->bss + (j == 16 ? 0xE00u : 0x100u);

                put32le(g->mem + f + 4u * (uint64_t)j,
                        adrp(g->lo + f + 4u * (uint64_t)j, g->lo + tg,
                             j < 10 ? 19u + (unsigned)j : (unsigned)j - 10u));
            }
            for (j = 17; j < 20; j++) {
                put32le(g->mem + f + 4u * (uint64_t)j, 0xD503201Fu); /* nop */
            }
            put32le(g->mem + f + 80,
                    0x94000000u |
                        (uint32_t)(((int64_t)0x1800 - (int64_t)(f + 80)) / 4 & 0x3FFFFFF));
            put32le(g->mem + f + 84, 0xD65F03C0u);
        }
        regs[0] = a.lo + a.f_b + 0x100 + 84;
        regs[1] = a.lo + PG_BSS;
        sec = (uint8_t *)pg_save(&a, regs, 2, NULL, 0, NULL, 0, &n, &st);
        k = sec != NULL ? pg_check(sec, n, &b, &a, &v) : ICO_XB_BAD;
        CHECK(sec != NULL && st.producers == 17 && k == ICO_XB_DATA &&
                  strstr(v.why, "17 ADRPs (f_q+0x0, f_q+0x4,") != NULL &&
                  strstr(v.why, "...) make: here they make two pages") != NULL,
              "17 producers, the 17th another page here: every one counts, refused: %u %d %s",
              st.producers, k, v.why);
        ico_xb_verdict_free(&v);
        free(sec);
        pg_free(&a);
        pg_free(&b);
    }
    printf("state_name: a page two ADRPs made, two pages here: by the saving build's verdicts\n");
}

/* one page word on two fibers: fiber 1 holds the page f_s's ADRP of s_big
   + 0x180 makes, fiber 2 the same value as an ordinary address into s_big
   (no producer there): each fiber's word read as it holds it, the second
   by s_big's name (it once had no name: the first fiber's producer kept
   the word from the ordinary rules, and fiber 2's kept the old address) */
static void test_pages_plain(void)
{
    Pg a, b;
    IcoXbStats st;
    IcoXbVerdict v;
    uint64_t r1[2], r2[1];
    void *sec = NULL;
    size_t n = 0;
    int k;

    s_pg_big = 0x15F00;
    if (pg_make(&a, 0x1000, 0x1100, PG_BSS, 0x13000) != 0) {
        pg_free(&a);
        s_pg_big = 0;
        return;
    }
    r1[0] = a.lo + a.f_b + 0x44; /* a return address in f_s */
    r1[1] = a.lo + 0x16000;      /* s_big + 0x100: the page f_s's ADRP makes */
    r2[0] = a.lo + 0x16000;      /* the same value on fiber 2, no producer there */
    sec = pg_save2(&a, r1, 2, NULL, 0, r2, 1, NULL, 0, &n, &st);
    CHECK(sec != NULL && st.pages == 1 && st.producers == 1 && st.left == 0,
          "one page word, named by its producer and by s_big (%u, %u; %u unnamed)", st.pages,
          st.producers, st.left);
    /* B: s_big 0x40 further: its page start stays 0x16000, the address
       0x16000 of A becomes 0x16040 */
    s_pg_big = 0x15F40;
    if (pg_make(&b, 0x1200, 0x1300, PG_BSS + 0x400, 0x14000) == 0 && sec != NULL) {
        k = pg_check(sec, n, &b, &a, &v);
        CHECK(k == ICO_XB_OK && v.pages == 1, "B loads it: %d %s", k, v.why);
        if (k == ICO_XB_OK) {
            CHECK(pg_xlate(&v, r1[1], 1) == b.lo + 0x16000, "fiber 1: the page of s_big + 0x180");
            CHECK(pg_xlate(&v, r2[0], 2) == b.lo + 0x16040,
                  "fiber 2: the address in s_big (0x%llx)",
                  (unsigned long long)(pg_xlate(&v, r2[0], 2) - b.lo));
        }
        ico_xb_verdict_free(&v);
    }
    pg_free(&b);
    free(sec);
    pg_free(&a);
    s_pg_big = 0;
}

/* --- page words by where they are held (state_xbuild.h, state_frames.h) ------- */

/* A bird thread's chain, reduced: f_en (minicoro's _mco_main: blr x8),
   f_wp (the bird: ADRPs of the bss's first page into x25 and x26 at its
   entry, kept across its call), f_mid (touches neither: x25 and x26 pass
   through it), f_y0 (frame 0: saves x25, loads its own, calls the switch).
   In A both ADRPs make one page; in B (the bss 0x400 later) two.  The
   fiber's saved bytes lie in s_pf: its control page (the switch's
   registers at 0x40) and its stack. */
#define PF_Y 0x2000u
#define PF_M 0x2100u
#define PF_W 0x2200u
#define PF_E 0x2300u
#define PF_REGS 0x40u
#define PF_STACK 0x200u
#define PF_BYTES 0x800u

static uint64_t s_pf[PF_BYTES / 8];
#define ICO_XB_FIBER_LR 13 /* the switch's saved return address (lr): minicoro's _mco_ctxbuf */

enum {
    PF_MAIN,
    PF_NOFIB,
    PF_LOAD,
    PF_READ,
    PF_D8,
    PF_START,
    PF_TWO,
    PF_W32,
    PF_ARG,        /* f_mid passes the page to f_y0 on the stack, read after the wait */
    PF_UNNAMED,    /* x26 may come from an ADRP the record names for no page */
    PF_OTHER,      /* ... from one it names only for another page of the fiber */
    PF_TWOCAND,    /* ... from two named ADRPs that make two pages here */
    PF_ORD,        /* the page is a variable's address too (a symbol starts at it) */
    PF_ORD1,       /* ... and both ADRPs make one page here, apart from that address */
    PF_NOTANDROID, /* the state is not Android's */
    PF_ARGREAD,    /* PF_ARG without f_mid's store: a stale word there f_y0 reads */
    PF_TAIL,       /* ... f_y0 tail-calls f_k after its wait, which reads it */
    PF_TAILPLT,    /* ... through a PLT entry whose GOT word holds f_k */
    PF_TAILOK,     /* ... through a PLT entry to f_ok, which reads nothing there: left */
    PF_TAILBR,     /* ... by register (br x16) */
    PF_TAILIMP,    /* ... through a PLT entry to an import outside this program */
    PF_BELOW,      /* a stale copy below frame 0's sp (no frame's): left */
    PF_ATSP,       /* frame 0 keeps a local at its sp (sub sp first): the page there, refused */
    PF_SETUPST,
    PF_SETUPCTL,
    PF_FPREAD,
    PF_BLPOP,
    PF_LATERSTALE,
    PF_FPWALK,   /* f_y0, once resumed, reads f_mid's word through its record's x29 */
    PF_FPWALK19, /* f_mid keeps its frame's address in x19; f_y0 reads through it */
    PF_X10,      /* f_y0 reads f_mid's word through x10 (sp after minicoro's switch) */
    PF_FPCTL,    /* f_y0 loads its record's x29 and reads nothing through it */
    PF_FALL,     /* f_y0 runs past its last word into f_k, which reads it */
    PF_KINDS
};

/* the kinds of PF_ARG's stack: f_mid's frame with an outgoing word f_y0 may reach */
#define PF_ARGS(k) ((k) == PF_ARG || ((k) >= PF_ARGREAD && (k) <= PF_TAILIMP) || (k) >= PF_SETUPST)
/* the kinds where f_y0 ends in a tail call after its wait */
#define PF_TAILS(k) ((k) >= PF_TAIL && (k) <= PF_TAILIMP)
/* f_wp's kinds with a second path into x26 before its call (the call at +0x1c) */
#define PF_PATH2(k)                                                                                \
    ((k) == PF_LOAD || (k) == PF_W32 || (k) == PF_UNNAMED || (k) == PF_OTHER || (k) == PF_TWOCAND)

static uint32_t pf_bl(uint64_t from, uint64_t to)
{
    return 0x94000000u | ((uint32_t)(((int64_t)to - (int64_t)from) / 4) & 0x3FFFFFFu);
}

/* the four functions into g at base (A: 0, B: 0x400) */
static void pf_code(Pg *g, uint64_t base, int kind)
{
    const uint64_t y = g->lo + PF_Y + base, m = g->lo + PF_M + base, w = g->lo + PF_W + base,
                   e = g->lo + PF_E + base;
    uint32_t c[12];
    size_t k, n;

    /* f_y0: frame 0 (without the x25 save: x25 stays in the context) */
    if (kind == PF_TWO) {
        c[0] = 0xA9BF7BFDu; /* stp x29, x30, [sp, #-0x10]! */
        c[1] = 0x910003FDu; /* mov x29, sp */
        c[2] = pf_bl(y + 8, g->lo + 0x1800);
        c[3] = 0xA8C17BFDu; /* ldp x29, x30, [sp], #0x10 */
        c[4] = 0xD65F03C0u;
        n = 5;
    } else {
        c[0] = 0xA9BE7BFDu; /* stp x29, x30, [sp, #-0x20]! */
        c[1] = 0xF9000BF9u; /* str x25, [sp, #0x10] */
        c[2] = 0x910003FDu;
        c[3] = 0xF9400019u; /* ldr x25, [x0] */
        c[4] = pf_bl(y + 16, g->lo + 0x1800);
        c[5] = kind == PF_READ ? 0xF9400FE9u  /* ldr x9, [sp, #0x18]: reads its padding */
                               : 0xF9400BF9u; /* ldr x25, [sp, #0x10] */
        c[6] = 0xA8C27BFDu;                   /* ldp x29, x30, [sp], #0x20 */
        c[7] = 0xD65F03C0u;
        n = 8;
        if (kind == PF_ATSP) {
            /* the frame record at the top, a local at [sp] (the word exactly
               at frame 0's sp is its frame's, not below it) */
            c[0] = 0xD100C3FFu; /* sub sp, sp, #0x30 */
            c[1] = 0xA9027BFDu; /* stp x29, x30, [sp, #0x20] */
            c[2] = 0xF9000BF9u; /* str x25, [sp, #0x10] */
            c[3] = 0x910083FDu; /* add x29, sp, #0x20 */
            c[4] = 0xF9400019u; /* ldr x25, [x0] */
            c[5] = pf_bl(y + 20, g->lo + 0x1800);
            c[6] = 0xF9400BF9u; /* ldr x25, [sp, #0x10] */
            c[7] = 0xA9427BFDu; /* ldp x29, x30, [sp, #0x20] */
            c[8] = 0x9100C3FFu; /* add sp, sp, #0x30 */
            c[9] = 0xD65F03C0u;
            n = 10;
        }
        if (PF_TAILS(kind)) {
            /* after the wait: pop and tail-call f_k (PF_TAIL), a PLT entry at
               PF_Y + 0xD0 (in f_ok's unit, after its RET), or by register */
            const uint64_t tg = kind == PF_TAIL ? y + 0x80u : y + 0xD0u;

            c[5] = 0xF9400BF9u; /* ldr x25, [sp, #0x10] */
            c[6] = 0xA8C27BFDu; /* ldp x29, x30, [sp], #0x20 */
            c[7] = kind == PF_TAILBR
                       ? 0xD61F0200u /* br x16 */
                       : 0x14000000u | ((uint32_t)((tg - (y + 28u)) / 4u) & 0x3FFFFFFu);
            n = 8;
            /* f_k: a frame, then its first stack argument (CFA + 0) */
            put32le(g->mem + PF_Y + base + 0x80, 0xA9BF7BFDu);
            put32le(g->mem + PF_Y + base + 0x84, 0x910003FDu);
            put32le(g->mem + PF_Y + base + 0x88, 0xF9400BA9u); /* ldr x9, [x29, #0x10] */
            put32le(g->mem + PF_Y + base + 0x8C, 0xA8C17BFDu);
            put32le(g->mem + PF_Y + base + 0x90, 0xD65F03C0u);
            /* f_ok: a frame, no stack argument */
            put32le(g->mem + PF_Y + base + 0xC0, 0xA9BF7BFDu);
            put32le(g->mem + PF_Y + base + 0xC4, 0x910003FDu);
            put32le(g->mem + PF_Y + base + 0xC8, 0xA8C17BFDu);
            put32le(g->mem + PF_Y + base + 0xCC, 0xD65F03C0u);
            /* the PLT entry and its GOT word (this image's 0x9000) */
            put32le(g->mem + PF_Y + base + 0xD0, adrp(y + 0xD0u, g->lo + 0x9000u, 16));
            put32le(g->mem + PF_Y + base + 0xD4, 0xF9400211u); /* ldr x17, [x16] */
            put32le(g->mem + PF_Y + base + 0xD8, 0x91000210u); /* add x16, x16, #0 */
            put32le(g->mem + PF_Y + base + 0xDC, 0xD61F0220u); /* br x17 */
            put64le(g->mem + 0x9000, kind == PF_TAILIMP  ? 0x1234u
                                     : kind == PF_TAILOK ? g->lo + PF_Y + base + 0xC0u
                                                         : g->lo + PF_Y + base + 0x80u);
        }
        if (kind >= PF_SETUPST) {
            put32le(g->mem + PF_Y + base + 0x80, 0xA9BF7BFDu);
            put32le(g->mem + PF_Y + base + 0x84, 0x910003FDu);
            put32le(g->mem + PF_Y + base + 0x88, 0xF9400BA9u); /* ldr x9, [x29, #0x10] */
            put32le(g->mem + PF_Y + base + 0x8C, 0xA8C17BFDu);
            put32le(g->mem + PF_Y + base + 0x90, 0xD65F03C0u);
        }
        if (kind == PF_FPREAD) {
            c[5] = 0xF9400BF9u; /* ldr x25, [sp, #0x10] */
            c[6] = 0xA8C27BFDu; /* ldp x29, x30, [sp], #0x20: x29 is f_mid's again */
            c[7] = 0xF85F03A9u; /* ldur x9, [x29, #-0x10]: f_mid's sp word */
            c[8] = 0xD65F03C0u;
            n = 9;
        }
        if (kind == PF_BLPOP) {
            c[5] = 0xF9400BF9u;
            c[6] = 0xA8C27BFDu;              /* the frame popped: sp at its CFA */
            c[7] = pf_bl(y + 28, y + 0x80u); /* bl f_k: its CFA is f_y0's */
            c[8] = 0xD4200020u;              /* brk #1 */
            n = 9;
        }
        if (kind == PF_FPWALK || kind == PF_FPCTL) {
            c[5] = 0xF94003A9u;                    /* ldr x9, [x29]: the record's x29, f_mid's fp */
            c[6] = kind == PF_FPCTL ? 0xD503201Fu  /* nop: nothing read through it */
                                    : 0xF85F012Au; /* ldur x10, [x9, #-0x10]: f_mid's sp word */
            c[7] = 0xF9400BF9u;                    /* ldr x25, [sp, #0x10] */
            c[8] = 0xA8C27BFDu;                    /* ldp x29, x30, [sp], #0x20 */
            c[9] = 0xD65F03C0u;
            n = 10;
        }
        if (kind == PF_FALL) {
            c[5] = 0xF9400BF9u; /* ldr x25, [sp, #0x10] */
            c[6] = 0xA8C27BFDu; /* ldp x29, x30, [sp], #0x20: no RET, padding up to f_k */
            n = 7;
        }
        if (kind == PF_FPWALK19 || kind == PF_X10) {
            c[5] = kind == PF_X10
                       ? 0xF9401149u  /* ldr x9, [x10, #0x20]: sp_y + 0x20, f_mid's word */
                       : 0xF940026Au; /* ldr x10, [x19]: f_mid's sp word */
            c[6] = 0xF9400BF9u;
            c[7] = 0xA8C27BFDu;
            c[8] = 0xD65F03C0u;
            n = 9;
        }
        if (kind == PF_ARG || kind == PF_ARGREAD) {
            c[5] = 0xF94013A9u; /* ldr x9, [x29, #0x20]: its stack argument, after the wait */
            c[6] = 0xF9400BF9u; /* ldr x25, [sp, #0x10] */
            c[7] = 0xA8C27BFDu;
            c[8] = 0xD65F03C0u;
            n = 9;
        }
    }
    for (k = 0; k < n; k++) {
        put32le(g->mem + PF_Y + base + 4 * k, c[k]);
    }
    /* f_mid */
    c[0] = 0xA9BF7BFDu;
    c[1] = 0x910003FDu;
    c[2] = pf_bl(m + 8, y);
    c[3] = 0xA8C17BFDu;
    c[4] = 0xD65F03C0u;
    n = 5;
    if (PF_ARGS(kind)) {
        c[0] = 0xD10083FFu;                  /* sub sp, sp, #0x20 */
        c[1] = 0xA9017BFDu;                  /* stp x29, x30, [sp, #0x10] */
        c[2] = 0x910043FDu;                  /* add x29, sp, #0x10 */
        c[3] = 0xAA1A03E8u;                  /* mov x8, x26 */
        c[4] = kind == PF_ARG ? 0xF90003E8u  /* str x8, [sp]: the callee's stack argument */
                              : 0xD503201Fu; /* nop: the word there is a stale one */
        c[5] = pf_bl(m + 20, y);
        c[6] = 0xA9417BFDu; /* ldp x29, x30, [sp, #0x10] */
        c[7] = 0x910083FFu; /* add sp, sp, #0x20 */
        c[8] = 0xD65F03C0u;
        n = 9;
    }
    if (kind == PF_FPWALK19) {
        c[0] = 0xD10083FFu;      /* sub sp, sp, #0x20 */
        c[1] = 0xA9017BFDu;      /* stp x29, x30, [sp, #0x10] */
        c[2] = 0xF90007F3u;      /* str x19, [sp, #8] */
        c[3] = 0x910043FDu;      /* add x29, sp, #0x10 */
        c[4] = 0x910003F3u;      /* mov x19, sp: its frame's address, kept across the call */
        c[5] = pf_bl(m + 20, y); /* the paused call */
        c[6] = 0xF94007F3u;      /* ldr x19, [sp, #8] */
        c[7] = 0xA9417BFDu;
        c[8] = 0x910083FFu;
        c[9] = 0xD65F03C0u;
        n = 10;
    }
    if (kind == PF_SETUPST || kind == PF_SETUPCTL || kind == PF_LATERSTALE) {
        c[0] = 0xA9BF7BFDu; /* stp x29, x30, [sp, #-0x10]! */
        c[1] = 0x910003FDu; /* mov x29, sp */
        c[2] = 0xAA1A03E8u; /* mov x8, x26 */
        if (kind == PF_SETUPST) {
            c[3] = 0xF81F0FE8u; /* str x8, [sp, #-0x10]!: the sp move and the store in one */
            c[4] = 0xD503201Fu;
        } else {
            c[3] = 0xD10043FFu;                                       /* sub sp, sp, #0x10 */
            c[4] = kind == PF_LATERSTALE ? 0xD503201Fu : 0xF90003E8u; /* str x8, [sp] (or none) */
        }
        c[5] = pf_bl(m + 20, y);         /* the paused call */
        c[6] = pf_bl(m + 24, y + 0x80u); /* bl f_k: reads its first stack argument */
        c[7] = 0x910043FFu;              /* add sp, sp, #0x10 */
        c[8] = 0xA8C17BFDu;              /* ldp x29, x30, [sp], #0x10 */
        c[9] = 0xD65F03C0u;
        n = 10;
    }
    for (k = 0; k < n; k++) {
        put32le(g->mem + PF_M + base + 4 * k, c[k]);
    }
    /* f_wp: x25 of bss + 0x100, x26 of bss + 0xE00 (in B the next page) */
    c[0] = 0xA9BE7BFDu;
    c[1] = 0xA90167FAu; /* stp x26, x25, [sp, #0x10] */
    c[2] = 0x910003FDu;
    c[3] = adrp(w + 12, g->lo + g->bss + 0x100u, 25);
    c[4] = adrp(w + 16, g->lo + g->bss + (kind == PF_ORD1 ? 0x200u : 0xE00u), 26);
    n = 5;
    if (PF_PATH2(kind)) {
        c[n++] = 0xB4000040u;                /* cbz x0, +8 */
        c[n] = kind == PF_LOAD ? 0xF940003Au /* ldr x26, [x1]: a 64-bit load on one path */
               : kind == PF_W32
                   ? 0x528000BAu /* mov w26, #5: a 32-bit write on one path */
                   : adrp(w + 4 * n, g->lo + g->bss + (kind == PF_TWOCAND ? 0x100u : 0x1D00u), 26);
        n++;
    }
    c[n] = pf_bl(w + 4 * n, m);
    n++;
    c[n++] = 0xA94167FAu; /* ldp x26, x25, [sp, #0x10] */
    c[n++] = 0xA8C27BFDu;
    c[n++] = 0xD65F03C0u;
    for (k = 0; k < n; k++) {
        put32le(g->mem + PF_W + base + 4 * k, c[k]);
    }
    /* f_en */
    c[0] = 0xA9BF7BFDu;
    c[1] = 0x910003FDu;
    c[2] = 0xD63F0100u; /* blr x8 */
    c[3] = 0xA8C17BFDu;
    c[4] = 0xD65F03C0u;
    for (k = 0; k < 5; k++) {
        put32le(g->mem + PF_E + base + 4 * k, c[k]);
    }
    (void)e;
}

static void pf_put(uint64_t at, uint64_t v)
{
    memcpy((unsigned char *)s_pf + (size_t)(at - (uint64_t)(uintptr_t)s_pf), &v, 8);
}

/* the fiber as A paused it (p: the page word); *sp_y and *sp_w its frame 0's
   and f_wp's stack pointers */
static void pf_fiber(const Pg *a, int kind, uint64_t p, uint64_t *sp_y, uint64_t *sp_w)
{
    const uint64_t base = (uint64_t)(uintptr_t)s_pf, hi = base + PF_BYTES;
    const uint64_t sp_e = hi - 0x10, spw = sp_e - 0x20,
                   sp_m = spw - (PF_ARGS(kind) ? 0x20u : 0x10u);
    const uint64_t spy = sp_m - (kind == PF_TWO ? 0x10u : kind == PF_ATSP ? 0x30u : 0x20u);
    /* frame 0's record (PF_ATSP: at the top of its frame) */
    const uint64_t rec_y = kind == PF_ATSP ? spy + 0x20u : spy;
    uint64_t *r = s_pf + PF_REGS / 8;

    memset(s_pf, 0, sizeof s_pf);
    pf_put(sp_e, 0);
    pf_put(sp_e + 8, 0xDEADDEADDEADDEADull);
    pf_put(spw, sp_e);
    pf_put(spw + 8, a->lo + PF_E + 12);
    if (PF_ARGS(kind)) {
        pf_put(sp_m + 0x10, spw);
        pf_put(sp_m + 0x18, a->lo + PF_W + 0x18u);
        pf_put(sp_m, p); /* f_mid's outgoing stack argument: f_y0 reads it after its wait */
        pf_put(spy, sp_m + 0x10);
        pf_put(spy + 8, a->lo + PF_M + 0x18);
    } else {
        pf_put(sp_m, spw);
        pf_put(sp_m + 8, a->lo + PF_W + (PF_PATH2(kind) ? 0x20u : 0x18u));
        pf_put(rec_y, sp_m);
        pf_put(rec_y + 8, a->lo + PF_M + 12);
    }
    if (kind == PF_TWO) {
        r[25 - 19] = p;
        r[ICO_XB_FIBER_LR] = a->lo + PF_Y + 12;
    } else {
        pf_put(spy + 16, p); /* f_y0's save slot of x25: f_mid's, f_wp's */
        /* f_y0's padding: a stale copy (PF_OTHER: the other page, which
           f_wp's second ADRP makes) */
        if (!PF_ARGS(kind)) {
            /* (not with f_mid's stack word: that word's own judgement is the
               case, frame 0's padding would refuse first) */
            if (kind == PF_READ || kind == PF_OTHER) {
                pf_put(spy + 24, kind == PF_OTHER ? p + 0x1000u : p);
            }
        }
        r[25 - 19] = 0x1234; /* f_y0's own x25 */
        r[ICO_XB_FIBER_LR] = a->lo + PF_Y + (kind == PF_ATSP ? 24 : 20);
    }
    if (kind == PF_BELOW) {
        pf_put(spy - 8, p); /* below the paused sp: no frame's */
    }
    if (kind == PF_ATSP) {
        pf_put(spy, p); /* exactly at the paused sp: frame 0's local */
    }
    if (kind == PF_D8) {
        r[14] = p; /* d8 */
    }
    if (kind == PF_START) {
        pf_put(spw + 24, p); /* f_wp's save slot of x25: f_en's (minicoro's start) */
    }
    r[26 - 19] = p;
    r[10] = rec_y;              /* x29 */
    r[11] = r[ICO_XB_FIBER_LR]; /* x30 */
    r[12] = spy;                /* sp */
    *sp_y = spy;
    *sp_w = spw;
}

static void *pf_save(const Pg *a, size_t *n, IcoXbStats *st)
{
    const uint64_t base = (uint64_t)(uintptr_t)s_pf;
    IcoXbProc p;
    IcoXbRefs *r;
    void *sec = NULL;

    memset(&p, 0, sizeof p);
    p.tab = a->tab;
    pg_image(a, &p.image);
    p.game_lo[1] = a->lo + a->bss;
    p.game_hi[1] = p.game_lo[1] + PG_BSS_N;
    p.any_address = 1;
    p.judge_lo = 0x0000007400000000ull;
    *n = 0;
    memset(st, 0, sizeof *st);
    r = ico_xb_begin(&p);
    if (r == NULL) {
        return NULL;
    }
    ico_xb_frames(r, 1);
    ico_xb_where(r, "fiber slot 0's control page");
    ico_xb_scan(r, s_pf, PF_STACK, base, 1);
    ico_xb_where(r, "fiber slot 0's stack");
    ico_xb_scan(r, (const unsigned char *)s_pf + PF_STACK, PF_BYTES - PF_STACK, base + PF_STACK, 1);
    ico_xb_frames(r, 0);
    CHECK(ico_xb_finish(r, &sec, n, st) == 0, "ico_xb_finish");
    return sec;
}

static int pf_check(const void *sec, size_t n, const Pg *b, const Pg *a, int fibers, int android,
                    IcoXbVerdict *v)
{
    IcoXbNow now;
    IcoXbFiber f;

    memset(&now, 0, sizeof now);
    now.tab = b->tab;
    pg_image(b, &now.image);
    now.game_lo[1] = b->lo + b->bss;
    now.game_hi[1] = now.game_lo[1] + PG_BSS_N;
    now.old_game_lo[1] = a->lo + a->bss;
    now.old_game_hi[1] = now.old_game_lo[1] + PG_BSS_N;
    now.old_image_lo = 0x0000007400000000ull;
    memset(&f, 0, sizeof f);
    f.slot = 0;
    f.slot_base = (uint64_t)(uintptr_t)s_pf;
    f.ctrl = (const unsigned char *)s_pf;
    f.ctrl_bytes = PF_STACK;
    f.regs_off = PF_REGS;
    f.stack = (const unsigned char *)s_pf + PF_STACK;
    f.stack_off = PF_STACK;
    f.stack_bytes = PF_BYTES - PF_STACK;
    if (fibers) {
        now.fibers = &f;
        now.n_fibers = 1;
    }
    now.android = android;
    return ico_xb_check(sec, n, &now, v);
}

/* w as fiber `fiber` (its slot + 1) holds it, its places' values aside */
static int pf_xlate(const IcoXbVerdict *v, uint64_t w, int fiber, uint64_t *to)
{
    IcoStateXlate xl;

    memset(&xl, 0, sizeof xl);
    xl.span = v->span;
    xl.n_span = v->n_span;
    xl.point = v->point;
    xl.n_point = v->n_point;
    xl.fiber_point = (const IcoStateSpan *const *)v->fiber_point;
    xl.fiber_n_point = v->fiber_n_point;
    xl.n_fiber = v->n_fiber;
    xl.fiber_place = (const IcoStatePlace *const *)v->fiber_place;
    xl.fiber_n_place = v->fiber_n_place;
    xl.fiber_mark = (const uint64_t *const *)v->fiber_mark;
    xl.fiber_n_mark = v->fiber_n_mark;
    xl.fiber = fiber;
    return ico_state_xlate(&xl, w, to);
}

/* the save's producers in a function that branches to a part of itself
   placed elsewhere (GCC's .cold parts): f_hot's ADRP into x9, a scratch
   register, then a CBZ to f_hot.cold: the part may come back with it, so
   the ADRP counts as held; with the target named otherwise (a tail call)
   it does not (state_xbuild.c unit_has_cold) */
static void test_page_cold(void)
{
    static const char cold[] = "0000000000002800 T f_hot\n0000000000002900 t f_hot.cold\n";
    static const char tail[] = "0000000000002800 T f_hot\n0000000000002900 t f_next\n";
    int i;

    /* i 2: f_hot.cold holds an ADRP of its own (into x19, then back into
       f_hot): its page may be live at f_hot's paused call, a producer too */
    for (i = 0; i < 3; i++) {
        Pg a;
        IcoXbStats st;
        uint64_t regs[2];
        size_t n = 0;
        void *sec;

        s_pg_extra = i == 1 ? tail : cold;
        if (pg_make(&a, 0x1000, 0x1100, PG_BSS, 0x13000) != 0) {
            s_pg_extra = NULL;
            pg_free(&a);
            return;
        }
        s_pg_extra = NULL;
        put32le(a.mem + 0x2800, adrp(a.lo + 0x2800, a.lo + PG_BSS + 0x100u, 9));
        put32le(a.mem + 0x2804, 0xB4000800u); /* cbz x0, +0x100: f_hot.cold */
        put32le(a.mem + 0x2808,
                0x94000000u | ((uint32_t)(((int64_t)0x1800 - 0x2808) / 4) & 0x3FFFFFFu));
        put32le(a.mem + 0x280C, 0xD65F03C0u);
        put32le(a.mem + 0x2900, 0xD65F03C0u);
        if (i == 2) {
            put32le(a.mem + 0x2900, adrp(a.lo + 0x2900, a.lo + PG_BSS + 0x200u, 19));
            put32le(a.mem + 0x2904, 0x14000000u | ((uint32_t)((0x2808 - 0x2904) / 4) & 0x3FFFFFFu));
        }
        regs[0] = a.lo + 0x280C; /* the return address after f_hot's call */
        regs[1] = a.lo + PG_BSS;
        sec = pg_save(&a, regs, 2, NULL, 0, NULL, 0, &n, &st);
        CHECK(sec != NULL && st.producers == (i == 0   ? 1u
                                              : i == 1 ? 0u
                                                       : 2u),
              "%s: %u producers",
              i == 0   ? "a cold part: the scratch ADRP held"
              : i == 1 ? "a tail call: the scratch ADRP not held"
                       : "a cold part's own ADRP too",
              st.producers);
        free(sec);
        pg_free(&a);
    }
    printf("state_name: a function with a cold part: every register it branches out with held\n");
}

static void test_page_place(void)
{
    static const char ea[] = "0000000000002000 T f_y0\n0000000000002100 T f_mid\n"
                             "0000000000002200 T f_wp\n0000000000002300 T f_en\n";
    static const char eb[] = "0000000000002400 T f_y0\n0000000000002500 T f_mid\n"
                             "0000000000002600 T f_wp\n0000000000002700 T f_en\n";
    /* PF_ORD: a variable at the bss's first page's start (the page word is
       its address too) */
    static const char eat[] = "0000000000002000 T f_y0\n0000000000002080 T f_k\n"
                              "00000000000020c0 T f_ok\n0000000000002100 T f_mid\n"
                              "0000000000002200 T f_wp\n0000000000002300 T f_en\n";
    static const char ebt[] = "0000000000002400 T f_y0\n0000000000002480 T f_k\n"
                              "00000000000024c0 T f_ok\n0000000000002500 T f_mid\n"
                              "0000000000002600 T f_wp\n0000000000002700 T f_en\n";
    static const char eao[] = "0000000000002000 T f_y0\n0000000000002100 T f_mid\n"
                              "0000000000002200 T f_wp\n0000000000002300 T f_en\n"
                              "0000000000010000 0000000000000008 b s_pgo\n";
    static const char ebo[] = "0000000000002400 T f_y0\n0000000000002500 T f_mid\n"
                              "0000000000002600 T f_wp\n0000000000002700 T f_en\n"
                              "0000000000010400 0000000000000008 b s_pgo\n";
    const uint64_t base = (uint64_t)(uintptr_t)s_pf;
    Pg a, b;
    IcoXbVerdict v;
    IcoXbStats st;
    int kind, k;

    for (kind = 0; kind < PF_KINDS; kind++) {
        uint64_t sp_y = 0, sp_w = 0, p, to = 0, p0, p1;
        size_t n = 0;
        uint8_t *sec;

        s_pg_extra = kind == PF_ORD || kind == PF_ORD1      ? eao
                     : PF_TAILS(kind) || kind >= PF_SETUPST ? eat
                                                            : ea;
        k = pg_make(&a, 0x1000, 0x1100, PG_BSS, 0x13000);
        s_pg_extra = kind == PF_ORD || kind == PF_ORD1      ? ebo
                     : PF_TAILS(kind) || kind >= PF_SETUPST ? ebt
                                                            : eb;
        if (k != 0 || pg_make(&b, 0x1200, 0x1300, PG_BSS + 0x400, 0x14000) != 0) {
            s_pg_extra = NULL;
            pg_free(&a);
            pg_free(&b);
            return;
        }
        s_pg_extra = NULL;
        pf_code(&a, 0, kind);
        pf_code(&b, 0x400, kind);
        p = a.lo + PG_BSS;            /* the page both ADRPs make in A */
        p0 = b.lo + PG_BSS;           /* x25's ADRP here */
        p1 = b.lo + PG_BSS + 0x1000u; /* x26's */
        pf_fiber(&a, kind, p, &sp_y, &sp_w);
        sec = (uint8_t *)pf_save(&a, &n, &st);
        CHECK(sec != NULL &&
                  st.producers == (kind == PF_TWOCAND || kind == PF_OTHER ? 3u
                                   : kind == PF_UNNAMED                   ? 2u
                                                                          : 2u) &&
                  st.pages == (kind == PF_OTHER ? 2u : 1u),
              "kind %d: 2 producers of 1 page: %u %u", kind, st.producers, st.pages);
        k = sec != NULL ? pf_check(sec, n, &b, &a, kind != PF_NOFIB, kind != PF_NOTANDROID, &v)
                        : ICO_XB_BAD;
        switch (kind) {
        case PF_MAIN:
            /* the context's x26 passes through f_y0 and f_mid to f_wp's
               ADRP at +0x10; f_y0's save slot of x25 is f_mid's x25, f_wp's
               ADRP at +0xc */
            CHECK(k == ICO_XB_OK && v.page_placed == 1 && v.places == 2 && v.places_left == 0 &&
                      v.pages == 0 && v.n_fiber == 1 && v.fiber_n_place != NULL &&
                      v.fiber_n_place[0] == 2,
                  "by where it is held: %d %u %u %u %s", k, v.page_placed, v.places, v.places_left,
                  v.why);
            if (k == ICO_XB_OK && v.fiber_n_place != NULL && v.fiber_n_place[0] == 2) {
                const IcoStatePlace *pl = v.fiber_place[0];

                CHECK(pl[0].off == PF_REGS + 7u * 8u && pl[0].old == p && pl[0].now == p1,
                      "the context's x26: x26's page here");
                CHECK(pl[1].off == sp_y + 16 - base && pl[1].old == p && pl[1].now == p0,
                      "f_y0's save slot of x25: x25's page here");
                CHECK(v.fiber_n_mark[0] == 1 && v.fiber_mark[0][0] == p, "the word marked");
                CHECK(v.place_logged == 2, "its two register places logged: %u", v.place_logged);
                CHECK(strcmp(v.plres[0].where,
                             "its saved x26 (f_wp's x26, waiting in its call at +0x14)") == 0 &&
                          strcmp(v.plres[0].by, "f_wp+0x10") == 0 && v.plres[0].n_prod == 2 &&
                          v.plres[0].n_reach == 1 && v.plres[0].now == p1,
                      "the first place logged: %s, %s", v.plres[0].where, v.plres[0].by);
                CHECK(strcmp(v.plres[1].where, "x25's save slot in f_y0's frame (f_wp's x25, "
                                               "waiting in its call at +0x14)") == 0 &&
                          strcmp(v.plres[1].by, "f_wp+0xc") == 0,
                      "the second place logged: %s, %s", v.plres[1].where, v.plres[1].by);
                /* the same value at no listed place has no translation on
                   this fiber; off the fibers it is the bss's address */
                CHECK(!pf_xlate(&v, p, 1, &to), "marked on its fiber: no translation");
                CHECK(pf_xlate(&v, p, 0, &to) && to == b.lo + PG_BSS + 0x400u,
                      "off the fibers: the bss's address");
            }
            break;
        case PF_NOFIB:
            CHECK(k == ICO_XB_DATA && v.want_fibers == 1 &&
                      strstr(v.why, "the saving build found each of them can be held") != NULL,
                  "no fibers given: refused, wanting them: %d %d %s", k, v.want_fibers, v.why);
            break;
        case PF_LOAD:
            CHECK(k == ICO_XB_DATA && v.place_refused == 1 &&
                      strstr(v.plwhy[0].why, "x26 in f_wp (waiting in its call at +0x1c) comes "
                                             "from a 64-bit load at +0x18") != NULL,
                  "a 64-bit load on one path: refused: %d %s", k, v.plwhy[0].why);
            break;
        case PF_READ:
            /* frame 0's padding holds the page: no rule resolves a frame word */
            CHECK(k == ICO_XB_DATA && v.place_refused == 1 &&
                      strstr(v.plwhy[0].why, "a stale page word in a stack slot that no rule "
                                             "resolves: fiber slot 0") != NULL &&
                      strstr(v.plwhy[0].why, "CFA-0x8 of f_y0's frame (waiting in its call at "
                                             "+0x10)") != NULL,
                  "a page in a frame's padding: refused: %d %s", k, v.plwhy[0].why);
            break;
        case PF_D8:
            CHECK(k == ICO_XB_DATA &&
                      strstr(v.plwhy[0].why, "held in d8 of its saved registers") != NULL,
                  "a page in d8: refused: %d %s", k, v.plwhy[0].why);
            break;
        case PF_START:
            CHECK(k == ICO_XB_DATA &&
                      strstr(v.plwhy[0].why, "x25 reaches the fiber's start") != NULL,
                  "a page reaching minicoro's start: refused: %d %s", k, v.plwhy[0].why);
            break;
        case PF_W32:
            /* a 32-bit write of x26 on one path is passed over only for a
               word above 4 GB (an image below it is pinned outside the
               tests: ICO_XB_LOW_IMAGE); this heap image may lie either side */
            printf(
                "state_name: the synthetic image's page 0x%llx lies %s 4 GB: the 32-bit write %s\n",
                (unsigned long long)p, (p >> 32) == 0 ? "below" : "above",
                (p >> 32) == 0 ? "refuses" : "is passed over");
            if ((p >> 32) == 0) {
                CHECK(k == ICO_XB_DATA &&
                          strstr(v.plwhy[0].why, "x26 in f_wp (waiting in its call at +0x1c) is "
                                                 "written as 32 bits on a path, and the word lies "
                                                 "below 4 GB") != NULL,
                      "a 32-bit write, the word below 4 GB: refused: %d %s", k, v.plwhy[0].why);
            } else {
                CHECK(k == ICO_XB_OK && v.page_placed == 1 && v.places == 2 &&
                          v.fiber_place[0][0].now == p1,
                      "a 32-bit write passed over above 4 GB: %d %s", k, v.why);
            }
            break;
        case PF_ARG:
        case PF_ARGREAD:
        case PF_TAIL:
        case PF_TAILPLT:
        case PF_TAILOK:
        case PF_TAILBR:
        case PF_TAILIMP:
        case PF_SETUPCTL:
        case PF_LATERSTALE:
        case PF_FPWALK:
        case PF_FPWALK19:
        case PF_X10:
        case PF_FPCTL:
        case PF_FALL:
            /* f_mid's outgoing word holds the page (stored there, or stale):
               a frame word, refused whatever reads it (the review counter-
               examples: a callee's stack argument, a tail callee, a later
               call, the record's x29 walked, x19 or x10 holding the frame's
               address, a fall past the last word; and the shapes where
               nothing reads it) */
            CHECK(k == ICO_XB_DATA && v.place_refused == 1 &&
                      strstr(v.plwhy[0].why, "a stale page word in a stack slot that no rule "
                                             "resolves: fiber slot 0") != NULL &&
                      strstr(v.plwhy[0].why, "CFA-0x20 of f_mid's frame (waiting in its call at "
                                             "+0x14)") != NULL,
                  "kind %d: f_mid's outgoing word: refused: %d %s", kind, k, v.plwhy[0].why);
            break;
        case PF_BELOW:
            /* the one word left without a place: below frame 0's sp */
            CHECK(k == ICO_XB_OK && v.page_placed == 1 && v.places == 3 && v.places_left == 1 &&
                      v.fiber_n_place != NULL && v.fiber_n_place[0] == 3 &&
                      v.fiber_place[0][1].off == sp_y - 8 - base && v.fiber_place[0][1].now == p,
                  "a copy below frame 0's sp: left: %d %u %u %s", k, v.places, v.places_left,
                  v.why);
            break;
        case PF_ATSP:
            /* REVIEW-last L1: the word at frame 0's sp is the frame's own
               (its local at CFA-0x30), not below it: refused, never left (a
               `<=` at the split would leave it) */
            CHECK(k == ICO_XB_DATA && v.place_refused == 1 && v.places_left == 0 &&
                      strstr(v.plwhy[0].why, "a stale page word in a stack slot that no rule "
                                             "resolves: fiber slot 0") != NULL &&
                      strstr(v.plwhy[0].why, "CFA-0x30 of f_y0's frame (waiting in its call at "
                                             "+0x14)") != NULL,
                  "a page at frame 0's sp: refused: %d %u %s", k, v.places_left, v.plwhy[0].why);
            break;
        case PF_SETUPST:
            /* REVIEW-fixes H1: a setup word that stores the page with the sp
               move: f_mid is not followed */
            CHECK(k == ICO_XB_DATA &&
                      strstr(v.plwhy[0].why, "a word of its setup stores a register") != NULL,
                  "a setup store of no save: refused: %d %s", k, v.plwhy[0].why);
            break;
        case PF_FPREAD:
            /* REVIEW-fixes H2: an access through x29 after its reload */
            CHECK(k == ICO_XB_DATA && strstr(v.plwhy[0].why, "f_y0") != NULL &&
                      strstr(v.plwhy[0].why, "sets x29 other than from sp in its entry, or writes "
                                             "it") != NULL,
                  "a load through the reloaded x29: refused: %d %s", k, v.plwhy[0].why);
            break;
        case PF_BLPOP:
            /* REVIEW-fixes H3: a call with the frame popped */
            CHECK(k == ICO_XB_DATA &&
                      strstr(v.plwhy[0].why, "it calls with its frame not set (popped)") != NULL,
                  "a call with the frame popped: refused: %d %s", k, v.plwhy[0].why);
            break;
        case PF_UNNAMED:
            CHECK(k == ICO_XB_DATA &&
                      strstr(v.plwhy[0].why, "comes from the ADRP at +0x18, which the save names "
                                             "for no page of this fiber") != NULL,
                  "an ADRP the record does not name: refused: %d %s", k, v.plwhy[0].why);
            break;
        case PF_OTHER:
            /* its second ADRP made the other page there (the padding's):
               passed over; the first decides */
            CHECK(k == ICO_XB_OK && v.page_placed == 1 && v.places == 2 &&
                      v.fiber_place[0][0].now == p1 && v.fiber_place[0][1].now == p0,
                  "an ADRP named only for another page: passed over: %d %u %s", k, v.places, v.why);
            break;
        case PF_TWOCAND:
            CHECK(k == ICO_XB_DATA &&
                      strstr(v.plwhy[0].why, "may come from ADRPs that make two pages here") !=
                          NULL,
                  "two candidates, two pages here: refused: %d %s", k, v.plwhy[0].why);
            break;
        case PF_ORD:
            /* each place traced to its ADRP holds that ADRP's page, the
               value's other reading (s_pgo's address) notwithstanding */
            CHECK(k == ICO_XB_OK && v.page_placed == 1 && v.places == 2 &&
                      v.fiber_n_place != NULL && v.fiber_n_place[0] == 2 &&
                      v.fiber_place[0][0].now == p1 && v.fiber_place[0][1].now == p0,
                  "the page a variable's address too, apart here: by its places: %d %u %s", k,
                  v.places, v.why);
            break;
        case PF_ORD1:
            /* one page here, s_pgo's address 0x400 into it: the fiber-wide
               reading cannot take both, its places can (the v0.12.5 phone
               state's scheduler page, exit_no at the page's start) */
            CHECK(k == ICO_XB_OK && v.pages == 0 && v.page_placed == 1 && v.places == 2 &&
                      v.fiber_n_place != NULL && v.fiber_n_place[0] == 2 &&
                      v.fiber_place[0][0].now == p0 && v.fiber_place[0][1].now == p0,
                  "one page here, an address of its own apart: by its places: %d %u %s", k,
                  v.places, v.why);
            if (k == ICO_XB_OK) {
                CHECK(!pf_xlate(&v, p, 1, &to), "marked on its fiber: no translation");
                CHECK(pf_xlate(&v, p, 0, &to) && to == b.lo + PG_BSS + 0x400u,
                      "off the fibers: s_pgo's address");
            }
            break;
        case PF_NOTANDROID:
            CHECK(k == ICO_XB_DATA && v.want_fibers == 0 && v.page_placed == 0 &&
                      v.place_refused == 1 &&
                      strstr(v.plwhy[0].why, "not tried (the rule is Android's alone") != NULL,
                  "not an Android state: not tried: %d %s", k, v.plwhy[0].why);
            break;
        default:
            /* two context slots, one old value, two pages here */
            CHECK(k == ICO_XB_OK && v.page_placed == 1 && v.places == 2 && v.places_left == 0 &&
                      v.fiber_n_place != NULL && v.fiber_n_place[0] == 2 &&
                      v.fiber_place[0][0].off == PF_REGS + 6u * 8u &&
                      v.fiber_place[0][0].now == p0 &&
                      v.fiber_place[0][1].off == PF_REGS + 7u * 8u && v.fiber_place[0][1].now == p1,
                  "two context slots, two pages: %d %u %s", k, v.places, v.why);
            break;
        }
        ico_xb_verdict_free(&v);
        free(sec);
        pg_free(&a);
        pg_free(&b);
        (void)sp_w;
    }
    printf("state_name: a page word two ADRPs made, two pages here: by where it is held\n");
}

/* A function pointer read as a return address (state_held.h): g_end ends
   in a BL (of ico_diag_init), g_next follows it, and a fiber's control
   page holds g_next outside its saved registers (minicoro's dealloc_cb,
   slot_dealloc after ico_fiber_slot_restore).  B's g_end differs. */
#define AC_END 0x4000u
#define AC_REGS 8u        /* the saved registers' first word in the control page */
static uint64_t s_ac[64]; /* the slot: control page (32 words), stack (32 words) */

static void ac_code(Pg *g, int changed)
{
    put32le(g->mem + AC_END, changed ? 0xD503201Fu : 0xAA0103E0u); /* nop / mov x0, x1 */
    put32le(g->mem + AC_END + 4, pf_bl(g->lo + AC_END + 4, g->lo + 0x1800));
    put32le(g->mem + AC_END + 8, 0xD65F03C0u); /* g_next: ret */
}

/* the slot's words: g_next at control word 0, x19 VAR1's page, x30 a
   return address in f_a, sp the stack's bottom; `stack_next` puts g_next in
   the live stack too, `arena_in` a word inside g_end in the arena */
static void ac_slot(const Pg *a, int stack_next)
{
    const uint64_t base = (uint64_t)(uintptr_t)s_ac;

    memset(s_ac, 0, sizeof s_ac);
    s_ac[0] = a->lo + AC_END + 8;
    s_ac[AC_REGS + 0] = a->lo + PG_BSS;
    s_ac[AC_REGS + 11] = a->lo + a->f_a + 8;
    s_ac[AC_REGS + 12] = base + 256u;
    s_ac[32] = a->lo + a->f_a + 8;
    if (stack_next) {
        s_ac[33] = a->lo + AC_END + 8;
    }
}

/* split: the save of this version (the control page outside the saved
   registers read as such); 0: the save before it (the whole page a frame's) */
static void *ac_save(const Pg *a, int split, const uint64_t *arena, int na, size_t *n)
{
    IcoXbProc p;
    IcoXbRefs *r;
    IcoXbStats st;
    void *sec = NULL;
    const uint64_t base = (uint64_t)(uintptr_t)s_ac;

    memset(&p, 0, sizeof p);
    p.tab = a->tab;
    pg_image(a, &p.image);
    p.game_lo[1] = a->lo + a->bss;
    p.game_hi[1] = p.game_lo[1] + PG_BSS_N;
    p.any_address = 1;
    p.judge_lo = 0x0000007400000000ull;
    *n = 0;
    r = ico_xb_begin(&p);
    if (r == NULL) {
        return NULL;
    }
    ico_xb_frames(r, 1);
    ico_xb_where(r, "fiber slot 0's control page");
    ico_xb_frames_outside(r, split);
    ico_xb_scan(r, s_ac, AC_REGS * 8u, base, 1);
    ico_xb_frames_outside(r, 0);
    ico_xb_scan(r, s_ac + AC_REGS, ICO_FRAMES_CTX_WORDS * 8u, base + AC_REGS * 8u, 1);
    ico_xb_frames_outside(r, split);
    ico_xb_scan(r, s_ac + AC_REGS + ICO_FRAMES_CTX_WORDS,
                (32u - AC_REGS - ICO_FRAMES_CTX_WORDS) * 8u,
                base + (AC_REGS + ICO_FRAMES_CTX_WORDS) * 8u, 1);
    ico_xb_frames_outside(r, 0);
    ico_xb_where(r, "fiber slot 0's stack");
    ico_xb_scan(r, s_ac + 32, 256u, base + 256u, 1);
    ico_xb_frames(r, 0);
    ico_xb_where(r, "the arena");
    ico_xb_scan(r, arena, (size_t)na * 8u, (uint64_t)(uintptr_t)arena, 1);
    CHECK(ico_xb_finish(r, &sec, n, &st) == 0, "ico_xb_finish (after-call)");
    return sec;
}

/* the arena region's IcoXbRegion.data (state_held.h: plain data) */
static int s_ac_data;

/* bytes: the slot and the arena given as the state's saved bytes */
static int ac_check(const void *sec, size_t n, const Pg *b, const Pg *a, int bytes,
                    const uint64_t *arena, int na, IcoXbVerdict *v)
{
    IcoXbNow now;
    IcoXbFiber f;
    IcoXbRegion rg;

    memset(&now, 0, sizeof now);
    now.tab = b->tab;
    pg_image(b, &now.image);
    now.game_lo[1] = b->lo + b->bss;
    now.game_hi[1] = now.game_lo[1] + PG_BSS_N;
    now.old_game_lo[1] = a->lo + a->bss;
    now.old_game_hi[1] = now.old_game_lo[1] + PG_BSS_N;
    now.old_image_lo = 0x0000007400000000ull;
    now.android = 1;
    memset(&f, 0, sizeof f);
    f.slot = 0;
    f.slot_base = (uint64_t)(uintptr_t)s_ac;
    f.ctrl = (const unsigned char *)s_ac;
    f.ctrl_bytes = 256u;
    f.regs_off = AC_REGS * 8u;
    f.stack = (const unsigned char *)(s_ac + 32);
    f.stack_off = 256u;
    f.stack_bytes = 256u;
    memset(&rg, 0, sizeof rg);
    rg.name = "the arena";
    rg.p = (const unsigned char *)arena;
    rg.n = (size_t)na * 8u;
    rg.data = s_ac_data;
    if (bytes) {
        now.fibers = &f;
        now.n_fibers = 1;
        now.regions = &rg;
        now.n_regions = 1;
    }
    return ico_xb_check(sec, n, &now, v);
}

/* What the load does after a check that says the state loads: the arena goes
   through the restore's own scan with the verdict's translation, and its own
   rule on the words left without one decides.  The two must agree: a word
   the verdict kept (arena[1]) is there after it as it was, and none is
   counted as without a translation (v0.12.8-rc4 said "it resumes exactly",
   then refused the state for the very word it had kept). */
static void ac_restore(const IcoXbVerdict *v, const Pg *a, const uint64_t *arena, int na,
                       const char *what)
{
    IcoStateXlate xl;
    IcoStateReloc rel;
    IcoStateMiss miss;
    uint64_t now[4];
    char why[400];

    memset(&xl, 0, sizeof xl);
    memset(&rel, 0, sizeof rel);
    memset(&miss, 0, sizeof miss);
    memcpy(now, arena, (size_t)na * 8u);
    xl.span = v->span;
    xl.n_span = v->n_span;
    xl.point = v->point;
    xl.n_point = v->n_point;
    xl.miss = &miss;
    rel.xlate = &xl;
    rel.range[ICO_RELOC_MODULE].lo = a->lo;
    rel.range[ICO_RELOC_MODULE].hi = a->hi;
    ico_state_miss_at(&miss, "the arena", (uint64_t)(uintptr_t)now, 0, 0);
    (void)ico_state_reloc_scan(&rel, now, (size_t)na * 8u, NULL);
    CHECK(!ico_state_miss_refuses(&miss, a->lo, why, sizeof why),
          "%s: the check says it loads, the restore refuses it: %s", what, why);
    CHECK(now[1] == arena[1], "%s: kept as it is: 0x%llx, then 0x%llx", what,
          (unsigned long long)arena[1], (unsigned long long)now[1]);
}

static void test_after_call(void)
{
    static const char extra[] = "0000000000004000 T g_end\n0000000000004008 T g_next\n";
    Pg a, b, c;
    IcoXbVerdict v;
    uint64_t arena[2];
    void *sec;
    size_t n = 0;
    int k;

    s_pg_extra = extra;
    k = pg_make(&a, 0x1000, 0x1100, PG_BSS, 0x13000);
    if (k == 0) {
        k = pg_make(&b, 0x1200, 0x1300, PG_BSS + 0x400, 0x14000);
        if (k != 0) {
            pg_free(&a);
        }
    }
    s_pg_extra = NULL;
    if (k != 0) {
        return;
    }
    ac_code(&a, 0);
    ac_code(&b, 1);
    arena[0] = a.lo + 0x13000;
    arena[1] = 0;

    /* this version's save: g_next in the control page is a pointer, g_end
       no position; B loads without reading the bytes */
    ac_slot(&a, 0);
    sec = ac_save(&a, 1, arena, 2, &n);
    if (sec != NULL) {
        k = ac_check(sec, n, &b, &a, 0, arena, 2, &v);
        CHECK(k == ICO_XB_OK && !v.want_regions && v.not_held == 0,
              "a function pointer in the control page names no position: %d %s", k, v.why);
        ico_xb_verdict_free(&v);
    }
    free(sec);

    /* the save before it: g_end a position in the record */
    sec = ac_save(&a, 0, arena, 2, &n);
    if (sec != NULL) {
        k = ac_check(sec, n, &b, &a, 0, arena, 2, &v);
        CHECK(k == ICO_XB_CODE && strstr(v.why, "the function g_end changed") != NULL &&
                  v.want_regions && v.want_fibers,
              "an older record's g_end, the bytes not read: refused, asks for them: %d %s", k,
              v.why);
        ico_xb_verdict_free(&v);
        k = ac_check(sec, n, &b, &a, 1, arena, 2, &v);
        CHECK(k == ICO_XB_OK && v.not_held == 1 && strstr(v.not_held_txt, "g_end") != NULL &&
                  strstr(v.not_held_txt, "fiber slot 0's control page at +0x0") != NULL,
              "the bytes show g_next held only as a pointer: B loads: %d %s / %s", k, v.why,
              v.not_held_txt);
        ico_xb_verdict_free(&v);
    }
    free(sec);

    /* the same with g_next in the live stack too: a return address after
       g_end's last call, refused, the place named */
    ac_slot(&a, 1);
    sec = ac_save(&a, 0, arena, 2, &n);
    if (sec != NULL) {
        k = ac_check(sec, n, &b, &a, 1, arena, 2, &v);
        CHECK(k == ICO_XB_CODE && strstr(v.held, "g_end: the state holds its end") != NULL &&
                  strstr(v.held, "a return address after a call") != NULL &&
                  strstr(v.held, "fiber slot 0's stack at sp+0x8 (a live word)") != NULL,
              "g_next in the live stack: refused where it is held: %d %s / %s", k, v.why, v.held);
        ico_xb_verdict_free(&v);
    }
    free(sec);
    /* this version's save of it: still a position */
    sec = ac_save(&a, 1, arena, 2, &n);
    if (sec != NULL) {
        k = ac_check(sec, n, &b, &a, 0, arena, 2, &v);
        CHECK(k == ICO_XB_CODE && strstr(v.why, "the function g_end changed") != NULL,
              "this version's save, g_next in the live stack: g_end a position: %d %s", k, v.why);
        ico_xb_verdict_free(&v);
    }
    free(sec);

    /* a word inside g_end in the arena, a region not said to be plain
       data: refused, the place named */
    ac_slot(&a, 0);
    arena[1] = a.lo + AC_END + 4;
    sec = ac_save(&a, 0, arena, 2, &n);
    if (sec != NULL) {
        s_ac_data = 0;
        k = ac_check(sec, n, &b, &a, 1, arena, 2, &v);
        CHECK(k == ICO_XB_CODE && strstr(v.held, "inside it (+0x4) in the arena at +0x8") != NULL,
              "a word inside g_end: refused where it is held: %d %s / %s", k, v.why, v.held);
        ico_xb_verdict_free(&v);
        /* the arena as plain data (state_host.c): a stored value, no
           thread's frame (v0.11.7-66's state: a word inside rdtex_find in
           the arena): it loads, the word kept as it is */
        s_ac_data = 1;
        k = ac_check(sec, n, &b, &a, 1, arena, 2, &v);
        CHECK(k == ICO_XB_OK && v.not_held == 1 &&
                  strstr(v.not_held_txt, "g_end: a word inside it (+0x4) lies only in the arena "
                                         "at +0x8, plain data") != NULL,
              "a word inside g_end only in plain data: loads: %d %s / %s", k, v.why,
              v.not_held_txt);
        if (k == ICO_XB_OK) {
            ac_restore(&v, &a, arena, 2, "the word inside g_end");
        }
        ico_xb_verdict_free(&v);
        /* g_end gone in B (a later version removed it): the same; a word
           inside it in a region not said to be plain data: refused */
        s_pg_extra = "0000000000004008 T g_next\n";
        if (pg_make(&c, 0x1200, 0x1300, PG_BSS + 0x400, 0x14000) == 0) {
            ac_code(&c, 0);
            k = ac_check(sec, n, &c, &a, 1, arena, 2, &v);
            CHECK(k == ICO_XB_OK && v.not_held == 1,
                  "a word inside g_end, gone in B, only in plain data: loads: %d %s", k, v.why);
            if (k == ICO_XB_OK) {
                ac_restore(&v, &a, arena, 2, "the word inside g_end, gone in B");
            }
            ico_xb_verdict_free(&v);
            s_ac_data = 0;
            k = ac_check(sec, n, &c, &a, 1, arena, 2, &v);
            CHECK(k == ICO_XB_CODE && strstr(v.why, "the function g_end is missing here") != NULL,
                  "the same, the arena not said to be plain data: refused: %d %s", k, v.why);
            ico_xb_verdict_free(&v);
        }
        s_pg_extra = NULL;
        pg_free(&c);
        s_ac_data = 0;
    }
    free(sec);

    /* the same with the word inside g_end on the fiber's stack too: a thread
       may sit there, refused even with the arena as plain data */
    ac_slot(&a, 0);
    s_ac[34] = a.lo + AC_END + 4;
    arena[1] = a.lo + AC_END + 4;
    sec = ac_save(&a, 0, arena, 2, &n);
    if (sec != NULL) {
        s_ac_data = 1;
        k = ac_check(sec, n, &b, &a, 1, arena, 2, &v);
        CHECK(k == ICO_XB_CODE && strstr(v.why, "the function g_end changed") != NULL,
              "a word inside g_end on the stack and in plain data: refused: %d %s / %s", k, v.why,
              v.held);
        ico_xb_verdict_free(&v);
        s_ac_data = 0;
    }
    free(sec);
    pg_free(&a);
    pg_free(&b);
}

/* --- a function at another number of its name (ICO_XB_MOVED_RULE) --------------- */

/* one g_sel: mov x0, #imm; bl to; ret.  The return address a thread or a
   stale stack word holds is 8 bytes in */
typedef struct MvFn {
    unsigned imm;
    unsigned to; /* the callee's offset in the image */
} MvFn;

typedef struct MvCase {
    const char *what;
    MvFn a[3], b[3];
    int na, nb;
    int held;  /* A's g_sel whose inside the state holds */
    int stack; /* held on a fiber's stack, else in the arena alone */
    int table; /* A's functions given (its legacy table) */
    int start; /* its start held in the arena too */
    int kind;  /* the verdict's kind */
    int to;    /* B's g_sel the word goes to; -1: left as it is */
} MvCase;

#define MV_A 0x2000u
#define MV_B 0x2040u
#define MV_STEP 0x40u

static int mv_make(Pg *g, uint64_t at, const MvFn *f, int n, int b)
{
    char syms[200];
    size_t sn = 0;
    int i, k;

    for (i = 0; i < n; i++) {
        sn += (size_t)snprintf(syms + sn, sizeof syms - sn, "%016llx t g_sel\n",
                               (unsigned long long)(at + MV_STEP * (unsigned)i));
    }
    (void)snprintf(syms + sn, sizeof syms - sn, "0000000000002200 T f_after\n");
    s_pg_extra = syms;
    k = b ? pg_make(g, 0x1200, 0x1300, PG_BSS + 0x400, 0x14000)
          : pg_make(g, 0x1000, 0x1100, PG_BSS, 0x13000);
    s_pg_extra = NULL;
    for (i = 0; k == 0 && i < n; i++) {
        const uint64_t o = at + MV_STEP * (unsigned)i;

        put32le(g->mem + o, 0xD2800000u | (uint32_t)f[i].imm << 5);
        put32le(g->mem + o + 4, pf_bl(g->lo + o + 4, g->lo + f[i].to));
        put32le(g->mem + o + 8, 0xD65F03C0u);
    }
    return k;
}

/* A static of a name other files' statics share is recorded by its number
   among them, and one more of that name in an earlier file moves every later
   number: v0.12.8-rc4 held 21 more copies of bionic's inline snprintf than
   rc3, so the number a v0.12.7 state gave its own named another copy, whose
   code differs.  The function is found by its code: with the saving
   version's functions at hand a word inside it on a stack goes to the same
   offset in it.  Refused: two here with its code that call different
   functions (the hash masks callees), fewer here with its code than there
   (one of them changed: which is not known), its code nowhere, its start
   held too (the namesake rule's alone).  Held only in plain data and the
   saving version's functions not at hand: kept as it is, and the restore
   agrees. */
static void test_moved(void)
{
    static const MvCase kCase[] = {
        {"one more in front",
         {{1, 0x1800}, {2, 0x1800}},
         {{5, 0x1800}, {1, 0x1800}, {2, 0x1800}},
         2,
         3,
         1,
         1,
         1,
         0,
         ICO_XB_OK,
         2},
        {"the same, A's functions not given",
         {{1, 0x1800}, {2, 0x1800}},
         {{5, 0x1800}, {1, 0x1800}, {2, 0x1800}},
         2,
         3,
         1,
         1,
         0,
         0,
         ICO_XB_CODE,
         -1},
        {"the same, in the arena alone",
         {{1, 0x1800}, {2, 0x1800}},
         {{5, 0x1800}, {1, 0x1800}, {2, 0x1800}},
         2,
         3,
         1,
         0,
         0,
         0,
         ICO_XB_OK,
         -1},
        {"two copies of one code, one more in front",
         {{2, 0x1800}, {2, 0x1800}},
         {{5, 0x1800}, {2, 0x1800}, {2, 0x1800}},
         2,
         3,
         0,
         1,
         1,
         0,
         ICO_XB_OK,
         1},
        {"held once in A, two in B",
         {{2, 0x1800}},
         {{5, 0x1800}, {2, 0x1800}},
         1,
         2,
         0,
         1,
         0,
         0,
         ICO_XB_OK,
         1},
        {"A's number is past B's last",
         {{1, 0x1800}, {2, 0x1800}},
         {{2, 0x1800}},
         2,
         1,
         1,
         1,
         1,
         0,
         ICO_XB_OK,
         0},
        {"two here with its code calling two functions",
         {{2, 0x1800}, {2, 0x1880}},
         {{5, 0x1800}, {2, 0x1800}, {2, 0x1880}},
         2,
         3,
         0,
         1,
         1,
         0,
         ICO_XB_CODE,
         -1},
        {"one of A's two of one code changed",
         {{2, 0x1800}, {2, 0x1880}},
         {{5, 0x1800}, {2, 0x1880}},
         2,
         2,
         0,
         1,
         1,
         0,
         ICO_XB_CODE,
         -1},
        {"its code nowhere here",
         {{1, 0x1800}, {2, 0x1800}},
         {{1, 0x1800}, {3, 0x1800}},
         2,
         2,
         1,
         1,
         1,
         0,
         ICO_XB_CODE,
         -1},
        {"its start held too",
         {{1, 0x1800}, {2, 0x1800}},
         {{5, 0x1800}, {1, 0x1800}, {2, 0x1800}},
         2,
         3,
         1,
         1,
         1,
         1,
         ICO_XB_CODE,
         -1},
    };
    size_t i;

    for (i = 0; i < sizeof kCase / sizeof kCase[0]; i++) {
        const MvCase *c = &kCase[i];
        Pg a, b;
        IcoXbStats st;
        IcoXbVerdict v;
        IcoXbNow now;
        IcoXbFiber f;
        IcoXbRegion rg;
        uint64_t slot[64], arena[2], rows[3 * 32], w;
        size_t n = 0, nrow;
        void *sec;
        int k = mv_make(&a, MV_A, c->a, c->na, 0);

        memset(&b, 0, sizeof b);
        if (k != 0 || mv_make(&b, MV_B, c->b, c->nb, 1) != 0) {
            pg_free(&a);
            pg_free(&b);
            continue;
        }
        w = a.lo + MV_A + MV_STEP * (unsigned)c->held + 8;
        memset(slot, 0, sizeof slot);
        slot[AC_REGS + 12] = (uint64_t)(uintptr_t)(slot + 32); /* sp */
        slot[34] = c->stack ? w : 0;
        arena[0] = c->start ? w - 8 : a.lo + 0x13000;
        arena[1] = c->stack ? 0 : w;
        sec = pg_save(&a, slot, 32, slot + 32, 32, arena, 2, &n, &st);
        nrow = ns_rows(&a, rows, 32);
        memset(&now, 0, sizeof now);
        now.tab = b.tab;
        pg_image(&b, &now.image);
        now.game_lo[1] = b.lo + b.bss;
        now.game_hi[1] = now.game_lo[1] + PG_BSS_N;
        now.old_game_lo[1] = a.lo + a.bss;
        now.old_game_hi[1] = now.old_game_lo[1] + PG_BSS_N;
        now.old_image_lo = a.lo;
        now.android = 1;
        if (c->table) {
            now.old_tab = a.tab;
            now.old_hash = rows;
            now.n_old_hash = nrow;
        }
        memset(&f, 0, sizeof f);
        f.slot_base = (uint64_t)(uintptr_t)slot;
        f.ctrl = (const unsigned char *)slot;
        f.ctrl_bytes = 256u;
        f.regs_off = AC_REGS * 8u;
        f.stack = (const unsigned char *)(slot + 32);
        f.stack_off = 256u;
        f.stack_bytes = 256u;
        now.fibers = &f;
        now.n_fibers = 1;
        memset(&rg, 0, sizeof rg);
        rg.name = "the arena";
        rg.p = (const unsigned char *)arena;
        rg.n = sizeof arena;
        rg.data = 1;
        now.regions = &rg;
        now.n_regions = 1;
        k = sec != NULL ? ico_xb_check(sec, n, &now, &v) : -1;
        CHECK(k == c->kind, "%s: %d, not %d: %s", c->what, k, c->kind, sec != NULL ? v.why : "");
        if (k == ICO_XB_OK) {
            const uint64_t want = c->to < 0 ? w : b.lo + MV_B + MV_STEP * (unsigned)c->to + 8;

            CHECK(pg_xlate(&v, w, c->stack) == want && v.moved == (c->to >= 0) &&
                      v.not_held == (c->to < 0),
                  "%s: the word goes to 0x%llx, not 0x%llx (moved %u, kept %u)", c->what,
                  (unsigned long long)pg_xlate(&v, w, c->stack), (unsigned long long)want, v.moved,
                  v.not_held);
            if (c->to < 0) {
                ac_restore(&v, &a, arena, 2, c->what);
            }
        } else if (sec != NULL) {
            CHECK(v.want_namesakes == !c->table && strstr(v.why, "g_sel") != NULL,
                  "%s: refused by name, asking for A's functions only without them: %d %s", c->what,
                  v.want_namesakes, v.why);
        }
        if (sec != NULL) {
            ico_xb_verdict_free(&v);
        }
        free(sec);
        pg_free(&a);
        pg_free(&b);
    }
    printf("state_name: a function at another number of its name found by its code\n");
}

/* --- a word into a merged constant pool (XW_PIECE) ------------------------------- */

/* A's pool of 16-byte constants at WP_RO + 0x1000 (4 pieces), the word at
   its third piece's start (the owner's slot 3: a word at an anonymous
   constant between named objects).  The save names the whole piece, never
   its neighbours.  B's pool lies elsewhere, its pieces in another order
   and the piece's first 8 bytes again outside the pool (a decoy): found by
   the piece at its place in B's pool, translated there.  B's pool without
   the piece (its 8 bytes still once outside): refused, named a merged
   constant, never placed by forward bytes.  B with no pool lines (a symbol
   file before them): the piece's bytes searched in the read-only data,
   found once.  A save without pool lines keeps the window of before (its
   two-sided bytes; the forward placement decides as ever). */
static void test_piece(void)
{
    static const char extra_a[] = "pool 0000000000009000 000040 16\n"
                                  "0000000000008f00 00000000000000f0 r kObjA\n";
    static const char extra_b[] = "pool 0000000000008400 000040 16\n"
                                  "0000000000008f00 00000000000000f0 r kObjA\n";
    static const char extra_b0[] = "0000000000008f00 00000000000000f0 r kObjA\n";
    Pg a, b;
    IcoXbVerdict v;
    IcoXbProc p;
    IcoXbRefs *r;
    IcoXbStats st;
    uint64_t stack[1];
    void *sec = NULL;
    size_t n = 0;
    int k, i;

    s_pg_extra = extra_a;
    k = pg_make(&a, 0x1000, 0x1100, PG_BSS, 0x13000);
    s_pg_extra = extra_b;
    if (k != 0 || pg_make(&b, 0x1200, 0x1300, PG_BSS + 0x400, 0x14000) != 0) {
        s_pg_extra = NULL;
        pg_free(&a);
        pg_free(&b);
        return;
    }
    s_pg_extra = NULL;
    CHECK(a.tab->n_pool == 1 && a.tab->pool[0].start == a.lo + WP_RO + 0x1000u &&
              a.tab->pool[0].size == 0x40 && a.tab->pool[0].piece == 16 &&
              ico_symtab_pool_at(a.tab, a.lo + WP_RO + 0x1020u) == &a.tab->pool[0] &&
              ico_symtab_pool_at(a.tab, a.lo + WP_RO + 0x1040u) == NULL,
          "the pool line parsed: %zu pools", a.tab->n_pool);
    for (i = 0; i < 4; i++) {
        wp_put(&a, WP_RO + 0x1000u + 16u * (unsigned)i, (uint8_t)(0x30 + 0x20 * i), 16);
    }
    /* B: the same four in another order, and the third's first 8 bytes at
       the decoy outside the pool */
    for (i = 0; i < 4; i++) {
        wp_put(&b, WP_RO + 0x400u + 16u * (unsigned)i, (uint8_t)(0x30 + 0x20 * (3 - i)), 16);
    }
    wp_put(&b, WP_RO + 0x1800u, 0x70, 8);
    stack[0] = a.lo + WP_RO + 0x1020u;

    memset(&p, 0, sizeof p);
    p.tab = a.tab;
    wp_image(&a, &p.image);
    p.game_lo[1] = a.lo + a.bss;
    p.game_hi[1] = p.game_lo[1] + PG_BSS_N;
    p.any_address = 1;
    p.judge_lo = 0x0000007400000000ull;
    r = ico_xb_begin(&p);
    if (r != NULL) {
        ico_xb_frames(r, 1);
        ico_xb_where(r, "fiber slot 0's stack");
        ico_xb_scan(r, stack, 8u, (uint64_t)(uintptr_t)stack, 1);
        ico_xb_frames(r, 0);
        CHECK(ico_xb_finish(r, &sec, &n, &st) == 0 && st.windows == 1 && st.pieces == 1,
              "the save names the word by its whole piece: %u windows, %u pieces", st.windows,
              st.pieces);
    }
    k = sec != NULL ? wp_check(sec, n, &b, &a, &v) : ICO_XB_BAD;
    CHECK(k == ICO_XB_OK && v.pieces == 1 && v.forward == 0 &&
              pg_xlate(&v, stack[0], 1) == b.lo + WP_RO + 0x410u,
          "found by its piece in B's pool, never the decoy: %d %u %s", k, v.pieces, v.why);
    ico_xb_verdict_free(&v);
    /* the piece gone from B's pool: refused, named a merged constant */
    memset(b.mem + WP_RO + 0x410u, 0x02, 16);
    k = sec != NULL ? wp_check(sec, n, &b, &a, &v) : ICO_XB_BAD;
    CHECK(k == ICO_XB_DATA && v.forward == 0 && v.pieces == 0 &&
              strstr(v.why, "the merged constant at kObjA+0x120 (16 bytes) is missing here, a "
                            "word of fiber slot 0's stack") != NULL,
          "the piece gone from B's pool: refused: %d %s", k, v.why);
    ico_xb_verdict_free(&v);
    pg_free(&b);
    /* B's symbol file without pool lines: the piece by its bytes, once */
    s_pg_extra = extra_b0;
    k = pg_make(&b, 0x1200, 0x1300, PG_BSS + 0x400, 0x14000);
    s_pg_extra = NULL;
    if (k == 0) {
        wp_put(&b, WP_RO + 0x600u, 0x70, 16);
        k = sec != NULL ? wp_check(sec, n, &b, &a, &v) : ICO_XB_BAD;
        CHECK(k == ICO_XB_OK && v.pieces == 0 && pg_xlate(&v, stack[0], 1) == b.lo + WP_RO + 0x600u,
              "no pool lines here: the piece found by its bytes: %d %s", k, v.why);
        ico_xb_verdict_free(&v);
        pg_free(&b);
    }
    free(sec);
    pg_free(&a);
    printf("state_name: a word into a merged constant pool: by its whole piece\n");
}

/* --- named data that grew at its end (state_grown.h) ----------------------------- */

/* A word in the arena 0x10 into a variable that grew from 560 to 672
   bytes: refused under a name state_grown.h does not list; under
   ico_region_info_pal (a row: 560 -> 672) it loads, the word translated
   into B's variable at the same offset, counted and named for the log;
   another pair of sizes for that name: refused. */
static void test_grown(void)
{
    static const struct {
        const char *a, *b;
        int ok;
    } c[] = {
        {"000000000000a000 0000000000000230 d some_table\n",
         "000000000000a400 00000000000002a0 d some_table\n", 0},
        {"000000000000a000 0000000000000230 d ico_region_info_pal\n",
         "000000000000a400 00000000000002a0 d ico_region_info_pal\n", 1},
        {"000000000000a000 0000000000000230 d ico_region_info_pal\n",
         "000000000000a400 00000000000002a8 d ico_region_info_pal\n", 0},
    };

    size_t i;

    for (i = 0; i < sizeof c / sizeof c[0]; i++) {
        Pg a, b;
        IcoXbVerdict v;
        uint64_t arena[1];
        void *sec;
        size_t n = 0;
        int k;

        s_pg_extra = c[i].a;
        k = pg_make(&a, 0x1000, 0x1100, PG_BSS, 0x13000);
        s_pg_extra = c[i].b;
        if (k != 0 || pg_make(&b, 0x1200, 0x1300, PG_BSS + 0x400, 0x14000) != 0) {
            s_pg_extra = NULL;
            pg_free(&a);
            pg_free(&b);
            return;
        }
        s_pg_extra = NULL;
        arena[0] = a.lo + 0xa010u;
        sec = wp_save2(&a, NULL, 0, arena, 1, &n);
        k = sec != NULL ? wp_check(sec, n, &b, &a, &v) : ICO_XB_BAD;
        if (c[i].ok) {
            CHECK(k == ICO_XB_OK && v.grown == 1 &&
                      strcmp(v.grown_txt, "ico_region_info_pal (560 -> 672 bytes)") == 0 &&
                      pg_xlate(&v, arena[0], 0) == b.lo + 0xa410u,
                  "grown at its end (a row): loads, translated: %d %u %s / %s", k, v.grown, v.why,
                  v.grown_txt);
        } else {
            CHECK(k == ICO_XB_DATA && v.grown == 0 && strstr(v.why, "changed size") != NULL,
                  "case %zu, no row for it: refused: %d %s", i, k, v.why);
        }
        ico_xb_verdict_free(&v);
        free(sec);
        pg_free(&a);
        pg_free(&b);
    }
    printf("state_name: named data grown at its end, as state_grown.h records it\n");
}

/* --- a name held once in the release that this build repeats ("was" lines) ------- */

/* A holds s_dup once; B holds two, told apart by their file ("a.c:s_dup",
   "b.c:s_dup").  A word into A's: refused as missing without a was line;
   with "was s_dup <A's address> 8 a.c:s_dup" it loads, translated into
   a.c's, counted; the line naming b.c's sends it there (the line decides);
   a line of another old address does not apply. */
static void test_was(void)
{
    static const char extra_a[] = "000000000000a000 0000000000000008 d s_dup\n";

    const struct {
        const char *file; /* the was line's new key's file, NULL: no line */
        long delta;       /* added to the line's old address */
        int ok;
        uint64_t to;
    } c[] = {{NULL, 0, 0, 0}, {"a.c", 0, 1, 0xa400}, {"b.c", 0, 1, 0xa800}, {"a.c", 8, 0, 0}};

    size_t i;

    for (i = 0; i < sizeof c / sizeof c[0]; i++) {
        Pg a, b;
        IcoXbVerdict v;
        uint64_t arena[1];
        char extra_b[256];
        void *sec;
        size_t n = 0;
        int k;

        s_pg_extra = extra_a;
        k = pg_make(&a, 0x1000, 0x1100, PG_BSS, 0x13000);
        s_pg_extra = NULL;
        if (k != 0) {
            pg_free(&a);
            return;
        }
        k = snprintf(extra_b, sizeof extra_b,
                     "000000000000a400 0000000000000008 d s_dup a.c\n"
                     "000000000000a800 0000000000000008 d s_dup b.c\n");
        if (c[i].file != NULL) {
            snprintf(extra_b + k, sizeof extra_b - (size_t)k, "was s_dup %llx 8 %s:s_dup\n",
                     (unsigned long long)(0xa000 + c[i].delta), c[i].file);
        }
        s_pg_extra = extra_b;
        k = pg_make(&b, 0x1200, 0x1300, PG_BSS + 0x400, 0x14000);
        s_pg_extra = NULL;
        if (k != 0) {
            pg_free(&a);
            pg_free(&b);
            return;
        }
        arena[0] = a.lo + 0xa004u;
        sec = wp_save2(&a, NULL, 0, arena, 1, &n);
        s_wp_old_lo = a.lo;
        k = sec != NULL ? wp_check(sec, n, &b, &a, &v) : ICO_XB_BAD;
        s_wp_old_lo = 0;
        if (c[i].ok) {
            CHECK(k == ICO_XB_OK && v.data_was == 1 &&
                      pg_xlate(&v, arena[0], 0) == b.lo + c[i].to + 4u,
                  "case %zu: found by its was line, translated: %d %u %s", i, k, v.data_was, v.why);
        } else {
            CHECK(k == ICO_XB_DATA && v.data_was == 0 &&
                      strstr(v.why, "the variable s_dup is missing here") != NULL,
                  "case %zu: no was line for it: refused as missing: %d %s", i, k, v.why);
        }
        ico_xb_verdict_free(&v);
        free(sec);
        pg_free(&a);
        pg_free(&b);
    }
    printf("state_name: a name held once that this build repeats, found by its was line\n");
}

/* --- a text found by its whole literal (ICO_XB_LITERAL_RULE) ------------------------ */

/* the saving build's merged strings for lit_check: [WP_RO, WP_RO + 0x2000) as
   offsets from A's image start, or none */
static int s_lit_strings;

static int lit_check(const void *sec, size_t n, const Pg *b, const Pg *a, IcoXbVerdict *v)
{
    static const uint64_t lo[1] = {WP_RO}, hi[1] = {WP_RO + 0x2000u};
    IcoXbNow now;

    memset(&now, 0, sizeof now);
    now.tab = b->tab;
    wp_image(b, &now.image);
    now.game_lo[1] = b->lo + b->bss;
    now.game_hi[1] = now.game_lo[1] + PG_BSS_N;
    now.old_game_lo[1] = a->lo + a->bss;
    now.old_game_hi[1] = now.old_game_lo[1] + PG_BSS_N;
    now.old_image_lo = a->lo;
    now.android = 1;
    if (s_lit_strings) {
        now.old_str_lo = lo;
        now.old_str_hi = hi;
        now.n_old_str = 1;
    }
    return ico_xb_check(sec, n, &now, v);
}

/* the owner's v0.12.2 state in small: a paused thread's stack holds the
   game's assert text "0", a literal of the merged strings that occurs twice,
   so the save grew its window into its neighbours (") (out of memory)" and
   "Xbox"); the next build put another string after it ("stop-color"), and
   the window is found nowhere.  Without the saving build's merged strings
   that refuses it (the rc's line); with them it loads, the word at the
   first literal "0" here; as the tail of "10" when no literal "0" is left;
   refused when the word lay outside those strings, or the literal is gone;
   a window found whole still wins. */
static void test_literal(void)
{
    static const char a_txt[] = " (out of memory)\0"
                                "0\0"
                                "Xbox\0"
                                "Only One\0";
    static const char a_two[] = "Yes\0"
                                "0\0"
                                "No\0";
    static const char b_txt[] = " (out of memory)\0"
                                "0\0"
                                "stop-color\0"
                                "Xbox\0";
    static const char b_tail[] = "x10\0"
                                 "Xbox\0";

    static const struct {
        const char *what;
        int strings; /* the saving build's merged strings given */
        int b_kind;  /* 0 B's new neighbour, 1 the tail of "10" alone, 2 no "0" at all, 3 A's
                          bytes (the window found whole) */
        int ok;
        uint64_t to; /* the word's offset in B */
    } c[] = {
        {"no merged strings (the rc's refusal)", 0, 0, 0, 0},
        {"its literal at a literal start", 1, 0, 1, WP_RO + 0x190u + 17u},
        {"the tail of a longer literal", 1, 1, 1, WP_RO + 0x502u},
        {"the literal gone", 1, 2, 0, 0},
        {"the window found whole", 1, 3, 1, WP_RO + 0x111u},
    };

    size_t i;

    for (i = 0; i < sizeof c / sizeof c[0]; i++) {
        Pg a, b;
        IcoXbVerdict v;
        uint64_t stack[1];
        void *sec;
        size_t n = 0;
        int k;

        if (pg_make(&a, 0x1000, 0x1100, PG_BSS, 0x13000) != 0 ||
            pg_make(&b, 0x1200, 0x1300, PG_BSS + 0x400, 0x14000) != 0) {
            pg_free(&a);
            pg_free(&b);
            return;
        }
        memcpy(a.mem + WP_RO + 0x100u, a_txt, sizeof a_txt);
        memcpy(a.mem + WP_RO + 0x300u, a_two, sizeof a_two);
        if (c[i].b_kind == 0) {
            memcpy(b.mem + WP_RO + 0x190u, b_txt, sizeof b_txt);
            memcpy(b.mem + WP_RO + 0x500u, b_tail, sizeof b_tail);
        } else if (c[i].b_kind == 1) {
            memcpy(b.mem + WP_RO + 0x500u, b_tail, sizeof b_tail);
        } else if (c[i].b_kind == 3) {
            memcpy(b.mem + WP_RO + 0x100u, a_txt, sizeof a_txt);
            memcpy(b.mem + WP_RO + 0x300u, a_two, sizeof a_two);
        } else {
            memcpy(b.mem + WP_RO + 0x500u, "Xbox", 5);
        }
        stack[0] = a.lo + WP_RO + 0x111u; /* "0" */
        sec = wp_save(&a, stack, 1, NULL, 0, &n);
        s_lit_strings = c[i].strings;
        k = sec != NULL ? lit_check(sec, n, &b, &a, &v) : ICO_XB_BAD;
        s_lit_strings = 0;
        if (c[i].ok) {
            CHECK(k == ICO_XB_OK && pg_xlate(&v, stack[0], 1) == b.lo + c[i].to &&
                      v.literals == (c[i].b_kind == 3 ? 0u : 1u) && v.forward == 0,
                  "%s: loads, the word at its literal: %d %u %s", c[i].what, k, v.literals, v.why);
        } else {
            CHECK(k == ICO_XB_DATA && v.literals == 0 &&
                      strstr(v.why, "the text \"0\" is missing here, a word of fiber slot 0's "
                                    "stack") != NULL,
                  "%s: refused, the text named: %d %s", c[i].what, k, v.why);
        }
        ico_xb_verdict_free(&v);
        free(sec);
        pg_free(&a);
        pg_free(&b);
    }
    {
        /* the word outside the saving build's merged strings: the window rule alone */
        static const uint64_t lo[1] = {WP_RO + 0x1000u}, hi[1] = {WP_RO + 0x2000u};
        Pg a, b;
        IcoXbVerdict v;
        IcoXbNow now;
        uint64_t stack[1];
        void *sec;
        size_t n = 0;
        int k;

        if (pg_make(&a, 0x1000, 0x1100, PG_BSS, 0x13000) != 0 ||
            pg_make(&b, 0x1200, 0x1300, PG_BSS + 0x400, 0x14000) != 0) {
            pg_free(&a);
            pg_free(&b);
            return;
        }
        memcpy(a.mem + WP_RO + 0x100u, a_txt, sizeof a_txt);
        memcpy(a.mem + WP_RO + 0x300u, a_two, sizeof a_two);
        memcpy(b.mem + WP_RO + 0x190u, b_txt, sizeof b_txt);
        stack[0] = a.lo + WP_RO + 0x111u;
        sec = wp_save(&a, stack, 1, NULL, 0, &n);
        memset(&now, 0, sizeof now);
        now.tab = b.tab;
        wp_image(&b, &now.image);
        now.game_lo[1] = b.lo + b.bss;
        now.game_hi[1] = now.game_lo[1] + PG_BSS_N;
        now.old_game_lo[1] = a.lo + a.bss;
        now.old_game_hi[1] = now.old_game_lo[1] + PG_BSS_N;
        now.old_image_lo = a.lo;
        now.android = 1;
        now.old_str_lo = lo;
        now.old_str_hi = hi;
        now.n_old_str = 1;
        k = sec != NULL ? ico_xb_check(sec, n, &now, &v) : ICO_XB_BAD;
        CHECK(k == ICO_XB_DATA && v.literals == 0 && strstr(v.why, "the text \"0\"") != NULL,
              "a word outside the merged strings: refused: %d %s", k, v.why);
        ico_xb_verdict_free(&v);
        free(sec);
        pg_free(&a);
        pg_free(&b);
    }
    printf("state_name: a text of the merged strings found by its whole literal\n");
}

/* --- a word inside a compiler-private object (ICO_XB_LOCAL_RULE) ------------------- */

#define LC_OLD (WP_RO + 0x100u)  /* A's switch table (no symbol names it in A) */
#define LC_TWIN (WP_RO + 0x500u) /* A's other table, the same first 20 bytes */
#define LC_KEY "Packet.c:.rodata..Lswitch.table.f"

static const unsigned char kLcTab[24] = {0x44, 0, 0, 0, 0x80, 0, 0, 0, 0x48, 0, 0, 0,
                                         0x80, 0, 0, 0, 0x42, 0, 0, 0, 0x80, 0, 0, 0};

static int lc_check(const void *sec, size_t n, const Pg *b, const Pg *a, const IcoLegacyLocal *lo,
                    size_t n_lo, IcoXbVerdict *v)
{
    IcoXbNow now;

    memset(&now, 0, sizeof now);
    now.tab = b->tab;
    wp_image(b, &now.image);
    now.game_lo[1] = b->lo + b->bss;
    now.game_hi[1] = now.game_lo[1] + PG_BSS_N;
    now.old_game_lo[1] = a->lo + a->bss;
    now.old_game_hi[1] = now.old_game_lo[1] + PG_BSS_N;
    now.old_image_lo = a->lo;
    now.android = 1;
    now.old_local = lo;
    now.n_old_local = n_lo;
    return ico_xb_check(sec, n, &now, v);
}

/* v0.12.6's pac_MakePacket in small: A's switch table of values (24 bytes,
   no symbol) follows a 2-byte constant, and A's second table holds the
   same first 20 bytes after two zero bytes, so the window of a word into the first grows into
   the constant before it; B pads the table by 4 bytes (another file's new
   table before it), and the window is found nowhere.  The saving build's
   objects (its legacy table's locals.z) find the word by the object alone:
   at its key and ordinal, or as the one of its key with its bytes when B
   numbers it otherwise; refused when its bytes changed, when it is gone or
   when two of its key hold its bytes, even where the window's bytes would
   be found; without the objects, the window rule as before. */
static void test_local(void)
{
    static const struct {
        const char *what;
        int locals; /* the saving build's objects given */
        int b_kind; /* 0 its key's one object moved, 1 its bytes changed, 2 gone, 3 numbered
                          second (the first of its key another table), 4 two of its key with its
                          bytes, neither at its ordinal, 5 B as A (no symbol: the window found),
                          6 its ordinal an object of no given size, two sized with its bytes */
        int ok;
        uint64_t to; /* the word's offset in B */
        const char *why;
    } c[] = {
        {"no objects: the window grown into the constant before it", 0, 0, 0, 0, "is missing"},
        {"its object at its key and ordinal", 1, 0, 1, WP_RO + 0x304u + 8u, NULL},
        {"its object's bytes changed", 1, 1, 0, 0, "(number 1 of its name) is changed or missing"},
        {"its object gone (the window's bytes still here)", 1, 2, 0, 0,
         "(number 1 of its name) is changed or missing"},
        {"its object numbered second here", 1, 3, 1, WP_RO + 0x404u + 8u, NULL},
        {"two of its key with its bytes", 1, 4, 0, 0, "is in more than one place"},
        {"no objects, B as A: the window found", 0, 5, 1, LC_OLD + 8u, NULL},
        {"unsized at its ordinal, two sized with its bytes", 1, 6, 0, 0,
         "is in more than one place"},
    };

    size_t i;

    for (i = 0; i < sizeof c / sizeof c[0]; i++) {
        Pg a, b;
        IcoXbVerdict v;
        IcoLegacyLocal lo;
        uint64_t stack[1];
        char extra[512];
        void *sec;
        size_t n = 0;
        int k = 0;

        if (pg_make(&a, 0x1000, 0x1100, PG_BSS, 0x13000) != 0) {
            pg_free(&a);
            return;
        }
        a.mem[LC_OLD - 2] = 0x8b; /* the constant before it */
        memcpy(a.mem + LC_OLD, kLcTab, sizeof kLcTab);
        memcpy(a.mem + LC_TWIN, kLcTab, 20);
        a.mem[LC_TWIN + 20] = 0x43;
        extra[0] = '\0';
        if (c[i].b_kind == 0 || c[i].b_kind == 1) {
            k = snprintf(extra, sizeof extra, "%016x %016x r .rodata..Lswitch.table.f Packet.c\n",
                         WP_RO + 0x304u, 24u);
        } else if (c[i].b_kind == 6) {
            /* no size given (never exact), then two sized copies */
            k = snprintf(extra, sizeof extra,
                         "%016x r Packet.c:.rodata..Lswitch.table.f\n"
                         "%016x %016x r .rodata..Lswitch.table.f Packet.c\n"
                         "%016x %016x r .rodata..Lswitch.table.f Packet.c\n",
                         WP_RO + 0x304u, WP_RO + 0x404u, 24u, WP_RO + 0x604u, 24u);
        } else if (c[i].b_kind == 3 || c[i].b_kind == 4) {
            k = snprintf(extra, sizeof extra,
                         "%016x %016x r .rodata..Lswitch.table.f Packet.c\n"
                         "%016x %016x r .rodata..Lswitch.table.f Packet.c\n",
                         WP_RO + 0x304u, 24u, WP_RO + 0x404u, 24u);
            if (c[i].b_kind == 4) {
                snprintf(extra + k, sizeof extra - (size_t)k,
                         "%016x %016x r .rodata..Lswitch.table.f Packet.c\n", WP_RO + 0x604u, 24u);
            }
        }
        s_pg_extra = extra;
        k = pg_make(&b, 0x1200, 0x1300, PG_BSS + 0x400, 0x14000);
        s_pg_extra = NULL;
        if (k != 0) {
            pg_free(&a);
            pg_free(&b);
            return;
        }
        if (c[i].b_kind == 5) {
            memcpy(b.mem + WP_RO, a.mem + WP_RO, 0x2000);
        } else {
            b.mem[WP_RO + 0x300u] = 0x8b; /* the constant, then 4 bytes of padding */
            memcpy(b.mem + WP_RO + 0x304u, kLcTab, sizeof kLcTab);
            memcpy(b.mem + LC_TWIN, kLcTab, 20);
            b.mem[LC_TWIN + 20] = 0x43;
        }
        if (c[i].b_kind == 1) {
            b.mem[WP_RO + 0x304u + 16u] = 0x41;
        } else if (c[i].b_kind == 2) {
            /* the window's bytes where A had them, no object of its key */
            memcpy(b.mem + LC_OLD - 2, a.mem + LC_OLD - 2, sizeof kLcTab + 2);
        } else if (c[i].b_kind == 6) {
            memcpy(b.mem + WP_RO + 0x404u, kLcTab, sizeof kLcTab);
            memcpy(b.mem + WP_RO + 0x604u, kLcTab, sizeof kLcTab);
        } else if (c[i].b_kind == 3 || c[i].b_kind == 4) {
            memset(b.mem + WP_RO + 0x304u, 0x11, sizeof kLcTab);
            memcpy(b.mem + WP_RO + 0x404u, kLcTab, sizeof kLcTab);
            if (c[i].b_kind == 4) {
                memcpy(b.mem + WP_RO + 0x604u, kLcTab, sizeof kLcTab);
            }
        }
        lo.off = LC_OLD;
        lo.size = sizeof kLcTab;
        lo.hash = xxh3_64(kLcTab, sizeof kLcTab);
        lo.ordinal = 0;
        lo.key = LC_KEY;
        stack[0] = a.lo + LC_OLD + 8u; /* the second entry */
        sec = wp_save(&a, stack, 1, NULL, 0, &n);
        k = sec != NULL ? lc_check(sec, n, &b, &a, &lo, c[i].locals ? 1u : 0u, &v) : ICO_XB_BAD;
        if (c[i].ok) {
            CHECK(k == ICO_XB_OK && pg_xlate(&v, stack[0], 1) == b.lo + c[i].to &&
                      v.locals == (unsigned)c[i].locals,
                  "%s: loads, the word at 0x%llx: %d %u %s", c[i].what,
                  (unsigned long long)(pg_xlate(&v, stack[0], 1) - b.lo), k, v.locals, v.why);
        } else {
            CHECK(k == ICO_XB_DATA && v.locals == 0 && strstr(v.why, c[i].why) != NULL &&
                      (!c[i].locals || strstr(v.why, LC_KEY) != NULL),
                  "%s: refused: %d %s", c[i].what, k, v.why);
        }
        ico_xb_verdict_free(&v);
        free(sec);
        pg_free(&a);
        pg_free(&b);
    }
    printf("state_name: a word inside a compiler-private object found by the object alone\n");
}

/* --- a function's jump tables (ICO_XB_JUMP_RULE): the gate's fixture ------------------- */

#define JT_BASE (WP_RO + 0x100u) /* the fixture's offset 0 in A and in B */
#define JT_KEY "FileManager.c:.rodata.f"

/* hex digits into b (at most n bytes): the count */
static size_t jt_hex(const char *s, unsigned char *b, size_t n)
{
    size_t k = 0;
    unsigned v;

    while (k < n && sscanf(s, "%2x", &v) == 1 && s[0] != '\0' && s[1] != '\0' && s[0] != ' ' &&
           s[0] != ';') {
        b[k++] = (unsigned char)v;
        s += 2;
    }
    return k;
}

/* port/platform/test/jump_rule_cases.txt, which the package gate's test
   (tools/test/state_legacy_gate_test.py jump_cases) reads too: v0.12.6's
   file_LoadFile in small, a word at the start of the second of two
   identical byte tables in a jump-table section that no symbol names.  The
   load finds it by the section of its key and ordinal with its whole bytes,
   else the one of its key with them, never by the window's bytes when the
   saving build's jump tables are given; without them, by its window as
   before.  Each case must come out as the fixture says. */
static void test_jump(void)
{
    char path[512], line[1024];
    unsigned char rel[256];
    size_t nrel = 0;
    unsigned sec_off = 0, sec_size = 0, word = 0, cases = 0;
    FILE *f;

    snprintf(path, sizeof path, "%s/port/platform/test/jump_rule_cases.txt", ICO_SOURCE_DIR);
    f = fopen(path, "r");
    CHECK(f != NULL, "jump_rule_cases.txt opens (%s)", path);
    if (f == NULL) {
        return;
    }
    memset(rel, 0, sizeof rel);
    while (fgets(line, sizeof line, f) != NULL) {
        if (strncmp(line, "release ", 8) == 0) {
            unsigned at = 0;
            int k = 0;
            char *p;

            if (sscanf(line + 8, "%u %n", &at, &k) == 1) {
                nrel = at;
                for (p = line + 8 + k; *p != '\0' && *p != '\n';) {
                    nrel += jt_hex(p, rel + nrel, sizeof rel - nrel);
                    p = strchr(p, ' ');
                    if (p == NULL) {
                        break;
                    }
                    p++;
                }
            }
        } else if (strncmp(line, "jumps ", 6) == 0) {
            sscanf(line + 6, "%u %u", &sec_off, &sec_size);
        } else if (strncmp(line, "word ", 5) == 0) {
            sscanf(line + 5, "%u", &word);
        } else if (strncmp(line, "case ", 5) == 0) {
            char *what = line + 5, *given = strchr(what, ';'), *put, *lines, *want;
            char extra[512];
            size_t ke = 0;
            Pg a, b;
            IcoXbVerdict v;
            IcoLegacyLocal lo;
            uint64_t stack[1];
            void *sec;
            size_t n = 0;
            int k, ok, to = -1;
            char *p;

            put = given != NULL ? strchr(given + 1, ';') : NULL;
            lines = put != NULL ? strchr(put + 1, ';') : NULL;
            want = lines != NULL ? strchr(lines + 1, ';') : NULL;
            CHECK(want != NULL, "a case line of five fields: %s", line);
            if (want == NULL) {
                continue;
            }
            *given++ = *put++ = *lines++ = *want++ = '\0';
            ok = strstr(want, "ok") != NULL;
            if (ok) {
                to = atoi(strstr(want, "ok") + 2);
            }
            extra[0] = '\0';
            for (p = lines; (p = strchr(p, ':')) != NULL; p++) {
                char *q = p;
                unsigned o, z;

                while (q > lines && q[-1] != ' ') {
                    q--;
                }
                if (sscanf(q, "%u:", &o) == 1 && p[1] == '-' && ke < sizeof extra) {
                    /* no size given: never exact */
                    ke += (size_t)snprintf(extra + ke, sizeof extra - ke, "%016x r " JT_KEY "\n",
                                           JT_BASE + o);
                } else if (sscanf(q, "%u:%u", &o, &z) == 2 && ke < sizeof extra) {
                    ke +=
                        (size_t)snprintf(extra + ke, sizeof extra - ke,
                                         "%016x %016x r .rodata.f FileManager.c\n", JT_BASE + o, z);
                }
            }
            if (pg_make(&a, 0x1000, 0x1100, PG_BSS, 0x13000) != 0) {
                pg_free(&a);
                break;
            }
            memcpy(a.mem + JT_BASE, rel, nrel);
            s_pg_extra = extra;
            k = pg_make(&b, 0x1200, 0x1300, PG_BSS + 0x400, 0x14000);
            s_pg_extra = NULL;
            if (k != 0) {
                pg_free(&a);
                pg_free(&b);
                break;
            }
            for (p = put; (p = strchr(p, ':')) != NULL; p++) {
                char *q = p;
                unsigned o;

                while (q > put && q[-1] != ' ') {
                    q--;
                }
                if (sscanf(q, "%u:", &o) == 1 && o < 0x200u) {
                    jt_hex(p + 1, b.mem + JT_BASE + o, 0x200u - o);
                }
            }
            lo.off = JT_BASE + sec_off;
            lo.size = sec_size;
            lo.hash = xxh3_64(rel + sec_off, sec_size);
            lo.ordinal = 0;
            lo.key = JT_KEY;
            stack[0] = a.lo + JT_BASE + word;
            sec = wp_save(&a, stack, 1, NULL, 0, &n);
            k = sec != NULL ? lc_check(sec, n, &b, &a, &lo, atoi(given) ? 1u : 0u, &v) : ICO_XB_BAD;
            if (ok) {
                CHECK(k == ICO_XB_OK &&
                          pg_xlate(&v, stack[0], 1) == b.lo + JT_BASE + (unsigned)to &&
                          v.locals == (atoi(given) ? 1u : 0u),
                      "%s: loads, the word at %lld: %d %u %s", what,
                      (long long)(pg_xlate(&v, stack[0], 1) - b.lo - JT_BASE), k, v.locals, v.why);
            } else {
                CHECK(k == ICO_XB_DATA && v.locals == 0, "%s: refused: %d %s", what, k, v.why);
            }
            cases++;
            ico_xb_verdict_free(&v);
            free(sec);
            pg_free(&a);
            pg_free(&b);
        }
    }
    fclose(f);
    CHECK(cases >= 8 && nrel > 0 && sec_size > 0, "the fixture's cases read (%u)", cases);
    printf("state_name: a word in a function's jump tables found by its section (%u cases, the "
           "gate's fixture)\n",
           cases);
}

/* A's record of one word on fiber 1's stack, its stats out (wp_save2's) */
static void *lc_save(const Pg *a, const uint64_t *stack, size_t *n, IcoXbStats *st)
{
    IcoXbProc p;
    IcoXbRefs *r;
    void *sec = NULL;

    memset(&p, 0, sizeof p);
    memset(st, 0, sizeof *st);
    p.tab = a->tab;
    wp_image(a, &p.image);
    p.game_lo[1] = a->lo + a->bss;
    p.game_hi[1] = p.game_lo[1] + PG_BSS_N;
    p.any_address = 1;
    p.judge_lo = 0x0000007400000000ull;
    *n = 0;
    r = ico_xb_begin(&p);
    if (r == NULL) {
        return NULL;
    }
    ico_xb_frames(r, 1);
    ico_xb_where(r, "fiber slot 0's stack");
    ico_xb_scan(r, stack, 8u, (uint64_t)(uintptr_t)stack, 1);
    ico_xb_frames(r, 0);
    CHECK(ico_xb_finish(r, &sec, n, st) == 0, "ico_xb_finish");
    return sec;
}

/* A build that names its compiler-private objects (tools/android_syms_lines.py
   relro's .rodata..L lines): a word inside one is saved as named data by its
   ordinal and contents even when its name is held once; a build that
   numbers it otherwise finds the one of its key with its bytes, two such
   refuse it, changed bytes refuse it. */
static void test_local_named(void)
{
    static const struct {
        const char *what;
        int b_kind; /* 0 at its ordinal, 1 numbered second, 2 two with its bytes, 3 changed */
        int ok;
        uint64_t to;
        const char *why;
    } c[] = {
        {"at its ordinal", 0, 1, WP_RO + 0x304u + 8u, NULL},
        {"numbered second here", 1, 1, WP_RO + 0x404u + 8u, NULL},
        {"two of its key with its bytes", 2, 0, 0, "is in more than one place"},
        {"its bytes changed", 3, 0, 0, "(number 1 of its name) changed"},
    };

    /* a .L object, and a function's jump tables (ICO_XB_JUMP_RULE) */
    static const char *const nm[] = {".rodata..Lswitch.table.f", ".rodata.f"};
    static const char *const key[] = {LC_KEY, "Packet.c:.rodata.f"};
    size_t i, j;

    for (j = 0; j < 2; j++)
        for (i = 0; i < sizeof c / sizeof c[0]; i++) {
            Pg a, b;
            IcoXbVerdict v;
            IcoXbStats st;
            uint64_t stack[1];
            char ea[256], eb[512];
            void *sec;
            size_t n = 0;
            int k;

            snprintf(ea, sizeof ea, "%016x %016x r %s Packet.c\n", LC_OLD, 24u, nm[j]);
            s_pg_extra = ea;
            k = pg_make(&a, 0x1000, 0x1100, PG_BSS, 0x13000);
            s_pg_extra = NULL;
            if (k != 0) {
                pg_free(&a);
                return;
            }
            memcpy(a.mem + LC_OLD, kLcTab, sizeof kLcTab);
            k = snprintf(eb, sizeof eb, "%016x %016x r %s Packet.c\n", WP_RO + 0x304u, 24u, nm[j]);
            if (c[i].b_kind == 1 || c[i].b_kind == 2) {
                k += snprintf(eb + k, sizeof eb - (size_t)k, "%016x %016x r %s Packet.c\n",
                              WP_RO + 0x404u, 24u, nm[j]);
            }
            if (c[i].b_kind == 2) {
                snprintf(eb + k, sizeof eb - (size_t)k, "%016x %016x r %s Packet.c\n",
                         WP_RO + 0x604u, 24u, nm[j]);
            }
            s_pg_extra = eb;
            k = pg_make(&b, 0x1200, 0x1300, PG_BSS + 0x400, 0x14000);
            s_pg_extra = NULL;
            if (k != 0) {
                pg_free(&a);
                pg_free(&b);
                return;
            }
            memcpy(b.mem + WP_RO + 0x304u, kLcTab, sizeof kLcTab);
            if (c[i].b_kind == 1 || c[i].b_kind == 2) {
                memset(b.mem + WP_RO + 0x304u, 0x11, sizeof kLcTab);
                memcpy(b.mem + WP_RO + 0x404u, kLcTab, sizeof kLcTab);
            }
            if (c[i].b_kind == 2) {
                memcpy(b.mem + WP_RO + 0x604u, kLcTab, sizeof kLcTab);
            }
            if (c[i].b_kind == 3) {
                b.mem[WP_RO + 0x304u + 16u] = 0x41;
            }
            stack[0] = a.lo + LC_OLD + 8u;
            sec = lc_save(&a, stack, &n, &st);
            CHECK(sec != NULL && st.data_masked == 1 && st.left == 0,
                  "%s %s: saved by its ordinal and contents though held once (%u by contents, %u "
                  "left)",
                  nm[j], c[i].what, st.data_masked, st.left);
            k = sec != NULL ? lc_check(sec, n, &b, &a, NULL, 0, &v) : ICO_XB_BAD;
            if (c[i].ok) {
                CHECK(k == ICO_XB_OK && v.data_masked == 1 &&
                          pg_xlate(&v, stack[0], 1) == b.lo + c[i].to,
                      "%s: loads, the word at 0x%llx: %d %s", c[i].what,
                      (unsigned long long)(pg_xlate(&v, stack[0], 1) - b.lo), k, v.why);
            } else {
                CHECK(k == ICO_XB_DATA && strstr(v.why, c[i].why) != NULL &&
                          strstr(v.why, key[j]) != NULL,
                      "%s: refused: %d %s", c[i].what, k, v.why);
            }
            ico_xb_verdict_free(&v);
            free(sec);
            pg_free(&a);
            pg_free(&b);
        }
    printf("state_name: a compiler-private object and a function's jump tables named by their "
           "ordinal and contents\n");
}

int main(void)
{
    test_sections();
    test_carry(LAY_ANDROID);
    test_carry(LAY_LINUX);
    test_carry(LAY_WINDOWS);
    test_refuse();
    test_unwind();
    test_hashed();
    test_kept_windows();
    test_index();
    test_format();
    test_layout();
    test_masked();
    test_pages();
    test_pages_plain();
    test_legacy();
    test_xlate();
    test_namesake();
    test_namesake_cases();
    test_legacy_judge();
    test_window_page();
    test_page_split();
    test_page_place();
    test_page_cold();
    test_after_call();
    test_moved();
    test_piece();
    test_grown();
    test_was();
    test_literal();
    test_local();
    test_jump();
    test_local_named();
    return ico_check_summary("state_name");
}
