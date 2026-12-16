/*
 * dp4_io/internal/resampler_custom.h - custom fixed-rate resampler backend.
 *
 * 8th-order elliptic anti-alias/anti-image filtering with 4-point
 * Catmull-Rom interpolation and decimation.  Selected at build time with
 * RESAMPLER=custom; not part of the public API.
 */
#ifndef DP4_IO_RESAMPLER_CUSTOM_H
#define DP4_IO_RESAMPLER_CUSTOM_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    float b0, b1, b2;
    float a1, a2;
    float z1[2]; /* transposed direct form II state: [0]=L, [1]=R */
    float z2[2];
} dp4_io_sos_section;

/*
 * Fractional downsampler (fs_from >= fs_to):
 * 8th-order elliptic anti-aliasing filter (4 SOS) -> 4-point Catmull-Rom
 * decimator.
 */
typedef struct {
    dp4_io_sos_section sos[4];
    float y0[2], y1[2], y2[2], y3[2]; /* stereo Catmull-Rom history */
    double fs_from;
    double fs_to;
    double phase;         /* next output position relative to y1 (input samples) */
    double out_step_in;   /* input samples per output sample (fs_from/fs_to) */
    int bypass;           /* 1 if fs_from == fs_to */
    int primed;           /* 0 until 2 input samples are in history */
} dp4_io_downsampler;

/*
 * Fractional upsampler (fs_from <= fs_to):
 * 4-point Catmull-Rom interpolator -> 8th-order elliptic anti-imaging filter
 * (4 SOS).
 */
typedef struct {
    dp4_io_sos_section sos[4];
    float y0[2], y1[2], y2[2], y3[2]; /* stereo Catmull-Rom history */
    double fs_from;
    double fs_to;
    double phase;         /* next output position relative to y1 (input samples) */
    double out_step_in;   /* input samples per output sample (fs_from/fs_to) */
    int bypass;           /* 1 if fs_from == fs_to */
    int primed;           /* 0 until 2 input samples are in history */
} dp4_io_upsampler;

/* Downsampler API */
int dp4_io_downsampler_init(dp4_io_downsampler *ds, double fs_from, double fs_to);
void dp4_io_downsampler_reset(dp4_io_downsampler *ds);
size_t dp4_io_downsampler_max_out(const dp4_io_downsampler *ds, size_t n_in);
size_t dp4_io_downsampler_process(dp4_io_downsampler *ds,
                               const float *in_l, const float *in_r,
                               float *out_l, float *out_r,
                               size_t n_in);

/* Upsampler API */
int dp4_io_upsampler_init(dp4_io_upsampler *us, double fs_from, double fs_to);
void dp4_io_upsampler_reset(dp4_io_upsampler *us);
size_t dp4_io_upsampler_max_out(const dp4_io_upsampler *us, size_t n_in);
size_t dp4_io_upsampler_process(dp4_io_upsampler *us,
                             const float *in_l, const float *in_r,
                             float *out_l, float *out_r,
                             size_t n_in);

#ifdef __cplusplus
}
#endif

#endif /* DP4_IO_RESAMPLER_CUSTOM_H */
