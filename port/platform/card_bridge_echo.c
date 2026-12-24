/*
 * port/platform/card_bridge_echo.c
 *
 * The bridge program's lines in the 10 s block (card_bridge_echo.h).
 */
#include "card_bridge_echo.h"

#include <stdio.h>
#include <string.h>

unsigned card_bridge_echo(CardBridgeEcho *e, const char *path, void (*line)(const char *text))
{
    FILE *f = path[0] != '\0' ? fopen(path, "rb") : NULL;
    char text[sizeof e->last], words[96];
    unsigned block = 0, skipped = 0;

    if (f == NULL) {
        return 0;
    }
    if (fseek(f, 0, SEEK_END) == 0 && ftell(f) < e->at) {
        e->at = 0;
    }
    if (fseek(f, e->at, SEEK_SET) != 0) {
        fclose(f);
        return 0;
    }
    while (fgets(text, sizeof text, f) != NULL) {
        const size_t n = strlen(text);
        if (n == 0 || (text[n - 1] != '\n' && n + 1 < sizeof text)) {
            break; /* still being written: the next block's */
        }
        e->at = ftell(f);
        text[strcspn(text, "\r\n")] = '\0';
        if (text[0] == '\0' || strstr(text, "ScopeTimer") != NULL) {
            continue;
        }
        if (block >= CARD_BRIDGE_ECHO_BLOCK || e->written >= CARD_BRIDGE_ECHO_RUN ||
            strcmp(text, e->last) == 0) {
            skipped++;
            continue;
        }
        snprintf(e->last, sizeof e->last, "%s", text);
        line(text);
        e->written++;
        block++;
    }
    fclose(f);
    const unsigned was = e->skipped;
    e->skipped += skipped;
    /* past the run's count of lines, a word at every hundredth alone */
    if (skipped != 0 && (e->written < CARD_BRIDGE_ECHO_RUN || e->skipped / 100u != was / 100u)) {
        snprintf(words, sizeof words, "(%u more in these 10 s, %u in all: its file has them)",
                 skipped, e->skipped);
        line(words);
    }
    return block;
}
