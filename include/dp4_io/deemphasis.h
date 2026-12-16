/*
 * dp4_io/deemphasis.h - 2.74 kHz / 8.64 kHz first-order de-emphasis shelf.
 */
#ifndef DP4_IO_DEEMPHASIS_H
#define DP4_IO_DEEMPHASIS_H

#include "dp4_io/common.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct dp4_io_deemphasis dp4_io_deemphasis;

dp4_io_deemphasis *dp4_io_deemphasis_create(void);
void dp4_io_deemphasis_destroy(dp4_io_deemphasis *obj);
void dp4_io_deemphasis_reset(dp4_io_deemphasis *obj);
size_t dp4_io_deemphasis_process(dp4_io_deemphasis *obj,
                              const dp4_io_stereo_in *in,
                              dp4_io_stereo_out *out,
                              size_t frames);

#ifdef __cplusplus
}
#endif

#endif /* DP4_IO_DEEMPHASIS_H */
