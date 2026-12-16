/* test_max_out.c - conservative max_out bounds and guard canaries. */
#include <math.h>
#include <stdlib.h>

#include "dp4_io/dac.h"
#include "dp4_io/input.h"
#include "dp4_io/output.h"
#include "dp4_io/resampler.h"
#include "test_util.h"

#define GUARD 8
#define SENTINEL 1234567.0f

typedef struct {
    const char *name;
    void *obj;
    void (*reset)(void *);
    size_t (*max_out)(const void *, size_t);
    size_t (*process)(void *, const dp4_io_stereo_in *, dp4_io_stereo_out *,
                      size_t);
} max_dut;

#define WRAP_RESAMPLER(type, prefix)                                       \
    static void prefix##_reset_w(void *o) { prefix##_reset((type *)o); }    \
    static size_t prefix##_max_w(const void *o, size_t n)                  \
    {                                                                      \
        return prefix##_max_out((const type *)o, n);                       \
    }                                                                      \
    static size_t prefix##_process_w(void *o, const dp4_io_stereo_in *in,     \
                                     dp4_io_stereo_out *out, size_t n)        \
    {                                                                      \
        return prefix##_process((type *)o, in, out, n);                    \
    }

WRAP_RESAMPLER(dp4_io_resampler, dp4_io_resampler)
WRAP_RESAMPLER(dp4_io_dac, dp4_io_dac)
WRAP_RESAMPLER(dp4_io_input, dp4_io_input)
WRAP_RESAMPLER(dp4_io_output, dp4_io_output)

static void run_case(const max_dut *dut, size_t n)
{
    size_t cap = dut->max_out(dut->obj, n);
    float *il = (float *)malloc(sizeof(float) * (n + 1));
    float *ir = (float *)malloc(sizeof(float) * (n + 1));
    float *lb = (float *)malloc(sizeof(float) * (cap + 2 * GUARD));
    float *rb = (float *)malloc(sizeof(float) * (cap + 2 * GUARD));
    float *ol;
    float *or_;
    dp4_io_stereo_in in;
    dp4_io_stereo_out out;
    size_t i, got;

    TEST_CHECK(il && ir && lb && rb);
    if (!il || !ir || !lb || !rb)
        goto done;

    for (i = 0; i < n; ++i) {
        il[i] = 0.1f * sinf(0.013f * (float)i);
        ir[i] = 0.1f * cosf(0.019f * (float)i);
    }
    il[n] = 0.0f;
    ir[n] = 0.0f;

    for (i = 0; i < cap + 2 * GUARD; ++i) {
        lb[i] = SENTINEL;
        rb[i] = SENTINEL;
    }

    ol = lb + GUARD;
    or_ = rb + GUARD;
    in.l = il;
    in.r = ir;
    out.l = ol;
    out.r = or_;
    out.cap = cap;

    dut->reset(dut->obj);
    got = dut->process(dut->obj, &in, &out, n);
    TEST_CHECK_MSG(got <= cap, dut->name);
    if (n == 0)
        TEST_CHECK_MSG(got == 0, dut->name);

    for (i = 0; i < GUARD; ++i) {
        TEST_CHECK_MSG(lb[i] == SENTINEL, dut->name);
        TEST_CHECK_MSG(rb[i] == SENTINEL, dut->name);
        TEST_CHECK_MSG(lb[GUARD + cap + i] == SENTINEL, dut->name);
        TEST_CHECK_MSG(rb[GUARD + cap + i] == SENTINEL, dut->name);
    }

done:
    free(il);
    free(ir);
    free(lb);
    free(rb);
}

int main(void)
{
    static const size_t ns[] = {
        0, 1, 2, 16, 17, 21, 31, 32, 33, 255, 256, 257, 1024, 44100
    };
    dp4_io_resampler *dec = dp4_io_resampler_create(DP4_IO_RESAMPLE_DECIM_44100_35700);
    dp4_io_resampler *interp =
        dp4_io_resampler_create(DP4_IO_RESAMPLE_INTERP_35700_44100);
    dp4_io_dac *dac = dp4_io_dac_create();
    dp4_io_input *inp = dp4_io_input_create(DP4_IO_IN_DEFAULT);
    dp4_io_output *out_dac = dp4_io_output_create(DP4_IO_OUT_DEFAULT);
    dp4_io_output *out_no_dac = dp4_io_output_create(0);
    max_dut duts[6];
    size_t i, j;

    TEST_CHECK(dec && interp && dac && inp && out_dac && out_no_dac);
    if (!(dec && interp && dac && inp && out_dac && out_no_dac))
        return dp4_io_test_done("test_max_out");

    duts[0] = (max_dut){ "resampler-decim", dec, dp4_io_resampler_reset_w,
                         dp4_io_resampler_max_w, dp4_io_resampler_process_w };
    duts[1] = (max_dut){ "resampler-interp", interp, dp4_io_resampler_reset_w,
                         dp4_io_resampler_max_w, dp4_io_resampler_process_w };
    duts[2] = (max_dut){ "dac", dac, dp4_io_dac_reset_w, dp4_io_dac_max_w,
                         dp4_io_dac_process_w };
    duts[3] = (max_dut){ "input-chain", inp, dp4_io_input_reset_w,
                         dp4_io_input_max_w, dp4_io_input_process_w };
    duts[4] = (max_dut){ "output-chain-dac", out_dac, dp4_io_output_reset_w,
                         dp4_io_output_max_w, dp4_io_output_process_w };
    duts[5] = (max_dut){ "output-chain-no-dac", out_no_dac,
                         dp4_io_output_reset_w, dp4_io_output_max_w,
                         dp4_io_output_process_w };

    for (i = 0; i < sizeof(duts) / sizeof(duts[0]); ++i)
        for (j = 0; j < sizeof(ns) / sizeof(ns[0]); ++j)
            run_case(&duts[i], ns[j]);

    dp4_io_resampler_destroy(dec);
    dp4_io_resampler_destroy(interp);
    dp4_io_dac_destroy(dac);
    dp4_io_input_destroy(inp);
    dp4_io_output_destroy(out_dac);
    dp4_io_output_destroy(out_no_dac);
    return dp4_io_test_done("test_max_out");
}
