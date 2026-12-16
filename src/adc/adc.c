/*
 * dp4_io/adc/adc.c - CX20018-style 16-bit ADC model at 35.7 kHz.
 */
#include "dp4_io/adc.h"

#include <math.h>
#include <stdint.h>
#include <stdlib.h>

#include "internal/validate.h"

#define DP4_IO_ADC_HALF_LEVELS 32768.0f
#define DP4_IO_ADC_INV_LEVELS  (1.0f / 32768.0f)

/* Fixed 2nd/3rd-order nonlinearity: 0.005% THD at 0 dBFS, split evenly
 * between the two harmonics.  For a full-scale sine of amplitude A,
 * THD2 = h2*A/2 and THD3 = h3*A^2/4, so h2 = sqrt(2)*T and
 * h3 = 2*sqrt(2)*T with T = 0.005/100. */
#define DP4_IO_ADC_H2 7.071067811865475e-5f  /* sqrt(2) * 0.005/100 */
#define DP4_IO_ADC_H3 1.4142135623730951e-4f /* 2*sqrt(2) * 0.005/100 */

/* Uniform-LCG noise coefficient (std = 1/sqrt(3)) that gives a full-band
 * sigma of 2.9839e-5 FS: exactly -87 dB in a 20 kHz band at fs = 35700. */
#define DP4_IO_ADC_THERMAL 5.168324123122108e-05f

typedef struct {
    uint32_t seed;
} dp4_io_adc_channel;

struct dp4_io_adc {
    dp4_io_adc_channel ch[2];
};

static inline float dp4_io_adc_noise(uint32_t *seed)
{
    *seed = *seed * 1664525u + 1013904223u;
    return (float)(int32_t)*seed * 4.656612875e-10f;
}

/* Finite stand-in for a non-finite input.  NaN is silence; +/-Inf
 * saturates to a value beyond full scale, so the output clips to the
 * matching rail after the nonlinearity and rounding. */
static inline float dp4_io_adc_sanitize(float x)
{
    if (!isfinite(x)) {
        if (x > 0.0f)
            return 2.0f;
        if (x < 0.0f)
            return -2.0f;
        return 0.0f;
    }
    return x;
}

static inline float dp4_io_adc_channel_process(dp4_io_adc_channel *c,
                                            float x)
{
    float y, v;

    x = dp4_io_adc_sanitize(x);
    y = x + DP4_IO_ADC_H2 * x * x + DP4_IO_ADC_H3 * x * x * x;
    y += dp4_io_adc_noise(&c->seed) * DP4_IO_ADC_THERMAL;

    v = floorf(y * DP4_IO_ADC_HALF_LEVELS + 0.5f); /* round half up */
    if (!isfinite(v)) /* overflowed finite input: saturate by sign */
        v = (x > 0.0f) ? 32767.0f : (x < 0.0f ? -32768.0f : 0.0f);
    else if (v > 32767.0f)
        v = 32767.0f;
    else if (v < -32768.0f)
        v = -32768.0f;

    return v * DP4_IO_ADC_INV_LEVELS;
}

dp4_io_adc *dp4_io_adc_create(void)
{
    dp4_io_adc *obj = (dp4_io_adc *)malloc(sizeof(*obj));
    if (!obj)
        return NULL;
    obj->ch[0].seed = 987654321u;
    obj->ch[1].seed = 987654322u;
    return obj;
}

void dp4_io_adc_destroy(dp4_io_adc *obj)
{
    free(obj);
}

void dp4_io_adc_reset(dp4_io_adc *obj)
{
    if (!obj)
        return;
    obj->ch[0].seed = 987654321u;
    obj->ch[1].seed = 987654322u;
}

size_t dp4_io_adc_process(dp4_io_adc *obj,
                       const dp4_io_stereo_in *in,
                       dp4_io_stereo_out *out,
                       size_t frames)
{
    size_t i;

    if (!obj || !in || !out)
        return 0;
    if (frames == 0)
        return 0;
    if (!dp4_io_same_rate_args_ok(in, out, frames))
        return 0;

    for (i = 0; i < frames; ++i) {
        float l = dp4_io_adc_channel_process(&obj->ch[0], in->l[i]);
        float r = dp4_io_adc_channel_process(&obj->ch[1], in->r[i]);
        out->l[i] = l;
        out->r[i] = r;
    }
    return frames;
}
