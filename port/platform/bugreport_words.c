/*
 * port/platform/bugreport_words.c
 *
 * Android's end boxes' words about the phone's own bug report
 * (bugreport_words.h).
 */
#include "bugreport_words.h"

#include <stdio.h>

static const char k_words[] =
    "You can help more by adding the phone's own bug report: turn on Developer options in the "
    "phone's settings, tap Take bug report there, and add the zip it makes. It is the only file "
    "that can hold the graphics driver's own record of the problem. It also holds the phone's system logs and the "
    "list of installed apps, and may hold other personal details: look through it first, and "
    "share it only where you are happy for others to read it.";

const char *ico_bugreport_words(void)
{
    return k_words;
}

void ico_bugreport_words_append(char *out, size_t size)
{
    size_t at = 0;
    if (out == NULL || size == 0u) {
        return;
    }
    while (at < size && out[at] != '\0') {
        at++;
    }
    if (at >= size) {
        out[size - 1] = '\0';
        return;
    }
    static const char k_gap[] = "\n\n";
    const char *const parts[2] = {k_gap, k_words};
    for (int p = 0; p < 2; p++) {
        for (const char *s = parts[p]; *s != '\0' && at + 1 < size; s++) {
            out[at++] = *s;
        }
    }
    out[at] = '\0';
}

void ico_bugreport_fatal_text(char *out, size_t size, const char *what, const char *report,
                              const char *logPath)
{
    if (report != NULL && report[0] != '\0') {
        snprintf(out, size,
                 "%s\n\nYour saves are kept. To report it, send the newest file in logs that "
                 "starts with report- (this time: %s) with a few words about what you did just "
                 "before.",
                 what, report);
    } else {
        snprintf(out, size,
                 "%s\n\nYour saves are kept. To report it, send the file %s with a few words "
                 "about what you did just before.",
                 what, logPath);
    }
    ico_bugreport_words_append(out, size);
}
