/*
 * dp4_io/internal/internal_api.h - unchecked helpers used by the chains.
 *
 * These functions assume valid pointers, non-aliasing buffers and enough
 * output capacity.  They never allocate.
 */
#ifndef DP4_IO_INTERNAL_INTERNAL_API_H
#define DP4_IO_INTERNAL_INTERNAL_API_H

#include "dp4_io/common.h"
#include "dp4_io/dac.h"
#include "dp4_io/resampler.h"

size_t dp4_io_resampler_process_raw(dp4_io_resampler *obj,
                                 const dp4_io_stereo_in *in,
                                 dp4_io_stereo_out *out,
                                 size_t n_in);
size_t dp4_io_dac_process_raw(dp4_io_dac *obj,
                           const dp4_io_stereo_in *in,
                           dp4_io_stereo_out *out,
                           size_t n_model_in); /* same-rate model-rate helper */

/* Static DAC transfer (channel mismatch + bow, no noise/clamp). */
float dp4_io_dac_code_transfer(const dp4_io_dac *obj, int channel, int16_t code);

#endif /* DP4_IO_INTERNAL_INTERNAL_API_H */
