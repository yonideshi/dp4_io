/*
 * dp4_io/preemphasis.h - 2.74 kHz / 8.64 kHz first-order pre-emphasis shelf.
 */
#ifndef DP4_IO_PREEMPHASIS_H
#define DP4_IO_PREEMPHASIS_H

#include "dp4_io/common.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct dp4_io_preemphasis dp4_io_preemphasis;

dp4_io_preemphasis *dp4_io_preemphasis_create(void);
void dp4_io_preemphasis_destroy(dp4_io_preemphasis *obj);
void dp4_io_preemphasis_reset(dp4_io_preemphasis *obj);
size_t dp4_io_preemphasis_process(dp4_io_preemphasis *obj,
                               const dp4_io_stereo_in *in,
                               dp4_io_stereo_out *out,
                               size_t frames);

#ifdef __cplusplus
}
#endif

#endif /* DP4_IO_PREEMPHASIS_H */
