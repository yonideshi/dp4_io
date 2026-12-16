/*
 * dp4_io/analog/deemphasis.c - 2.74 kHz / 8.64 kHz de-emphasis shelf.
 */
#include "dp4_io/deemphasis.h"

#include <stdlib.h>

#include "internal/biquad.h"
#include "internal/validate.h"

struct dp4_io_deemphasis {
    dp4_io_biquad bq;
};

dp4_io_deemphasis *dp4_io_deemphasis_create(void)
{
    dp4_io_deemphasis *obj = (dp4_io_deemphasis *)malloc(sizeof(*obj));
    if (!obj)
        return NULL;
    dp4_io_biquad_set_emphasis(&obj->bq, (double)DP4_IO_HOST_RATE, 1);
    return obj;
}

void dp4_io_deemphasis_destroy(dp4_io_deemphasis *obj)
{
    free(obj);
}

void dp4_io_deemphasis_reset(dp4_io_deemphasis *obj)
{
    if (obj)
        dp4_io_biquad_reset(&obj->bq);
}

size_t dp4_io_deemphasis_process(dp4_io_deemphasis *obj,
                              const dp4_io_stereo_in *in,
                              dp4_io_stereo_out *out,
                              size_t frames)
{
    if (!obj || !in || !out)
        return 0;
    if (frames == 0)
        return 0;
    if (!dp4_io_same_rate_args_ok(in, out, frames))
        return 0;

    dp4_io_biquad_process(&obj->bq, in->l, in->r, out->l, out->r, frames);
    return frames;
}
