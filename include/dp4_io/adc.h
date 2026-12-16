/*
 * dp4_io/adc.h - CX20018-style 16-bit ADC model at 35.7 kHz.
 *
 * Float in -> float out at the fixed model rate.  The model quantises to a
 * signed 16-bit code internally and returns the normalised code
 * (code / 32768) as float.  Quantisation and the nonlinearity are
 * memoryless; there is no droop, integrator or level tracking.
 *
 * Per sample:
 *   y = x + h2*x^2 + h3*x^3     fixed 2nd/3rd-order nonlinearity
 *                               h2 = 7.071e-5, h3 = 1.414e-4
 *                               (0.005% THD at 0 dBFS, split evenly)
 *   y += uniform LCG noise * 5.168324123122108e-5
 *                               ~1 LSB rms; -87 dB in a 20 kHz band
 *                               at fs = 35700
 *   v = 16-bit round half up, then clip to [-32768, 32767]
 *   out = v / 32768
 *
 * L/R noise streams use the fixed LCG seeds 987654321 and 987654322;
 * dp4_io_adc_reset() re-seeds them.  Non-finite input is deterministic:
 * NaN is silence, +/-Inf saturates to the matching output rail.  No
 * allocation inside process().
 *
 * Out of scope: on-chip anti-alias filter, serial clocks, dual-channel
 * mux, dither, mu-law/bit-crush.  This is a same-rate stage; resampling is
 * owned by dp4_io_input/dp4_io_resampler.
 */
#ifndef DP4_IO_ADC_H
#define DP4_IO_ADC_H

#include "dp4_io/common.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct dp4_io_adc dp4_io_adc;

dp4_io_adc *dp4_io_adc_create(void);
void dp4_io_adc_destroy(dp4_io_adc *obj);
void dp4_io_adc_reset(dp4_io_adc *obj);
size_t dp4_io_adc_process(dp4_io_adc *obj,
                       const dp4_io_stereo_in *in,
                       dp4_io_stereo_out *out,
                       size_t frames);

#ifdef __cplusplus
}
#endif

#endif /* DP4_IO_ADC_H */
