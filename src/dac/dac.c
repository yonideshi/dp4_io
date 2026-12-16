/*
 * dp4_io/dac/dac.c - TDA1541A-style 35.7 kHz DAC quantiser.
 *
 * Same-rate 35.7 kHz in/out. The 17:21 interpolation to 44.1 kHz is owned by
 * dp4_io_resampler / dp4_io_output.
 */
#include "dp4_io/dac.h"

#include <math.h>
#include <stdint.h>
#include <stdlib.h>

#include "internal/internal_api.h"
#include "internal/validate.h"

#define DP4_IO_DAC_HALF_LEVELS  32768.0f
#define DP4_IO_DAC_INV_LEVELS   (1.0f / 32768.0f)
#define DP4_IO_DAC_NBITS        16
#define DP4_IO_DAC_CHIP_SEED    0x1541u
#define DP4_IO_DAC_MAX_ATTEMPTS 100000

/* Static 2nd-order INL curvature ("bow"): a real TDA1541A shows a bowed
 * transfer that produces a 2nd harmonic near -102.5 dB.  It vanishes at
 * code zero, so digital silence stays at the ideal zero. */
#define DP4_IO_DAC_BOW 1.5e-5f

/* Uniform-LCG noise coefficient (std = 1/sqrt(3)) that gives a full-band
 * sigma of 2.1125e-6 FS: exactly -110 dB in a 20 kHz band at fs = 35700. */
#define DP4_IO_DAC_DEM_NOISE 3.65889327529514e-06f

typedef struct {
    float hi[256]; /* offset-binary bits 8..15 */
    float lo[256]; /* offset-binary bits 0..7  */
} dp4_io_dac_table;

typedef struct {
    uint32_t seed;
} dp4_io_dac_channel;

struct dp4_io_dac {
    dp4_io_dac_channel dac[2];
    dp4_io_dac_table tab[2];
};

static inline float dp4_io_dac_noise(uint32_t *seed)
{
    *seed = *seed * 1664525u + 1013904223u;
    return (float)(int32_t)*seed * 4.656612875e-10f;
}

/* ---- create-time seeded mismatch generator ----------------------------- */
/* splitmix64 seeding, xoshiro256** and Box-Muller generation.
 * Used only while building the per-channel tables in dp4_io_dac_create(). */

typedef struct {
    uint64_t s[4];
    int have_g;
    double g_cache;
} dp4_io_dac_rng;

static uint64_t dp4_io_dac_splitmix64(uint64_t *x)
{
    uint64_t z = (*x += 0x9E3779B97F4A7C15ull);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
}

static uint64_t dp4_io_dac_rotl(uint64_t x, int k)
{
    return (x << k) | (x >> (64 - k));
}

static void dp4_io_dac_rng_seed(dp4_io_dac_rng *r, uint64_t seed)
{
    int i;
    for (i = 0; i < 4; i++)
        r->s[i] = dp4_io_dac_splitmix64(&seed);
    r->have_g = 0;
    r->g_cache = 0.0;
}

static uint64_t dp4_io_dac_rng_u64(dp4_io_dac_rng *r)
{
    uint64_t *s = r->s;
    uint64_t result = dp4_io_dac_rotl(s[1] * 5, 7) * 9;
    uint64_t t = s[1] << 17;
    s[2] ^= s[0];
    s[3] ^= s[1];
    s[1] ^= s[2];
    s[0] ^= s[3];
    s[2] ^= t;
    s[3] = dp4_io_dac_rotl(s[3], 45);
    return result;
}

static double dp4_io_dac_rng_uniform(dp4_io_dac_rng *r)
{
    return (double)(dp4_io_dac_rng_u64(r) >> 11) *
           (1.0 / 9007199254740992.0);
}

static double dp4_io_dac_rng_gauss(dp4_io_dac_rng *r)
{
    double u1, u2, m;
    if (r->have_g) {
        r->have_g = 0;
        return r->g_cache;
    }
    do {
        u1 = dp4_io_dac_rng_uniform(r);
    } while (u1 <= 1e-300);
    u2 = dp4_io_dac_rng_uniform(r);
    m = sqrt(-2.0 * log(u1));
    r->g_cache = m * sin(6.283185307179586 * u2);
    r->have_g = 1;
    return m * cos(6.283185307179586 * u2);
}

static void dp4_io_dac_draw_errors(double err[DP4_IO_DAC_NBITS],
                                dp4_io_dac_rng *rng)
{
    int k;
    for (k = 0; k < 10; ++k) {
        double sigma = 0.18 * sqrt(ldexp(1.0, k - 9));
        err[k] = sigma * dp4_io_dac_rng_gauss(rng);
    }
    for (k = 10; k < DP4_IO_DAC_NBITS; ++k)
        err[k] = 0.04 * dp4_io_dac_rng_gauss(rng);
}

static double dp4_io_dac_worst_major_carry(const double err[DP4_IO_DAC_NBITS])
{
    double worst = 0.0, lower = 0.0;
    int k;
    for (k = 0; k < DP4_IO_DAC_NBITS; ++k) {
        double e = fabs(err[k] - lower);
        if (e > worst)
            worst = e;
        lower += err[k];
    }
    return worst;
}

static int dp4_io_dac_build_table(dp4_io_dac_table *t, unsigned channel)
{
    double err[DP4_IO_DAC_NBITS] = {0.0}, weight[DP4_IO_DAC_NBITS];
    double sum_err = 0.0, scale;
    uint64_t seed = ((uint64_t)DP4_IO_DAC_CHIP_SEED << 32) ^
                    ((uint64_t)channel * 0x9E3779B97F4A7C15ull);
    dp4_io_dac_rng rng;
    int k, hi, lo, attempt;

    dp4_io_dac_rng_seed(&rng, seed);
    for (attempt = 0; attempt < DP4_IO_DAC_MAX_ATTEMPTS; ++attempt) {
        double worst;
        dp4_io_dac_draw_errors(err, &rng);
        worst = dp4_io_dac_worst_major_carry(err);
        if (worst >= 0.30 && worst <= 0.90)
            break;
    }
    if (attempt == DP4_IO_DAC_MAX_ATTEMPTS)
        return -1;

    for (k = 0; k < DP4_IO_DAC_NBITS; ++k) {
        weight[k] = ldexp(1.0, k) + err[k];
        sum_err += err[k];
    }
    scale = 65535.0 / (65535.0 + sum_err);

    for (hi = 0; hi < 256; ++hi) {
        double sum = -32768.0;
        for (k = 8; k < DP4_IO_DAC_NBITS; ++k)
            if (hi & (1 << (k - 8)))
                sum += weight[k] * scale;
        t->hi[hi] = (float)(sum / 32768.0);
    }
    for (lo = 0; lo < 256; ++lo) {
        double sum = 0.0;
        for (k = 0; k < 8; ++k)
            if (lo & (1 << k))
                sum += weight[k] * scale;
        t->lo[lo] = (float)(sum / 32768.0);
    }
    return 0;
}

/* ---- per-sample transfer ----------------------------------------------- */

static inline uint16_t dp4_io_dac_code_index(int32_t code)
{
    return (uint16_t)((uint16_t)code ^ 0x8000u);
}

static inline float dp4_io_dac_channel_process(dp4_io_dac_channel *c,
                                            const dp4_io_dac_table *tab,
                                            float in)
{
    float x, q, xq;
    int32_t code_i32;
    uint16_t u_code;
    uint8_t msb, lsb;

    x = in;
    if (!isfinite(x))
        x = (x > 0.0f) ? 1.0f : (x < 0.0f ? -1.0f : 0.0f);
    if (x < -1.0f)
        x = -1.0f;
    else if (x > (32767.0f * DP4_IO_DAC_INV_LEVELS))
        x = 32767.0f * DP4_IO_DAC_INV_LEVELS;

    code_i32 = (int32_t)floorf(x * DP4_IO_DAC_HALF_LEVELS + 0.5f);
    if (code_i32 < -32768)
        code_i32 = -32768;
    else if (code_i32 > 32767)
        code_i32 = 32767;

    u_code = dp4_io_dac_code_index(code_i32);
    msb = (uint8_t)(u_code >> 8);
    lsb = (uint8_t)(u_code & 0xFFu);
    q = tab->hi[msb] + tab->lo[lsb];

    xq = (float)code_i32 * DP4_IO_DAC_INV_LEVELS;
    q += DP4_IO_DAC_BOW * xq * xq;
    q += dp4_io_dac_noise(&c->seed) * DP4_IO_DAC_DEM_NOISE;

    if (q < -1.0f)
        q = -1.0f;
    else if (q > 1.0f)
        q = 1.0f;
    return q;
}

dp4_io_dac *dp4_io_dac_create(void)
{
    dp4_io_dac *obj = (dp4_io_dac *)calloc(1, sizeof(*obj));

    if (!obj)
        return NULL;

    obj->dac[0].seed = 135792468u;
    obj->dac[1].seed = 135792469u;
    if (dp4_io_dac_build_table(&obj->tab[0], 0u) != 0 ||
        dp4_io_dac_build_table(&obj->tab[1], 1u) != 0) {
        free(obj);
        return NULL;
    }
    return obj;
}

void dp4_io_dac_destroy(dp4_io_dac *obj)
{
    free(obj);
}

void dp4_io_dac_reset(dp4_io_dac *obj)
{
    int c;

    if (!obj)
        return;
    for (c = 0; c < 2; ++c)
        obj->dac[c].seed = (c == 0) ? 135792468u : 135792469u;
}

float dp4_io_dac_code_transfer(const dp4_io_dac *obj, int channel, int16_t code)
{
    uint16_t u_code;
    float xq;

    if (!obj || channel < 0 || channel > 1)
        return 0.0f;

    u_code = dp4_io_dac_code_index((int32_t)code);
    xq = (float)code * DP4_IO_DAC_INV_LEVELS;
    return obj->tab[channel].hi[u_code >> 8] +
           obj->tab[channel].lo[u_code & 0xFFu] +
           DP4_IO_DAC_BOW * xq * xq;
}

size_t dp4_io_dac_max_out(const dp4_io_dac *obj, size_t n_model_in)
{
    if (!obj)
        return 0;
    return n_model_in;
}

size_t dp4_io_dac_process_raw(dp4_io_dac *obj,
                           const dp4_io_stereo_in *in,
                           dp4_io_stereo_out *out,
                           size_t n_model_in)
{
    size_t i;

    if (!obj || !in || !out || n_model_in == 0)
        return 0;

    for (i = 0; i < n_model_in; ++i) {
        out->l[i] = dp4_io_dac_channel_process(&obj->dac[0], &obj->tab[0],
                                            in->l[i]);
        out->r[i] = dp4_io_dac_channel_process(&obj->dac[1], &obj->tab[1],
                                            in->r[i]);
    }
    return n_model_in;
}

size_t dp4_io_dac_process(dp4_io_dac *obj,
                       const dp4_io_stereo_in *in,
                       dp4_io_stereo_out *out,
                       size_t n_model_in)
{
    if (!obj || !in || !out)
        return 0;
    if (n_model_in == 0)
        return 0;
    if (!dp4_io_same_rate_args_ok(in, out, n_model_in))
        return 0;

    return dp4_io_dac_process_raw(obj, in, out, n_model_in);
}
