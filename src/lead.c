#include "jam.h"

static unsigned scramble(unsigned x) {
    x ^= x >> 16;
    x *= 0x7feb352du;
    return x ^ (x >> 15);
}

static int pitch(unsigned mask, int size, int degree) {
    return 12 * (degree / size) + jam_scale_note(mask, degree % size);
}

static int chord_degree(const JamSet *set, JamChord chord, int preferred, int ceiling) {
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
    if (folded < 0) folded += 2*ceiling;
    return folded > ceiling ? 2*ceiling-folded : folded;
}

static void legacy_phrase(JamLeadPhrase *phrase, const JamSet *set, const JamTake *keys, uint32_t variation) {
    const uint8_t *p = set->parts;
    unsigned a = scramble(set->opening), b = scramble(set->ending + variation);
    unsigned mask = jam_scale_mask(&set->harmony);
    int size = jam_scale_size(mask), ceiling = size * p[LEAD_RANGE];
    int landing = 46 + 2*(b % 7);
    int octave = p[LEAD_RANGE] - (int)((b >> 16) % p[LEAD_RANGE]);
    JamChord chord = keys ? keys->bars[landing/16].harmony : jam_resolve(&set->harmony,set->root,landing/16);
    int target = chord_degree(set,chord,octave*size - (int)((b>>5)%size),ceiling);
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

/* A repeated rhythm makes the riff identifiable even when its answer changes pitch. */
static void riff_phrase(JamLeadPhrase *phrase, const JamSet *set, const JamTake *keys, unsigned variation) {
    static const uint8_t rhythms[][2] = {{6,10},{2,8},{4,10},{6,8}};
    const uint8_t *p = set->parts;
    unsigned a = scramble(set->opening), b = scramble(set->ending + variation);
    unsigned mask = jam_scale_mask(&set->harmony);
    int size = jam_scale_size(mask), ceiling = size*p[LEAD_RANGE];
    const uint8_t *rhythm = rhythms[a%4];
    int start = 2*((a>>4)%3);
    int recall = 32 + 2*((b>>6)%3);
    int echo = p[LEAD_REST] < 48 ? 28 : 22;
    int echo_end = echo == 28 ? 36 : 28;
    int hold = 12+3*p[LEAD_LENGTH];
    if (p[LEAD_REST] < 48 && recall < echo_end && recall*24 < echo*24+hold)
        recall = echo_end;

    int base = (1+(a>>8)%size) % (ceiling+1);
    int stride = 1 + p[LEAD_LEAP]*(1+(int)((a>>16)%size))/64;
    int direction = (a & 0x100) ? -1 : 1;
    int middle = reflect(base + direction*stride,ceiling);
    int last = reflect(middle + ((a & 0x80) ? -direction : direction)*stride,ceiling);
    if ((a & 0x30)==0x30) middle = base;
    int pivot_step = recall+rhythm[1];
    JamChord chord = keys ? keys->bars[pivot_step/16].harmony
                          : jam_resolve(&set->harmony,set->root,pivot_step/16);
    int pivot = chord_degree(set,chord,last,ceiling);

    /* Land on the global tonic, or leave an occasional phrase open on the fourth.
       The chord gets a vote on the preceding pivot, including over a borrowed bass. */
    int octave = p[LEAD_RANGE] - (int)((b>>16)%p[LEAD_RANGE]);
    int target = octave*size;
    if ((b&3)==1 && size>1) {
        int fourth = jam_scale_size(mask & 0x3f)-1;
        target = (octave-1)*size+fourth;
    }
    int landing = pivot_step+8+2*((b>>12)%3);
    int steps[] = {start,start+rhythm[0],start+rhythm[1],echo,
                   recall,recall+rhythm[0],pivot_step,landing-6,landing-2,landing};
    int approach = target < 2 || ((b & 8) && target+2 <= ceiling) ? 1 : -1;
    int degrees[] = {base,middle,last,middle,base,middle,pivot,
                     reflect(target+2*approach,ceiling),reflect(target+approach,ceiling),target};
    const uint8_t accents[] = {101,78,94,72,101,78,95,84,91,108};
    phrase->count = 0;
    for (int i=0; i<10; ++i) {
        if (i==3 && p[LEAD_REST]>=80) continue;
        int end = i==2 ? (p[LEAD_REST]>=80 ? 30 : echo) :
                  i==3 ? echo_end : i==9 ? 64 : steps[i+1];
        int gate = (i==2 || i==3 || i==9) ? hold : 9+p[LEAD_LENGTH];
        if (gate > (end-steps[i])*24) gate = (end-steps[i])*24;
        phrase->notes[phrase->count++] = (JamEvent){steps[i]*24,gate,LEAD,
            60+set->root+pitch(mask,size,degrees[i]),accents[i],0};
    }
}

void jam_lead_plan(JamLeadPhrase *phrase, const JamSet *set, const JamTake *keys, uint32_t variation) {
    if (set->version == 4) legacy_phrase(phrase,set,keys,variation);
    else riff_phrase(phrase,set,keys,variation);
}

void jam_lead_generate(int ending_only) {
    uint32_t flags = jam_guard();
    if (!ending_only) ++jam_set.opening;
    ++jam_set.ending;
    if (!ending_only || jam_set.version != 4) jam_require_version(RIFF_VERSION);
    jam_dirty |= 4;
    jam_unguard(flags);
}

void jam_lead_toggle(void) { jam_part_knob(LEAD_ON,!jam_lead_enabled()); }
