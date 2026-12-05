#include "jam.h"

/* JAM1 v1: little endian, fixed-width metadata followed by length-prefixed takes. */
enum { HEADER = 72, META = 15, EVENT = 8 };
static uint32_t get32(const uint8_t *p) {
    return p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static void put32(uint8_t *p, uint32_t x) {
    for (int i = 0; i < 4; ++i)
        p[i] = (uint8_t)(x >> (8 * i));
}
static uint32_t checksum(const uint8_t *p, unsigned n) {
    uint32_t crc = ~0u;
    while (n--) {
        crc ^= *p++;
        for (int i = 0; i < 8; ++i)
            crc = (crc >> 1) ^ ((0u - (crc & 1u)) & 0xedb88320u);
    }
    return ~crc;
}

int jam_encode(uint8_t *out, unsigned capacity) {
    unsigned size = HEADER + 4;
    for (int s = 0; s < 2; ++s)
        if (jam_take(s))
            size += 4 * META + 2 + EVENT * jam_take(s)->count;
    if (size > capacity)
        return 0;
    for (int i = 0; i < HEADER; ++i)
        out[i] = 0;
    put32(out, 0x314d414au);
    out[4] = 1;
    out[5] = jam_set.used[0] | (jam_set.used[1] << 1);
    out[6] = jam_set.bpm;
    out[7] = jam_set.root;
    put32(out + 8, size);
    for (int i = 0; i < 25; ++i)
        out[12 + i] = (uint8_t)jam_set.name[i];
    out[37] = jam_set.count;
    for (int i = 0; i < jam_set.count; ++i)
        out[38 + i] = jam_set.order[i];
    unsigned off = HEADER;
    for (int s = 0; s < 2; ++s) {
        const JamTake *t = jam_take(s);
        if (!t)
            continue;
        for (int b = 0; b < 4; ++b) {
            const uint8_t *p = (const uint8_t *)&t->bars[b];
            for (unsigned j = 0; j < META; ++j)
                out[off++] = p[j];
        }
        out[off++] = (uint8_t)t->count;
        out[off++] = t->count >> 8;
        for (unsigned i = 0; i < t->count; ++i) {
            JamEvent e = t->events[i];
            put32(out + off, e.tick | ((uint32_t)e.length << 16));
            out[off + 4] = e.part;
            out[off + 5] = e.note;
            out[off + 6] = e.velocity;
            out[off + 7] = 0;
            off += EVENT;
        }
    }
    put32(out + off, checksum(out, off));
    return (int)size;
}

int jam_decode(const uint8_t *p, unsigned size, JamSet *out) {
    if (size < HEADER + 4 || size > MAX_FILE || get32(p) != 0x314d414au || p[4] != 1 || p[5] > 3 ||
        p[6] < 64 || p[6] > 180 || p[7] > 11 || get32(p + 8) != size || p[36] ||
        p[37] > MAX_ORDER || get32(p + size - 4) != checksum(p, size - 4))
        return 0;
    for (int i = 0; i < 24 && p[12 + i]; ++i)
        if (p[12 + i] < 32 || p[12 + i] > 126)
            return 0;
    out->bpm = p[6];
    out->root = p[7];
    out->count = p[37];
    for (int i = 0; i < 25; ++i)
        out->name[i] = (char)p[12 + i];
    for (int i = 0; i < out->count; ++i) {
        unsigned slot = p[38 + i];
        if (slot > 1 || !(p[5] & (1u << slot)))
            return 0;
        out->order[i] = slot;
    }
    unsigned off = HEADER, end = size - 4;
    for (int s = 0; s < 2; ++s) {
        JamTake *t = &out->takes[s];
        t->count = 0;
        out->slot[s] = s;
        out->used[s] = (p[5] >> s) & 1;
        if (!out->used[s])
            continue;
        if (off + 4 * META + 2 > end)
            return 0;
        for (int b = 0; b < 4; ++b) {
            uint8_t *dst = (uint8_t *)&t->bars[b];
            for (int j = 0; j < META; ++j) {
                if (p[off] > 127)
                    return 0;
                dst[j] = p[off++];
            }
            JamBar *bar = &t->bars[b];
            if (bar->patch[DRUMS] != 0 || bar->patch[BASS] != 1 || bar->patch[KEYS] < 2 ||
                bar->patch[KEYS] > 5 || bar->chord > 1 || bar->riff_bar > 1)
                return 0;
        }
        t->count = p[off] | (p[off + 1] << 8);
        off += 2;
        if (t->count > MAX_EVENTS || off + EVENT * t->count > end)
            return 0;
        for (unsigned i = 0; i < t->count; ++i) {
            uint32_t times = get32(p + off);
            JamEvent e = {(uint16_t)times, (uint16_t)(times >> 16),
                          p[off + 4],      p[off + 5],
                          p[off + 6],      p[off + 7]};
            if (e.part > CONTROL || e.note > 127 || e.velocity > 127 || e.reserved ||
                e.tick >= PHRASE || (unsigned)e.tick + e.length > PHRASE ||
                (i && e.tick < t->events[i - 1].tick) ||
                (e.part == CONTROL ? e.note > 3 || e.length : !e.length || !e.velocity))
                return 0;
            t->events[i] = e;
            off += EVENT;
        }
    }
    return off == end;
}
_Static_assert(sizeof(JamBar) == META && sizeof(JamEvent) == EVENT, "Unexpected event layout");
