/*
 * Complete 35.7 kHz -> 44.1 kHz output chain.
 *
 * DAC is an optional model-rate 16-bit quantiser. The selected 17:21
 * interpolator is always active. De-emphasis is optional and followed by the
 * fixed +9.84 dB output line gain, which restores the input-chain trim.
 */
#include "dp4_io/output.h"

#include <math.h>
#include <stdlib.h>

#include "dp4_io/dac.h"
#include "dp4_io/deemphasis.h"
#include "dp4_io/resampler.h"
#include "internal/internal_api.h"
#include "internal/validate.h"

#define DP4_IO_OUT_CHUNK 17u

struct dp4_io_output {
    uint32_t mask;
    dp4_io_dac *dac;
    dp4_io_resampler *interp;
    dp4_io_deemphasis *deemph;
    float gain;
    float scratch_l[DP4_IO_OUT_CHUNK];
    float scratch_r[DP4_IO_OUT_CHUNK];
};

dp4_io_output *dp4_io_output_create(uint32_t mask)
{
    dp4_io_output *obj;

    if (mask & ~DP4_IO_OUT_ALL)
        return NULL;

    obj = (dp4_io_output *)calloc(1, sizeof(*obj));
    if (!obj)
        return NULL;
    obj->mask = mask;
    obj->gain = (float)pow(10.0, DP4_IO_OUT_GAIN_DB / 20.0);

    obj->interp = dp4_io_resampler_create(DP4_IO_RESAMPLE_INTERP_35700_44100);
    if (!obj->interp)
        goto fail;

    if (mask & DP4_IO_OUT_DAC) {
        obj->dac = dp4_io_dac_create();
        if (!obj->dac)
            goto fail;
    }

    if (mask & DP4_IO_OUT_DEEMPH) {
        obj->deemph = dp4_io_deemphasis_create();
        if (!obj->deemph)
            goto fail;
    }
    return obj;

fail:
    dp4_io_output_destroy(obj);
    return NULL;
}

void dp4_io_output_destroy(dp4_io_output *obj)
{
    if (!obj)
        return;
    dp4_io_dac_destroy(obj->dac);
    dp4_io_resampler_destroy(obj->interp);
    dp4_io_deemphasis_destroy(obj->deemph);
    free(obj);
}

void dp4_io_output_reset(dp4_io_output *obj)
{
    if (!obj)
        return;
    dp4_io_dac_reset(obj->dac);
    dp4_io_resampler_reset(obj->interp);
    dp4_io_deemphasis_reset(obj->deemph);
}

size_t dp4_io_output_max_out(const dp4_io_output *obj, size_t n_model_in)
{
    if (!obj)
        return 0;
    return dp4_io_resampler_max_out(obj->interp, n_model_in);
}

size_t dp4_io_output_process(dp4_io_output *obj,
                          const dp4_io_stereo_in *in,
                          dp4_io_stereo_out *out,
                          size_t n_model_in)
{
    size_t consumed = 0;
    size_t written = 0;

    if (!obj || !in || !out)
        return 0;
    if (n_model_in == 0)
        return 0;
    if (!dp4_io_rate_change_args_ok(in, out))
        return 0;
    if (out->cap < dp4_io_output_max_out(obj, n_model_in))
        return 0;

    while (consumed < n_model_in) {
        size_t count = n_model_in - consumed;
        size_t got;
        dp4_io_stereo_in stage_in;
        dp4_io_stereo_out stage_out;

        if (count > DP4_IO_OUT_CHUNK)
            count = DP4_IO_OUT_CHUNK;

        if (obj->dac) {
            dp4_io_stereo_in qin;
            dp4_io_stereo_out qout;

            qin.l = in->l + consumed;
            qin.r = in->r + consumed;
            qout.l = obj->scratch_l;
            qout.r = obj->scratch_r;
            qout.cap = count;
            (void)dp4_io_dac_process_raw(obj->dac, &qin, &qout, count);
            stage_in.l = obj->scratch_l;
            stage_in.r = obj->scratch_r;
        } else {
            stage_in.l = in->l + consumed;
            stage_in.r = in->r + consumed;
        }

        stage_out.l = out->l + written;
        stage_out.r = out->r + written;
        stage_out.cap = out->cap - written;

        got = dp4_io_resampler_process_raw(obj->interp, &stage_in, &stage_out,
                                        count);

        if (obj->deemph && got > 0) {
            dp4_io_stereo_in di;
            dp4_io_stereo_out dobj;

            di.l = out->l + written;
            di.r = out->r + written;
            dobj.l = out->l + written;
            dobj.r = out->r + written;
            dobj.cap = got;
            (void)dp4_io_deemphasis_process(obj->deemph, &di, &dobj, got);
        }

        {
            size_t i;
            for (i = 0; i < got; ++i) {
                out->l[written + i] *= obj->gain;
                out->r[written + i] *= obj->gain;
            }
        }

        written += got;
        consumed += count;
    }

    return written;
}

double dp4_io_output_latency_host_frames(const dp4_io_output *obj)
{
    if (!obj)
        return 0.0;
    return dp4_io_resampler_group_delay_out_frames(obj->interp);
}
