#include "../pcm.h"
#include "runtime/kernel/kernel.h"
#include <xodk/audio/apu.h>
#include <string.h>

enum {
    segment_frames = 256,
    fifo_frames = 8192,
    segment_slots = 4,
    reserve_frames = 256
};

static xodk_audio_voice voice;
static xodk_audio_buffer segments[segment_slots];
/* Each DMA segment fits within a physical page. Its descriptor and samples
 * remain live until the APU has consumed the segment. */
static uint32_t samples[segment_slots][segment_frames] __attribute__((aligned(4096)));
static uint32_t fifo[fifo_frames];
static unsigned read_pos, write_pos, queued, next_slot, in_flight;
static bool acquired, created, playing, failed;
static struct pcm_stats stats;

static bool queue_segment(unsigned length) {
    unsigned copied = queued < length ? queued : length;
    unsigned first = fifo_frames - read_pos;
    if (first > copied) first = copied;
    uint32_t *dst = samples[next_slot];
    memcpy(dst, fifo + read_pos, first * sizeof(*dst));
    memcpy(dst + first, fifo, (copied - first) * sizeof(*dst));
    memset(dst + copied, 0, (length - copied) * sizeof(*dst));

    segments[next_slot].bytes = length * sizeof(*dst);
    if (xodk_audio_queue_buffer(&voice, &segments[next_slot]) != XODK_AUDIO_SUCCESS)
        return false;
    next_slot = (next_slot + 1) % segment_slots;
    read_pos = (read_pos + copied) % fifo_frames;
    queued -= copied;
    ++in_flight;
    stats.copied_frames += copied;
    stats.padded_frames += length - copied;
    return true;
}

/* Called at dispatch level by the producer and the APU completion callback.
 * One outstanding segment gives the producer time to fill the other list.
 * When both lists run dry, queue a short segment to keep the voice playing. */
static bool refill(void) {
    while (in_flight < 2 && queued >= segment_frames) {
        if (!queue_segment(segment_frames)) return false;
    }
    if (in_flight == 0) return queue_segment(queued > 32 ? queued : 32);
    return true;
}

static void buffer_played(xodk_audio_voice *completed, void *context) {
    (void)completed;
    (void)context;
    ++stats.analog_slots;
    --in_flight;
    if (!failed && !refill()) failed = true;
}

static void destroy_voice(void) {
    if (created) {
        xodk_audio_set_buffer_callback(&voice, NULL, NULL);
        xodk_audio_destroy_voice(&voice);
        created = false;
    }
}

bool pcm_set_rate(unsigned hz) {
    if (!hz || hz > 48000) return false;
    if (!acquired) {
        if (xodk_audio_acquire() != XODK_AUDIO_SUCCESS) return false;
        acquired = true;
    }
    destroy_voice();
    read_pos = write_pos = queued = next_slot = in_flight = 0;
    playing = failed = false;
    memset(&voice, 0, sizeof(voice));
    xodk_audio_format fmt = {hz, 2, 2, XODK_AUDIO_PCM, XODK_AUDIO_STREAM_2D};
    created = xodk_audio_create_voice(&voice, &fmt) == XODK_AUDIO_SUCCESS;
    if (!created || xodk_audio_set_master_gain(&voice, 1.0f) != XODK_AUDIO_SUCCESS) {
        destroy_voice();
        xodk_audio_release();
        acquired = false;
        return false;
    }
    for (unsigned i = 0; i < segment_slots; ++i)
        segments[i] = (xodk_audio_buffer){samples[i], sizeof(samples[i])};
    xodk_audio_set_buffer_callback(&voice, buffer_played, NULL);
    return true;
}

unsigned pcm_queued_bytes(void) {
    KIRQL level = KeRaiseIrqlToDpcLevel();
    /* Keep a segment in reserve when the game queries AI_LEN for its
     * next mix. Hardware-owned segments have already left this FIFO. */
    unsigned frames = queued > reserve_frames ? queued - reserve_frames : 0;
    KfLowerIrql(level);
    return frames * sizeof(*fifo);
}

bool pcm_submit(const uint32_t *words, unsigned frames) {
    KIRQL level = KeRaiseIrqlToDpcLevel();
    bool ok = created && !failed && frames <= fifo_frames - queued;
    if (ok) {
        for (unsigned i = 0; i < frames; ++i) {
            /* N64 RDRAM is word-swapped. The APU expects left then right. */
            uint32_t word = words[i];
            fifo[write_pos] = (word >> 16) | (word << 16);
            write_pos = (write_pos + 1) % fifo_frames;
        }
        queued += frames;
        if (playing) {
            ok = refill();
        } else if (queued >= reserve_frames + 2 * segment_frames) {
            ok = refill() && xodk_audio_start_voice(&voice) == XODK_AUDIO_SUCCESS;
            playing = ok;
        }
        failed = !ok;
    }
    KfLowerIrql(level);
    return ok;
}

struct pcm_stats pcm_get_stats(void) {
    KIRQL level = KeRaiseIrqlToDpcLevel();
    struct pcm_stats snapshot = stats;
    KfLowerIrql(level);
    return snapshot;
}
