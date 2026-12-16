/*
 * dp4_io/input.h - complete 44.1 kHz -> 35.7 kHz input chain.
 *
 * Chain order: sanitise, fixed -9.84 dB input line gain, pre-emphasis,
 * Padé [3/2] soft clip, decimator, ADC.  The gain and soft-clip threshold are
 * fixed internal constants.
 */
#ifndef DP4_IO_INPUT_H
#define DP4_IO_INPUT_H

#include "dp4_io/common.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct dp4_io_input dp4_io_input;

dp4_io_input *dp4_io_input_create(uint32_t mask);
void dp4_io_input_destroy(dp4_io_input *obj);
void dp4_io_input_reset(dp4_io_input *obj);
size_t dp4_io_input_max_out(const dp4_io_input *obj, size_t n_host_in);
size_t dp4_io_input_process(dp4_io_input *obj,
                         const dp4_io_stereo_in *in,
                         dp4_io_stereo_out *out,
                         size_t n_host_in);
double dp4_io_input_latency_host_frames(const dp4_io_input *obj);

#ifdef __cplusplus
}
#endif

#endif /* DP4_IO_INPUT_H */
