#include <stdio.h>
#include <windows.h>
#include "pcm.h"

/* Enable on an HDD installation by placing profile.on beside the XBE. */
static FILE *logfile;
static LARGE_INTEGER frequency;
static DWORD start;
static unsigned presented, intervals[251], interval_count, longest_ms;
static long long previous_present;
static LONG render_ticks, present_ticks, audio_ticks;
/* The GPU lock serializes texture work and frame presentation. */
static unsigned texture_hashes, texture_uploads, texture_pixels;
static long long hash_ticks, upload_ticks;

void profile_init(void) {
    FILE *marker = fopen("D:\\profile.on", "rb");
    if (!marker) return;
    fclose(marker);
    logfile = fopen("D:\\profile.csv", "w");
    if (!logfile) return;
    QueryPerformanceFrequency(&frequency);
    fputs("end_ms,elapsed_ms,presents,graphics_ms,present_ms,p95_frame_ms,max_frame_ms,"
          "audio_analog_slots_total,audio_digital_slots_total,audio_copied_frames_total,audio_padded_frames_total,"
          "texture_hashes,texture_hash_ms,texture_uploads,texture_pixels,texture_upload_ms,audio_mix_ms\n", logfile);
    start = GetTickCount();
}
long long profile_begin(void) {
    LARGE_INTEGER now;
    if (!logfile) return 0;
    QueryPerformanceCounter(&now);
    return now.QuadPart;
}
void profile_audio(long long begin) {
    if (!begin) return;
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    InterlockedExchangeAdd(&audio_ticks, (LONG)(now.QuadPart - begin));
}
void profile_texture(long long begin, unsigned pixels) {
    if (!begin) return;
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    if (pixels) {
        ++texture_uploads;
        texture_pixels += pixels;
        upload_ticks += now.QuadPart - begin;
    } else {
        ++texture_hashes;
        hash_ticks += now.QuadPart - begin;
    }
}
void profile_end(long long begin, int present) {
    if (!begin) return;
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    InterlockedExchangeAdd(present ? &present_ticks : &render_ticks, (LONG)(now.QuadPart - begin));
    if (!present) return;
    if (previous_present) {
        unsigned ms = (unsigned)(((now.QuadPart - previous_present) * 1000 +
                                  frequency.QuadPart / 2) / frequency.QuadPart);
        intervals[ms > 250 ? 250 : ms]++;
        interval_count++;
        if (ms > longest_ms) longest_ms = ms;
    }
    previous_present = now.QuadPart;
    ++presented;
    DWORD end = GetTickCount();
    if (end - start < 2000) return;
    unsigned long render_ms = (unsigned long)(1000LL * InterlockedExchange(&render_ticks, 0) / frequency.QuadPart);
    unsigned long present_ms = (unsigned long)(1000LL * InterlockedExchange(&present_ticks, 0) / frequency.QuadPart);
    unsigned p95 = 0, rank = (interval_count * 95 + 99) / 100;
    for (unsigned ms = 0, seen = 0; ms <= 250; ++ms) {
        seen += intervals[ms];
        if (rank && seen >= rank) { p95 = ms; rank = 0; }
        intervals[ms] = 0;
    }
    struct pcm_stats audio = pcm_get_stats();
    unsigned long audio_ms = (unsigned long)(1000LL * InterlockedExchange(&audio_ticks, 0) / frequency.QuadPart);
    fprintf(logfile, "%lu,%lu,%u,%lu,%lu,%u,%u,%u,%u,%u,%u,%u,%lu,%u,%u,%lu,%lu\n", end, end-start, presented,
            render_ms, present_ms, p95, longest_ms, audio.analog_slots, audio.digital_slots,
            audio.copied_frames, audio.padded_frames, texture_hashes,
            (unsigned long)(hash_ticks * 1000 / frequency.QuadPart), texture_uploads, texture_pixels,
            (unsigned long)(upload_ticks * 1000 / frequency.QuadPart), audio_ms);
    texture_hashes = texture_uploads = texture_pixels = 0;
    hash_ticks = upload_ticks = 0;
    interval_count = longest_ms = 0;
    fflush(logfile);
    start = end;
    presented = 0;
}
