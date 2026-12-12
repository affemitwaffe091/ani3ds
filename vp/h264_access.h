#ifndef ANI3DS_H264_ACCESS_H
#define ANI3DS_H264_ACCESS_H

#include "avcc.h"

#define H264_SPS (1u << 7)
#define H264_PPS (1u << 8)
#define H264_IDR (1u << 5)
#define H264_PARAMETERS (H264_SPS | H264_PPS)

static inline size_t annexb_start(const uint8_t *data, size_t size, size_t off)
{
    while (off <= size && size - off >= 3) {
        if (data[off] == 0 && data[off + 1] == 0 && data[off + 2] == 1) return off;
        off++;
    }
    return size;
}

static inline int annexb_next_nal(const uint8_t *data, size_t size, size_t *off,
                                  const uint8_t **nal, size_t *len)
{
    size_t start = annexb_start(data, size, *off);
    if (start == size || size - start <= 3) return 0;
    start += 3;
    size_t end = annexb_start(data, size, start);
    *off = end;
    while (end > start && data[end - 1] == 0) end--;
    if (end == start || (data[start] & 0x80) || !(data[start] & 31)) return -1;
    *nal = data + start;
    *len = end - start;
    return 1;
}

/* Offset of the first picture-bearing NAL header, or size for headers only. */
static inline size_t annexb_first_slice(const uint8_t *data, size_t size)
{
    size_t off = 0;
    while ((off = annexb_start(data, size, off)) < size && size - off > 3) {
        off += 3;
        unsigned type = data[off] & 31;
        if (type >= 1 && type <= 5) return off;
    }
    return size;
}

/* A decoder may leave Annex B trailing_zero_8bits (or CABAC zero
 * padding) unconsumed. Only accept an all-zero suffix after progress
 * through a complete NAL header and a nonzero payload byte. */
static inline int annexb_mvd_zero_tail(const uint8_t *data, size_t size, size_t remaining)
{
    if (!data || !remaining || remaining >= size) return 0;
    size_t consumed = size - remaining;
    for (size_t i = consumed; i < size; i++)
        if (data[i] != 0) return 0;
    size_t start = annexb_start(data, consumed, 0), last = consumed;
    while (start < consumed) {
        last = start;
        start = annexb_start(data, consumed, start + 3);
    }
    if (consumed - last < 5) return 0;
    unsigned header = data[last + 3];
    if ((header & 0x80) || !(header & 31)) return 0;
    for (size_t i = last + 4; i < consumed; i++)
        if (data[i] != 0) return 1;
    return 0;
}

/* Only an intact reference IDR at the very start of the first unit
 * after avcC configuration is eligible for a single zero-progress retry. */
static inline int annexb_initial_idr_retry(const uint8_t *data, size_t size,
                                          size_t remaining, unsigned attempt)
{
    return !attempt && remaining == size && size > 4 &&
           data[0] == 0 && data[1] == 0 && data[2] == 1 &&
           (data[3] & 0x9f) == 5 && (data[3] & 0x60);
}

/* MVD reports a suffix length after consuming part of an Annex B buffer.
 * Resume only at an intact start code and require forward progress. */
static inline size_t annexb_mvd_resume(const uint8_t *data, size_t size, size_t remaining)
{
    if (remaining < 4 || remaining >= size) return size;
    size_t off = size - remaining;
    size_t start = annexb_start(data, size, off);
    if (size - start <= 3) return size;
    while (off < start) {
        if (data[off++] != 0) return size;
    }
    unsigned header = data[start + 3];
    return (header & 0x80) || !(header & 31) ? size : start;
}

/* Parameter sets must precede the first slice in a restart packet. A muxer's
 * keyframe flag can also describe a non-IDR recovery point in an open GOP. */
static inline unsigned h264_access_flags(const uint8_t *data, size_t size, unsigned nal_width)
{
    if (!data || !size) return 0;
    const uint8_t *nal;
    size_t off = 0, len;
    unsigned flags = 0;
    int result;
    while ((result = nal_width ? avcc_next_nal(data, size, &off, nal_width, &nal, &len) :
                                 annexb_next_nal(data, size, &off, &nal, &len)) == 1) {
        unsigned type = nal[0] & 31;
        if (type >= 1 && type <= 5) return flags | (type == 5 ? H264_IDR : 0);
        if (type == 7 || type == 8) flags |= 1u << type;
    }
    return result < 0 ? 0 : flags;
}

static inline int h264_can_restart(unsigned flags, int has_codec_parameters)
{
    return (flags & H264_IDR) &&
           (has_codec_parameters || (flags & H264_PARAMETERS) == H264_PARAMETERS);
}

#endif
