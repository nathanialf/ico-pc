/* state_replaced_test.c: the state the Quick save shortcut replaces in slot 1
 * (state_file.h ico_state_file_keep_old, state_rules.h
 * ico_state_swap_replaced), in the folder given: a write that keeps the old
 * file, byte for byte, one that does not, one that fails (both files as they
 * were); the swap there and back with the pictures, with an empty slot, with
 * nothing kept.  The [dev] load value's three fields.  CPU only. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../test/ico_check.h"
#include "host_fs.h"
#include "state.h"
#include "state_file.h"
#include "state_rules.h"

static char s_dir[512];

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
    static const char *const n[] = {"slot1.ics", "slot1.png", "slot1-replaced.ics",
                                    "slot1-replaced.png"};
    for (size_t i = 0; i < sizeof n / sizeof n[0]; i++) {
        (void)ico_remove(at(n[i]));
    }
}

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
    testParse();
    return ico_check_summary("state_replaced");
}
