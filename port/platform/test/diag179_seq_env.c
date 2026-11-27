/*
 * port/platform/test/diag179_seq_env.c
 *
 * The host test's process start of issue 179's test build (rd_diag179_seq,
 * port/render/test/rd_diag179_seq.cmake): DIR/progress.txt read (a new run
 * when there is none), the start made as the window makes it before the
 * renderer starts (diag179_plan.h ico_d179_start: the resume, a lost part
 * start settled, the part's start step begun), the file written back, and
 * the part's settings printed for the script to start the tool under:
 *   group <g> lean <0|1> lost <n>
 *   set <NAME> <value>      (the value may be empty)
 *   unset <NAME>
 *   finished                (every step ended: the end screen's start,
 *                           the safe base's settings follow)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "diag179_plan.h"

int main(int argc, char **argv)
{
    static char text[256u * 1024u];
    static IcoD179Progress p;
    char path[1100], tmp[1100];
    if (argc < 2) {
        fprintf(stderr, "usage: %s DIR\n", argv[0]);
        return 2;
    }
    snprintf(path, sizeof(path), "%.1000s/progress.txt", argv[1]);
    snprintf(tmp, sizeof(tmp), "%.1000s/progress.tmp", argv[1]);
    FILE *f = fopen(path, "rb");
    const size_t n = f ? fread(text, 1, sizeof(text) - 1, f) : 0;
    if (f) {
        fclose(f);
    }
    text[n] = '\0';
    if (ico_d179_parse(&p, text, "host test") != 0) {
        ico_d179_new(&p, "host test");
    }
    IcoD179Start st;
    ico_d179_start(&p, &st);
    const size_t w = ico_d179_write(&p, text, sizeof(text));
    f = fopen(tmp, "wb");
    if (!f || fwrite(text, 1, w, f) != w || fclose(f) != 0 || rename(tmp, path) != 0) {
        fprintf(stderr, "diag179_seq_env: %s not written\n", path);
        return 1;
    }
    if (st.group < 0) {
        /* the end screen's start: the safe base's settings, as the window's */
        printf("finished\n");
    } else {
        printf("group %d lean %d lost %d\n", st.group, st.lean, st.lost);
    }
    const char *kv[16][2];
    /* the ride in's number: the host test plays no opening (none set) */
    const int k = ico_d179_group_env(&p, st.group, st.lean, NULL, NULL, kv, 16);
    for (int i = 0; i < k; i++) {
        if (kv[i][1]) {
            printf("set %s %s\n", kv[i][0], kv[i][1]);
        } else {
            printf("unset %s\n", kv[i][0]);
        }
    }
    return 0;
}
