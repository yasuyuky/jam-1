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

static void check_part_pages(void) {
    jam_init();
    ui_init();
    tap_button(B_PLAY);
    ticks(1);
    tap_button(B_ENV);
    enc_acc[EN_K1] = SOUND_ORGAN;
    enc_acc[EN_K2] = -30;
    enc_acc[EN_K3] = -10;
    enc_acc[EN_K4] = 10;
    ui_input_only();
    tap_button(B_ARP);
    enc_acc[EN_K1] = ANSWER_MOST - ANSWER_AUTO;
    enc_acc[EN_K2] = 8;
    ui_input_only();
    tap_button(B_LFO);
    enc_acc[EN_K1] = -9;
    enc_acc[EN_K2] = 5;
    ui_input_only();
    tap_button(B_SEQ);
    enc_acc[EN_K1] = -10;
    enc_acc[EN_K2] = HATS_OPEN;
    enc_acc[EN_K3] = 10;
    ui_input_only();
    edit_seq();
    assert(page == PAGE_DRUMS && jam_playing && jam_mode == JAM_LIVE && !jam_locks);
    tap_button(B_SEQ);
    assert(page == PAGE_JAM && jam_pending == -2);
    assert(jam_knobs[PULSE] == 32 && jam_knobs[ECHO] == 38 && jam_knobs[VARY] == 64);
    ticks(PHRASE);
    assert(jam_capture(0, NULL) == JAM_OK);
    const JamTake *a = jam_take(0);
    assert(a->bars[0].patch[KEYS] == 2 && a->bars[0].tone[KEYS] == 78);
    for (int bar = 1; bar < 4; ++bar) {
        const JamBar *state = &a->bars[bar];
        assert(state->patch[KEYS] == 4 && state->tone[KEYS] == 48 && state->level[KEYS] == 78);
        assert(state->level[BASS] == 95 && state->tone[BASS] == 60 && state->level[DRUMS] == 90);
    }
    unsigned replies[4] = {0};
    unsigned open_hats = 0;
    for (unsigned i = 0; i < a->count; ++i) {
        const JamEvent *e = &a->events[i];
        if (e->part == KEYS && e->note >= 72) {
            assert(e->velocity == 90);
            ++replies[e->tick / BAR];
        }
        if (e->tick >= BAR && e->part == DRUMS) {
            assert(e->note != 42);
            open_hats += e->note == 46;
        }
    }
    assert(open_hats > 0);
    assert(!replies[0] && replies[1] && replies[2] && replies[3]);

    assert(jam_queue(0) == JAM_OK);
    ticks(BAR);
    tap_key(7);
    assert(jam_locks == 1u << KEYS);
    tap_button(B_HOME);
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
    assert(jam_take(0) && jam_dirty == 1);
    assert(!strcmp(message, "A  BARS 5-8"));
    verify_capture(0, 4 * BAR);
    tap_key(0);
    ticks(BAR);
    assert(jam_mode == 0);
    tap_key(6);
    assert(jam_locks == (1u << BASS));
    tap_button(B_HOME);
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
    disk[4] = 2;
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
        check_files();
        check_boundaries();
        check_phrase_hold();
        check_part_pages();
        for (int patch = 2; patch <= 5; ++patch)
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
