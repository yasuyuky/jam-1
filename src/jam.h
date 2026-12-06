#ifndef JAM_H
#define JAM_H
#include <stdint.h>

enum { DRUMS, BASS, KEYS, CONTROL };
enum { PULSE, ENERGY, VARY, ECHO };
enum { KEY_SOUND, KEY_TONE, KEY_ANSWER, KEY_ECHO, KEY_LEVEL, PING_VELOCITY,
       BASS_LEVEL, BASS_TONE, DRUM_LEVEL, DRUM_HATS,
       CH_DENSITY, CH_GATE, CH_INV, CH_SPREAD, CH_REGISTER, CH_VOICES, CH_ATTACK, CH_RELEASE,
       PING_SOUND, PING_LEVEL, PING_ECHO, PING_DIV, PING_GATE, PING_OCT, PING_VAR,
       PING_TONE, PING_ATTACK, PING_RELEASE, BASS_SOUND, BASS_GATE, BASS_DENSITY,
       BASS_RIFF, BASS_SYNC, BASS_OCT, BASS_APPROACH, BASS_BRIGHT, BASS_ATTACK, BASS_RELEASE,
       KIT_SOUND, KIT_DENSITY, KIT_ACCENT, KIT_VAR, LANE_BASE,
       OLD_CONTROLS = LANE_BASE + 5 * 5, PART_CONTROLS = OLD_CONTROLS };
enum { SOUND_AUTO, SOUND_CLAV, SOUND_EP, SOUND_ORGAN, SOUND_SYNTH };
enum { KICK, SNARE, OPEN_HAT, CLOSED_HAT, CLAP, LANES };
enum { L_DENSITY, L_ACCENT, L_VAR, L_LEVEL, L_SOUND, L_PARAMS };
enum { CH_OV, CH_VOICING, CH_TONE, PI_OV, PI_RHYTHM, PI_TONE, BA_OV, BA_RIFF, BA_TONE,
       DR_KIT, DR_KICK, DR_SNARE, DR_OPEN, DR_CLOSED, DR_CLAP, EDIT_PAGES };
typedef struct { const char *name; int sound, controls[4]; } JamPage;
extern const JamPage jam_pages[EDIT_PAGES];
int jam_page_control(int page, int knob);
const char *jam_control_name(int control);
const char *jam_control_choice(int control, int value);
int jam_control_min(int control);
enum { HATS_AUTO, HATS_CLOSED, HATS_OPEN };
enum { ANSWER_OFF, ANSWER_AUTO, ANSWER_MORE, ANSWER_MOST };
enum {
    JAM_LIVE = -1,
    JAM_SET = 2,
    JAM_PPQ = 96,
    BAR = 384,
    PHRASE = 1536,
    MAX_EVENTS = 512,
    MAX_ORDER = 32,
    MAX_FILE = 9000
};
enum { JAM_OK, JAM_WAIT, JAM_FULL, JAM_OVERFLOW, JAM_EMPTY, JAM_BUSY, JAM_INVALID };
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

typedef struct {
    uint8_t knobs[4], patch[3], level[3], tone[3], chord, riff_bar;
    uint8_t ping_patch, ping_tone, ping_level, ping_echo, bass_bright;
    uint8_t attack[3], release[3], kit[LANES]; /* Bass, chord, ping envelopes. */
    uint8_t key_root, scale, legacy_drums;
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
    uint32_t seed;
    uint8_t version, parts[PART_CONTROLS], groove[4];
    JamTake takes[4]; /* Swap a completed capture into a slot in one operation. */
} JamSet;

extern JamSet jam_set;
extern uint32_t jam_bar;
extern uint16_t jam_tick;
extern uint8_t jam_playing, jam_dirty, jam_locks, jam_tempo;
#define jam_knobs (jam_set.groove)
extern int jam_mode, jam_pending, jam_source;
void jam_require_version(unsigned version);
void jam_init(void);
void jam_mix_seed(uint32_t entropy);
void jam_start(int mode);
void jam_stop(void);
int jam_queue(int mode);
int jam_lock(int part);
void jam_knob(int knob, int value);
int jam_capture(int slot, uint32_t *at_bar); /* -1 finds a free slot */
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
void jam_sound_init(void);
void jam_sound_tempo(void);
void jam_sound_bar(const JamBar *bar);
void jam_audio_clock_reset(void);
#endif
