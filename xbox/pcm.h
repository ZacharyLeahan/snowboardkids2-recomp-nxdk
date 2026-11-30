#pragma once
#include <stdbool.h>
#include <stdint.h>
bool pcm_set_rate(unsigned hz);
unsigned pcm_queued_bytes(void);
bool pcm_submit(const uint32_t *words, unsigned frames);
struct pcm_stats {
    uint32_t analog_slots, digital_slots, copied_frames, padded_frames;
};
struct pcm_stats pcm_get_stats(void);
