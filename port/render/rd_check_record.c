/* rd_check_record.c: a start-up self-test's verdict kept between starts
 * (rd_check_record.h). */
#include "rd_check_record.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "rd_internal.h"
#include "rd_ratecard.h" /* rd__rc_device: the device as the rate card keys it */
#include "rd_flat_hw.h"
#include "rd_start_checks.h" /* rd__checks_digest */
#include "rd_fastps.h"       /* the VU units' inputs: rd__fps_on */
#include "rd_native.h"       /* rd_native_draw_on, rd__native_held */
#include "rd_nodiscard.h"    /* rd__nd_on */
#include "rd_onepass.h"      /* rd__op_on */
#include "rd_vu_record.h"    /* rd__vu_record_name */
#include "rd_vu_zero.h"      /* rd__vu_zero_on */
#include "rd_zfirst.h"       /* rd__zf_on */
#include "host_fs.h"         /* ico_fopen, ico_rename_replace, ico_fsync */

/* ------------------------------------------------------------ the pure part */

size_t rd_ckr_key(char *out, size_t cap, const char *device, const char *version,
                  const char *inputs)
{
    if (out == NULL || cap == 0) {
        return 0;
    }
    const int n =
        snprintf(out, cap, "%s | %s | %s", device && device[0] ? device : "?",
                 version && version[0] ? version : "?", inputs && inputs[0] ? inputs : "?");
    return n < 0 ? 0u : ((size_t)n < cap ? (size_t)n : cap - 1u);
}

/* field i (0-based, tab-separated) of the line at s (up to its newline):
   its start and length; false past the line's fields */
static bool field(const char *s, size_t len, int i, const char **at, size_t *flen)
{
    size_t p = 0;
    for (int k = 0; k < i; k++) {
        while (p < len && s[p] != '\t') {
            p++;
        }
        if (p >= len) {
            return false;
        }
        p++;
    }
    size_t e = p;
    while (e < len && s[e] != '\t') {
        e++;
    }
    *at = s + p;
    *flen = e - p;
    return true;
}

static bool fieldIs(const char *s, size_t len, int i, const char *want)
{
    const char *f;
    size_t fl;
    return field(s, len, i, &f, &fl) && fl == strlen(want) && strncmp(f, want, fl) == 0;
}

static void fieldCopy(const char *s, size_t len, int i, char *out, size_t cap)
{
    const char *f;
    size_t fl;
    if (out == NULL || cap == 0) {
        return;
    }
    if (!field(s, len, i, &f, &fl)) {
        out[0] = '\0';
        return;
    }
    snprintf(out, cap, "%.*s", (int)fl, f);
}

/* a line of the record's form: five fields, the second a verdict */
static int lineVerdict(const char *s, size_t len)
{
    const char *f;
    size_t fl;
    if (!field(s, len, 4, &f, &fl) || field(s, len, 5, &f, &fl)) {
        return RD_CKR_RUN;
    }
    return fieldIs(s, len, 1, "passed")   ? RD_CKR_PASSED
           : fieldIs(s, len, 1, "failed") ? RD_CKR_FAILED
                                          : RD_CKR_RUN;
}

int rd_ckr_decide(const char *text, const char *unit, const char *key, char *date, size_t dateCap,
                  char *detail, size_t detailCap)
{
    if (date && dateCap) {
        date[0] = '\0';
    }
    if (detail && detailCap) {
        detail[0] = '\0';
    }
    if (text == NULL || unit == NULL || key == NULL) {
        return RD_CKR_RUN;
    }
    for (const char *s = text; *s;) {
        const size_t len = strcspn(s, "\n");
        const int v = lineVerdict(s, len);
        if (v != RD_CKR_RUN && fieldIs(s, len, 0, unit) && fieldIs(s, len, 4, key)) {
            fieldCopy(s, len, 2, date, dateCap);
            fieldCopy(s, len, 3, detail, detailCap);
            return v;
        }
        s += len + (s[len] == '\n');
    }
    return RD_CKR_RUN;
}

static size_t append(char *out, size_t cap, size_t at, const char *s, size_t len)
{
    if (at + len + 1u >= cap) {
        return at; /* past the buffer: the line left out */
    }
    memcpy(out + at, s, len);
    out[at + len] = '\n';
    out[at + len + 1u] = '\0';
    return at + len + 1u;
}

size_t rd_ckr_put(const char *text, const char *unit, bool pass, const char *date,
                  const char *detail, const char *key, char *out, size_t cap)
{
    return rd_ckr_put_held(text, unit, pass, date, detail, key, out, cap, NULL);
}

size_t rd_ckr_put_held(const char *text, const char *unit, bool pass, const char *date,
                       const char *detail, const char *key, char *out, size_t cap, RdCkrHeldFn held)
{
    if (out == NULL || cap == 0) {
        return 0;
    }
    out[0] = '\0';
    char line[1024];
    const int n = snprintf(line, sizeof line, "%s\t%s\t%s\t%s\t%s", unit ? unit : "?",
                           pass ? "passed" : "failed", date && date[0] ? date : "?",
                           detail && detail[0] ? detail : "-", key ? key : "?");
    if (n < 0 || (size_t)n >= sizeof line) {
        return 0;
    }
    /* no tab or newline inside a field but the separators */
    for (int i = 0; i < n; i++) {
        if (line[i] == '\n' || line[i] == '\r') {
            line[i] = ' ';
        }
    }
    size_t at = append(out, cap, 0, line, (size_t)n);
    int mine = 1, lines = 1;
    for (const char *s = text ? text : ""; held && *s;) {
        const size_t len = strcspn(s, "\n");
        if (lineVerdict(s, len) != RD_CKR_RUN && unit && fieldIs(s, len, 0, unit) &&
            !(key && fieldIs(s, len, 4, key)) && held(s, len)) {
            mine++; /* its place taken before the others are counted */
        }
        s += len + (s[len] == '\n');
    }
    for (const char *s = text ? text : ""; *s;) {
        const size_t len = strcspn(s, "\n");
        if (lineVerdict(s, len) != RD_CKR_RUN && lines < RD_CKR_LINES) {
            const bool same = unit && fieldIs(s, len, 0, unit);
            const bool stays = same && held && held(s, len);
            if (!(same && key && fieldIs(s, len, 4, key)) &&
                (!same || stays || mine < RD_CKR_PER_UNIT)) {
                at = append(out, cap, at, s, len);
                mine += same && !stays;
                lines++;
            }
        }
        s += len + (s[len] == '\n');
    }
    return at;
}

/* the recorded units, in the start-up checks' order (rd_start_checks.h) */
const RdCkrUnit rd_ckr_units[RD_CKR_UNITS] = {
    {"vu lean", {"ICO_RD_VU_LEAN", "ICO_RD_VU_LEAN_NODUAL", NULL}},
    {"vu pm", {"ICO_RD_VU_PM", NULL}},
    {"shadow count", {"ICO_RD_SHADOW_ONE", "ICO_RD_SHADOW_SABOTAGE", NULL}},
    {"shadow volumes", {"ICO_RD_VOLUME_FS", NULL}},
    {"reduce above 1x", {"ICO_RD_REDUCE_HW", NULL}},
    {"soft", {"ICO_RD_SOFT_HW", NULL}},
    {"flat", {"ICO_RD_FLAT_HW", NULL}},
    {"mblur", {"ICO_RD_MBLUR_SPEC", NULL}},
    {"a1x", {"ICO_RD_A1X_HW", NULL}},
    {"mblur forms", {"ICO_RD_MBLUR_DIRECT", "ICO_RD_MBLUR_TWO", "ICO_RD_MBLUR_ONE", NULL}},
    {"mblur gather", {"ICO_RD_MBLUR_GATHER", NULL}},
    {"sprite straight", {"ICO_RD_SPRITE_STRAIGHT", NULL}},
    {"reduce float", {"ICO_RD_REDUCE_FLOAT", NULL}},
    {"menu lean", {"ICO_RD_MENU_LEAN", NULL}},
    {"mblur axis", {"ICO_RD_MBLUR_AXIS", NULL}},
    {"tail depth", {"ICO_RD_TAIL_DEPTH", "ICO_RD_L11_NODEPTH", NULL}},
    {"vu early", {"ICO_RD_VU_EARLY", NULL}},
    {"shadow rects", {"ICO_RD_SHADOW_RECTS", NULL}},
};

const char *const *rd_ckr_unit_words(const char *unit)
{
    for (int i = 0; unit != NULL && i < RD_CKR_UNITS; i++) {
        if (strcmp(rd_ckr_units[i].name, unit) == 0) {
            return rd_ckr_units[i].words;
        }
    }
    return NULL;
}

const char *rd_ckr_rerun(const char *word, const char *skip, long lossRow, char *out, size_t cap)
{
    if (out == NULL || cap == 0) {
        return NULL;
    }
    out[0] = '\0';
    if (word != NULL) {
        snprintf(out, cap, "the tests' word %s asks for the test", word);
    } else if (skip != NULL && skip[0] != '\0') {
        snprintf(out, cap, "%s", skip);
    } else if (lossRow > 0) {
        snprintf(out, cap, "the loss ladder: ICO_LOSS_ROW %ld", lossRow);
    } else {
        return NULL;
    }
    return out;
}

int rd_ckr_choose(const char *text, const char *unit, const char *key, const char *word,
                  const char *skip, long lossRow, int *recorded, char *date, size_t dateCap,
                  char *detail, size_t detailCap, char *why, size_t whyCap)
{
    const int v = rd_ckr_decide(text, unit, key, date, dateCap, detail, detailCap);
    if (recorded != NULL) {
        *recorded = v;
    }
    const char *rerun = rd_ckr_rerun(word, skip, lossRow, why, whyCap);
    return rerun != NULL ? RD_CKR_RUN : v;
}

/* ------------------------------------------------------- the renderer's part */

const char *rd__ckr_version(void)
{
    const char *v = getenv("ICO_RATECARD_VERSION");
    return v != NULL && v[0] != '\0' ? v : "?";
}

/* the first of the unit's words set, "NAME=value" into buf; NULL when none */
static const char *wordSet(const char *const *names, char *buf, size_t cap)
{
    for (size_t i = 0; names != NULL && names[i] != NULL; i++) {
        const char *v = getenv(names[i]);
        if (v != NULL) {
            snprintf(buf, cap, "%s=%s", names[i], v);
            return buf;
        }
    }
    return NULL;
}

/* rd__ckr_keep_at's digest, in force for its one write, and the check whose
   unit it writes for (-1: the check that runs) */
static bool s_keyDigestSet;
static uint64_t s_keyDigest;
static int s_storeFor = -1;
/* the key of a verdict that holds at every level of the second-source guard */
static bool s_keyAny;

static void keyOf(const char *inputs, char *key, size_t cap)
{
    char device[320], in[400];
    rd__rc_device(device, sizeof device);
    /* a driver without a version in the device words (OpenGL's GL_VERSION, Direct3D 11's
       driver version are in its summary words instead): those words too, so a driver
       update tests again as on Vulkan */
    const RhiLimits *lim = rhi_limits();
    if (lim != NULL && (lim->driverVersion == NULL || lim->driverVersion[0] == '\0') &&
        lim->driverText != NULL && lim->driverText[0] != '\0') {
        const size_t n = strlen(device);
        snprintf(device + n, sizeof device - n, " [%s]", lim->driverText);
    }
    snprintf(in, sizeof in, "%s, checks before %016llx", inputs ? inputs : "?",
             (unsigned long long)(s_keyDigestSet ? s_keyDigest
                                  : s_keyAny     ? rd__checks_digest_any()
                                                 : rd__checks_digest()));
    (void)rd_ckr_key(key, cap, device, rd__ckr_version(), in);
}

static const char *fileName(void)
{
    const char *f = getenv("ICO_CHECKS_FILE");
    return f != NULL && f[0] != '\0' ? f : NULL;
}

static char s_text[RD_CKR_TEXT];

static bool readFile(const char *path)
{
    s_text[0] = '\0';
    FILE *f = path ? ico_fopen(path, "rb") : NULL;
    if (f == NULL) {
        return false;
    }
    const size_t n = fread(s_text, 1, sizeof s_text - 1u, f);
    s_text[n] = '\0';
    fclose(f);
    return true;
}

/* this start's use of the record, for its one line (rd__ckr_line) */
static struct {
    bool looked, found;
    int took, ran, writeFailed;
    char ranNames[1100];
} s_use;

/* The lines this run's start used or wrote (held: rd_ckr_put_held), and the
 * ones this run wrote at all, each by its unit and key folded */
#define MARKS_MAX 256

typedef struct Marks {
    uint64_t at[MARKS_MAX];
    int n;
} Marks;

static Marks s_startLines, s_wrote;
static bool s_startOver;
static uint32_t s_took, s_ran;

static uint64_t markOf(const char *unit, size_t unitLen, const char *key, size_t keyLen)
{
    uint64_t h = 14695981039346656037ull;
    for (size_t i = 0; i < unitLen; i++) {
        h = (h ^ (uint8_t)unit[i]) * 1099511628211ull;
    }
    h = (h ^ '\t') * 1099511628211ull;
    for (size_t i = 0; i < keyLen; i++) {
        h = (h ^ (uint8_t)key[i]) * 1099511628211ull;
    }
    return h;
}

static bool marked(const Marks *m, uint64_t h)
{
    for (int i = 0; i < m->n; i++) {
        if (m->at[i] == h) {
            return true;
        }
    }
    return false;
}

static void mark(Marks *m, uint64_t h)
{
    if (m->n < MARKS_MAX && !marked(m, h)) {
        m->at[m->n++] = h;
    }
}

static bool startLine(const char *line, size_t len)
{
    const char *u, *k;
    size_t ul, kl;
    return field(line, len, 0, &u, &ul) && field(line, len, 4, &k, &kl) &&
           marked(&s_startLines, markOf(u, ul, k, kl));
}

void rd__ckr_counts(uint32_t *took, uint32_t *ran)
{
    *took = s_took;
    *ran = s_ran;
}

/* The verdicts this run stored, whatever the file still holds: it keeps
 * RD_CKR_PER_UNIT sizes a unit, and a window dragged through more came back
 * to one it had to check again */
#define MEM_MAX 512

static struct {
    uint64_t at; /* markOf; 0 free */
    bool pass;
    char date[32], detail[256];
} s_mem[MEM_MAX];

static uint32_t s_memNext;

static void memPut(uint64_t at, bool pass, const char *date, const char *detail)
{
    if (detail != NULL && strlen(detail) >= sizeof s_mem[0].detail) {
        return;
    }
    uint32_t i = 0;
    while (i < MEM_MAX && s_mem[i].at != at) {
        i++;
    }
    if (i == MEM_MAX) {
        i = s_memNext++ % MEM_MAX;
    }
    s_mem[i].at = at;
    s_mem[i].pass = pass;
    snprintf(s_mem[i].date, sizeof s_mem[i].date, "%s", date);
    snprintf(s_mem[i].detail, sizeof s_mem[i].detail, "%s",
             detail != NULL && detail[0] ? detail : "-");
}

static int memGet(uint64_t at, char *date, size_t dateCap, char *detail, size_t detailCap)
{
    for (uint32_t i = 0; i < MEM_MAX; i++) {
        if (s_mem[i].at == at) {
            if (date && dateCap) {
                snprintf(date, dateCap, "%s", s_mem[i].date);
            }
            if (detail && detailCap) {
                snprintf(detail, detailCap, "%s", s_mem[i].detail);
            }
            return s_mem[i].pass ? RD_CKR_PASSED : RD_CKR_FAILED;
        }
    }
    return RD_CKR_RUN;
}

/* The recorded verdicts in force, by the check that reached or took them:
 * their inputs with the targets' words (rd__ckr_targets) cut out, so that
 * they can be kept at other targets (rd__ckr_carry) */
#define FORCE_MAX 48

static struct {
    int check;
    bool pass, any;
    int level;
    uint32_t tw, th; /* SCENE's size there: a verdict of another one is never carried */
    char unit[32], head[80], tail[320], date[32], detail[256];
} s_force[FORCE_MAX];

static int s_forceN;
/* the checks with a unit whose key does not hold the targets' words */
static bool s_forcePlain[RD_CHECK_COUNT];

static void sceneNow(uint32_t *tw, uint32_t *th)
{
    const RdTargetRec *sc = g_rd.inited ? rd__target_rec(rd_target(RD_TARGET_SCENE).id) : NULL;
    *tw = sc != NULL ? sc->tw : 0u;
    *th = sc != NULL ? sc->th : 0u;
}

static void forceNote(int check, const char *unit, const char *inputs, bool pass, bool any,
                      const char *date, const char *detail)
{
    char tg[160], head[80], tail[320];
    rd__ckr_targets(tg, sizeof tg);
    inputs = inputs != NULL ? inputs : "?";
    const char *p = strstr(inputs, tg);
    const size_t n = p != NULL ? (size_t)(p - inputs) : 0u;
    const char *rest = p != NULL ? p + strlen(tg) : inputs;
    if (check < 0) {
        return;
    }
    if (p == NULL || n >= sizeof head || strlen(rest) >= sizeof tail ||
        strlen(unit) >= sizeof s_force[0].unit) {
        s_forcePlain[check] = true;
        return;
    }
    memcpy(head, inputs, n);
    head[n] = '\0';
    snprintf(tail, sizeof tail, "%s", rest);
    int i = 0;
    while (i < s_forceN &&
           (s_force[i].check != check || strcmp(s_force[i].unit, unit) != 0 ||
            strcmp(s_force[i].head, head) != 0 || strcmp(s_force[i].tail, tail) != 0)) {
        i++;
    }
    if (i == FORCE_MAX) {
        s_forcePlain[check] = true;
        return;
    }
    s_forceN = i == s_forceN ? i + 1 : s_forceN;
    s_force[i].check = check;
    sceneNow(&s_force[i].tw, &s_force[i].th);
    s_force[i].pass = pass;
    s_force[i].any = any;
    s_force[i].level = rd__flat_hw_guard_level();
    snprintf(s_force[i].unit, sizeof s_force[i].unit, "%s", unit);
    memcpy(s_force[i].head, head, sizeof head);
    memcpy(s_force[i].tail, tail, sizeof tail);
    snprintf(s_force[i].date, sizeof s_force[i].date, "%s", date);
    snprintf(s_force[i].detail, sizeof s_force[i].detail, "%s", detail != NULL ? detail : "-");
}

static bool readText(const char *path);

/* whether checks.txt has a line of the unit under this key, whatever it says */
static bool inFile(const char *unit, const char *key)
{
    const char *file = fileName();
    char date[32], detail[256];
    return file != NULL && readText(file) &&
           rd_ckr_decide(s_text, unit, key, date, sizeof date, detail, sizeof detail) != RD_CKR_RUN;
}

bool rd__ckr_carry(int check, bool sameDigest)
{
    char tg[160], in[600], key[700];
    uint32_t tw, th;
    sceneNow(&tw, &th);
    bool any = s_forcePlain[check];
    if (any && !sameDigest) {
        return false;
    }
    rd__ckr_targets(tg, sizeof tg);
    for (int i = 0; i < s_forceN; i++) {
        if (s_force[i].check != check || s_force[i].tw != tw || s_force[i].th != th) {
            continue;
        }
        if (!rd__check_holds(check, s_force[i].any, s_force[i].level)) {
            return false;
        }
        snprintf(in, sizeof in, "%s%s%s", s_force[i].head, tg, s_force[i].tail);
        s_keyDigest = rd__checks_digest_of(check, s_force[i].any);
        s_keyDigestSet = true;
        keyOf(in, key, sizeof key);
        s_keyDigestSet = false;
        const uint64_t at = markOf(s_force[i].unit, strlen(s_force[i].unit), key, strlen(key));
        /* one judged at these targets, in this run or in checks.txt, is theirs */
        if (memGet(at, NULL, 0, NULL, 0) == RD_CKR_RUN && !inFile(s_force[i].unit, key)) {
            memPut(at, s_force[i].pass, s_force[i].date, s_force[i].detail);
        }
        any = true;
    }
    return any;
}

/* a display change's checks (rd__ckr_hold): the file read once, written once */
static struct {
    bool on, read, found, dirty;
} s_hold;

static bool readText(const char *path)
{
    if (!s_hold.on) {
        return readFile(path);
    }
    if (!s_hold.read) {
        s_hold.read = true;
        s_hold.found = readFile(path);
    }
    return s_hold.found;
}

static void writeText(const char *file, const char *text, const char *unit)
{
    char tmp[1100];
    snprintf(tmp, sizeof tmp, "%s.tmp", file);
    FILE *f = ico_fopen(tmp, "wb");
    if (f == NULL) {
        rd__log("%s: its self-test's record %s could not be written", unit, file);
        s_use.writeFailed++;
        return;
    }
    const bool ok = fputs(text, f) >= 0 && fflush(f) == 0;
    (void)ico_fsync(f);
    fclose(f);
    if (!ok || ico_rename_replace(tmp, file) != 0) {
        rd__log("%s: its self-test's record %s could not be written", unit, file);
        s_use.writeFailed++;
    }
}

void rd__ckr_hold(bool on)
{
    const char *file = fileName();
    if (!on && s_hold.dirty && file != NULL && !rhi_device_lost()) {
        writeText(file, s_text, "a display change's checks");
    }
    memset(&s_hold, 0, sizeof s_hold);
    s_hold.on = on;
}

void rd__ckr_forget(void)
{
    memset(s_mem, 0, sizeof s_mem);
    s_memNext = 0;
    s_forceN = 0;
    memset(s_forcePlain, 0, sizeof s_forcePlain);
    memset(&s_hold, 0, sizeof s_hold);
    s_startLines.n = 0;
    s_wrote.n = 0;
    s_startOver = false;
}

static void ranNote(const char *unit, const char *why)
{
    char has[80];
    s_use.ran++;
    /* a unit with more than one test asks once for each: named once */
    snprintf(has, sizeof has, "%s (", unit);
    const char *p = strstr(s_use.ranNames, has);
    if (p != NULL && (p == s_use.ranNames || p[-1] == ' ')) {
        return;
    }
    const size_t at = strlen(s_use.ranNames);
    snprintf(s_use.ranNames + at, sizeof s_use.ranNames - at, "%s%s (%s)", at ? ", " : "", unit,
             why);
}

size_t rd__ckr_text(char *out, size_t cap)
{
    if (cap > 0u) {
        out[0] = '\0';
    }
    if (!s_use.looked || cap == 0u) {
        return 0;
    }
    const int n = snprintf(
        out, cap,
        "start-up checks: the kept results (%s): %s; %d taken from it, %d checks run%s%s%s",
        fileName() != NULL ? fileName() : "no file",
        s_use.found ? "found" : "no file there yet: the first start, or it was removed", s_use.took,
        s_use.ran, s_use.ran ? ": " : "", s_use.ranNames,
        s_use.writeFailed ? "; their results could NOT be written: the next start runs them again"
                          : "");
    return n < 0 ? 0u : (size_t)n < cap ? (size_t)n : cap - 1u;
}

void rd__ckr_line(void)
{
    char t[2400];
    if (rd__ckr_text(t, sizeof t) > 0u) {
        rd__log("%s", t);
    }
    s_startOver = true;
    memset(&s_use, 0, sizeof s_use);
}

int rd__ckr_lookup(const char *unit, const char *const *wordNames, const char *inputs, char *date,
                   size_t dateCap, char *detail, size_t detailCap)
{
    if (date && dateCap) {
        date[0] = '\0';
    }
    if (detail && detailCap) {
        detail[0] = '\0';
    }
    const char *file = fileName();
    if (file == NULL || !g_rd.hasDevice) {
        rd__check_will_run("no file of kept results");
        return RD_CKR_RUN; /* no record (the tests' tools) */
    }
    const bool found = readText(file);
    if (!s_use.looked) {
        s_use.looked = true;
        s_use.found = found; /* as the start found it: the checks write it */
    }
    char wb[160], why[320];
    const char *lr = getenv("ICO_LOSS_ROW");
    int recorded = RD_CKR_RUN, v = RD_CKR_RUN;
    /* under the second-source guard's level, then as a verdict that holds at
       every one (rd__ckr_store); without a guard the two keys are one */
    const int keys = rd__checks_digest_any() != rd__checks_digest() ? 2 : 1;
    for (int k = 0; k < keys && v == RD_CKR_RUN && recorded == RD_CKR_RUN; k++) {
        char key[700];
        s_keyAny = k > 0;
        keyOf(inputs, key, sizeof key);
        s_keyAny = false;
        /* a line this run wrote is no line of the run that ended badly */
        const uint64_t own = markOf(unit, strlen(unit), key, strlen(key));
        const char *skip = marked(&s_wrote, own) ? NULL : getenv("ICO_RATECARD_SKIP");
        if (!s_startOver) {
            mark(&s_startLines, own);
        }
        v = rd_ckr_choose(s_text, unit, key, wordSet(wordNames, wb, sizeof wb), skip,
                          lr != NULL ? strtol(lr, NULL, 10) : 0, &recorded, date, dateCap, detail,
                          detailCap, why, sizeof why);
        if (recorded == RD_CKR_RUN && why[0] == '\0') {
            v = memGet(own, date, dateCap, detail, detailCap); /* pushed out of the file since */
        }
        if (v != RD_CKR_RUN) {
            rd__check_took(keys == 1 || k > 0);
            forceNote(rd__check_running(), unit, inputs, v == RD_CKR_PASSED, keys == 1 || k > 0,
                      date ? date : "?", detail);
        }
    }
    if (recorded != RD_CKR_RUN && v == RD_CKR_RUN) {
        rd__log("%s: its recorded self-test (%s on %s) not taken: %s; the test runs", unit,
                recorded == RD_CKR_PASSED ? "passed" : "failed", date, why);
    }
    if (v != RD_CKR_RUN) {
        s_use.took++;
        s_took++;
    } else {
        char line[64];
        rd__check_will_run(recorded != RD_CKR_RUN ? "again: its kept result is not taken"
                                                  : "no kept result at this size");
        s_ran++;
        snprintf(line, sizeof line, "\n%s\t", unit);
        const size_t ul = strlen(unit);
        const bool other =
            strstr(s_text, line) != NULL || (strncmp(s_text, unit, ul) == 0 && s_text[ul] == '\t');
        ranNote(unit, recorded != RD_CKR_RUN ? "kept result not taken"
                      : other                ? "kept for another driver, build or size"
                                             : "no result kept");
    }
    return v;
}

void rd__ckr_store(const char *unit, const char *const *wordNames, const char *inputs, bool pass,
                   const char *detail)
{
    const char *file = fileName();
    char wb[160];
    const char *lr = getenv("ICO_LOSS_ROW");
    if (g_rd.hasDevice && rhi_device_lost()) {
        rd__log("%s: its self-test's result is not recorded: the graphics device was lost", unit);
        return;
    }
    if (file == NULL || !g_rd.hasDevice || wordSet(wordNames, wb, sizeof wb) != NULL ||
        (lr != NULL && strtol(lr, NULL, 10) > 0)) {
        return;
    }
    char key[700], now[32];
    const bool any = rd__check_guard_free();
    s_keyAny = any;
    keyOf(inputs, key, sizeof key);
    s_keyAny = false;
    const time_t t = time(NULL);
    struct tm tmv;
#if defined(_WIN32)
    localtime_s(&tmv, &t);
#else
    localtime_r(&t, &tmv);
#endif
    if (strftime(now, sizeof now, "%Y-%m-%d %H:%M", &tmv) == 0) {
        snprintf(now, sizeof now, "?");
    }
    (void)readText(file);
    static char out[sizeof s_text];
    const uint64_t own = markOf(unit, strlen(unit), key, strlen(key));
    mark(&s_wrote, own);
    if (!s_startOver) {
        mark(&s_startLines, own);
    }
    (void)rd_ckr_put_held(s_text, unit, pass, now, detail, key, out, sizeof out, startLine);
    memPut(own, pass, now, detail);
    if (s_storeFor < 0) {
        rd__check_stored();
        forceNote(rd__check_running(), unit, inputs, pass, any, now, detail);
    } else {
        /* another check's line, written while this one runs: no verdict of it */
        forceNote(s_storeFor, unit, inputs, pass, rd__check_guard_free_id(s_storeFor), now, detail);
    }
    if (s_hold.on) {
        memcpy(s_text, out, strlen(out) + 1u);
        s_hold.found = s_hold.dirty = true;
        return;
    }
    writeText(file, out, unit);
}

int rd__ckr_take(const char *unit, const char *inputs, char *was, size_t wasCap, char *detail,
                 size_t detailCap)
{
    char date[48];
    if (was != NULL && wasCap > 0) {
        was[0] = '\0';
    }
    const int v =
        rd__ckr_lookup(unit, rd_ckr_unit_words(unit), inputs, date, sizeof date, detail, detailCap);
    if (v != RD_CKR_RUN && was != NULL && wasCap > 0) {
        snprintf(was, wasCap, "%s on %s under %s, not rerun",
                 v == RD_CKR_PASSED ? "passed" : "failed", date, rd__ckr_version());
    }
    return v;
}

int rd__ckr_front(const char *unit, const char *inputs, char *was, size_t wasCap, char *detail,
                  size_t detailCap)
{
    const int v = rd__ckr_take(unit, inputs, was, wasCap, detail, detailCap);
    if (v == RD_CKR_PASSED) {
        rd__log("%s: on (self-test %s)", unit, was);
    } else if (v == RD_CKR_FAILED) {
        rd__log("%s: off for the run (self-test %s)", unit, was);
    }
    return v;
}

void rd__ckr_keep(const char *unit, const char *inputs, bool pass, const char *detail)
{
    rd__ckr_store(unit, rd_ckr_unit_words(unit), inputs, pass, detail);
}

void rd__ckr_keep_at(int check, const char *unit, const char *inputs, bool pass, const char *detail,
                     uint64_t digest)
{
    s_storeFor = check;
    s_keyDigest = digest;
    s_keyDigestSet = true;
    rd__ckr_store(unit, rd_ckr_unit_words(unit), inputs, pass, detail);
    s_keyDigestSet = false;
    s_storeFor = -1;
}

void rd__ckr_targets(char *out, size_t cap)
{
    const RdTargetRec *sc = g_rd.inited ? rd__target_rec(rd_target(RD_TARGET_SCENE).id) : NULL;
    const RdTargetRec *dc = g_rd.inited ? rd__target_rec(rd_target(RD_TARGET_DISPLAY).id) : NULL;
    snprintf(out, cap, "SCENE %ux%u GS %ux%u, DISPLAY %ux%u, %s", sc ? sc->tw : 0u,
             sc ? sc->th : 0u, sc ? sc->w : 0u, sc ? sc->h : 0u, dc ? dc->tw : 0u, dc ? dc->th : 0u,
             g_rd.noDual ? "two-pass blend" : "dual-source blend");
}

void rd__ckr_vu_inputs(char *out, size_t cap)
{
    char tg[160];
    rd__ckr_targets(tg, sizeof tg);
    /* the pre-pass as the checks draw: with it where it is on, whatever play
       draws with just then (rd_pp_judge_run.h) */
    snprintf(out, cap,
             "%s, VU pre-pass %s (%s), zero-area cull %s, discard-free twins %s, fast pixel build "
             "%s, one-pass blend %s, destination read %u, depth first %s, native draw %s",
             tg, g_rd.vuPrepass ? "on" : "off", rd__vu_record_name(),
             rd__vu_zero_on() ? "on" : "off", rd__nd_on() ? "on" : "off",
             rd__fps_on() ? "on" : "off", rd__op_on() ? "on" : "off", (unsigned)g_rd.dstMode,
             rd__zf_on() ? "on" : "off",
             rd_native_draw_on() && !rd__native_held() ? "drawing" : "off");
}
