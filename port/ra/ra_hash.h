/*
 * port/ra/ra_hash.h
 *
 * The disc's RetroAchievements hash, worked out the way rcheevos's
 * rc_hash_ps2 does (docs/port/RA.md, "The game's hash"; rcheevos v12.5.0
 * src/rhash/hash_disc.c, not built here):
 *
 *   1. the boot file's name from SYSTEM.CNF's first 2047 bytes: the BOOT2
 *      line's value after '=', without a leading "cdrom0:" and any '\'
 *      after it, up to a space or ';' ("SCES_507.60");
 *   2. MD5 of that name's bytes followed by the boot file's bytes (its
 *      whole size, at most ICO_RA_HASH_FILE_MAX).
 *
 * Pure C: the file reads come through a function, so the test feeds bytes
 * and the program reads the mounted disc (ra_host_live.c).
 */
#ifndef ICO_PORT_RA_HASH_H
#define ICO_PORT_RA_HASH_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* rcheevos's limits: SYSTEM.CNF's bytes it reads, and the most of the boot
   file it hashes (rc_hash_internal.h MAX_BUFFER_SIZE) */
#define ICO_RA_HASH_CNF_MAX 2047
#define ICO_RA_HASH_FILE_MAX (64u * 1024u * 1024u)

/* The boot file's name from SYSTEM.CNF's text (the first len bytes, at most
   ICO_RA_HASH_CNF_MAX of them are looked at) into out: its length, or 0
   when there is no BOOT2 line or the name does not fit in n. */
size_t ico_ra_hash_boot_name(const char *cnf, size_t len, char *out, size_t n);

/* Reads up to n bytes of the boot file at offset into dst: the bytes read
   (short only at the end), or -1 on a read error */
typedef int64_t (*IcoRaHashReadFn)(void *user, uint64_t offset, void *dst, size_t n);

/* The hash, 32 lowercase hex digits and the end, into out: the name's bytes
   then size bytes read through fn (size capped at ICO_RA_HASH_FILE_MAX).
   0, or -1 when a read failed or came back short. */
int ico_ra_hash_compute(const char *name, uint64_t size, IcoRaHashReadFn fn, void *user,
                        char out[33]);

#ifdef __cplusplus
}
#endif

#endif
