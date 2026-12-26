/* rd_read_site.h: the call a read of the GPU's memory was asked by, its
 * place in the lines of rd_present_parts.h: the function's name and the
 * file and line of the call, both literals (kept as given).  Each call of a
 * read is a place of its own, two in one function and two functions of one
 * name too. */
#ifndef RD_READ_SITE_H
#define RD_READ_SITE_H

typedef struct RdReadSite {
    const char *who; /* the function, or words for it */
    const char *at;  /* such as "port/render/rd_present.c:2700" */
} RdReadSite;

#define RD_READ_STR_(x) #x
#define RD_READ_STR(x) RD_READ_STR_(x)
#define RD_READ_SITE_OF(words) ((RdReadSite){(words), __FILE__ ":" RD_READ_STR(__LINE__)})
#define RD_READ_SITE RD_READ_SITE_OF(__func__)

#endif
