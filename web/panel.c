/* Browser peripherals for the FM-1 firmware's display and front panel. */
#include "jam.h"
#include "app/plat.h"
#include "libc.c"

static uint16_t screen[240 * 240];
static uint32_t now, buttons, keys, button_leds, key_leds, blits;
static int32_t encoders[NE];
static int volume = 32;
static unsigned save_size;

static void lcd_sync(void) {}
static void lcd_fill(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint16_t color) {
    uint16_t swapped = (uint16_t)((color << 8) | (color >> 8));
    for (unsigned row = y; row < y+h && row < 240; ++row)
        for (unsigned col = x; col < x+w && col < 240; ++col)
            screen[row*240+col] = swapped;
    ++blits;
}
static void lcd_blit(uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint16_t *pixels) {
    if (x >= 240) return;
    unsigned width = w < 240-x ? w : 240-x;
    for (unsigned row = 0; row < h && y+row < 240; ++row)
        memcpy(screen+(y+row)*240+x, pixels+row*w, width*sizeof *pixels);
    ++blits;
}
#include "gfx.c"
#include "../fm1/panel.inc"

uint32_t plat_ms(void) { return now; }
uint32_t plat_buttons(void) { return buttons; }
uint32_t plat_keys(void) { return keys; }
uint32_t plat_master(void) { return (uint32_t)(volume*volume*4); }
int32_t plat_enc(int role) {
    int delta = encoders[role];
    encoders[role] = 0;
    return delta;
}
void plat_leds(uint32_t b, uint32_t k) { button_leds = b; key_leds = k; }
uint32_t plat_cpu_peak(void) { return 0; }
uint32_t plat_xruns(void) { return 0; }

uint8_t *file_ptr(void);
int jam_persist(const uint8_t *data, unsigned size) {
    if (jam_playing || size > MAX_FILE) return 0;
    memcpy(file_ptr(), data, size);
    save_size = size;
    return 1;
}
unsigned panel_take_save(void) {
    unsigned size = save_size;
    save_size = 0;
    return size;
}
void panel_save_failed(void) {
    jam_dirty |= 4;
    ui_say("SAVE FAILED", "");
}
void panel_init(void) {
    palette_set(1);
    ui_init();
}
void panel_input(uint32_t held, uint32_t notes, uint32_t ms) {
    now = ms;
    buttons = held;
    keys = notes;
    ui_input_only();
}
void panel_turn(int role, int delta, uint32_t ms) {
    now = ms;
    if (role == NE) {
        volume += delta;
        volume = volume < 0 ? 0 : volume > 32 ? 32 : volume;
    } else if (role >= 0 && role < NE) {
        encoders[role] = delta;
        ui_input_only();
    }
}
int panel_frame(uint32_t ms) {
    uint32_t previous = blits;
    now = ms;
    ui_frame();
    return previous != blits;
}
const uint16_t *panel_screen(void) { return screen; }
const char *panel_title(void) { return part_page() ? jam_pages[part_editor].name : pages[page].title; }
const char *panel_message(void) { return now-message_ms < 2600 ? message : ""; }
unsigned panel_button_leds(void) { return button_leds; }
unsigned panel_key_leds(void) { return key_leds; }
