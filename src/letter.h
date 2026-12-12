#ifndef ANI_LETTER_H
#define ANI_LETTER_H
#include <stdint.h>
/* UTF-8 input can come from the network. Always advance, never step past NUL. */
static inline unsigned letter_next(const char **at)
{
    const unsigned char *p = (const unsigned char *)*at;
    unsigned b = *p;
    if (!b) return 0;
    (*at)++;
    if (b < 128) return b;
    if (b < 194 || b > 244) return 0xfffd;
    int count = b < 224 ? 1 : b < 240 ? 2 : 3;
    unsigned cp = b & (63 >> count);
    for (int i = 1; i <= count; i++) {
        if ((p[i] & 192) != 128) return 0xfffd;
        cp = cp * 64 + (p[i] & 63);
    }
    *at += count;
    if ((count == 2 && cp < 2048) || (count == 3 && cp < 65536) ||
        (cp >= 0xd800 && cp <= 0xdfff) || cp > 0x10ffff) return 0xfffd;
    return cp;
}

#define LETTER_MAX 28
typedef struct {
    unsigned code;
    int size, advance, left, width;
    uint8_t alpha[LETTER_MAX][LETTER_MAX];
} letter_t;
/* Main thread only. A pointer is valid until the next lookup. */
const letter_t *letter_get(unsigned cp, int size);
#endif
