/*
 * dp4_io/softclip.h - stateless threshold-based Padé [3/2] soft limiter.
 *
 * The transfer is exactly linear below |x| = T, follows a Padé [3/2] knee
 * above T, and reaches exactly +/-1.0 at |x| = T + 3*(1 - T).  Beyond that
 * the output is held at +/-1.0.  The curve is continuous with a continuous
 * first derivative at both the threshold and the ceiling, so it does not
 * click when a signal crosses into limiting.
 *
 * The limiter is stateless and symmetric.  reset() is a no-op that preserves
 * the fixed threshold.  dp4_io_input always creates it with the default T = 0.98.
 */
#ifndef DP4_IO_SOFTCLIP_H
#define DP4_IO_SOFTCLIP_H

#include "dp4_io/common.h"

#ifdef __cplusplus
extern "C" {
#endif

#define DP4_IO_SOFTCLIP_DEFAULT_THRESHOLD 0.98
#define DP4_IO_SOFTCLIP_MAX_THRESHOLD     0.999

typedef struct dp4_io_softclip dp4_io_softclip;

/* Returns NULL for a non-finite threshold, threshold < 0, or
 * threshold > DP4_IO_SOFTCLIP_MAX_THRESHOLD. */
dp4_io_softclip *dp4_io_softclip_create(double threshold);
void dp4_io_softclip_destroy(dp4_io_softclip *obj);
void dp4_io_softclip_reset(dp4_io_softclip *obj);
size_t dp4_io_softclip_process(dp4_io_softclip *obj,
                            const dp4_io_stereo_in *in,
                            dp4_io_stereo_out *out,
                            size_t frames);

#ifdef __cplusplus
}
#endif

#endif /* DP4_IO_SOFTCLIP_H */
