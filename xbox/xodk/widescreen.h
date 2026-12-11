#pragma once
#include <stdbool.h>
#include <stdint.h>

extern bool nv_widescreen;
void xbox_tag_race_source(uint8_t *rdram);
enum { HUD_CENTER, HUD_TOP_LEFT, HUD_BOTTOM_LEFT, HUD_BOTTOM_RIGHT, HUD_RIGHT_EDGE };
bool xbox_full_view(int16_t left, int16_t top, int16_t right, int16_t bottom);
void xbox_queue_hud(uint8_t *ram, uint32_t entry, bool by_slot);
void xbox_anchor_hud(uint8_t *ram, uint32_t entry, uint32_t first, uint32_t end);
