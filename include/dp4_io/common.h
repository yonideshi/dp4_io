/*
 * dp4_io/common.h - shared types and constants for the DP/4 I/O model.
 */
#ifndef DP4_IO_COMMON_H
#define DP4_IO_COMMON_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define DP4_IO_VERSION_STRING "1.0.0"

/* Fixed host and model rates.  host:model == 21:17. */
#define DP4_IO_HOST_RATE   44100
#define DP4_IO_MODEL_RATE  35700
#define DP4_IO_RATE_NUM    21
#define DP4_IO_RATE_DEN    17

#define DP4_IO_PI 3.14159265358979323846

/*
 * Fixed line gains.  The sheet-5 pre-emphasis shelf has a +9.98 dB
 * asymptote, so a +9.393 dB worst-case pre-emphasised full-scale tone is
 * trimmed by 9.84 dB before the input stage and restored by the matching
 * +9.84 dB output gain.  These are model constants, not a public gain stage.
 */
#define DP4_IO_IN_GAIN_DB  (-9.84)
#define DP4_IO_OUT_GAIN_DB ( 9.84)

/* Input-chain enable bits. */
#define DP4_IO_IN_PREEMPH   (1u << 0)
#define DP4_IO_IN_SOFTCLIP  (1u << 1)
#define DP4_IO_IN_ADC       (1u << 2)
#define DP4_IO_IN_ALL       (DP4_IO_IN_PREEMPH | DP4_IO_IN_SOFTCLIP | DP4_IO_IN_ADC)
#define DP4_IO_IN_DEFAULT   DP4_IO_IN_ALL

/* Output-chain enable bits. */
#define DP4_IO_OUT_DAC      (1u << 0)
#define DP4_IO_OUT_DEEMPH   (1u << 1)
#define DP4_IO_OUT_ALL      (DP4_IO_OUT_DAC | DP4_IO_OUT_DEEMPH)
#define DP4_IO_OUT_DEFAULT  DP4_IO_OUT_ALL

/* Stereo planar buffers.  Capacities are stereo frames, not samples. */
typedef struct {
    const float *l;
    const float *r;
} dp4_io_stereo_in;

typedef struct {
    float *l;
    float *r;
    size_t cap;
} dp4_io_stereo_out;

#ifdef __cplusplus
}
#endif

#endif /* DP4_IO_COMMON_H */
