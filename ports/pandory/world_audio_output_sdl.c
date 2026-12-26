/* Pandory DX: stereo 48 kHz output through SDL2's callback (the device's SDL 2.0.7 on ALSA). Replaces
 * world_audio_output.c (waveOut). The interface is world_audio_output.h.
 *
 * Samples go into a FIFO; SDL's audio thread drains it. Nothing here ever makes the game wait: the video clock paces
 * the game and the caller keeps the level near its target by resampling slightly (sound_frame in world_native.c).
 * A callback device is used on purpose: SDL 2.0.7's queue mode runs on a 64 KB thread stack (playbook 6.3).
 *
 * The cabinet's card (CLAUDE.md 8.1): the launcher exports AUDIODEV=internal. A failed open is retried a few times,
 * then once more with AUDIODEV removed (never an empty string); every failure is logged. */
#define _GNU_SOURCE 1
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "world_audio_output.h"

enum { FIFO = 16384, START_LEVEL = 1536, RATE = 48000 };
static SDL_AudioDeviceID device;
static int16_t fifo[FIFO][2];
static unsigned fifo_read, fifo_count, playing, device_frames = 1024;
static unsigned long underruns;

/* SDL's audio thread. The device is locked (SDL_LockAudioDevice) around every FIFO access from the game thread. */
static void SDLCALL callback(void *unused, Uint8 *stream, int length)
{
    (void)unused;
    unsigned frames = (unsigned)length / 4;
    int16_t (*out)[2] = (int16_t (*)[2])stream;
    if (!playing && fifo_count >= START_LEVEL) playing = 1;
    if (!playing) { memset(stream, 0, (size_t)length); return; }
    unsigned take = fifo_count < frames ? fifo_count : frames;
    unsigned first = FIFO - fifo_read < take ? FIFO - fifo_read : take;
    memcpy(out, fifo[fifo_read], first * sizeof fifo[0]);
    memcpy(out + first, fifo[0], (take - first) * sizeof fifo[0]);
    fifo_read = (fifo_read + take) % FIFO;
    fifo_count -= take;
    if (take < frames) {                       /* ran dry: silence, then prime again */
        memset(out + take, 0, (frames - take) * sizeof fifo[0]);
        playing = 0;
        ++underruns;
    }
}

static int try_open(void)
{
    SDL_AudioSpec want, have;
    SDL_zero(want);
    want.freq = RATE;
    want.format = AUDIO_S16SYS;
    want.channels = 2;
    want.samples = 1024;
    want.callback = callback;
    device = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
    if (!device) return 0;
    device_frames = have.samples;
    fprintf(stderr, "audio: opened, device %d Hz, %d channels, %d frames a buffer (%s), AUDIODEV=%s\n",
            have.freq, have.channels, have.samples, SDL_GetCurrentAudioDriver() ? SDL_GetCurrentAudioDriver() : "?",
            getenv("AUDIODEV") ? getenv("AUDIODEV") : "(unset)");
    return 1;
}

int world_audio_output_open(void)
{
    if (device) return 1;
    if (SDL_WasInit(SDL_INIT_AUDIO) == 0 && SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        fprintf(stderr, "audio: SDL_Init: %s\n", SDL_GetError());
        return 0;
    }
    int ok = 0;
    for (int attempt = 0; attempt < 4 && !ok; ++attempt) {
        ok = try_open();
        if (!ok) {
            fprintf(stderr, "audio: SDL_OpenAudio failed (attempt %d): %s\n", attempt + 1, SDL_GetError());
            SDL_Delay(150);
        }
    }
    if (!ok && getenv("AUDIODEV")) {
        fprintf(stderr, "audio: trying again without AUDIODEV\n");
        unsetenv("AUDIODEV");
        ok = try_open();
        if (!ok) fprintf(stderr, "audio: SDL_OpenAudio failed: %s\n", SDL_GetError());
    }
    if (!ok) { SDL_QuitSubSystem(SDL_INIT_AUDIO); return 0; }
    fifo_read = fifo_count = playing = 0;
    SDL_PauseAudioDevice(device, 0);
    return 1;
}

void world_audio_output_close(void)
{
    if (device) {
        SDL_CloseAudioDevice(device);
        device = 0;
        if (underruns) fprintf(stderr, "audio: %lu underruns\n", underruns);
    }
    fifo_read = fifo_count = playing = 0;
}

/* The callback does the moving. */
void world_audio_output_pump(void) {}

int world_audio_output_submit(const int16_t *samples, size_t count)
{
    if (!device) return 0;
    SDL_LockAudioDevice(device);
    if (count > FIFO) { samples += 2 * (count - FIFO); count = FIFO; }
    if (fifo_count + count > FIFO) {           /* full: drop the oldest samples */
        unsigned drop = (unsigned)(fifo_count + count - FIFO);
        fifo_read = (fifo_read + drop) % FIFO;
        fifo_count -= drop;
    }
    unsigned at = (fifo_read + fifo_count) % FIFO;
    unsigned first = FIFO - at < count ? FIFO - at : (unsigned)count;
    memcpy(fifo[at], samples, first * sizeof fifo[0]);
    memcpy(fifo[0], samples + 2 * first, (count - first) * sizeof fifo[0]);
    fifo_count += (unsigned)count;
    SDL_UnlockAudioDevice(device);
    return 1;
}

/* Queued samples: the FIFO plus about half a device buffer that is being played. */
unsigned world_audio_output_level(void)
{
    if (!device) return 0;
    SDL_LockAudioDevice(device);
    unsigned level = fifo_count + (playing ? device_frames / 2 : 0);
    SDL_UnlockAudioDevice(device);
    return level;
}

void world_audio_output_trim(unsigned keep)
{
    if (!device) return;
    SDL_LockAudioDevice(device);
    unsigned allowed = keep > device_frames / 2 ? keep - device_frames / 2 : 0;
    if (fifo_count > allowed) {
        unsigned drop = fifo_count - allowed;
        fifo_read = (fifo_read + drop) % FIFO;
        fifo_count -= drop;
    }
    SDL_UnlockAudioDevice(device);
}
