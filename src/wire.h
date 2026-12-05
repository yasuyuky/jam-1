#ifndef JAM_WIRE_H
#define JAM_WIRE_H
#include "jam.h"

enum { W_HELLO = 1, W_SNAPSHOT, W_READ, W_BEGIN, W_WRITE, W_COMMIT, W_CANCEL, W_CHUNK = 96 };
/* The transport strips F0 and F7. Every response echoes command, session and offset. */
int jam_wire(const uint8_t *data, unsigned size, uint8_t *reply);
int jam_persist(const uint8_t *file, unsigned size);
#endif
