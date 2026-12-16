/* test_chain.c - enable-mask matrix and rate/length sanity. */
#include <math.h>
#include <stdlib.h>

#include "dp4_io/input.h"
#include "dp4_io/output.h"
#include "test_util.h"

static void fill(float *l, float *r, size_t n)
{
    size_t i;
    for (i = 0; i < n; ++i) {
        l[i] = 0.25f * sinf(0.03f * (float)i);
        r[i] = 0.20f * cosf(0.041f * (float)i);
    }
}

static void check_input_masks(void)
{
    uint32_t mask;

    for (mask = 0; mask <= DP4_IO_IN_ALL; ++mask) {
        const size_t n = 128;
        float il[128], ir[128];
        float *ol, *or_;
        size_t cap, got, i;
        dp4_io_stereo_in in;
        dp4_io_stereo_out out;
        dp4_io_input *obj = dp4_io_input_create(mask);

        TEST_CHECK_MSG(obj != NULL, "input create for legal mask");
        if (!obj)
            continue;
        cap = dp4_io_input_max_out(obj, n);
        ol = (float *)malloc(sizeof(float) * cap);
        or_ = (float *)malloc(sizeof(float) * cap);
        TEST_CHECK(ol && or_);
        fill(il, ir, n);
        in.l = il;
        in.r = ir;
        out.l = ol;
        out.r = or_;
        out.cap = cap;
        got = dp4_io_input_process(obj, &in, &out, n);
        TEST_CHECK(got > 0 && got <= cap);
        for (i = 0; i < got; ++i)
            TEST_CHECK(isfinite(ol[i]) && isfinite(or_[i]));
        TEST_CHECK(dp4_io_input_latency_host_frames(obj) > 0.0);
        dp4_io_input_destroy(obj);
        free(ol);
        free(or_);
    }
}

static void check_output_masks(void)
{
    uint32_t mask;

    for (mask = 0; mask <= DP4_IO_OUT_ALL; ++mask) {
        const size_t n = 128;
        float il[128], ir[128];
        float *ol, *or_;
        size_t cap, got, i;
        dp4_io_stereo_in in;
        dp4_io_stereo_out out;
        dp4_io_output *obj = dp4_io_output_create(mask);

        TEST_CHECK_MSG(obj != NULL, "output create for legal mask");
        if (!obj)
            continue;
        cap = dp4_io_output_max_out(obj, n);
        ol = (float *)malloc(sizeof(float) * cap);
        or_ = (float *)malloc(sizeof(float) * cap);
        TEST_CHECK(ol && or_);
        fill(il, ir, n);
        in.l = il;
        in.r = ir;
        out.l = ol;
        out.r = or_;
        out.cap = cap;
        got = dp4_io_output_process(obj, &in, &out, n);
        TEST_CHECK(got > 0 && got <= cap);
        for (i = 0; i < got; ++i)
            TEST_CHECK(isfinite(ol[i]) && isfinite(or_[i]));
        TEST_CHECK(dp4_io_output_latency_host_frames(obj) > 0.0);
        dp4_io_output_destroy(obj);
        free(ol);
        free(or_);
    }
}

static size_t rate_case(dp4_io_input *inp, dp4_io_output *outp,
                        int use_input, size_t n)
{
    float *il = (float *)malloc(sizeof(float) * n);
    float *ir = (float *)malloc(sizeof(float) * n);
    size_t cap, got;
    dp4_io_stereo_in in;
    dp4_io_stereo_out out;
    float *ol, *or_;
    size_t i;

    for (i = 0; i < n; ++i) {
        il[i] = 0.25f * sinf(0.02f * (float)i);
        ir[i] = il[i];
    }

    if (use_input)
        cap = dp4_io_input_max_out(inp, n);
    else
        cap = dp4_io_output_max_out(outp, n);

    ol = (float *)malloc(sizeof(float) * cap);
    or_ = (float *)malloc(sizeof(float) * cap);
    in.l = il;
    in.r = ir;
    out.l = ol;
    out.r = or_;
    out.cap = cap;

    if (use_input)
        got = dp4_io_input_process(inp, &in, &out, n);
    else
        got = dp4_io_output_process(outp, &in, &out, n);

    free(il);
    free(ir);
    free(ol);
    free(or_);
    return got;
}

int main(void)
{
    dp4_io_input *inp;
    dp4_io_output *outp;
    size_t got;

    check_input_masks();
    check_output_masks();

    inp = dp4_io_input_create(DP4_IO_IN_DEFAULT);
    outp = dp4_io_output_create(DP4_IO_OUT_DEFAULT);
    TEST_CHECK(inp && outp);
    if (inp && outp) {
        got = rate_case(inp, outp, 1, 44100);
        TEST_CHECK_MSG(got > 35500 && got < 35900,
                       "44100 host frames -> about 35700 seam frames");
        dp4_io_input_reset(inp);

        got = rate_case(inp, outp, 0, 35700);
        TEST_CHECK_MSG(got > 43900 && got < 44300,
                       "35700 seam frames -> about 44100 host frames");
        dp4_io_output_reset(outp);
    }

    /* Explicit DAC-disabled output path (DAC disabled). */
    {
        dp4_io_output *out_no_dac = dp4_io_output_create(0);
        TEST_CHECK(out_no_dac != NULL);
        if (out_no_dac) {
            got = rate_case(inp, out_no_dac, 0, 35700);
            TEST_CHECK_MSG(got > 43900 && got < 44300,
                           "DAC-off path produces a full 44.1 kHz stream");
            dp4_io_output_destroy(out_no_dac);
        }
    }

    dp4_io_input_destroy(inp);
    dp4_io_output_destroy(outp);
    return dp4_io_test_done("test_chain");
}
