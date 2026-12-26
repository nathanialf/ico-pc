/*
 * port/platform/test/state_legacy_test.c
 *
 * The committed legacy tables (port/state_legacy, issue 217) read by the
 * loader the game uses (state_legacy.c): every table the index names loads,
 * its counts are its manifest's, its code hashes lie in address order under
 * the current code hash rules, and its symbol file places at an image the
 * way an earlier version's state gives one.  The index's lookup by
 * platform and commit (the release, the rc, another platform, an unknown
 * commit), a table that is missing a file, one whose file is cut short, and
 * one of the first format (no text_index line: its runs do not say where a
 * literal starts), refused by name.
 * The argument is the tables' folder in the source tree; no build output,
 * no game.
 */
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../test/ico_check.h"
#include "code_hash.h"
#include "state_legacy.h"
#include "state_syms.h"

typedef struct Dir {
    const char *root;
    const char *drop; /* a path the reader says is missing, or NULL */
    const char *cut;  /* a path the reader returns half of, or NULL */
    int apk;          /* as Android's APK: no asset ends in .gz (packaging un-gzips them) */
    int old_index;    /* every manifest.txt without its text_index line (the first format) */
    int add_jumps;    /* every manifest.txt lists a jumps.z, the reader's own (kJumps) */
} Dir;

/* a jumps.z of one row, ahead of every object of a table (no committed table keeps one):
   a raw deflate stream of one stored block */
#define JUMPS_ROW "10 4 0 0 test.c:.rodata.f\n"

static int ends_with(const char *s, const char *tail)
{
    return strlen(s) >= strlen(tail) && strcmp(s + strlen(s) - strlen(tail), tail) == 0;
}

/* `head` (n0 bytes, freed) with `tail` after it; NULL when out of memory */
static void *joined(void *head, size_t n0, const char *tail, size_t n1)
{
    char *b = (char *)realloc(head, n0 + n1);

    if (b == NULL) {
        free(head);
        return NULL;
    }
    memcpy(b + n0, tail, n1);
    return b;
}

static int dir_read(void *user, const char *path, void **data, size_t *n, char *err, size_t err_n)
{
    const Dir *d = (const Dir *)user;
    char full[1024];
    FILE *f;
    long len;
    void *b;

    if (d->drop != NULL && strcmp(path, d->drop) == 0) {
        snprintf(err, err_n, "dropped by the test");
        return -1;
    }
    if (d->apk && strlen(path) > 3 && strcmp(path + strlen(path) - 3, ".gz") == 0) {
        snprintf(err, err_n, "an APK holds no .gz asset (its packaging un-gzips and renames it)");
        return -1;
    }
    if (d->add_jumps && ends_with(path, "/jumps.z")) {
        const size_t len_row = sizeof JUMPS_ROW - 1;
        unsigned char *z = (unsigned char *)malloc(5);

        if (z == NULL) {
            return -1;
        }
        z[0] = 1; /* the last block, stored: its length and the length's complement */
        z[1] = (unsigned char)len_row;
        z[2] = 0;
        z[3] = (unsigned char)~len_row;
        z[4] = 0xff;
        *data = joined(z, 5, JUMPS_ROW, len_row);
        *n = 5 + len_row;
        if (d->cut != NULL && strcmp(path, d->cut) == 0) {
            *n /= 2;
        }
        return *data != NULL ? 0 : -1;
    }
    snprintf(full, sizeof full, "%s/%s", d->root, path);
    f = fopen(full, "rb");
    if (f == NULL) {
        snprintf(err, err_n, "%s", strerror(errno));
        return -1;
    }
    if (fseek(f, 0, SEEK_END) != 0 || (len = ftell(f)) < 0 || fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return -1;
    }
    b = malloc(len > 0 ? (size_t)len : 1);
    if (b == NULL || fread(b, 1, (size_t)len, f) != (size_t)len) {
        free(b);
        fclose(f);
        return -1;
    }
    fclose(f);
    *data = b;
    *n = (size_t)len;
    if (d->cut != NULL && strcmp(path, d->cut) == 0) {
        *n = (size_t)len / 2;
    }
    if (d->add_jumps && ends_with(path, "/manifest.txt")) {
        static const char line[] = "file jumps.z 0 0\n";

        *data = joined(b, *n, line, sizeof line - 1);
        if (*data == NULL) {
            return -1;
        }
        *n += sizeof line - 1;
    }
    if (d->old_index && strlen(path) > 13 &&
        strcmp(path + strlen(path) - 13, "/manifest.txt") == 0) {
        char *s = (char *)b, *l = NULL, *e;
        size_t i;

        for (i = 0; i + 11 <= *n; i++) {
            if ((i == 0 || s[i - 1] == '\n') && memcmp(s + i, "text_index ", 11) == 0) {
                l = s + i;
                break;
            }
        }
        if (l != NULL) {
            e = (char *)memchr(l, '\n', *n - (size_t)(l - s));
            e = e != NULL ? e + 1 : s + *n;
            memmove(l, e, *n - (size_t)(e - s));
            *n -= (size_t)(e - l);
        }
    }
    return 0;
}

/* the manifest's value of `key` (its first number), or -1 */
static long manifest_num(const Dir *d, const char *name, const char *key)
{
    char path[256];
    void *m = NULL;
    size_t n = 0;
    long v = -1;
    char *t, *p;

    snprintf(path, sizeof path, "%s/manifest.txt", name);
    char err[160];

    if (dir_read((void *)d, path, &m, &n, err, sizeof err) != 0) {
        return -1;
    }
    t = (char *)malloc(n + 1);
    if (t != NULL) {
        memcpy(t, m, n);
        t[n] = '\0';
        for (p = strtok(t, "\n"); p != NULL; p = strtok(NULL, "\n")) {
            if (strncmp(p, key, strlen(key)) == 0 && p[strlen(key)] == ' ') {
                v = strtol(p + strlen(key) + 1, NULL, 10);
            }
        }
    }
    free(t);
    free(m);
    return v;
}

/* every function the version's symbol file cuts (state_syms.c, as the
   loader places it at an image) has its row in the table's code hashes */
/* 1 when the manifest has a line starting with `key` and a space */
static int manifest_has(const Dir *d, const char *name, const char *key)
{
    char path[256], err[160];
    void *m = NULL;
    size_t n = 0, i, k = strlen(key);
    int hit = 0;

    snprintf(path, sizeof path, "%s/manifest.txt", name);
    if (dir_read((void *)d, path, &m, &n, err, sizeof err) != 0) {
        return 0;
    }
    for (i = 0; i + k < n && !hit; i++) {
        hit = (i == 0 || ((char *)m)[i - 1] == '\n') && memcmp((char *)m + i, key, k) == 0 &&
              ((char *)m)[i + k] == ' ';
    }
    free(m);
    return hit;
}

/* its ADRPs' verdicts (carry.z): loaded, a row per code hash, a judged row
   answering for its own count of ADRPs and refusing another */
static void check_carry(const char *name, const IcoLegacyTable *t)
{
    size_t i, judged = 0, with = 0;

    CHECK(t->carry != NULL && t->carry_n != NULL && t->carry_at != NULL,
          "%s: its ADRPs' verdicts (carry.z) load", name);
    if (t->carry == NULL) {
        return;
    }
    for (i = 0; i < t->n_hash; i++) {
        judged += t->carry_n[i] != ICO_LEGACY_UNJUDGED;
        if (t->carry_n[i] != ICO_LEGACY_UNJUDGED && t->carry_n[i] > 0) {
            const int c = ico_legacy_carried(t, t->hash[3 * i], 0, t->carry_n[i]);

            with += c == 0 || c == 1;
            CHECK(ico_legacy_carried(t, t->hash[3 * i], 0, t->carry_n[i] + 1u) == -1,
                  "%s: another count of ADRPs is not judged", name);
        }
    }
    CHECK(judged + 2 >= t->n_hash && with > 1000, "%s: %zu of %zu functions judged, %zu with ADRPs",
          name, judged, t->n_hash, with);
}

/* the table's symbol file as the load places it: every function it cuts has
   its hashes; an earlier release's namesakes file (t->namesakes_only) holds
   functions of a repeated name and the anchor alone */
static void check_rows(const char *name, const IcoLegacyTable *t)
{
    IcoSymTabEnv env;
    IcoSymTab *st;
    char why[200];
    size_t i;

    /* placed where an Android state's ranges put an image */
    memset(&env, 0, sizeof env);
    env.image_lo = 0x0000007768720000ull;
    env.image_hi = env.image_lo + 0x3000000u;
    env.text_lo = env.image_lo;
    env.text_hi = env.image_hi;
    env.arch = ICO_CODE_A64;
    st = ico_legacy_symtab(t, &env, why, sizeof why);
    CHECK(st != NULL && st->n_unit > (t->namesakes_only ? 400u : 10000u) && st->code_from,
          "%s: its symbol file places at an image (%s)", name, st != NULL ? "" : why);
    if (st != NULL && t->namesakes_only) {
        size_t lone = 0;

        for (i = 0; i < st->n_unit; i++) {
            lone += st->unit[i].unique &&
                    strcmp(ico_symtab_name(st, st->unit[i].name), "ico_diag_init") != 0;
        }
        CHECK(lone < st->n_unit / 10,
              "%s: its namesakes file holds functions of a repeated name (%zu of %zu held once: "
              "a symbol at one of their addresses)",
              name, lone, st->n_unit);
    }
    if (st != NULL) {
        size_t hit = 0;

        for (i = 0; i < st->n_unit; i++) {
            const uint64_t off = st->unit[i].start - env.image_lo;
            size_t a = 0, b = t->n_hash;

            while (a < b) {
                const size_t mid = a + (b - a) / 2;

                if (t->hash[3 * mid] < off) {
                    a = mid + 1;
                } else {
                    b = mid;
                }
            }
            hit += a < t->n_hash && t->hash[3 * a] == off;
        }
        CHECK(hit == st->n_unit, "%s: every function the table cuts has its hashes (%zu of %zu)",
              name, hit, st->n_unit);
    }
    ico_symtab_free(st);
}

/* a table of format 3 records (v0.11.9 and later): its code hashes alone,
   under the records' rules 2 and the current rules; where it keeps its
   symbol file (the newest release's, which the package gate reads), that
   file cuts every function it hashes */
/* the functions a paused thread can sit in (frames.z, the load's leftover
   rule), v0.12.8's: the fiber switch and both thStart, whose hashes are alike;
   no copy of bionic's inline snprintf.  A table without the file says nothing */
static void check_frames(const Dir *d)
{
    char why[200];
    IcoLegacyTable *t = ico_legacy_load(dir_read, (void *)d, "v0.12.8-android", why, sizeof why);
    IcoLegacyTable *p = ico_legacy_load(dir_read, (void *)d, "v0.12.7-android", why, sizeof why);
    IcoLegacyTable *o = ico_legacy_load(dir_read, (void *)d, "v0.12.4-android", why, sizeof why);
    IcoSymTab *tab;
    IcoSymTabEnv e;
    size_t i, yield = 0, th = 0, sn = 0, sn_held = 0, held = 0;

    CHECK(t != NULL && t->holds != NULL && p != NULL && p->holds != NULL && o != NULL &&
              o->holds == NULL,
          "v0.12.8's and v0.12.7's tables say where a thread can sit, v0.12.4's does not");
    memset(&e, 0, sizeof e);
    e.image_lo = e.text_lo = 0x7000000000ull;
    e.image_hi = e.text_hi = e.image_lo + 0x10000000u;
    e.arch = ICO_CODE_A64;
    tab = t != NULL && t->holds != NULL ? ico_legacy_symtab(t, &e, why, sizeof why) : NULL;
    CHECK(tab != NULL && tab->n_unit == t->n_hash, "its functions, one a row: %s", why);
    for (i = 0; tab != NULL && i < tab->n_unit && i < t->n_hash; i++) {
        const char *nm = ico_symtab_name(tab, tab->unit[i].name);

        held += t->holds[i];
        yield += strcmp(nm, "ico_fiber_yield") == 0 && t->holds[i];
        th += strcmp(nm, "thStart") == 0 && t->holds[i];
        if (strncmp(nm, "_ZL8snprintf", 12) == 0) {
            sn++;
            sn_held += t->holds[i];
        }
    }
    CHECK(yield == 1 && th == 2 && sn == 504 && sn_held == 0 && held > 5000 && held < 10000,
          "%zu functions a thread can sit in, the yield %zu, thStart %zu, snprintf %zu of %zu",
          held, yield, th, sn_held, sn);
    ico_symtab_free(tab);
    ico_legacy_free(t);
    ico_legacy_free(p);
    ico_legacy_free(o);
}

/* 11 words v0.12.7's states can hold (their offsets from its image's start),
   each inside a compiler-private object: the bytes around them occur more
   than once in v0.12.8's read-only data, so only v0.12.7's own locals.z lets
   the load find them there.  Each lies in an object that v0.12.8's table
   (now) has with the same name, number, size and contents, which is what the
   load's object rule asks (state_xbuild.c ico_xb_local_find) */
static void check_held_objects(const Dir *d, const IcoLegacyLocals *now)
{
    static const uint32_t word[] = {0x41bf0cu, 0x41c7e4u, 0x41e2bau, 0x41e322u,
                                    0x41e390u, 0x4208ecu, 0x42091cu, 0x420934u,
                                    0x4209f4u, 0x420a00u, 0x420a30u};
    const size_t n_word = sizeof word / sizeof word[0];
    IcoLegacyLocals was;
    char why[200] = "";
    const long n = ico_legacy_locals(dir_read, (void *)d, "v0.12.7-android", &was, why, sizeof why);
    size_t i, j, k, refused = 0;

    CHECK(n == 494 + 67, "v0.12.7-android: keeps its 494 objects and 67 jump tables (%ld: %s)", n,
          n < 0 ? why : "");
    for (i = 0; i < n_word; i++) {
        int found = 0;

        for (j = 0; j < was.n; j++) {
            const IcoLegacyLocal *o = &was.row[j];

            if (word[i] < o->off || word[i] >= o->off + o->size) {
                continue;
            }
            for (k = 0; k < now->n; k++) {
                const IcoLegacyLocal *w = &now->row[k];

                found |= w->size == o->size && w->hash == o->hash && w->ordinal == o->ordinal &&
                         strcmp(w->key, o->key) == 0;
            }
        }
        refused += !found;
    }
    CHECK(refused == 0,
          "v0.12.7's held words inside an object, against v0.12.8: %zu of %zu refused", refused,
          n_word);
    ico_legacy_locals_free(&was);
}

static void check_table3(const Dir *d, const char *name, const char *commit)
{
    char why[200], found[64];
    IcoLegacyTable *t;
    size_t i, differ = 0;
    int sorted = 1;

    CHECK(ico_legacy_find(dir_read, (void *)d, "android-arm64", commit, found, sizeof found) == 1 &&
              strcmp(found, name) == 0,
          "%s: the index finds it by %s", name, commit);
    t = ico_legacy_load(dir_read, (void *)d, name, why, sizeof why);
    CHECK(t != NULL, "%s loads: %s", name, t != NULL ? "" : why);
    if (t == NULL) {
        return;
    }
    CHECK(t->record == 3 && t->verify_rules == 2 && t->hash_rules == ICO_CODE_HASH_RULES &&
              t->n_run == 0,
          "%s: format 3 records' hashes, rules %d and %d, no texts", name, t->verify_rules,
          t->hash_rules);
    CHECK((long)t->n_hash == manifest_num(d, name, "hashes") && t->n_hash > 10000,
          "%s: %zu code hashes, as its manifest says", name, t->n_hash);
    for (i = 1; i < t->n_hash; i++) {
        sorted &= t->hash[3 * i] > t->hash[3 * (i - 1)];
    }
    for (i = 0; i < t->n_hash; i++) {
        differ += t->hash[3 * i + 1] != t->hash[3 * i + 2];
    }
    CHECK(sorted, "%s: the code hashes in address order", name);
    check_carry(name, t);
    CHECK(differ > 0 && differ < t->n_hash / 100,
          "%s: %zu functions hash apart under rules 2 and 3 (a few: the rules changed little)",
          name, differ);
    /* the symbol file as the load reads it (ico_legacy_load: syms.gzip
       and syms.gzip.1 when the manifest lists it), never put together
       here: the namesake rule's ico_legacy_symtab reads the table's own */
    if (manifest_has(d, name, "file " ICO_LEGACY_NAMESAKES)) {
        /* an earlier release's: the part of its symbol file the namesake
           rule reads */
        CHECK(t->syms != NULL && t->syms_n > 0 && t->namesakes_only,
              "%s: its namesakes file loads with the table", name);
        if (t->syms != NULL) {
            check_rows(name, t);
        }
    } else if (!manifest_has(d, name, "file " ICO_LEGACY_SYMS)) {
        /* a table of the code hashes alone (a release candidate's) */
        CHECK(t->syms == NULL, "%s: no symbol file listed, none loaded", name);
    } else {
        CHECK(t->syms != NULL && t->syms_n > 0, "%s: its symbol file loads with the table", name);
        if (t->syms != NULL) {
            check_rows(name, t);
        }
    }
    printf("state_legacy: %s: format 3 records, %zu code hashes, %zu apart under rules 2 and %d\n",
           name, t->n_hash, differ, ICO_CODE_HASH_RULES);
    ico_legacy_free(t);
}

static void check_table(const Dir *d, const char *name, const char *platform, const char *commit)
{
    char why[200], found[64];
    IcoLegacyTable *t;
    size_t i;
    int sorted = 1;

    CHECK(ico_legacy_find(dir_read, (void *)d, platform, commit, found, sizeof found) == 1 &&
              strcmp(found, name) == 0,
          "%s: the index finds it by %s %s", name, platform, commit);
    t = ico_legacy_load(dir_read, (void *)d, name, why, sizeof why);
    CHECK(t != NULL, "%s loads: %s", name, t != NULL ? "" : why);
    if (t == NULL) {
        return;
    }
    CHECK(strcmp(t->commit, commit) == 0, "%s: its manifest's commit %s", name, t->commit);
    CHECK((long)t->n_hash == manifest_num(d, name, "hashes") && t->n_hash > 1000,
          "%s: %zu code hashes, as its manifest says", name, t->n_hash);
    CHECK((long)t->n_run == manifest_num(d, name, "texts") && t->n_run > 1000,
          "%s: %zu text runs, as its manifest says", name, t->n_run);
    CHECK(t->record == 2 && t->verify_rules == 1 &&
              (t->hash_rules == ICO_CODE_HASH_RULES ||
               (t->hash_rules == 2 && manifest_has(d, name, "hash_rules_kept"))),
          "%s: format 2 records' hashes, rules 1 and %d (an earlier rules' table says why it "
          "was kept)",
          name, t->hash_rules);
    for (i = 1; i < t->n_hash; i++) {
        sorted &= t->hash[3 * i] > t->hash[3 * (i - 1)];
    }
    CHECK(sorted, "%s: the code hashes in address order", name);
    CHECK(t->ro_hi > t->ro_lo && t->n_run > 0 && t->run[0] >= t->ro_lo &&
              (uint64_t)t->run[2 * (t->n_run - 1)] + t->run[2 * (t->n_run - 1) + 1] <= t->ro_hi,
          "%s: its text runs inside its .rodata", name);
    {
        uint64_t lo = 0, hi = 0;
        const uint32_t off = t->run[2 * (t->n_run / 2)];
        int ls = -1;
        long nls = 0;

        CHECK(ico_legacy_run(t, off, &lo, &hi, &ls) == 1 && lo == off &&
                  t->ro[off - t->ro_lo + (hi - lo) - 1] == 0 && ls == t->lstart[t->n_run / 2],
              "%s: a run found by its start ends in a zero byte, its literal-start flag given",
              name);
        for (i = 0; i < t->n_run; i++) {
            nls += t->lstart[i] != 0;
        }
        CHECK(nls == manifest_num(d, name, "lstarts") && nls > 0 && nls < (long)t->n_run,
              "%s: %ld runs start a literal, as its manifest says", name, nls);
    }
    check_carry(name, t);
    check_rows(name, t);
    ico_legacy_free(t);
}

int main(int argc, char **argv)
{
    Dir d;
    char why[200], found[64];
    IcoLegacyTable *t;

    if (argc < 2) {
        fprintf(stderr, "usage: state_legacy_test <port/state_legacy>\n");
        return 2;
    }
    memset(&d, 0, sizeof d);
    d.root = argv[1];
    d.apk = 1; /* every table loads by the names an APK keeps */
    check_table(&d, "v0.11.7-android", "android-arm64", "v0.11.6-183-g66d9d0dcba");
    check_table(&d, "v0.11.8-android", "android-arm64", "v0.11.7-68-gaeb00e6100");
    check_table(&d, "v0.11.8-rc4-android", "android-arm64", "v0.11.7-66-gaf8507442c");
    check_table3(&d, "v0.11.9-android", "v0.11.8-68-g96fd7c099a");
    check_table3(&d, "v0.11.10-android", "v0.11.9-6-ge9bcc9d3ef");
    check_table3(&d, "v0.11.11-android", "v0.11.10-23-g4832c07665");
    check_table3(&d, "v0.11.12-android", "v0.11.11-29-ga42959af67");
    check_table3(&d, "v0.11.13-android", "v0.11.12-69-g0c585e991a");
    check_table3(&d, "v0.11.14-android", "v0.11.13-42-g0aaa7ac704");
    check_table3(&d, "v0.11.15-rc6-android", "v0.11.14-58-g5ccc7f8365");
    check_table3(&d, "v0.11.15-android", "v0.11.14-94-g5396fcfcd2");
    check_table3(&d, "v0.11.16-android", "v0.11.15-68-g7164bbdf4e");
    check_table3(&d, "v0.12.0-android", "v0.11.16-843-gb25a043a05");
    check_table3(&d, "v0.12.1-android", "v0.12.0-504-g918e4ec717");
    check_table3(&d, "v0.12.2-android", "v0.12.1-150-g892ba242fc");
    check_table3(&d, "v0.12.3-android", "v0.12.2-150-g78ab24a6c1");
    check_table3(&d, "v0.12.4-android", "v0.12.3-80-g9c8a8461a8");
    check_table3(&d, "v0.12.5-android", "v0.12.4-122-g0a361dc7f6");
    check_table3(&d, "v0.12.6-android", "v0.12.5-64-g2601abb634");
    check_table3(&d, "v0.12.7-android", "v0.12.5-273-g9eb6a3864a");
    check_table3(&d, "v0.12.8-android", "v0.12.7-262-gfb9a4ba28e");
    check_frames(&d);
    /* the merged strings (the load's literal rule): v0.12.2's table was built with its link
       map (one strings line, the release's <internal>:(.rodata.str1.1)); v0.12.1's was not */
    {
        uint64_t lo[ICO_LEGACY_STRINGS_MAX], hi[ICO_LEGACY_STRINGS_MAX];
        char why[200];
        int n = ico_legacy_strings(dir_read, &d, "v0.12.2-android", lo, hi, ICO_LEGACY_STRINGS_MAX,
                                   why, sizeof why);

        CHECK(n == 1 && lo[0] == 0x1f4fb0u && hi[0] == 0x1f4fb0u + 0x12b754u,
              "v0.12.2-android: its merged strings 0x1f4fb0-0x320704 (%d ranges: %s)", n,
              n < 0 ? why : "");
        /* v0.12.3's, built with its map too; v0.12.2's and v0.12.3's kept their lines through
           the rebuild without their symbol files (above) */
        n = ico_legacy_strings(dir_read, &d, "v0.12.3-android", lo, hi, ICO_LEGACY_STRINGS_MAX, why,
                               sizeof why);
        CHECK(n == 1 && lo[0] == 0x204d70u && hi[0] == 0x204d70u + 0x13dd52u,
              "v0.12.3-android: its merged strings 0x204d70-0x342ac2 (%d ranges: %s)", n,
              n < 0 ? why : "");
        /* v0.12.4's, built with its map too */
        n = ico_legacy_strings(dir_read, &d, "v0.12.4-android", lo, hi, ICO_LEGACY_STRINGS_MAX, why,
                               sizeof why);
        CHECK(n == 1 && lo[0] == 0x207cd0u && hi[0] == 0x207cd0u + 0x13ff93u,
              "v0.12.4-android: its merged strings 0x207cd0-0x347c63 (%d ranges: %s)", n,
              n < 0 ? why : "");
        /* v0.12.5's, built with its map too */
        n = ico_legacy_strings(dir_read, &d, "v0.12.5-android", lo, hi, ICO_LEGACY_STRINGS_MAX, why,
                               sizeof why);
        CHECK(n == 1 && lo[0] == 0x20dca0u && hi[0] == 0x20dca0u + 0x144dc6u,
              "v0.12.5-android: its merged strings 0x20dca0-0x352a66 (%d ranges: %s)", n,
              n < 0 ? why : "");
        /* v0.12.6's, built with its map */
        n = ico_legacy_strings(dir_read, &d, "v0.12.6-android", lo, hi, ICO_LEGACY_STRINGS_MAX, why,
                               sizeof why);
        CHECK(n == 1 && lo[0] == 0x20f580u && hi[0] == 0x20f580u + 0x1450acu,
              "v0.12.6-android: its merged strings 0x20f580-0x35462c (%d ranges: %s)", n,
              n < 0 ? why : "");
        /* v0.12.7's, built with its map */
        n = ico_legacy_strings(dir_read, &d, "v0.12.7-android", lo, hi, ICO_LEGACY_STRINGS_MAX, why,
                               sizeof why);
        CHECK(n == 1 && lo[0] == 0x2150b0u && hi[0] == 0x2150b0u + 0x14cefcu,
              "v0.12.7-android: its merged strings 0x2150b0-0x361fac (%d ranges: %s)", n,
              n < 0 ? why : "");
        /* v0.12.8's, built with its map */
        n = ico_legacy_strings(dir_read, &d, "v0.12.8-android", lo, hi, ICO_LEGACY_STRINGS_MAX, why,
                               sizeof why);
        CHECK(n == 1 && lo[0] == 0x21d7e0u && hi[0] == 0x21d7e0u + 0x1552d0u,
              "v0.12.8-android: its merged strings 0x21d7e0-0x372ab0 (%d ranges: %s)", n,
              n < 0 ? why : "");
        CHECK(ico_legacy_strings(dir_read, &d, "v0.12.1-android", lo, hi, ICO_LEGACY_STRINGS_MAX,
                                 why, sizeof why) == 0,
              "v0.12.1-android: no strings lines");
    }
    /* the compiler-private objects (the load's object rule): v0.12.8's table records its
       496 .rodata..L objects, pac_MakePacket's two switch tables among them, and its 67
       functions' jump tables, file_LoadFile's among them, in address order; v0.12.6's,
       two releases back, none: it still loads (above) */
    {
        IcoLegacyLocals l;
        char why[200];
        long n = ico_legacy_locals(dir_read, &d, "v0.12.8-android", &l, why, sizeof why);
        size_t i, pac = 0, ordered = 1, jt = 0;

        for (i = 0; n > 0 && i < l.n; i++) {
            if (strcmp(l.row[i].key, "Packet.c:.rodata..Lswitch.table.pac_MakePacket") == 0) {
                pac +=
                    (l.row[i].off == 0x42d5d0u && l.row[i].size == 24u && l.row[i].ordinal == 0u) ||
                    (l.row[i].off == 0x42d5e8u && l.row[i].size == 24u && l.row[i].ordinal == 1u);
            }
            jt += strcmp(l.row[i].key, "FileManager.c:.rodata.file_LoadFile") == 0 &&
                  l.row[i].off == 0x42cfccu && l.row[i].size == 0x104u && l.row[i].ordinal == 0u;
            if (i > 0) {
                ordered &= l.row[i - 1].off + l.row[i - 1].size <= l.row[i].off;
            }
        }
        CHECK(n == 496 + 67 && pac == 2 && jt == 1 && ordered,
              "v0.12.8-android: 496 compiler-private objects and 67 jump tables in address order, "
              "pac_MakePacket's two at 0x42d5d0 and 0x42d5e8, file_LoadFile's at 0x42cfcc (%ld, "
              "%zu, %zu: %s)",
              n, pac, jt, n < 0 ? why : "");
        check_held_objects(&d, &l);
        ico_legacy_locals_free(&l);
        CHECK(ico_legacy_locals(dir_read, &d, "v0.12.6-android", &l, why, sizeof why) == 0 &&
                  l.n == 0,
              "v0.12.6-android: no locals.z (a table two releases back keeps none)");
    }
    {
        /* a locals.z cut short: refused, named */
        Dir cut = d;
        IcoLegacyLocals l;
        char why[200];

        cut.cut = "v0.12.8-android/locals.z";
        CHECK(ico_legacy_locals(dir_read, &cut, "v0.12.8-android", &l, why, sizeof why) == -1 &&
                  strstr(why, "locals.z") != NULL && l.n == 0,
              "a locals.z cut short: refused (%s)", why);
        /* a jumps.z beside it: its row merged ahead of the others, then cut short */
        cut.cut = NULL;
        cut.add_jumps = 1;
        CHECK(ico_legacy_locals(dir_read, &cut, "v0.12.8-android", &l, why, sizeof why) ==
                      496 + 67 + 1 &&
                  l.row[0].off == 0x10u && strcmp(l.row[0].key, "test.c:.rodata.f") == 0,
              "a jumps.z beside the locals.z: its row merged in address order (%zu: %s)", l.n, why);
        ico_legacy_locals_free(&l);
        cut.cut = "v0.12.8-android/jumps.z";
        CHECK(ico_legacy_locals(dir_read, &cut, "v0.12.8-android", &l, why, sizeof why) == -1 &&
                  strstr(why, "jumps.z") != NULL && l.n == 0,
              "a jumps.z cut short: refused (%s)", why);
    }
    /* no table: another platform's, an unknown commit, no index */
    CHECK(ico_legacy_find(dir_read, &d, "windows-x64", "v0.11.7-68-gaeb00e6100", found,
                          sizeof found) == 0,
          "no table for another platform");
    CHECK(ico_legacy_find(dir_read, &d, "android-arm64", "v0.11.4-211-g194e7bbe41", found,
                          sizeof found) == 0,
          "no table for the reporter's v0.11.5 (another layout)");
    d.drop = "index.txt";
    CHECK(ico_legacy_find(dir_read, &d, "android-arm64", "v0.11.7-68-gaeb00e6100", found,
                          sizeof found) == -1,
          "no index: -1");
    /* a missing file and one cut short */
    d.drop = "v0.11.8-android/hashes.z";
    t = ico_legacy_load(dir_read, &d, "v0.11.8-android", why, sizeof why);
    CHECK(t == NULL && strstr(why, "v0.11.8-android/hashes.z") != NULL &&
              strstr(why, "dropped by the test") != NULL,
          "no hashes file, named with the reader's reason: %s", why);
    ico_legacy_free(t);
    d.drop = "v0.11.8-android/sections.txt";
    t = ico_legacy_load(dir_read, &d, "v0.11.8-android", why, sizeof why);
    CHECK(t == NULL && strstr(why, "cannot read v0.11.8-android/sections.txt: dropped") != NULL,
          "no sections file, named: %s", why);
    ico_legacy_free(t);
    d.drop = NULL;
    d.cut = "v0.11.8-android/texts.1.z";
    t = ico_legacy_load(dir_read, &d, "v0.11.8-android", why, sizeof why);
    CHECK(t == NULL, "a text file cut short: %s", t == NULL ? why : "loaded");
    ico_legacy_free(t);
    d.cut = NULL;
    d.old_index = 1;
    t = ico_legacy_load(dir_read, &d, "v0.11.8-android", why, sizeof why);
    CHECK(t == NULL && strstr(why, "text index is of format 1, not 2") != NULL &&
              strstr(why, "rebuilt") != NULL,
          "a table of the first format (no text_index): refused, named: %s",
          t == NULL ? why : "loaded");
    ico_legacy_free(t);
    return ico_check_summary("state_legacy");
}
