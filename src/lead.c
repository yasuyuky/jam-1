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

typedef struct { const JamTake *keys; int start_bar; } LeadBacking;

static int repeat_ticks(int ticks, int repeat) {
    if (repeat == REPEAT_HALF) return ticks/2;
    return repeat == REPEAT_DOUBLE ? ticks*2 : ticks;
}

static JamChord backing_chord(const JamSet *set, LeadBacking backing, int step) {
    int position = backing.start_bar*16 + repeat_ticks(step,set->parts[LEAD_REPEAT]);
    int slot = position/16 % 4, late = position%16 >= 8;
    if (backing.keys) {
        const JamBar *bar = &backing.keys->bars[slot];
        return late && bar->turn.enabled ? bar->turn.chord : bar->harmony;
    }
    return jam_resolve(&set->harmony,set->root,slot == 3 && late ? 4 : slot);
}

static void legacy_phrase(JamLeadPhrase *phrase, const JamSet *set, LeadBacking backing, uint32_t variation) {
    const uint8_t *p = set->parts;
    unsigned a = scramble(set->opening), b = scramble(set->ending + variation);
    unsigned mask = jam_scale_mask(&set->harmony);
    int size = jam_scale_size(mask), ceiling = size * p[LEAD_RANGE];
    int landing = 46 + 2*(b % 7);
    int octave = p[LEAD_RANGE] - (int)((b >> 16) % p[LEAD_RANGE]);
    JamChord chord = backing_chord(set,backing,landing);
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
static void riff_phrase(JamLeadPhrase *phrase, const JamSet *set, LeadBacking backing, unsigned variation) {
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
    JamChord chord = backing_chord(set,backing,pivot_step);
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

/* Offsets are in sixteenths, pitches in scale degrees. The accent belongs to
   the figure so an answer can change register and still sound related. */
typedef struct {
    uint8_t count, entry, offset[4], accent[4];
    int8_t contour[4];
} Motif;

static const Motif motifs[] = {
    {3, 0, {0,6,10},  {101,78,94},    {0,1,2}},
    {4, 2, {0,2,6,10},{96,72,103,82}, {0,0,0,2}},
    {3,14, {0,2,6},   {76,109,88},    {0,3,2}},
    {3, 4, {0,8,12},  {105,83,78},    {2,1,0}},
    {2, 6, {0,8},     {86,101},       {0,-1}}
};

static void lead_event(JamLeadPhrase *phrase, int step, int end, int gate, int note, int velocity) {
    if (gate > (end-step)*24) gate = (end-step)*24;
    phrase->notes[phrase->count++] = (JamEvent){step*24,gate,LEAD,note,velocity,0};
}

enum { REPRISE, SEQUENCE, INVERSION, FRAGMENT };

/* Fit the whole opening in range so hitting the ceiling cannot invert a leap. */
static void voice_motif(const Motif *m, int base, int stretch, int ceiling, int degrees[4]) {
    int low=0, high=0;
    for (int i=0; i<m->count; ++i) {
        degrees[i] = m->contour[i]*stretch;
        if (degrees[i] < low) low = degrees[i];
        if (degrees[i] > high) high = degrees[i];
    }
    if (base+high > ceiling) base = ceiling-high;
    if (base+low < 0) base = -low;
    int span = high-low;
    for (int i=0; i<m->count; ++i)
        degrees[i] = span <= ceiling ? base+degrees[i] : ((degrees[i]-low)*ceiling+span/2)/span;
}

enum { STATEMENT, SUSTAIN, ANTICIPATE, RESOLVE };

static void riff_answer(JamLeadPhrase *phrase, const JamSet *set, LeadBacking backing,
                        int last_degree, unsigned stage) {
    unsigned b = scramble(set->ending), mask = jam_scale_mask(&set->harmony);
    int size = jam_scale_size(mask), range = set->parts[LEAD_RANGE];
    int root = 60 + set->root, length = set->parts[LEAD_LENGTH];
    int recall = 32 + 2*((b>>6)%3);
    JamEvent tail = phrase->notes[phrase->count-1];
    if (recall*24 < tail.tick+tail.length) recall = 36;
    int second = recall+(phrase->notes[1].tick-phrase->notes[0].tick)/24;
    int pivot = second+2+2*((b>>10)&1);
    int landing = pivot+6+2*(set->ending%3);
    int upper = size*(1+(int)((b>>16)%range));
    int fifth = jam_scale_size(mask & 0xff)-1;
    int open_degree = fifth && !(set->ending & 1) ? fifth : size-1;
    int open = upper-size+open_degree;
    int next = stage == ANTICIPATE ? 46 : pivot;
    lead_event(phrase,recall,second,phrase->notes[0].length,phrase->notes[0].note,phrase->notes[0].velocity);
    lead_event(phrase,second,next,phrase->notes[1].length,phrase->notes[1].note,phrase->notes[1].velocity);

    /* Leave bar four open after a pickup tied across its downbeat. */
    if (stage == ANTICIPATE) {
        lead_event(phrase,46,64,48+9+length,root+pitch(mask,size,open),103);
        return;
    }
    JamChord chord = backing_chord(set,backing,pivot);
    int degree = chord_degree(set,chord,last_degree,size*range);
    lead_event(phrase,pivot,landing-4,9+length,root+pitch(mask,size,degree),94);
    if (stage == RESOLVE) {
        int approach = upper>=2 ? upper-2 : 0;
        lead_event(phrase,landing-4,landing-2,9+length,root+pitch(mask,size,approach),84);
        lead_event(phrase,landing-2,landing,9+length,root+pitch(mask,size,upper-1),91);
        lead_event(phrase,landing,64,12+3*length,root+pitch(mask,size,upper),108);
    } else {
        int gate = stage == SUSTAIN ? 57+3*length : 9+length;
        lead_event(phrase,landing,64,gate,root+pitch(mask,size,open),98);
    }
}

static void develop_phrase(JamLeadPhrase *phrase, const JamSet *set, LeadBacking backing, unsigned variation) {
    unsigned a = scramble(set->opening);
    /* Consecutive SEL presses visit every figure; pitch and placement still vary by seed. */
    const Motif *m = &motifs[set->opening % (sizeof motifs / sizeof motifs[0])];
    const uint8_t *p = set->parts;
    unsigned mask = jam_scale_mask(&set->harmony);
    int size = jam_scale_size(mask), ceiling = size*p[LEAD_RANGE];
    int base = 1+(int)((a>>8)%ceiling), root = 60+set->root;
    int stretch = 1+p[LEAD_LEAP]*(1+(int)((a>>16)%size))/64;
    int degrees[4];
    voice_motif(m,base,stretch,ceiling,degrees);

    int entry = m->entry;
    if (entry < 14) entry += 2*((a>>6)&1);
    int short_gate = 9+p[LEAD_LENGTH], hold = 12+3*p[LEAD_LENGTH];
    int echo = p[LEAD_REST] < 48 ? 28 : 24;
    int echo_end = echo == 28 ? 36 : 30;
    int rest = p[LEAD_REST] >= 80;
    phrase->count = 0;
    for (int i=0; i<m->count; ++i) {
        int last = i+1 == m->count;
        int end = last ? (rest ? 30 : echo) : entry+m->offset[i+1];
        int step = entry+m->offset[i];
        int gate = last || end-step >= 8 ? hold : short_gate;
        lead_event(phrase,step,end,gate,root+pitch(mask,size,degrees[i]),m->accent[i]);
    }
    if (!rest)
        lead_event(phrase,echo,echo_end,hold,root+pitch(mask,size,degrees[1]),72);

    if (set->version != MOTIF_VERSION) {
        riff_answer(phrase,set,backing,degrees[m->count-1],variation);
        return;
    }
    unsigned b = scramble(set->ending+variation);
    int reply = (set->ending+variation)%4;
    int first = reply == FRAGMENT ? m->count-2 : 0;
    int recall = 32 + 2*((b>>6)%3) + (reply == FRAGMENT ? 4 : 0);
    JamEvent tail = phrase->notes[phrase->count-1];
    /* Keep the entire opening gate, even for an answer requested mid-sustain. */
    if (recall*24 < tail.tick+tail.length) recall = echo_end;
    int pivot_step = recall+m->offset[m->count-1]-m->offset[first];
    JamChord chord = backing_chord(set,backing,pivot_step);
    int move = (b & 1) ? 2 : -2;
    int landing = pivot_step+8+2*((b>>12)%3);
    int target = size*(p[LEAD_RANGE]-(int)((b>>16)%p[LEAD_RANGE]));
    if ((b&3)==1 && size>1) target += jam_scale_size(mask & 0x3f)-1-size;
    if (reply == INVERSION && (b & 4) && target >= size && target%size == 0) target -= size;
    for (int i=first; i<m->count; ++i) {
        int step = recall+m->offset[i]-m->offset[first];
        int degree = degrees[i];
        if (reply == SEQUENCE) degree = reflect(degree+move,ceiling);
        if (reply == INVERSION) degree = reflect(2*degrees[0]-degree,ceiling);
        int last = i+1 == m->count;
        if (last) degree = chord_degree(set,chord,degree,ceiling);
        int end = last ? landing-6 : recall+m->offset[i+1]-m->offset[first];
        lead_event(phrase,step,end,short_gate,root+pitch(mask,size,degree),m->accent[i]);
    }

    int approach = target < 2 || ((b & 8) && target+2 <= ceiling) ? 1 : -1;
    int neighbor = reflect(target+approach,ceiling);
    int approach_step = reply == INVERSION ? landing-4 : landing-2;
    if (reply != FRAGMENT)
        lead_event(phrase,landing-6,approach_step,short_gate,root+pitch(mask,size,reflect(target+2*approach,ceiling)),84);
    lead_event(phrase,approach_step,landing,hold,root+pitch(mask,size,neighbor),91);
    lead_event(phrase,landing,64,reply == FRAGMENT ? short_gate : hold,root+pitch(mask,size,target),108);
}

static JamMotif draft;
static int learning, held_note = -1, learn_root, learn_bpm;
static uint32_t first_ms, held_ms;

void jam_learn_cancel(void) {
    if (learning && held_note >= 0 && !jam_playing) jam_release_lead();
    held_note = -1;
    learning = 0;
}

void jam_learn_begin(void) {
    jam_learn_cancel();
    draft = (JamMotif){0};
    learn_root = jam_set.root;
    learn_bpm = jam_set.bpm;
    learning = 1;
}

int jam_learn_count(void) { return learning ? draft.count : -1; }

static int sixteenths(uint32_t elapsed) {
    if (elapsed > 30000) return 32;
    return (elapsed*learn_bpm + 7500)/15000;
}

void jam_learn_key(int note, int down, uint32_t ms) {
    if (!learning || note < 48 || note > 84) return;
    if (held_note >= 0 && (down || note == held_note)) {
        int i = draft.count-1, gate = sixteenths(ms-held_ms);
        draft.gate[i] = gate < 1 ? 1 : gate > 32-draft.step[i] ? 32-draft.step[i] : gate;
        held_note = -1;
        if (!jam_playing) jam_release_lead();
    }
    if (!down || draft.count == 4) return;
    int i = draft.count;
    if (!i) first_ms = ms;
    int step = sixteenths(ms-first_ms);
    if (i && step <= draft.step[i-1]) step = draft.step[i-1]+1;
    if (step >= 32) return;
    if (i && draft.gate[i-1] > step-draft.step[i-1]) draft.gate[i-1] = step-draft.step[i-1];
    draft.pitch[i] = note-learn_root;
    draft.step[i] = step;
    draft.gate[i] = 1;
    ++draft.count;
    held_note = note;
    held_ms = ms;
    if (!jam_playing) {
        static const uint8_t patches[] = {2,2,3,4,5,PATCH_BELL,PATCH_REED,PATCH_MALLET};
        JamBar bar = {.lead = {patches[jam_set.parts[LEAD_SOUND]],jam_set.parts[LEAD_LEVEL],jam_set.parts[LEAD_BRIGHT],0}};
        jam_note(&(JamEvent){0,2*BAR,LEAD,note,96,0},&bar);
    }
}

int jam_learn_finish(void) {
    if (!learning || draft.count < 2) return JAM_EMPTY;
    uint32_t flags = jam_guard();
    jam_learn_cancel();
    jam_lead_generate(0);
    jam_set.motif = draft;
    jam_set.parts[LEAD_ON] = 1;
    jam_unguard(flags);
    return JAM_OK;
}

static void learned_phrase(JamLeadPhrase *phrase, const JamSet *set, LeadBacking backing, unsigned stage) {
    const JamMotif *m = &set->motif;
    unsigned mask = jam_scale_mask(&set->harmony);
    int size = jam_scale_size(mask);
    phrase->count = 0;
    for (int pass=0; pass<2; ++pass) {
        for (int i=0; i<m->count; ++i) {
            int semitone = m->pitch[i];
            int step = pass*32 + m->step[i], gate = m->gate[i]*24;
            if (pass && i == m->count-1) {
                int degree = (semitone/12)*size + jam_scale_size(mask & ((2u << (semitone%12))-1))-1;
                int motion = (int)((set->ending+stage)%5)-2;
                degree = chord_degree(set,backing_chord(set,backing,step),degree+motion,8*size);
                semitone = pitch(mask,size,degree);
                if ((set->ending+stage)&1) gate += 96;
            }
            int end = i+1 < m->count ? pass*32+m->step[i+1] : (pass+1)*32;
            lead_event(phrase,step,end,gate,set->root+semitone,i ? 86 : 101);
        }
    }
}

static void plan_pass(JamLeadPhrase *phrase, const JamSet *set, LeadBacking backing, uint32_t variation) {
    if (set->motif.count) learned_phrase(phrase,set,backing,variation);
    else if (set->version == 4) legacy_phrase(phrase,set,backing,variation);
    else if (set->version == RIFF_VERSION) riff_phrase(phrase,set,backing,variation);
    else develop_phrase(phrase,set,backing,variation);
    for (int i=0; i<phrase->count; ++i) {
        JamEvent *e = &phrase->notes[i];
        e->tick = backing.start_bar*BAR + repeat_ticks(e->tick,set->parts[LEAD_REPEAT]);
        e->length = repeat_ticks(e->length,set->parts[LEAD_REPEAT]);
        if (!e->length) e->length = 1;
    }
}

void jam_lead_plan(JamLeadPhrase *phrase, const JamSet *set, const JamTake *keys,
                   uint32_t variation, uint32_t second_variation) {
    plan_pass(phrase,set,(LeadBacking){keys,0},variation);
    if (set->parts[LEAD_REPEAT] == REPEAT_HALF) {
        JamLeadPhrase second;
        plan_pass(&second,set,(LeadBacking){keys,2},second_variation);
        for (int i=0; i<second.count; ++i) phrase->notes[phrase->count++] = second.notes[i];
    }
}

void jam_lead_toggle(void) { jam_part_knob(LEAD_ON,!jam_lead_enabled()); }
