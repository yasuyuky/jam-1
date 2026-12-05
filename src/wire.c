#include "wire.h"

static uint8_t transfer[MAX_FILE] JAM_POOL;
static JamSet incoming JAM_POOL;
static unsigned extent, received;
static uint8_t session, operation;

int jam_wire(const uint8_t *p, unsigned n, uint8_t *r) {
    if (n < 8 || p[0] != 0x7d || p[1] != 'J' || p[2] != '1' || p[3] != 1 || p[4] >= 64)
        return 0;
    unsigned cmd = p[4], id = p[5], offset = p[6] + 128u * p[7];
    for (int i = 0; i < 8; ++i)
        r[i] = p[i];
    r[4] |= 64;
    r[8] = JAM_INVALID;
    if (!id || n > 8 + 2 * W_CHUNK)
        return 9;
    if (cmd == W_HELLO && n == 8) {
        r[8] = JAM_OK;
        return 9;
    }
    if (cmd == W_SNAPSHOT && n == 8) {
        extent = jam_encode(transfer, sizeof transfer);
        operation = W_SNAPSHOT;
        session = id;
        r[8] = JAM_OK;
        r[9] = extent % 128;
        r[10] = extent / 128;
        return 11;
    }
    if (cmd == W_BEGIN && n == 8) {
        if (jam_playing) {
            r[8] = JAM_BUSY;
            return 9;
        }
        if (!offset || offset > MAX_FILE)
            return 9;
        operation = W_BEGIN;
        session = id;
        extent = offset;
        received = 0;
        r[8] = JAM_OK;
        return 9;
    }
    if (id != session)
        return 9;
    if (cmd == W_CANCEL) {
        operation = 0;
        r[8] = JAM_OK;
        return 9;
    }
    if (cmd == W_READ && operation == W_SNAPSHOT && n == 8 && offset < extent) {
        unsigned len = extent - offset;
        if (len > W_CHUNK)
            len = W_CHUNK;
        for (unsigned i = 0; i < len; ++i) {
            r[9 + 2 * i] = transfer[offset + i] >> 4;
            r[10 + 2 * i] = transfer[offset + i] & 15;
        }
        r[8] = JAM_OK;
        return (int)(9 + 2 * len);
    }
    if (operation == W_COMMIT && cmd == W_COMMIT && offset == extent) {
        r[8] = JAM_OK;
        return 9;
    }
    if (operation != W_BEGIN)
        return 9;
    if (jam_playing) {
        operation = 0;
        r[8] = JAM_BUSY;
        return 9;
    }
    if (cmd == W_WRITE) {
        unsigned len = (n - 8) / 2;
        if ((n & 1) || !len || offset > received || offset + len > extent)
            return 9;
        if (offset < received && offset + len > received)
            return 9;
        for (unsigned i = 0; i < len; ++i) {
            if (p[8 + i * 2] > 15 || p[9 + i * 2] > 15)
                return 9;
            uint8_t v = (p[8 + i * 2] << 4) | p[9 + i * 2];
            if (offset < received && transfer[offset + i] != v)
                return 9;
            transfer[offset + i] = v;
        }
        if (offset == received)
            received += len;
        r[8] = JAM_OK;
    } else if (cmd == W_COMMIT && n == 8 && received == extent && offset == extent) {
        if (!jam_decode(transfer, extent, &incoming) || !jam_persist(transfer, extent))
            return 9;
        jam_reset_transport();
        jam_set = incoming;
        jam_dirty = 0;
        operation = W_COMMIT;
        r[8] = JAM_OK;
    }
    return 9;
}
