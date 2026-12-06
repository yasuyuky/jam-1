#include "jam.h"

enum { RATE = 44100, VOICES = 16, DELAY = 32768 };
typedef struct {
    float phase, step, envelope, decay, color, brightness, attack;
    unsigned gate;
    uint8_t part, patch, note;
} Voice;

static Voice voices[VOICES];
static float pitch[128], sine[256];
static int16_t delay[DELAY] JAM_POOL;
static unsigned delay_pos, delay_time, clock_phase;
static float echo;
static uint32_t noise;

void jam_audio_clock_reset(void) { clock_phase = RATE * 60u; }

void jam_sound_init(void) {
    pitch[69] = 440.0f / RATE;
    for (int i = 70; i < 128; ++i)
        pitch[i] = pitch[i - 1] * 1.059463094f;
    for (int i = 68; i >= 0; --i)
        pitch[i] = pitch[i + 1] / 1.059463094f;
    for (int i = 0; i < 256; ++i) {
        float x = i / 64.0f;
        if (x >= 2)
            x -= 4;
        float y = x * (2.0f - (x < 0 ? -x : x));
        sine[i] = y * (0.775f + 0.225f * (y < 0 ? -y : y));
    }
    for (unsigned i = 0; i < DELAY; ++i)
        delay[i] = 0;
    for (int i = 0; i < VOICES; ++i)
        voices[i] = (Voice){0};
    delay_pos = 0;
    noise = 7;
}

void jam_sound_bar(const JamBar *bar) {
    echo = bar->knobs[ECHO] / 127.0f;
    delay_time = (RATE * 45u) / jam_set.bpm;
}

void jam_release(void) {
    for (int i = 0; i < VOICES; ++i)
        voices[i].gate = 0;
}

void jam_note(const JamEvent *e, const JamBar *bar) {
    if (e->part == CONTROL) {
        if (e->note == ECHO)
            echo = e->velocity / 127.0f;
        return;
    }
    Voice *v = &voices[0];
    for (int i = 0; i < VOICES; ++i)
        if (voices[i].envelope < v->envelope)
            v = &voices[i];
    *v = (Voice){.step = pitch[e->note],
                 .part = e->part,
                 .patch = bar->patch[e->part],
                 .note = e->note,
                 .color = bar->tone[e->part] / 127.0f,
                 .brightness = 1.0f + (bar->tone[e->part] - 78) / 90.0f,
                 .attack = 0.0f,
                 .gate = (unsigned)e->length * RATE * 60u / (jam_set.bpm * JAM_PPQ),
                 .envelope = e->velocity * bar->level[e->part] / (127.0f * 127.0f)};
    v->decay = v->patch == 4 ? 0.999995f : v->part == BASS ? 0.99988f : 0.9998f;
    if (e->part == DRUMS) {
        v->gate = RATE;
        v->step = (e->note == 36 ? 49.0f : 180.0f) / RATE;
        v->decay = e->note == 46 ? 0.99963f : e->note == 42 ? 0.9981f : 0.99945f;
    }
}

static float wave(float phase) { return sine[(unsigned)(phase * 256.0f) & 255u]; }

static float sample(Voice *v) {
    if (v->envelope < 0.00015f) {
        v->envelope = 0;
        return 0;
    }
    float p = v->phase, s;
    if (v->part == DRUMS) {
        noise = 1664525u * noise + 1013904223u;
        float hiss = (int32_t)noise / 2147483648.0f;
        if (v->note == 36 || v->note == 45)
            s = wave(p) * 0.62f;
        else if (v->note == 38)
            s = (hiss * 0.75f + wave(p) * 0.25f) * 0.44f;
        else
            s = hiss * 0.20f;
        v->phase += v->step * (1.0f + 4.0f * v->envelope * v->envelope);
    } else {
        s = wave(p);
        float harmonic = wave(2 * p);
        if (v->part == BASS)
            s = 0.34f * s + 0.12f * harmonic * v->color;
        else {
            switch (v->patch) {
            case 2:
                s = 0.13f * s + 0.10f * v->brightness * wave(3 * p)
                    + 0.05f * v->brightness * wave(5 * p);
                break;
            case 3:
                s = 0.22f * wave(1 + p + 0.15f * v->brightness * v->envelope * harmonic);
                break;
            case 4:
                s = 0.14f * s + 0.09f * v->brightness * harmonic + 0.07f * v->brightness * wave(3 * p);
                break;
            default:
                s = 0.14f * s + 0.13f * v->brightness * (2 * p - 1);
                break;
            }
            s *= 0.7f + 0.5f * v->color;
        }
        v->phase += v->step;
    }
    if (v->phase >= 1)
        v->phase -= 1;
    v->attack += (1.0f - v->attack) * 0.025f;
    float out = s * v->envelope * v->attack;
    v->envelope *= v->gate ? v->decay : 0.997f;
    if (v->gate)
        --v->gate;
    return out;
}

static int32_t pcm(float sample_value, unsigned gain) {
    float v = sample_value * (gain * (0.72f / 4096.0f));
    if (v > 1)
        v = 1;
    if (v < -1)
        v = -1;
    return (int32_t)(v * 8388607.0f);
}

void jam_render(int32_t *stereo, unsigned frames, unsigned gain) {
    for (unsigned i = 0; i < frames; ++i) {
        if (jam_playing) {
            if (clock_phase >= RATE * 60u) {
                clock_phase -= RATE * 60u;
                jam_clock();
            }
            clock_phase += jam_set.bpm * JAM_PPQ;
        }
        float dry = 0, keys = 0;
        for (int j = 0; j < VOICES; ++j) {
            float s = sample(&voices[j]);
            if (voices[j].part == KEYS)
                keys += s;
            else
                dry += s;
        }
        float wet = delay[(delay_pos - delay_time) & (DELAY - 1)] / 16384.0f;
        float send = keys * echo + wet * 0.39f;
        if (send > 1.99f)
            send = 1.99f;
        if (send < -1.99f)
            send = -1.99f;
        delay[delay_pos++ & (DELAY - 1)] = (int16_t)(send * 16384.0f);
        stereo[2 * i] = pcm(dry + keys + wet * 0.42f, gain);
        stereo[2 * i + 1] = pcm(dry + keys + wet * 0.64f, gain);
    }
}
