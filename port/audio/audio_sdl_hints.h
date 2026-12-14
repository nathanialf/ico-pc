/*
 * port/audio/audio_sdl_hints.h
 *
 * The SDL hints the game's audio device is opened under, set by every
 * opener of an SDL audio device in the program before its SDL audio start
 * and its open: the game's output (out_sdl.c ico_audio_sdl_open_begin) and
 * the start-up screen's music (port/platform/start_music_host.c).  SDL keeps
 * a physical device's period from its first open and every later logical
 * device on it shares that period (SDL_audio.c OpenPhysicalAudioDevice), so
 * an opener without the hints could leave the game at SDL's default period
 * (1024 frames up to 48 kHz) for the whole run.
 *
 * The device period: 480 frames (10 ms at 48 kHz), out_sdl.c's design.
 * No other audio hint is set by the program (the driver is SDL's choice or
 * the player's SDL_AUDIO_DRIVER).
 */
#ifndef ICO_PORT_AUDIO_AUDIO_SDL_HINTS_H
#define ICO_PORT_AUDIO_AUDIO_SDL_HINTS_H

#include <SDL3/SDL.h>

#define ICO_AUDIO_DEVICE_SAMPLE_FRAMES "480"

static inline void ico_audio_sdl_device_hints(void)
{
    SDL_SetHint(SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES, ICO_AUDIO_DEVICE_SAMPLE_FRAMES);
}

#endif /* ICO_PORT_AUDIO_AUDIO_SDL_HINTS_H */
