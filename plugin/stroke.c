#include "stroke.h"
#include <string.h>
#include <stdlib.h>

bool stroke_tick(Stroke *s, bool eligible, bool down, int x, int y, uint64_t ms) {
    if (!down || !eligible) {
        *s = (Stroke){.blocked = down};
        return false;
    }
    if (s->blocked) return false;
    if (!s->held) {
        *s = (Stroke){.held = true, .x = x, .y = y};
        return false;
    }
    if (llabs((int64_t)x - s->x) + llabs((int64_t)y - s->y) >= 2) {
        s->x = x;
        s->y = y;
        s->last_move = ms;
        s->moving = true;
    }
    if (ms - s->last_move >= 75) s->moving = false;
    return s->moving;
}

static uint32_t u16(const unsigned char *p) { return p[0] | (p[1] << 8); }
static uint32_t u32(const unsigned char *p) { return u16(p) | (u16(p+2) << 16); }

static bool pcm16(const unsigned char *p, size_t len) {
    if (len < 16 || u16(p+14) != 16) return false;
    if (u16(p) == 1) return true;
    static const unsigned char pcm_guid[16] = {
        1,0,0,0, 0,0, 0x10,0, 0x80,0,0,0xaa,0,0x38,0x9b,0x71};
    return u16(p) == 0xfffe && len >= 40 && u16(p+16) == 22 &&
           u16(p+18) == 16 && !memcmp(p+24, pcm_guid, 16);
}

bool parse_wave(const unsigned char *file, size_t size, Clip *out) {
    if (!file || !out || size < 12 || size > MAX_WAVE ||
        memcmp(file, "RIFF", 4) || memcmp(file+8, "WAVE", 4) ||
        u32(file+4) > size - 8) return false;
    size = 8 + u32(file+4);
    Clip clip = {0};
    for (size_t i = 12; i < size;) {
        if (size - i < 8) return false;
        const unsigned char *tag = file + i, *p = tag + 8;
        size_t len = u32(tag+4);
        i += 8;
        if (len > size - i || len + (len & 1) > size - i) return false;
        if (!memcmp(tag, "fmt ", 4)) {
            if (clip.rate || !pcm16(p, len)) return false;
            clip.channels = (uint16_t)u16(p+2);
            clip.rate = u32(p+4);
            if ((clip.channels != 1 && clip.channels != 2) ||
                clip.rate < 8000 || clip.rate > 96000 ||
                u16(p+12) != 2u * clip.channels ||
                u32(p+8) != clip.rate * 2 * clip.channels) return false;
        } else if (!memcmp(tag, "data", 4)) {
            if (clip.samples || !clip.rate || len < 4 || len % (2 * clip.channels)) return false;
            clip.samples = p;
            clip.length = (uint32_t)len;
        }
        i += len + (len & 1);
    }
    if (!clip.samples) return false;
    *out = clip;
    return true;
}
