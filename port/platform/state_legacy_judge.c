/*
 * port/platform/state_legacy_judge.c
 *
 * The load's verdicts on a release's states, without a state
 * (state_legacy_judge.h): the package's check that its Python gate never
 * passes what the phone's load refuses.
 */
#include "state_legacy_judge.h"

#include <stdlib.h>
#include <string.h>

#include "code_hash.h"
#include "miniz.h"
#include "state_frames.h"
#include "state_xbuild.h"

/* the saving release's image start the probe places its functions at (a
   state's ranges give the real one; every rule reads offsets from it) */
#define LEGACY_OLD_LO 0x0000007000000000ull
#define LEGACY_OLD_SPAN 0x10000000ull
/* where the judged state's arena lay */
#define LEGACY_ARENA 0x0000003C00000000ull
/* and its one thread's slot */
#define LEGACY_SLOT 0x0000003D00000000ull

/* the table's deflated text file, inflated and NUL-terminated, or NULL */
static char *legacy_text(IcoLegacyRead rd, void *user, const char *name, const char *file,
                         size_t *n)
{
    char path[256], err[64];
    void *z = NULL;
    size_t zn = 0;
    char *t, *q;

    *n = 0;
    snprintf(path, sizeof path, "%s/%s", name, file);
    if (rd(user, path, &z, &zn, err, sizeof err) != 0) {
        return NULL;
    }
    t = (char *)tinfl_decompress_mem_to_heap(z, zn, n, 0);
    free(z);
    if (t == NULL) {
        return NULL;
    }
    q = (char *)realloc(t, *n + 1);
    if (q == NULL) {
        free(t);
        return NULL;
    }
    q[*n] = '\0';
    return q;
}

/* a function's key as the package gate and its record files give it: the
   name, or name#ordinal when the name repeats in either build */
static void unit_key(char *out, size_t n, const IcoSymTab *old, const IcoSymTab *now,
                     uint64_t name_hash, uint32_t ordinal, const char *nm)
{
    const int rep = ico_symtab_unit_named(old, name_hash, nm, 1) != NULL ||
                    ico_symtab_unit_named(now, name_hash, nm, 1) != NULL;

    if (rep) {
        snprintf(out, n, "%s#%u", nm, (unsigned)ordinal);
    } else {
        snprintf(out, n, "%s", nm);
    }
}

/* --- a word inside a function -------------------------------------------------- */

/* words a record: a state's record holds far fewer functions, and the check
   reads the whole region for each one that differs */
#define INSIDE_BATCH 512
#define INSIDE_LINES 32 /* functions named at most */

/* a word in the middle of the function (any byte past its start; not a
   page's address, which an ADRP may have made) */
static uint64_t inside_word(const IcoSymUnit *u)
{
    const uint64_t off = u->size / 8 * 4;
    const uint64_t w = u->start + (off != 0 ? off : 1);

    return (w & 0xFFFu) == 0 ? w - 1 : w;
}

/* A state of the release that holds the n words (each inside one of its
   functions), saved by the save's own code over the release's symbol table,
   checked and restored by the load's own: in a waiting thread's live stack
   (live), or in the arena and, as copies, in that thread's dead stack.  0
   when it loads and no word that counts is left without a translation, 1
   when not (why says what the log would), -1 on no memory */
static int inside_state(IcoSymTab *old, const IcoXbNow *base, const uint64_t *w, size_t n, int live,
                        char *why, size_t why_n)
{
    enum { CTRL = 32, RED = ICO_STATE_RED_ZONE / 8 };

    IcoXbProc p;
    IcoXbRefs *r;
    IcoXbStats st;
    IcoXbNow now = *base;
    IcoXbVerdict v;
    IcoXbRegion rg;
    IcoXbFiber f;
    IcoStateXlate xl;
    IcoStateReloc rel;
    IcoStateMiss miss;
    /* the slot: its control page, its stack (n dead words, the red zone,
       n live ones), then the arena */
    const size_t dead = CTRL, alive = CTRL + n + RED, arena = alive + n;
    uint64_t *m = (uint64_t *)calloc(arena + n, sizeof *m);
    uint64_t *kept;
    void *sec = NULL;
    size_t sn = 0;
    int rc;

    why[0] = '\0';
    if (m == NULL) {
        return -1;
    }
    m[ICO_FRC_SP] = LEGACY_SLOT + 8u * (dead + n) + ICO_STATE_RED_ZONE;
    if (live) {
        memcpy(m + alive, w, n * 8u);
    } else {
        memcpy(m + dead, w, n * 8u);
        memcpy(m + arena, w, n * 8u);
    }
    memset(&p, 0, sizeof p);
    p.tab = old;
    p.image.lo = old->env.image_lo;
    p.image.hi = old->env.image_hi;
    p.image.text_lo = old->env.text_lo;
    p.image.text_hi = old->env.text_hi;
    r = ico_xb_begin(&p);
    if (r == NULL) {
        free(m);
        return -1;
    }
    ico_xb_frames(r, 1);
    ico_xb_where(r, "fiber slot 0's stack");
    ico_xb_scan(r, m + dead, n * 8u, LEGACY_SLOT + 8u * dead, 0);
    ico_xb_scan(r, m + dead + n, (RED + n) * 8u, LEGACY_SLOT + 8u * (dead + n), 1);
    ico_xb_frames(r, 0);
    ico_xb_where(r, "the arena");
    ico_xb_scan(r, m + arena, n * 8u, LEGACY_ARENA, 1);
    if (ico_xb_finish(r, &sec, &sn, &st) != 0) {
        free(m);
        return -1;
    }
    memset(&rg, 0, sizeof rg);
    rg.name = "the arena";
    rg.p = (const unsigned char *)(m + arena);
    rg.n = n * 8u;
    rg.data = 1;
    now.regions = &rg;
    now.n_regions = 1;
    memset(&f, 0, sizeof f);
    f.slot_base = LEGACY_SLOT;
    f.ctrl = (const unsigned char *)m;
    f.ctrl_bytes = CTRL * 8u;
    f.stack = (const unsigned char *)(m + CTRL);
    f.stack_off = CTRL * 8u;
    f.stack_bytes = (2 * n + RED) * 8u;
    now.fibers = &f;
    now.n_fibers = 1;
    memset(&v, 0, sizeof v);
    rc = ico_xb_check(sec, sn, &now, &v) != ICO_XB_OK;
    if (rc) {
        snprintf(why, why_n, "the check refuses it: %.150s", v.why);
    } else {
        kept = live ? m + alive : m + arena;
        memset(&xl, 0, sizeof xl);
        memset(&rel, 0, sizeof rel);
        memset(&miss, 0, sizeof miss);
        xl.span = v.span;
        xl.n_span = v.n_span;
        xl.point = v.point;
        xl.n_point = v.n_point;
        xl.miss = &miss;
        rel.xlate = &xl;
        rel.range[ICO_RELOC_MODULE].lo = p.image.lo;
        rel.range[ICO_RELOC_MODULE].hi = p.image.hi;
        ico_state_miss_at(&miss, live ? "the stack" : "the arena", (uint64_t)(uintptr_t)kept, 0, 0);
        (void)ico_state_reloc_scan(&rel, kept, n * 8u, NULL);
        rc = ico_state_miss_refuses(&miss, p.image.lo, why, why_n);
    }
    ico_xb_verdict_free(&v);
    free(sec);
    free(m);
    return rc;
}

/* The functions of old whose index list gives, each held by a word inside
   it (inside_state): the refused ones named "TAG refused KEY WHY", their
   count in *refused.  A batch goes at once, and one by one only when it is
   refused.  0, or -1. */
static int judge_batches(IcoSymTab *old, IcoSymTab *tab, const IcoXbNow *base, const size_t *list,
                         size_t n, int live, const char *tag, FILE *out,
                         unsigned long long *refused)
{
    uint64_t *w = (uint64_t *)malloc(INSIDE_BATCH * sizeof *w);
    size_t i, k;

    if (w == NULL) {
        return -1;
    }
    for (i = 0; i < n; i += INSIDE_BATCH) {
        const size_t m = n - i < INSIDE_BATCH ? n - i : INSIDE_BATCH;
        char why[320];
        int rc;

        for (k = 0; k < m; k++) {
            w[k] = inside_word(&old->unit[list[i + k]]);
        }
        rc = inside_state(old, base, w, m, live, why, sizeof why);
        for (k = 0; rc > 0 && k < m; k++) {
            const IcoSymUnit *u = &old->unit[list[i + k]];

            w[0] = inside_word(u);
            rc = inside_state(old, base, w, 1, live, why, sizeof why);
            if (rc > 0 && (*refused)++ < INSIDE_LINES) {
                char key[160];

                unit_key(key, sizeof key, old, tab, u->name_hash, u->ordinal,
                         ico_symtab_name(old, u->name));
                fprintf(out, "%s refused %s %s\n", tag, key, why);
            }
            rc = rc < 0 ? rc : 1;
        }
        if (rc < 0) {
            free(w);
            return -1;
        }
    }
    free(w);
    return 0;
}

/* Every function of the release held by a word inside it: a value the
   game's data stored, with a copy in a thread's dead stack (the resume must
   go through whatever became of the function: "inside refused KEY WHY" for
   each that stops it), and one in a thread's live stack: every one whose
   code is here must go through too, at whatever number of its name ("stack
   refused KEY WHY"); one whose code is not here stops it only when a thread
   can sit in it (counted: gone).  0, or -1. */
static int judge_insides(IcoSymTab *old, IcoSymTab *tab, const IcoXbNow *base, FILE *out,
                         IcoLegacyJudge *res)
{
    size_t *all = (size_t *)malloc((old->n_unit ? old->n_unit : 1) * sizeof *all);
    size_t *on = (size_t *)malloc((old->n_unit ? old->n_unit : 1) * sizeof *on);
    size_t i, n = 0, n_on = 0;
    int rc;

    for (i = 0; all != NULL && on != NULL && i < old->n_unit; i++) {
        IcoSymUnit *u = &old->unit[i];
        const char *nm = ico_symtab_name(old, u->name);
        const uint64_t off = u->start - LEGACY_OLD_LO;
        const IcoSymUnit *x;
        size_t a = 0, b = base->n_old_hash;
        IcoXbUnitIn in;
        uint32_t k;
        int here = 0, vd, stale;

        while (a < b) {
            const size_t mid = a + (b - a) / 2;

            if (base->old_hash[3 * mid] < off) {
                a = mid + 1;
            } else {
                b = mid;
            }
        }
        /* its code is not here to hash: the table's hash, as its record
           holds it (none: no function of this build's) */
        u->code_hash =
            a < base->n_old_hash && base->old_hash[3 * a] == off ? base->old_hash[3 * a + 2] : 0;
        u->hashed = 1;
        if (u->size <= 1) {
            continue;
        }
        all[n++] = i;
        memset(&in, 0, sizeof in);
        in.name_hash = u->name_hash;
        in.name = nm;
        in.ordinal = u->ordinal;
        in.old_start = u->start;
        in.hash = u->code_hash;
        in.rules = ICO_CODE_HASH_RULES;
        in.inside = 1;
        in.unique = u->unique;
        vd = ico_xb_unit_verdict(base, tab, &in, NULL);
        stale = vd != ICO_XB_UNIT_SAME && ico_xb_unit_stale(base, &in) == 1;
        res->stale += (unsigned long long)stale;
        for (k = 0; !here && (x = ico_symtab_unit_named(tab, u->name_hash, nm, k)) != NULL; k++) {
            here = ico_symtab_unit_hash(tab, x) == u->code_hash;
        }
        if (here || stale) {
            on[n_on++] = i;
        } else {
            res->gone++;
        }
    }
    res->insides = n;
    res->stacks = n_on;
    rc = all == NULL || on == NULL ||
                 judge_batches(old, tab, base, all, n, 0, "inside", out, &res->inside_refused) !=
                     0 ||
                 judge_batches(old, tab, base, on, n_on, 1, "stack", out, &res->stack_refused) != 0
             ? -1
             : 0;
    free(all);
    free(on);
    if (rc == 0) {
        fprintf(out, "insides %llu refused %llu stacks %llu refused %llu stale %llu gone %llu%s\n",
                res->insides, res->inside_refused, res->stacks, res->stack_refused, res->stale,
                res->gone, base->old_holds == NULL ? " no-frames" : "");
    }
    return rc;
}

/* every function whose start a state of the release can hold (its table's
   taken.z: an earlier release's names functions its namesakes file does
   not hold, each judged as held once in that release, number 0; without
   taken.z, every function of a repeated name) and every
   read-only window its states hold by construction inside one of its
   compiler-private objects (rohold.z in locals.z or jumps.z), each judged by
   the load's own code (ico_xb_unit_verdict, ico_xb_local_find) after the
   load's own reading of the table (ico_legacy_find, ico_legacy_load,
   ico_legacy_symtab, ico_legacy_locals: what state_host.c xb_check_namesakes
   and xb_old_locals do).  Lines:
     legacy table NAME commit COMMIT
     legacy refused-table WHY                  (status 1)
     start VERDICT KEY CLASS HASH              VERDICT same|unique|told|missing|changed|ask,
                                               HASH this build's (current rules) or 0
     starts N same N unique N told N refused N
     local refused OFF KEY ORDINAL WHY         (OFF: the word's image offset, hex)
     locals windows N inside N found N refused N
     inside refused KEY WHY                  (judge_insides)
     stack refused KEY WHY
     insides N refused N stacks N refused N stale N gone N [no-frames]
   Status 0 (the caller judges the refusals against its records), 1 when
   the table cannot be read as the load reads it, 2 on an error. */
int ico_legacy_judge(IcoLegacyRead rd, void *user, const char *platform, const char *commit,
                     IcoSymTab *tab, const IcoStateImage *im, FILE *out, IcoLegacyJudge *res)
{
    char name[64], why[200];
    IcoLegacyTable *lt;
    IcoSymTab *old;
    IcoSymTabEnv env;
    IcoXbNow now;
    IcoLegacyLocals loc;
    unsigned long long cnt[ICO_XB_UNIT_VERDICTS] = {0};
    static const char *const vname[ICO_XB_UNIT_VERDICTS] = {"same",    "unique",  "told",
                                                            "missing", "changed", "ask"};
    char *taken, *tcls = NULL;
    const char **tname = NULL;
    uint64_t *tk = NULL;
    size_t tn = 0, i, ntk = 0, ctk = 0, n_pop;
    long nl;

    why[0] = '\0';
    memset(res, 0, sizeof *res);
    if (ico_legacy_find(rd, user, platform, commit, name, sizeof name) != 1) {
        fprintf(out, "legacy refused-table the index names no table for %s\n", commit);
        return 1;
    }
    fprintf(out, "legacy table %s commit %s\n", name, commit);
    lt = ico_legacy_load(rd, user, name, why, sizeof why);
    if (lt == NULL) {
        fprintf(out, "legacy refused-table it does not load: %s\n", why);
        return 1;
    }
    if (lt->hash_rules != ICO_CODE_HASH_RULES) {
        fprintf(out, "legacy refused-table its code hashes are of rules %d, this build's %d\n",
                lt->hash_rules, ICO_CODE_HASH_RULES);
        ico_legacy_free(lt);
        return 1;
    }
    memset(&env, 0, sizeof env);
    env.image_lo = LEGACY_OLD_LO;
    env.image_hi = LEGACY_OLD_LO + LEGACY_OLD_SPAN;
    env.text_lo = env.image_lo;
    env.text_hi = env.image_hi;
    env.arch = ICO_CODE_A64;
    old = ico_legacy_symtab(lt, &env, why, sizeof why);
    if (old == NULL) {
        fprintf(out,
                "legacy refused-table its functions cannot be read (the namesake rule's "
                "ico_legacy_symtab): %s\n",
                why);
        ico_legacy_free(lt);
        return 1;
    }
    memset(&now, 0, sizeof now);
    now.tab = tab;
    now.image = *im;
    now.old_image_lo = LEGACY_OLD_LO;
    now.old_tab = old;
    now.old_hash = lt->hash;
    now.n_old_hash = lt->n_hash;
    now.old_holds = lt->holds;
    now.android = 1;

    /* the starts: taken.z's "<offset> <class> <game> <name>" lines, in
       address order (tools/state_legacy_table.py taken_pack) */
    taken = legacy_text(rd, user, name, "taken.z", &tn);
    if (taken != NULL) {
        char *line, *next;

        for (line = taken; *line != '\0'; line = next) {
            unsigned long long a = 0;
            char c = 0;
            char *nm;

            next = strchr(line, '\n');
            if (next != NULL) {
                *next++ = '\0';
            } else {
                next = line + strlen(line);
            }
            /* "<offset> <class> <game> <name>": the name is the last word */
            nm = strrchr(line, ' ');
            if (sscanf(line, "%llx %c", &a, &c) == 2 && nm != NULL && nm[1] != '\0') {
                if (ntk == ctk) {
                    const size_t cap = ctk ? ctk * 2 : 1024;
                    uint64_t *q = (uint64_t *)realloc(tk, cap * sizeof *tk);
                    char *qc = (char *)realloc(tcls, cap);
                    const char **qn = (const char **)realloc((void *)tname, cap * sizeof *tname);

                    if (q != NULL) {
                        tk = q;
                    }
                    if (qc != NULL) {
                        tcls = qc;
                    }
                    if (qn != NULL) {
                        tname = qn;
                    }
                    if (q == NULL || qc == NULL || qn == NULL) {
                        fprintf(out, "legacy refused-table no memory for taken.z\n");
                        free(taken);
                        free(tk);
                        free(tcls);
                        free((void *)tname);
                        ico_symtab_free(old);
                        ico_legacy_free(lt);
                        return 2;
                    }
                    ctk = cap;
                }
                tk[ntk] = a;
                tname[ntk] = nm + 1;
                tcls[ntk++] = c;
            }
        }
        for (i = 1; i < ntk; i++) {
            if (tk[i] <= tk[i - 1]) {
                fprintf(out, "legacy refused-table its taken.z is out of order\n");
                free(taken);
                free(tk);
                free(tcls);
                free((void *)tname);
                ico_symtab_free(old);
                ico_legacy_free(lt);
                return 1;
            }
        }
    }
    /* the population: taken.z's rows when the table has it (an earlier
       release's names a function its namesakes file does not hold: held
       once in that release, number 0), else every unit of a repeated name */
    n_pop = taken != NULL ? ntk : old->n_unit;
    for (i = 0; i < n_pop; i++) {
        const IcoSymUnit *u = NULL;
        const char *nm;
        uint64_t off, name_hash;
        uint32_t ordinal;
        int unique;
        const IcoSymUnit *w = NULL;
        const uint64_t *row = NULL;
        IcoXbUnitIn in;
        char key[160], cls = '-';
        size_t a = 0, b = lt->n_hash;
        int vd;

        if (taken != NULL) {
            size_t lo = 0, hi = old->n_unit;

            off = tk[i];
            cls = tcls[i];
            while (lo < hi) {
                const size_t mid = lo + (hi - lo) / 2;

                if (old->unit[mid].start < LEGACY_OLD_LO + off) {
                    lo = mid + 1;
                } else {
                    hi = mid;
                }
            }
            if (lo < old->n_unit && old->unit[lo].start == LEGACY_OLD_LO + off) {
                u = &old->unit[lo];
            } else if (!lt->namesakes_only) {
                cls = '?'; /* a row the release's whole symbol file has no function at */
            }
        } else {
            u = &old->unit[i];
            off = u->start - LEGACY_OLD_LO;
            if (u->unique) {
                continue;
            }
        }
        if (u != NULL) {
            nm = ico_symtab_name(old, u->name);
            name_hash = u->name_hash;
            ordinal = u->ordinal;
            unique = u->unique;
        } else {
            nm = tname[i];
            name_hash = ico_symtab_name_hash(nm);
            ordinal = 0;
            unique = 1;
        }
        while (a < b) {
            const size_t mid = a + (b - a) / 2;

            if (lt->hash[3 * mid] < off) {
                a = mid + 1;
            } else {
                b = mid;
            }
        }
        if (a < lt->n_hash && lt->hash[3 * a] == off) {
            row = &lt->hash[3 * a];
        }
        memset(&in, 0, sizeof in);
        in.name_hash = name_hash;
        in.name = nm;
        in.ordinal = ordinal;
        in.old_start = LEGACY_OLD_LO + off;
        /* a state of the release holds the function's hash under the
           current rules (the table's third column; a record of earlier
           rules is compared through it, IcoXbNow.xlate, to the same end) */
        in.hash = row != NULL ? row[2] : 0;
        in.rules = ICO_CODE_HASH_RULES;
        in.start = 1;
        in.unique = unique;
        in.xlated = 0;
        vd = ico_xb_unit_verdict(&now, tab, &in, &w);
        if ((row == NULL || cls == '?') && vd == ICO_XB_UNIT_SAME) {
            vd = ICO_XB_UNIT_CHANGED; /* no row: never the release's own code */
        }
        cnt[vd]++;
        unit_key(key, sizeof key, old, tab, name_hash, ordinal, nm);
        fprintf(out, "start %s %s %c %016llx\n", vname[vd], key, cls,
                w != NULL
                    ? (unsigned long long)ico_symtab_unit_hash_rules(tab, w, ICO_CODE_HASH_RULES)
                    : 0ull);
    }
    fprintf(out, "starts %llu same %llu unique %llu told %llu refused %llu from %s\n",
            cnt[0] + cnt[1] + cnt[2] + cnt[3] + cnt[4] + cnt[5], cnt[0], cnt[1], cnt[2],
            cnt[3] + cnt[4] + cnt[5], taken != NULL ? "taken.z" : "every repeated name");
    free(taken);
    free(tk);
    free(tcls);
    free((void *)tname);
    res->starts = cnt[0] + cnt[1] + cnt[2] + cnt[3] + cnt[4] + cnt[5];
    res->same = cnt[0];
    res->unique = cnt[1];
    res->told = cnt[2];
    res->refused = cnt[3] + cnt[4] + cnt[5];

    /* the windows inside compiler-private objects */
    nl = ico_legacy_locals(rd, user, name, &loc, why, sizeof why);
    if (nl < 0) {
        fprintf(out,
                "legacy refused-table its compiler-private objects cannot be read "
                "(ico_legacy_locals): %s\n",
                why);
        ico_symtab_free(old);
        ico_legacy_free(lt);
        return 1;
    }
    {
        size_t rn = 0;
        char *ro = legacy_text(rd, user, name, "rohold.z", &rn), *line, *next;
        unsigned long long windows = 0, inside = 0, found = 0, refused = 0;

        for (line = ro; line != NULL && *line != '\0'; line = next) {
            unsigned k = 0;
            unsigned long long x = 0;
            size_t lo = 0, hi = loc.n;

            next = strchr(line, '\n');
            if (next != NULL) {
                *next++ = '\0';
            }
            if (sscanf(line, "%u %llx", &k, &x) != 2) {
                continue;
            }
            windows++;
            while (lo < hi) {
                const size_t mid = lo + (hi - lo) / 2;

                if (loc.row[mid].off <= x) {
                    lo = mid + 1;
                } else {
                    hi = mid;
                }
            }
            if (lo > 0 && x - loc.row[lo - 1].off < loc.row[lo - 1].size) {
                const IcoLegacyLocal *r = &loc.row[lo - 1];
                unsigned c = 0;

                inside++;
                if (ico_xb_local_find(tab, im, r->key, r->ordinal, r->size, r->hash, &c) != NULL) {
                    found++;
                } else {
                    refused++;
                    fprintf(out, "local refused %llx %s %u %s\n", x, r->key, (unsigned)r->ordinal,
                            c > 1 ? "in-more-than-one-place" : "changed-or-missing");
                }
            }
        }
        res->windows = windows;
        res->inside = inside;
        res->found = found;
        res->local_refused = refused;
        fprintf(out, "locals windows %llu inside %llu found %llu refused %llu objects %zu\n",
                windows, inside, found, refused, loc.n);
        free(ro);
    }
    ico_legacy_locals_free(&loc);
    /* the functions alone are judged here: the game's data layout is the
       layout gate's (tools/android_syms_lines.py layout) */
    old->layout_hash = tab->layout_hash;
    if (judge_insides(old, tab, &now, out, res) != 0) {
        fprintf(out, "legacy refused-table no memory for its functions' words\n");
        ico_symtab_free(old);
        ico_legacy_free(lt);
        return 2;
    }
    ico_symtab_free(old);
    ico_legacy_free(lt);
    return 0;
}
