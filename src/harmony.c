#include "jam.h"

const JamHarmony jam_default_harmony = {
    .scale = DORIAN_SCALE,
    .swing = 3,
    .custom_mask = 0x6ad,
    .slots = {{.degree = 0}, {.type = HOLD}, {.degree = 3}, {.type = HOLD}}};

unsigned jam_scale_mask(const JamHarmony *h) {
    static const uint16_t masks[SCALE_COUNT] = {
        [MAJOR_SCALE] = 0xab5, [MINOR_SCALE] = 0x5ad, [DORIAN_SCALE] = 0x6ad,
        [MIXOLYDIAN_SCALE] = 0x6b5, [LYDIAN_SCALE] = 0xad5, [PHRYGIAN_SCALE] = 0x5ab,
        [LOCRIAN_SCALE] = 0x56b, [MAJOR_PENTATONIC] = 0x295, [MINOR_PENTATONIC] = 0x4a9,
        [RYUKYU_SCALE] = 0x8b1
    };
    return h->scale == CUSTOM_SCALE ? h->custom_mask : masks[h->scale];
}

int jam_edit_mask(void) { return jam_scale_mask(&jam_set.harmony); }

int jam_scale_size(unsigned mask) {
    int count = 0;
    for (; mask; mask &= mask - 1) ++count;
    return count;
}

/* Degree within one octave. Every scale contains its root. */
int jam_scale_note(unsigned mask, int degree) {
    for (int pitch = 0; pitch < 12; ++pitch)
        if ((mask & (1u << pitch)) && degree-- == 0) return pitch;
    return 0;
}

void jam_toggle_scale_note(int pitch) {
    if ((unsigned)pitch >= 12 || jam_set.harmony.scale != CUSTOM_SCALE) return;
    int interval = (pitch - jam_set.root + 12) % 12;
    if (!interval) return;
    uint32_t flags = jam_guard();
    jam_set.harmony.custom_mask ^= 1u << interval;
    jam_dirty |= 4;
    jam_unguard(flags);
}

static JamChord generated_chord(const JamHarmony *h, int tonic, int degree, int triad) {
    unsigned mask = jam_scale_mask(h);
    int base = jam_scale_note(mask, degree % jam_scale_size(mask));
    unsigned tones = ((mask | (mask << 12)) >> base) & 0xfff;
    int quality = ROOT_CHORD, extension = TRIAD;
    if (tones & (1u << 7)) {
        if (tones & (1u << 4)) quality = MAJOR_CHORD;
        else if (tones & (1u << 3)) quality = MINOR_CHORD;
        else if (tones & (1u << 5)) quality = SUS4_CHORD;
        else quality = FIFTH_CHORD;
    } else if ((tones & (1u << 3)) && (tones & (1u << 6))) {
        quality = DIM_CHORD;
    }
    if (!triad && quality < FIFTH_CHORD) {
        if (tones & (1u << 11)) extension = MAJ7;
        else if (tones & (1u << 10)) {
            extension = SEVENTH;
            if (quality == MAJOR_CHORD && (tones & (1u << 9))) extension = THIRTEENTH;
            if (quality == MINOR_CHORD && (tones & (1u << 2))) extension = NINTH;
        }
    }
    return (JamChord){(tonic + base) % 12, quality, extension};
}

JamChord jam_resolve(const JamHarmony *h, int tonic, int slot) {
    if (slot == 4 && h->turn.enabled) return h->turn.chord;
    if (slot == 4) slot = 3;
    for (int n = 0; n < 4; ++n) {
        if (n && (slot + 4 - n) % 4 == 3 && h->turn.enabled) return h->turn.chord;
        const JamSlot *s = &h->slots[(slot + 4 - n) % 4];
        if (s->type == HOLD)
            continue;
        if (s->type == WRITTEN)
            return s->written;
        return generated_chord(h, tonic, s->degree, 0);
    }
    return h->turn.enabled ? h->turn.chord : generated_chord(h, tonic, 0, 1);
}

int jam_chord_interval(JamChord c, int voice) {
    if (c.quality == ROOT_CHORD) return 0;
    if (c.quality == FIFTH_CHORD) return voice ? 7 : 0;
    int third = c.quality == SUS4_CHORD ? 5 : c.quality == MAJOR_CHORD ? 4 : 3;
    if (voice == 0)
        return 0;
    if (voice == 1)
        return third;
    if (voice == 2)
        return c.quality == DIM_CHORD ? 6 : 7;
    if (voice == 3)
        return c.extension == MAJ7 ? 11 : 10;
    return c.extension == THIRTEENTH ? 21 : 14;
}

int jam_global_value(int control, int slot) {
    if ((unsigned)slot > 4)
        return -1;
    JamChord c = jam_resolve(&jam_set.harmony, jam_set.root, slot);
    switch (control) {
    case G_TEMPO:
        return jam_set.bpm;
    case G_ROOT:
        return jam_set.root;
    case G_SCALE:
        return jam_set.harmony.scale;
    case G_SWING:
        return jam_set.harmony.swing;
    case G_SLOT_TYPE:
        return slot == 4 ? jam_set.harmony.turn.enabled : jam_set.harmony.slots[slot].type;
    case G_CHORD_ROOT:
        return c.root;
    case G_QUALITY:
        return c.quality;
    case G_EXTENSION:
        return c.extension;
    default:
        return -1;
    }
}

void jam_global_edit(int control, int slot, int value) {
    static const uint8_t maximum[] = {180, 11, SCALE_COUNT - 1, 12, HOLD, 11, ROOT_CHORD, THIRTEENTH};
    if ((unsigned)slot > 4 || (unsigned)control >= sizeof maximum)
        return;
    int low = control == G_TEMPO ? 64 : 0;
    if (value < low)
        value = low;
    if (value > maximum[control])
        value = maximum[control];
    uint32_t guard = jam_guard();
    JamSlot *s = &jam_set.harmony.slots[slot == 4 ? 3 : slot];
    JamChord chord = jam_resolve(&jam_set.harmony, jam_set.root, slot);
    switch (control) {
    case G_TEMPO:
        jam_set.bpm = value;
        break;
    case G_ROOT:
        jam_set.root = value;
        break;
    case G_SCALE:
        if (value > DORIAN_SCALE) jam_require_version(3);
        jam_set.harmony.scale = value;
        break;
    case G_SWING:
        jam_set.harmony.swing = value;
        break;
    case G_SLOT_TYPE:
        if (slot == 4) {
            jam_set.harmony.turn = (JamTurn){value != 0,chord};
            break;
        }
        s->written = chord;
        s->type = value;
        break;
    default:
        if (control == G_CHORD_ROOT)
            chord.root = value;
        if (control == G_QUALITY)
            chord.quality = value;
        if (control == G_EXTENSION)
            chord.extension = value;
        if (chord.quality >= FIFTH_CHORD) {
            chord.extension = TRIAD;
            jam_require_version(3);
        }
        if (slot == 4) jam_set.harmony.turn = (JamTurn){1,chord};
        else {
            s->written = chord;
            s->type = WRITTEN;
        }
        break;
    }
    jam_require_version(2);
    jam_dirty |= 4;
    jam_unguard(guard);
}

void jam_walk_progression(JamHarmony *h) {
    /* Alternate free walks with cadences. Degrees wrap to the active scale. */
    static const uint8_t cadences[][4] = {
        {0,4,5,3}, {1,4,0,0}, {5,3,0,4}, {0,5,1,4},
        {0,3,1,4}, {5,1,4,0}, {0,6,5,4}, {3,0,4,5},
        {1,3,5,4}, {0,2,3,1}, {2,5,1,4}, {3,4,2,5}
    };
    unsigned turn = ++h->walk, state = turn;
    unsigned size = jam_scale_size(jam_scale_mask(h));
    const uint8_t *cadence = cadences[(turn/2) % (sizeof cadences / sizeof cadences[0])];
    for (int i = 0; i < 4; ++i) {
        JamSlot *s = &h->slots[i];
        if (s->type != GENERATED)
            continue;
        if (!(turn & 1)) {
            s->degree = cadence[i] % size;
            continue;
        }
        state = state * 1664525u + 1013904223u;
        unsigned choice = state >> 25;
        s->degree = (choice % 4 == 0 && s->degree != 0) ? 0 : (s->degree + 1 + choice % 3) % size;
    }
}
