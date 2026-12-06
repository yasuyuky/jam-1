/* Shared by the FM-1 front panel and the DUB-1 host platform. */
#include "jam.h"
#include "wire.h"

enum { JAM_STORE = 0x4a31 };
static uint8_t file_buffer[MAX_FILE] JAM_POOL;
enum { PAGE_JAM, PAGE_CHORD, PAGE_PINGS, PAGE_BASS, PAGE_DRUMS, PAGE_SET };
static int page, show_load;
static const struct {
    const char *title;
    int button, count, knobs[4];
} pages[] = {
    [PAGE_JAM] = {"JAM", B_HOME, 4, {PULSE, ENERGY, VARY, ECHO}},
    [PAGE_CHORD] = {"CHORD", B_ENV, 4, {KEY_SOUND, KEY_TONE, KEY_LEVEL, KEY_ECHO}},
    [PAGE_PINGS] = {"PINGS", B_ARP, 2, {KEY_ANSWER, PING_VELOCITY}},
    [PAGE_BASS] = {"BASS", B_LFO, 2, {BASS_LEVEL, BASS_TONE}},
    [PAGE_DRUMS] = {"DRUMS", B_SEQ, 2, {DRUM_LEVEL, DRUM_HATS}},
    [PAGE_SET] = {"SET", B_EDIT, 4, {PULSE, ENERGY, VARY, ECHO}}
};
static const char *const part_labels[PART_CONTROLS] = {
    [KEY_SOUND] = "SOUND", [KEY_TONE] = "TONE", [KEY_ANSWER] = "ANSWER", [KEY_ECHO] = "ECHO",
    [KEY_LEVEL] = "LEVEL", [PING_VELOCITY] = "ACCENT", [BASS_LEVEL] = "LEVEL",
    [BASS_TONE] = "TONE", [DRUM_LEVEL] = "LEVEL", [DRUM_HATS] = "HATS"
};
static const char *const hats[] = {"AUTO", "CLOSED", "OPEN"};
static int part_page(void) { return page >= PAGE_CHORD && page <= PAGE_DRUMS; }
static const char *const sounds[] = {"AUTO", "CLAV", "EP", "ORGAN", "SYNTH"};
static const char *const answers[] = {"OFF", "AUTO", "MORE", "MOST"};
static uint32_t last_buttons, last_keys, message_ms;
static char message[36];

int jam_persist(const uint8_t *p, unsigned n) {
    if (jam_playing || plat_fs_begin(JAM_STORE, 0, n, 1))
        return 0;
    if (plat_fs_put(p, n) || plat_fs_commit()) {
        plat_fs_abort();
        return 0;
    }
    return 1;
}

static void load_saved(void) {
    uint32_t size;
    plat_fs_scan();
    for (unsigned nth = 0;; ++nth) {
        int f = plat_fs_find(JAM_STORE, 0, nth, &size);
        if (f < 0)
            break;
        if (size <= MAX_FILE && !plat_fs_read(f, 0, file_buffer, size) &&
            jam_decode(file_buffer, size, &jam_set))
            return;
    }
    jam_init();
}

static void ui_say(const char *a, const char *b) {
    unsigned i = 0;
    while (*a && i < sizeof message - 1)
        message[i++] = *a++;
    if (*b && i < sizeof message - 1)
        message[i++] = ' ';
    while (*b && i < sizeof message - 1)
        message[i++] = *b++;
    message[i] = 0;
    message_ms = plat_ms();
}

static void ui_splash(int frame) {
    if (frame)
        return;
    lcd_fill(0, 0, 240, 240, C_BLACK);
    draw_text_box(0, 92, 240, &FONT_B, "JAM-1", C_HI, 1);
    draw_text_box(0, 132, 240, &FONT_S, "GENERATIVE INSTRUMENT", C_WHITE, 1);
}

static const char *const result_name[] = {"OK",    "WAIT",       "SLOTS FULL", "TAKE TOO DENSE",
                                          "EMPTY", "STOP FIRST", "INVALID"};
static void show_result(int rc) { ui_say(result_name[rc], ""); }

static void capture_slot(int slot) {
    if (slot < 0)
        slot = !jam_take(0) ? 0 : !jam_take(1) ? 1 : -1;
    uint32_t bar;
    int rc = jam_capture(slot, &bar);
    char line[25], digits[16];
    if (rc == JAM_WAIT) {
        fmt_int(digits, (int)(bar >= 5 ? 0 : bar ? 5 - bar : 4));
        ui_say("BARS TO GO", digits);
    } else if (rc)
        show_result(rc);
    else {
        fmt_int(line, (int)(bar - 4));
        unsigned n = 0;
        while (line[n])
            ++n;
        line[n++] = '-';
        fmt_int(line + n, (int)(bar - 1));
        ui_say(slot ? "B  BARS" : "A  BARS", line);
    }
}

static void ui_input_only(void) {
    uint32_t held = plat_buttons(), keys = plat_keys();
    uint32_t buttons = held & ~last_buttons, down = keys & ~last_keys;
    last_buttons = held;
    last_keys = keys;
    if (!jam_playing && (buttons & ((1u << B_PLAY) | (1u << B_HOME))))
        jam_mix_seed(plat_ms());
    if (buttons & (1u << B_PLAY)) {
        uint32_t f = jam_guard();
        if (jam_playing)
            jam_stop();
        else
            jam_start(page == PAGE_SET ? JAM_SET : JAM_LIVE);
        jam_unguard(f);
        if (page == PAGE_SET && !jam_set.count)
            ui_say("ORDER IS EMPTY", "");
    }
    if (buttons & (1u << B_GLO))
        show_load = !show_load;
    if ((buttons & (1u << B_SEQ)) && (held & (1u << B_EDIT))) {
        if (jam_playing)
            show_result(JAM_BUSY);
        else
            page = page == PAGE_SET ? PAGE_JAM : PAGE_SET;
    } else {
        for (int p = PAGE_CHORD; p <= PAGE_DRUMS; ++p)
            if (buttons & (1u << pages[p].button))
                page = page == p ? PAGE_JAM : p;
    }
    if (buttons & (1u << B_HOME)) {
        page = PAGE_JAM;
        uint32_t f = jam_guard();
        jam_queue(JAM_LIVE);
        jam_unguard(f);
    }
    if (buttons & (1u << B_SAVE)) {
        int n = jam_encode(file_buffer, MAX_FILE);
        if (jam_playing)
            show_result(JAM_BUSY);
        else if (n && jam_persist(file_buffer, (unsigned)n)) {
            jam_dirty = 0;
            ui_say("SET SAVED", "");
        } else
            ui_say("SAVE FAILED", "");
    }
    if (buttons & (1u << B_REC)) {
        if (page == PAGE_SET)
            show_result(jam_order(-1));
        else
            capture_slot(-1);
    }
    const unsigned white[5] = {0, 2, 4, 6, 7};
    for (int i = 0; i < 5; ++i)
        if (down & (1u << white[i])) {
            if (page == PAGE_SET) {
                if (i < 2)
                    show_result(jam_order(i));
            } else if (i < 2 && (held & (1u << B_EDIT)))
                capture_slot(i);
            else if (i == 4 && (held & (1u << B_EDIT)))
                page = page == PAGE_CHORD ? PAGE_JAM : PAGE_CHORD;
            else {
                uint32_t f = jam_guard();
                int rc = i < 2 ? jam_queue(i) : jam_lock(i - 2);
                jam_unguard(f);
                if (rc)
                    show_result(rc);
            }
        }
    for (int i = 0; i < 4; ++i) {
        int delta = plat_enc(EN_K1 + i);
        if (!delta || i >= pages[page].count)
            continue;
        int k = pages[page].knobs[i];
        if (part_page())
            jam_part_knob(k, jam_part_value(k) + delta);
        else
            jam_knob(i, jam_knobs[i] + delta);
    }
}

static void ui_init(void) {
    last_buttons = plat_buttons();
    last_keys = plat_keys();
    page = PAGE_JAM;
    message[0] = 0;
    lcd_fill(0, 0, 240, 240, C_BLACK);
}

static void ui_frame(void) {
    static uint32_t draw_ms;
    ui_input_only();
    if (plat_ms() - draw_ms < 100)
        return;
    draw_ms = plat_ms();
    const int x[4] = {0, 60, 120, 180};
    const char *const knobs[] = {"PULSE", "ENERGY", "VARY", "ECHO"};
    char number[20], label[40], slots[8] = {'A', ' ', ' ', ' ', 'B', ' ', 0};
    slots[1] = jam_take(0) ? (jam_dirty & 1 ? '*' : '+') : '-';
    slots[5] = jam_take(1) ? (jam_dirty & 2 ? '*' : '+') : '-';
    draw_text_box(0, 6, 240, &FONT_S, pages[page].title, C_HI, 1);
    draw_text_box(0, 34, 240, &FONT_B, page == PAGE_SET ? jam_set.name : slots, C_WHITE, 1);
    if (page == PAGE_SET) {
        for (int i = 0; i < jam_set.count; ++i)
            label[i] = 'A' + jam_set.order[i];
        label[jam_set.count] = 0;
        draw_text_box(0, 73, 240, &FONT_S, label[0] ? label : "CHOOSE A OR B", C_WHITE, 1);
    } else {
        fmt_int(number, jam_bar);
        draw_text_box(0, 72, 110, &FONT_S, "BAR", C_GRAY, 1);
        draw_text_box(110, 72, 130, &FONT_S, number, C_WHITE, 1);
    }
    const char *mode = jam_pending != -2 ? (jam_pending < 0 ? "NEXT BAR: JAM"
                                            : jam_pending   ? "NEXT BAR: B"
                                                            : "NEXT BAR: A")
                       : !jam_playing    ? "STOPPED"
                       : jam_mode < 0    ? "LIVE"
                       : jam_mode == 2   ? "SET PLAYBACK"
                       : jam_mode        ? "LOOP B"
                                         : "LOOP A";
    draw_text_box(0, 103, 240, &FONT_S, mode, C_HI, 1);
    for (int i = 0; i < 4; ++i) {
        int k = pages[page].knobs[i];
        const char *caption = "", *display = "";
        if (i < pages[page].count) {
            int value = part_page() ? jam_part_value(k) : jam_knobs[k];
            fmt_int(number, value);
            caption = part_page() ? part_labels[k] : knobs[k];
            display = number;
            if (part_page()) {
                if (k == KEY_SOUND) display = sounds[value];
                if (k == KEY_ANSWER) display = answers[value];
                if (k == DRUM_HATS) display = hats[value];
            }
        }
        draw_text_box(x[i], 139, 60, &FONT_S, caption, C_GRAY, 1);
        draw_text_box(x[i], 160, 60, &FONT_S, display, C_WHITE, 1);
    }
    if (show_load) {
        fmt_int(number, plat_cpu_peak());
        unsigned n = 0;
        while (number[n])
            ++n;
        number[n++] = '%';
        number[n++] = ' ';
        fmt_int(number + n, plat_xruns());
        draw_text_box(0, 195, 130, &FONT_S, "PEAK / XRUNS", C_GRAY, 1);
        draw_text_box(130, 195, 110, &FONT_S, number, C_HI, 1);
    } else
        draw_text_box(0, 195, 240, &FONT_S,
                      message[0] && plat_ms() - message_ms < 2600 ? message
                      : page == PAGE_SET                                  ? "REC: UNDO   SAVE: STORE"
                                                                  : "REC: CAPTURE  EDIT+SEQ: SET",
                      C_HI, 1);
    unsigned leds = jam_source == 0 ? 1u : jam_source == 1 ? 4u : 0u;
    if (jam_pending >= 0 && (plat_ms() / 200u) % 2u)
        leds |= jam_pending == 0 ? 1u : 4u;
    const unsigned lock_key[] = {4, 6, 7};
    for (int p = 0; p < 3; ++p)
        if (jam_locks & (1u << p))
            leds |= 1u << lock_key[p];
    plat_leds((jam_playing ? 1u << B_PLAY : 0) | (1u << pages[page].button), leds);
}

static int panel_wire(const uint8_t *p, uint32_t n) {
    uint8_t response[2 * W_CHUNK + 12];
    int len = jam_wire(p, n, response + 1);
    if (!len)
        return 0;
    response[0] = 0xf0;
    response[len + 1] = 0xf7;
    if (response[5] == (64 | W_COMMIT) && response[9] == JAM_OK)
        ui_say("SET RECEIVED", "");
    sxw_wire(response, (unsigned)len + 2);
    return 1;
}
