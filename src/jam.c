#include "jam.h"

JamSet jam_set JAM_POOL;
uint32_t jam_bar;
uint16_t jam_tick;
uint8_t jam_playing, jam_dirty, jam_locks, jam_tempo;
int jam_mode, jam_pending, jam_source;
enum { NO_QUEUE = -2, NO_NOTE = 128, HISTORY = 9, CARRIES = 13 };
enum { RIFF_REPEAT, RIFF_REST, RIFF_OCTAVE, RIFF_APPROACH };
typedef struct {
    JamBar state;
    JamEvent notes[MAX_EVENTS], carry[CARRIES];
    uint16_t count;
    uint8_t ncarry, overflow, pinned, cut, lead_cut;
} HistoryBar;

static HistoryBar history[HISTORY] JAM_POOL;
static uint8_t recent[5], filled, phrase_bar, order_pos, style, bass_ending;
static uint32_t next_tick, random_state;
static unsigned cursor, bass_steps;
#ifdef JAM_TRACE
void jam_trace(const JamEvent *e, const JamBar *bar);
#endif
static JamBar current;
static JamHarmony live_harmony;
static uint8_t live_root, bar_swing;

static const JamTake *playing_take;
static JamLeadPhrase lead_phrase;
static uint32_t lead_until, ping_until, window_variation;
static int lead_window, planned_repeat, double_pending;
static unsigned lead_cursor;
static uint8_t lead_locked, lead_present;
static uint32_t lead_opening, lead_ending;
static uint8_t lead_motion, lead_cycle_active;
static uint16_t lead_room[16];
static uint16_t lead_accents;
static uint8_t next_lead[16], ping_note, shell_low;
static uint8_t pending_cue, bar_cue;
static struct {
    uint32_t last_tick, spacing, due;
    uint8_t count, first, last, answered;
    JamEvent second;
} reply;

typedef struct { uint16_t bass[2], chord, kick, snare; uint8_t bass_gate; } Feel;
static const Feel feels[] = {
    [FEEL_CLASSIC] = {{0x1489,0x4509},0,0,0,0},
    [FEEL_HALF] = {{0x1001,0x0401},0x0410,0x0401,0x0100,156},
    [FEEL_FUNK] = {{0x2489,0x4921},0x4444,0x0481,0x1010,20},
    [FEEL_DANCE] = {{0x4444,0x4444},0x1010,0x1111,0x1010,38}
};

static const JamTake *display_take(void) {
    if (jam_mode == JAM_LIVE) return 0;
    if (jam_playing) return playing_take;
    return jam_take(jam_mode == JAM_SET && jam_set.count ? jam_set.order[0] : jam_mode);
}

int jam_chord_info(int slot) {
    if (slot < -1 || slot > 4) return -1;
    const JamTake *take = slot == -1 ? display_take() : 0;
    JamChord c = jam_playing && slot == -1 ? current.harmony : take ? take->bars[0].harmony
        : jam_resolve(&jam_set.harmony, jam_set.root, slot < 0 ? 0 : slot);
    if (slot == -1 && jam_playing && current.turn.enabled && jam_tick >= BAR/2) c = current.turn.chord;
    return c.root | (c.quality << 4) | (c.extension << 8);
}

int jam_phrase_slot(void) { return jam_playing ? phrase_bar : -1; }

int jam_sounding_key(void) {
    const JamTake *take = display_take();
    const JamBar *bar = jam_playing ? &current : take ? &take->bars[0] : 0;
    return bar ? bar->key_root + 16 * bar->scale : jam_set.root + 16 * jam_set.harmony.scale;
}

int jam_harmony_pending(void) {
    if (!jam_playing) return 0;
    if (jam_mode != JAM_LIVE) return 2;
    JamTurn a = live_harmony.turn, b = jam_set.harmony.turn;
    if (a.enabled != b.enabled || (a.enabled && (a.chord.root != b.chord.root ||
        a.chord.quality != b.chord.quality || a.chord.extension != b.chord.extension))) return 1;
    if ((live_harmony.scale == CUSTOM_SCALE && live_harmony.custom_mask != jam_set.harmony.custom_mask) ||
        live_root != jam_set.root || live_harmony.scale != jam_set.harmony.scale ||
        live_harmony.melody != jam_set.harmony.melody || live_harmony.walk != jam_set.harmony.walk)
        return 1;
    for (int i = 0; i < 4; ++i) {
        JamSlot a = live_harmony.slots[i], b = jam_set.harmony.slots[i];
        if (a.type != b.type || a.degree != b.degree || (a.type == WRITTEN &&
            (a.written.root != b.written.root || a.written.quality != b.written.quality ||
             a.written.extension != b.written.extension))) return 1;
    }
    return 0;
}

int jam_played_chord(int slot) {
    if ((unsigned)slot >= 4) return -1;
    const JamTake *take = display_take();
    if (!take && (jam_locks & (1u<<KEYS))) take = jam_take(jam_source);
    if (!take && !jam_playing) return jam_chord_info(slot);
    int late = jam_playing && slot == phrase_bar && jam_tick >= BAR/2;
    JamChord c = take ? (late && take->bars[slot].turn.enabled ? take->bars[slot].turn.chord : take->bars[slot].harmony)
                      : jam_resolve(&live_harmony,live_root,slot == 3 && late ? 4 : slot);
    return c.root | (c.quality << 4) | (c.extension << 8);
}
static int resume_source;
static uint8_t applied[4];
static uint8_t live_parts[PART_CONTROLS];
static uint16_t bar_drums[LANES];
static uint8_t pitch_strip[3][16];
static const int drum_notes[LANES] = {36,38,46,42,39};

static unsigned step_hash(unsigned seed, unsigned step) {
    unsigned v = seed * 2654435761u + step * 2246822519u;
    v ^= v >> 16;
    return (v * 3266489917u) >> 24;
}

static uint16_t drum_pattern(int lane, int phrase, int pulse, int energy, unsigned riff, int arrangement, int feel, int cue) {
    const uint8_t *lane_ctrl = &jam_set.parts[LANE_BASE + lane*L_PARAMS];
    int density = jam_set.parts[KIT_DENSITY] + lane_ctrl[L_DENSITY] - 128;
    int variation = (jam_set.parts[KIT_VAR] + lane_ctrl[L_VAR]) / 2;
    int fill = phrase == 3 && arrangement == 3 && energy >= 48;
    uint16_t mask = 0;
    for (int i = 0; i < 16; ++i) {
        int beat = i % 4, base;
        if (lane == KICK)
            base = i == 0 || (pulse >= 80 ? !beat : ((riff >> i) & 1) && (i == 7 || i == 10));
        else if (lane == SNARE)
            base = i == 4 || i == 12 || (fill && (i == 13 || i == 14));
        else if (lane == CLAP)
            base = fill && i == 15;
        else {
            int hat = (i%2 == 0 && (energy >= 28 || beat == 2)) || (energy > 94 && beat == 3);
            int open = jam_set.parts[DRUM_HATS] == HATS_OPEN ||
                       (jam_set.parts[DRUM_HATS] == HATS_AUTO && energy > 80 && beat == 2);
            base = hat && ((lane == OPEN_HAT) == open);
        }
        if (feel && lane == KICK) base = (feels[feel].kick >> i) & 1;
        if (feel && lane == SNARE) base = ((feels[feel].snare >> i) & 1) || (fill && i >= 13 && i <= 14);
        unsigned seed = jam_set.lane_seed[lane];
        int chance = base ? 256 : 0;
        if (seed || variation > 32)
            chance += base ? -(24 + variation/2) : 16 + variation/2;
        chance += density * 2;
        if ((int)step_hash(seed + (lane+1)*17u + (variation ? arrangement*3u : 0u),i) < chance)
            mask |= 1u << i;
    }
    if (cue == CUE_BREAK) return 0;
    if (cue == CUE_FILL && lane == SNARE) mask |= 0x7000;
    if (cue == CUE_FILL && lane == CLAP) mask |= 0x8000;
    return (mask & ~jam_set.pins[lane]) | jam_set.hits[lane];
}

static uint16_t preview_lane(int lane) {
    int live = jam_playing && jam_mode == JAM_LIVE;
    return drum_pattern(lane, live ? phrase_bar : 0, jam_knobs[PULSE], jam_knobs[ENERGY],
                        live ? bass_steps : 0x1489u, live ? style : 0,jam_set.parts[BAND_FEEL],CUE_NONE);
}

int jam_drum_mask(int lane, int view) {
    if ((unsigned)lane >= LANES) return 0;
    if (view == 2) return jam_set.pins[lane];
    if (view == 3) return jam_set.hits[lane];
    if (view == 0 && jam_playing) return bar_drums[lane];
    if (!view && display_take()) {
        const JamTake *take = display_take();
        unsigned mask = 0;
        for (int n = 0; n < take->count && take->events[n].tick < BAR; ++n) {
            JamEvent e = take->events[n];
            if (e.part == DRUMS && e.note == drum_notes[lane]) mask |= 1u << (e.tick / 24);
        }
        return mask;
    }
    uint16_t mask = preview_lane(lane);
    if (!view && (lane == OPEN_HAT || lane == CLOSED_HAT)) {
        uint16_t open_priority = jam_set.hits[OPEN_HAT] & ~jam_set.hits[CLOSED_HAT];
        if (lane == OPEN_HAT) mask &= ~(preview_lane(CLOSED_HAT) & ~open_priority);
        else mask &= ~(preview_lane(OPEN_HAT) & open_priority);
    }
    return mask;
}

int jam_pitch_step(int part, int step) {
    if ((unsigned)part >= 3 || (unsigned)step >= 16) return 0;
    if (jam_playing) return pitch_strip[part][step];
    const JamTake *take = display_take();
    int note = 0;
    if (take) {
        for (int i = 0; i < take->count && take->events[i].tick < BAR; ++i) {
            JamEvent e = take->events[i];
            if (e.tick / 24 == step && (part == 0 ? e.part == BASS : e.part == KEYS && e.ping == part-1)
                && e.note > note) note = e.note;
        }
    }
    return note;
}

void jam_drum_step(int lane, int step, int release) {
    if ((unsigned)lane >= LANES || (unsigned)step >= 16) return;
    uint16_t bit = 1u << step;
    uint32_t flags = jam_guard();
    if (release) {
        jam_set.pins[lane] &= ~bit;
        jam_set.hits[lane] &= ~bit;
    } else {
        unsigned old = preview_lane(lane);
        jam_set.pins[lane] |= bit;
        jam_set.hits[lane] = (jam_set.hits[lane] & ~bit) | (~old & bit);
    }
    jam_require_version(2);
    jam_dirty |= 4;
    jam_unguard(flags);
}

static void roll_drums(int lane) {
    for (int i=0; i<LANES; ++i)
        if (lane < 0 || lane == i) ++jam_set.lane_seed[i];
}

static void roll_lead(int ending_only) {
    double_pending = 0;
    if (!ending_only) {
        ++jam_set.opening;
        jam_set.motif = (JamMotif){0};
    }
    ++jam_set.ending;
    if (!ending_only || jam_set.version < 4) jam_require_version(RIFF_CYCLE_VERSION);
}

void jam_drum_generate(int lane) {
    if (lane < -1 || lane >= LANES) return;
    uint32_t flags = jam_guard();
    roll_drums(lane);
    jam_require_version(2);
    jam_dirty |= 4;
    jam_unguard(flags);
}

void jam_lead_generate(int ending_only) {
    uint32_t flags = jam_guard();
    roll_lead(ending_only);
    jam_dirty |= 4;
    jam_unguard(flags);
}

void jam_generate(int progression) {
    uint32_t flags = jam_guard();
    if (progression) jam_walk_progression(&jam_set.harmony);
    else {
        ++jam_set.harmony.melody;
        if (!(jam_locks & (1u<<LEAD))) roll_lead(0);
    }
    jam_require_version(2);
    jam_dirty |= 4;
    jam_unguard(flags);
}

int jam_groove_generate(int band, int *start_bar) {
    const unsigned pitched = (1u<<BASS) | (1u<<KEYS);
    const unsigned lead = 1u<<LEAD;
    const unsigned target = band ? (1u<<DRUMS) | pitched | lead : lead;
    uint32_t flags = jam_guard();
    unsigned unlocked = target & ~jam_locks;
    if (!unlocked) {
        jam_unguard(flags);
        return JAM_LOCKED;
    }
    if (unlocked & lead) {
        roll_lead(0);
        if (!band) jam_set.parts[LEAD_ON] = 1;
    }
    if (unlocked & (1u<<DRUMS)) roll_drums(-1);
    if (unlocked & (1u<<KEYS)) jam_walk_progression(&jam_set.harmony);
    if (unlocked & pitched) ++jam_set.harmony.melody;
    jam_require_version(2);
    jam_dirty |= 4;
    /* Cue bar one on the running clock. A queued take keeps its downbeat. */
    if (jam_playing && jam_mode == JAM_LIVE && jam_pending == NO_QUEUE)
        jam_queue(JAM_LIVE);
    if (start_bar)
        *start_bar = jam_mode != JAM_LIVE || jam_pending >= 0 ? -1 : jam_playing ? (int)jam_bar+1 : 0;
    jam_unguard(flags);
    return JAM_OK;
}

static void plot_event(JamEvent e, int step) {
    if (e.part == BASS || e.part == KEYS) {
        int row = e.part == BASS ? 0 : e.ping ? 2 : 1;
        if (pitch_strip[row][step] < e.note) pitch_strip[row][step] = e.note;
    }
}

static uint8_t limit(int v) { return v < 0 ? 0 : v > 127 ? 127 : (uint8_t)v; }

const JamTake *jam_take(int slot) {
    return (unsigned)slot < 2 && jam_set.used[slot] ? &jam_set.takes[jam_set.slot[slot]] : 0;
}

void jam_reset_transport(void) {
    jam_learn_cancel();
    jam_stop();
    jam_bar = 0;
    jam_tick = 0;
    jam_mode = JAM_LIVE;
    jam_source = resume_source = JAM_LIVE;
    playing_take = 0;
    jam_pending = NO_QUEUE;
    jam_locks = 0;
    filled = 0;
    jam_release();
}

void jam_require_version(unsigned version) {
    if (jam_set.version < version) jam_set.version = version;
}

void jam_init(void) {
    jam_set = (JamSet){.name = "Evening Jam", .bpm = 104, .root = 2, .slot = {0, 1}, .version = 2};
    jam_editor_defaults(&jam_set);
    jam_dirty = 0;
    jam_tempo = jam_set.bpm;
    jam_sound_init();
    jam_reset_transport();
}

void jam_mix_seed(uint32_t entropy) { jam_set.seed ^= entropy; }

void jam_stop(void) {
    pending_cue = bar_cue = CUE_NONE;
    reply.count = reply.due = 0;
    jam_playing = 0;
    jam_pending = NO_QUEUE;
    jam_release();
}

int jam_cue(int cue) {
    if (cue != CUE_BREAK && cue != CUE_FILL) return JAM_INVALID;
    uint32_t flags = jam_guard();
    int live = jam_playing && jam_mode == JAM_LIVE && jam_pending < 0;
    if (live) pending_cue = cue;
    jam_unguard(flags);
    return live ? JAM_OK : JAM_WAIT;
}

void jam_start(int mode) {
    if (mode == JAM_SET && !jam_set.count)
        return;
    if ((unsigned)mode < 2 && !jam_take(mode))
        return;
    jam_stop();
    filled = 0;
    next_tick = lead_until = ping_until = 0;
    double_pending = lead_window = 0;
    jam_bar = jam_tick = order_pos = phrase_bar = style = 0;
    bass_ending = RIFF_REPEAT;
    random_state = jam_set.seed;
    jam_mode = mode;
    if (mode >= 0)
        jam_source = mode == JAM_SET ? jam_set.order[0] : mode;
    for (int k = 0; k < 4; ++k)
        applied[k] = jam_knobs[k];
    jam_tempo = jam_set.bpm;
    jam_audio_clock_reset();
    jam_playing = 1;
}

int jam_queue(int mode) {
    if (mode < JAM_LIVE || mode > 1)
        return JAM_INVALID;
    if (mode >= 0 && !jam_take(mode))
        return JAM_EMPTY;
    if (!jam_playing) {
        jam_mode = mode;
        if (mode >= 0)
            jam_source = mode;
    } else {
        if (mode == JAM_LIVE)
            resume_source = jam_pending >= 0 ? jam_pending : jam_source;
        jam_pending = mode;
    }
    return JAM_OK;
}

int jam_lock(int part) {
    if (((unsigned)part >= 3 && part != LEAD) || !jam_take(jam_pending >= 0 ? jam_pending : jam_source))
        return JAM_EMPTY;
    jam_locks ^= 1u << part;
    return JAM_OK;
}

void jam_knob(int k, int value) {
    if ((unsigned)k < 4 && jam_knobs[k] != limit(value)) {
        jam_knobs[k] = limit(value);
        jam_require_version(2);
        jam_dirty |= 4;
    }
}

int jam_order(int slot) {
    if (jam_playing)
        return JAM_BUSY;
    if (slot < 0) {
        if (!jam_set.count)
            return JAM_EMPTY;
        --jam_set.count;
    } else {
        if (!jam_take(slot))
            return JAM_EMPTY;
        if (jam_set.count == MAX_ORDER)
            return JAM_FULL;
        jam_set.order[jam_set.count++] = (uint8_t)slot;
    }
    jam_dirty |= 4;
    return JAM_OK;
}

static void remember(HistoryBar *bar, JamEvent event) {
    if (bar->count == MAX_EVENTS)
        bar->overflow = 1;
    else
        bar->notes[bar->count++] = event;
}

static unsigned lock_mask(void) { return jam_mode == JAM_LIVE ? (jam_locks & 7u) | (lead_locked << LEAD) : 7u | (1u << LEAD); }

/* Compute reply windows once per bar. Recorded onsets can fall between grid steps. */
static void plan_lead_space(const JamTake *take) {
    const JamEvent *notes = lead_locked && take ? take->events : lead_phrase.notes;
    int count = lead_locked ? (take ? take->count : 0) : live_parts[LEAD_ON] ? lead_phrase.count : 0;
    int transpose = lead_locked ? 0 : 12*(live_parts[LEAD_REGISTER]-1);
    int first = -1, last = -1;
    for (int i=0; i<count; ++i) {
        if (notes[i].part != LEAD) continue;
        if (first < 0) first = i;
        last = i;
    }
    lead_present = first >= 0;
    int n = first;
    lead_accents = 0;
    for (int step=0; step<16; ++step) {
        int pos = (lead_locked ? 0 : lead_window) + phrase_bar*BAR + step*24 + (step%2 ? bar_swing : 0);
        while (n >= 0 && n <= last && (notes[n].part != LEAD || notes[n].tick < pos)) ++n;
        int upcoming = n >= 0 && n <= last;
        next_lead[step] = upcoming ? notes[n].note+transpose : NO_NOTE;
        lead_room[step] = upcoming ? notes[n].tick-pos : last < 0 ? PHRASE : (lead_locked ? 0 : lead_window)+PHRASE-pos;
        if (upcoming && notes[n].tick == pos && (n == first || n == last))
            lead_accents |= 1u << step;
    }
}

static void sound_event(JamEvent e);

static unsigned lead_variation(unsigned pass, unsigned vary) {
    if (jam_set.version < RIFF_CYCLE_VERSION)
        return pass && step_hash(jam_set.ending,pass) < 2u*vary ? pass : 0;
    if (!lead_cycle_active || lead_opening != jam_set.opening || lead_ending != jam_set.ending)
        lead_motion = 0;
    else
        lead_motion += vary < 64 ? vary : 64;
    lead_opening = jam_set.opening;
    lead_ending = jam_set.ending;
    lead_cycle_active = !lead_locked && jam_set.parts[LEAD_ON];
    /* Each quarter of the byte is one pass of the riff's four-stage cycle. */
    return lead_motion / 64;
}

static void bar_start(int cut) {
    bar_cue = jam_mode == JAM_LIVE ? pending_cue : CUE_NONE;
    pending_cue = CUE_NONE;
    if (cut || bar_cue == CUE_BREAK || !jam_set.parts[KEY_ANSWER] ||
        (jam_locks & (1u<<KEYS))) reply.count = reply.due = 0;
    unsigned free_id = 0;
    for (; free_id < HISTORY; ++free_id) {
        int used = history[free_id].pinned;
        for (int i = 0; i < filled && i < 4; ++i)
            used |= recent[i] == free_id;
        if (!used)
            break;
    }
    HistoryBar *newbar = &history[free_id];
    newbar->count = newbar->overflow = newbar->ncarry = 0;
    int lock = !!(jam_locks & (1u << LEAD));
    newbar->cut = cut;
    int retime = !phrase_bar && planned_repeat != jam_set.parts[LEAD_REPEAT];
    newbar->lead_cut = filled && jam_mode == JAM_LIVE && (lock != lead_locked ||
        (!lock && (retime || live_parts[LEAD_ON] != jam_set.parts[LEAD_ON])));
    if (newbar->lead_cut) {
        reply.count = reply.due = 0;
        lead_until = 0;
        jam_release_lead();
    }
    if (filled) {
        HistoryBar *last = &history[recent[0]];
        for (unsigned i = 0; i < last->ncarry + last->count; ++i) {
            JamEvent e = i < last->ncarry ? last->carry[i] : last->notes[i - last->ncarry];
            if ((e.part == BASS || e.part == KEYS || e.part == LEAD) && e.tick + e.length > BAR) {
                if (cut || (e.part == LEAD && newbar->lead_cut))
                    continue;
                e.length -= BAR - e.tick;
                e.tick = 0;
                if (newbar->ncarry == CARRIES)
                    newbar->overflow = 1;
                else
                    newbar->carry[newbar->ncarry++] = e;
            }
        }
    }
    for (int i = 4; i; --i)
        recent[i] = recent[i - 1];
    recent[0] = (uint8_t)free_id;
    if (filled < 5)
        ++filled;

    lead_locked = lock;
    if (jam_bar == 1 || cut || jam_mode != JAM_LIVE || lock || !jam_set.parts[LEAD_ON])
        lead_cycle_active = 0;
    const JamTake *take = playing_take = jam_take(jam_source);
    if (!phrase_bar && jam_mode == JAM_LIVE) {
        live_harmony = jam_set.harmony;
        live_root = jam_set.root;
        shell_low = 53; /* Start each phrase near F3, including on a repeat. */
        applied[PULSE] = jam_knobs[PULSE];
        applied[VARY] = jam_knobs[VARY];
        int repeat = jam_set.parts[LEAD_REPEAT];
        planned_repeat = repeat;
        unsigned pass = (jam_bar-1)/(2u << repeat);
        lead_window = repeat == REPEAT_DOUBLE && double_pending && !cut ? PHRASE : 0;
        double_pending = repeat == REPEAT_DOUBLE && !lead_window;
        if (!lead_window) window_variation = lead_variation(pass,applied[VARY]);
        unsigned second = repeat == REPEAT_HALF ? lead_variation(pass+1,applied[VARY]) : 0;
        jam_lead_plan(&lead_phrase,&jam_set,(jam_locks & (1u<<KEYS)) ? take : 0,window_variation,second);
        if (applied[VARY]) {
            random_state = random_state * 1664525u + 1013904223u;
            unsigned roll = random_state >> 24;
            bass_ending = roll >= 2u * applied[VARY] ? RIFF_REPEAT
                        : roll % 3u == 0             ? RIFF_REST
                        : roll & 1u                  ? RIFF_OCTAVE
                                                     : RIFF_APPROACH;
            style = ((jam_bar - 1u) / 4u) % 4u;
        }
    }
    bar_swing = jam_set.harmony.swing;
    applied[ENERGY] = jam_knobs[ENERGY];
    applied[ECHO] = jam_knobs[ECHO];
    for (int i=0; i<PART_CONTROLS; ++i) live_parts[i] = jam_set.parts[i];
    current = (JamBar){.patch = {0, 1, 2},
                       .level = {jam_set.parts[DRUM_LEVEL], jam_set.parts[BASS_LEVEL], jam_set.parts[KEY_LEVEL]},
                       .tone = {72, jam_set.parts[BASS_TONE], jam_set.parts[KEY_TONE]},
                       .harmony = jam_resolve(&live_harmony, live_root, phrase_bar),
                       .chord = phrase_bar / 2,
                       .riff_bar = phrase_bar % 2};
    if (phrase_bar == 3) current.turn = live_harmony.turn;
    for (int k = 0; k < 4; ++k)
        current.knobs[k] = applied[k];
    static const uint8_t keys_patch[] = {0, 2, 3, 4, 5, PATCH_BELL, PATCH_REED, PATCH_MALLET};
    static const uint8_t bass_patch[] = {1, 6, 7, PATCH_RUBBER};
    int auto_patch = applied[PULSE] >= 80 ? 5 : style == 2 ? 4 : applied[ENERGY] < 50 ? 3 : 2;
    current.patch[KEYS] = live_parts[KEY_SOUND] ? keys_patch[live_parts[KEY_SOUND]] : auto_patch;
    current.patch[BASS] = bass_patch[live_parts[BASS_SOUND]];
    current.bass_bright = live_parts[BASS_BRIGHT];
    current.lead = (JamLeadSound){keys_patch[live_parts[LEAD_SOUND]],live_parts[LEAD_LEVEL],
                                  live_parts[LEAD_BRIGHT],live_parts[LEAD_ECHO]};
    current.key_root = live_root;
    current.scale = live_harmony.scale;
    current.ping_patch = live_parts[PING_SOUND] ? keys_patch[live_parts[PING_SOUND]] : auto_patch;
    current.ping_tone = live_parts[PING_TONE];
    current.ping_level = live_parts[PING_LEVEL];
    current.ping_echo = live_parts[PING_ECHO];
    const int attacks[] = {BASS_ATTACK,CH_ATTACK,PING_ATTACK};
    const int releases[] = {BASS_RELEASE,CH_RELEASE,PING_RELEASE};
    for (int i=0; i<3; ++i) {
        current.attack[i] = live_parts[attacks[i]];
        current.release[i] = live_parts[releases[i]];
    }
    for (int l=0; l<LANES; ++l) current.kit[l] = live_parts[LANE_BASE+l*L_PARAMS+L_SOUND];
    if (take && lock_mask()) {
        const JamBar *saved = &take->bars[phrase_bar];
        if (jam_mode != JAM_LIVE) {
            current = *saved;
        } else {
            if (lead_locked) current.lead = saved->lead;
            if (jam_locks & (1u << DRUMS)) {
                current.legacy_drums = saved->legacy_drums;
                for (int l=0; l<LANES; ++l) current.kit[l] = saved->kit[l];
            }
            if (jam_locks & (1u << BASS)) {
                current.bass_bright = saved->bass_bright;
                current.attack[0] = saved->attack[0];
                current.release[0] = saved->release[0];
            }
            if (jam_locks & (1u << KEYS)) {
                current.harmony = saved->harmony;
                current.turn = saved->turn;
                current.ping_patch = saved->ping_patch;
                current.ping_tone = saved->ping_tone;
                current.ping_level = saved->ping_level;
                current.ping_echo = saved->ping_echo;
                for (int i=1; i<3; ++i) {
                    current.attack[i] = saved->attack[i];
                    current.release[i] = saved->release[i];
                }
            }
        }
        if (lock_mask() & 7u) {
            current.chord = saved->chord;
            current.riff_bar = saved->riff_bar;
        }
        for (int p = 0; p < 3; ++p)
            if (lock_mask() & (1u << p)) {
                current.patch[p] = saved->patch[p];
                current.level[p] = saved->level[p];
                current.tone[p] = saved->tone[p];
            }
        if (lock_mask() & (1u << KEYS))
            current.knobs[ECHO] = saved->knobs[ECHO];
        if (jam_mode != JAM_LIVE)
            for (int k = 0; k < 4; ++k)
                current.knobs[k] = saved->knobs[k];
    }
    cursor = 0;
    if (take)
        while (cursor < take->count && take->events[cursor].tick < phrase_bar * BAR)
            ++cursor;
    int feel = live_parts[BAND_FEEL];
    bass_steps = feels[feel].bass[live_parts[BASS_RIFF] == 1 ? 0 : current.riff_bar];
    if (live_parts[BASS_RIFF] > 2 && phrase_bar == live_parts[BASS_RIFF]-1) bass_steps ^= 0x0220;
    int shift = live_parts[BASS_SYNC];
    bass_steps = ((bass_steps << shift) | (bass_steps >> (16-shift))) & 65535u;
    for (int i=1; i<16; ++i) {
        int diff = live_parts[BASS_DENSITY] - 64;
        if ((int)step_hash(phrase_bar,i) < (diff < 0 ? -diff : diff)*3) {
            if (diff < 0) bass_steps &= ~(1u << i);
            else bass_steps |= 1u << i;
        }
    }
    if (bass_ending == RIFF_REST)
        bass_steps &= 0x0fffu;
    if (take && (lock_mask() & (1u << BASS))) {
        bass_steps = 0;
        for (unsigned n = cursor; n < take->count; ++n) {
            const JamEvent *e = &take->events[n];
            if (e->tick >= (phrase_bar + 1u) * BAR)
                break;
            if (e->part == BASS)
                bass_steps |= 1u << ((e->tick % BAR) / 24);
        }
    }
    for (int l=0; l<LANES; ++l)
        bar_drums[l] = lock_mask() & (1u<<DRUMS) ? 0 :
            drum_pattern(l,phrase_bar,current.knobs[PULSE],current.knobs[ENERGY],bass_steps,style,feel,bar_cue);
    uint16_t both = bar_drums[OPEN_HAT] & bar_drums[CLOSED_HAT];
    uint16_t open_wins = both & jam_set.hits[OPEN_HAT] & ~jam_set.hits[CLOSED_HAT];
    bar_drums[OPEN_HAT] &= ~(both & ~open_wins);
    bar_drums[CLOSED_HAT] &= ~open_wins;
    for (int row=0; row<3; ++row)
        for (int step=0; step<16; ++step) pitch_strip[row][step] = 0;
    if (take && lock_mask())
        for (unsigned n=cursor; n<take->count; ++n) {
            JamEvent e = take->events[n];
            if (e.tick >= (phrase_bar+1u)*BAR) break;
            int step = (e.tick%BAR)/24;
            if (!(lock_mask() & (1u<<e.part))) continue;
            plot_event(e,step);
            if (e.part == DRUMS)
                for (int l=0; l<LANES; ++l)
                    if (drum_notes[l] == e.note) bar_drums[l] |= 1u<<step;
        }
    lead_cursor = 0;
    while (lead_cursor < lead_phrase.count && lead_phrase.notes[lead_cursor].tick < lead_window + phrase_bar*BAR)
        ++lead_cursor;
    if (jam_mode == JAM_LIVE) plan_lead_space(take);
    newbar->state = current;
    jam_sound_bar(&current);
    if (newbar->lead_cut && !cut) {
        const JamEvent *notes = lock && take ? take->events : lead_phrase.notes;
        int count = lock ? (take ? take->count : 0) : live_parts[LEAD_ON] ? lead_phrase.count : 0;
        int pos = (lock ? 0 : lead_window) + phrase_bar*BAR;
        for (int n=0; n<count && notes[n].tick<pos; ++n) {
            JamEvent e = notes[n];
            if (e.part != LEAD || e.tick+e.length <= pos) continue;
            e.length -= pos-e.tick;
            if (!lock) e.note += 12*(live_parts[LEAD_REGISTER]-1);
            sound_event(e);
        }
    }
}

static void sound_event(JamEvent e) {
    if (e.ping) {
        ping_note = e.note;
        ping_until = next_tick + e.length;
    }
    if (e.part == LEAD) {
        lead_until = next_tick + e.length;
        reply.first = reply.last;
        reply.last = e.note;
        reply.spacing = next_tick-reply.last_tick;
        reply.last_tick = next_tick;
        reply.count = reply.count ? 2 : 1;
        reply.answered = 0;
        reply.due = 0;
    }
    if (e.part == CONTROL)
        current.knobs[e.note] = e.velocity;
    e.tick = jam_tick;
    plot_event(e,jam_tick/24);
    remember(&history[recent[0]], e);
    jam_note(&e, &current);
#ifdef JAM_TRACE
    jam_trace(&e, &current);
#endif
}

static void hit(int part, int note, int vel, int length) {
    if (!(lock_mask() & (1u << part)))
        sound_event((JamEvent){jam_tick, (uint16_t)length, part, note, limit(vel), 0});
}

/* A borrowed chord can supply a target between two notes of the live scale. */
static int scale_degree_below(unsigned mask, int pitch) {
    return jam_scale_size(mask & ((2u << pitch) - 1)) - 1;
}

/* Approach the next root by the smallest scale step. On a tie, move toward it. */
static int approach_interval(int root, unsigned mask) {
    int slot = (phrase_bar+1)%4;
    int target = playing_take && (jam_locks & (1u<<KEYS))
        ? playing_take->bars[slot].harmony.root
        : jam_resolve(&live_harmony,live_root,slot).root;
    int pitch = (target-live_root+12)%12;
    for (int distance=1; distance<=6; ++distance) {
        int offset = target >= root ? -distance : distance;
        if (mask & (1u << ((pitch+12+offset)%12))) return target-root+offset;
        if (mask & (1u << ((pitch+12-offset)%12))) return target-root-offset;
    }
    return target-root;
}

static int bass_interval(JamChord chord, int step, unsigned mask) {
    int octave = live_parts[BAND_FEEL] == FEEL_DANCE && step%8 == 6;
    if (step >= 12 && current.riff_bar) {
        int mode = live_parts[BASS_APPROACH];
        int automatic = mode == APPROACH_AUTO && bass_ending == RIFF_APPROACH && !octave;
        int last = !(bass_steps >> (step+1));
        if (last && (mode == APPROACH_ON || automatic)) return approach_interval(chord.root,mask);
        return octave || (mode == APPROACH_AUTO && bass_ending == RIFF_OCTAVE) ? 12 : 0;
    }
    if (octave) return 12;
    int motif = live_harmony.melody;
    int voice = step == 7 || step == 10 ? 2 : 0;
    if (motif && step && ((step + phrase_bar + motif) & 1)) voice = 1 + motif%2;
    if (!voice) return 0;

    /* Keep accents on borrowed chords consonant with the live scale. */
    int root = (chord.root-live_root+12)%12;
    int interval = jam_chord_interval(chord,voice);
    if (mask & (1u << ((root+interval)%12))) return interval;
    int other = jam_chord_interval(chord,voice == 1 ? 2 : 1);
    return mask & (1u << ((root+other)%12)) ? other : 0;
}

static void answer_lead(int room) {
    if (reply.count != 2 || reply.answered || !reply.spacing || next_tick < lead_until) return;
    /* Keep the complete answer inside this rest and this bar's live settings. */
    if (room > BAR-jam_tick) room = BAR-jam_tick;
    if ((unsigned)room <= reply.spacing) return;
    int reverse = live_parts[PING_REPLY] == REPLY_REVERSE;
    int octave = 12*(live_parts[PING_OCT]-1);
    int gate = live_parts[PING_GATE], velocity = live_parts[PING_VELOCITY];
    JamEvent first = {0,gate,KEYS,limit((reverse ? reply.last : reply.first)+octave),velocity,1};
    if (first.length > reply.spacing) first.length = reply.spacing;
    reply.second = (JamEvent){0,gate,KEYS,limit((reverse ? reply.first : reply.last)+octave),velocity,1};
    if (reply.second.length > room-reply.spacing) reply.second.length = room-reply.spacing;
    reply.due = next_tick+reply.spacing;
    reply.answered = 1;
    sound_event(first);
}

static int melody_note(int step, int gate) {
    if (!lead_present) return NO_NOTE;
    int pitch = next_tick < lead_until ? reply.last : NO_NOTE;
    if (lead_room[step] < gate && next_lead[step] < pitch) pitch = next_lead[step];
    if (next_tick < ping_until && ping_note < pitch) pitch = ping_note;
    if (reply.due && reply.due < next_tick+gate && reply.second.note < pitch) pitch = reply.second.note;
    return pitch;
}

/* Keep the third and seventh under the melody. Triads use the root and third. */
static void shell_voicing(JamChord chord, int melody, int notes[2]) {
    int a = chord.extension == TRIAD ? 0 : 1;
    int b = chord.extension == TRIAD ? 1 : 3;
    int low = 48 + (chord.root + jam_chord_interval(chord,a))%12;
    int high = 48 + (chord.root + jam_chord_interval(chord,b))%12;
    if (melody >= 48 && low >= melody) low -= 12;
    if (melody >= 48 && high >= melody) high -= 12;
    if (low > high) {
        int swap = low;
        low = high;
        high = swap;
    }
    /* Choose the inversion with the smaller leap in the lower voice. */
    if (low+12 < melody && shell_low-low > high-shell_low) {
        notes[0] = high;
        notes[1] = low+12;
    } else {
        notes[0] = low;
        notes[1] = high;
    }
    shell_low = notes[0];
}

static void play_chord(JamChord chord, int step, int gate) {
    if (lock_mask() & (1u<<KEYS)) return;
    int voices = live_parts[CH_VOICES];
    int melody = melody_note(step,gate);
    int notes[4];
    if (chord.quality == ROOT_CHORD) voices = 1;
    if (chord.quality == FIFTH_CHORD && voices > 2) voices = 2;
    if (chord.extension == TRIAD && voices > 3) voices = 3;
    if (melody != NO_NOTE) {
        if (voices > 2) voices = 2;
        shell_voicing(chord,melody,notes);
    } else {
        for (int n=0; n<voices; ++n) {
            int voice = chord.extension >= NINTH && n == 0 ? 4 : n;
            notes[n] = 60 + (chord.root + jam_chord_interval(chord,voice))%12;
        }
        if (live_harmony.melody) notes[live_harmony.melody % voices] -= 12;
    }
    for (int n=0; n<voices; ++n) {
        int note = notes[n] + 12*(live_parts[CH_REGISTER]-1);
        if (n < live_parts[CH_INV]) note += 12;
        if (n & 1) note += 12*live_parts[CH_SPREAD];
        hit(KEYS,note,melody == NO_NOTE ? 73+n*3 : 69+n*5,gate);
    }
}

static void play_step(int step) {
    if (bar_cue == CUE_BREAK) return;
    const int energy = current.knobs[ENERGY], pulse = current.knobs[PULSE];
    const int accent = 1 << step;
    const unsigned riff = bass_steps;
    const int feel = live_parts[BAND_FEEL];
    const int fill = step >= 12 && (bar_cue == CUE_FILL || (phrase_bar == 3 && style == 3 && energy >= 48));
    JamChord chord = current.harmony;
    if (current.turn.enabled && step >= 8) chord = current.turn.chord;
    unsigned motif = live_harmony.melody, mask = jam_scale_mask(&live_harmony);
    if ((riff & accent) && !(lock_mask() & (1u<<BASS))) {
        int root = 36 + chord.root + 12*(live_parts[BASS_OCT]-1);
        int gate = feel ? feels[feel].bass_gate : step == 0 ? 61 : 28;
        hit(BASS,root+bass_interval(chord,step,mask),step ? 90 : 114,1+gate*live_parts[BASS_GATE]/64);
    }
    for (int l=0; l<LANES; ++l) {
        if (!(bar_drums[l] & accent)) continue;
        int base = l == KICK ? (step ? 98 : 116) : l == SNARE ? 105 : l == CLAP ? 87 : step%4 ? 69 : 85;
        const uint8_t *ctl = &live_parts[LANE_BASE+l*L_PARAMS];
        int vel = base + ((int)ctl[L_ACCENT]+live_parts[KIT_ACCENT]-128)*(step%4 ? -1 : 1)/4;
        vel = limit(vel) * ctl[L_LEVEL] / 100;
        if (vel) hit(DRUMS,drum_notes[l],vel,16);
    }
    if (!fill && !(riff & accent) && !(style == 2 && energy < 50)) {
        int comp = (step == 2 || step == 6 || (step == 14 && energy >= 60)) && (energy >= 42 || step == 6);
        if (feel) comp = (feels[feel].chord & accent) != 0;
        int density = live_parts[CH_DENSITY]-64;
        if ((int)step_hash(phrase_bar,step) < (density < 0 ? -density : density)*3)
            comp = density > 0;
        if (comp && live_parts[CH_DENSITY] && !(lead_accents & accent)) {
            int length = pulse >= 80 ? 16 : step == 14 && energy < 78 ? 60 : 32;
            if (feel == FEEL_FUNK) length = 16;
            if (feel == FEEL_HALF) length = 72;
            play_chord(chord,step,1+(length-1)*live_parts[CH_GATE]/64);
        } else if (step % (8 >> live_parts[PING_DIV]) == 1 && live_parts[KEY_ANSWER] != ANSWER_OFF) {
            int answer = live_parts[KEY_ANSWER];
            int answer_bar = current.riff_bar && (style == 2 || answer >= ANSWER_MORE);
            if ((answer_bar || answer == ANSWER_MOST) && !(lock_mask() & (1u<<KEYS))) {
                if (live_parts[PING_REPLY]) {
                    answer_lead(lead_room[step]);
                    return;
                }
                int offset = step_hash(motif+phrase_bar,step) < live_parts[PING_VAR] ? 2 : 0;
                int target = chord.root + jam_chord_interval(chord, step < 8 ? 1 : 2);
                int anchor = scale_degree_below(mask, (target - live_root + 12) % 12);
                int degree = (anchor + motif + offset) % jam_scale_size(mask);
                int note = 72 + live_root + jam_scale_note(mask,degree) + 12*(live_parts[PING_OCT]-1);
                int gate = live_parts[PING_GATE];
                if (gate > lead_room[step]) gate = lead_room[step];
                if (gate && next_tick >= lead_until)
                    sound_event((JamEvent){jam_tick,gate,KEYS,note,live_parts[PING_VELOCITY],1});
            }
        }
    }
}

void jam_clock(void) {
    if (!jam_playing)
        return;
    jam_tick = next_tick % BAR;
    if (!jam_tick) {
        ++jam_bar;
        int cut = 0;
        if (next_tick)
            phrase_bar = (phrase_bar + 1u) % 4u;
        if (jam_pending != NO_QUEUE) {
            jam_mode = jam_pending;
            jam_source = jam_mode >= 0 ? jam_mode : resume_source;
            jam_pending = NO_QUEUE;
            phrase_bar = 0;
            cut = 1;
        } else if (!phrase_bar && next_tick && jam_mode == JAM_SET) {
            if (++order_pos >= jam_set.count) {
                bar_start(1);
                jam_stop();
                return;
            }
            jam_source = jam_set.order[order_pos];
            cut = 1;
        } else if (!phrase_bar && jam_mode >= 0)
            cut = 1;
        if (cut) {
            jam_release();
            lead_until = ping_until = 0;
        }
        if (jam_mode == JAM_LIVE) jam_tempo = jam_set.bpm;
        bar_start(cut);
    }
    if (jam_mode == JAM_LIVE) {
        if (jam_tempo != jam_set.bpm) {
            jam_tempo = jam_set.bpm;
            jam_sound_tempo();
        }
        for (int k = ENERGY; k <= ECHO; ++k) {
            if (k == VARY || (k == ECHO && (jam_locks & (1u << KEYS))))
                continue;
            if (current.knobs[k] != jam_knobs[k])
                sound_event((JamEvent){0, 0, CONTROL, k, jam_knobs[k], 0});
        }
    }
    const JamTake *take = playing_take;
    unsigned position = phrase_bar * BAR + jam_tick;
    while (take && cursor < take->count && take->events[cursor].tick <= position) {
        JamEvent e = take->events[cursor++];
        if (e.tick != position)
            continue;
        if (e.part == CONTROL
                ? jam_mode != JAM_LIVE || (e.note == ECHO && (jam_locks & (1u << KEYS)))
                : lock_mask() & (1u << e.part))
            sound_event(e);
    }
    if (jam_mode == JAM_LIVE) {
        if (!lead_locked && live_parts[LEAD_ON] && lead_cursor < lead_phrase.count &&
            lead_phrase.notes[lead_cursor].tick == lead_window + position) {
            JamEvent e = lead_phrase.notes[lead_cursor++];
            e.note += 12*(live_parts[LEAD_REGISTER]-1);
            sound_event(e);
        }
        if (reply.due && reply.due == next_tick) {
            if (!(lock_mask() & (1u<<KEYS))) sound_event(reply.second);
            reply.due = 0;
        }
        int step = jam_tick / 24;
        if (jam_tick % 24 == ((step & 1) ? bar_swing : 0))
            play_step(step);
    }
    ++next_tick;
}

static int append(JamTake *take, JamEvent e, int offset, int end) {
    if (take->count == MAX_EVENTS)
        return 0;
    e.tick += offset;
    if (e.tick + e.length > end)
        e.length = end - e.tick;
    take->events[take->count++] = e;
    return 1;
}

int jam_capture(int slot, uint32_t *at_bar) {
    if (slot == -1)
        slot = !jam_set.used[0] ? 0 : !jam_set.used[1] ? 1 : -1;
    if ((unsigned)slot >= 2)
        return JAM_FULL;
    uint8_t bars[4];
    uint32_t flags = jam_guard();
    if (at_bar)
        *at_bar = jam_bar;
    if (filled < 5) {
        jam_unguard(flags);
        return JAM_WAIT;
    }
    for (int i = 0; i < 4; ++i) {
        bars[i] = recent[4 - i];
        history[bars[i]].pinned = 1;
    }
    jam_unguard(flags);
    int spare = 0;
    while (spare == jam_set.slot[0] || spare == jam_set.slot[1] ||
           (jam_playing && &jam_set.takes[spare] == playing_take))
        ++spare;
    JamTake *take = &jam_set.takes[spare];
    take->count = 0;
    int ok = 1;
    for (int i = 0; i < 4; ++i) {
        HistoryBar *bar = &history[bars[i]];
        take->bars[i] = bar->state;
        ok &= !bar->overflow;
        int end = PHRASE, lead_end = PHRASE;
        for (int j = i + 1; j < 4; ++j) {
            if (history[bars[j]].lead_cut && lead_end == PHRASE) lead_end = j*BAR;
            if (history[bars[j]].cut) {
                end = j * BAR;
                break;
            }
        }
        if (lead_end > end) lead_end = end;
        if (!i)
            for (unsigned n = 0; n < bar->ncarry; ++n)
                ok &= append(take, bar->carry[n], 0, bar->carry[n].part == LEAD ? lead_end : end);
        for (unsigned n = 0; n < bar->count; ++n)
            ok &= append(take, bar->notes[n], i * BAR, bar->notes[n].part == LEAD ? lead_end : end);
    }
    flags = jam_guard();
    for (int i = 0; i < 4; ++i)
        history[bars[i]].pinned = 0;
    if (ok) {
        jam_require_version(2);
        jam_set.slot[slot] = (uint8_t)spare;
        jam_set.used[slot] = 1;
        jam_dirty |= 1u << slot;
    }
    jam_unguard(flags);
    return ok ? JAM_OK : JAM_OVERFLOW;
}

int jam_lead_enabled(void) { return jam_set.parts[LEAD_ON]; }

int jam_lead_ending_bars(void) {
    int live = jam_playing && jam_mode == JAM_LIVE;
    int repeat = live ? planned_repeat : jam_set.parts[LEAD_REPEAT];
    if (repeat == REPEAT_HALF) return 0xa;
    if (repeat == REPEAT_DOUBLE) return live && lead_window ? 0xf : 0;
    return 0xc;
}

void jam_lead_contour(uint8_t cells[64]) {
    JamLeadPhrase preview;
    const JamTake *take = display_take();
    if (jam_mode == JAM_LIVE && (jam_playing ? lead_locked : !!(jam_locks & (1u<<LEAD))))
        take = jam_take(jam_source);
    const JamLeadPhrase *phrase = &lead_phrase;
    if (!take && !jam_playing) {
        jam_lead_plan(&preview,&jam_set,(jam_locks & (1u<<KEYS)) ? jam_take(jam_source) : 0,0,0);
        phrase = &preview;
    }
    const JamEvent *notes = take ? take->events : phrase->notes;
    int count = take ? take->count : phrase->count;
    int offset = take ? 0 : 12*((jam_playing ? live_parts : jam_set.parts)[LEAD_REGISTER]-1);
    for (int i=0; i<64; ++i) cells[i]=0;
    for (int i=0; i<count; ++i) {
        JamEvent e = notes[i];
        if (e.part != LEAD) continue;
        int start = (int)e.tick - (take || !jam_playing ? 0 : lead_window);
        for (int cell=start > 0 ? start/24 : 0; cell*24 < start+e.length && cell<64; ++cell)
            cells[cell] = e.note+offset;
    }
}

uint8_t *jam_lead_view(void) {
    static uint8_t cells[64];
    jam_lead_contour(cells);
    return cells;
}
