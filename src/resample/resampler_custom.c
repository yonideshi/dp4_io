/*
 * dp4_io/resample/resampler_custom.c - custom fixed-rate resampler backend.
 *
 * 8th-order elliptic anti-alias/anti-image filtering with 4-point
 * Catmull-Rom interpolation and decimation.
 */
#include "internal/resampler_custom.h"

#include <math.h>
#include <string.h>

#include "dp4_io/common.h"

#if defined(DP4_IO_SIMD_NEON)
#include <arm_neon.h>
#define DP4_IO_CUSTOM_USE_NEON 1
#else
#define DP4_IO_CUSTOM_USE_NEON 0
#endif

/*
 * Designs an 8th-order (4 SOS) elliptic (Cauer) low-pass filter using the
 * bilinear transform.  Passband ripple is 0.1 dB; corner is placed at 94%
 * of f_nyquist_low to keep the transition below the low-rate Nyquist
 * (e.g. 16779 Hz corner for 35700 Hz, Nyquist 17850 Hz).
 */
static void dp4_io_design_elliptic(dp4_io_sos_section *sos, int num_sections,
                                double fs_filter, double fs_low)
{
    /* 8th-order analog prototype (4 sections, k = 0.9607) */
    static const double p8_re[4] = {
        -0.4436988214, -0.2286614669, -0.0882342632, -0.0195843597
    };
    static const double p8_im[4] = {
        0.3129211456,  0.7478710191,  0.9465196754,  1.0156934968
    };
    static const double z8_im[4] = {
        2.5318426712,  1.3411264983,  1.1068761521,  1.0445773469
    };

    const double *pole_re = p8_re;
    const double *pole_im = p8_im;
    const double *zero_im = z8_im;

    /* Corner at 94.0% of low-rate Nyquist: keeps transition below 17.85 kHz
     * for 35700 Hz while preserving bandwidth better than Speex. */
    double f_pass = 0.47 * fs_low;
    double wp;
    int s;

    if (num_sections != 4)
        return;

    if (f_pass > 0.48 * fs_filter)
        f_pass = 0.48 * fs_filter;

    wp = tan(DP4_IO_PI * f_pass / fs_filter);

    for (s = 0; s < num_sections; ++s) {
        double pr = pole_re[s] * wp;
        double pim = pole_im[s] * wp;
        double zi = zero_im[s] * wp;

        double p_mag2 = pr * pr + pim * pim;
        double z_mag2 = zi * zi;

        /* Bilinear transform: s = (1 - z^-1) / (1 + z^-1) */
        double a0 = 1.0 - 2.0 * pr + p_mag2;
        double a1 = 2.0 * (p_mag2 - 1.0);
        double a2 = 1.0 + 2.0 * pr + p_mag2;

        double b0 = 1.0 + z_mag2;
        double b1 = 2.0 * (z_mag2 - 1.0);
        double b2 = 1.0 + z_mag2;

        double sec_dc = (b0 + b1 + b2) / (a0 + a1 + a2);
        double norm = 1.0 / (a0 * sec_dc);

        sos[s].b0 = (float)(b0 * norm);
        sos[s].b1 = (float)(b1 * norm);
        sos[s].b2 = (float)(b2 * norm);
        sos[s].a1 = (float)(a1 / a0);
        sos[s].a2 = (float)(a2 / a0);
        sos[s].z1[0] = 0.0f;
        sos[s].z1[1] = 0.0f;
        sos[s].z2[0] = 0.0f;
        sos[s].z2[1] = 0.0f;
    }
}

#if DP4_IO_CUSTOM_USE_NEON

static inline float32x2_t dp4_io_sos_step_neon(dp4_io_sos_section *sec,
                                            float32x2_t x)
{
    float32x2_t z1 = vld1_f32(sec->z1);
    float32x2_t z2 = vld1_f32(sec->z2);

    /* y = b0 * x + z1 */
    float32x2_t y = vmla_n_f32(z1, x, sec->b0);

    /* z1_next = b1 * x - a1 * y + z2 */
    float32x2_t z1_next = vmla_n_f32(z2, x, sec->b1);
    z1_next = vmls_n_f32(z1_next, y, sec->a1);

    /* z2_next = b2 * x - a2 * y */
    float32x2_t z2_next = vmul_n_f32(x, sec->b2);
    z2_next = vmls_n_f32(z2_next, y, sec->a2);

    vst1_f32(sec->z1, z1_next);
    vst1_f32(sec->z2, z2_next);
    return y;
}

static inline float32x2_t dp4_io_hermite_neon(float32x2_t y0, float32x2_t y1,
                                           float32x2_t y2, float32x2_t y3,
                                           float frac)
{
    float32x2_t c0 = y1;
    float32x2_t c1 = vmul_n_f32(vsub_f32(y2, y0), 0.5f);

    /* c2 = y0 - 2.5*y1 + 2.0*y2 - 0.5*y3 */
    float32x2_t c2 = vmls_n_f32(y0, y1, 2.5f);
    c2 = vmla_n_f32(c2, y2, 2.0f);
    c2 = vmls_n_f32(c2, y3, 0.5f);

    /* c3 = 0.5*(y3 - y0) + 1.5*(y1 - y2) */
    float32x2_t c3 = vmul_n_f32(vsub_f32(y3, y0), 0.5f);
    c3 = vmla_n_f32(c3, vsub_f32(y1, y2), 1.5f);

    /* Horner's method */
    float32x2_t res = vmla_n_f32(c2, c3, frac);
    res = vmla_n_f32(c1, res, frac);
    res = vmla_n_f32(c0, res, frac);
    return res;
}

#else

static inline void dp4_io_sos_step_scalar(dp4_io_sos_section *sec, float *xl,
                                       float *xr)
{
    float yl = sec->b0 * (*xl) + sec->z1[0];
    sec->z1[0] = sec->b1 * (*xl) - sec->a1 * yl + sec->z2[0];
    sec->z2[0] = sec->b2 * (*xl) - sec->a2 * yl;
    *xl = yl;

    float yr = sec->b0 * (*xr) + sec->z1[1];
    sec->z1[1] = sec->b1 * (*xr) - sec->a1 * yr + sec->z2[1];
    sec->z2[1] = sec->b2 * (*xr) - sec->a2 * yr;
    *xr = yr;
}

static inline float dp4_io_hermite_scalar(float y0, float y1, float y2,
                                       float y3, float frac)
{
    float c0 = y1;
    float c1 = 0.5f * (y2 - y0);
    float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
    float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
    return ((c3 * frac + c2) * frac + c1) * frac + c0;
}

#endif /* DP4_IO_CUSTOM_USE_NEON */

/* =========================================================================
 * Downsampler Implementation (fs_from >= fs_to, 8th-order elliptic)
 * ========================================================================= */

void dp4_io_downsampler_reset(dp4_io_downsampler *ds)
{
    int s;
    if (!ds)
        return;

    for (s = 0; s < 4; ++s) {
        ds->sos[s].z1[0] = ds->sos[s].z1[1] = 0.0f;
        ds->sos[s].z2[0] = ds->sos[s].z2[1] = 0.0f;
    }
    ds->y0[0] = ds->y0[1] = 0.0f;
    ds->y1[0] = ds->y1[1] = 0.0f;
    ds->y2[0] = ds->y2[1] = 0.0f;
    ds->y3[0] = ds->y3[1] = 0.0f;
    ds->phase = 0.0;
    ds->primed = 0;
}

int dp4_io_downsampler_init(dp4_io_downsampler *ds, double fs_from, double fs_to)
{
    if (!ds || fs_from <= 0.0 || fs_to <= 0.0 || fs_to > fs_from)
        return -1;

    ds->fs_from = fs_from;
    ds->fs_to = fs_to;
    ds->out_step_in = fs_from / fs_to;
    ds->bypass = (fabs(fs_from - fs_to) < 1e-6) ? 1 : 0;

    if (!ds->bypass)
        dp4_io_design_elliptic(ds->sos, 4, fs_from, fs_to);

    dp4_io_downsampler_reset(ds);
    return 0;
}

size_t dp4_io_downsampler_max_out(const dp4_io_downsampler *ds, size_t n_in)
{
    if (!ds || ds->fs_from <= 0.0)
        return 0;
    return (size_t)ceil((double)n_in * (ds->fs_to / ds->fs_from)) + 2u;
}

size_t dp4_io_downsampler_process(dp4_io_downsampler *ds,
                               const float *in_l, const float *in_r,
                               float *out_l, float *out_r,
                               size_t n_in)
{
    size_t i, written = 0;

    if (!ds || !in_l || !in_r || !out_l || !out_r || n_in == 0)
        return 0;

    if (ds->bypass) {
        memcpy(out_l, in_l, n_in * sizeof(float));
        memcpy(out_r, in_r, n_in * sizeof(float));
        return n_in;
    }

#if DP4_IO_CUSTOM_USE_NEON
    {
        float32x2_t y0 = vld1_f32(ds->y0);
        float32x2_t y1 = vld1_f32(ds->y1);
        float32x2_t y2 = vld1_f32(ds->y2);
        float32x2_t y3 = vld1_f32(ds->y3);

        for (i = 0; i < n_in; ++i) {
            float pair[2] = { in_l[i], in_r[i] };
            float32x2_t x = vld1_f32(pair);

            x = dp4_io_sos_step_neon(&ds->sos[0], x);
            x = dp4_io_sos_step_neon(&ds->sos[1], x);
            x = dp4_io_sos_step_neon(&ds->sos[2], x);
            x = dp4_io_sos_step_neon(&ds->sos[3], x);

            y0 = y1;
            y1 = y2;
            y2 = y3;
            y3 = x;

            if (!ds->primed) {
                /* Fill y1/y2 so the first emitted sample aligns to t=0. */
                ds->phase += 1.0;
                if (ds->phase >= 2.0) {
                    ds->primed = 1;
                    ds->phase = 0.0; /* next output is k=0 at t=0 */
                }
                continue;
            }

            while (ds->phase < 1.0) {
                float frac = (float)ds->phase;
                float32x2_t out_vec = dp4_io_hermite_neon(y0, y1, y2, y3, frac);

                out_l[written] = vget_lane_f32(out_vec, 0);
                out_r[written] = vget_lane_f32(out_vec, 1);
                written++;
                ds->phase += ds->out_step_in;
            }
            ds->phase -= 1.0;
        }

        vst1_f32(ds->y0, y0);
        vst1_f32(ds->y1, y1);
        vst1_f32(ds->y2, y2);
        vst1_f32(ds->y3, y3);
    }
#else
    for (i = 0; i < n_in; ++i) {
        float xl = in_l[i];
        float xr = in_r[i];

        dp4_io_sos_step_scalar(&ds->sos[0], &xl, &xr);
        dp4_io_sos_step_scalar(&ds->sos[1], &xl, &xr);
        dp4_io_sos_step_scalar(&ds->sos[2], &xl, &xr);
        dp4_io_sos_step_scalar(&ds->sos[3], &xl, &xr);

        ds->y0[0] = ds->y1[0];
        ds->y1[0] = ds->y2[0];
        ds->y2[0] = ds->y3[0];
        ds->y3[0] = xl;
        ds->y0[1] = ds->y1[1];
        ds->y1[1] = ds->y2[1];
        ds->y2[1] = ds->y3[1];
        ds->y3[1] = xr;

        if (!ds->primed) {
            /* Prime history so the first emitted sample aligns to t=0. */
            if (ds->phase >= 1.0) {
                ds->phase -= 1.0;
                ds->primed = 1;
            } else {
                ds->phase += ds->out_step_in;
            }
            continue;
        }

        while (ds->phase < 1.0) {
            float frac = (float)ds->phase;

            out_l[written] = dp4_io_hermite_scalar(ds->y0[0], ds->y1[0],
                                                ds->y2[0], ds->y3[0], frac);
            out_r[written] = dp4_io_hermite_scalar(ds->y0[1], ds->y1[1],
                                                ds->y2[1], ds->y3[1], frac);
            written++;
            ds->phase += ds->out_step_in;
        }
        ds->phase -= 1.0;
    }
#endif

    return written;
}

/* =========================================================================
 * Upsampler Implementation (fs_from <= fs_to, 6th-order elliptic)
 * ========================================================================= */

void dp4_io_upsampler_reset(dp4_io_upsampler *us)
{
    int s;
    if (!us)
        return;

    for (s = 0; s < 4; ++s) {
        us->sos[s].z1[0] = us->sos[s].z1[1] = 0.0f;
        us->sos[s].z2[0] = us->sos[s].z2[1] = 0.0f;
    }
    us->y0[0] = us->y0[1] = 0.0f;
    us->y1[0] = us->y1[1] = 0.0f;
    us->y2[0] = us->y2[1] = 0.0f;
    us->y3[0] = us->y3[1] = 0.0f;
    us->phase = 0.0;
    us->primed = 0;
}

int dp4_io_upsampler_init(dp4_io_upsampler *us, double fs_from, double fs_to)
{
    if (!us || fs_from <= 0.0 || fs_to <= 0.0 || fs_to < fs_from)
        return -1;

    us->fs_from = fs_from;
    us->fs_to = fs_to;
    us->out_step_in = fs_from / fs_to;
    us->bypass = (fabs(fs_to - fs_from) < 1e-6) ? 1 : 0;

    if (!us->bypass)
        dp4_io_design_elliptic(us->sos, 4, fs_to, fs_from);
    dp4_io_upsampler_reset(us);
    return 0;
}

size_t dp4_io_upsampler_max_out(const dp4_io_upsampler *us, size_t n_in)
{
    if (!us || us->fs_from <= 0.0)
        return 0;
    return (size_t)ceil((double)n_in * (us->fs_to / us->fs_from)) + 2u;
}

size_t dp4_io_upsampler_process(dp4_io_upsampler *us,
                             const float *in_l, const float *in_r,
                             float *out_l, float *out_r,
                             size_t n_in)
{
    size_t i, written = 0;
    if (!us || !in_l || !in_r || !out_l || !out_r || n_in == 0)
        return 0;
    if (us->bypass) {
        memcpy(out_l, in_l, n_in * sizeof(float));
        memcpy(out_r, in_r, n_in * sizeof(float));
        return n_in;
    }
#if DP4_IO_CUSTOM_USE_NEON
    {
        float32x2_t y0 = vld1_f32(us->y0);
        float32x2_t y1 = vld1_f32(us->y1);
        float32x2_t y2 = vld1_f32(us->y2);
        float32x2_t y3 = vld1_f32(us->y3);
        for (i = 0; i < n_in; ++i) {
            float pair[2] = { in_l[i], in_r[i] };
            y0 = y1;
            y1 = y2;
            y2 = y3;
            y3 = vld1_f32(pair);

            if (!us->primed) {
                /* Fill y1/y2 so the first emitted sample aligns to t=0. */
                us->phase += 1.0;
                if (us->phase >= 2.0) {
                    us->primed = 1;
                    us->phase = 0.0; /* next output is k=0 at t=0 */
                }
                continue;
            }

            while (us->phase < 1.0) {
                float frac = (float)us->phase;
                float32x2_t x = dp4_io_hermite_neon(y0, y1, y2, y3, frac);
                /* Fully unrolled 4-section elliptic IIR (stereo SIMD) */
                x = dp4_io_sos_step_neon(&us->sos[0], x);
                x = dp4_io_sos_step_neon(&us->sos[1], x);
                x = dp4_io_sos_step_neon(&us->sos[2], x);
                x = dp4_io_sos_step_neon(&us->sos[3], x);
                out_l[written] = vget_lane_f32(x, 0);
                out_r[written] = vget_lane_f32(x, 1);
                written++;
                us->phase += us->out_step_in;
            }
            us->phase -= 1.0;
        }
        vst1_f32(us->y0, y0);
        vst1_f32(us->y1, y1);
        vst1_f32(us->y2, y2);
        vst1_f32(us->y3, y3);
    }
#else
    for (i = 0; i < n_in; ++i) {
        us->y0[0] = us->y1[0];
        us->y1[0] = us->y2[0];
        us->y2[0] = us->y3[0];
        us->y3[0] = in_l[i];
        us->y0[1] = us->y1[1];
        us->y1[1] = us->y2[1];
        us->y2[1] = us->y3[1];
        us->y3[1] = in_r[i];

        if (!us->primed) {
            /* Prime history so the first emitted sample aligns to t=0. */
            if (us->phase >= 1.0) {
                us->phase -= 1.0;
                us->primed = 1;
            } else {
                us->phase += us->out_step_in;
            }
            continue;
        }

        while (us->phase < 1.0) {
            float frac = (float)us->phase;
            float xl = dp4_io_hermite_scalar(us->y0[0], us->y1[0], us->y2[0],
                                          us->y3[0], frac);
            float xr = dp4_io_hermite_scalar(us->y0[1], us->y1[1], us->y2[1],
                                          us->y3[1], frac);

            dp4_io_sos_step_scalar(&us->sos[0], &xl, &xr);
            dp4_io_sos_step_scalar(&us->sos[1], &xl, &xr);
            dp4_io_sos_step_scalar(&us->sos[2], &xl, &xr);
            dp4_io_sos_step_scalar(&us->sos[3], &xl, &xr);
            out_l[written] = xl;
            out_r[written] = xr;
            written++;
            us->phase += us->out_step_in;
        }
        us->phase -= 1.0;
    }
#endif
    return written;
}
