/*
 * dp4_io/internal/validate.h - shared public-argument checks.
 */
#ifndef DP4_IO_INTERNAL_VALIDATE_H
#define DP4_IO_INTERNAL_VALIDATE_H

#include "dp4_io/common.h"

static inline int dp4_io_same_rate_args_ok(const dp4_io_stereo_in *in,
                                        const dp4_io_stereo_out *out,
                                        size_t frames)
{
    int in_place;

    if (!in || !out)
        return 0;
    if (!in->l || !in->r || !out->l || !out->r)
        return 0;
    if (out->cap < frames)
        return 0;

    in_place = (out->l == in->l && out->r == in->r);
    if (in_place)
        return 1;
    if (out->l == in->l || out->l == in->r || out->r == in->l ||
        out->r == in->r)
        return 0;
    return 1;
}

static inline int dp4_io_rate_change_args_ok(const dp4_io_stereo_in *in,
                                          const dp4_io_stereo_out *out)
{
    if (!in || !out)
        return 0;
    if (!in->l || !in->r || !out->l || !out->r)
        return 0;
    if (out->l == in->l || out->l == in->r || out->r == in->l ||
        out->r == in->r)
        return 0;
    return 1;
}

#endif /* DP4_IO_INTERNAL_VALIDATE_H */
