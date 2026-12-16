/*
 * dp4_io/dac.h - TDA1541A-style 35.7 kHz DAC quantiser.
 *
 * Same-rate 35.7 kHz in/out.  The 17:21 interpolation to 44.1 kHz is
 * performed by the selected resampler in dp4_io_output; this stage is a
 * 16-bit quantiser, not a reconstruction filter.
 *
 * Each instance owns a seeded per-channel static transfer table derived
 * from the TDA1541A mismatch model: the lower ten bits use
 * passive-divider errors (sigma 0.18*2^((k-9)/2) LSB) and the upper six
 * bits use DEM errors (sigma 0.04 LSB), with the worst major carry
 * constrained to 0.30..0.90 LSB.  Channel 0 uses the fixed reference table.
 * Per sample the model applies:
 *
 *   code = 16-bit round half up, clipped to [-32768, 32767]
 *   q    = table transfer + bow*x^2   bow = 1.5e-5 (~-102.5 dB H2)
 *   q   += uniform LCG noise * 3.65889327529514e-6
 *                                     ~-110 dB in a 20 kHz band at 35700
 *   q    = clamp to [-1, 1]
 *
 * L/R noise streams use the fixed LCG seeds 135792468 and 135792469;
 * dp4_io_dac_reset() re-seeds them but does not rebuild the tables.  There is
 * no glitch, slew limiter or per-sample table regeneration.  Non-finite
 * input is deterministic: NaN is silence, +/-Inf saturates to +/-1.
 */
#ifndef DP4_IO_DAC_H
#define DP4_IO_DAC_H

#include "dp4_io/common.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct dp4_io_dac dp4_io_dac;

dp4_io_dac *dp4_io_dac_create(void);
void dp4_io_dac_destroy(dp4_io_dac *obj);
void dp4_io_dac_reset(dp4_io_dac *obj);
size_t dp4_io_dac_max_out(const dp4_io_dac *obj, size_t n_model_in);
size_t dp4_io_dac_process(dp4_io_dac *obj,
                       const dp4_io_stereo_in *in,
                       dp4_io_stereo_out *out,
                       size_t n_model_in);

#ifdef __cplusplus
}
#endif

#endif /* DP4_IO_DAC_H */
