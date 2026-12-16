/*
 * tools/dsp_util.h - header-only measurement, statistics and timing helpers.
 */
#ifndef DP4_IO_DSP_UTIL_H
#define DP4_IO_DSP_UTIL_H

#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* Deterministic xorshift32 PRNG. */
typedef struct {
    uint32_t state;
} dp4_io_rng;

static inline void dp4_io_rng_seed(dp4_io_rng *rng, uint32_t seed)
{
    rng->state = seed ? seed : 1u;
}

static inline uint32_t dp4_io_rng_u32(dp4_io_rng *rng)
{
    uint32_t x = rng->state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    rng->state = x;
    return x;
}

static inline double dp4_io_rng_uniform(dp4_io_rng *rng)
{
    return ((double)(dp4_io_rng_u32(rng) >> 8) / 16777216.0) * 2.0 - 1.0;
}

static inline void dp4_io_sine_fill_double(double *dst, size_t n, double amp,
                                        double freq, double rate,
                                        double phase)
{
    double w = 2.0 * M_PI * freq / rate;
    double step;
    double s, c, sn, cs;
    size_t i;

    s = sin(phase);
    c = cos(phase);
    step = w;
    sn = sin(step);
    cs = cos(step);
    for (i = 0; i < n; ++i) {
        dst[i] = amp * s;
        {
            double ns = s * cs + c * sn;
            double nc = c * cs - s * sn;
            s = ns;
            c = nc;
        }
    }
}

typedef struct {
    double mag;
    double phase;
} dp4_io_goertzel_result;

static inline dp4_io_goertzel_result dp4_io_goertzel(const double *x, size_t n,
                                               long k)
{
    dp4_io_goertzel_result r;
    double w, coeff, s0, s1, s2, real, imag;
    size_t i;

    r.mag = 0.0;
    r.phase = 0.0;
    if (!x || n == 0)
        return r;

    if (k <= 0) {
        double sum = 0.0;
        for (i = 0; i < n; ++i)
            sum += x[i];
        r.mag = fabs(sum);
        return r;
    }

    w = 2.0 * M_PI * (double)k / (double)n;
    coeff = 2.0 * cos(w);
    s1 = 0.0;
    s2 = 0.0;
    for (i = 0; i < n; ++i) {
        s0 = x[i] + coeff * s1 - s2;
        s2 = s1;
        s1 = s0;
    }
    real = s1 - s2 * cos(w);
    imag = s2 * sin(w);
    r.mag = sqrt(real * real + imag * imag);
    r.phase = atan2(imag, real);
    return r;
}

static inline double dp4_io_goertzel_amplitude(const double *x, size_t n,
                                            long k)
{
    return 2.0 * dp4_io_goertzel(x, n, k).mag / (double)n;
}

static inline double dp4_io_ac_power(const double *x, size_t n)
{
    double mean = 0.0, sum = 0.0;
    size_t i;

    if (!x || n == 0)
        return 0.0;
    for (i = 0; i < n; ++i)
        mean += x[i];
    mean /= (double)n;
    for (i = 0; i < n; ++i) {
        double d = x[i] - mean;
        sum += d * d;
    }
    return sum / (double)n;
}

/* Common 21:17 measurement grid. */
static inline int dp4_io_measure_m(double duration)
{
    long m = lround(duration * 2100.0);
    if (m < 1)
        m = 1;
    return (int)m;
}

static inline double dp4_io_measure_df(int m)
{
    return 2100.0 / (double)(m > 0 ? m : 1);
}

static inline long dp4_io_measure_k(double freq, double df)
{
    long k;
    if (!(df > 0.0))
        return 1;
    k = lround(freq / df);
    if (k < 1)
        k = 1;
    return k;
}

static inline double dp4_io_measure_snap(double freq, double df)
{
    return (double)dp4_io_measure_k(freq, df) * df;
}

static inline double dp4_io_measure_limit(int fs_in, int fs_out)
{
    int fs = fs_in < fs_out ? fs_in : fs_out;
    return 0.475 * (double)fs;
}

/*
 * Generate 1/ppo-octave log-spaced frequencies snapped to k*df.
 * Returns the number written, at most max_count.
 */
static inline size_t dp4_io_logspace_snapped(double fmin, double fmax, int ppo,
                                          double df, double *out,
                                          size_t max_count)
{
    size_t count = 0;
    double f, ratio, prev;
    int guard = 0;

    if (!out || max_count == 0 || !(fmin > 0.0) || !(fmax >= fmin) ||
        !(df > 0.0) || ppo < 1)
        return 0;

    ratio = pow(2.0, 1.0 / (double)ppo);
    prev = 0.0;
    f = fmin;
    while (guard++ < 1000000) {
        double snapped = dp4_io_measure_snap(f, df);
        if (snapped > fmax * (1.0 + 1.0e-12))
            break;
        if (count == 0 || snapped > prev + 0.5 * df) {
            out[count++] = snapped;
            prev = snapped;
            if (count == max_count)
                break;
        }
        f *= ratio;
        if (f > fmax * (1.0 + 1.0e-12) && count > 0)
            break;
    }
    return count;
}

typedef struct {
    double min;
    double median;
    double mean;
    double p95;
    double p99;
    double max;
} dp4_io_stats;

static inline int dp4_io_compare_double(const void *pa, const void *pb)
{
    double a = *(const double *)pa;
    double b = *(const double *)pb;
    if (a < b)
        return -1;
    if (a > b)
        return 1;
    return 0;
}

static inline dp4_io_stats dp4_io_stats_compute(double *values, size_t n)
{
    dp4_io_stats s;
    size_t i;
    double sum = 0.0;

    s.min = s.median = s.mean = s.p95 = s.p99 = s.max = 0.0;
    if (!values || n == 0)
        return s;

    qsort(values, n, sizeof(*values), dp4_io_compare_double);
    s.min = values[0];
    s.max = values[n - 1];
    for (i = 0; i < n; ++i)
        sum += values[i];
    s.mean = sum / (double)n;
    s.median = (n & 1u) ? values[n / 2]
                        : 0.5 * (values[n / 2 - 1] + values[n / 2]);
    {
        size_t i95 = (size_t)ceil(0.95 * (double)n);
        size_t i99 = (size_t)ceil(0.99 * (double)n);
        if (i95 < 1)
            i95 = 1;
        if (i99 < 1)
            i99 = 1;
        if (i95 > n)
            i95 = n;
        if (i99 > n)
            i99 = n;
        s.p95 = values[i95 - 1];
        s.p99 = values[i99 - 1];
    }
    return s;
}

static inline uint64_t dp4_io_timer_ns(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC_RAW, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
}

#endif /* DP4_IO_DSP_UTIL_H */
