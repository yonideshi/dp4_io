/*
 * dp4_io/internal/biquad.h - stereo transposed-direct-form-II biquad.
 */
#ifndef DP4_IO_INTERNAL_BIQUAD_H
#define DP4_IO_INTERNAL_BIQUAD_H

#include <stddef.h>

#include "internal/simd2.h"

typedef struct {
    float b0, b1, b2;
    float a1, a2;
    dp4_io_s2 z1, z2;
} dp4_io_biquad;

void dp4_io_biquad_reset(dp4_io_biquad *bq);
void dp4_io_biquad_set_lowpass(dp4_io_biquad *bq, double fs, double freq, double q);
void dp4_io_biquad_set_emphasis(dp4_io_biquad *bq, double fs, int deemphasis);
void dp4_io_biquad_process(dp4_io_biquad *bq,
                        const float *in_l, const float *in_r,
                        float *out_l, float *out_r,
                        size_t frames);

#endif /* DP4_IO_INTERNAL_BIQUAD_H */
