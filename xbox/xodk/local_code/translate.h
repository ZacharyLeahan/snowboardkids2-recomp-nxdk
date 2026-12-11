#pragma once
#include <stddef.h>
#include <stdint.h>

/* Accepts only straight-line, low-32-bit integer leaf routines ending in jr ra
 * and one supported delay-slot instruction. Returns the emitted byte count. */
size_t translate_leaf(const uint32_t *words, size_t count, uint8_t *code, size_t capacity);
