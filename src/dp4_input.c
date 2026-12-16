/*
 * Complete 44.1 kHz -> 35.7 kHz input chain.
 *
 * Per chunk the host input is sanitised, trimmed by the fixed -9.84 dB input
 * line gain (matching the composite-chain headroom staging), optionally pre-emphasised
 * and softly limited, then decimated to the model rate and optionally passed
 * through the ADC.
 */
#include "dp4_io/input.h"

#include <math.h>
#include <stdlib.h>

#include "dp4_io/adc.h"
#include "dp4_io/preemphasis.h"
#include "dp4_io/resampler.h"
#include "dp4_io/softclip.h"
#include "internal/internal_api.h"
#include "internal/sanitize.h"
#include "internal/validate.h"

#define DP4_IO_IN_CHUNK 21u

struct dp4_io_input {
    uint32_t mask;
    dp4_io_resampler *decim;
    dp4_io_preemphasis *pre;
    dp4_io_softclip *clip;
    dp4_io_adc *adc;
    float gain;
    float scratch_l[DP4_IO_IN_CHUNK];
    float scratch_r[DP4_IO_IN_CHUNK];
};

dp4_io_input *dp4_io_input_create(uint32_t mask)
{
    dp4_io_input *obj;

    if (mask & ~DP4_IO_IN_ALL)
        return NULL;

    obj = (dp4_io_input *)calloc(1, sizeof(*obj));
    if (!obj)
        return NULL;
    obj->mask = mask;
    obj->gain = (float)pow(10.0, DP4_IO_IN_GAIN_DB / 20.0);

    obj->decim = dp4_io_resampler_create(DP4_IO_RESAMPLE_DECIM_44100_35700);
    if (!obj->decim)
        goto fail;

    if (mask & DP4_IO_IN_PREEMPH) {
        obj->pre = dp4_io_preemphasis_create();
        if (!obj->pre)
            goto fail;
    }
    if (mask & DP4_IO_IN_SOFTCLIP) {
        obj->clip = dp4_io_softclip_create(DP4_IO_SOFTCLIP_DEFAULT_THRESHOLD);
        if (!obj->clip)
            goto fail;
    }
    if (mask & DP4_IO_IN_ADC) {
        obj->adc = dp4_io_adc_create();
        if (!obj->adc)
            goto fail;
    }
    return obj;

fail:
    dp4_io_input_destroy(obj);
    return NULL;
}

void dp4_io_input_destroy(dp4_io_input *obj)
{
    if (!obj)
        return;
    dp4_io_resampler_destroy(obj->decim);
    dp4_io_preemphasis_destroy(obj->pre);
    dp4_io_softclip_destroy(obj->clip);
    dp4_io_adc_destroy(obj->adc);
    free(obj);
}

void dp4_io_input_reset(dp4_io_input *obj)
{
    if (!obj)
        return;
    dp4_io_resampler_reset(obj->decim);
    dp4_io_preemphasis_reset(obj->pre);
    dp4_io_softclip_reset(obj->clip);
    dp4_io_adc_reset(obj->adc);
}

size_t dp4_io_input_max_out(const dp4_io_input *obj, size_t n_host_in)
{
    if (!obj)
        return 0;
    return ((n_host_in * 17u) + 20u) / 21u + 4u;
}

size_t dp4_io_input_process(dp4_io_input *obj,
                         const dp4_io_stereo_in *in,
                         dp4_io_stereo_out *out,
                         size_t n_host_in)
{
    size_t consumed = 0;
    size_t written = 0;

    if (!obj || !in || !out)
        return 0;
    if (n_host_in == 0)
        return 0;
    if (!dp4_io_rate_change_args_ok(in, out))
        return 0;
    if (out->cap < dp4_io_input_max_out(obj, n_host_in))
        return 0;

    while (consumed < n_host_in) {
        size_t count = n_host_in - consumed;
        size_t i;
        size_t got;
        dp4_io_stereo_in stage_in;
        dp4_io_stereo_out stage_out;

        if (count > DP4_IO_IN_CHUNK)
            count = DP4_IO_IN_CHUNK;

        for (i = 0; i < count; ++i) {
            obj->scratch_l[i] =
                dp4_io_sanitize(in->l[consumed + i]) * obj->gain;
            obj->scratch_r[i] =
                dp4_io_sanitize(in->r[consumed + i]) * obj->gain;
        }

        stage_in.l = obj->scratch_l;
        stage_in.r = obj->scratch_r;

        if (obj->pre) {
            stage_out.l = obj->scratch_l;
            stage_out.r = obj->scratch_r;
            stage_out.cap = count;
            (void)dp4_io_preemphasis_process(obj->pre, &stage_in, &stage_out,
                                          count);
        }
        if (obj->clip) {
            stage_out.l = obj->scratch_l;
            stage_out.r = obj->scratch_r;
            stage_out.cap = count;
            (void)dp4_io_softclip_process(obj->clip, &stage_in, &stage_out,
                                       count);
        }

        {
            dp4_io_stereo_out dst;
            dst.l = out->l + written;
            dst.r = out->r + written;
            dst.cap = out->cap - written;
            got = dp4_io_resampler_process_raw(obj->decim, &stage_in, &dst,
                                            count);
        }

        if (obj->adc && got > 0) {
            dp4_io_stereo_in adc_in;
            dp4_io_stereo_out ao;
            adc_in.l = out->l + written;
            adc_in.r = out->r + written;
            ao.l = out->l + written;
            ao.r = out->r + written;
            ao.cap = got;
            (void)dp4_io_adc_process(obj->adc, &adc_in, &ao, got);
        }

        written += got;
        consumed += count;
    }

    return written;
}

double dp4_io_input_latency_host_frames(const dp4_io_input *obj)
{
    if (!obj)
        return 0.0;
    return dp4_io_resampler_group_delay_in_frames(obj->decim);
}
