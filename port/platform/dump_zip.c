/*
 * port/platform/dump_zip.c
 *
 * F12's zip (dump_zip.h), written with miniz at its default compression;
 * the device-loss zip stored (no compression: the watchdog's thread writes
 * it after a GPU hang, where the time a deflate takes is time the hung run
 * is not ended in; issue 123).
 */
#include "dump_zip.h"
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "host_fs.h"
#include "miniz.h"

static size_t (*volatile s_ledger_fn)(char *out, size_t cap);

void ico_dump_zip_set_ledger(size_t (*fn)(char *out, size_t cap))
{
    s_ledger_fn = fn;
}

/* the scene ledger's text into z beside the log: 1 added or none to add,
   0 the add failed */
static int add_ledger(mz_zip_archive *z, mz_uint level)
{
    size_t (*fn)(char *, size_t) = s_ledger_fn;

    enum { LEDGER_BYTES = 64 * 1024 };

    if (fn == NULL) {
        return 1;
    }
    char *text = malloc(LEDGER_BYTES);
    if (text == NULL) {
        return 1; /* the zip without it */
    }
    const size_t n = fn(text, LEDGER_BYTES);
    const int ok =
        n == 0 || mz_zip_writer_add_mem(z, "scene-ledger.txt", text,
                                        n < LEDGER_BYTES ? n : LEDGER_BYTES - 1, level) != 0;
    free(text);
    return ok;
}

static size_t (*volatile s_pictures_fn)(char *out, size_t cap);
static volatile size_t s_pictures_cap;

void ico_dump_zip_set_pictures(size_t (*fn)(char *out, size_t cap), size_t cap)
{
    s_pictures_cap = cap;
    s_pictures_fn = fn;
}

/* the per-picture table into z beside the log (pic_log.h): 1 added or none
   to add (or no memory for it: the zip without it), 0 the add failed */
static int add_pictures(mz_zip_archive *z, mz_uint level)
{
    size_t (*fn)(char *, size_t) = s_pictures_fn;
    const size_t cap = s_pictures_cap;

    if (fn == NULL || cap < 2) {
        return 1;
    }
    char *text = malloc(cap);
    if (text == NULL) {
        return 1;
    }
    const size_t n = fn(text, cap);
    const int ok =
        n == 0 || mz_zip_writer_add_mem(z, "pictures.txt", text, n < cap ? n : cap - 1, level) != 0;
    free(text);
    return ok;
}

#if ICO_DIAG179
/* issue 179's test build: the same two texts for its own share zip, which
   is written to the disc as it goes (window_diag179.c share_zip); 0: none */
size_t ico_dump_zip_ledger_text(char *out, size_t cap)
{
    size_t (*fn)(char *, size_t) = s_ledger_fn;
    return fn != NULL && cap > 1 ? fn(out, cap) : 0;
}

size_t ico_dump_zip_pictures_text(char *out, size_t cap, size_t *want)
{
    size_t (*fn)(char *, size_t) = s_pictures_fn;
    *want = s_pictures_cap;
    return fn != NULL && cap > 1 && cap >= s_pictures_cap ? fn(out, cap) : 0;
}
#endif

static void say(char *why, size_t why_size, const char *what, const char *detail)
{
    if (why != NULL && why_size > 0) {
        snprintf(why, why_size, "%s%s%s", what, detail != NULL ? ": " : "",
                 detail != NULL ? detail : "");
    }
}

/* say with a format */
static void say_fmt(char *why, size_t why_size, const char *fmt, ...)
{
    va_list ap;

    if (why == NULL || why_size == 0) {
        return;
    }
    va_start(ap, fmt);
    vsnprintf(why, why_size, fmt, ap);
    va_end(ap);
}

/* the file's bytes in a malloc block (NULL when it cannot be read); when
   it cannot, *where says where (1 opening, 2 reading) and *err the errno
   there (either may be NULL) */
static void *read_all_ex(const char *path, size_t *size, int *where, int *err)
{
    FILE *f;
    unsigned char *buf = NULL;
    size_t cap = 0, n = 0;
    int e = 0, st = 0;

    errno = 0;
    f = ico_fopen(path, "rb");
    if (f == NULL) {
        e = errno != 0 ? errno : EIO;
        if (where != NULL) {
            *where = 1;
        }
        if (err != NULL) {
            *err = e;
        }
        return NULL;
    }
    /* read until the end rather than trusting a size: the log is still
       growing and a character device or link has none */
    for (;;) {
        if (n == cap) {
            const size_t ncap = cap == 0 ? 65536 : cap * 2;
            unsigned char *nb = realloc(buf, ncap);

            if (nb == NULL) {
                e = ENOMEM;
                st = 2;
                break;
            }
            buf = nb;
            cap = ncap;
        }
        const size_t got = fread(buf + n, 1, cap - n, f);

        n += got;
        if (got == 0) {
            break;
        }
    }
    if (st == 0 && ferror(f)) {
        e = errno != 0 ? errno : EIO;
        st = 2;
    }
    fclose(f);
    if (st != 0) {
        free(buf);
        if (where != NULL) {
            *where = st;
        }
        if (err != NULL) {
            *err = e;
        }
        return NULL;
    }
    *size = n;
    return buf;
}

static void *read_all(const char *path, size_t *size)
{
    return read_all_ex(path, size, NULL, NULL);
}

static const char *base_name(const char *path)
{
    const char *b = path;

    for (const char *p = path; *p != '\0'; p++) {
        if (*p == '/' || *p == '\\') {
            b = p + 1;
        }
    }
    return b;
}

/* The entries e[0..n) and, when it can be read, log_path (under its own
   name) into zip_path at miniz's level (MZ_DEFAULT_LEVEL deflated,
   MZ_NO_COMPRESSION stored): 0 both, 1 the entries alone (no log), -1 nothing
   written (why). Nothing is deleted. */
static int mem_zip(const char *zip_path, const IcoZipMem *e, int n, const char *log_path,
                   mz_uint level, char *why, size_t why_size)
{
    mz_zip_archive z;
    void *out = NULL;
    size_t out_size = 0, log_size = 0;
    void *log = log_path != NULL && log_path[0] != '\0' ? read_all(log_path, &log_size) : NULL;
    int r = -1;

    memset(&z, 0, sizeof(z));
    if (n < 1 || n > ICO_ZIP_MEM_MAX) {
        say(why, why_size, "no dump to add", NULL);
    } else if (!mz_zip_writer_init_heap(&z, 0, 0)) {
        say(why, why_size, "cannot start the archive",
            mz_zip_get_error_string(mz_zip_get_last_error(&z)));
    } else {
        int ok = 1;

        for (int i = 0; i < n && ok; i++) {
            ok = mz_zip_writer_add_mem(&z, e[i].name, e[i].data, e[i].size, level) != 0;
        }
        if (ok && log != NULL) {
            ok = mz_zip_writer_add_mem(&z, base_name(log_path), log, log_size, level) != 0;
            /* what the last stages held and left out, beside the log */
            ok = ok && add_ledger(&z, level);
            /* every picture of the last minutes, beside the log */
            ok = ok && add_pictures(&z, level);
        }
        if (!ok) {
            say(why, why_size, "cannot add to the archive",
                mz_zip_get_error_string(mz_zip_get_last_error(&z)));
            mz_zip_writer_end(&z);
        } else if (!mz_zip_writer_finalize_heap_archive(&z, &out, &out_size)) {
            say(why, why_size, "cannot finish the archive",
                mz_zip_get_error_string(mz_zip_get_last_error(&z)));
            mz_zip_writer_end(&z);
        } else {
            mz_zip_writer_end(&z);
            /* under another name until it is whole: a run ended half way
               leaves no cut zip under this one */
            char tmp[4200];

            snprintf(tmp, sizeof(tmp), "%s.tmp", zip_path);
            FILE *f = ico_fopen(tmp, "wb");
            const int wrote = f != NULL && fwrite(out, 1, out_size, f) == out_size;

            if (f != NULL && fclose(f) != 0) {
                r = -1;
            } else if (wrote && ico_rename_replace(tmp, zip_path) == 0) {
                r = log != NULL ? 0 : 1;
            }
            if (r < 0) {
                say(why, why_size, "cannot write", zip_path);
                if (f != NULL) {
                    ico_remove(tmp);
                }
            }
            mz_free(out);
        }
    }
    free(log);
    return r;
}

int ico_zip_mem_files(const char *zip_path, const IcoZipMem *e, int n, const char *log_path,
                      int stored, char *why, size_t why_size)
{
    return mem_zip(zip_path, e, n, log_path,
                   stored ? (mz_uint)MZ_NO_COMPRESSION : (mz_uint)MZ_DEFAULT_LEVEL, why, why_size);
}

/* the files paths[0..n) and, when it can be read, log_path, each under its
   own name, as mem_zip; the loose files deleted after; as
   ico_frame_dump_zip's result (0, 1 or -1) */
static int files_zip(const char *zip_path, const char *const *paths, int n, const char *log_path,
                     mz_uint level, char *why, size_t why_size)
{
    void *data[ICO_LOSS_DUMP_FILES_MAX] = {NULL};
    size_t size[ICO_LOSS_DUMP_FILES_MAX] = {0};
    IcoZipMem e[ICO_LOSS_DUMP_FILES_MAX];
    int r = -1, have = 1;

    if (n < 1 || n > ICO_LOSS_DUMP_FILES_MAX) {
        say(why, why_size, "no dump to add", NULL);
        return -1;
    }
    for (int i = 0; i < n && have; i++) {
        data[i] = read_all(paths[i], &size[i]);
        if (data[i] == NULL) {
            say(why, why_size, "cannot read the dump", paths[i]);
            have = 0;
        }
        e[i].name = base_name(paths[i]);
        e[i].data = data[i];
        e[i].size = size[i];
    }
    if (have) {
        r = mem_zip(zip_path, e, n, log_path, level, why, why_size);
        for (int i = 0; r >= 0 && i < n; i++) {
            ico_remove(paths[i]);
        }
    }
    for (int i = 0; i < n; i++) {
        free(data[i]);
    }
    return r;
}

int ico_frame_dump_zip(const char *zip_path, const char *dump_path, const char *prev_path,
                       const char *log_path, char *why, size_t why_size)
{
    const char *paths[ICO_LOSS_DUMP_FILES] = {dump_path, prev_path};
    const int n = prev_path != NULL && prev_path[0] != '\0' ? 2 : 1;

    return files_zip(zip_path, paths, n, log_path, MZ_DEFAULT_LEVEL, why, why_size);
}

int ico_zip_add_file(const char *zip_path, const char *file_path, const char *entry, char *why,
                     size_t why_size, size_t *added_size)
{
    mz_zip_archive rd, wr;
    size_t zsize = 0, fsize = 0, osize = 0;
    void *zdata = read_all(zip_path, &zsize), *fdata = read_all(file_path, &fsize), *out = NULL;
    int r = -1;

    memset(&rd, 0, sizeof(rd));
    memset(&wr, 0, sizeof(wr));
    if (zdata == NULL) {
        say(why, why_size, "cannot read the zip", zip_path);
    } else if (fdata == NULL || fsize == 0) {
        say(why, why_size, "cannot read the file", file_path);
    } else if (!mz_zip_reader_init_mem(&rd, zdata, zsize, 0)) {
        say(why, why_size, "cannot open the zip",
            mz_zip_get_error_string(mz_zip_get_last_error(&rd)));
    } else {
        int ok = mz_zip_writer_init_heap(&wr, 0, 0) != 0;
        const mz_uint n = mz_zip_reader_get_num_files(&rd);

        for (mz_uint i = 0; ok && i < n; i++) {
            ok = mz_zip_writer_add_from_zip_reader(&wr, &rd, i) != 0;
        }
        /* a PNG is already deflated (stored blocks inside): the zip still
           shrinks it, so the default level */
        ok = ok && mz_zip_writer_add_mem(&wr, entry, fdata, fsize, MZ_DEFAULT_LEVEL) != 0;
        ok = ok && mz_zip_writer_finalize_heap_archive(&wr, &out, &osize) != 0;
        mz_zip_writer_end(&wr);
        mz_zip_reader_end(&rd);
        if (!ok) {
            say(why, why_size, "cannot rebuild the zip", NULL);
        } else {
            /* a temporary file renamed over the zip: a write that fails
               half way leaves the zip as it was */
            char tmp[4200];

            snprintf(tmp, sizeof(tmp), "%s.tmp", zip_path);
            FILE *f = ico_fopen(tmp, "wb");
            const int wrote = f != NULL && fwrite(out, 1, osize, f) == osize;

            if (f != NULL && fclose(f) != 0) {
                r = -1;
            } else if (wrote && ico_rename_replace(tmp, zip_path) == 0) {
                r = 0;
            }
            if (r < 0) {
                ico_remove(tmp);
                say(why, why_size, "cannot write", zip_path);
            } else if (added_size != NULL) {
                *added_size = fsize;
            }
        }
        mz_free(out);
    }
    free(zdata);
    free(fdata);
    return r;
}

int ico_zip_add_bundle(const char *zip_path, const char *const *paths, int n, const char *note_name,
                       const char *note, int *gone, char *why, size_t why_size)
{
    mz_zip_archive rd, wr;
    size_t zsize = 0, osize = 0;
    void *zdata = read_all(zip_path, &zsize), *out = NULL;
    int r = -1;

    memset(&rd, 0, sizeof(rd));
    memset(&wr, 0, sizeof(wr));
    if (zdata == NULL) {
        say(why, why_size, "cannot read the zip", zip_path);
    } else if (!mz_zip_reader_init_mem(&rd, zdata, zsize, 0)) {
        say(why, why_size, "cannot open the zip",
            mz_zip_get_error_string(mz_zip_get_last_error(&rd)));
    } else {
        int ok = mz_zip_writer_init_heap(&wr, 0, 0) != 0;
        const mz_uint cnt = mz_zip_reader_get_num_files(&rd);

        for (mz_uint i = 0; ok && i < cnt; i++) {
            ok = mz_zip_writer_add_from_zip_reader(&wr, &rd, i) != 0;
        }
        /* the files are zips already: stored; one that cannot be read now
           (gone since it was listed) is left out and named in the note, the
           others still go in */
        char *gnote = NULL;
        size_t glen = 0;
        int ngone = 0;
        for (int i = 0; ok && i < n; i++) {
            size_t fsize = 0;
            void *fdata = read_all(paths[i], &fsize);

            if (fdata == NULL || fsize == 0) {
                const char *b = base_name(paths[i]);
                const size_t add = strlen(b) + 96u;
                char *g = realloc(gnote, glen + add);

                if (g != NULL) {
                    gnote = g;
                    const int w = snprintf(gnote + glen, add,
                                           "%s: left out: gone (it could not be read when the "
                                           "report was made)\n",
                                           b);
                    glen += w > 0 && (size_t)w < add ? (size_t)w : 0u;
                }
                ngone++;
                free(fdata);
                continue;
            }
            ok = mz_zip_writer_add_mem(&wr, base_name(paths[i]), fdata, fsize, MZ_NO_COMPRESSION) !=
                 0;
            free(fdata);
        }
        if (ok && note != NULL && note_name != NULL) {
            const size_t nlen = strlen(note);
            char *full = malloc(nlen + glen + 1u);

            if (full != NULL) {
                memcpy(full, note, nlen);
                if (glen) {
                    memcpy(full + nlen, gnote, glen);
                }
                full[nlen + glen] = '\0';
            }
            ok = mz_zip_writer_add_mem(&wr, note_name, full != NULL ? full : note,
                                       full != NULL ? nlen + glen : nlen, MZ_DEFAULT_LEVEL) != 0;
            free(full);
        }
        free(gnote);
        if (gone != NULL) {
            *gone = ngone;
        }
        ok = ok && mz_zip_writer_finalize_heap_archive(&wr, &out, &osize) != 0;
        mz_zip_writer_end(&wr);
        mz_zip_reader_end(&rd);
        if (!ok) {
            say(why, why_size, "cannot rebuild the zip", NULL);
        } else {
            char tmp[4200];

            snprintf(tmp, sizeof(tmp), "%s.tmp", zip_path);
            FILE *f = ico_fopen(tmp, "wb");
            const int wrote = f != NULL && fwrite(out, 1, osize, f) == osize;

            if (f != NULL && fclose(f) != 0) {
                r = -1;
            } else if (wrote && ico_rename_replace(tmp, zip_path) == 0) {
                r = 0;
            }
            if (r < 0) {
                ico_remove(tmp);
                say(why, why_size, "cannot write", zip_path);
            }
        }
        mz_free(out);
    }
    free(zdata);
    return r;
}

int ico_zip_move_file(const char *zip_path, const char *path, char *why, size_t why_size,
                      size_t *added_size)
{
    if (ico_zip_add_file(zip_path, path, base_name(path), why, why_size, added_size) != 0) {
        return -1;
    }
    ico_remove(path);
    return 0;
}

int ico_loss_dump_zip(const char *zip_path, const char *lost_path, const char *before_path,
                      const char *log_path, int stored, char *why, size_t why_size)
{
    const char *paths[ICO_LOSS_DUMP_FILES] = {lost_path, before_path};
    const int n = before_path != NULL && before_path[0] != '\0' ? 2 : 1;

    return files_zip(zip_path, paths, n, log_path,
                     stored ? (mz_uint)MZ_NO_COMPRESSION : (mz_uint)MZ_DEFAULT_LEVEL, why,
                     why_size);
}

int ico_loss_dump_zip_files(const char *zip_path, const char *const *paths, int n,
                            const char *log_path, int stored, char *why, size_t why_size)
{
    return files_zip(zip_path, paths, n, log_path,
                     stored ? (mz_uint)MZ_NO_COMPRESSION : (mz_uint)MZ_DEFAULT_LEVEL, why,
                     why_size);
}

int ico_loss_dump_path(char *out, size_t size, const char *dir, const char *stamp)
{
    const size_t n = strlen(dir);
    const char *sep = n > 0 && (dir[n - 1] == '/' || dir[n - 1] == '\\') ? "" : "/";
    const int c = snprintf(out, size, "%s%sloss-%s.zip", dir, sep, stamp);

    return c < 0 || (size_t)c >= size ? -1 : 0;
}

/* ico_loss_dump_prune's walk: the loss zips' paths, in name order */
typedef struct PruneList {
    char (*paths)[1024];
    int count, cap;
    const char *prefix; /* "loss-" or "slow-" */
} PruneList;

static int is_loss_zip(const char *name, const char *prefix)
{
    const size_t n = strlen(name), p = strlen(prefix);

    return n > p + 4 && strncmp(name, prefix, p) == 0 && strcmp(name + n - 4, ".zip") == 0;
}

static int prune_visit(const char *path, const char *name, void *user)
{
    PruneList *l = (PruneList *)user;

    if (!is_loss_zip(name, l->prefix) || strlen(path) >= sizeof(l->paths[0])) {
        return 0;
    }
    if (l->count == l->cap) {
        const int ncap = l->cap ? l->cap * 2 : 16;
        char (*np)[1024] = realloc(l->paths, (size_t)ncap * sizeof(l->paths[0]));

        if (np == NULL) {
            return 1;
        }
        l->paths = np;
        l->cap = ncap;
    }
    memcpy(l->paths[l->count++], path, strlen(path) + 1);
    return 0;
}

static int prune_zips(const char *dir, const char *prefix, int keep, const char *protect,
                      IcoPruneInfo *info)
{
    PruneList l = {NULL, 0, 0, prefix};
    int removed = 0, prot = -1;
    const int k = keep > 0 ? keep : 0;

    if (info != NULL) {
        memset(info, 0, sizeof(*info));
    }
    if (ico_dir_walk(dir, 0, prune_visit, &l) < 0) {
        free(l.paths);
        return -1;
    }
    /* the names hold the time (loss-YYYYMMDD-HHMMSS.zip): byte order is
       oldest first, until the clock goes back (a set clock, a zone, the
       hour a daylight saving change repeats): then a zip written now can
       sort before older ones, and by name alone it is the first to go */
    if (protect != NULL && protect[0] != '\0') {
        for (int i = 0; i < l.count; i++) {
            if (strcmp(base_name(l.paths[i]), base_name(protect)) == 0) {
                prot = i;
            }
        }
    }
    if (info != NULL) {
        info->found = l.count;
        info->saved = prot >= 0 && prot + k < l.count;
    }
    {
        /* the protected zip counts as one of the kept */
        const int others = l.count - (prot >= 0 ? 1 : 0);
        const int room = k - (prot >= 0 ? 1 : 0);
        int seen = 0;

        for (int i = 0; i < l.count && others - seen > (room > 0 ? room : 0); i++) {
            if (i == prot) {
                continue;
            }
            seen++;
            if (ico_remove(l.paths[i]) == 0) {
                const char *b = base_name(l.paths[i]);
                const size_t used = info != NULL ? strlen(info->names) : 0;

                removed++;
                if (info != NULL && used + 1 < sizeof(info->names)) {
                    snprintf(info->names + used, sizeof(info->names) - used, "%s%s",
                             used ? ", " : "", b);
                }
            }
        }
    }
    if (info != NULL) {
        info->removed = removed;
    }
    free(l.paths);
    return removed;
}

int ico_loss_dump_prune(const char *dir, int keep)
{
    return prune_zips(dir, "loss-", keep, NULL, NULL);
}

int ico_loss_dump_prune_except(const char *dir, int keep, const char *zip_path, IcoPruneInfo *info)
{
    return prune_zips(dir, "loss-", keep, zip_path, info);
}

int ico_slow_dump_path(char *out, size_t size, const char *dir, const char *stamp)
{
    const size_t n = strlen(dir);
    const char *sep = n > 0 && (dir[n - 1] == '/' || dir[n - 1] == '\\') ? "" : "/";
    const int c = snprintf(out, size, "%s%sslow-%s.zip", dir, sep, stamp);

    return c < 0 || (size_t)c >= size ? -1 : 0;
}

int ico_slow_dump_prune(const char *dir, int keep)
{
    return prune_zips(dir, "slow-", keep, NULL, NULL);
}

void *ico_dump_zip_extract_why(const char *zip_path, int nth, size_t *size, char *name,
                               size_t name_size, char *why, size_t why_size)
{
    mz_zip_archive z;
    void *data = NULL, *zip = NULL;
    size_t zip_size = 0;
    int where = 0, err = 0, want = nth;
    char seen[400] = "", fail[240] = "";
    mz_uint frames = 0;

    if (why != NULL && why_size > 0) {
        why[0] = '\0';
    }
    zip = read_all_ex(zip_path, &zip_size, &where, &err);
    if (zip == NULL) {
        /* ENOENT is a file that is gone, EACCES one the app may not read,
           EIO or ENOMEM a read that broke */
        say_fmt(why, why_size, "cannot %s %s: %s (errno %d)", where == 1 ? "open" : "read",
                zip_path, strerror(err), err);
        return NULL;
    }
    memset(&z, 0, sizeof(z));
    if (zip_size == 0 || !mz_zip_reader_init_mem(&z, zip, zip_size, 0)) {
        say_fmt(why, why_size, "%s is not a zip: %zu bytes, %s", zip_path, zip_size,
                zip_size == 0 ? "an empty file"
                              : mz_zip_get_error_string(mz_zip_get_last_error(&z)));
        free(zip);
        return NULL;
    }
    const mz_uint n = mz_zip_reader_get_num_files(&z);

    for (mz_uint i = 0; i < n && data == NULL && fail[0] == '\0'; i++) {
        mz_zip_archive_file_stat st;

        if (!mz_zip_reader_file_stat(&z, i, &st) || st.m_is_directory) {
            continue;
        }
        const size_t len = strlen(st.m_filename), used = strlen(seen);
        const int isDump = len >= 7 && strcmp(st.m_filename + len - 7, ".rddump") == 0;

        if (used + 1 < sizeof(seen)) {
            snprintf(seen + used, sizeof(seen) - used, "%s%.80s (%llu bytes)", used ? ", " : "",
                     base_name(st.m_filename), (unsigned long long)st.m_uncomp_size);
        }
        if (!isDump) {
            continue;
        }
        frames++;
        if (want-- > 0) {
            continue;
        }
        data = mz_zip_reader_extract_to_heap(&z, i, size, 0);
        if (data != NULL && name != NULL && name_size > 0) {
            snprintf(name, name_size, "%s", base_name(st.m_filename));
        }
        if (data == NULL) {
            /* the nth frame is this entry: a damaged one is said, never
               passed over for the next .rddump (which would be returned as
               frame nth with an empty reason) */
            snprintf(fail, sizeof(fail), "%.80s (%llu bytes) could not be extracted: %s",
                     base_name(st.m_filename), (unsigned long long)st.m_uncomp_size,
                     mz_zip_get_error_string(mz_zip_get_last_error(&z)));
        }
    }
    if (data == NULL) {
        if (fail[0] != '\0') {
            say_fmt(why, why_size, "%s is a zip (%zu bytes) whose frame entry %s", zip_path,
                    zip_size, fail);
        } else {
            say_fmt(why, why_size,
                    "%s is a zip (%zu bytes, %u entr%s) with no frame number %d (.rddump) inside "
                    "(%u found); it holds: %s",
                    zip_path, zip_size, (unsigned)n, n == 1 ? "y" : "ies", nth + 1,
                    (unsigned)frames, seen[0] != '\0' ? seen : "nothing");
        }
    }
    mz_zip_reader_end(&z);
    free(zip);
    return data;
}

void *ico_dump_zip_extract_nth(const char *zip_path, int nth, size_t *size, char *name,
                               size_t name_size)
{
    return ico_dump_zip_extract_why(zip_path, nth, size, name, name_size, NULL, 0);
}

void *ico_dump_zip_extract(const char *zip_path, size_t *size, char *name, size_t name_size)
{
    return ico_dump_zip_extract_nth(zip_path, 0, size, name, name_size);
}

static const char *const kSweepName[ICO_SWEEP_COUNT] = {"4x3", "16x9", "32x9", "48x9", "60x9"};

const char *ico_sweep_aspect_name(int i)
{
    return i >= 0 && i < ICO_SWEEP_COUNT ? kSweepName[i] : "";
}

float ico_sweep_aspect_value(int i)
{
    static const float v[ICO_SWEEP_COUNT] = {4.0f / 3.0f, 16.0f / 9.0f, 32.0f / 9.0f, 48.0f / 9.0f,
                                             60.0f / 9.0f};

    return i >= 0 && i < ICO_SWEEP_COUNT ? v[i] : 0.0f;
}

int ico_sweep_zip(const char *zip_path, const char *prefix, char *why, size_t why_size)
{
    mz_zip_archive z;
    void *out = NULL;
    size_t out_size = 0;
    char path[2][4096], entry[2][32];
    int have[ICO_SWEEP_COUNT] = {0}, added = 0, r = -1;
    static const char *const kExt[2] = {"rddump", "png"};

    memset(&z, 0, sizeof(z));
    if (!mz_zip_writer_init_heap(&z, 0, 0)) {
        say(why, why_size, "cannot start the archive",
            mz_zip_get_error_string(mz_zip_get_last_error(&z)));
        return -1;
    }
    for (int i = 0; i < ICO_SWEEP_COUNT; i++) {
        void *data[2] = {NULL, NULL};
        size_t size[2] = {0, 0};
        int ok = 1;

        for (int k = 0; k < 2; k++) {
            snprintf(path[k], sizeof(path[k]), "%s%s.%s", prefix, kSweepName[i], kExt[k]);
            snprintf(entry[k], sizeof(entry[k]), "%s.%s", kSweepName[i], kExt[k]);
            data[k] = read_all(path[k], &size[k]);
            ok = ok && data[k] != NULL;
        }
        for (int k = 0; ok && k < 2; k++) {
            ok = mz_zip_writer_add_mem(&z, entry[k], data[k], size[k], MZ_DEFAULT_LEVEL) != 0;
        }
        free(data[0]);
        free(data[1]);
        if (ok) {
            have[i] = 1;
            added++;
        } else if (data[0] != NULL || data[1] != NULL) {
            /* one file of the pair is missing: that aspect is left out (a
               member half added cannot be taken back, so a failed add ends
               the archive) */
            if (mz_zip_get_last_error(&z) != MZ_ZIP_NO_ERROR) {
                say(why, why_size, "cannot add to the archive",
                    mz_zip_get_error_string(mz_zip_get_last_error(&z)));
                mz_zip_writer_end(&z);
                return -1;
            }
        }
    }
    if (added == 0) {
        say(why, why_size, "no aspect has both its dump and its picture", prefix);
        mz_zip_writer_end(&z);
        return -1;
    }
    if (!mz_zip_writer_finalize_heap_archive(&z, &out, &out_size)) {
        say(why, why_size, "cannot finish the archive",
            mz_zip_get_error_string(mz_zip_get_last_error(&z)));
        mz_zip_writer_end(&z);
        return -1;
    }
    mz_zip_writer_end(&z);
    FILE *f = ico_fopen(zip_path, "wb");
    const int wrote = f != NULL && fwrite(out, 1, out_size, f) == out_size;

    if (f != NULL && fclose(f) != 0) {
        r = -1;
    } else if (wrote) {
        r = added;
    }
    if (r < 0) {
        say(why, why_size, "cannot write", zip_path);
        ico_remove(zip_path);
    } else {
        for (int i = 0; i < ICO_SWEEP_COUNT; i++) {
            for (int k = 0; have[i] && k < 2; k++) {
                snprintf(path[k], sizeof(path[k]), "%s%s.%s", prefix, kSweepName[i], kExt[k]);
                ico_remove(path[k]);
            }
        }
    }
    mz_free(out);
    return r;
}
