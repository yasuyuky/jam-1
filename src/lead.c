#include "jam.h"

static unsigned scramble(unsigned x) {
    x ^= x >> 16;
    x *= 0x7feb352du;
    return x ^ (x >> 15);
}

static int pitch(unsigned mask, int size, int degree) {
    return 12 * (degree / size) + jam_scale_note(mask, degree % size);
}

static int landing_degree(const JamSet *set, JamChord chord, int preferred, int ceiling) {
    const unsigned mask = jam_scale_mask(&set->harmony);
    int size = jam_scale_size(mask);
    unsigned shared = 0;
    int voices = chord.extension == TRIAD ? 3 : chord.extension <= MAJ7 ? 4 : 5;
    for (int v = 0; v < voices; ++v)
        shared |= 1u << ((chord.root + jam_chord_interval(chord,v) + 12 - set->root) % 12);
    if (!(shared & mask)) return (preferred / size) * size;
    for (int d = 0; d <= ceiling; ++d) {
        int above = preferred + d, below = preferred - d;
        if (above <= ceiling && (shared & (1u << (pitch(mask,size,above)%12)))) return above;
        if (below >= 0 && (shared & (1u << (pitch(mask,size,below)%12)))) return below;
    }
    return 0;
}

static int reflect(int degree, int ceiling) {
    int folded = degree % (2*ceiling);
    return folded > ceiling ? 2*ceiling-folded : folded;
}

void jam_lead_plan(JamLeadPhrase *phrase, const JamSet *set, const JamTake *keys, uint32_t variation) {
    const uint8_t *p = set->parts;
    unsigned a = scramble(set->opening), b = scramble(set->ending + variation);
    unsigned mask = jam_scale_mask(&set->harmony);
    int size = jam_scale_size(mask), ceiling = size * p[LEAD_RANGE];
    int landing = 46 + 2*(b % 7);
    int octave = p[LEAD_RANGE] - (int)((b >> 16) % p[LEAD_RANGE]);
    JamChord chord = keys ? keys->bars[landing/16].harmony : jam_resolve(&set->harmony,set->root,landing/16);
    int target = landing_degree(set,chord,octave*size - (int)((b>>5)%size),ceiling);
    int base = (1 + (a >> 8) % size) % (ceiling+1);
    int stride = 1 + p[LEAD_LEAP]*(1 + (int)((a>>16)%size))/64;
    int motif[] = {base, reflect(base+stride,ceiling), reflect(base+2*stride,ceiling)};
    int start = 2*(a%4), spacing = 2 + 2*((a>>4)%2);
    int recall = 32 + 2*((b>>9)%3);
    if (p[LEAD_REST] < 48) {
        int end = 28 + (12+3*p[LEAD_LENGTH]+23)/24;
        if (end > 36) end = 36;
        if (recall < end) recall = end + (end%2);
    }
    /* Durations before the midpoint depend exclusively on the opening. */
    int steps[] = {start,start+spacing,start+spacing+4,28,recall,recall+2,landing-6,landing-2,landing};
    int degrees[] = {motif[0],motif[1],motif[2],motif[1],motif[0],motif[1],
                     target>stride+1?target-stride-1:0,target?target-1:0,target};
    phrase->count = 0;
    for (int i = 0; i < 9; ++i) {
        if (i == 3 && p[LEAD_REST] >= 48) continue;
        if (i == 5 && p[LEAD_REST] > 105) continue;
        int tick = steps[i]*24;
        if (phrase->count) {
            JamEvent prev = phrase->notes[phrase->count-1];
            if (tick < prev.tick + prev.length) continue;
        }
        int space = i == 2 ? (p[LEAD_REST] < 48 ? 28 : 32)-steps[i] :
                    i == 3 ? 8 : i == 8 ? 64-steps[i] : steps[i+1]-steps[i];
        int gate = (i == 2 || i == 3 || i == 8 ? 12+3*p[LEAD_LENGTH] : 9+p[LEAD_LENGTH]);
        if (gate > space*24) gate = space*24;
        phrase->notes[phrase->count++] = (JamEvent){tick,gate,LEAD,
            60 + set->root + pitch(mask,size,degrees[i]),i==8 ? 108 : 87+(i%3)*5,0};
    }
}

void jam_lead_generate(int ending_only) {
    uint32_t flags = jam_guard();
    if (!ending_only) ++jam_set.opening;
    ++jam_set.ending;
    jam_require_version(4);
    jam_dirty |= 4;
    jam_unguard(flags);
}

void jam_lead_toggle(void) { jam_part_knob(LEAD_ON,!jam_lead_enabled()); }
