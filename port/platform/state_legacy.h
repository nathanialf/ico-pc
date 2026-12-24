/*
 * port/platform/state_legacy.h
 *
 * A legacy table: what an earlier Android version's save states lack to be
 * read by this one (issue 217).  Versions before v0.11.9 saved format 2
 * records whose program words into read-only data and arm64 pages they
 * could not name (state_xbuild.h); a state of such a version is read here
 * by naming its words again, at the load, with today's rules against that
 * version's program as the table describes it (ico_xb_legacy_*).  Later
 * versions save format 3 records, which name their words themselves, but
 * compare their code under the code hash rules of their day: a table of
 * such a version ("record 3" in its manifest) holds its functions' code
 * hashes under those rules and today's (IcoXbNow.xlate), and the newest
 * release's keeps its symbol file (for the package gate,
 * tools/state_legacy_table.py gate, and the load's namesake rule,
 * state_xbuild.h ICO_XB_NAMESAKE_RULE), an earlier release's the part of
 * it the namesake rule reads (namesakes.gzip).  Per
 * version, under port/state_legacy/<name>/ (tools/state_legacy_table.py
 * builds them from the released APK; Android packages them as assets):
 *
 *   syms.gzip     the version's own libmain.syms.gz, as released (not
 *                 ".gz": Android's asset packaging un-gzips a .gz asset and
 *                 drops the extension, which left v0.11.9-rc5's tables
 *                 without their symbol file)
 *   sections.txt  its library's allocated sections ("section" lines)
 *   texts.idx     its .rodata's text runs (every run of C string literals):
 *                 per run the offset from the image start and the length,
 *                 32-bit little-endian pairs, raw deflate; the length's top
 *                 bit (ICO_LEGACY_LSTART) is set when the run starts a
 *                 literal: the byte before it in the version's .rodata is
 *                 zero, or it is the section's first (the table holds the
 *                 runs' bytes only, so the byte before a run is not here)
 *   texts.<k>.z   the runs' bytes in order, raw deflate
 *   hashes.z      every function's code hashes (code_hash.h) as this
 *                 build's table would cut and hash it: per function its
 *                 offset from the image start (32 bits), its hash under
 *                 the version's records' rules and under the table's (64 bits each),
 *                 little-endian, raw deflate.  The first hash is under the
 *                 rules the version's records hold (hash_verify_rules: 1
 *                 for a format 2 record, 2 for v0.11.9 to v0.11.15): every
 *                 unit of a record must match it, which proves the table
 *                 is the saver's build.
 *   carry.z       optional: per hashes.z row, a 16-bit count of the
 *                 version's ADRPs in that function (0xffff: not judged)
 *                 and that many bits (bytes rounded up), each set when a
 *                 paused thread can hold its page (code_hash.h
 *                 ico_code_a64_page_carried on the version's own words,
 *                 tools/code_hash_a64.py page_carried), raw deflate
 *   frames.z      optional: one bit per hashes.z row (row i: byte i / 8, bit
 *                 i % 8; the last byte's rest zero), set when a paused
 *                 thread can sit in that function (tools/state_legacy_table.py
 *                 frame_words on the version's own library), raw deflate.  A
 *                 table without it does not say, and a load then takes no
 *                 word for a leftover (state_xbuild.h ICO_XB_STALE_RULE)
 *   manifest.txt  the commit text its states carry, the platform, the kind
 *                 (release, rc), the source APK and its SHA-256, the files,
 *                 "text_index 2" (texts.idx's format: a table without it,
 *                 whose lengths carry no literal starts, is refused) and
 *                 "lstarts N" (the runs that start a literal); a format 3
 *                 version's: "record 3", "hash_verify_rules 2", its
 *                 syms.gzip and hashes.z, no sections or texts (a symbol
 *                 file over the repository's cap for one file is kept as
 *                 syms.gzip and syms.gzip.1: the tools and the loader
 *                 read both, ico_legacy_load into IcoLegacyTable.syms,
 *                 which the namesake rule places with ico_legacy_symtab)
 *   namesakes.gzip  an earlier release's format 3 table, which keeps no
 *                 syms.gzip: the lines of its symbol file the namesake rule
 *                 reads, gzip (tools/state_legacy_table.py namesakes_text):
 *                 its sections, its ico_diag_init (the anchor), and every
 *                 symbol at an address where a symbol of a name the file
 *                 holds more than once lies, in the file's order.  Placed
 *                 by ico_legacy_symtab as the whole file is, it gives every
 *                 such name's functions with the starts, numbers and count
 *                 the whole file gives (the tool proves it when it writes
 *                 the file), about 5 KB a release.  Without it an earlier
 *                 release's state that holds the start of a changed
 *                 function of a repeated name took its checkpoint (v0.12.7's
 *                 group_select, held by every state in the game's data,
 *                 for every state of v0.11.9 to v0.12.5)
 *
 * and index.txt: one line per table, "platform kind name commit".
 */
#ifndef ICO_PLATFORM_STATE_LEGACY_H
#define ICO_PLATFORM_STATE_LEGACY_H

#include <stddef.h>
#include <stdint.h>

#define ICO_LEGACY_SYMS "syms.gzip"
/* an earlier release's format 3 table (one without syms.gzip): its symbol
   file's lines that the namesake rule reads (the file list above) */
#define ICO_LEGACY_NAMESAKES "namesakes.gzip"
/* the functions a paused thread can sit in (the file list above) */
#define ICO_LEGACY_FRAMES "frames.z"
#define ICO_LEGACY_TEXT_INDEX 2       /* the manifest's text_index */
#define ICO_LEGACY_LSTART 0x80000000u /* a texts.idx length's top bit */

/* Reads the packaged file `path` (relative to the tables' root,
   "index.txt", "v0.11.8-android/syms.gzip"): 0 and *data (malloc'd), *n,
   or -1 with the reason in err (the reader's error text, at most err_n
   bytes with the NUL). */
typedef int (*IcoLegacyRead)(void *user, const char *path, void **data, size_t *n, char *err,
                             size_t err_n);

typedef struct IcoLegacyTable {
    char name[64];
    char commit[96];
    int rc;     /* a release candidate's table */
    char *syms; /* the symbol file's text with the section lines after it (a format 3
                   table's: its syms.gzip alone, else its namesakes.gzip, NULL when it
                   keeps neither) */
    size_t syms_n;
    int namesakes_only; /* syms is a format 3 table's namesakes.gzip: the lines of the
                           functions of a repeated name alone */
    /* the version's .rodata from the image start: [ro_lo, ro_hi), its text
       runs' bytes in place, zeros elsewhere */
    uint8_t *ro;
    uint64_t ro_lo, ro_hi;
    uint32_t *run;   /* n_run pairs: offset from the image start, length */
    uint8_t *lstart; /* n_run: 1 when the run starts a literal (NULL: none does) */
    size_t n_run;
    uint64_t *hash; /* n_hash triples: a function's offset from the image start, its code hash
                       under verify_rules, under hash_rules */
    size_t n_hash;
    int hash_rules;   /* the code hash rules the table's hashes follow */
    int verify_rules; /* the rules of the second column: the version's records' own */
    int record;       /* the version's records' format: 2 (everything above), 3 (the hashes
                         alone: such a record names its own words) */
    /* carry.z (optional): per hashes row, the version's ADRPs in that
       function in order, each one's bit set when a paused thread can hold
       its page (code_hash.h ico_code_a64_page_carried on the version's own
       words); NULL when the table has none */
    uint8_t *carry;     /* the bits */
    uint32_t *carry_at; /* n_hash: the row's first bit */
    uint16_t *carry_n;  /* n_hash: its ADRPs (ICO_LEGACY_UNJUDGED: none judged) */
    /* frames.z (optional): per hashes row, 1 when a paused thread can sit in
       that function, else 0; NULL when the table has none */
    uint8_t *holds;
} IcoLegacyTable;

#define ICO_LEGACY_UNJUDGED 0xFFFFu

/* By the table, whether the ADRP number `ord` (of `all` in the function
   here) of the function at image offset `off` makes a page a paused thread
   can hold in that version: 1, 0, or -1 when it does not say (no carry.z,
   no such row, the row not judged, another count of ADRPs). */
int ico_legacy_carried(const IcoLegacyTable *t, uint64_t off, uint32_t ord, uint32_t all);

/* The table of states whose header names `commit` on `platform`: 1 and
   its name, 0 when the index has none, -1 when the index cannot be read. */
int ico_legacy_find(IcoLegacyRead rd, void *user, const char *platform, const char *commit,
                    char *name, size_t n);
/* NULL and why when a file is missing, short or damaged. */
IcoLegacyTable *ico_legacy_load(IcoLegacyRead rd, void *user, const char *name, char *why,
                                size_t why_n);
void ico_legacy_free(IcoLegacyTable *t);

/* The version's symbol table placed at its saving image (env: the image,
   text and game ranges the state's record gives, the architecture; the
   anchor is the table's own ico_diag_init at image_lo plus its address).
   NULL and why. */
struct IcoSymTabEnv;
struct IcoSymTab *ico_legacy_symtab(const IcoLegacyTable *t, const struct IcoSymTabEnv *env,
                                    char *why, size_t why_n);

/* The text run holding the image offset `off`: 1 and [*lo, *hi) (image
   offsets) and *lstart (1 when the run starts a literal: the byte before
   *lo was zero), else 0. */
int ico_legacy_run(const IcoLegacyTable *t, uint64_t off, uint64_t *lo, uint64_t *hi, int *lstart);

/* The version's merged strings (the linker's SHF_MERGE | SHF_STRINGS
   sections, from its link map), as its manifest's "strings <offset> <size>"
   lines give them (hexadecimal, offsets from the image start; tables built
   from v0.12.3's rule on, tools/state_legacy_table.py build --map): up to
   max ranges into lo[] and hi[] (each [lo, hi)); their count, 0 when the
   manifest has none, -1 with why when it cannot be read or a line is
   damaged.  A load finds a text window inside one by its literal alone
   (state_xbuild.h ICO_XB_LITERAL_RULE). */
#define ICO_LEGACY_STRINGS_MAX 8
int ico_legacy_strings(IcoLegacyRead rd, void *user, const char *name, uint64_t *lo, uint64_t *hi,
                       int max, char *why, size_t why_n);

/* The version's compiler-private read-only objects (the input sections
   .rodata..L* of its link map that hold no symbol: switch tables
   .Lswitch.table.<function>, relative lookup tables .Lreltable.<function>,
   constant initialisers .L__const.<function>.<var>), as its locals.z
   records them (tables built with --map from v0.12.7's rule on): one text
   line each, raw deflate, "<offset> <size> <XXH3-64 of its bytes>
   <ordinal> <file>:<name>" (the numbers hexadecimal but the ordinal; the
   offset from the image start; the ordinal among the objects of its key
   in address order, as the next build's symbol file counts them), in
   address order and apart.  A load finds a window word inside one by the
   object alone (state_xbuild.h ICO_XB_LOCAL_RULE). */
typedef struct IcoLegacyLocal {
    uint64_t off, size;
    uint64_t hash;
    uint32_t ordinal;
    const char *key; /* in IcoLegacyLocals.str */
} IcoLegacyLocal;

typedef struct IcoLegacyLocals {
    IcoLegacyLocal *row;
    size_t n;
    char *str, *str2; /* the keys of locals.z's rows, of jumps.z's */
} IcoLegacyLocals;

/* the table's objects into out: their count, 0 (out empty) when its
   manifest lists no locals.z, -1 with why when it cannot be read or a line
   is damaged or out of order.  A table recorded before the jump-table rule
   (state_xbuild.h ICO_XB_JUMP_RULE) may list jumps.z beside it, of the same
   lines: its functions' jump tables (.rodata.<function> input sections that
   hold no symbol), merged into out in address order.
   ico_legacy_locals_free releases them. */
long ico_legacy_locals(IcoLegacyRead rd, void *user, const char *name, IcoLegacyLocals *out,
                       char *why, size_t why_n);
void ico_legacy_locals_free(IcoLegacyLocals *l);

#endif /* ICO_PLATFORM_STATE_LEGACY_H */
