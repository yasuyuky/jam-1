/* FM-1 flash and USB MIDI transport for the panel's set operations. */
enum { JAM_STORE = 0x4a31 };

int jam_persist(const uint8_t *p, unsigned n) {
    if (jam_playing || plat_fs_begin(JAM_STORE, 0, n, 1))
        return 0;
    if (plat_fs_put(p, n) || plat_fs_commit()) {
        plat_fs_abort();
        return 0;
    }
    return 1;
}

static int load_saved(void) {
    uint32_t size;
    plat_fs_scan();
    for (unsigned nth = 0;; ++nth) {
        int f = plat_fs_find(JAM_STORE, 0, nth, &size);
        if (f < 0)
            break;
        if (size <= MAX_FILE && !plat_fs_read(f, 0, file_buffer, size) &&
            jam_decode(file_buffer, size, &jam_set))
            return 1;
    }
    jam_init();
    return 0;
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
