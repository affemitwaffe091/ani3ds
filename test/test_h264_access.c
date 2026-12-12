#include <assert.h>
#include "../vp/h264_access.h"

int main(void)
{
    uint8_t retry[721] = {0,0,1,0x65,0x88};
    assert(annexb_initial_idr_retry(retry,721,721,0));
    assert(!annexb_initial_idr_retry(retry,721,721,1));
    assert(!annexb_initial_idr_retry(retry,721,720,0));
    assert(!annexb_initial_idr_retry(retry,4,4,0));
    retry[3]=0x41;
    assert(!annexb_initial_idr_retry(retry,721,721,0));
    retry[3]=0xe5;
    assert(!annexb_initial_idr_retry(retry,721,721,0));
    const uint8_t annexb[] = {
        0, 0, 0, 1, 0x09, 0x10,
        0, 0, 0, 1, 0x67, 0x42,
        0, 0, 1, 0x68, 0xab,
        0, 0, 1, 0x65, 0xef,
    };
    unsigned full = h264_access_flags(annexb, sizeof annexb, 0);
    assert(full == (H264_PARAMETERS | H264_IDR));
    assert(h264_can_restart(full, 0));

    unsigned idr_only = h264_access_flags(annexb + 17, sizeof annexb - 17, 0);
    assert(idr_only == H264_IDR);
    assert(!h264_can_restart(idr_only, 0));
    assert(h264_can_restart(idr_only, 1));

    assert(annexb_first_slice(annexb, sizeof annexb) == 20);
    assert(annexb_first_slice(annexb, 17) == 17);
    /* Simulate the DSP stopping at the first header, then the PPS, then
     * the picture. The start code can contain three or four bytes. */
    size_t first = annexb_mvd_resume(annexb, sizeof annexb, sizeof annexb - 6);
    assert(first == 7);
    size_t second = annexb_mvd_resume(annexb + first, sizeof annexb - first, sizeof annexb - 12);
    assert(first + second == 12);
    size_t third = annexb_mvd_resume(annexb + 12, sizeof annexb - 12, sizeof annexb - 17);
    assert(12 + third == 17);
    assert(annexb_mvd_resume(annexb, sizeof annexb, sizeof annexb) == sizeof annexb);
    assert(annexb_mvd_resume(annexb, sizeof annexb, sizeof annexb + 1) == sizeof annexb);
    assert(annexb_mvd_resume(annexb, sizeof annexb, sizeof annexb - 5) == sizeof annexb);
    assert(annexb_mvd_resume(annexb, sizeof annexb, 3) == sizeof annexb);

    /* Reproduce the observed 91-byte IDR suffix and reject nonzero,
     * no-progress and truncated-header cases. */
    uint8_t padded[91] = {0, 0, 1, 0x65};
    padded[89] = 0x81;
    assert(annexb_mvd_zero_tail(padded, sizeof padded, 1));
    assert(!annexb_mvd_zero_tail(padded, sizeof padded, 0));
    assert(!annexb_mvd_zero_tail(padded, sizeof padded, sizeof padded));
    assert(!annexb_mvd_zero_tail(padded, sizeof padded, sizeof padded + 1));
    assert(!annexb_mvd_zero_tail(padded, sizeof padded, 2));
    padded[90] = 0x61;
    assert(!annexb_mvd_zero_tail(padded, sizeof padded, 1));
    const uint8_t zeros[] = {0,0,0,0,0,0};
    assert(!annexb_mvd_zero_tail(zeros, sizeof zeros, 1));
    const uint8_t header_only[] = {0,0,1,0x65,0,0};
    assert(!annexb_mvd_zero_tail(header_only, sizeof header_only, 2));
    const uint8_t next_nal[] = {0,0,1,0x65,0x81,0,0,1,0x61,0x80};
    assert(!annexb_mvd_zero_tail(next_nal, sizeof next_nal, 5));
    const uint8_t multi_pad[] = {0,0,1,0x65,0x81,0,0,0,0};
    assert(annexb_mvd_zero_tail(multi_pad, sizeof multi_pad, 4));
    const uint8_t invalid[] = {0,0,1,0xe5,0x81,0};
    assert(!annexb_mvd_zero_tail(invalid, sizeof invalid, 1));

    const uint8_t late_headers[] = {0, 0, 1, 0x65, 0xaa,
                                   0, 0, 1, 0x67, 0xbb, 0, 0, 1, 0x68, 0xcc};
    assert(!h264_can_restart(h264_access_flags(late_headers, sizeof late_headers, 0), 0));

    const uint8_t avcc_idr[] = {0, 2, 0x65, 0xff};
    const uint8_t avcc_non_idr[] = {0, 2, 0x61, 0xff};
    assert(h264_can_restart(h264_access_flags(avcc_idr, sizeof avcc_idr, 2), 1));
    assert(!h264_can_restart(h264_access_flags(avcc_non_idr, sizeof avcc_non_idr, 2), 1));
    assert(!h264_access_flags(avcc_idr, sizeof avcc_idr - 1, 2));
    return 0;
}
