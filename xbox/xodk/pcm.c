#include "../pcm.h"
#include <SDL3/SDL.h>

static SDL_AudioStream *stream;
static struct pcm_stats stats;
enum { MAX_FRAMES = 8192 };

bool pcm_set_rate(unsigned hz) {
    if (!hz || hz > 48000) return false;
    SDL_AudioSpec input = { .freq = (int)hz, .channels = 2, .format = SDL_AUDIO_S16LE };
    if (stream) {
        return SDL_ClearAudioStream(stream) && SDL_SetAudioStreamFormat(stream, &input, NULL);
    }
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) return false;
    stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &input, NULL, NULL);
    if (stream && SDL_ResumeAudioStreamDevice(stream)) return true;
    if (stream) SDL_DestroyAudioStream(stream);
    stream = NULL;
    return false;
}

unsigned pcm_queued_bytes(void) {
    int bytes = stream ? SDL_GetAudioStreamQueued(stream) : 0;
    return bytes > 0 ? (unsigned)bytes : 0;
}

bool pcm_submit(const uint32_t *words, unsigned frames) {
    static uint32_t stereo[MAX_FRAMES];
    if (!stream || frames > MAX_FRAMES || pcm_queued_bytes() > (MAX_FRAMES - frames) * 4)
        return false;
    for (unsigned i = 0; i < frames; ++i)
        stereo[i] = (words[i] >> 16) | (words[i] << 16);
    if (!SDL_PutAudioStreamData(stream, stereo, frames * sizeof(*stereo))) return false;
    __atomic_fetch_add(&stats.copied_frames, frames, __ATOMIC_RELAXED);
    return true;
}

struct pcm_stats pcm_get_stats(void) {
    return (struct pcm_stats){ .copied_frames = __atomic_load_n(&stats.copied_frames, __ATOMIC_RELAXED) };
}
