#pragma once
#include <stdbool.h>
#include <stdint.h>
bool pcm_set_rate(unsigned hz);
unsigned pcm_queued_bytes(void);
bool pcm_submit(const uint32_t *words, unsigned frames);
