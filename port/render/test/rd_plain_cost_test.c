/* rd_plain_cost_test.c: the plain draw's CPU cost on one thread, no device
 * (port/render/rd_plain_draw.h rd_plain_cost_file; the ctest rd_plain_cost,
 * test/rd_plain_cost.cmake, captures each fixture's prelit commands with a
 * replay first, ICO_RD_PLAIN_CAPTURE).  For each capture the workers' whole
 * job (the vertices, the triangles' flags, the verdicts, the records and the
 * index lists) is run REPEATS times on this thread and its time a picture
 * printed: in all, a vertex, a kept triangle, and a vertex by stage.  Fails
 * when a capture cannot be read, a draw fails to build, no vertex is
 * timed, or the cost a vertex is over CEILING ns.
 *   rd_plain_cost_test CEILING REPEATS NAME=CAPTURE... */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_plain_draw.h"

int main(int argc, char **argv)
{
    if (argc < 4) {
        fprintf(stderr, "usage: rd_plain_cost_test CEILING_NS REPEATS NAME=CAPTURE...\n");
        return 2;
    }
    const double ceiling = atof(argv[1]);
    const unsigned repeats = (unsigned)strtoul(argv[2], NULL, 10);
    int failures = 0;
    for (int i = 3; i < argc; i++) {
        const char *eq = strchr(argv[i], '=');
        if (eq == NULL) {
            fprintf(stderr, "rd_plain_cost: %s is not NAME=CAPTURE\n", argv[i]);
            return 2;
        }
        char name[64];
        snprintf(name, sizeof(name), "%.*s", (int)(eq - argv[i]), argv[i]);
        RdPlainCostResult r;
        char why[256] = "";
        if (!rd_plain_cost_file(eq + 1, repeats ? repeats : 1u, &r, why, sizeof(why))) {
            printf("rd_plain_cost: %s: FAIL: %s\n", name, why);
            failures++;
            continue;
        }
        const double v = r.vertices ? (double)r.vertices : 1.0;
        const double k = r.kept ? (double)r.kept : 1.0;
        const double nsV = r.totalMs * 1e6 / v;
        /* the ceiling holds the quickest repeat: the mean carries whatever
           ran beside the test (main's CI of 2026-12-03: 135.3 and 125.0 ns
           on fx-mali-frame under a runner load of 12 to 13) */
        const double nsBest = r.bestMs * 1e6 / v;
        /* a ceiling of 0: not held (an instrumented, unoptimised build:
           asan measured 287 to 453 ns; the other checks stand) */
        const bool over = ceiling > 0.0 && nsBest > ceiling;
        const double cmds = r.commands ? (double)r.commands : 1.0;
        /* bytes touched: a vertex's stream (48) read, its arrays
           (RD_PLAIN_SOA_BYTES) written, its flags (4) read by the three
           triangles at it, its dense record's words (28) read from the
           arrays and written (32), its rank (4); a triangle's flags and
           lanes (8) written and read; a value's index (4) read twice, its
           verdict byte written and read, its list value (4) written */
        const double touched =
            (double)r.vertices * (48.0 + RD_PLAIN_SOA_BYTES + 12.0 + 60.0 + 4.0) +
            (double)r.triangles * 16.0 + (double)r.values * 14.0;
        const double draws = r.draws ? (double)r.draws : 1.0;
        printf("rd_plain_cost: %s: %llu vertices of %llu commands, %llu draws, %llu kept "
               "triangles of %llu, %llu list values, %llu ring bytes; a picture on one thread: "
               "%.3f ms = %.1f ns a vertex, %.1f ns a kept triangle; by stage (ns a vertex): "
               "vertices %.1f, triangles' flags %.1f, verdicts %.1f, records and lists %.1f; the "
               "render thread's parts: adding the commands %.3f ms (%.0f ns a command), finding "
               "the draws %.3f ms (%.0f ns a draw, %llu found), placing the lists %.3f ms (the "
               "last worker's); lanes %s: vertices four at a time %llu (%llu lanes past the "
               "commands' ends), triangles' flags four at a time %llu, by the scalar rule %llu; "
               "bytes touched a vertex (from the arrays' sizes) %.0f; %llu draws failed; the "
               "ceiling %.0f ns a vertex on the quickest repeat (%.3f ms = %.1f ns a vertex): "
               "%s\n",
               name, (unsigned long long)r.vertices, (unsigned long long)r.commands,
               (unsigned long long)r.draws, (unsigned long long)r.kept,
               (unsigned long long)r.triangles, (unsigned long long)r.values,
               (unsigned long long)r.bytes, r.totalMs, nsV, r.totalMs * 1e6 / k, r.ms[0] * 1e6 / v,
               r.ms[1] * 1e6 / v, r.ms[2] * 1e6 / v, r.ms[3] * 1e6 / v, r.addMs,
               r.addMs * 1e6 / cmds, r.findMs, r.findMs * 1e6 / draws, (unsigned long long)r.found,
               r.assignMs, r.lanes != NULL ? r.lanes : "?", (unsigned long long)r.vecVertices,
               (unsigned long long)r.padLanes, (unsigned long long)r.tri4,
               (unsigned long long)r.tri1, touched / v, (unsigned long long)r.failed, ceiling,
               r.bestMs, nsBest,
               over            ? "over"
               : ceiling > 0.0 ? "pass"
                               : "not held in this build");
        failures += over || r.failed != 0u || r.vertices == 0u || r.found != r.draws ? 1 : 0;
    }
    if (failures) {
        printf("rd_plain_cost_test: %d failures\n", failures);
        return 1;
    }
    printf("rd_plain_cost_test: ok\n");
    return 0;
}
