#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

typedef struct {
    bool held, blocked, moving;
    int x, y;
    uint64_t last_move;
} Stroke;

/* Losing focus cancels a drag until the next press. Hover distance never
   counts toward the first movement. Accumulate slow steps from the anchor. */
bool stroke_tick(Stroke *s, bool eligible, bool down, int x, int y, uint64_t ms);

typedef struct {
    const unsigned char *samples;
    uint32_t length, rate;
    uint16_t channels;
} Clip;

#define MAX_WAVE (16u * 1024 * 1024)
bool parse_wave(const unsigned char *file, size_t size, Clip *out);
