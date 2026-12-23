/*
 * port/game/test/wind_field_test.c
 *
 * The wind field's table index (ico2/sugipon/src/windField.c, linked whole;
 * the fan's drawing is stubbed below).  The field keeps the wind's last 256
 * strengths, and a place's distance from the source picks one: distance *
 * 0.1 * rate / 60, held at the last entry.  The EE's conversion saturates,
 * and the EE has no NaN: a bit pattern with exponent 255 is a huge number of
 * its sign.  x86's conversion gives INT_MIN for all of those, which read
 * 8 GB before the table; a distance is never negative, so the index never
 * is.
 *
 * Parallel field: the strengths made distinct, then the positions 0, 150,
 * +-5000, +-6000, +-Fmax, +-NaN, +-Inf and 0xFFFFFFFF
 * along the wind and across it (across, the position does not count, as a
 * product by zero on the PS2).  Radial field: the cell of the same
 * positions, the first or last by the sign, and a field whose centre is out
 * of range or on a cell.  In the simulation's float mode, as the game runs.
 * CPU only.
 */
#include <float.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "typedef.h"
#include "windField.h"

#include "../../test/ico_check.h"
#include "fpenv.h"

void InitMatrixDrive(void);

/* ---------------------------------------------------- the game's neighbours */
int systemStatus[16];
int debug_skel_flag;

void DrawLineG(void *from, void *fromColor, void *to, void *toColor, int z)
{
    (void)from, (void)fromColor, (void)to, (void)toColor, (void)z;
}

/* matrixDrive.c's start of the quaternion stack, which the field does not use */
void InitQuaternionDrive(void) {}

void gif_StartPacketPri(int pri)
{
    (void)pri;
}

void gif_EndPacket(void) {}

void gif_SetAlpha(long long alpha, long long mode, long long fix)
{
    (void)alpha, (void)mode, (void)fix;
}

void gif_SetZTest(int on)
{
    (void)on;
}

/* ------------------------------------------------------------- positions */
static float bitsFloat(unsigned int u)
{
    float f;

    memcpy(&f, &u, sizeof f);
    return f;
}

#define LAST 255

typedef struct {
    const char *name;
    unsigned int bits; /* the coordinate */
    int entry;         /* the parallel field's table entry, 30 ticks a second */
    int cell;          /* the radial field's cell on that axis */
} Place;

static const Place kPlaces[] = {
    {"0", 0x00000000u, 0, 10},       {"-0", 0x80000000u, 0, 10},
    {"150", 0x43160000u, 7, 11},     {"5000", 0x459C4000u, 250, 19},
    {"-5000", 0xC59C4000u, 250, 0},  {"6000", 0x45BB8000u, LAST, 19},
    {"-6000", 0xC5BB8000u, LAST, 0}, {"4e10", 0x51150290u, LAST, 19},
    {"-1e12", 0xD368D4A5u, LAST, 0}, {"Fmax", 0x7F7FFFFFu, LAST, 19},
    {"-Fmax", 0xFF7FFFFFu, LAST, 0}, {"NaN", 0x7FC00000u, LAST, 19},
    {"-NaN", 0xFFC00000u, LAST, 0},  {"Inf", 0x7F800000u, LAST, 19},
    {"-Inf", 0xFF800000u, LAST, 0},  {"0xFFFFFFFF", 0xFFFFFFFFu, LAST, 0},
};

#define PLACES ((int)(sizeof kPlaces / sizeof kPlaces[0]))

/* 60 / 30: a strength is per 1/60 s, the game steps 30 times a second */
#define PER_TICK 2.0f

/* Every entry its own strength.  ExecWindField writes entry 0 and moves every
   entry on by one, entry 0's copy included: entries 0 and 1 hold the newest
   strength, entry n the one n - 1 steps before. */
static void fillTable(void)
{
    for (int i = LAST; i > 0; i--) {
        ExecWindField((float)i);
    }
}

static float strengthOf(int entry)
{
    return entry > 0 ? (float)entry : 1.0f;
}

static void testParallel(void)
{
    float centre[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    float dir[4] = {0.0f, 0.0f, 1.0f, 0.0f};

    InitWindField(1, 2.0f, centre, dir);
    for (int k = 0; k < PLACES; k++) {
        float pos[4] = {0.0f, 0.0f, bitsFloat(kPlaces[k].bits), 1.0f};
        float power = -1.0f;
        const float *v = GetWindVector(&power, pos);
        CHECK(power == 2.0f * PER_TICK && v[0] == 0.0f && v[1] == 0.0f && v[2] == power,
              "parallel, a new field at %s: power %g, wind (%g, %g, %g)", kPlaces[k].name,
              (double)power, (double)v[0], (double)v[1], (double)v[2]);
    }

    fillTable();
    for (int k = 0; k < PLACES; k++) {
        const float c = bitsFloat(kPlaces[k].bits);
        float along[4] = {0.0f, 0.0f, c, 1.0f};
        float across[4] = {c, c, 100.0f, 1.0f};
        float power = -1.0f;
        (void)GetWindVector(&power, along);
        CHECK(power == strengthOf(kPlaces[k].entry) * PER_TICK,
              "parallel, %s along the wind: entry %g", kPlaces[k].name, (double)(power / PER_TICK));
        (void)GetWindVector(&power, across);
        CHECK(power == strengthOf(5) * PER_TICK, "parallel, %s across the wind: entry %g",
              kPlaces[k].name, (double)(power / PER_TICK));
        CHECK(GetWindVector(0, along) != 0, "parallel, %s: no power asked for", kPlaces[k].name);
    }
}

static int finiteCells(const char *what)
{
    int bad = 0;

    for (int z = 0; z < 20; z++) {
        for (int x = 0; x < 20; x++) {
            float pos[4] = {((float)x - 9.5f) * 100.0f, 0.0f, ((float)z - 9.5f) * 100.0f, 1.0f};
            float power = -1.0f;
            const float *v = GetWindVector(&power, pos);
            if (!isfinite(power) || !isfinite(v[0]) || !isfinite(v[1]) || !isfinite(v[2])) {
                if (bad++ == 0) {
                    printf("%s: cell (%d, %d): power %g, wind (%g, %g, %g)\n", what, x, z,
                           (double)power, (double)v[0], (double)v[1], (double)v[2]);
                }
            }
        }
    }
    return bad;
}

static void testRadial(void)
{
    /* off the cells' own places, so no cell is at distance 0 */
    float centre[4] = {37.0f, 0.0f, 21.0f, 1.0f};
    float onCell[4] = {0.0f, 0.0f, 0.0f, 1.0f};

    InitWindField(0, 2.0f, centre, 0);
    fillTable();
    CHECK(finiteCells("radial") == 0, "radial: every cell's wind is finite");
    for (int k = 0; k < PLACES; k++) {
        const float c = bitsFloat(kPlaces[k].bits);
        /* the cell's centre, a place in it the conversion cannot miss */
        const float in = ((float)kPlaces[k].cell - 9.5f) * 100.0f;
        float px[4] = {c, 0.0f, 250.0f, 1.0f}, wx[4] = {in, 0.0f, 250.0f, 1.0f};
        float pz[4] = {250.0f, 0.0f, c, 1.0f}, wz[4] = {250.0f, 0.0f, in, 1.0f};
        const float *got = GetWindVector(0, px);
        const float *want = GetWindVector(0, wx);
        CHECK(got == want, "radial, x %s: not cell %d", kPlaces[k].name, kPlaces[k].cell);
        got = GetWindVector(0, pz);
        want = GetWindVector(0, wz);
        CHECK(got == want, "radial, z %s: not cell %d", kPlaces[k].name, kPlaces[k].cell);
    }

    /* the centre on a cell: that cell's distance is 0, and the EE's 0 / 0 is
       a number whose product with the zero offset is 0 */
    InitWindField(0, 2.0f, onCell, 0);
    ExecWindField(2.0f);
    CHECK(finiteCells("radial, on a cell") == 0, "radial, the centre on a cell: a wind is finite");

    /* a centre whose distances are past the conversion's range */
    static const unsigned int farBits[] = {0x5368D4A5u, 0xD368D4A5u, 0x7F7FFFFFu, 0xFFFFFFFFu};
    for (unsigned int k = 0; k < sizeof farBits / sizeof farBits[0]; k++) {
        float pos[4] = {0.0f, 0.0f, 0.0f, 1.0f};
        float power = -1.0f;
        float c[4] = {bitsFloat(farBits[k]), 0.0f, 0.0f, 1.0f};
        InitWindField(0, 2.0f, c, 0);
        fillTable();
        (void)GetWindVector(&power, pos);
        CHECK(power == strengthOf(LAST), "radial, the centre at x %08X: entry %g", farBits[k],
              (double)power);
    }
}

int main(int argc, char **argv)
{
    systemStatus[0] = 0; /* 60 Hz */
    systemStatus[1] = 2; /* a tick every two fields: 30 a second */
    InitMatrixDrive();
    ico_fpenv_sim_enter();
    if (argc < 2 || strcmp(argv[1], "radial") != 0) {
        testParallel();
    }
    if (argc < 2 || strcmp(argv[1], "parallel") != 0) {
        testRadial();
    }
    ico_fpenv_host_enter();
    return ico_check_summary("wind_field_test");
}
