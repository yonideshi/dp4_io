/*
 * dp4_io/resample/resampler.c - backend-selectable planar stereo resampler.
 */
#include "dp4_io/resampler.h"

#include <stdint.h>
#include <stdlib.h>

#include "internal/internal_api.h"
#include "internal/validate.h"

#ifndef DP4_IO_RESAMPLER_USE_CUSTOM
#define DP4_IO_RESAMPLER_USE_CUSTOM 0
#endif

#if DP4_IO_RESAMPLER_USE_CUSTOM
#include "internal/resampler_custom.h"
#else
#include "speex_resampler.h"
#endif

struct dp4_io_resampler {
    dp4_io_resampler_mode mode;
    uint32_t in_rate;
    uint32_t out_rate;
#if DP4_IO_RESAMPLER_USE_CUSTOM
    union {
        dp4_io_downsampler decim;
        dp4_io_upsampler interp;
    } custom;
#else
    SpeexResamplerState *state[2];
#endif
};

dp4_io_resampler *dp4_io_resampler_create(dp4_io_resampler_mode mode)
{
    dp4_io_resampler *obj;

    if (mode != DP4_IO_RESAMPLE_DECIM_44100_35700 &&
        mode != DP4_IO_RESAMPLE_INTERP_35700_44100)
        return NULL;

    obj = (dp4_io_resampler *)calloc(1, sizeof(*obj));
    if (!obj)
        return NULL;

    obj->mode = mode;
    if (mode == DP4_IO_RESAMPLE_DECIM_44100_35700) {
        obj->in_rate = 44100u;
        obj->out_rate = 35700u;
    } else {
        obj->in_rate = 35700u;
        obj->out_rate = 44100u;
    }

#if DP4_IO_RESAMPLER_USE_CUSTOM
    if (mode == DP4_IO_RESAMPLE_DECIM_44100_35700) {
        if (dp4_io_downsampler_init(&obj->custom.decim,
                                 (double)obj->in_rate,
                                 (double)obj->out_rate) != 0) {
            free(obj);
            return NULL;
        }
    } else {
        if (dp4_io_upsampler_init(&obj->custom.interp,
                               (double)obj->in_rate,
                               (double)obj->out_rate) != 0) {
            free(obj);
            return NULL;
        }
    }
#else
    {
        int err = 0;

        if (mode == DP4_IO_RESAMPLE_DECIM_44100_35700) {
            obj->state[0] =
                speex_resampler_init(1, obj->in_rate, obj->out_rate, 4, &err);
            if (obj->state[0])
                obj->state[1] = speex_resampler_init(1, obj->in_rate,
                                                     obj->out_rate, 4, &err);
        } else {
            obj->state[0] =
                speex_resampler_init(1, obj->in_rate, obj->out_rate, 2, &err);
            if (obj->state[0])
                obj->state[1] = speex_resampler_init(1, obj->in_rate,
                                                     obj->out_rate, 2, &err);
        }

        if (!obj->state[0] || !obj->state[1]) {
            if (obj->state[0])
                speex_resampler_destroy(obj->state[0]);
            if (obj->state[1])
                speex_resampler_destroy(obj->state[1]);
            free(obj);
            return NULL;
        }
    }
#endif
    return obj;
}

void dp4_io_resampler_destroy(dp4_io_resampler *obj)
{
    if (!obj)
        return;
#if !DP4_IO_RESAMPLER_USE_CUSTOM
    if (obj->state[0])
        speex_resampler_destroy(obj->state[0]);
    if (obj->state[1])
        speex_resampler_destroy(obj->state[1]);
#endif
    free(obj);
}

void dp4_io_resampler_reset(dp4_io_resampler *obj)
{
    if (!obj)
        return;
#if DP4_IO_RESAMPLER_USE_CUSTOM
    if (obj->mode == DP4_IO_RESAMPLE_DECIM_44100_35700)
        dp4_io_downsampler_reset(&obj->custom.decim);
    else
        dp4_io_upsampler_reset(&obj->custom.interp);
#else
    if (obj->state[0])
        speex_resampler_reset_mem(obj->state[0]);
    if (obj->state[1])
        speex_resampler_reset_mem(obj->state[1]);
#endif
}

size_t dp4_io_resampler_max_out(const dp4_io_resampler *obj, size_t n_in)
{
    size_t num, den;

    if (!obj)
        return 0;
    num = (size_t)obj->out_rate;
    den = (size_t)obj->in_rate;
    return ((n_in * num) + den - 1) / den + 4;
}

size_t dp4_io_resampler_process_raw(dp4_io_resampler *obj,
                                 const dp4_io_stereo_in *in,
                                 dp4_io_stereo_out *out,
                                 size_t n_in)
{
#if DP4_IO_RESAMPLER_USE_CUSTOM
    if (!obj || !in || !out || n_in == 0)
        return 0;

    if (obj->mode == DP4_IO_RESAMPLE_DECIM_44100_35700) {
        return dp4_io_downsampler_process(&obj->custom.decim, in->l, in->r,
                                       out->l, out->r, n_in);
    }
    return dp4_io_upsampler_process(&obj->custom.interp, in->l, in->r, out->l,
                                 out->r, n_in);
#else
    spx_uint32_t in_len, out_len_l, out_len_r;
    size_t cap;

    if (!obj || !in || !out || n_in == 0)
        return 0;

    cap = out->cap;
    if (cap > (size_t)UINT32_MAX)
        cap = (size_t)UINT32_MAX;

    in_len = (spx_uint32_t)n_in;
    out_len_l = (spx_uint32_t)cap;
    (void)speex_resampler_process_float(obj->state[0], 0, in->l, &in_len,
                                        out->l, &out_len_l);

    in_len = (spx_uint32_t)n_in;
    out_len_r = (spx_uint32_t)cap;
    (void)speex_resampler_process_float(obj->state[1], 0, in->r, &in_len,
                                        out->r, &out_len_r);

    return out_len_l < out_len_r ? (size_t)out_len_l : (size_t)out_len_r;
#endif
}

size_t dp4_io_resampler_process(dp4_io_resampler *obj,
                             const dp4_io_stereo_in *in,
                             dp4_io_stereo_out *out,
                             size_t n_in)
{
    if (!obj || !in || !out)
        return 0;
    if (n_in == 0)
        return 0;
    if (!dp4_io_rate_change_args_ok(in, out))
        return 0;
    if (out->cap < dp4_io_resampler_max_out(obj, n_in))
        return 0;

    return dp4_io_resampler_process_raw(obj, in, out, n_in);
}

double dp4_io_resampler_group_delay_in_frames(const dp4_io_resampler *obj)
{
    if (!obj)
        return 0.0;
#if DP4_IO_RESAMPLER_USE_CUSTOM
    /*
     * Nominal algorithmic latency in input frames (IIR phase excluded).
     * Both paths prime 2 history samples before emitting t=0.
     */
    return 2.0;
#else
    if (!obj->state[0])
        return 0.0;
    return (double)speex_resampler_get_input_latency(obj->state[0]);
#endif
}

double dp4_io_resampler_group_delay_out_frames(const dp4_io_resampler *obj)
{
    if (!obj)
        return 0.0;
#if DP4_IO_RESAMPLER_USE_CUSTOM
    {
        double input_frames = dp4_io_resampler_group_delay_in_frames(obj);

        return input_frames * (double)obj->out_rate / (double)obj->in_rate;
    }
#else
    if (!obj->state[0])
        return 0.0;
    return (double)speex_resampler_get_output_latency(obj->state[0]);
#endif
}
