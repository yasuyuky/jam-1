#include "jam.h"

#define LANE_PAGE(name, lane)                                                                                \
    {name,                                                                                                   \
     LANE_BASE + (lane) * L_PARAMS + L_SOUND,                                                                \
     {LANE_BASE + (lane) * L_PARAMS, LANE_BASE + (lane) * L_PARAMS + 1, LANE_BASE + (lane) * L_PARAMS + 2,   \
      LANE_BASE + (lane) * L_PARAMS + 3}}
const JamPage jam_pages[EDIT_PAGES] = {
    {"CHORD 1/3", KEY_SOUND, {KEY_LEVEL, CH_DENSITY, CH_GATE, KEY_ECHO}},
    {"VOICING 2/3", KEY_SOUND, {CH_INV, CH_SPREAD, CH_REGISTER, CH_VOICES}},
    {"CHORD TONE 3/3", KEY_SOUND, {KEY_TONE, CH_ATTACK, CH_RELEASE, -1}},
    {"LEAD PHRASE 1/6", LEAD_SOUND, {LEAD_RANGE, LEAD_LEAP, LEAD_LENGTH, LEAD_REST}},
    {"LEAD MIX 2/6", LEAD_SOUND, {LEAD_LEVEL, LEAD_BRIGHT, LEAD_REGISTER, LEAD_ECHO}},
    {"PINGS 3/6", PING_SOUND, {KEY_ANSWER, PING_VELOCITY, PING_LEVEL, PING_ECHO}},
    {"PING RHYTHM 4/6", PING_SOUND, {PING_DIV, PING_GATE, PING_OCT, PING_VAR}},
    {"PING TONE 5/6", PING_SOUND, {PING_TONE, PING_ATTACK, PING_RELEASE, PING_REPLY}},
    {"BASS 1/3", BASS_SOUND, {BASS_LEVEL, BASS_TONE, BASS_GATE, BASS_DENSITY}},
    {"BASS RIFF 2/3", BASS_SOUND, {BASS_RIFF, BASS_SYNC, BASS_OCT, BASS_APPROACH}},
    {"BASS TONE 3/3", BASS_SOUND, {BASS_BRIGHT, BASS_ATTACK, BASS_RELEASE, -1}},
    {"DRUM KIT 1/6", KIT_SOUND, {DRUM_LEVEL, KIT_DENSITY, KIT_ACCENT, KIT_VAR}},
    LANE_PAGE("KICK 2/6", KICK),
    LANE_PAGE("SNARE 3/6", SNARE),
    LANE_PAGE("OPEN HAT 4/6", OPEN_HAT),
    LANE_PAGE("CLOSED HAT 5/6", CLOSED_HAT),
    LANE_PAGE("CLAP 6/6", CLAP),
    [LD_TIMING] = {"LEAD TIMING 6/6", LEAD_SOUND, {LEAD_REPEAT,-1,-1,-1}},
    [GLOBAL_MIX] = {"MIXER 4/4", MIX_PINGS, {MIX_DRUMS,MIX_BASS,MIX_CHORD,MIX_LEAD}},
    [GLOBAL_GROOVE] = {"GROOVE 1/4", BAND_FEEL, {-1,-1,-1,-1}}};

int jam_page_control(int page, int knob) {
    if ((unsigned)page >= EDIT_PAGES || knob < -1 || knob > 3)
        return -1;
    return knob < 0 ? jam_pages[page].sound : jam_pages[page].controls[knob];
}

typedef struct {
    const char *name;
    uint8_t initial, min, max;
} Control;
static const Control controls[LANE_BASE] = {
    [KEY_SOUND] = {"Sound", 0, 0, SOUND_MALLET},         [KEY_TONE] = {"Bright", 78, 0, 127},
    [KEY_ANSWER] = {"Answer", 1, 0, 3},       [KEY_ECHO] = {"Echo", 28, 0, 127},
    [KEY_LEVEL] = {"Level", 88, 0, 127},      [PING_VELOCITY] = {"Accent", 82, 1, 127},
    [BASS_LEVEL] = {"Level", 104, 0, 127},    [BASS_TONE] = {"Tone", 55, 0, 127},
    [DRUM_LEVEL] = {"Level", 100, 0, 127},    [DRUM_HATS] = {"Hats", 0, 0, 2},
    [CH_DENSITY] = {"Density", 64, 0, 127},   [CH_GATE] = {"Gate", 64, 1, 127},
    [CH_INV] = {"Invert", 0, 0, 3},           [CH_SPREAD] = {"Spread", 0, 0, 2},
    [CH_REGISTER] = {"Octave", 1, 0, 2},      [CH_VOICES] = {"Voices", 4, 1, 4},
    [CH_ATTACK] = {"Attack", 0, 0, 127},      [CH_RELEASE] = {"Release", 0, 0, 127},
    [PING_SOUND] = {"Sound", 0, 0, SOUND_MALLET},        [PING_LEVEL] = {"Level", 88, 0, 127},
    [PING_ECHO] = {"Echo", 28, 0, 127},       [PING_DIV] = {"Division", 1, 0, 2},
    [PING_GATE] = {"Gate", 28, 1, 96},        [PING_OCT] = {"Octave", 1, 0, 2},
    [PING_VAR] = {"Vary", 0, 0, 127},         [PING_TONE] = {"Bright", 78, 0, 127},
    [PING_ATTACK] = {"Attack", 0, 0, 127},    [PING_RELEASE] = {"Release", 0, 0, 127},
    [BASS_SOUND] = {"Sound", 0, 0, 3},        [BASS_GATE] = {"Gate", 64, 1, 127},
    [BASS_DENSITY] = {"Density", 64, 0, 127}, [BASS_RIFF] = {"Bars", 2, 1, 4},
    [BASS_SYNC] = {"Sync", 0, 0, 3},          [BASS_OCT] = {"Octave", 1, 0, 2},
    [BASS_APPROACH] = {"Approach", 0, 0, 2},  [BASS_BRIGHT] = {"Bright", 64, 0, 127},
    [BASS_ATTACK] = {"Attack", 0, 0, 127},    [BASS_RELEASE] = {"Release", 0, 0, 127},
    [KIT_SOUND] = {"Kit", 0, 0, 4},           [KIT_DENSITY] = {"Density", 64, 0, 127},
    [KIT_ACCENT] = {"Accent", 64, 0, 127},    [KIT_VAR] = {"Vary", 32, 0, 127}};
static const Control lane_controls[L_PARAMS] = {{"Density", 64, 0, 127},
                                                {"Accent", 64, 0, 127},
                                                {"Vary", 32, 0, 127},
                                                {"Level", 100, 0, 127},
                                                {"Sound", 0, 0, 4}};
static const Control *control_at(int k) {
    static const Control performance[] = {
        {"Range",1,1,3}, {"Leap",48,0,127}, {"Length",76,1,127}, {"Rest",80,0,127},
        {"Level",96,0,127}, {"Bright",88,0,127}, {"Register",1,0,2}, {"Echo",24,0,127},
        {"Sound",4,1,SOUND_MALLET}, {"Lead",0,0,1}, {"Repeat",REPEAT_NORMAL,REPEAT_HALF,REPEAT_DOUBLE},
        {"Drums",127,0,127}, {"Bass",127,0,127}, {"Chord",127,0,127}, {"Lead",127,0,127}, {"Pings",127,0,127},
        {"Feel",0,0,FEEL_DANCE}, {"Reply",0,0,REPLY_REVERSE}
    };
    if (k >= LEAD_RANGE) return &performance[k - LEAD_RANGE];
    return k < LANE_BASE ? &controls[k] : &lane_controls[(k - LANE_BASE) % L_PARAMS];
}
const char *jam_control_name(int k) { return (unsigned)k < PART_CONTROLS ? control_at(k)->name : ""; }
int jam_part_max(int k) { return (unsigned)k < PART_CONTROLS ? control_at(k)->max : 0; }
int jam_control_default(int k) { return control_at(k)->initial; }
int jam_control_min(int k) { return (unsigned)k < PART_CONTROLS ? control_at(k)->min : 0; }

const char *jam_control_choice(int k, int v) {
    static const char *const keys[] = {"Auto", "Clav", "EP", "Organ", "Synth", "Bell", "Reed", "Mallet"};
    static const char *const bass[] = {"Finger", "Pick", "Sub", "Rubber"};
    static const char *const kit[] = {"Studio", "Deep", "Tight", "Dust", "Metal"};
    static const char *const answers[] = {"Off", "Auto", "More", "Most"};
    static const char *const divs[] = {"1/2", "1/4", "1/8"};
    static const char *const octaves[] = {"-1", "0", "+1"};
    static const char *const approaches[] = {"Auto", "Off", "On"};
    if ((unsigned)k >= PART_CONTROLS || v < 0 || v > jam_part_max(k))
        return "";
    if (k == KEY_SOUND || k == PING_SOUND || k == LEAD_SOUND)
        return keys[v];
    if (k == BAND_FEEL) {
        static const char *const feels[] = {"Classic","Half-time","Funk","Four-floor"};
        return feels[v];
    }
    if (k == PING_REPLY) {
        static const char *const replies[] = {"Classic","Copy","Reverse"};
        return replies[v];
    }
    if (k == LEAD_REPEAT) {
        static const char *const repeat[] = {"1/2x","1x","2x"};
        return repeat[v];
    }
    if (k == BASS_SOUND)
        return bass[v];
    if (k == KEY_ANSWER)
        return answers[v];
    if (k == PING_DIV)
        return divs[v];
    if (k == BASS_APPROACH)
        return approaches[v];
    if (k == LEAD_REGISTER || k == CH_REGISTER || k == PING_OCT || k == BASS_OCT)
        return octaves[v];
    if (k == KIT_SOUND || (k >= LANE_BASE && k < OLD_CONTROLS && (k - LANE_BASE) % L_PARAMS == L_SOUND))
        return kit[v];
    return "";
}

void jam_editor_defaults(JamSet *set) {
    set->motif = (JamMotif){0};
    set->opening = set->ending = 0;
    set->seed = 0x4a414d31u;
    set->harmony = jam_default_harmony;
    for (int i = 0; i < PART_CONTROLS; ++i)
        set->parts[i] = control_at(i)->initial;
    for (int i = 0; i < LANES; ++i) {
        set->pins[i] = set->hits[i] = 0;
        set->lane_seed[i] = 0;
    }
    set->groove[PULSE] = 32;
    set->groove[ENERGY] = 72;
    set->groove[VARY] = 64;
    set->groove[ECHO] = 28;
}

int jam_part_value(int k) {
    if ((unsigned)k >= PART_CONTROLS)
        return -1;
    return k == KEY_ECHO ? jam_knobs[ECHO] : jam_set.parts[k];
}

int jam_kit_custom(void) {
    for (int lane = 0; lane < LANES; ++lane)
        if (jam_set.parts[LANE_BASE + lane * L_PARAMS + L_SOUND] != jam_set.parts[KIT_SOUND])
            return 1;
    return 0;
}

void jam_part_knob(int k, int value) {
    if ((unsigned)k >= PART_CONTROLS)
        return;
    if (k == KEY_ECHO) {
        jam_knob(ECHO, value);
        return;
    }
    const Control *ctrl = control_at(k);
    if (value < ctrl->min)
        value = ctrl->min;
    if (value > ctrl->max)
        value = ctrl->max;
    uint32_t flags = jam_guard();
    jam_set.parts[k] = value;
    if (k == KIT_SOUND)
        for (int i = 0; i < LANES; ++i)
            jam_set.parts[LANE_BASE + i * L_PARAMS + L_SOUND] = value;
    if (k < V4_CONTROLS) jam_require_version(k >= LEAD_RANGE && jam_set.version < 4 ? RIFF_CYCLE_VERSION : 2);
    if (k >= BAND_FEEL) jam_require_version(2);
    jam_dirty |= 4;
    jam_unguard(flags);
}
