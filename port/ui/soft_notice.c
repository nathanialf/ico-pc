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

const char *ui_soft_notice_body(UiSoftCase c, char *buf, size_t n)
{
    if (n == 0) {
        return buf;
    }
    switch (c) {
    case UI_SOFT_NO_NODE:
        snprintf(buf, n, "%s", ui_str(UI_STR_SOFT_NO_NODE));
        break;
    case UI_SOFT_NO_GROUP:
        snprintf(buf, n, "%s", ui_str(UI_STR_SOFT_NO_GROUP));
        break;
    case UI_SOFT_CHOSEN:
        snprintf(buf, n, "%s", ui_str(UI_STR_SOFT_CHOSEN));
        break;
    case UI_SOFT_NEXT:
        snprintf(buf, n, "%s", ui_str(UI_STR_SOFT_NEXT));
        break;
    case UI_SOFT_NOT_TRIED:
        snprintf(buf, n, "%s", ui_str(UI_STR_SOFT_NOT_TRIED));
        break;
    case UI_SOFT_TRY_NEXT:
        snprintf(buf, n, "%s", ui_str(UI_STR_SOFT_TRY_NEXT));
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
