/* rd_cost_rows.c: the rc bench's fixed-cost rows (rd_cost_rows.h). */
#include "rd_cost_rows.h"

static struct {
    int fog;
    bool date;
    unsigned taken;
} s_cr;

int rd__cost_rows_fog(void)
{
    return s_cr.fog;
}

void rd__cost_rows_fog_force(int v)
{
    s_cr.fog = v == RD_CR_FOG_NO_DRAW || v == RD_CR_FOG_ONE_PIXEL ? v : RD_CR_FOG_DRAWN;
}

bool rd__cost_rows_date_skip(void)
{
    return s_cr.date;
}

void rd__cost_rows_date_force(int v)
{
    s_cr.date = v > 0;
}

unsigned rd__cost_rows_taken(void)
{
    const unsigned n = s_cr.taken;
    s_cr.taken = 0;
    return n;
}

void rd__cost_rows_note(void)
{
    s_cr.taken++;
}
