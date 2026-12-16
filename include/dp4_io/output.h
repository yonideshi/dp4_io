/*
 * dp4_io/output.h - complete 35.7 kHz -> 44.1 kHz output chain.
 *
 * Chain order: DAC, interpolator, de-emphasis, fixed +9.84 dB output line
 * gain.
 */
#ifndef DP4_IO_OUTPUT_H
#define DP4_IO_OUTPUT_H

#include "dp4_io/common.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct dp4_io_output dp4_io_output;

dp4_io_output *dp4_io_output_create(uint32_t mask);
void dp4_io_output_destroy(dp4_io_output *obj);
void dp4_io_output_reset(dp4_io_output *obj);
size_t dp4_io_output_max_out(const dp4_io_output *obj, size_t n_model_in);
size_t dp4_io_output_process(dp4_io_output *obj,
                          const dp4_io_stereo_in *in,
                          dp4_io_stereo_out *out,
                          size_t n_model_in);
double dp4_io_output_latency_host_frames(const dp4_io_output *obj);

#ifdef __cplusplus
}
#endif

#endif /* DP4_IO_OUTPUT_H */
