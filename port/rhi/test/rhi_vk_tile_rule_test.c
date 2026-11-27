/* rhi_vk_tile_rule_test.c: rhi_tile_rule.h's rule (pure: no device).
 *
 *   - which devices are tile-based phone GPUs (rhi_tile_phone): every
 *     Android GPU, iOS through MoltenVK, a faked tile-based vendor; not a
 *     Mac, a Qualcomm or Turnip desktop or any other desktop;
 *   - a tile-based phone GPU runs the wide scopes and the single wait, any
 *     other GPU the narrow scopes and the polled wait, each reason naming
 *     why;
 *   - the loss ladder on a desktop: one lost start in a row before this
 *     one gives the wide scopes (the wait stays polled, the reason says a
 *     second gives the single wait), two or more the single wait too; the
 *     reasons say nothing is written to the settings; never the pre-pass
 *     rung there;
 *   - on a phone one lost start keeps the VU pre-pass (prepassKept: every
 *     other attempt is off by its own ICO_LOSS_ROW test), two or more turn
 *     it off for the start (noPrepass, its reason the loss's words);
 *   - the tests' override ICO_VK_FAKE_SCOPES (wide, narrow) picks the scopes
 *     alone on any device, the wait still the device's; another value is
 *     not an override;
 *   - the device table's NARROW_SCOPES (row powervr-android): the narrow
 *     scopes on that phone GPU, the wait and the pre-pass as every phone's;
 *     after one or two lost starts exactly what every other phone GPU runs
 *     (wide, single, the pre-pass off); the fakes over it both ways; not
 *     read off a phone;
 *   - the vendor table and ICO_LOSS_ROW's parse.
 * Exit 0 on success, 1 on any mismatch. */
#include "rhi_tile_rule.h"

#include <stdio.h>
#include <string.h>

static int s_fails;

#define CHECK(cond, ...)                                                                           \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printf("FAIL line %d: ", __LINE__);                                                    \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
            s_fails++;                                                                             \
        }                                                                                          \
    } while (0)

static RhiTileRule ruleOf(const char *fake, bool phone, bool narrowRow, const char *device,
                          uint32_t row)
{
    RhiTileRule r;
    rhi_tile_rule(fake, phone, narrowRow, device, row, &r);
    printf("fake %s phone %d narrow row %d row %u: barriers %s | wait %s | %s, %s | pre-pass %s "
           "(%s)\n",
           fake ? fake : "(unset)", (int)phone, (int)narrowRow, (unsigned)row, r.wideWhy,
           r.polledWhy, r.wideTag, r.polledTag, r.noPrepass ? "off" : "as the device",
           r.prepassWhy);
    return r;
}

static RhiTileRule rule(const char *fake, bool phone, uint32_t row)
{
    return ruleOf(fake, phone, false, "Arm, vendor 0x13B5", row);
}

/* the device table's NARROW_SCOPES (row powervr-android): the narrow
   scopes on that phone GPU alone, the wait and the pre-pass as every
   phone's; a start after a lost one exactly as every other phone GPU's
   (the wide scopes, the single wait, the pre-pass off); the tests' fake
   still decides; off a phone the row is not read */
static void testNarrowRow(void)
{
    static const char *const pvr = "Imagination, vendor 0x1010";
    RhiTileRule r = ruleOf(NULL, true, true, pvr, 0);
    CHECK(r.phone && !r.wide && !r.polled && !r.noPrepass && r.prepassWhy[0] == '\0',
          "PowerVR row: wide %d polled %d no pre-pass %d", (int)r.wide, (int)r.polled,
          (int)r.noPrepass);
    CHECK(strcmp(r.wideWhy, "narrow (a tile-based phone GPU, Imagination, vendor 0x1010: the "
                            "device table's NARROW_SCOPES, Imagination's GPUs on Android; every "
                            "other phone GPU keeps the wide scopes)") == 0,
          "PowerVR row, scope reason: %s", r.wideWhy);
    CHECK(strcmp(r.wideTag, "narrow (the phone's row)") == 0, "PowerVR row tag: %s", r.wideTag);
    CHECK(strcmp(r.polledWhy, "single (a tile-based phone GPU, Imagination, vendor 0x1010)") == 0,
          "PowerVR row, wait reason: %s", r.polledWhy);

    /* one lost start, then two: what every other phone GPU runs then */
    for (uint32_t row = 1; row <= 2; row++) {
        const RhiTileRule lost = ruleOf(NULL, true, true, pvr, row);
        const RhiTileRule other = ruleOf(NULL, true, false, pvr, row);
        CHECK(lost.wide && !lost.polled && lost.noPrepass == (row >= RHI_TILE_PREPASS_ROW) &&
                  lost.prepassKept == (row < RHI_TILE_PREPASS_ROW),
              "PowerVR row after %u lost: wide %d polled %d no pre-pass %d", (unsigned)row,
              (int)lost.wide, (int)lost.polled, (int)lost.noPrepass);
        CHECK(lost.wide == other.wide && lost.polled == other.polled &&
                  lost.noPrepass == other.noPrepass &&
                  strcmp(lost.prepassWhy, other.prepassWhy) == 0 &&
                  strcmp(lost.polledWhy, other.polledWhy) == 0,
              "PowerVR row after %u lost: as every other phone GPU", (unsigned)row);
        CHECK(strcmp(lost.wideTag, "wide (a lost start)") == 0, "PowerVR row after a loss: %s",
              lost.wideTag);
    }
    r = ruleOf(NULL, true, true, pvr, 1);
    CHECK(strcmp(r.wideWhy, "wide (a tile-based phone GPU, Imagination, vendor 0x1010; the "
                            "previous start lost the graphics device: the device table's narrow "
                            "scopes not taken this start, nothing written to the settings)") == 0,
          "PowerVR row after a loss, scope reason: %s", r.wideWhy);

    /* the Arm and Qualcomm phones (no row): the wide scopes, today's words */
    r = ruleOf(NULL, true, false, "Qualcomm, vendor 0x5143", 0);
    CHECK(r.wide && !r.polled && strcmp(r.wideTag, "wide (tile-based phone)") == 0,
          "Qualcomm phone: wide %d, %s", (int)r.wide, r.wideTag);

    /* the fakes override the row both ways */
    r = ruleOf("wide", true, true, pvr, 0);
    CHECK(r.wide && strcmp(r.wideTag, "wide (faked)") == 0, "wide faked over the row: %s",
          r.wideTag);
    r = ruleOf("narrow", true, true, pvr, 2);
    CHECK(!r.wide && r.noPrepass, "narrow faked over the row after two losses");

    /* off a phone the row is not read: a desktop's rule */
    r = ruleOf(NULL, false, true, pvr, 0);
    CHECK(!r.wide && r.polled && strcmp(r.wideTag, "narrow (not a phone)") == 0,
          "the row off a phone: %s", r.wideTag);
    r = ruleOf(NULL, false, true, pvr, 1);
    CHECK(r.wide && r.polled && strcmp(r.wideTag, "wide (a lost start)") == 0,
          "the row off a phone after a loss: %s", r.wideTag);
}

int main(void)
{
    RhiTileRule r;

    /* which devices are phones: the Android branch (vk_device.c: every
       Android GPU, whatever its vendor), iOS through MoltenVK, a faked
       tile-based vendor (the tests); a Mac or a Qualcomm desktop is not
       (the caller passes ios false off iOS, fakedTileVendor false for a
       real vendor id) */
    CHECK(rhi_tile_phone(true, false, false), "an Android GPU is a phone GPU");
    CHECK(rhi_tile_phone(true, false, true), "an Android GPU with a faked vendor");
    CHECK(rhi_tile_phone(false, true, false), "iOS through MoltenVK is a phone GPU");
    CHECK(rhi_tile_phone(false, false, true), "a faked tile-based vendor is a phone GPU");
    CHECK(!rhi_tile_phone(false, false, false),
          "a desktop (a Mac, a Qualcomm or Turnip desktop, any other) is not");

    /* a tile-based phone GPU: both of v0.11.2, the pre-pass as the device */
    r = rule(NULL, true, 0);
    CHECK(r.phone && r.wide && !r.polled && !r.noPrepass && r.prepassWhy[0] == '\0',
          "phone: wide %d polled %d no pre-pass %d", (int)r.wide, (int)r.polled, (int)r.noPrepass);
    CHECK(strcmp(r.wideWhy, "wide (a tile-based phone GPU, Arm, vendor 0x13B5)") == 0,
          "phone scope reason: %s", r.wideWhy);
    CHECK(strcmp(r.polledWhy, "single (a tile-based phone GPU, Arm, vendor 0x13B5)") == 0,
          "phone wait reason: %s", r.polledWhy);
    CHECK(strcmp(r.wideTag, "wide (tile-based phone)") == 0 &&
              strcmp(r.polledTag, "single (tile-based phone)") == 0,
          "phone tags: %s, %s", r.wideTag, r.polledTag);

    /* elsewhere: both of v0.11.3 */
    r = rule(NULL, false, 0);
    CHECK(!r.phone && !r.wide && r.polled && !r.noPrepass, "desktop: wide %d polled %d",
          (int)r.wide, (int)r.polled);
    CHECK(strcmp(r.wideWhy, "narrow (not a tile-based phone GPU)") == 0 &&
              strcmp(r.polledWhy, "polled (not a tile-based phone GPU)") == 0,
          "desktop reasons: %s | %s", r.wideWhy, r.polledWhy);
    CHECK(strcmp(r.wideTag, "narrow (not a phone)") == 0 &&
              strcmp(r.polledTag, "polled (not a phone)") == 0,
          "desktop tags: %s, %s", r.wideTag, r.polledTag);

    /* the loss ladder on a desktop */
    r = rule(NULL, false, 1);
    CHECK(r.wide && r.polled, "one lost start: wide %d polled %d", (int)r.wide, (int)r.polled);
    CHECK(strcmp(r.wideWhy, "wide (the previous start lost the graphics device: this start only, "
                            "nothing written to the settings)") == 0,
          "one lost start, scope reason: %s", r.wideWhy);
    CHECK(strstr(r.polledWhy, "a second in a row gives the single wait") != NULL,
          "one lost start, wait reason: %s", r.polledWhy);
    CHECK(strcmp(r.wideTag, "wide (a lost start)") == 0, "one lost start tag: %s", r.wideTag);
    r = rule(NULL, false, 2);
    CHECK(r.wide && !r.polled, "two lost starts: wide %d polled %d", (int)r.wide, (int)r.polled);
    CHECK(strcmp(r.polledWhy, "single (2 starts in a row lost the graphics device: this start "
                              "only, nothing written to the settings)") == 0,
          "two lost starts, wait reason: %s", r.polledWhy);
    CHECK(strcmp(r.polledTag, "single (lost starts)") == 0, "two lost starts tag: %s", r.polledTag);
    r = rule(NULL, false, 9);
    CHECK(r.wide && !r.polled && !r.noPrepass, "nine lost starts");
    /* ... and on a phone (already both): the scope's reason names the
       loss, and the phones' rung turns the pre-pass off for the start */
    /* one lost start keeps the pre-pass (every other attempt off by its own
       ICO_LOSS_ROW test): issue 179's v0.11.16 start, the index compaction
       on and the loss in the discard-free twins' self-test replay 28, is
       followed by a start with the pre-pass on */
    r = rule(NULL, true, 1);
    CHECK(r.wide && !r.polled && !r.noPrepass && r.prepassKept && r.prepassWhy[0] == '\0',
          "a phone after a lost start keeps the pre-pass: no pre-pass %d kept %d", (int)r.noPrepass,
          (int)r.prepassKept);
    CHECK(strcmp(r.wideWhy, "wide (a tile-based phone GPU, Arm, vendor 0x13B5; the previous start "
                            "lost the graphics device)") == 0,
          "a phone after a lost start, reason: %s", r.wideWhy);
    r = rule(NULL, true, 2);
    CHECK(r.wide && !r.polled && r.noPrepass && !r.prepassKept &&
              strcmp(r.prepassWhy, "2 starts in a row lost the graphics device") == 0,
          "a phone after two lost starts: the pre-pass reason: %s", r.prepassWhy);

    /* the tests' override: the scopes alone */
    r = rule("narrow", true, 3);
    CHECK(!r.wide && !r.polled && r.noPrepass,
          "narrow faked on a phone after 3 losses: wide %d polled %d", (int)r.wide, (int)r.polled);
    CHECK(strcmp(r.wideWhy, "narrow (ICO_VK_FAKE_SCOPES=narrow, a test)") == 0 &&
              strcmp(r.wideTag, "narrow (faked)") == 0,
          "narrow faked: %s, %s", r.wideWhy, r.wideTag);
    r = rule("wide", false, 0);
    CHECK(r.wide && r.polled, "wide faked on a desktop: wide %d polled %d", (int)r.wide,
          (int)r.polled);
    CHECK(strcmp(r.wideWhy, "wide (ICO_VK_FAKE_SCOPES=wide, a test)") == 0 &&
              strcmp(r.wideTag, "wide (faked)") == 0,
          "wide faked: %s, %s", r.wideWhy, r.wideTag);
    r = rule("sideways", false, 0);
    CHECK(!r.wide && r.polled, "another value is not an override");
    r = rule("", true, 0);
    CHECK(r.wide && !r.polled, "an empty value is not an override");

    testNarrowRow();

    /* the vendors */
    static const uint32_t tile[] = {0x5143, 0x13B5, 0x1010, 0x144D, 0x106B, 0x14E4};
    static const uint32_t notTile[] = {0x10005, 0x1002, 0x10DE, 0x8086, 0};
    for (size_t i = 0; i < sizeof tile / sizeof tile[0]; i++) {
        CHECK(rhi_tile_vendor(tile[i]) && rhi_tile_vendor_name(tile[i]) != NULL,
              "vendor 0x%04X is tile-based", (unsigned)tile[i]);
    }
    for (size_t i = 0; i < sizeof notTile / sizeof notTile[0]; i++) {
        CHECK(!rhi_tile_vendor(notTile[i]) && rhi_tile_vendor_name(notTile[i]) == NULL,
              "vendor 0x%04X is not", (unsigned)notTile[i]);
    }
    CHECK(strcmp(rhi_tile_vendor_name(0x13B5), "Arm") == 0, "Arm's name");

    /* ICO_LOSS_ROW */
    CHECK(rhi_tile_loss_row(NULL) == 0 && rhi_tile_loss_row("") == 0 &&
              rhi_tile_loss_row("x") == 0 && rhi_tile_loss_row("2x") == 0,
          "loss row: not numbers are 0");
    CHECK(rhi_tile_loss_row("0") == 0 && rhi_tile_loss_row("1") == 1 &&
              rhi_tile_loss_row("2") == 2 && rhi_tile_loss_row("40") == 9,
          "loss row: numbers, at most 9");

    if (s_fails == 0) {
        printf("rhi_vk_tile_rule: ok\n");
    }
    return s_fails ? 1 : 0;
}
