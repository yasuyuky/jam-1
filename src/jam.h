#ifndef JAM_H
#define JAM_H
#include <stdint.h>

enum { DRUMS, BASS, KEYS, CONTROL, LEAD };
enum { PULSE, ENERGY, VARY, ECHO };
enum { KEY_SOUND, KEY_TONE, KEY_ANSWER, KEY_ECHO, KEY_LEVEL, PING_VELOCITY,
       BASS_LEVEL, BASS_TONE, DRUM_LEVEL, DRUM_HATS,
       CH_DENSITY, CH_GATE, CH_INV, CH_SPREAD, CH_REGISTER, CH_VOICES, CH_ATTACK, CH_RELEASE,
       PING_SOUND, PING_LEVEL, PING_ECHO, PING_DIV, PING_GATE, PING_OCT, PING_VAR,
       PING_TONE, PING_ATTACK, PING_RELEASE, BASS_SOUND, BASS_GATE, BASS_DENSITY,
       BASS_RIFF, BASS_SYNC, BASS_OCT, BASS_APPROACH, BASS_BRIGHT, BASS_ATTACK, BASS_RELEASE,
       KIT_SOUND, KIT_DENSITY, KIT_ACCENT, KIT_VAR, LANE_BASE,
       OLD_CONTROLS = LANE_BASE + 5 * 5, LEAD_RANGE = OLD_CONTROLS, LEAD_LEAP, LEAD_LENGTH, LEAD_REST,
       LEAD_LEVEL, LEAD_BRIGHT, LEAD_REGISTER, LEAD_ECHO, LEAD_SOUND, LEAD_ON, V4_CONTROLS, LEAD_REPEAT = V4_CONTROLS,
       MIX_DRUMS, MIX_BASS, MIX_CHORD, MIX_LEAD, MIX_PINGS, BAND_FEEL, PING_REPLY, PART_CONTROLS };
enum { FEEL_CLASSIC, FEEL_HALF, FEEL_FUNK, FEEL_DANCE };
enum { REPLY_CLASSIC, REPLY_COPY, REPLY_REVERSE };
enum { CUE_NONE, CUE_BREAK, CUE_FILL };
enum { REPEAT_HALF, REPEAT_NORMAL, REPEAT_DOUBLE };
enum { SOUND_AUTO, SOUND_CLAV, SOUND_EP, SOUND_ORGAN, SOUND_SYNTH, SOUND_BELL, SOUND_REED, SOUND_MALLET };
/* Patch IDs are stored in captured bars and mapped to General MIDI programs. */
enum { PATCH_BELL = 8, PATCH_REED, PATCH_MALLET, PATCH_RUBBER };
enum { KICK, SNARE, OPEN_HAT, CLOSED_HAT, CLAP, LANES };
enum { L_DENSITY, L_ACCENT, L_VAR, L_LEVEL, L_SOUND, L_PARAMS };
enum { CH_OV, CH_VOICING, CH_TONE, LD_PHRASE, LD_MIX, PI_OV, PI_RHYTHM, PI_TONE, BA_OV, BA_RIFF, BA_TONE,
       DR_KIT, DR_KICK, DR_SNARE, DR_OPEN, DR_CLOSED, DR_CLAP, LD_TIMING, GLOBAL_MIX, GLOBAL_GROOVE, EDIT_PAGES };
typedef struct { const char *name; int sound, controls[4]; } JamPage;
extern const JamPage jam_pages[EDIT_PAGES];
int jam_page_control(int page, int knob);
const char *jam_control_name(int control);
const char *jam_control_choice(int control, int value);
int jam_control_default(int control);
int jam_control_min(int control);
enum { HATS_AUTO, HATS_CLOSED, HATS_OPEN };
enum { ANSWER_OFF, ANSWER_AUTO, ANSWER_MORE, ANSWER_MOST };
enum { APPROACH_AUTO, APPROACH_OFF, APPROACH_ON };
enum {
    JAM_LIVE = -1,
    JAM_SET = 2,
    JAM_PPQ = 96,
    BAR = 384,
    PHRASE = 1536,
    MAX_EVENTS = 512,
    MAX_ORDER = 32,
    RIFF_VERSION = 5, MOTIF_VERSION = 6, RIFF_CYCLE_VERSION = 7, EXTENDED_SET_VERSION = 8,
    PERFORMANCE_SET_VERSION = 9, MAX_FILE = 9000
};
enum { JAM_OK, JAM_WAIT, JAM_FULL, JAM_OVERFLOW, JAM_EMPTY, JAM_BUSY, JAM_INVALID, JAM_LOCKED };
#ifdef JAM_DEVICE
#define JAM_POOL __attribute__((section(".pool")))
#else
#define JAM_POOL
#endif

/* Times are relative to the container (bar history or four-bar take). */
typedef struct {
    uint16_t tick, length;
    uint8_t part, note, velocity, ping;
} JamEvent;

enum { MAJOR_SCALE, MINOR_SCALE, DORIAN_SCALE, MIXOLYDIAN_SCALE, LYDIAN_SCALE,
       PHRYGIAN_SCALE, LOCRIAN_SCALE, MAJOR_PENTATONIC, MINOR_PENTATONIC, CUSTOM_SCALE, RYUKYU_SCALE, SCALE_COUNT };
enum { GENERATED, WRITTEN, HOLD };
enum { MAJOR_CHORD, MINOR_CHORD, DIM_CHORD, SUS4_CHORD, FIFTH_CHORD, ROOT_CHORD };
enum { TRIAD, SEVENTH, MAJ7, NINTH, THIRTEENTH };
enum { G_TEMPO, G_ROOT, G_SCALE, G_SWING, G_SLOT_TYPE, G_CHORD_ROOT, G_QUALITY, G_EXTENSION };
typedef struct { uint8_t root, quality, extension; } JamChord;
typedef struct { uint8_t enabled; JamChord chord; } JamTurn;
typedef struct { uint8_t count, pitch[4], step[4], gate[4]; } JamMotif;
typedef struct { uint8_t type, degree; JamChord written; } JamSlot;
typedef struct {
    uint8_t scale, swing, melody, walk;
    JamSlot slots[4];
    uint16_t custom_mask; /* Intervals above the root, including unison. */
    JamTurn turn; /* Bar four, beat three. */
} JamHarmony;

typedef struct { uint8_t patch, level, bright, echo; } JamLeadSound;

typedef struct {
    uint8_t knobs[4], patch[3], level[3], tone[3], chord, riff_bar;
    JamChord harmony;
    uint8_t ping_patch, ping_tone, ping_level, ping_echo, bass_bright;
    uint8_t attack[3], release[3], kit[LANES]; /* Bass, chord, ping envelopes. */
    uint8_t key_root, scale, legacy_drums;
    JamLeadSound lead;
    JamTurn turn;
} JamBar;

typedef struct {
    JamBar bars[4];
    uint16_t count;
    JamEvent events[MAX_EVENTS];
} JamTake;

typedef struct {
    char name[25];
    uint8_t bpm, root, count, order[MAX_ORDER];
    uint8_t used[2], slot[2];
    uint32_t seed, opening, ending;
    uint8_t version, parts[PART_CONTROLS], groove[4];
    JamHarmony harmony;
    JamMotif motif;
    uint16_t pins[LANES], hits[LANES];
    uint8_t lane_seed[LANES];
    JamTake takes[4]; /* Swap a completed capture into a slot in one operation. */
} JamSet;

extern JamSet jam_set;
extern uint32_t jam_bar;
extern uint16_t jam_tick;
extern uint8_t jam_playing, jam_dirty, jam_locks, jam_tempo;
#define jam_knobs (jam_set.groove)
extern int jam_mode, jam_pending, jam_source;
extern const JamHarmony jam_default_harmony;
unsigned jam_scale_mask(const JamHarmony *h);
int jam_scale_size(unsigned mask);
int jam_scale_note(unsigned mask, int degree);
int jam_edit_mask(void);
void jam_toggle_scale_note(int pitch);
void jam_require_version(unsigned version);
JamChord jam_resolve(const JamHarmony *h, int tonic, int slot);
int jam_chord_interval(JamChord chord, int voice);
int jam_global_value(int control, int slot);
void jam_global_edit(int control, int slot, int value);
void jam_walk_progression(JamHarmony *h);
void jam_generate(int progression);
/* Start bar of the new recipe, 0 for stopped Live, -1 on return to Live. */
int jam_groove_generate(int band, int *start_bar);
typedef struct {
    JamEvent notes[24]; /* Up to two twelve-note passes in a four-bar playback window. */
    uint8_t count;
} JamLeadPhrase;
void jam_lead_plan(JamLeadPhrase *phrase, const JamSet *set, const JamTake *keys, uint32_t variation, uint32_t second_variation);
void jam_lead_generate(int ending_only);
void jam_learn_begin(void);
void jam_learn_cancel(void);
int jam_learn_count(void); /* -1 when disarmed */
void jam_learn_key(int note, int down, uint32_t ms);
int jam_learn_finish(void);
int jam_cue(int cue);
void jam_lead_contour(uint8_t cells[64]);
uint8_t *jam_lead_view(void);
int jam_lead_ending_bars(void);
int jam_lead_enabled(void);
void jam_lead_toggle(void);
int jam_chord_info(int slot); /* 0..3 preview slots, -1 sounding chord */
int jam_sounding_key(void);
int jam_harmony_pending(void);
int jam_phrase_slot(void);
int jam_played_chord(int slot);
void jam_init(void);
void jam_mix_seed(uint32_t entropy);
void jam_start(int mode);
void jam_stop(void);
int jam_queue(int mode);
int jam_lock(int part);
void jam_knob(int knob, int value);
int jam_capture(int slot, uint32_t *at_bar); /* -1 finds a free slot */
void jam_drum_generate(int lane);
void jam_drum_step(int lane, int step, int release);
int jam_drum_mask(int lane, int view);
int jam_pitch_step(int part, int step);
void jam_editor_defaults(JamSet *set);
int jam_part_max(int control);
int jam_part_value(int knob);
int jam_kit_custom(void);
void jam_part_knob(int knob, int value);
int jam_order(int slot);   /* -1 removes the last entry */
const JamTake *jam_take(int slot);
void jam_reset_transport(void);
void jam_clock(void); /* one 96 PPQ tick */
void jam_render(int32_t *stereo, unsigned frames, unsigned gain);
int jam_encode(uint8_t *out, unsigned capacity);
int jam_decode(const uint8_t *bytes, unsigned size, JamSet *out);

/* The device masks the audio interrupt only while exchanging references. */
uint32_t jam_guard(void);
void jam_unguard(uint32_t flags);
void jam_note(const JamEvent *e, const JamBar *bar);
void jam_release(void);
void jam_release_lead(void);
void jam_sound_init(void);
void jam_sound_tempo(void);
void jam_sound_bar(const JamBar *bar);
void jam_audio_clock_reset(void);
#endif
