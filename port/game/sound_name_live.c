/*
 * port/game/sound_name_live.c
 *
 * A sound effect's name in the game's own tables, for the log's voice lines
 * (voice_bank.h ico_sound_name): seList's rows give a bank row, program and
 * tone; the bank row's vab is the one its entry in the sound data area holds;
 * seDef's effect of that row's kind (soundSeKindBuild's idx) has the label.  Built
 * like voice_bank_live.c; reads the tables only.
 */
#include <stdio.h>

#include "typedef.h"
#include "s_init.h"
#include "../core/region.h"
#include "voice_bank.h"

extern SeDef seDef[]; /* as s_init.c declares it */

#define SE_BANK 11 /* SqEntry.bank of an effect bank */

int ico_sound_name(int vab, int prog, int tone, char *buf, size_t size)
{
    const IcoRegionInfo *r = ico_region_cur();

    for (int k = 1; r != NULL && k < r->n_selist; k++) {
        if (seList[k].prog != prog || seList[k].tone != tone) {
            continue;
        }
        int key = (seList[k].num & 0xFFFF) | SE_BANK << 16;
        const SqEntry *e = soundDataAreaSearch(&key);

        if (e == NULL || e->mode != 0 || e->vab < 0 || (e->vab & 0x7F) != vab) {
            continue;
        }
        for (int d = 1; d < r->n_sedef; d++) {
            if (seDef[d].kind == seList[k].idx) {
                snprintf(buf, size, "%.32s", seDef[d].name);
                return 1;
            }
        }
    }
    return 0;
}
