#ifndef JAM_H
#define JAM_H
#include <stdint.h>

enum { DRUMS, BASS, KEYS, CONTROL };
enum { PULSE, ENERGY, VARY, ECHO };
enum { KEY_SOUND, KEY_TONE, KEY_ANSWER, KEY_ECHO, KEY_LEVEL, PING_VELOCITY,
       BASS_LEVEL, BASS_TONE, DRUM_LEVEL, DRUM_HATS, PART_CONTROLS };
enum { SOUND_AUTO, SOUND_CLAV, SOUND_EP, SOUND_ORGAN, SOUND_SYNTH };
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
    uint8_t part, note, velocity, reserved;
} JamEvent;

typedef struct {
    uint8_t knobs[4], patch[3], level[3], tone[3], chord, riff_bar;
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
    JamTake takes[4]; /* Swap a completed capture into a slot in one operation. */
} JamSet;

extern JamSet jam_set;
extern uint32_t jam_bar;
extern uint16_t jam_tick;
extern uint8_t jam_playing, jam_dirty, jam_locks, jam_knobs[4];
extern int jam_mode, jam_pending, jam_source;
void jam_init(void);
void jam_mix_seed(uint32_t entropy);
void jam_start(int mode);
void jam_stop(void);
int jam_queue(int mode);
int jam_lock(int part);
void jam_knob(int knob, int value);
int jam_capture(int slot, uint32_t *at_bar); /* -1 finds a free slot */
int jam_part_value(int knob);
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
void jam_sound_bar(const JamBar *bar);
void jam_audio_clock_reset(void);
#endif
