/* rd_read_site.h: the call a read of the GPU's memory was asked by, its
 * place in the lines of rd_present_parts.h: the function's name and the
 * file and line of the call, both literals (kept as given).  Each call of a
 * read is a place of its own, two in one function and two functions of one
 * name too. */
#ifndef RD_READ_SITE_H
#define RD_READ_SITE_H

#include <stdbool.h>
#include <stdint.h>

typedef struct RdReadSite {
    const char *who; /* the function, or words for it */
    const char *at;  /* such as "port/render/rd_present.c:2700" */
} RdReadSite;

#define RD_READ_STR_(x) #x
#define RD_READ_STR(x) RD_READ_STR_(x)
#define RD_READ_SITE_OF(words) ((RdReadSite){(words), __FILE__ ":" RD_READ_STR(__LINE__)})
#define RD_READ_SITE RD_READ_SITE_OF(__func__)

/* rd_read_display (rd.h) with the place of the call, for the port's callers.
 * The game's debug_SnapShot calls rd_read_display itself, a function as ever:
 * a macro there would change the game's code, and with it the states an
 * Android release saved inside it (port/state_legacy/README.md, "Before a
 * merge"). */
bool rd_read_display_at(RdReadSite site, void *dst, uint32_t *w, uint32_t *h);
#define rd_read_display_here(...) rd_read_display_at(RD_READ_SITE, __VA_ARGS__)

#endif
