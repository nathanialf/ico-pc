/* rhi_adapter_match_test.c: the [video] adapter rules
 * (port/rhi/rhi_adapter.c):
 * - rhi_adapter_match: an exact name finds its index; the first of two
 *   equal names wins; a name that differs in case, a part of a name, a
 *   longer name, "" and NULL find none; a NULL entry (a device that cannot
 *   run the renderer) never matches; no names find none;
 * - rhi_adapter_list_text: suitable entries with their score, the score
 *   left out at 0 (Direct3D), an unsuitable entry with its reason and its
 *   score when it has one, the reason "?" when it has none; an empty list;
 *   a short buffer is cut and terminated;
 * - rhi_adapter_refuse_software (issue 243): a software-only list's pick
 *   is passed over under the switch, not a device named, not with the
 *   switch off, not past the list; beside a graphics chip the chip is
 *   picked and never refused;
 * - rhi_start_note.h's software names (llvmpipe, softpipe, lavapipe,
 *   SwiftShader in any case, WARP's and GDI's) against graphics chips'
 *   (virgl among them), the passed-over note taken once, the device's
 *   note.
 * Exit 0 on success, 1 on a failure. */
#include <string.h>

#include "rhi_adapter.h"
#include "rhi_start_note.h"
#include "../../test/ico_check.h"

static RhiAdapterInfo entry(const char *name, bool suitable, int score, const char *why)
{
    RhiAdapterInfo a;
    memset(&a, 0, sizeof(a));
    snprintf(a.name, sizeof(a.name), "%s", name);
    a.suitable = suitable;
    a.score = score;
    a.why = why;
    return a;
}

int main(void)
{
    static const char *const kNames[] = {"Intel(R) UHD Graphics 630",
                                         "NVIDIA GeForce RTX 3060 Laptop GPU", NULL,
                                         "NVIDIA GeForce RTX 3060 Laptop GPU"};
    CHECK(rhi_adapter_match("Intel(R) UHD Graphics 630", kNames, 4) == 0);
    CHECK(rhi_adapter_match("NVIDIA GeForce RTX 3060 Laptop GPU", kNames, 4) == 1,
          "the first of two equal names");
    CHECK(rhi_adapter_match("nvidia geforce rtx 3060 laptop gpu", kNames, 4) == -1,
          "the case counts");
    CHECK(rhi_adapter_match("NVIDIA", kNames, 4) == -1, "a part of a name");
    CHECK(rhi_adapter_match("Intel(R) UHD Graphics 630 ", kNames, 4) == -1, "a longer name");
    CHECK(rhi_adapter_match("", kNames, 4) == -1, "\"\" is automatic");
    CHECK(rhi_adapter_match(NULL, kNames, 4) == -1, "NULL is automatic");
    CHECK(rhi_adapter_match("Intel(R) UHD Graphics 630", kNames, 0) == -1, "no names");
    CHECK(rhi_adapter_match("Intel(R) UHD Graphics 630", NULL, 4) == -1, "a NULL list");
    {
        static const char *const kHole[] = {NULL, "llvmpipe"};
        CHECK(rhi_adapter_match("llvmpipe", kHole, 2) == 1, "past a NULL entry");
    }

    RhiAdapterInfo list[4];
    char buf[1024];
    list[0] = entry("NVIDIA GeForce RTX 3060 Laptop GPU", true, 1065, NULL);
    list[1] = entry("Intel(R) UHD Graphics 630", true, 565, NULL);
    list[2] = entry("llvmpipe (LLVM 19.1.7, 256 bits)", false, 165, "a software renderer");
    list[3] = entry("Old GPU", false, -1, "no dynamic rendering");
    CHECK_STR(rhi_adapter_list_text(list, 4, buf, sizeof(buf)),
              "0 NVIDIA GeForce RTX 3060 Laptop GPU (suitable, score 1065) "
              "1 Intel(R) UHD Graphics 630 (suitable, score 565) "
              "2 llvmpipe (LLVM 19.1.7, 256 bits) (unsuitable: a software renderer; score 165) "
              "3 Old GPU (unsuitable: no dynamic rendering)");
    /* Direct3D: no score */
    list[0] = entry("NVIDIA GeForce RTX 3060 Laptop GPU", true, 0, NULL);
    list[1] = entry("Microsoft Basic Render Driver", false, -1, "a software adapter");
    list[2] = entry("X", false, -1, NULL);
    CHECK_STR(rhi_adapter_list_text(list, 3, buf, sizeof(buf)),
              "0 NVIDIA GeForce RTX 3060 Laptop GPU (suitable) "
              "1 Microsoft Basic Render Driver (unsuitable: a software adapter) "
              "2 X (unsuitable: ?)");
    CHECK_STR(rhi_adapter_list_text(list, 0, buf, sizeof(buf)), "");
    {
        char small[8];
        rhi_adapter_list_text(list, 3, small, sizeof(small));
        CHECK_STR(small, "0 NVIDI");
    }
    {
        /* issue 243: Automatic passes over a software pick while another
           API may have a graphics chip (rhi_adapter_refuse_software) */
        RhiAdapterInfo soft[2];
        soft[0] = entry("llvmpipe (LLVM 19.1.7, 128 bits)", false, 165, "a software renderer");
        soft[0].software = true;
        /* a software-only list: its one device, the automatic rule's pick */
        CHECK(rhi_adapter_refuse_software(soft, 1, 0, true, true), "software only");
        CHECK(!rhi_adapter_refuse_software(soft, 1, 0, true, false), "the switch off");
        CHECK(!rhi_adapter_refuse_software(soft, 1, 0, false, true), "a device named");
        CHECK(!rhi_adapter_refuse_software(soft, 1, -1, true, true), "no pick");
        CHECK(!rhi_adapter_refuse_software(soft, 1, 1, true, true), "past the list");
        CHECK(!rhi_adapter_refuse_software(NULL, 1, 0, true, true), "no list");
        /* a graphics chip beside it: the chip is the pick, never refused */
        soft[1] = soft[0];
        soft[0] = entry("Intel(R) UHD Graphics (JSL)", true, 565, NULL);
        CHECK(!rhi_adapter_refuse_software(soft, 2, 0, true, true), "a chip picked");
        CHECK(rhi_adapter_refuse_software(soft, 2, 1, true, true), "llvmpipe picked");
        /* the list's text keeps its words */
        CHECK_STR(rhi_adapter_list_text(soft, 2, buf, sizeof(buf)),
                  "0 Intel(R) UHD Graphics (JSL) (suitable, score 565) "
                  "1 llvmpipe (LLVM 19.1.7, 128 bits) (unsuitable: a software renderer; score "
                  "165)");
    }
    /* the renderer names that draw with the processor (rhi_start_note.h
       rhi_soft_name: OpenGL's GL_RENDERER, Vulkan's device name) */
    CHECK(rhi_soft_name("llvmpipe (LLVM 19.1.7, 128 bits)"));
    CHECK(rhi_soft_name("LLVMPIPE"));
    CHECK(rhi_soft_name("softpipe"));
    CHECK(rhi_soft_name("Google SwiftShader"));
    CHECK(rhi_soft_name("SwiftShader Device (Subzero)"));
    CHECK(rhi_soft_name("lavapipe"));
    CHECK(rhi_soft_name("Microsoft Basic Render Driver"));
    CHECK(rhi_soft_name("GDI Generic"));
    CHECK(!rhi_soft_name("Mesa Intel(R) UHD Graphics (JSL)"));
    CHECK(!rhi_soft_name("virgl (Mesa Intel(R) UHD Graphics (JSL))"));
    CHECK(!rhi_soft_name("Adreno (TM) 640"));
    CHECK(!rhi_soft_name(""));
    CHECK(!rhi_soft_name(NULL));
    /* the backends' notes: passed over, taken once; the device in use */
    rhi_soft_set_refused(true);
    CHECK(rhi_soft_refused());
    rhi_soft_set_refused(false);
    CHECK(!rhi_soft_refused());
    {
        char name[64] = "x";
        CHECK(!rhi_soft_take_passed(name, sizeof name) && name[0] == '\0');
        rhi_soft_note_passed("vulkan", "llvmpipe (LLVM 19.1.7, 128 bits)");
        CHECK(rhi_soft_take_passed(name, sizeof name));
        CHECK_STR(name, "llvmpipe (LLVM 19.1.7, 128 bits)");
        CHECK(!rhi_soft_take_passed(NULL, 0), "taken once");
    }
    rhi_soft_note_device(true, "llvmpipe (LLVM 19.1.7, 128 bits)");
    CHECK(rhi_soft_device());
    CHECK_STR(rhi_soft_device_name(), "llvmpipe (LLVM 19.1.7, 128 bits)");
    rhi_soft_note_device(false, NULL);
    CHECK(!rhi_soft_device());
    CHECK_STR(rhi_soft_device_name(), "");
    return ico_check_summary("rhi_adapter_match");
}
