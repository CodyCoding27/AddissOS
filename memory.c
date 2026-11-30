#include "memory.h"

void *memset(void *dest, int value, size_t count)
{
    unsigned char *out = (unsigned char *)dest;
    for (size_t i = 0; i < count; ++i)
        out[i] = (unsigned char)value;
    return dest;
}

void *memcpy(void *dest, const void *src, size_t count)
{
    unsigned char *out = (unsigned char *)dest;
    const unsigned char *in = (const unsigned char *)src;
    for (size_t i = 0; i < count; ++i)
        out[i] = in[i];
    return dest;
}

int memcmp(const void *a, const void *b, size_t count)
{
    const unsigned char *x = (const unsigned char *)a;
    const unsigned char *y = (const unsigned char *)b;
    for (size_t i = 0; i < count; ++i) {
        if (x[i] != y[i])
            return (int)x[i] - (int)y[i];
    }
    return 0;
}
