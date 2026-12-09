#include "jam.h"
#include <stddef.h>

/* v2 retains the v1 take stream for MIDI export, then appends the editor
 * settings and the actual chord heard in each captured bar. v3 uses the
 * two spare header bytes after the order for the custom interval mask. */
enum { HARMONY_BYTES = offsetof(JamHarmony, custom_mask), HEADER = 72, META = 15, EVENT = 8,
       OLD_BAR = offsetof(JamBar, lead), LEAD_BAR = offsetof(JamBar, turn) };
static int keys_patch(int patch, int version) {
    return (patch >= 2 && patch <= 5) || (version >= 2 && patch >= PATCH_BELL && patch <= PATCH_MALLET);
}
static int bass_patch(int patch, int version) {
    return patch == 1 || (version >= 2 && (patch == 6 || patch == 7 || patch == PATCH_RUBBER));
}
static int valid_chord(JamChord chord, int max_quality) {
    return chord.root < 12 && chord.quality <= max_quality && chord.extension <= THIRTEENTH &&
           (chord.quality < FIFTH_CHORD || chord.extension == TRIAD);
}

static JamTurn read_turn(const uint8_t *p) {
    return (JamTurn){p[0],{p[1],p[2],p[3]}};
}

static unsigned write_turn(uint8_t *p, JamTurn turn) {
    p[0] = turn.enabled;
    p[1] = turn.chord.root;
    p[2] = turn.chord.quality;
    p[3] = turn.chord.extension;
    return sizeof(JamTurn);
}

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
    int v4 = jam_set.version >= 4;
    unsigned controls = v4 ? V4_CONTROLS : OLD_CONTROLS;
    unsigned bar_bytes = v4 ? LEAD_BAR : OLD_BAR;
    /* v8 appends non-default performance controls and the underlying recipe
       version so opening a legacy riff never changes its generator. */
    unsigned extra_controls = PART_CONTROLS - V4_CONTROLS;
    while (extra_controls && jam_set.parts[V4_CONTROLS + extra_controls - 1] ==
                             jam_control_default(V4_CONTROLS + extra_controls - 1))
        --extra_controls;
    int performance = jam_set.motif.count || jam_set.harmony.turn.enabled || extra_controls > BAND_FEEL-V4_CONTROLS;
    for (int s=0; s<2; ++s) {
        const JamTake *take = jam_take(s);
        if (take) for (int b=0; b<4; ++b) performance |= take->bars[b].turn.enabled;
    }
    unsigned size = HEADER + 4 + (performance || extra_controls ? extra_controls + 2 : 0);
    if (performance) size += sizeof(JamMotif) + sizeof(JamTurn)*(1+4*(jam_set.used[0]+jam_set.used[1]));
    for (int s = 0; s < 2; ++s)
        if (jam_take(s))
            size += 4 * META + 2 + EVENT * jam_take(s)->count;
    if (jam_set.version >= 2)
        size += HARMONY_BYTES + controls + 8 + 8*v4 + LANES * 5 +
                (jam_set.used[0] + jam_set.used[1]) * 4 * (bar_bytes - META);
    if (size > capacity)
        return 0;
    for (int i = 0; i < HEADER; ++i)
        out[i] = 0;
    put32(out, 0x314d414au);
    out[4] = performance ? PERFORMANCE_SET_VERSION : extra_controls ? EXTENDED_SET_VERSION : jam_set.version;
    out[5] = jam_set.used[0] | (jam_set.used[1] << 1);
    out[6] = jam_set.bpm;
    out[7] = jam_set.root;
    put32(out + 8, size);
    for (int i = 0; i < 25; ++i)
        out[12 + i] = (uint8_t)jam_set.name[i];
    out[37] = jam_set.count;
    for (int i = 0; i < jam_set.count; ++i)
        out[38 + i] = jam_set.order[i];
    if (jam_set.version >= 3) {
        out[70] = jam_set.harmony.custom_mask;
        out[71] = jam_set.harmony.custom_mask >> 8;
    }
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
            out[off + 7] = e.ping;
            off += EVENT;
        }
    }
    if (jam_set.version >= 2) {
        put32(out+off,jam_set.seed);
        off += 4;
        if (v4) {
            put32(out+off,jam_set.opening);
            put32(out+off+4,jam_set.ending);
            off += 8;
        }
        const uint8_t *h = (const uint8_t *)&jam_set.harmony;
        for (unsigned i = 0; i < HARMONY_BYTES; ++i) out[off++] = h[i];
        for (unsigned i = 0; i < controls; ++i) out[off++] = jam_set.parts[i];
        for (int i = 0; i < 4; ++i) out[off++] = jam_knobs[i];
        for (int i = 0; i < LANES; ++i) {
            out[off++] = jam_set.pins[i];
            out[off++] = jam_set.pins[i] >> 8;
            out[off++] = jam_set.hits[i];
            out[off++] = jam_set.hits[i] >> 8;
            out[off++] = jam_set.lane_seed[i];
        }
        for (int s = 0; s < 2; ++s) {
            const JamTake *t = jam_take(s);
            if (!t) continue;
            for (int b = 0; b < 4; ++b) {
                const uint8_t *bar = (const uint8_t *)&t->bars[b];
                for (unsigned i = META; i < bar_bytes; ++i) out[off++] = bar[i];
            }
        }
    }
    if (performance) {
        const uint8_t *m = (const uint8_t *)&jam_set.motif;
        for (unsigned i=0; i<sizeof(JamMotif); ++i) out[off++] = m[i];
        off += write_turn(out+off,jam_set.harmony.turn);
        for (int s=0; s<2; ++s) {
            const JamTake *take = jam_take(s);
            if (!take) continue;
            for (int b=0; b<4; ++b) off += write_turn(out+off,take->bars[b].turn);
        }
    }
    if (performance || extra_controls) {
        for (unsigned i=0; i<extra_controls; ++i) out[off++] = jam_set.parts[V4_CONTROLS+i];
        out[off++] = jam_set.version;
        out[off++] = extra_controls;
    }
    put32(out + off, checksum(out, off));
    return (int)size;
}

int jam_decode(const uint8_t *p, unsigned size, JamSet *out) {
    if (size < HEADER + 4 || size > MAX_FILE || get32(p) != 0x314d414au || (p[4] < 1 || p[4] > PERFORMANCE_SET_VERSION) || p[5] > 3 ||
        p[6] < 64 || p[6] > 180 || p[7] > 11 || get32(p + 8) != size || p[36] ||
        p[37] > MAX_ORDER || get32(p + size - 4) != checksum(p, size - 4))
        return 0;
    for (int i = 0; i < 24 && p[12 + i]; ++i)
        if (p[12 + i] < 32 || p[12 + i] > 126)
            return 0;
    jam_editor_defaults(out);
    out->version = p[4];
    unsigned end = size - 4;
    int performance = p[4] == PERFORMANCE_SET_VERSION;
    if (out->version >= EXTENDED_SET_VERSION) {
        unsigned count = p[--end];
        out->version = p[--end];
        if ((!performance && !count) || count > (performance ? PART_CONTROLS : BAND_FEEL)-V4_CONTROLS || end < HEADER+count ||
            out->version < 1 || out->version > RIFF_CYCLE_VERSION) return 0;
        end -= count;
        for (unsigned i=0; i<count; ++i) {
            int k = V4_CONTROLS+i, value = p[end+i];
            if (value < jam_control_min(k) || value > jam_part_max(k)) return 0;
            out->parts[k] = value;
        }
    }
    unsigned turns = 0;
    if (performance) {
        unsigned bytes = sizeof(JamMotif) + sizeof(JamTurn)*(1+4*((p[5]&1)+(p[5]>>1)));
        if (end < HEADER+bytes || out->version < 2) return 0;
        end -= bytes;
        unsigned at = end;
        JamMotif *m = &out->motif;
        for (unsigned i=0; i<sizeof *m; ++i) ((uint8_t *)m)[i] = p[at++];
        if (m->count == 1 || m->count > 4 || (m->count && (m->step[0] || out->version < RIFF_CYCLE_VERSION))) return 0;
        for (int i=0; i<m->count; ++i)
            if (m->pitch[i] < 37 || m->pitch[i] > 84 || m->step[i] >= 32 || !m->gate[i] ||
                m->step[i]+m->gate[i] > (i+1 < m->count ? m->step[i+1] : 32)) return 0;
        turns = at+sizeof(JamTurn);
        while (at < end+bytes) {
            JamTurn turn = read_turn(p+at);
            if (turn.enabled > 1 || !valid_chord(turn.chord,ROOT_CHORD)) return 0;
            if (at == end+sizeof(JamMotif)) out->harmony.turn = turn;
            at += sizeof(JamTurn);
        }
    }
    if (out->version >= 3) {
        unsigned mask = p[70] | (p[71] << 8);
        if (!(mask & 1) || mask > 0xfff) return 0;
        out->harmony.custom_mask = mask;
    }
    int max_scale = out->version >= 3 ? SCALE_COUNT - 1 : DORIAN_SCALE;
    int max_quality = out->version >= 3 ? ROOT_CHORD : SUS4_CHORD;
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
    unsigned off = HEADER;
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
            t->bars[b] = (JamBar){.bass_bright = 64, .legacy_drums = 1, .key_root = out->root, .scale = DORIAN_SCALE};
            uint8_t *dst = (uint8_t *)&t->bars[b];
            for (int j = 0; j < META; ++j) {
                if (p[off] > 127)
                    return 0;
                dst[j] = p[off++];
            }
            JamBar *bar = &t->bars[b];
            if (performance) {
                bar->turn = read_turn(p+turns);
                turns += sizeof(JamTurn);
            }
            bar->ping_patch = bar->patch[KEYS];
            bar->ping_tone = bar->tone[KEYS];
            bar->ping_level = bar->level[KEYS];
            bar->ping_echo = bar->knobs[ECHO];
            if (bar->patch[DRUMS] != 0 || !bass_patch(bar->patch[BASS], out->version) ||
                !keys_patch(bar->patch[KEYS], out->version) || bar->chord > 1 || bar->riff_bar > 1)
                return 0;
        }
        for (int b = 0; b < 4; ++b)
            t->bars[b].harmony = jam_resolve(&jam_default_harmony, out->root, t->bars[b].chord * 2);
        t->count = p[off] | (p[off + 1] << 8);
        off += 2;
        if (t->count > MAX_EVENTS || off + EVENT * t->count > end)
            return 0;
        for (unsigned i = 0; i < t->count; ++i) {
            uint32_t times = get32(p + off);
            JamEvent e = {(uint16_t)times, (uint16_t)(times >> 16),
                          p[off + 4],      p[off + 5],
                          p[off + 6],      p[off + 7]};
            if (e.part > (out->version >= 4 ? LEAD : CONTROL) || e.note > 127 || e.velocity > 127 ||
                e.ping > (out->version >= 2 && e.part == KEYS) ||
                e.tick >= PHRASE || (unsigned)e.tick + e.length > PHRASE ||
                (i && e.tick < t->events[i - 1].tick) ||
                (e.part == CONTROL ? e.note > 3 || e.length : !e.length || !e.velocity))
                return 0;
            t->events[i] = e;
            off += EVENT;
        }
    }
    if (out->version == 1) return off == end;
    int v4 = out->version >= 4;
    unsigned controls = v4 ? V4_CONTROLS : OLD_CONTROLS;
    unsigned bar_bytes = v4 ? LEAD_BAR : OLD_BAR;
    unsigned extra = HARMONY_BYTES + controls + 8 + 8*v4 + LANES * 5 +
                     (out->used[0] + out->used[1]) * 4 * (bar_bytes - META);
    if (end - off != extra) return 0;
    out->seed = get32(p+off);
    off += 4;
    if (v4) {
        out->opening = get32(p+off);
        out->ending = get32(p+off+4);
        off += 8;
    }
    uint8_t *h = (uint8_t *)&out->harmony;
    for (unsigned i = 0; i < HARMONY_BYTES; ++i) h[i] = p[off++];
    if (out->harmony.scale > max_scale || out->harmony.swing > 12) return 0;
    for (int i = 0; i < 4; ++i) {
        JamSlot slot = out->harmony.slots[i];
        if (slot.type > HOLD || slot.degree > (out->version >= 3 ? 11 : 6) || !valid_chord(slot.written, max_quality)) return 0;
    }
    for (unsigned i = 0; i < controls; ++i) {
        int v = p[off++];
        if (v > jam_part_max(i) || v < jam_control_min(i)) return 0;
        out->parts[i] = v;
    }
    for (int i = 0; i < 4; ++i) {
        if (p[off] > 127) return 0;
        out->groove[i] = p[off++];
    }
    for (int i = 0; i < LANES; ++i) {
        out->pins[i] = p[off] | (p[off+1] << 8);
        out->hits[i] = p[off+2] | (p[off+3] << 8);
        out->lane_seed[i] = p[off+4];
        if (out->hits[i] & ~out->pins[i]) return 0;
        off += 5;
    }
    for (int s = 0; s < 2; ++s) {
        if (!out->used[s]) continue;
        for (int b = 0; b < 4; ++b) {
            JamBar *bar = &out->takes[s].bars[b];
            uint8_t *dst = (uint8_t *)bar;
            for (unsigned i = META; i < bar_bytes; ++i) {
                if (p[off] > 127) return 0;
                dst[i] = p[off++];
            }
            if (!valid_chord(bar->harmony, max_quality) || !keys_patch(bar->ping_patch, out->version) ||
                bar->key_root > 11 || bar->scale > max_scale || bar->legacy_drums > 1 || (bar->lead.patch && !keys_patch(bar->lead.patch, out->version))) return 0;
            for (int i=0; i<LANES; ++i) if (bar->kit[i] > jam_part_max(KIT_SOUND)) return 0;
        }
    }
    return off == end;
}
_Static_assert(OLD_BAR == 37 && OLD_CONTROLS == 67 && HARMONY_BYTES == 24 && sizeof(JamChord) == 3 && offsetof(JamBar,harmony) == META && sizeof(JamEvent) == EVENT, "Unexpected event layout");

_Static_assert(sizeof(JamMotif) == 13 && sizeof(JamTurn) == 4 && LEAD_BAR == 41, "Unexpected performance layout");
_Static_assert(HEADER + 4 + 2*(4*sizeof(JamBar) + 2 + EVENT*MAX_EVENTS) + HARMONY_BYTES + PART_CONTROLS + 18 + LANES*5 + sizeof(JamMotif) + sizeof(JamTurn) <= MAX_FILE, "Full set must fit the USB transfer buffer");
