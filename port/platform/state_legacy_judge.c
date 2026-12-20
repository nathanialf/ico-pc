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
#include "state_xbuild.h"

/* the saving release's image start the probe places its functions at (a
   state's ranges give the real one; every rule reads offsets from it) */
#define LEGACY_OLD_LO 0x0000007000000000ull
#define LEGACY_OLD_SPAN 0x10000000ull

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
    unsigned long long cnt[6] = {0, 0, 0, 0, 0, 0};
    static const char *const vname[6] = {"same", "unique", "told", "missing", "changed", "ask"};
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
    ico_symtab_free(old);
    ico_legacy_free(lt);
    return 0;
}
