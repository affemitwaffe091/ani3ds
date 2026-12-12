#ifndef ANI3DS_DOWNLOAD_RATE_H
#define ANI3DS_DOWNLOAD_RATE_H
#include <stdint.h>

/* Four half-second intervals, including time spent waiting for the SD card.
 * The first reading may include cached bytes. Never count them as traffic. */
typedef struct {
    uint64_t time[4];
    unsigned bytes[4], count, next;
} download_rate;

static inline unsigned download_rate_sample(download_rate *r, uint64_t now, unsigned bytes)
{
    unsigned last=(r->next+3)%4;
    if (r->count && (bytes < r->bytes[last] || now <= r->time[last])) {
        r->count=0; r->next=0;
    }
    unsigned slot=r->next, first=r->count<4?0:slot;
    uint64_t dt=now-r->time[first];
    uint64_t rate=r->count ? (uint64_t)(bytes-r->bytes[first])*1000/dt : 0;
    unsigned result=rate>UINT32_MAX?UINT32_MAX:(unsigned)rate;
    r->time[slot]=now;
    r->bytes[slot]=bytes;
    r->next=(slot+1)%4;
    if (r->count<4) r->count++;
    return result;
}
#endif
