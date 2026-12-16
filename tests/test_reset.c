/* test_reset.c - reset reproducibility and capacity atomicity. */
#include <stdlib.h>
#include <string.h>

#include "dp4_io/adc.h"
#include "dp4_io/dac.h"
#include "dp4_io/deemphasis.h"
#include "dp4_io/input.h"
#include "dp4_io/output.h"
#include "dp4_io/preemphasis.h"
#include "dp4_io/resampler.h"
#include "dp4_io/softclip.h"
#include "test_util.h"

typedef struct {
    const char *name;
    void *obj;
    void (*reset)(void *);
    size_t (*process)(void *, const dp4_io_stereo_in *, dp4_io_stereo_out *,
                      size_t);
} reset_dut;

#define WRAP_STAGE(type, prefix)                                             \
    static void prefix##_reset_wrap(void *obj)                               \
    {                                                                        \
        prefix##_reset((type *)obj);                                         \
    }                                                                        \
    static size_t prefix##_process_wrap(void *obj,                           \
                                        const dp4_io_stereo_in *in,             \
                                        dp4_io_stereo_out *out, size_t frames)  \
    {                                                                        \
        return prefix##_process((type *)obj, in, out, frames);               \
    }

WRAP_STAGE(dp4_io_preemphasis, dp4_io_preemphasis)
WRAP_STAGE(dp4_io_softclip, dp4_io_softclip)
WRAP_STAGE(dp4_io_adc, dp4_io_adc)
WRAP_STAGE(dp4_io_deemphasis, dp4_io_deemphasis)
WRAP_STAGE(dp4_io_resampler, dp4_io_resampler)
WRAP_STAGE(dp4_io_dac, dp4_io_dac)
WRAP_STAGE(dp4_io_input, dp4_io_input)
WRAP_STAGE(dp4_io_output, dp4_io_output)

static void fill(float *l, float *r, size_t n)
{
    size_t i;
    for (i = 0; i < n; ++i) {
        l[i] = 0.7f * sinf(0.017f * (float)i) + 0.03f;
        r[i] = 0.5f * cosf(0.023f * (float)i) - 0.02f;
    }
}

static void check_reset_repeat(const reset_dut *dut, size_t n)
{
    float *il, *ir, *ol, *or_, *pl, *pr;
    size_t cap = 2 * n + 128;
    size_t got1, got2, got3;
    dp4_io_stereo_in in;
    dp4_io_stereo_out out;

    il = (float *)malloc(sizeof(float) * n);
    ir = (float *)malloc(sizeof(float) * n);
    ol = (float *)malloc(sizeof(float) * cap);
    or_ = (float *)malloc(sizeof(float) * cap);
    pl = (float *)malloc(sizeof(float) * cap);
    pr = (float *)malloc(sizeof(float) * cap);
    TEST_CHECK(il && ir && ol && or_ && pl && pr);
    if (!il || !ir || !ol || !or_ || !pl || !pr)
        goto done;

    fill(il, ir, n);
    in.l = il;
    in.r = ir;

    dut->reset(dut->obj);
    out.l = ol;
    out.r = or_;
    out.cap = cap;
    got1 = dut->process(dut->obj, &in, &out, n);

    dut->reset(dut->obj);
    out.l = pl;
    out.r = pr;
    out.cap = cap;
    got2 = dut->process(dut->obj, &in, &out, n);

    TEST_CHECK_MSG(got1 == got2, dut->name);
    if (got1 == got2)
        TEST_CHECK_MSG(memcmp(ol, pl, got1 * sizeof(float)) == 0 &&
                           memcmp(or_, pr, got1 * sizeof(float)) == 0,
                       dut->name);

    /* A rejected, under-capacity call must not consume state. */
    dut->reset(dut->obj);
    out.l = ol;
    out.r = or_;
    out.cap = 1;
    TEST_CHECK(dut->process(dut->obj, &in, &out, n) == 0);

    out.l = pl;
    out.r = pr;
    out.cap = cap;
    got3 = dut->process(dut->obj, &in, &out, n);
    TEST_CHECK_MSG(got1 == got3, dut->name);
    if (got1 == got3)
        TEST_CHECK_MSG(memcmp(ol, pl, got1 * sizeof(float)) == 0 &&
                           memcmp(or_, pr, got1 * sizeof(float)) == 0,
                       dut->name);

done:
    free(il);
    free(ir);
    free(ol);
    free(or_);
    free(pl);
    free(pr);
}

int main(void)
{
    dp4_io_preemphasis *pre = dp4_io_preemphasis_create();
    dp4_io_softclip *clip =
        dp4_io_softclip_create(DP4_IO_SOFTCLIP_DEFAULT_THRESHOLD);
    dp4_io_adc *adc = dp4_io_adc_create();
    dp4_io_deemphasis *de = dp4_io_deemphasis_create();
    dp4_io_resampler *dec = dp4_io_resampler_create(DP4_IO_RESAMPLE_DECIM_44100_35700);
    dp4_io_resampler *interp =
        dp4_io_resampler_create(DP4_IO_RESAMPLE_INTERP_35700_44100);
    dp4_io_dac *dac = dp4_io_dac_create();
    dp4_io_input *inp = dp4_io_input_create(DP4_IO_IN_DEFAULT);
    dp4_io_output *out_dac = dp4_io_output_create(DP4_IO_OUT_DEFAULT);
    dp4_io_output *out_no_dac = dp4_io_output_create(0);
    reset_dut duts[10];
    size_t i;

    TEST_CHECK(pre && clip && adc && de && dec && interp && dac && inp &&
               out_dac && out_no_dac);
    if (!(pre && clip && adc && de && dec && interp && dac && inp &&
          out_dac && out_no_dac))
        return dp4_io_test_done("test_reset");

    duts[0] = (reset_dut){ "preemphasis", pre, dp4_io_preemphasis_reset_wrap,
                           dp4_io_preemphasis_process_wrap };
    duts[1] = (reset_dut){ "softclip", clip, dp4_io_softclip_reset_wrap,
                           dp4_io_softclip_process_wrap };
    duts[2] = (reset_dut){ "adc", adc, dp4_io_adc_reset_wrap,
                           dp4_io_adc_process_wrap };
    duts[3] = (reset_dut){ "deemphasis", de, dp4_io_deemphasis_reset_wrap,
                           dp4_io_deemphasis_process_wrap };
    duts[4] = (reset_dut){ "resampler-decim", dec,
                           dp4_io_resampler_reset_wrap,
                           dp4_io_resampler_process_wrap };
    duts[5] = (reset_dut){ "resampler-interp", interp,
                           dp4_io_resampler_reset_wrap,
                           dp4_io_resampler_process_wrap };
    duts[6] = (reset_dut){ "dac", dac, dp4_io_dac_reset_wrap,
                           dp4_io_dac_process_wrap };
    duts[7] = (reset_dut){ "input-chain", inp, dp4_io_input_reset_wrap,
                           dp4_io_input_process_wrap };
    duts[8] = (reset_dut){ "output-chain-dac", out_dac,
                           dp4_io_output_reset_wrap, dp4_io_output_process_wrap };
    duts[9] = (reset_dut){ "output-chain-no-dac", out_no_dac,
                           dp4_io_output_reset_wrap, dp4_io_output_process_wrap };

    for (i = 0; i < sizeof(duts) / sizeof(duts[0]); ++i) {
        size_t n = 257;
        if (i == 4 || i == 7)
            n = 441;
        else if (i == 5 || i == 6 || i == 8 || i == 9)
            n = 357;
        check_reset_repeat(&duts[i], n);
    }

    dp4_io_preemphasis_destroy(pre);
    dp4_io_softclip_destroy(clip);
    dp4_io_adc_destroy(adc);
    dp4_io_deemphasis_destroy(de);
    dp4_io_resampler_destroy(dec);
    dp4_io_resampler_destroy(interp);
    dp4_io_dac_destroy(dac);
    dp4_io_input_destroy(inp);
    dp4_io_output_destroy(out_dac);
    dp4_io_output_destroy(out_no_dac);

    return dp4_io_test_done("test_reset");
}
