/* state_replaced_test.c: the state the Quick save shortcut replaces in slot 1
 * (state_file.h ico_state_file_keep_old, state_rules.h
 * ico_state_swap_replaced), in the folder given: a write that keeps the old
 * file, byte for byte, one that does not, one that fails (both files as they
 * were); the swap there and back with the pictures, with an empty slot, with
 * nothing kept.  Every file move that can fail, failed in turn, and the
 * program ended at every step (the calls after it do nothing): both states
 * are still there, and ico_state_swap_recover puts them where they belong.
 * The two files are compiled in with ico_rename_replace as the test's own.
 * The [dev] load value's three fields.  CPU only. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../test/ico_check.h"
#include "host_fs.h"
#include "state.h"
#include "state_file.h"
#include "state_rules.h"

static char s_dir[512];

/* the renames, in the order made: the s_fail'th fails (0 none), with s_dead
   everything from it on does (the program ended there) */
#undef ico_rename_replace
int ico_rename_replace(const char *from, const char *to);
int test_rename_replace(const char *from, const char *to);
int test_remove(const char *path);
static int s_renames, s_fail, s_fail2, s_dead;

static int dead(void)
{
    return s_dead && s_fail != 0 && s_renames >= s_fail;
}

int test_rename_replace(const char *from, const char *to)
{
    s_renames++;
    if (dead() || s_renames == s_fail || s_renames == s_fail2) {
        return -1;
    }
    return ico_rename_replace(from, to);
}

#undef ico_remove
int ico_remove(const char *path);

int test_remove(const char *path)
{
    return dead() ? -1 : ico_remove(path);
}

static void failAt(int n, int ended)
{
    s_renames = 0;
    s_fail = n;
    s_fail2 = 0;
    s_dead = ended;
}

static const char *at(const char *name)
{
    static char p[2][700];
    static int k;
    k ^= 1;
    snprintf(p[k], sizeof p[k], "%s/%s", s_dir, name);
    return p[k];
}

static size_t readAll(const char *name, char *buf, size_t n)
{
    FILE *f = fopen(at(name), "rb");
    size_t got = 0;
    if (f != NULL) {
        got = fread(buf, 1, n, f);
        fclose(f);
    }
    return got;
}

static int is(const char *name, const char *want)
{
    char b[64];
    const size_t n = readAll(name, b, sizeof b - 1);
    b[n] = '\0';
    return want == NULL ? n == 0 : strcmp(b, want) == 0;
}

static void put(const char *name, const char *text)
{
    FILE *f = fopen(at(name), "wb");
    if (f != NULL) {
        fputs(text, f);
        fclose(f);
    }
}

static void clean(void)
{
    static const char *const n[] = {"slot1.ics",          "slot1.png",         "slot1-replaced.ics",
                                    "slot1-replaced.png", "slot1.ics.tmp",     "slot1.ics.swap.tmp",
                                    "slot1.png.swap.tmp", "slot1.png.keep.tmp"};
    for (size_t i = 0; i < sizeof n / sizeof n[0]; i++) {
        (void)ico_remove(at(n[i]));
    }
}

static int s_keptOld; /* the last write's kept_old */

static IcoStateResult save(const char *path, unsigned char v)
{
    static unsigned char bytes[4096];
    static IcoStateHeader h;
    IcoStateSection s;
    IcoStateWriteResult w;

    memset(bytes, v, sizeof bytes);
    ico_state_header_init(&h, "test");
    memset(&s, 0, sizeof s);
    s.name = "x";
    s.data = bytes;
    s.bytes = sizeof bytes;
    if (ico_state_file_write(path, &h, &s, 1) != ICO_STATE_OK) {
        return ICO_STATE_IO;
    }
    (void)ico_state_file_flush(&w);
    s_keptOld = w.kept_old;
    return w.result;
}

static void testWrite(void)
{
    static char a[8192], b[8192];

    clean();
    ico_state_file_keep_old(at("slot1-replaced.ics"));
    CHECK(save(at("slot1.ics"), 1) == ICO_STATE_OK && is("slot1-replaced.ics", NULL),
          "an empty slot: nothing to keep");
    const size_t n = readAll("slot1.ics", a, sizeof a);
    ico_state_file_keep_old(at("slot1-replaced.ics"));
    CHECK(save(at("slot1.ics"), 2) == ICO_STATE_OK, "over it");
    CHECK(n > 0 && readAll("slot1-replaced.ics", b, sizeof b) == n && memcmp(a, b, n) == 0,
          "the old one is kept, every byte");
    CHECK(readAll("slot1.ics", b, sizeof b) > 0 && memcmp(a, b, n) != 0, "the slot has the new");
    CHECK(save(at("slot1.ics"), 3) == ICO_STATE_OK &&
              readAll("slot1-replaced.ics", b, sizeof b) == n && memcmp(a, b, n) == 0,
          "asked for one write alone: the page's save leaves it");
    ico_state_file_keep_old(at("slot1-replaced.ics"));
    CHECK(save(at("no-folder/slot1.ics"), 4) != ICO_STATE_OK &&
              readAll("slot1-replaced.ics", b, sizeof b) == n && memcmp(a, b, n) == 0,
          "a write that fails moves nothing");
    CHECK(save(at("slot1.ics"), 5) == ICO_STATE_OK &&
              readAll("slot1-replaced.ics", b, sizeof b) == n && memcmp(a, b, n) == 0,
          "and is not remembered for the next");
}

static void testSwap(void)
{
    clean();
    put("slot1.ics", "new");
    put("slot1.png", "new picture");
    CHECK(ico_state_swap_replaced(s_dir, 1) == -1 && is("slot1.ics", "new") &&
              is("slot1.png", "new picture"),
          "nothing kept: as it was");
    put("slot1-replaced.ics", "old");
    CHECK(ico_state_swap_replaced(s_dir, 1) == 0 && is("slot1.ics", "old") &&
              is("slot1-replaced.ics", "new"),
          "changed places");
    CHECK(is("slot1.png", NULL) && is("slot1-replaced.png", "new picture"),
          "each with its picture, or none");
    CHECK(ico_state_swap_replaced(s_dir, 1) == 0 && is("slot1.ics", "new") &&
              is("slot1.png", "new picture") && is("slot1-replaced.ics", "old") &&
              is("slot1-replaced.png", NULL),
          "and back");
    (void)ico_remove(at("slot1.ics"));
    CHECK(ico_state_swap_replaced(s_dir, 1) == 0 && is("slot1.ics", "old") &&
              is("slot1-replaced.ics", NULL),
          "an empty slot takes it");
    clean();
}

/* a Quick save's write whose moves fail */
static void testWriteFails(void)
{
    static char a[8192], b[8192];
    size_t n;

    clean();
    failAt(0, 0);
    CHECK(save(at("slot1.ics"), 1) == ICO_STATE_OK && !s_keptOld, "the slot's state, none kept");
    n = readAll("slot1.ics", a, sizeof a);
    /* the new one's rename fails: the old one is back in the slot */
    ico_state_file_keep_old(at("slot1-replaced.ics"));
    failAt(2, 0);
    CHECK(save(at("slot1.ics"), 2) != ICO_STATE_OK && !s_keptOld, "the write fails");
    CHECK(readAll("slot1.ics", b, sizeof b) == n && memcmp(a, b, n) == 0 &&
              is("slot1-replaced.ics", NULL),
          "and the slot has the state it had, every byte");
    /* the old one cannot be moved: the save goes on and says so */
    ico_state_file_keep_old(at("slot1-replaced.ics"));
    failAt(1, 0);
    CHECK(save(at("slot1.ics"), 3) == ICO_STATE_OK && !s_keptOld, "saved, and not kept");
    CHECK(is("slot1-replaced.ics", NULL), "nothing there");
    ico_state_file_keep_old(at("slot1-replaced.ics"));
    failAt(0, 0);
    CHECK(save(at("slot1.ics"), 4) == ICO_STATE_OK && s_keptOld, "kept: said too");
    /* a write refused before it starts does not leave its place to the next */
    {
        IcoStateHeader h;
        ico_state_header_init(&h, "test");
        ico_state_file_keep_old(at("slot1-replaced.ics"));
        n = readAll("slot1-replaced.ics", a, sizeof a);
        CHECK(ico_state_file_write(NULL, &h, NULL, 0) != ICO_STATE_OK, "a bad argument");
        CHECK(save(at("slot1.ics"), 5) == ICO_STATE_OK && !s_keptOld &&
                  readAll("slot1-replaced.ics", b, sizeof b) == n && memcmp(a, b, n) == 0,
              "the next write keeps nothing");
    }
    clean();
}

static void two(void)
{
    clean();
    put("slot1.ics", "new");
    put("slot1.png", "new picture");
    put("slot1-replaced.ics", "old");
    put("slot1-replaced.png", "old picture");
}

/* the two states and pictures, in one order or the other, and nothing else */
static int whole(void)
{
    const int as = is("slot1.ics", "new") && is("slot1-replaced.ics", "old");
    const int turned = is("slot1.ics", "old") && is("slot1-replaced.ics", "new");
    return (as || turned) && is("slot1.ics.swap.tmp", NULL) && is("slot1.png.swap.tmp", NULL);
}

static int pictured(void)
{
    const int as = is("slot1.ics", "new");
    return is("slot1.png", as ? "new picture" : "old picture") &&
           is("slot1-replaced.png", as ? "old picture" : "new picture");
}

static void testCut(void)
{
    /* one move fails: nothing has moved, or it all has */
    for (int k = 1; k <= 3; k++) {
        two();
        failAt(k, 0);
        CHECK(ico_state_swap_replaced(s_dir, 1) == -2 && is("slot1.ics", "new") && whole() &&
                  pictured(),
              "move %d of the states fails: as they were", k);
    }
    /* the last move and its way back fail: put right by the next call */
    two();
    failAt(3, 0);
    s_fail2 = 4;
    CHECK(ico_state_swap_replaced(s_dir, 1) == -2 && is("slot1.ics.swap.tmp", "new"),
          "left between the two");
    failAt(0, 0);
    CHECK(ico_state_swap_recover(s_dir, 1) == 1 && whole() && pictured() && is("slot1.ics", "old"),
          "put back at the next start");
    /* the program ends at every step */
    for (int k = 1; k <= 6; k++) {
        two();
        failAt(k, 1);
        (void)ico_state_swap_replaced(s_dir, 1);
        failAt(0, 0);
        (void)ico_state_swap_recover(s_dir, 1);
        CHECK(whole(), "ended at move %d: both states in their places", k);
        CHECK(k == 4 || pictured(), "ended at move %d: with their pictures", k);
        CHECK(ico_state_swap_recover(s_dir, 1) == 0, "once");
    }
    /* both places taken: a third state is left, and no swap goes over it */
    two();
    put("slot1.ics.swap.tmp", "third");
    CHECK(ico_state_swap_recover(s_dir, 1) == -1 && ico_state_swap_replaced(s_dir, 1) == -2 &&
              is("slot1.ics.swap.tmp", "third") && is("slot1.ics", "new") &&
              is("slot1-replaced.ics", "old"),
          "three states: all three stay");
    /* a Quick save ended between its two moves */
    clean();
    put("slot1-replaced.ics", "old");
    put("slot1.ics.tmp", "half");
    put("slot1.png.keep.tmp", "old picture");
    put("slot1.png", "new picture");
    CHECK(ico_state_swap_recover(s_dir, 1) == 1 && is("slot1.ics", "old") &&
              is("slot1.png", "old picture"),
          "the slot has its state and picture again");
    /* ended after them, its picture still aside */
    clean();
    put("slot1.ics", "new");
    put("slot1.png", "new picture");
    put("slot1-replaced.ics", "old");
    put("slot1.png.keep.tmp", "old picture");
    CHECK(ico_state_swap_recover(s_dir, 1) == 1 && whole() && pictured(), "the picture follows");
    /* an emptied slot with a kept state is nothing cut short */
    clean();
    put("slot1-replaced.ics", "old");
    CHECK(ico_state_swap_recover(s_dir, 1) == 0 && is("slot1-replaced.ics", "old"), "left alone");
    /* a deleted slot takes all of it */
    two();
    put("slot1.ics.swap.tmp", "third");
    ico_state_slot_clear(s_dir, 1);
    CHECK(is("slot1-replaced.ics", NULL) && is("slot1-replaced.png", NULL) &&
              is("slot1.ics.swap.tmp", NULL),
          "cleared");
    clean();
}

/* the replaced state's picture, by how the save ended */
static void testPicture(void)
{
    two();
    CHECK(ico_state_picture_aside(s_dir, 1, ICO_STATE_PICTURE_ASIDE) == 0 &&
              is("slot1.png", NULL) && is("slot1-replaced.png", "old picture"),
          "aside: what an earlier save kept is untouched until this one is done");
    put("slot1.png", "newest");
    (void)ico_state_picture_aside(s_dir, 1, ICO_STATE_PICTURE_BACK);
    CHECK(is("slot1.png", "new picture"), "the save failed: the slot's own again");
    (void)ico_state_picture_aside(s_dir, 1, ICO_STATE_PICTURE_ASIDE);
    put("slot1.png", "newest");
    (void)ico_state_picture_aside(s_dir, 1, ICO_STATE_PICTURE_KEPT);
    CHECK(is("slot1.png", "newest") && is("slot1-replaced.png", "new picture"), "kept with it");
    (void)ico_state_picture_aside(s_dir, 1, ICO_STATE_PICTURE_ASIDE);
    (void)ico_state_picture_aside(s_dir, 1, ICO_STATE_PICTURE_GONE);
    CHECK(is("slot1.png", NULL) && is("slot1-replaced.png", "new picture") &&
              is("slot1.png.keep.tmp", NULL),
          "not kept: gone, another state's stays with its own");
    (void)ico_state_picture_aside(s_dir, 1, ICO_STATE_PICTURE_ASIDE);
    (void)ico_state_picture_aside(s_dir, 1, ICO_STATE_PICTURE_KEPT);
    CHECK(is("slot1-replaced.png", NULL), "a state without one: no other's beside it");
    clean();
}

static void testParse(void)
{
    unsigned int t = 9, b = 9;
    int s = 9;

    CHECK(ico_state_parse_load_at("700:1", &t, &s, &b) == 0 && t == 700 && s == 1 && b == 0,
          "two fields");
    CHECK(ico_state_parse_load_at("700:1:455", &t, &s, &b) == 0 && t == 700 && s == 1 && b == 455,
          "three");
    CHECK(ico_state_parse_load_at("700:1:x", &t, &s, &b) == -1 && t == 0 && s == 0 && b == 0,
          "a bad third");
    CHECK(ico_state_parse_load_at("7a:1:455", &t, &s, &b) == -1 && t == 0 && s == 0 && b == 0,
          "a bad first");
}

int main(int argc, char **argv)
{
    snprintf(s_dir, sizeof s_dir, "%s", argc > 1 ? argv[1] : ".");
    testWrite();
    testSwap();
    testWriteFails();
    testCut();
    testPicture();
    testParse();
    return ico_check_summary("state_replaced");
}
