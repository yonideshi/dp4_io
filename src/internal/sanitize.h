/*
 * dp4_io/internal/sanitize.h - input-boundary sanitisation.
 */
#ifndef DP4_IO_INTERNAL_SANITIZE_H
#define DP4_IO_INTERNAL_SANITIZE_H

#include <math.h>

static inline float dp4_io_sanitize(float x)
{
    if (isnan(x))
        return 0.0f;
    if (x > 2.0f)
        return 2.0f;
    if (x < -2.0f)
        return -2.0f;
    return x;
}

#endif /* DP4_IO_INTERNAL_SANITIZE_H */
