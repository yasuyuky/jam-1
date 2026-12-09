#include "jam.h"
#include "app/plat.h"

/* The worklet owns this instance. UI messages arrive between audio blocks. */
uint32_t jam_guard(void) { return 0; }
void jam_unguard(uint32_t flags) { (void)flags; }
static uint8_t file[MAX_FILE];
static JamSet imported;
static int32_t stereo[512];
uint8_t *file_ptr(void) { return file; }
int32_t *audio_ptr(void) { return stereo; }
int snapshot(void) { return jam_encode(file, MAX_FILE); }
int restore(unsigned n) {
    if (jam_playing || !jam_decode(file, n, &imported))
        return 0;
    jam_reset_transport();
    jam_set = imported;
    jam_dirty = 0;
    return 1;
}
void render(unsigned n) {
    if (n <= 256)
        jam_render(stereo, n, plat_master());
}
int action(int cmd, int arg) {
    switch (cmd) {
    case 0:
        if (jam_playing)
            jam_stop();
        else
            jam_start(jam_mode);
        return JAM_OK;
    case 1:
        return jam_capture(arg, 0);
    case 2:
        return jam_queue(arg);
    case 3:
        return jam_lock(arg);
    case 4:
        return jam_order(arg);
    case 5:
        if (!jam_set.count)
            return JAM_EMPTY;
        jam_start(JAM_SET);
        return JAM_OK;
    case 6:
        return jam_groove_generate(arg,0);
    case 7:
        return jam_cue(arg);
    }
    return JAM_INVALID;
}
int status(int key) {
    switch (key) {
    case 0:
        return jam_playing;
    case 1:
        return jam_bar;
    case 2:
        return jam_tick;
    case 3:
        return jam_mode;
    case 4:
        return jam_pending;
    case 5:
        return jam_source;
    case 6:
        return jam_locks;
    case 7:
        return jam_set.used[0] | (jam_set.used[1] << 1);
    case 8:
        return jam_dirty;
    case 9:
        return jam_set.count;
    case 10:
        return jam_set.bpm;
    case 11:
        return jam_set.root;
    }
    if (key >= 12 && key < 16)
        return jam_knobs[key - 12];
    if (key >= 16 && key < 16 + jam_set.count)
        return jam_set.order[key - 16];
    return -1;
}
char *set_name(void) { return jam_set.name; }
int rename_set(unsigned len) {
    if (len < 1 || len > 24)
        return 0;
    for (unsigned i = 0; i < len; ++i)
        if (file[i] < 32 || file[i] > 126)
            return 0;
    for (unsigned i = 0; i < 25; ++i)
        jam_set.name[i] = i < len ? (char)file[i] : 0;
    jam_dirty |= 4;
    return 1;
}
void saved(void) { jam_dirty = 0; }
