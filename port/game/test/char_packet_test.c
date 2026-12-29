/*
 * port/game/test/char_packet_test.c
 *
 * The character record of the save image on every disc, written and read
 * by the game's own pair (ico2/fumi/src/boyact.c MakeCharacterPacket and
 * ReadCharacterPacket, the file compiled into this test whole, the rest of
 * the game it names stubbed by char_packet_stubs.c), carried the way
 * gamesys.c's gamesysCharacterInfoSave and gamesysCharacterInfoLoad carry
 * it: GetsizeCharacterPacket() bytes and no more.
 *
 * The European, Japanese, Korean and Asian discs keep 32 bytes with the
 * three flags at 0x1C (Yorda seated), 0x1D (hand in hand) and 0x1E (the
 * stick alight); the North American disc, the August 2001 preview and the
 * June 2001 demo keep 24 bytes with them at 0x14, 0x15 and 0x16 (each
 * disc's own ReadCharacterPacket: lbu 28/lbu 29/lhu 30 against lbu 20/
 * lbu 21/lhu 22).  One European reader on every disc once read the 2001
 * discs' flags from beyond their record: a save made on the couch came
 * back with Yorda standing beside it.
 *
 *   char_packet_test          (every disc in turn)
 *
 * Checks, per disc:
 *   - the record's size (24 on the three 2001 discs, 32 on the others);
 *   - for each of the eight settings of the three flags: the boy seated on
 *     a couch with a stick and an object in hand, the record made, its
 *     bytes kept, Boy_Init, the bytes put back, the record read: the
 *     stick's, the object's and the couch's labels and the three flags are
 *     the ones saved;
 *   - the same with the two words after a 24-byte record raised before the
 *     read (nothing beyond the record's size decides a flag);
 *   - the flags' places in the kept bytes are the disc's own (above);
 *   - a new game's record (Boy_Init, no boy) reads as no stick, no object,
 *     no couch and no flag.
 */
#include <stdio.h>

#include "../../../ico2/fumi/src/boyact.c"
#include "../../core/region.h"

/* what the writer asks the rest of the game */
static GObj boy_obj, girl_obj, stick_obj, held_obj, sofa_obj;
static Act boy_act, girl_act;
static int hands_held;
static int stick_alight;

GObj *boyGObj;
GObj *girlGObj;

unsigned char ACTGame_FLAG_TETSUNAGI(void)
{
    return (unsigned char)hands_held;
}

ICO_WORD_PTR(struct GObj *) ACTGame_isWeaponEnableCatchfire(struct GObj *self)
{
    return self;
}

int IsTorchLightOn(struct GObj *torch)
{
    return torch == &stick_obj && stick_alight;
}

static int failures;

#define CHECK(cond, ...)                                                                           \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            failures++;                                                                            \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                            \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
        }                                                                                          \
    } while (0)

enum { STICK = 1234, HELD = 148, SOFA = 777 };

/* the boy on the couch as a couch save finds him */
static void seat(int yorda_seated, int hands, int alight)
{
    memset(&boy_obj, 0, sizeof boy_obj);
    memset(&girl_obj, 0, sizeof girl_obj);
    memset(&boy_act, 0, sizeof boy_act);
    memset(&girl_act, 0, sizeof girl_act);
    stick_obj.labelId = STICK;
    held_obj.labelId = HELD;
    sofa_obj.labelId = SOFA;
    boy_obj.act = &boy_act;
    girl_obj.act = &girl_act;
    boy_act.weapon = &stick_obj;
    boy_act.curItem = &held_obj;
    boy_act.actMode = 45;
    boy_act.sofa = (void *)&sofa_obj;
    girl_act.actMode = yorda_seated ? 45 : 0;
    hands_held = hands;
    stick_alight = alight;
    boyGObj = &boy_obj;
    girlGObj = &girl_obj;
}

/* gamesysCharacterInfoSave's bytes, a new game's records, then
   gamesysCharacterInfoLoad; `beyond` raises the buffer's words past a
   24-byte record before the read */
static void save_and_load(unsigned char *kept, int beyond)
{
    const int size = GetsizeCharacterPacket();

    MakeCharacterPacket();
    memset(kept, 0xA5, 32);
    memcpy(kept, GetbufpCharacterPacket(), (size_t)size);
    boyGObj = 0;
    girlGObj = 0;
    Boy_Init();
    if (beyond && size < 32) {
        memset((char *)GetbufpCharacterPacket() + size, 0xFF, (size_t)(32 - size));
    }
    memcpy(GetbufpCharacterPacket(), kept, (size_t)size);
    ReadCharacterPacket();
}

static void disc(const char *slug)
{
    const int before = failures;
    unsigned char kept[32];
    int old, size, at, m, beyond;

    if (ico_region_select(slug) != 0) {
        failures++;
        printf("FAIL: no disc \"%s\"\n", slug);
        return;
    }
    old = ICO_NTSCAUG6JUN26;
    size = GetsizeCharacterPacket();
    at = old ? 0x14 : 0x1C;
    CHECK(size == (old ? 24 : 32), "%s: the record is %d bytes", slug, size);

    for (beyond = 0; beyond < 2; beyond++) {
        for (m = 0; m < 8; m++) {
            const int seated = m & 1, hands = (m >> 1) & 1, alight = (m >> 2) & 1;

            seat(seated, hands, alight);
            save_and_load(kept, beyond);
            CHECK(BOYINFO.boyID == STICK && BOYINFO.girlID == HELD && BOYINFO.layoutID == SOFA,
                  "%s, flags %d%s: stick %d, object %d, couch %d read back", slug, m,
                  beyond ? ", words beyond raised" : "", BOYINFO.boyID, BOYINFO.girlID,
                  (int)BOYINFO.layoutID);
            CHECK(BOYINFO.bit32 == seated,
                  "%s, flags %d%s: Yorda seated saved %d, read %d (she stands by the couch)", slug,
                  m, beyond ? ", words beyond raised" : "", seated, (int)BOYINFO.bit32);
            CHECK(BOYINFO.fire == hands, "%s, flags %d%s: hand in hand saved %d, read %d", slug, m,
                  beyond ? ", words beyond raised" : "", hands, (int)BOYINFO.fire);
            CHECK(BOYINFO.torch == alight, "%s, flags %d%s: the stick alight saved %d, read %d",
                  slug, m, beyond ? ", words beyond raised" : "", alight, (int)BOYINFO.torch);
            /* the disc's own places in the kept bytes */
            CHECK((kept[at] & 1) == seated && kept[at + 1] == hands && (kept[at + 2] & 1) == alight,
                  "%s, flags %d: the kept bytes at 0x%X are %02X %02X %02X", slug, m, at, kept[at],
                  kept[at + 1], kept[at + 2]);
            CHECK(kept[8] == (STICK & 0xFF) && kept[9] == (STICK >> 8) && kept[0xC] == HELD &&
                      kept[0x10] == (SOFA & 0xFF) && kept[0x11] == (SOFA >> 8),
                  "%s, flags %d: the labels are not at 8, 0xC and 0x10", slug, m);
        }
    }

    /* a new game */
    boyGObj = 0;
    girlGObj = 0;
    Boy_Init();
    save_and_load(kept, 0);
    CHECK(BOYINFO.boyID == 0 && BOYINFO.girlID == 0 && BOYINFO.layoutID == 0 &&
              BOYINFO.bit32 == 0 && BOYINFO.fire == 0 && BOYINFO.torch == 0,
          "%s: a new game's record reads %d %d %d, flags %d %d %d", slug, BOYINFO.boyID,
          BOYINFO.girlID, (int)BOYINFO.layoutID, (int)BOYINFO.bit32, (int)BOYINFO.fire,
          (int)BOYINFO.torch);
    if (failures == before) {
        printf("char_packet %s: ok (%d bytes, flags at 0x%X)\n", slug, size, at);
    }
}

int main(void)
{
    static const char *const slugs[] = {"pal", "jpn", "kor", "cn", "chn", "ntsc", "aug6", "jun26"};
    unsigned i;

    for (i = 0; i < sizeof slugs / sizeof slugs[0]; i++) {
        disc(slugs[i]);
    }
    return failures != 0;
}
