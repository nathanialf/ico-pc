/* rd_compile_sum_test: the compile time by shader (rd_compile_sum.h): the
 * line word for word, nothing under a second, more shaders than are kept,
 * the entries drawn with counted once.  No device. */
#include <string.h>

#include "rd_compile_sum.h"
#include "../../test/ico_check.h"

int main(void)
{
    char t[1200], name[32];
    rd__csum_reset();
    rd__csum_add("fx_box_ps", 900.0);
    CHECK(rd__csum_text(1, t, sizeof(t)) == 0 && t[0] == '\0', "%s", t);
    rd__csum_add("fx_box_ps", 1100.0);
    rd__csum_add("vu_lit_merge_vs", 9830.0);
    rd__csum_drawn(3);
    rd__csum_drawn(3);
    rd__csum_drawn(40);
    rd__csum_drawn(1u << 30); /* past the entries followed */
    CHECK(rd__csum_text(3, t, sizeof(t)) == strlen(t), "%s", t);
    CHECK(strcmp(t, "pipelines compiled in this run: 3 in 11.8 s of compile time over the threads; "
                    "of 3 there now 2 were ever drawn with; the most by shader: vu_lit_merge_vs 1 "
                    "in 9.8 s, fx_box_ps 2 in 2.0 s; the rest 0.0 s") == 0,
          "%s", t);
    rd__csum_reset();
    for (int i = 0; i < RD_CSUM_NAMES + 10; i++) {
        snprintf(name, sizeof(name), "s%d_ps", i);
        rd__csum_add(name, 1000.0);
    }
    (void)rd__csum_text(0, t, sizeof(t));
    CHECK(strstr(t, ": 106 in 106.0 s") != NULL && strstr(t, "; the rest 96.0 s") != NULL, "%s", t);
    char s[20];
    CHECK(rd__csum_text(0, s, sizeof(s)) == 19 && strlen(s) == 19, "%s", s);
    return ico_check_summary("rd_compile_sum_test");
}
