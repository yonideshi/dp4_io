/*
 * dp4_io/internal/biquad.c - stereo transposed-direct-form-II biquad.
 */
#include "internal/biquad.h"

#include <math.h>

#include "dp4_io/common.h"

void dp4_io_biquad_reset(dp4_io_biquad *bq)
{
    if (!bq)
        return;
    bq->z1 = dp4_io_s2_zero();
    bq->z2 = dp4_io_s2_zero();
}

void dp4_io_biquad_set_lowpass(dp4_io_biquad *bq, double fs, double freq, double q)
{
    double w0, cosw0, alpha, a0;

    w0 = 2.0 * DP4_IO_PI * freq / fs;
    cosw0 = cos(w0);
    alpha = sin(w0) / (2.0 * q);
    a0 = 1.0 + alpha;

    bq->b0 = (float)(((1.0 - cosw0) * 0.5) / a0);
    bq->b1 = (float)((1.0 - cosw0) / a0);
    bq->b2 = bq->b0;
    bq->a1 = (float)((-2.0 * cosw0) / a0);
    bq->a2 = (float)((1.0 - alpha) / a0);
    dp4_io_biquad_reset(bq);
}

void dp4_io_biquad_set_emphasis(dp4_io_biquad *bq, double fs, int deemphasis)
{
    const double f1 = 2740.0;
    const double f2 = 8640.0;
    double fWarp, k, tau1, tau2;
    double num0, num1, den0, den1;

    fWarp = sqrt(f1 * f2);
    k = tan(DP4_IO_PI * fWarp / fs) / (2.0 * DP4_IO_PI * fWarp);
    tau1 = 1.0 / (2.0 * DP4_IO_PI * f1);
    tau2 = 1.0 / (2.0 * DP4_IO_PI * f2);

    num0 = 1.0 + tau1 / k;
    num1 = 1.0 - tau1 / k;
    den0 = 1.0 + tau2 / k;
    den1 = 1.0 - tau2 / k;

    if (deemphasis) {
        double t;
        t = num0;
        num0 = den0;
        den0 = t;
        t = num1;
        num1 = den1;
        den1 = t;
    }

    bq->b0 = (float)(num0 / den0);
    bq->b1 = (float)(num1 / den0);
    bq->b2 = 0.0f;
    bq->a1 = (float)(den1 / den0);
    bq->a2 = 0.0f;
    dp4_io_biquad_reset(bq);
}

void dp4_io_biquad_process(dp4_io_biquad *bq,
                        const float *in_l, const float *in_r,
                        float *out_l, float *out_r,
                        size_t frames)
{
    dp4_io_s2 b0, b1, b2, a1, a2;
    size_t i;

    if (!bq || !in_l || !in_r || !out_l || !out_r)
        return;

    b0 = dp4_io_s2_broadcast(bq->b0);
    b1 = dp4_io_s2_broadcast(bq->b1);
    b2 = dp4_io_s2_broadcast(bq->b2);
    a1 = dp4_io_s2_broadcast(bq->a1);
    a2 = dp4_io_s2_broadcast(bq->a2);

    for (i = 0; i < frames; ++i) {
        dp4_io_s2 x = dp4_io_s2_from_stereo(in_l, in_r, i);
        dp4_io_s2 y = dp4_io_s2_add(dp4_io_s2_mul(b0, x), bq->z1);
        dp4_io_s2 nz1 = dp4_io_s2_add(
            dp4_io_s2_sub(dp4_io_s2_mul(b1, x), dp4_io_s2_mul(a1, y)), bq->z2);
        dp4_io_s2 nz2 = dp4_io_s2_sub(dp4_io_s2_mul(b2, x), dp4_io_s2_mul(a2, y));

        bq->z1 = nz1;
        bq->z2 = nz2;
        dp4_io_s2_store_stereo(out_l, out_r, i, y);
    }
}
