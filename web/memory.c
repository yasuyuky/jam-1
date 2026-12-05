#include <stddef.h>
void *memset(void *dst, int value, size_t size) {
    unsigned char *p = dst;
    while (size--)
        *p++ = (unsigned char)value;
    return dst;
}
void *memcpy(void *dst, const void *src, size_t size) {
    unsigned char *p = dst;
    const unsigned char *s = src;
    while (size--)
        *p++ = *s++;
    return dst;
}
