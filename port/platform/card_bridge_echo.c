/*
 * port/platform/card_bridge_echo.c
 *
 * The bridge program's lines with the time they came (card_bridge_echo.h).
 */
#include "card_bridge_echo.h"

#include <stdio.h>
#include <string.h>

/* the time of the lines just read, after them in the program's file (opened
   for appending there too, card_bridge.c) */
static void mark(CardBridgeEcho *e, const char *path, unsigned lines, double now, uint32_t replay)
{
    FILE *f = e->marks < CARD_BRIDGE_ECHO_MARKS ? fopen(path, "ab") : NULL;

    if (f == NULL) {
        return;
    }
    e->marks++;
    fprintf(f, CARD_BRIDGE_ECHO_MARK "the %u line%s above read at %.1f s, after replay %u]\n",
            lines, lines == 1 ? "" : "s", now, (unsigned)replay);
    fclose(f);
}

unsigned card_bridge_echo(CardBridgeEcho *e, const char *path, double now, uint32_t replay,
                          void (*line)(const char *text))
{
    FILE *f = path[0] != '\0' ? fopen(path, "rb") : NULL;
    char text[sizeof e->last], words[sizeof e->last + 64];
    unsigned written = 0, skipped = 0;
    int half = 0;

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
            half = 1; /* still being written: the next look's */
            break;
        }
        e->at = ftell(f);
        text[strcspn(text, "\r\n")] = '\0';
        if (text[0] == '\0' || strstr(text, "ScopeTimer") != NULL ||
            strncmp(text, CARD_BRIDGE_ECHO_MARK, sizeof CARD_BRIDGE_ECHO_MARK - 1) == 0) {
            continue;
        }
        if (e->block >= CARD_BRIDGE_ECHO_BLOCK || e->written >= CARD_BRIDGE_ECHO_RUN ||
            strcmp(text, e->last) == 0) {
            skipped++;
            continue;
        }
        snprintf(e->last, sizeof e->last, "%s", text);
        snprintf(words, sizeof words, "%s (read at %.1f s, after replay %u)", text, now,
                 (unsigned)replay);
        line(words);
        e->written++;
        e->block++;
        written++;
    }
    fclose(f);
    if (skipped != 0) {
        const size_t n = strlen(e->when);

        e->skipped += skipped;
        e->blockSkip += skipped;
        if (n + 48 < sizeof e->when) {
            snprintf(e->when + n, sizeof e->when - n, "%s%u at %.1f s, after replay %u",
                     n != 0 ? "; " : "", skipped, now, (unsigned)replay);
        }
    }
    if (written + skipped != 0 && !half) {
        mark(e, path, written + skipped, now, replay);
    }
    return written;
}

void card_bridge_echo_block(CardBridgeEcho *e, void (*line)(const char *text))
{
    char words[sizeof e->when + 96];
    const unsigned was = e->skipped - e->blockSkip;

    /* past the run's count of lines, a word at every hundredth alone */
    if (e->blockSkip != 0 &&
        (e->written < CARD_BRIDGE_ECHO_RUN || e->skipped / 100u != was / 100u)) {
        snprintf(words, sizeof words, "(%u more in these 10 s, %u in all: its file has them; %s)",
                 e->blockSkip, e->skipped, e->when);
        line(words);
    }
    e->block = e->blockSkip = 0;
    e->when[0] = '\0';
}
