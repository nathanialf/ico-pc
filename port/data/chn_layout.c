/* On SCCS-40005 layout 4, property 1 is an extra boot sign. Move it past
   the ordinary menus so the shared game code, subtitle slots and port UI
   all see the same indices as SCPS-55001. texFile and pack IDs stay native. */
#include "chn_layout.h"
#include "tables.h"

/* The loader owns writable storage for this normally read-only table, as
   in gen/table_defs.c. Adjust its half-open layout ranges before first use. */
#define stageData stageData_header_decl
#include "layout_texture.h"
#undef stageData
extern StgPre stageData[];

enum { WARNING_LAYOUT = 4, WARNING_ITEM = 1 };

static int layout_index(int i)
{
    return i > WARNING_LAYOUT ? i - 1 : i;
}

static int item_index(int i)
{
    return i > WARNING_ITEM ? i - 1 : i;
}

void ico_chn_prepare_layout(void)
{
    const LtProp warning = texLayout[WARNING_LAYOUT];
    const LtProperty image = texProperty[WARNING_ITEM];
    const int last = (int)ico_tables_count(ICO_TID_texProperty) - 1;
    const int stages = (int)ico_tables_count(ICO_TID_stageData);

    /* No menu links to the boot-only sign. Copy forward, translating each
       row once. Endpoints at 1 (the preceding item's end) must stay at 1. */
    for (int i = 0; i < LT_CHN_WARNING; i++) {
        LtProp *l = &texLayout[i];
        if (i >= WARNING_LAYOUT) {
            *l = texLayout[i + 1];
        }
        l->first = item_index(l->first);
        l->last = item_index(l->last);
        l->defaultItem = item_index(l->defaultItem);
        l->curItem = item_index(l->curItem);
        l->link = layout_index(l->link);
    }
    for (int i = 0; i < last; i++) {
        LtProperty *p = &texProperty[i];
        if (i >= WARNING_ITEM) {
            *p = texProperty[i + 1];
        }
        p->ownerItem = item_index(p->ownerItem);
        p->rightItem = item_index(p->rightItem);
        p->leftItem = item_index(p->leftItem);
        p->upItem = item_index(p->upItem);
        p->downItem = item_index(p->downItem);
        p->right = layout_index(p->right);
        p->left = layout_index(p->left);
        p->up = layout_index(p->up);
        p->down = layout_index(p->down);
    }
    texLayout[LT_CHN_WARNING] = warning;
    texLayout[LT_CHN_WARNING].first = last;
    texLayout[LT_CHN_WARNING].last = last + 1;
    texProperty[last] = image;
    for (int i = 0; i < stages; i++) {
        stageData[i].layoutFirst = layout_index(stageData[i].layoutFirst);
        stageData[i].layoutLast = layout_index(stageData[i].layoutLast);
    }
}
