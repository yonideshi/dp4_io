/*
 * dp4_io/analog/softclip.c - stateless threshold-based Padé [3/2] soft limiter.
 */
#include "dp4_io/softclip.h"

#include <math.h>
#include <stdlib.h>

#include "internal/simd2.h"
#include "internal/validate.h"

struct dp4_io_softclip {
    double threshold;
    double inv_range; /* 1 / (1 - threshold) */
};

dp4_io_softclip *dp4_io_softclip_create(double threshold)
{
    dp4_io_softclip *obj;

    if (!isfinite(threshold) || threshold < 0.0 ||
        threshold > DP4_IO_SOFTCLIP_MAX_THRESHOLD)
        return NULL;

    obj = (dp4_io_softclip *)malloc(sizeof(*obj));
    if (!obj)
        return NULL;
    obj->threshold = threshold;
    obj->inv_range = 1.0 / (1.0 - threshold);
    return obj;
}

void dp4_io_softclip_destroy(dp4_io_softclip *obj)
{
    free(obj);
}

void dp4_io_softclip_reset(dp4_io_softclip *obj)
{
    /* Stateless; the fixed threshold is preserved. */
    (void)obj;
}

size_t dp4_io_softclip_process(dp4_io_softclip *obj,
                            const dp4_io_stereo_in *in,
                            dp4_io_stereo_out *out,
                            size_t frames)
{
    dp4_io_s2 t, inv_range, one_minus_t;
    dp4_io_s2 c0, c9, c27;
    size_t i;

    if (!obj || !in || !out)
        return 0;
    if (frames == 0)
        return 0;
    if (!dp4_io_same_rate_args_ok(in, out, frames))
        return 0;

    t = dp4_io_s2_broadcast((float)obj->threshold);
    inv_range = dp4_io_s2_broadcast((float)obj->inv_range);
    one_minus_t = dp4_io_s2_broadcast((float)(1.0 - obj->threshold));
    c0 = dp4_io_s2_broadcast(0.0f);
    c9 = dp4_io_s2_broadcast(9.0f);
    c27 = dp4_io_s2_broadcast(27.0f);

    for (i = 0; i < frames; ++i) {
        dp4_io_s2 x = dp4_io_s2_from_stereo(in->l, in->r, i);
        dp4_io_s2 a = dp4_io_s2_max(x, dp4_io_s2_sub(c0, x));
        dp4_io_s2 z = dp4_io_s2_clamp(
            dp4_io_s2_mul(dp4_io_s2_sub(a, t), inv_range), 0.0f, 3.0f);
        dp4_io_s2 z2 = dp4_io_s2_mul(z, z);
        dp4_io_s2 num = dp4_io_s2_mul(z, dp4_io_s2_add(c27, z2));
        dp4_io_s2 den = dp4_io_s2_add(c27, dp4_io_s2_mul(c9, z2));
        dp4_io_s2 p = dp4_io_s2_div(num, den);
        dp4_io_s2 k = dp4_io_s2_mul_add(one_minus_t, p, t);
        dp4_io_s2 ys = dp4_io_s2_select_gt(c0, x, dp4_io_s2_sub(c0, k), k);
        dp4_io_s2 y = dp4_io_s2_select_gt(a, t, ys, x);

        dp4_io_s2_store_stereo(out->l, out->r, i, y);
    }
    return frames;
}
