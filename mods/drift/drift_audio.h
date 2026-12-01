#include "audio/audio_manager.h"
#include "build/sounds.h"

/* Only the audio thread owns the playback cursors. The race publishes level
 * changes and a release event, which can be shorter than one audio buffer. */
static volatile int scrapeTarget;
static volatile unsigned boostSequence, silenceSequence;

static void stopDriftAudio(void) {
    scrapeTarget = 0;
    silenceSequence++;
}

HOOK(audioCreateAndScheduleTask) void mixDriftSounds(AudioInfo *next, AudioInfo *ready) {
    (void)next;
    static unsigned lastBoost, lastSilence;
    static int scrapeGain, scrapePos, boostPos = ARRAY_SIZE(boostSamples);
    if (!ready || ready->doneMessage.info != ready || !ready->outputBuffer ||
        ready->frameSamples <= 0 || ready->frameSamples > gAudioBufferSize + gAudioBufferPadding + 16) return;

    if (lastSilence != silenceSequence) {
        lastSilence = silenceSequence;
        boostPos = ARRAY_SIZE(boostSamples);
    }
    if (lastBoost != boostSequence) {
        lastBoost = boostSequence;
        boostPos = 0;
    }
    int target = scrapeTarget;
    if (!target && !scrapeGain && boostPos == ARRAY_SIZE(boostSamples)) return;
    for (int i = 0; i < ready->frameSamples; i++) {
        scrapeGain += (scrapeGain < target) - (scrapeGain > target);
        int cue = carveSamples[scrapePos] * scrapeGain / 512;
        if (scrapeGain) {
            if (++scrapePos == ARRAY_SIZE(carveSamples)) scrapePos = 0;
        } else {
            scrapePos = 0;
        }
        if (boostPos < ARRAY_SIZE(boostSamples)) cue += boostSamples[boostPos++] * 82 / 100;
        for (int ch = 0; ch < 2; ch++) {
            s16 *sample = &ready->outputBuffer[i * 2 + ch];
            int mixed = *sample + cue;
            *sample = mixed > 32767 ? 32767 : mixed < -32768 ? -32768 : mixed;
        }
    }
}
