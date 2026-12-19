/*
 * port/ui/soft_notice.c: see soft_notice.h.
 */
#include "soft_notice.h"

#include <stdio.h>
#include <string.h>

#include "strings.h"

const char *ui_soft_notice_title(void)
{
    return ui_str(UI_STR_SOFT_TITLE);
}

/* a group name the Terminal line can carry as it is: letters, digits,
   '_', '-' and '.' (the group database's own names); else "render" */
static const char *groupWord(const char *group)
{
    if (group == NULL || group[0] == '\0' || strlen(group) > 32) {
        return "render";
    }
    for (const char *s = group; *s != '\0'; s++) {
        const char c = *s;
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
              c == '_' || c == '-' || c == '.')) {
            return "render";
        }
    }
    return group;
}

const char *ui_soft_notice_body(UiSoftCase c, const char *group, char *buf, size_t n)
{
    if (n == 0) {
        return buf;
    }
    switch (c) {
    case UI_SOFT_NO_NODE:
        snprintf(buf, n, "%s", ui_str(UI_STR_SOFT_NO_NODE));
        break;
    case UI_SOFT_NO_GROUP:
        snprintf(buf, n, ui_str(UI_STR_SOFT_NO_GROUP), groupWord(group));
        break;
    case UI_SOFT_NOT_LIVE:
        snprintf(buf, n, "%s", ui_str(UI_STR_SOFT_NOT_LIVE));
        break;
    case UI_SOFT_UNKNOWN:
        snprintf(buf, n, "%s", ui_str(UI_STR_SOFT_UNKNOWN));
        break;
    default:
        snprintf(buf, n, "%s", ui_str(UI_STR_SOFT_GENERIC));
        break;
    }
    return buf;
}
