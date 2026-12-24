/*
 * port/input/test/pad_tap_sdl_test.c
 *
 * A controller's short presses through SDL and the device layer
 * (input_sdl.c), with two of SDL's virtual controllers (the window build):
 * each press and release raises SDL's own events, all of them taken in one
 * pump, then the sample (ico_input_sdl_update) and the game's read of both
 * ports (scePadRead).  Taps, press-release-press, a held button, the d-pad, a
 * trigger and a bound stick direction, on either player's controller and none
 * on the other's; a controller taken away with a press waiting.
 */
#include <SDL3/SDL.h>
#include <stdio.h>
#include <string.h>

#include "input.h"
#include "input_sdl.h"
#include <libpad.h>

static int failures;

#define CHECK(cond, ...)                                                                           \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                            \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

static SDL_JoystickID id[2];
static SDL_Joystick *joy[2];

static void button(int p, SDL_GamepadButton n, bool down)
{
    CHECK(SDL_SetJoystickVirtualButton(joy[p], n, down), "%s", SDL_GetError());
    SDL_UpdateJoysticks(); /* the change as an event of its own */
}

static void tap(int p, SDL_GamepadButton n)
{
    button(p, n, true);
    button(p, n, false);
}

static void axis(int p, SDL_GamepadAxis a, int v)
{
    CHECK(SDL_SetJoystickVirtualAxis(joy[p], a, (Sint16)v), "%s", SDL_GetError());
    SDL_UpdateJoysticks();
}

/* a pump and the game's reads: port 0's buttons in the low half, port 1's
   in the high one */
static unsigned step(void)
{
    unsigned char d[2][32];
    SDL_Event e;

    while (SDL_PollEvent(&e)) {
        ico_input_sdl_event(&e);
    }
    ico_input_sdl_update();
    for (int p = 0; p < 2; p++) {
        (void)scePadRead(p, 0, d[p]);
    }
    return (~((unsigned)d[0][2] << 8 | d[0][3]) & 0xFFFFu) |
           (~((unsigned)d[1][2] << 8 | d[1][3]) & 0xFFFFu) << 16;
}

static void reads(int p, unsigned bit, const char *want, int line)
{
    char got[32] = "";

    for (size_t i = 0; want[i] != '\0'; i++) {
        const unsigned w = step();

        CHECK((p == 0 ? w >> 16 : w & 0xFFFFu) == 0, "line %d: the other player's %#x", line, w);
        got[i] = (w >> (p * 16) & bit) != 0 ? '1' : '0';
        got[i + 1] = '\0';
    }
    CHECK(strcmp(got, want) == 0, "line %d: player %d read %s, want %s", line, p + 1, got, want);
}

#define READS(p, bit, want) reads(p, bit, want, __LINE__)

int main(void)
{
    static unsigned char dma[2][256] __attribute__((aligned(64)));
    SDL_VirtualJoystickDesc desc;

    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    if (!SDL_Init(SDL_INIT_GAMEPAD)) {
        printf("FAIL SDL_Init: %s\n", SDL_GetError());
        return 1;
    }
    SDL_INIT_INTERFACE(&desc);
    desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
    desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
    CHECK(scePadInit(0) == 1, "libpad");
    ico_input_sdl_init(NULL);
    for (int p = 0; p < 2; p++) {
        desc.name = p == 0 ? "first" : "second";
        CHECK(scePadPortOpen(p, 0, dma[p]) == 1, "port %d", p);
        id[p] = SDL_AttachVirtualJoystick(&desc);
        joy[p] = SDL_OpenJoystick(id[p]);
        if (joy[p] == NULL) {
            printf("FAIL a virtual controller: %s\n", SDL_GetError());
            return 1;
        }
        axis(p, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, -32768);
        axis(p, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, -32768);
        (void)step();
        (void)step();
    }
    CHECK(step() == 0, "nothing pressed");
    ico_input_live_bindings()->gp[ICO_T_LEFT][1] = ICO_GP_RX_NEG;

    for (int p = 0; p < 2; p++) {
        for (int i = 0; i < 10; i++) {
            tap(p, SDL_GAMEPAD_BUTTON_SOUTH);
            READS(p, ICO_PAD_CROSS, "10");
        }
        tap(p, SDL_GAMEPAD_BUTTON_DPAD_UP);
        READS(p, ICO_PAD_UP, "100");
        tap(p, SDL_GAMEPAD_BUTTON_EAST);
        button(p, SDL_GAMEPAD_BUTTON_EAST, true);
        READS(p, ICO_PAD_CIRCLE, "1011");
        button(p, SDL_GAMEPAD_BUTTON_EAST, false);
        READS(p, ICO_PAD_CIRCLE, "00");
        axis(p, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 32767);
        axis(p, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, -32768);
        READS(p, ICO_PAD_R2, "100");
        axis(p, SDL_GAMEPAD_AXIS_RIGHTX, -32768);
        axis(p, SDL_GAMEPAD_AXIS_RIGHTX, 0);
        READS(p, ICO_PAD_LEFT, "100");
    }
    ico_input_sdl_block_line();

    /* the first controller taken away with a press waiting */
    tap(0, SDL_GAMEPAD_BUTTON_SOUTH);
    SDL_CloseJoystick(joy[0]);
    CHECK(SDL_DetachVirtualJoystick(id[0]), "%s", SDL_GetError());
    CHECK(step() == 0 && step() == 0, "nothing stays down");

    ico_input_sdl_shutdown();
    SDL_Quit();
    printf("pad_tap_sdl_test: %s\n", failures ? "FAILED" : "ok");
    return failures != 0;
}
