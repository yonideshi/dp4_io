/*
 * dp4_io/resampler.h - backend-selectable 21:17 / 17:21 stereo resampler.
 */
#ifndef DP4_IO_RESAMPLER_H
#define DP4_IO_RESAMPLER_H

#include "dp4_io/common.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    DP4_IO_RESAMPLE_DECIM_44100_35700 = 0,   /* Q4, 21:17 */
    DP4_IO_RESAMPLE_INTERP_35700_44100 = 1   /* Q2, 17:21 */
} dp4_io_resampler_mode;

typedef struct dp4_io_resampler dp4_io_resampler;

dp4_io_resampler *dp4_io_resampler_create(dp4_io_resampler_mode mode);
void dp4_io_resampler_destroy(dp4_io_resampler *obj);
void dp4_io_resampler_reset(dp4_io_resampler *obj);
size_t dp4_io_resampler_max_out(const dp4_io_resampler *obj, size_t n_in);
size_t dp4_io_resampler_process(dp4_io_resampler *obj,
                             const dp4_io_stereo_in *in,
                             dp4_io_stereo_out *out,
                             size_t n_in);
double dp4_io_resampler_group_delay_in_frames(const dp4_io_resampler *obj);
double dp4_io_resampler_group_delay_out_frames(const dp4_io_resampler *obj);

#ifdef __cplusplus
}
#endif

#endif /* DP4_IO_RESAMPLER_H */
