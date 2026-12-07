#include "jam.h"

enum { RATE = 44100, VOICES = 16, DELAY = 32768 };
typedef struct {
    float phase, step, envelope, decay, color, brightness, attack, attack_rate, release_rate;
    unsigned gate;
    uint8_t part, patch, note, ping, bus;
} Voice;

static Voice voices[VOICES], lead_voice;
static float pitch[128], sine[256];
static int16_t delay[DELAY] JAM_POOL;
static unsigned delay_pos, delay_time, clock_phase;
static float echo, ping_echo, lead_echo;
enum { MIX_CHANNELS = MIX_PINGS - MIX_DRUMS + 1 };
static float mix_gain[MIX_CHANNELS];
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
    lead_voice = (Voice){0};
    for (int i=0; i<MIX_CHANNELS; ++i) mix_gain[i] = 1;
    delay_pos = 0;
    noise = 7;
}

void jam_sound_tempo(void) { delay_time = (RATE * 45u) / jam_tempo; }

void jam_sound_bar(const JamBar *bar) {
    echo = bar->knobs[ECHO] / 127.0f;
    lead_echo = bar->lead.echo / 127.0f;
    ping_echo = bar->ping_echo / 127.0f;
    jam_sound_tempo();
}

void jam_release_lead(void) { lead_voice.gate = 0; }

void jam_release(void) {
    jam_release_lead();
    for (int i = 0; i < VOICES; ++i)
        voices[i].gate = 0;
}

void jam_note(const JamEvent *e, const JamBar *bar) {
    if (e->part == CONTROL) {
        if (e->note == ECHO)
            echo = e->velocity / 127.0f;
        return;
    }
    if (e->part == DRUMS && e->note == 42 && !bar->legacy_drums)
        for (int i=0; i<VOICES; ++i)
            if (voices[i].part == DRUMS && voices[i].note == 46) voices[i].gate = 0;
    int ping = e->part == KEYS && e->ping;
    int envelope = e->part == BASS ? 0 : ping ? 2 : 1;
    int lead = e->part == LEAD;
    int tone = lead ? bar->lead.bright : ping ? bar->ping_tone : bar->tone[e->part];
    int level = lead ? bar->lead.level : ping ? bar->ping_level : bar->level[e->part];
    Voice *v = &voices[0];
    for (int i = 0; i < VOICES; ++i)
        if (voices[i].envelope < v->envelope)
            v = &voices[i];
    if (lead) v = &lead_voice;
    *v = (Voice){.step = pitch[e->note],
                 .part = e->part,
                 .patch = lead ? bar->lead.patch : ping ? bar->ping_patch : bar->patch[e->part],
                 .ping = ping,
                 .bus = lead ? MIX_LEAD-MIX_DRUMS : ping ? MIX_PINGS-MIX_DRUMS : e->part,
                 .note = e->note,
                 .color = tone / 127.0f,
                 .brightness = 1.0f + (tone - 78) / 90.0f,
                 .attack_rate = e->part == DRUMS || lead ? 0.025f : 0.025f / (1 + 0.5f*bar->attack[envelope]),
                 .release_rate = lead || e->part == DRUMS ? 0.997f : 1.0f - 0.003f / (1 + 0.1f*bar->release[envelope]),
                 .gate = (unsigned)e->length * RATE * 60u / (jam_tempo * JAM_PPQ),
                 .envelope = e->velocity * level / (127.0f * 127.0f)};
    v->decay = v->patch == 4 ? 0.999995f : v->part == BASS ? 0.99988f : 0.9998f;
    if (lead || v->patch == PATCH_REED) v->decay = 0.999995f;
    if (v->patch == PATCH_BELL) v->decay = 0.99993f;
    if (v->patch == PATCH_MALLET) v->decay = 0.99970f;
    if (e->part == BASS)
        v->color *= (64 + bar->bass_bright) / 128.0f;
    if (e->part == DRUMS) {
        int lane = e->note == 36 ? KICK : e->note == 38 ? SNARE : e->note == 46 ? OPEN_HAT
                 : e->note == 42 ? CLOSED_HAT : CLAP;
        int kit = bar->kit[lane];
        v->patch = kit;
        v->gate = RATE;
        v->step = (e->note == 36 ? 49.0f : 180.0f) / RATE;
        v->decay = e->note == 46 ? 0.99963f : e->note == 42 ? 0.9981f : 0.99945f;
        if (kit) {
            const float pitch_ratio[] = {1.0f,0.74f,1.38f,0.93f,1.85f};
            const float decay_ratio[] = {1.0f,0.76f,1.7f,1.15f,1.35f};
            v->step *= pitch_ratio[kit];
            v->decay = 1.0f-(1.0f-v->decay)*decay_ratio[kit];
        }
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
        else if (v->note == 39)
            s = hiss * (0.25f + 0.18f*wave(4*p));
        else
            s = hiss * 0.20f;
        if (v->patch == 4) s = 0.62f*s + 0.12f*wave(5*p)*wave(7*p);
        if (v->patch == 3) s = 0.7f*s + 0.06f*wave(7*p);
        v->phase += v->step * (1.0f + 4.0f * v->envelope * v->envelope);
    } else {
        s = wave(p);
        float harmonic = wave(2 * p);
        if (v->part == BASS) {
            s = 0.34f * s + 0.12f * harmonic * v->color;
            if (v->patch == 6) s += 0.16f * (2*p-1) * v->envelope;
            if (v->patch == PATCH_RUBBER) s = 0.37f*wave(1+p+0.24f*v->color*v->envelope*harmonic);
            if (v->patch == 7) s = 0.40f*wave(p) + 0.04f*harmonic*v->color;
        }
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
            case PATCH_BELL:
                s = 0.24f * wave(1+p+0.23f*v->brightness*v->envelope*wave(7*p));
                break;
            case PATCH_REED:
                s = 0.19f*s + v->brightness*(0.09f*wave(3*p) + 0.035f*wave(7*p));
                break;
            case PATCH_MALLET:
                s = 0.25f*s + 0.14f*v->brightness*v->envelope*wave(4*p);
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
    v->attack += (1.0f - v->attack) * v->attack_rate;
    float out = s * v->envelope * v->attack;
    v->envelope *= v->gate ? v->decay : v->release_rate;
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
    if (!frames) return;
    /* A short ramp keeps fader moves quiet on notes that are already sounding. */
    float target[MIX_CHANNELS], increment[MIX_CHANNELS];
    unsigned ramp = frames < 64 ? frames : 64;
    int moving = 0;
    for (int ch=0; ch<MIX_CHANNELS; ++ch) {
        target[ch] = jam_set.parts[MIX_DRUMS+ch] / 127.0f;
        increment[ch] = (target[ch]-mix_gain[ch]) / ramp;
        moving |= target[ch] != mix_gain[ch];
    }
    if (moving) {
        int sounding = lead_voice.envelope != 0;
        for (int j=0; j<VOICES; ++j) sounding |= voices[j].envelope != 0;
        if (!sounding) {
            for (int ch=0; ch<MIX_CHANNELS; ++ch) mix_gain[ch] = target[ch];
            moving = 0;
        }
    }
    for (unsigned i = 0; i < frames; ++i) {
        if (moving && i < ramp)
            for (int ch=0; ch<MIX_CHANNELS; ++ch)
                mix_gain[ch] = i+1 == ramp ? target[ch] : mix_gain[ch]+increment[ch];
        if (jam_playing) {
            if (clock_phase >= RATE * 60u) {
                clock_phase -= RATE * 60u;
                jam_clock();
            }
            clock_phase += jam_tempo * JAM_PPQ;
        }
        float dry = 0, keys = 0, pings = 0;
        for (int j = 0; j < VOICES; ++j) {
            if (!voices[j].envelope) continue;
            float s = sample(&voices[j]) * mix_gain[voices[j].bus];
            if (voices[j].ping) pings += s;
            else if (voices[j].part == KEYS)
                keys += s;
            else
                dry += s;
        }
        float wet = delay[(delay_pos - delay_time) & (DELAY - 1)] / 16384.0f;
        float send = keys * echo + pings * ping_echo + wet * 0.39f;
        if (lead_voice.envelope) {
            float lead = sample(&lead_voice) * mix_gain[MIX_LEAD-MIX_DRUMS];
            dry += lead;
            send += lead * lead_echo;
        }
        if (send > 1.99f)
            send = 1.99f;
        if (send < -1.99f)
            send = -1.99f;
        delay[delay_pos++ & (DELAY - 1)] = (int16_t)(send * 16384.0f);
        stereo[2 * i] = pcm(dry + keys + pings + wet * 0.42f, gain);
        stereo[2 * i + 1] = pcm(dry + keys + pings + wet * 0.64f, gain);
    }
}
