/* The DUB-1 host port supplies the LCD, keys, encoders and simulated SPI NOR. */
#include "port.inc"
#include <assert.h>
#include <limits.h>
#include "jam.h"

uint32_t jam_guard(void) { return 0; }
void jam_unguard(uint32_t flags) { (void)flags; }
static void fmt_int(char *s, int32_t n) { sprintf(s, "%d", (int)n); }
static uint8_t answer[256];
static int answer_size;
static int sxw_wire(const uint8_t *p, unsigned n) {
    assert(n <= sizeof answer);
    memcpy(answer, p, n);
    answer_size = (int)n;
    return 0;
}
#include "../fm1/panel.inc"
#include "../fm1/storage.inc"

static struct {
    uint32_t tick;
    JamEvent e;
    JamBar sound;
} logbook[8192];
static unsigned logged;
void jam_trace(const JamEvent *e, const JamBar *state) {
    if (logged < 8192) {
        logbook[logged].tick = (jam_bar - 1) * BAR + jam_tick;
        logbook[logged].e = *e;
        logbook[logged++].sound = *state;
    }
}

static void ticks(unsigned count) {
    while (count--)
        jam_clock();
}

static void check_phrase_hold(void) {
    jam_init();
    logged = 0;
    jam_knob(VARY, 127);
    jam_start(JAM_LIVE);
    ticks(BAR);
    jam_knob(VARY, 0);
    ticks(PHRASE - BAR);
    unsigned phrase_events = logged;
    assert(phrase_events > 0);
    for (unsigned pass = 1; pass <= 2; ++pass) {
        ticks(PHRASE);
        assert(logged == (pass + 1) * phrase_events);
        for (unsigned i = 0; i < phrase_events; ++i) {
            unsigned repeat = pass * phrase_events + i;
            assert(logbook[repeat].tick == pass * PHRASE + logbook[i].tick);
            assert(!memcmp(&logbook[repeat].e, &logbook[i].e, sizeof(JamEvent)));
            assert(!memcmp(logbook[repeat].sound.patch, logbook[i].sound.patch, 3));
        }
    }
}

static void tap_button(int i) {
    held_btn = 1u << i;
    ui_input_only();
    held_btn = 0;
    ui_input_only();
}
static void edit_seq(void) {
    held_btn = 1u << B_EDIT;
    ui_input_only();
    held_btn |= 1u << B_SEQ;
    ui_input_only();
    held_btn = 0;
    ui_input_only();
}
static void tap_key(int key) {
    held_keys = 1u << key;
    ui_input_only();
    held_keys = 0;
    ui_input_only();
}

static void check_performance_panel(void) {
    jam_init();
    ui_init();
    enc_acc[EN_ALGO] = FEEL_HALF;
    ui_input_only();
    tap_button(B_PLAY);
    ticks(1);
    assert(jam_drum_mask(SNARE,0) == 0x0100);
    enc_acc[EN_ALGO] = FEEL_DANCE-FEEL_HALF;
    ui_input_only();
    assert(jam_drum_mask(SNARE,0) == 0x0100);
    tap_key(white[7]);
    ticks(BAR);
    assert(!jam_drum_mask(KICK,0) && !jam_drum_mask(SNARE,0));
    tap_key(white[8]);
    ticks(BAR);
    assert(jam_drum_mask(KICK,0) == 0x1111 && (jam_drum_mask(SNARE,0) & 0x7000) == 0x7000);
    tap_button(B_PLAY);
    tap_button(B_HOME);
    tap_button(B_HOME);
    enc_acc[EN_K1] = 4;
    ui_input_only();
    tap_key(4); /* A */
    assert(edit_slot == 4 && jam_global_value(G_CHORD_ROOT,4) == 9 && jam_global_value(G_SLOT_TYPE,4));
    for (int i=0; i<6; ++i) tap_button(B_ARP);
    assert(part_editor == LD_TIMING);
    held_btn = (1u<<B_EDIT) | (1u<<B_REC);
    ui_input_only();
    held_btn = 0;
    ui_input_only();
    tap_key(white[0]);
    tap_key(white[2]);
    assert(jam_learn_count() == 2);
    held_btn = (1u<<B_EDIT) | (1u<<B_REC);
    ui_input_only();
    held_btn = 0;
    ui_input_only();
    assert(jam_learn_count() < 0 && jam_lead_enabled());
    JamLeadPhrase phrase;
    jam_lead_plan(&phrase,&jam_set,0,0,0);
    assert(phrase.notes[0].note == 53 && phrase.notes[1].note == 57);
}

/* Compare high-frequency energy independently of the output level. */
static double keys_brightness(int patch, int tone) {
    jam_init();
    JamBar bar = {.patch = {0, 1, patch}, .tone = {0, 0, tone}, .level = {0, 0, 100}};
    JamEvent note = {.length = BAR, .part = KEYS, .note = 72, .velocity = 100};
    jam_sound_bar(&bar);
    jam_note(&note, &bar);
    int32_t audio[4096];
    jam_render(audio, 2048, 4096);
    double energy = 0, differences = 0;
    for (int i = 2; i < 4096; i += 2) {
        double sample = audio[i], delta = sample - audio[i - 2];
        energy += sample * sample;
        differences += delta * delta;
    }
    assert(energy > 0);
    return differences / energy;
}

static void check_mixer_audio(void) {
    const uint8_t parts[] = {DRUMS,BASS,KEYS,LEAD,KEYS};
    for (int ch=0; ch<5; ++ch) {
        jam_init();
        JamBar bar = {.patch={0,1,2}, .level={100,100,100}, .lead={3,100,78,0},
                      .ping_patch=3, .ping_level=100};
        JamEvent e = {.part=parts[ch], .note=ch==0 ? 36 : 60, .length=BAR, .velocity=100, .ping=ch==4};
        jam_sound_bar(&bar);
        jam_note(&e,&bar);
        int32_t audio[512];
        for (int i=0; i<5; ++i) jam_part_knob(MIX_DRUMS+i,i==ch ? 127 : 0);
        jam_render(audio,256,4096);
        int audible=0;
        for (int i=128; i<512; ++i) audible |= audio[i]!=0;
        assert(audible);
        jam_part_knob(MIX_DRUMS+ch,0);
        jam_render(audio,256,4096);
        for (int i=128; i<512; ++i) assert(!audio[i]);
        jam_part_knob(MIX_DRUMS+ch,64);
        jam_render(audio,256,4096);
        audible=0;
        for (int i=128; i<512; ++i) audible |= audio[i]!=0;
        assert(audible);
    }
}

static void check_part_pages(void) {
    jam_init();
    ui_init();
    tap_button(B_PLAY);
    ticks(1);
    tap_button(B_ENV);
    enc_acc[EN_ALGO] = SOUND_ORGAN;
    enc_acc[EN_K1] = -10;
    enc_acc[EN_K4] = 10;
    ui_input_only();
    tap_button(B_ENV);
    tap_button(B_ENV);
    enc_acc[EN_K1] = -30;
    ui_input_only();
    tap_button(B_ARP);
    tap_button(B_ARP);
    tap_button(B_ARP);
    enc_acc[EN_ALGO] = SOUND_EP;
    enc_acc[EN_K1] = ANSWER_MOST - ANSWER_AUTO;
    enc_acc[EN_K2] = 8;
    ui_input_only();
    tap_button(B_LFO);
    enc_acc[EN_K1] = -9;
    enc_acc[EN_K2] = 5;
    ui_input_only();
    tap_button(B_SEQ);
    enc_acc[EN_K1] = -10;
    enc_acc[EN_ALGO] = 1;
    ui_input_only();
    edit_seq();
    assert(page == PAGE_DRUMS && jam_playing && jam_mode == JAM_LIVE && !jam_locks);
    tap_button(B_SEQ);
    assert(part_editor == DR_KICK && jam_pending == -2);
    tap_button(B_SEQ);
    tap_button(B_SEQ);
    assert(part_editor == DR_OPEN);
    tap_key(white[2]);
    enc_acc[EN_ALGO] = 1;
    ui_input_only();
    tap_button(B_HOME);
    assert(page == PAGE_JAM);
    assert(jam_knobs[PULSE] == 32 && jam_knobs[ECHO] == 38 && jam_knobs[VARY] == 64);
    ticks(PHRASE);
    assert(jam_capture(0, NULL) == JAM_OK);
    const JamTake *a = jam_take(0);
    assert(a->bars[0].patch[KEYS] == 2 && a->bars[0].tone[KEYS] == 78);
    for (int bar = 1; bar < 4; ++bar) {
        const JamBar *state = &a->bars[bar];
        assert(state->patch[KEYS] == 4 && state->tone[KEYS] == 48 && state->level[KEYS] == 78);
        assert(state->ping_patch == 3 && state->kit[OPEN_HAT] == 2 && state->kit[KICK] == 1);
        assert(state->level[BASS] == 95 && state->tone[BASS] == 60 && state->level[DRUMS] == 90);
    }
    unsigned replies[4] = {0};
    unsigned open_hats = 0;
    for (unsigned i = 0; i < a->count; ++i) {
        const JamEvent *e = &a->events[i];
        if (e->part == KEYS && e->ping) {
            assert(e->velocity == 90);
            ++replies[e->tick / BAR];
        }
        if (e->tick >= BAR && e->part == DRUMS) {
            if (e->tick % BAR / 24 == 2) assert(e->note != 42);
            open_hats += e->note == 46;
        }
    }
    assert(open_hats > 0);
    assert(!replies[0] && replies[1] && replies[2] && replies[3]);

    assert(jam_queue(0) == JAM_OK);
    ticks(BAR);
    tap_key(7);
    assert(jam_locks == 1u << KEYS);
    assert(jam_mode == 0 && jam_pending == -2);
    tap_key(9);
    ticks(BAR);
    jam_part_knob(KEY_SOUND, SOUND_SYNTH);
    jam_part_knob(KEY_ANSWER, ANSWER_OFF);
    ticks(PHRASE);
    assert(jam_capture(1, NULL) == JAM_OK);
    const JamTake *b = jam_take(1);
    for (int bar = 0; bar < 4; ++bar)
        assert(b->bars[bar].patch[KEYS] == a->bars[bar].patch[KEYS] &&
               b->bars[bar].tone[KEYS] == a->bars[bar].tone[KEYS]);
    unsigned j = 0;
    for (unsigned i = 0; i < a->count; ++i) {
        if (a->events[i].part != KEYS)
            continue;
        while (j < b->count && b->events[j].part != KEYS)
            ++j;
        assert(j < b->count && !memcmp(&a->events[i], &b->events[j++], sizeof(JamEvent)));
    }
    while (j < b->count)
        assert(b->events[j++].part != KEYS);
}

static void turn_knob(int knob, int delta, unsigned elapsed) {
    now_ms += elapsed;
    enc_acc[EN_K1 + knob] = delta;
    ui_input_only();
}

static void check_knob_speed(void) {
    jam_init();
    ui_init();
    turn_knob(0,1,500);
    turn_knob(0,1,220);
    assert(jam_knobs[PULSE] == 34);
    turn_knob(0,1,80);
    turn_knob(0,1,30);
    assert(jam_knobs[PULSE] == 40);
    turn_knob(1,1,10);
    turn_knob(0,-1,10);
    assert(jam_knobs[ENERGY] == 73 && jam_knobs[PULSE] == 39);
    turn_knob(0,-1,220);
    assert(jam_knobs[PULSE] == 38);
    tap_button(B_HOME);
    turn_knob(0,-1,10);
    assert(jam_set.bpm == 103);
    turn_knob(2,1,20);
    turn_knob(2,1,20);
    assert(jam_set.harmony.scale == LYDIAN_SCALE);
}

static void check_harmony(void) {
    jam_init();
    ui_init();
    tap_button(B_HOME);
    assert(page == PAGE_SCALE && !jam_playing);
    tap_key(0); /* F3 */
    assert(jam_set.root == 5);
    enc_acc[EN_K2] = -3;
    enc_acc[EN_K3] = -2;
    ui_input_only();
    assert(jam_set.root == 2 && jam_set.harmony.scale == MAJOR_SCALE);
    held_btn=1u<<B_EDIT;
    tap_key(white[2]);
    held_btn=0;
    assert(jam_set.harmony.scale == DORIAN_SCALE && !jam_take(0));
    tap_button(B_HOME);
    assert(page == PAGE_PROGRESSION);
    enc_acc[EN_K1]=1;
    ui_input_only();
    tap_key(10); /* Eb4 */
    enc_acc[EN_K3]=-3;
    enc_acc[EN_K4]=MAJ7 - NINTH;
    ui_input_only();
    int written=jam_chord_info(1);
    assert(written == (3 | (MAJ7 << 8)));
    tap_button(B_SEL);
    assert(jam_chord_info(1)==written && jam_set.harmony.slots[3].type==HOLD);
    tap_button(B_PLAY);
    ticks(2*BAR+1);
    assert(jam_phrase_slot()==2 && jam_sounding_key()==(2+16*DORIAN_SCALE));
    jam_global_edit(G_ROOT,0,7);
    jam_global_edit(G_SCALE,0,MINOR_SCALE);
    jam_generate(0);
    assert(jam_harmony_pending()==1);
    ticks(2*BAR-1);
    assert(jam_sounding_key()==(2+16*DORIAN_SCALE));
    ticks(1);
    assert(jam_phrase_slot()==0 && jam_sounding_key()==(7+16*MINOR_SCALE));
    assert(!jam_harmony_pending());
    assert(jam_capture(0,NULL)==JAM_OK);
    const JamTake *a=jam_take(0);
    assert(a->bars[1].harmony.root==3 && a->bars[1].harmony.extension==MAJ7);
    assert(a->bars[3].key_root==2 && a->bars[3].scale==DORIAN_SCALE);
    for(int i=0;i<4;++i) jam_global_edit(G_SLOT_TYPE,i,HOLD);
    assert(jam_chord_info(0)==(7 | (MINOR_CHORD<<4)));
}

static void check_ryukyu(void) {
    jam_init();
    ui_init();
    tap_button(B_HOME);
    enc_acc[EN_K3] = SCALE_COUNT - 2 - DORIAN_SCALE;
    ui_input_only();
    tap_key(0); /* F3 transposes the preset to F. */
    assert(jam_global_value(G_SCALE, 0) == RYUKYU_SCALE && jam_set.root == 5);
    assert(jam_edit_mask() == ((1 << 0) | (1 << 4) | (1 << 5) | (1 << 7) | (1 << 11)));
    jam_part_knob(KEY_ANSWER, ANSWER_MOST);
    jam_part_knob(BASS_APPROACH, APPROACH_ON);
    logged = 0;
    jam_start(JAM_LIVE);
    ticks(PHRASE);
    unsigned players = 0;
    for (unsigned i = 0; i < logged; ++i) {
        JamEvent e = logbook[i].e;
        if (e.part == BASS || e.part == KEYS) {
            int pitch = e.note % 12;
            assert(pitch == 5 || pitch == 9 || pitch == 10 || pitch == 0 || pitch == 4);
            players |= 1u << (e.part == BASS ? 0 : e.ping ? 1 : 2);
        }
    }
    assert(players == 7);
}

static void check_custom_scale(void) {
    jam_init();
    ui_init();
    tap_button(B_HOME);
    enc_acc[EN_K3] = 127;
    ui_input_only();
    assert(jam_set.harmony.scale == CUSTOM_SCALE);
    enc_acc[EN_K3] = -1;
    ui_input_only();
    assert(jam_set.harmony.scale == RYUKYU_SCALE);
    enc_acc[EN_K3] = 1;
    ui_input_only();
    assert(jam_set.harmony.scale == CUSTOM_SCALE);
    int initial = jam_edit_mask();
    held_btn = 1u << B_EDIT;
    tap_key(0); /* Remove F, the minor third of D. */
    held_btn = 0;
    assert(jam_set.root == 2 && jam_edit_mask() == (initial ^ (1 << 3)));
    tap_key(0); /* Transpose the edited scale to F. */
    assert(jam_set.root == 5 && jam_edit_mask() == (initial ^ (1 << 3)));

    jam_part_knob(KEY_ANSWER, ANSWER_MOST);
    jam_part_knob(BASS_APPROACH, APPROACH_ON);
    jam_start(JAM_LIVE);
    ticks(1);
    for (int i = 0; i < 12; ++i)
        if (jam_edit_mask() & (1u << i)) jam_toggle_scale_note((5 + i) % 12);
    assert(jam_edit_mask() == 1 && jam_harmony_pending());
    ticks(PHRASE - 1);
    assert(jam_harmony_pending());
    logged = 0;
    ticks(PHRASE);
    assert(!jam_harmony_pending());
    unsigned played = 0;
    for (unsigned i = 0; i < logged; ++i) {
        JamEvent e = logbook[i].e;
        if (e.part == KEYS || e.part == BASS) {
            assert(e.note % 12 == 5);
            played |= 1u << (e.part == BASS ? 0 : e.ping ? 1 : 2);
        }
    }
    assert(played == 7);

    JamHarmony h = jam_default_harmony;
    h.scale = CUSTOM_SCALE;
    for (unsigned mask = 1; mask < 4096; mask += 2) {
        h.custom_mask = mask;
        for (int degree = 0; degree < 12; ++degree) {
            h.slots[0].degree = degree;
            JamChord chord = jam_resolve(&h, 0, 0);
            int voices = chord.extension == TRIAD ? 3 : chord.extension <= MAJ7 ? 4 : 5;
            for (int voice = 0; voice < voices; ++voice)
                assert(mask & (1u << ((chord.root + jam_chord_interval(chord, voice)) % 12)));
        }
    }
}

static void check_borrowed_bass(void) {
    jam_init();
    jam_global_edit(G_ROOT, 0, 0);
    jam_global_edit(G_SCALE, 0, MAJOR_SCALE);
    jam_global_edit(G_CHORD_ROOT, 0, 3);
    jam_global_edit(G_QUALITY, 0, MAJOR_CHORD);
    jam_global_edit(G_EXTENSION, 0, TRIAD);
    logged = 0;
    jam_start(JAM_LIVE);
    ticks(BAR);
    int accents = 0;
    for (unsigned i = 0; i < logged; ++i) {
        JamEvent e = logbook[i].e;
        if (e.part == BASS && (e.tick / 24 == 7 || e.tick / 24 == 10)) {
            assert(e.note % 12 == 7); /* The G of Eb major is also in C major. */
            ++accents;
        }
    }
    assert(accents == 2);
}

static void check_bass_approach(void) {
    for (int mode=APPROACH_AUTO; mode<=APPROACH_ON; ++mode) {
        jam_init();
        jam_mix_seed(0x40000000u); /* A pass with an approach in Auto. */
        jam_knob(VARY,mode == APPROACH_AUTO ? 127 : 0);
        jam_part_knob(BASS_APPROACH,mode);
        jam_start(JAM_LIVE);
        ticks(2*BAR);
        assert(jam_pitch_step(0,14) == (mode == APPROACH_OFF ? 38 : 41)); /* F to G */
        ticks(1);
        assert(jam_pitch_step(0,0) == 43);
        ticks(2*BAR-1);
        assert(jam_pitch_step(0,14) == (mode == APPROACH_OFF ? 43 : 40)); /* E to D */
        ticks(1);
        assert(jam_pitch_step(0,0) == 38);
    }

    jam_init();
    jam_knob(VARY,0);
    jam_part_knob(BASS_APPROACH,APPROACH_ON);
    jam_global_edit(G_CHORD_ROOT,2,3); /* Written Eb between D and E. */
    jam_start(JAM_LIVE);
    ticks(BAR);
    jam_global_edit(G_CHORD_ROOT,2,7);
    ticks(BAR);
    assert(jam_pitch_step(0,14) == 38);
    ticks(1);
    assert(jam_pitch_step(0,0) == 39);
    ticks(PHRASE-1);
    assert(jam_pitch_step(0,14) == 41);
}

static void check_locked_harmony(void) {
    jam_init();
    jam_knob(VARY,0);
    jam_start(JAM_LIVE);
    ticks(5*BAR+1); /* Capture bars 2–5 so the chord changes move to bars 2 and 4. */
    assert(jam_capture(0,NULL) == JAM_OK);
    jam_stop();
    assert(jam_queue(0) == JAM_OK);
    assert(jam_lock(KEYS) == JAM_OK);
    assert(jam_queue(JAM_LIVE) == JAM_OK);
    jam_part_knob(BASS_APPROACH,APPROACH_ON);
    jam_start(JAM_LIVE);
    const int roots[] = {38,43,43,38};
    for (int bar=0; bar<4; ++bar) {
        ticks(BAR);
        assert(jam_pitch_step(0,0) == roots[bar]);
        if (bar == 0) assert(jam_pitch_step(0,14) == 41);
        if (bar == 2) assert(jam_pitch_step(0,14) == 40);
    }
}

static void check_ping_harmony(void) {
    jam_init();
    logged = 0;
    jam_knob(VARY, 0);
    jam_part_knob(KEY_ANSWER, ANSWER_MOST);
    jam_start(JAM_LIVE);
    ticks(2 * BAR + 1);
    jam_global_edit(G_SCALE, 0, MINOR_SCALE);
    ticks(2 * PHRASE - (2 * BAR + 1));

    int first[PHRASE] = {0}, heard[2][4] = {{0}};
    for (unsigned i = 0; i < logged; ++i) {
        JamEvent e = logbook[i].e;
        if (e.part != KEYS || !e.ping) continue;
        int pass = logbook[i].tick / PHRASE, tick = logbook[i].tick % PHRASE;
        int bar = tick / BAR;
        if (!pass) first[tick] = e.note;
        else {
            int shift = bar >= 2 && tick % BAR < BAR / 2;
            assert(first[tick] && e.note == first[tick] - shift);
            first[tick] = 0;
        }
        if (tick % BAR < BAR / 2) {
            int third = bar < 2 ? 5 : pass ? 10 : 11; /* F, Bb or B */
            assert(e.note % 12 == third);
            ++heard[pass][bar];
        }
    }
    for (int tick = 0; tick < PHRASE; ++tick) assert(!first[tick]);
    for (int bar = 0; bar < 4; ++bar) assert(heard[0][bar] && heard[1][bar]);
}

static void check_drum_editor(void) {
    jam_init();
    ui_init();
    tap_button(B_SEQ);
    tap_button(B_SEQ);
    assert(part_editor==DR_KICK && !jam_playing);
    for(int i=0;i<16;++i) {
        int before=jam_drum_mask(KICK,1);
        tap_key(white[i]);
        assert(jam_drum_mask(KICK,1)==(before^(1<<i)));
        assert(jam_drum_mask(KICK,2)&(1u<<i));
    }
    held_btn=1u<<B_EDIT;
    for(int i=1;i<15;++i) tap_key(white[i]);
    held_btn=0;
    if(!(jam_drum_mask(KICK,1)&1)) tap_key(white[0]);
    if(jam_drum_mask(KICK,1)&0x8000) tap_key(white[15]);
    int snare=jam_drum_mask(SNARE,1), initial=jam_drum_mask(KICK,1), changed=0;
    for(int roll=0;roll<4;++roll) {
        tap_button(B_SEL);
        int kick=jam_drum_mask(KICK,1);
        assert((kick&0x8001)==1 && jam_drum_mask(SNARE,1)==snare);
        changed |= kick!=initial;
    }
    assert(changed);
    for(int i=0;i<5;++i) tap_button(B_SEQ);
    assert(part_editor==DR_KIT);
    for(int lane=0;lane<LANES;++lane)
        for(int i=0;i<16;++i) {
            if(jam_drum_mask(lane,1)&(1u<<i)) jam_drum_step(lane,i,0);
            jam_drum_step(lane,i,0);
        }
    jam_lead_toggle();
    jam_part_knob(LEAD_LENGTH,127);
    jam_part_knob(CH_DENSITY,127);
    jam_part_knob(BASS_DENSITY,0);
    jam_part_knob(KEY_ANSWER,ANSWER_MOST);
    jam_knob(ENERGY,127);
    tap_button(B_PLAY);
    ticks(PHRASE+1);
    assert(jam_drum_mask(CLOSED_HAT,0)==65535 && !jam_drum_mask(OPEN_HAT,0));
    assert(jam_capture(0,NULL)==JAM_OK);
    assert(jam_take(0)->count>300 && jam_take(0)->count<=MAX_EVENTS);
}

static void verify_capture(int slot, unsigned begin) {
    const JamTake *t = jam_take(slot);
    unsigned count = 0;
    /* Compare with events sent to synthesis, including notes already sounding at the cut. */
    for (unsigned i = 0; i < logged; ++i) {
        unsigned at = logbook[i].tick;
        JamEvent e = logbook[i].e;
        if (at < begin) {
            if ((e.part != BASS && e.part != KEYS) || at + e.length <= begin)
                continue;
            e.length -= begin - at;
            at = begin;
        }
        if (at >= begin + PHRASE)
            continue;
        e.tick = at - begin;
        if (e.tick + e.length > PHRASE)
            e.length = PHRASE - e.tick;
        assert(count < t->count);
        assert(!memcmp(&e, &t->events[count++], sizeof e));
    }
    assert(count == t->count);
}

static void make_set(void) {
    jam_init();
    logged = 0;
    ui_init();
    tap_button(B_PLAY);
    assert(jam_playing && jam_capture(-1, NULL) == JAM_WAIT);
    ticks(6 * BAR + 81);
    enc_acc[EN_K4] = 23;
    ui_input_only();
    ticks(2 * BAR);
    assert(jam_bar == 9);
    tap_button(B_REC);
    assert(jam_take(0) && (jam_dirty & 1));
    assert(!strcmp(message, "A  BARS 5-8"));
    verify_capture(0, 4 * BAR);
    tap_key(0);
    ticks(BAR);
    assert(jam_mode == 0);
    tap_key(6);
    assert(jam_locks == (1u << BASS));
    assert(jam_mode == 0 && jam_pending == -2);
    tap_key(9);
    ticks(BAR);
    assert(jam_mode == JAM_LIVE);
    ticks(PHRASE);
    tap_button(B_REC);
    assert(jam_take(1) && jam_capture(-1, NULL) == JAM_FULL);
    now_ms += 500;
    ui_frame();
    assert(lit_keys == ((1u << 0) | (1u << 6)));
    const JamTake *a = jam_take(0), *b = jam_take(1);
    unsigned ib = 0, n_bass = 0;
    for (unsigned i = 0; i < a->count; i++)
        if (a->events[i].part == BASS) {
            while (ib < b->count && b->events[ib].part != BASS)
                ++ib;
            assert(ib < b->count && !memcmp(&a->events[i], &b->events[ib++], sizeof(JamEvent)));
            ++n_bass;
        }
    while (ib < b->count)
        assert(b->events[ib++].part != BASS);
    assert(n_bass > 10);
    for (int i = 0; i < 4; ++i)
        assert(a->bars[i].chord == b->bars[i].chord);
    unsigned ia = 0;
    ib = 0;
    for (;;) {
        while (ia < a->count && a->events[ia].part != KEYS)
            ++ia;
        while (ib < b->count && b->events[ib].part != KEYS)
            ++ib;
        if (ia == a->count || ib == b->count) {
            assert(ia != a->count || ib != b->count);
            break;
        }
        if (memcmp(&a->events[ia++], &b->events[ib++], sizeof(JamEvent)))
            break;
    }
    tap_button(B_PLAY);
    edit_seq();
    assert(page == PAGE_SET && !jam_playing);
    tap_key(0);
    tap_key(0);
    tap_key(2);
    tap_key(0);
    assert(jam_set.count == 4 && !memcmp(jam_set.order, "\0\0\1\0", 4));
    tap_button(B_SAVE);
    assert(!jam_dirty);
}

static void check_source_selection(void) {
    assert(!jam_playing && jam_take(0) && jam_take(1));
    tap_button(B_HOME);
    tap_key(2);
    assert(!jam_playing && jam_mode == 1);
    tap_button(B_ENV);
    tap_key(0);
    tap_button(B_HOME);
    assert(!jam_playing && jam_mode == 1);
    tap_button(B_PLAY);
    ticks(20);
    tap_key(0);
    tap_button(B_HOME);
    assert(jam_playing && jam_mode == 1 && jam_tick == 19 && jam_pending == 0);
    ticks(BAR);
    assert(jam_mode == 0);
    tap_button(B_PLAY);
    tap_button(B_ENV);
    tap_button(B_HOME);
    tap_key(9);
    tap_button(B_HOME);
    assert(!jam_playing && jam_mode == JAM_LIVE);
}

static void check_lead(void) {
    jam_init();
    ui_init();
    tap_button(B_ARP);
    assert(part_editor == LD_PHRASE && !jam_lead_enabled());
    tap_key(white[0]);
    jam_set.version = MOTIF_VERSION;
    jam_global_edit(G_ROOT,0,0);
    jam_global_edit(G_SCALE,0,RYUKYU_SCALE);
    jam_global_edit(G_SLOT_TYPE,2,HOLD);
    jam_part_knob(KEY_ANSWER,ANSWER_MOST);
    jam_knob(VARY,0);
    uint8_t cells[64];
    jam_lead_contour(cells);
    assert(cells[0]==64 && cells[6]==65 && cells[10]==67 && cells[48]==71 && cells[50]==72);
    assert(cells[20]==0);
    logged = 0;
    jam_start(JAM_LIVE);
    ticks(PHRASE+1);
    assert(jam_capture(0,NULL)==JAM_OK);
    const JamTake *a = jam_take(0);
    int replies = 0, melody = 0;
    for (int i=0; i<a->count; ++i) {
        JamEvent note = a->events[i];
        melody += note.part == LEAD;
        if (!note.ping) continue;
        ++replies;
        for (int j=0; j<a->count; ++j) {
            JamEvent lead = a->events[j];
            assert(lead.part != LEAD || lead.tick+lead.length <= note.tick || note.tick+note.length <= lead.tick);
        }
    }
    assert(melody == 9 && replies > 0);
    jam_stop();
    jam_part_knob(LEAD_REST,0);
    jam_part_knob(LEAD_LENGTH,127);
    JamLeadPhrase original, edited;
    jam_lead_plan(&original,&jam_set,NULL,0,0);
    assert(original.count == 10);
    assert(original.notes[4].note == original.notes[0].note && original.notes[5].note == original.notes[1].note);
    assert(original.notes[3].tick < 2*BAR && original.notes[3].tick+original.notes[3].length > 2*BAR);
    jam_start(JAM_LIVE);
    ticks(2*BAR+1);
    held_btn = (1u<<B_EDIT)|(1u<<B_SEL);
    ui_input_only();
    held_btn = 0;
    ui_input_only();
    tap_button(B_ARP);
    assert(part_editor == LD_MIX);
    jam_lead_generate(1);
    assert(jam_set.opening==0 && jam_set.ending==2);
    jam_lead_plan(&edited,&jam_set,NULL,0,0);
    assert(!memcmp(original.notes,edited.notes,4*sizeof(JamEvent)));
    ticks(2*BAR);
    assert(jam_capture(0,NULL)==JAM_OK);
    ticks(PHRASE);
    assert(jam_capture(1,NULL)==JAM_OK);
    for (int slot=0; slot<2; ++slot) {
        const JamLeadPhrase *expected = slot ? &edited : &original;
        const JamTake *take = jam_take(slot);
        int count=0;
        for (int i=0; i<take->count; ++i)
            if (take->events[i].part==LEAD) {
                assert(count<expected->count);
                assert(!memcmp(&take->events[i],&expected->notes[count++],sizeof(JamEvent)));
            }
        assert(count==expected->count);
    }
    ticks(2*BAR);
    assert(jam_capture(1,NULL)==JAM_OK);
    int carried=0;
    const JamTake *shifted=jam_take(1);
    for (int i=0;i<shifted->count;++i) {
        JamEvent e=shifted->events[i];
        if (e.part==LEAD && !e.tick && e.length==original.notes[3].tick+original.notes[3].length-2*BAR)
            ++carried;
    }
    assert(carried==1);
    jam_stop();
    jam_global_edit(G_ROOT,0,5);
    JamLeadPhrase transposed;
    jam_lead_plan(&transposed,&jam_set,NULL,0,0);
    for(int i=0;i<edited.count;++i) {
        JamEvent e=edited.notes[i];
        e.note+=5;
        assert(!memcmp(&e,&transposed.notes[i],sizeof e));
    }
    JamTake keys = {0};
    for(int i=0;i<4;++i) keys.bars[i].harmony = (JamChord){0,ROOT_CHORD,TRIAD};
    jam_lead_plan(&transposed,&jam_set,&keys,0,0);
    assert(transposed.notes[6].note%12==0);
    jam_global_edit(G_SCALE,0,CUSTOM_SCALE);
    for(int i=1;i<12;++i)
        if (jam_edit_mask() & (1u<<i)) jam_toggle_scale_note((5+i)%12);
    jam_lead_plan(&transposed,&jam_set,NULL,0,0);
    unsigned octaves=0;
    for(int i=0;i<transposed.count;++i) {
        assert(transposed.notes[i].note%12==5 && transposed.notes[i].tick==edited.notes[i].tick);
        octaves |= 1u<<(transposed.notes[i].note/12);
    }
    assert(octaves & (octaves-1));
}

static void check_motif_variations(void) {
    jam_init();
    jam_lead_toggle();
    jam_set.version = MOTIF_VERSION;
    unsigned entries=0, counts=0;
    for (int scale=0; scale<SCALE_COUNT; ++scale) {
        jam_global_edit(G_SCALE,0,scale);
        if (scale==CUSTOM_SCALE) jam_set.harmony.custom_mask=1;
        unsigned mask=jam_edit_mask();
        for (unsigned seed=0; seed<64; ++seed) {
            jam_set.opening=seed;
            jam_part_knob(LEAD_LEAP,seed&1 ? 0 : 127);
            jam_part_knob(LEAD_RANGE,1+seed%3);
            jam_part_knob(LEAD_REST,seed%3 == 0 ? 0 : seed%3 == 1 ? 64 : 127);
            jam_part_knob(LEAD_LENGTH,seed&2 ? 127 : 1);
            JamLeadPhrase initial;
            jam_set.ending=0;
            jam_lead_plan(&initial,&jam_set,NULL,0,0);
            int opening=0;
            while (opening<initial.count && initial.notes[opening].tick<2*BAR) ++opening;
            if (seed%5==2 && jam_scale_size(mask)>=3) {
                assert(initial.notes[0].tick==BAR-48 && initial.notes[1].tick==BAR);
                assert(initial.notes[0].note<initial.notes[1].note && initial.notes[1].note>initial.notes[2].note);
            }
            entries |= 1u << (initial.notes[0].tick/24);
            for (int ending=0; ending<8; ++ending) {
                JamLeadPhrase answer;
                jam_set.ending=ending;
                jam_lead_plan(&answer,&jam_set,NULL,0,0);
                assert(answer.count>opening && answer.count<=sizeof answer.notes/sizeof answer.notes[0]);
                assert(!memcmp(initial.notes,answer.notes,opening*sizeof(JamEvent)));
                assert(answer.notes[opening].tick>=2*BAR);
                counts |= 1u<<answer.count;
                for (int j=0; j<answer.count; ++j) {
                    JamEvent e=answer.notes[j];
                    int interval=e.note-60-jam_set.root;
                    assert(interval>=0 && interval<=12*jam_part_value(LEAD_RANGE));
                    assert(mask & (1u<<(interval%12)));
                    int next=j+1<answer.count ? answer.notes[j+1].tick : PHRASE;
                    assert(e.length && e.tick+e.length<=next && e.tick%48==0);
                }
            }
        }
    }
    assert((entries & 1) && (entries & (1u<<14)));
    assert((counts & (1u<<6)) && (counts & (1u<<12)));
}

static void check_riff_cycle(void) {
    jam_init();
    jam_lead_toggle();
    for (int scale=0; scale<SCALE_COUNT; ++scale) {
        jam_global_edit(G_SCALE,0,scale);
        for (int seed=0; seed<60; ++seed) {
            if (scale==CUSTOM_SCALE) jam_set.harmony.custom_mask=seed&2 ? 0x201 : 1;
            jam_lead_generate(0);
            jam_part_knob(LEAD_RANGE,1+seed%3);
            jam_part_knob(LEAD_LENGTH,seed&1 ? 1 : 127);
            jam_part_knob(LEAD_LEAP,seed&2 ? 0 : 127);
            jam_part_knob(LEAD_REST,seed%3==0 ? 0 : seed%3==1 ? 64 : 127);
            JamLeadPhrase first;
            jam_lead_plan(&first,&jam_set,NULL,0,0);
            int reply=0;
            while (reply<first.count && first.notes[reply].tick<2*BAR) ++reply;
            for (unsigned stage=0; stage<4; ++stage) {
                JamLeadPhrase p;
                jam_lead_plan(&p,&jam_set,NULL,stage,stage);
                assert(p.count>reply+2 && p.count<=12);
                assert(!memcmp(p.notes,first.notes,reply*sizeof(JamEvent)));
                for (int i=0; i<2; ++i) {
                    assert(p.notes[reply+i].note==p.notes[i].note);
                    assert(p.notes[reply+i].velocity==p.notes[i].velocity);
                    assert(p.notes[reply+i].tick-p.notes[reply].tick==p.notes[i].tick-p.notes[0].tick);
                }
                JamEvent end=p.notes[p.count-1], base=first.notes[first.count-1];
                if (stage<3 && jam_scale_size(jam_edit_mask())>1)
                    assert((end.note-jam_set.root)%12!=0);
                if (stage==1) {
                    assert(p.count==first.count && end.length>base.length);
                    end.length=base.length;
                    assert(!memcmp(&base,&end,sizeof end));
                    assert(!memcmp(p.notes,first.notes,(p.count-1)*sizeof end));
                }
                if (stage==2) assert(end.tick==3*BAR-48 && end.tick+end.length>3*BAR);
                if (stage==3) {
                    assert(end.note>base.note && (end.note-jam_set.root)%12==0);
                    if (scale==RYUKYU_SCALE) {
                        assert(p.notes[p.count-3].note==end.note-5 && p.notes[p.count-2].note==end.note-1);
                    }
                }
                for (int i=0; i<p.count; ++i) {
                    JamEvent e=p.notes[i];
                    int offset=e.note-60-jam_set.root;
                    int next=i+1<p.count ? p.notes[i+1].tick : PHRASE;
                    assert(offset>=0 && offset<=12*jam_part_value(LEAD_RANGE));
                    assert(jam_edit_mask() & (1u<<(offset%12)));
                    assert(e.length && e.tick%48==0 && e.tick+e.length<=next);
                }
            }
        }
    }
}

static void check_lead_repeat(void) {
    JamEvent reference[24];
    unsigned count = 0;
    const int modes[] = {REPEAT_NORMAL, REPEAT_HALF, REPEAT_DOUBLE};
    for (unsigned m=0; m<3; ++m) {
        int repeat = modes[m], period = (2 << repeat)*BAR;
        jam_init();
        jam_lead_toggle();
        jam_knob(VARY,0);
        jam_part_knob(LEAD_REPEAT,repeat);
        for (int i=0; i<4; ++i) jam_global_edit(G_SLOT_TYPE,i,HOLD);
        logged = 0;
        jam_start(JAM_LIVE);
        ticks(1);
        int ends = repeat == REPEAT_HALF ? 10 : repeat == REPEAT_DOUBLE ? 0 : 12;
        assert(jam_lead_ending_bars()==ends);
        ticks(PHRASE);
        assert(jam_lead_ending_bars()==(repeat == REPEAT_DOUBLE ? 15 : ends));
        ticks(2*period-PHRASE);
        unsigned seen = 0;
        for (unsigned i=0; i<logged && logbook[i].tick<2u*period; ++i) {
            JamEvent e = logbook[i].e;
            if (e.part != LEAD) continue;
            if (m==0 && logbook[i].tick<PHRASE) {
                assert(count<24);
                reference[count] = e;
                reference[count++].tick = logbook[i].tick;
            } else {
                JamEvent ref = reference[seen % count];
                assert(logbook[i].tick == seen/count*period + ref.tick*period/PHRASE);
                assert(e.note == ref.note && e.velocity == ref.velocity);
                assert(e.length == ref.length*period/PHRASE);
            }
            ++seen;
        }
        assert(count && seen==2*count);
        assert(jam_capture(0,NULL)==JAM_OK);
        const JamTake *take=jam_take(0);
        unsigned captured=0;
        for (unsigned i=0; i<take->count; ++i) {
            JamEvent e=take->events[i];
            if (e.part!=LEAD) continue;
            assert(e.tick+e.length<=PHRASE);
            ++captured;
        }
        assert(captured);
    }
}

static void check_groove_generate(void) {
    jam_init();
    ui_init();
    jam_knob(VARY,0);
    jam_global_edit(G_CHORD_ROOT,1,7);
    jam_drum_step(KICK,3,0);
    JamHarmony original=jam_set.harmony;
    uint8_t old[64], heard[64], preview[64];
    jam_lead_contour(old);
    tap_button(B_PLAY);
    ticks(BAR+BAR/2);
    int kick=jam_drum_mask(KICK,1);
    tap_button(B_SEL);
    tap_button(B_SEL);
    assert(!strcmp(message,"NEW LEAD BAR 3"));
    assert(jam_lead_enabled() && jam_pending==JAM_LIVE);
    assert(!memcmp(&jam_set.harmony,&original,sizeof original));
    assert(kick==jam_drum_mask(KICK,1));
    ticks(BAR/2);
    jam_lead_contour(heard);
    assert(jam_bar==2 && !memcmp(heard,old,sizeof old));
    ticks(1);
    jam_lead_contour(heard);
    assert(jam_bar==3 && jam_phrase_slot()==0 && memcmp(heard,old,sizeof old));
    jam_stop();
    kick=jam_drum_mask(KICK,1);
    int kit[LANES];
    for (int lane=0; lane<LANES; ++lane) kit[lane]=jam_drum_mask(lane,1);
    jam_lead_contour(preview);
    assert(!memcmp(preview,heard,sizeof heard));

    held_btn=(1u<<B_EDIT)|(1u<<B_SEL);
    ui_input_only();
    held_btn=0;
    ui_input_only();
    assert(!jam_playing && jam_set.harmony.melody!=original.melody);
    assert(memcmp(&jam_set.harmony.slots[0],&original.slots[0],sizeof(JamSlot)));
    assert(!memcmp(&jam_set.harmony.slots[1],&original.slots[1],sizeof(JamSlot)));
    assert(jam_set.harmony.slots[3].type==HOLD && jam_set.harmony.scale==original.scale);
    assert((kick & (1<<3))==(jam_drum_mask(KICK,1) & (1<<3)));
    int changed=0;
    for (int lane=0; lane<LANES; ++lane) changed |= kit[lane]!=jam_drum_mask(lane,1);
    assert(changed);
    jam_lead_contour(preview);
    assert(memcmp(preview,heard,sizeof heard));
}

static void check_navigation(void) {
    const int buttons[] = {B_ENV, B_ARP, B_LFO, B_SEQ};
    const int starts[] = {CH_OV, LD_PHRASE, BA_OV, DR_KIT};
    const int modes[] = {JAM_LIVE, JAM_LIVE, 0, 1, JAM_SET};
    for (int test = 0; test < 5; ++test) {
        int mode = modes[test];
        jam_stop();
        if (test) {
            jam_start(mode);
            ticks(20);
            assert(jam_queue(0) == JAM_OK);
        }
        int source = jam_source, pending = jam_pending, locks = jam_locks, tick = jam_tick;
        for (int p = 0; p < 4; ++p) {
            int count = p == 3 ? 6 : p == 1 ? 6 : 3;
            for (int n = 0; n <= count; ++n) {
                tap_button(buttons[p]);
                assert(part_editor == (p == 1 && n == 5 ? LD_TIMING : starts[p] + n % count));
            }
        }
        for (int global = 0; global < 4; ++global) {
            tap_button(B_HOME);
            assert(page == global);
            if (page == PAGE_MIXER) {
                for (int i=0; i<4; ++i) enc_acc[EN_K1+i] = -1-i;
                enc_acc[EN_ALGO] = -5;
                ui_input_only();
                for (int i=0; i<5; ++i) assert(jam_part_value(MIX_DRUMS+i)==126-i);
                for (int i=0; i<5; ++i) jam_part_knob(MIX_DRUMS+i,127);
            }
        }
        assert(jam_mode == mode && jam_source == source && jam_pending == pending &&
               jam_locks == locks && jam_playing == !!test && jam_tick == tick);
    }
    jam_stop();
}

static double hat_tail(int legacy) {
    jam_init();
    JamBar bar = {.level = {100}, .legacy_drums = legacy};
    JamEvent hat = {.part = DRUMS, .note = 46, .velocity = 110, .length = 16};
    int32_t audio[4096];
    jam_note(&hat, &bar);
    jam_render(audio, 512, 4096);
    hat.note = 42;
    hat.velocity = 0;
    jam_note(&hat, &bar);
    jam_render(audio, 2048, 4096);
    double energy = 0;
    for (int i = 3072; i < 4096; i += 2)
        energy += (double)audio[i] * audio[i];
    return energy;
}

static int send(unsigned cmd, unsigned id, unsigned offset, const uint8_t *body, unsigned n) {
    uint8_t frame[8 + 2 * W_CHUNK] = {0x7d, 'J', '1', 1, cmd, id, offset % 128, offset / 128};
    for (unsigned i = 0; i < n; i++) {
        frame[8 + 2 * i] = body[i] >> 4;
        frame[9 + 2 * i] = body[i] & 15;
    }
    answer_size = 0;
    assert(panel_wire(frame, 8 + 2 * n) && answer_size >= 11 && answer[0] == 0xf0 &&
           answer[answer_size - 1] == 0xf7);
    assert(answer[5] == (cmd | 64) && answer[6] == id);
    return answer[9];
}

static void check_files(void) {
    uint8_t original[MAX_FILE], disk[MAX_FILE], changed[MAX_FILE];
    unsigned n = jam_encode(original, sizeof original);
    assert(n && send(W_HELLO, 1, 0, NULL, 0) == 0);
    assert(send(W_SNAPSHOT, 1, 0, NULL, 0) == 0);
    assert(answer[10] + 128u * answer[11] == n);
    for (unsigned i = 0; i < n; i += W_CHUNK) {
        assert(send(W_READ, 1, i, NULL, 0) == 0);
        unsigned k = n - i < W_CHUNK ? n - i : W_CHUNK;
        assert(answer_size == (int)(11 + 2 * k));
        for (unsigned j = 0; j < k; j++)
            disk[i + j] = answer[10 + j * 2] * 16 + answer[11 + j * 2];
    }
    assert(!memcmp(original, disk, n));
    jam_init();
    load_saved();
    assert((unsigned)jam_encode(changed, sizeof changed) == n && !memcmp(original, changed, n));
    jam_start(JAM_LIVE);
    assert(send(W_BEGIN, 2, n, NULL, 0) == JAM_BUSY);
    jam_stop();
    assert(!send(W_BEGIN, 2, n, NULL, 0));
    assert(!send(W_WRITE, 2, 0, original, W_CHUNK));
    assert(send(W_COMMIT, 2, n, NULL, 0) == JAM_INVALID);
    jam_init();
    load_saved();
    assert((unsigned)jam_encode(changed, sizeof changed) == n && !memcmp(original, changed, n));
    strcpy(jam_set.name, "Restored Jam");
    assert((unsigned)jam_encode(changed, sizeof changed) == n);
    for (int attempt = 0; attempt < 3; attempt++) {
        assert(!send(W_BEGIN, 3, n, NULL, 0));
        memcpy(disk, changed, n);
        if (attempt == 0)
            disk[100] ^= 1;
        if (attempt == 1)
            host_cut = 2;
        for (unsigned i = 0; i < n; i += W_CHUNK) {
            unsigned k = n - i > W_CHUNK ? W_CHUNK : n - i;
            assert(!send(W_WRITE, 3, i, disk + i, k));
            assert(!send(W_WRITE, 3, i, disk + i, k));
        }
        assert(send(W_COMMIT, 3, n, NULL, 0) == (attempt == 2 ? JAM_OK : JAM_INVALID));
        if (attempt == 2)
            assert(!send(W_COMMIT, 3, n, NULL, 0));
        host_cut = -1;
        host_dead = 0;
        jam_init();
        load_saved();
        assert((unsigned)jam_encode(disk, sizeof disk) == n);
        assert(!memcmp(disk, attempt == 2 ? changed : original, n));
    }
    disk[4] = RIFF_CYCLE_VERSION+1;
    JamSet temp;
    assert(!jam_decode(disk, n, &temp));
    jam_start(JAM_SET);
    unsigned total = 0;
    while (jam_playing && total <= 4u * PHRASE) {
        jam_clock();
        total++;
    }
    assert(total == 4u * PHRASE + 1 && !jam_playing);
    assert(host_flash_xruns == 0);
}

static void little(FILE *f, unsigned x, int n) {
    while (n--) {
        fputc(x & 255, f);
        x >>= 8;
    }
}
static FILE *output(const char *dir, const char *name) {
    char path[1024];
    snprintf(path, sizeof path, "%s/%s", dir, name);
    FILE *f = fopen(path, "wb");
    if (!f) {
        perror(path);
        exit(1);
    }
    return f;
}
static void wav(const char *dir, const char *name, int bars) {
    unsigned frames =
        (unsigned)(((uint64_t)bars * 4u * 60u * 44100u + jam_set.bpm - 1) / jam_set.bpm);
    FILE *f = output(dir, name);
    fwrite("RIFF", 1, 4, f);
    little(f, 36 + frames * 4, 4);
    fwrite("WAVEfmt ", 1, 8, f);
    little(f, 16, 4);
    little(f, 1, 2);
    little(f, 2, 2);
    little(f, 44100, 4);
    little(f, 176400, 4);
    little(f, 4, 2);
    little(f, 16, 2);
    fwrite("data", 1, 4, f);
    little(f, frames * 4, 4);
    int peak = 0;
    while (frames) {
        unsigned n = frames > 256 ? 256 : frames;
        int32_t samples[512];
        jam_render(samples, n, 4096);
        for (unsigned i = 0; i < 2 * n; i++) {
            int value = samples[i] / 256;
            if (abs(value) > peak)
                peak = abs(value);
            little(f, (unsigned)value, 2);
        }
        frames -= n;
    }
    assert(peak > 1000 && peak < 32767);
    fclose(f);
}
static void check_boundaries(void) {
    jam_init();
    jam_set.used[0] = 1;
    JamTake *a = &jam_set.takes[0];
    for (int b = 0; b < 4; ++b)
        a->bars[b] = (JamBar){.patch = {0, 1, 2}, .level = {100, 100, 100}};
    a->events[0] = (JamEvent){5, 1000, KEYS, 64, 90, 0};
    a->count = 1;
    jam_start(0);
    ticks(6 * BAR + 1);
    assert(jam_capture(1, NULL) == JAM_OK);
    const JamTake *b = jam_take(1);
    assert(b->events[0].tick == 0 && b->events[0].length == 237);
    assert(b->events[1].tick == 2 * BAR + 5 && b->events[1].length == 2 * BAR - 5);
    jam_init();
    jam_start(JAM_LIVE);
    for (int i = 0; i < PHRASE; i++) {
        jam_knob(ECHO, i % 128);
        jam_clock();
    }
    jam_clock();
    assert(jam_capture(-1, NULL) == JAM_OVERFLOW && !jam_take(0));
}

static void wire_stdio(void) {
    char line[512];
    uint8_t raw[256];
    jam_init();
    load_saved();
    while (fgets(line, sizeof line, stdin)) {
        unsigned n = 0;
        while (n < sizeof raw && line[2 * n] && line[2 * n] != '\n') {
            unsigned byte;
            if (sscanf(line + 2 * n, "%2x", &byte) != 1)
                break;
            raw[n++] = (uint8_t)byte;
        }
        answer_size = 0;
        if (n >= 2 && raw[0] == 240 && raw[n - 1] == 247)
            panel_wire(raw + 1, n - 2);
        for (int i = 0; i < answer_size; i++)
            printf("%02x", answer[i]);
        puts("");
        fflush(stdout);
    }
}

int main(int argc, char **argv) {
    if (argc == 2 && !strcmp(argv[1], "--wire")) {
        wire_stdio();
        return 0;
    }
    if (argc == 2 && !strcmp(argv[1], "--test")) {
        make_set();
        check_source_selection();
        check_navigation();
        check_files();
        check_boundaries();
        check_phrase_hold();
        check_part_pages();
        check_mixer_audio();
        check_performance_panel();
        check_knob_speed();
        check_harmony();
        check_ping_harmony();
        check_custom_scale();
        check_ryukyu();
        check_lead();
        check_motif_variations();
        check_riff_cycle();
        check_lead_repeat();
        check_groove_generate();
        check_borrowed_bass();
        check_bass_approach();
        check_locked_harmony();
        check_drum_editor();
        assert(hat_tail(0) * 10 < hat_tail(1));
        for (int patch = 2; patch <= 5; ++patch)
            assert(keys_brightness(patch, 127) > keys_brightness(patch, 0));
        for (int patch = PATCH_BELL; patch <= PATCH_MALLET; ++patch)
            assert(keys_brightness(patch, 127) > keys_brightness(patch, 0));
        puts("PASS: panel capture, synth event log, bass lock, order, flash and USB round trips");
        return 0;
    }
    if (argc == 3 && !strcmp(argv[1], "--demo")) {
        make_set();
        uint8_t file[MAX_FILE];
        unsigned n = jam_encode(file, sizeof file);
        FILE *f = output(argv[2], "evening-jam.jam1");
        fwrite(file, 1, n, f);
        fclose(f);
        jam_init();
        load_saved();
        jam_start(JAM_SET);
        wav(argv[2], "evening-jam.wav", 16);
        jam_init();
        jam_start(JAM_LIVE);
        wav(argv[2], "funk.wav", 4);
        jam_init();
        jam_knob(PULSE, 112);
        jam_start(JAM_LIVE);
        wav(argv[2], "electronic.wav", 4);
        return 0;
    }
    fprintf(stderr, "Usage: jam-host --test | --demo DIR\n");
    return 2;
}
