/* test_gain.c - fixed input/output line gain staging. */
#include <math.h>
#include <stdlib.h>

#include "dp4_io/common.h"
#include "dp4_io/input.h"
#include "dp4_io/output.h"

#include "dsp_util.h"
#include "test_util.h"

#define ANALYSIS_MODEL 17850 /* 0.5 s at 35700 Hz */
#define ANALYSIS_HOST  22050 /* 0.5 s at 44100 Hz */
#define K_BIN          500   /* 1000 Hz on a half-second window */

static double measure_tail(double *buf, size_t n, size_t tail, long k)
{
    return dp4_io_goertzel_amplitude(buf + (n - tail), tail, k);
}

static int test_input_gain(void)
{
    const size_t n_host = 88200;
    const double expected = 0.25 * pow(10.0, DP4_IO_IN_GAIN_DB / 20.0);
    double *src;
    double *m;
    float *sl, *sr, *ol, *or_;
    dp4_io_stereo_in in;
    dp4_io_stereo_out out;
    dp4_io_input *obj;
    size_t cap, got, i;
    double amp;
    int ok = 0;

    obj = dp4_io_input_create(DP4_IO_IN_ADC);
    if (!obj)
        return 0;
    cap = dp4_io_input_max_out(obj, n_host);
    src = (double *)malloc(sizeof(double) * n_host);
    m = (double *)malloc(sizeof(double) * cap);
    sl = (float *)malloc(sizeof(float) * n_host);
    sr = (float *)malloc(sizeof(float) * n_host);
    ol = (float *)malloc(sizeof(float) * cap);
    or_ = (float *)malloc(sizeof(float) * cap);
    if (!src || !m || !sl || !sr || !ol || !or_)
        goto done;

    dp4_io_sine_fill_double(src, n_host, 0.25, 1000.0, 44100.0, 0.0);
    for (i = 0; i < n_host; ++i)
        sl[i] = sr[i] = (float)src[i];

    in.l = sl;
    in.r = sr;
    out.l = ol;
    out.r = or_;
    out.cap = cap;
    got = dp4_io_input_process(obj, &in, &out, n_host);
    if (got < ANALYSIS_MODEL)
        goto done;

    for (i = 0; i < got; ++i)
        m[i] = (double)ol[i];
    amp = measure_tail(m, got, ANALYSIS_MODEL, K_BIN);
    TEST_CHECK_MSG(fabs(amp - expected) / expected < 0.02,
                   "input-only chain reflects -9.84 dB gain");
    ok = 1;

done:
    dp4_io_input_destroy(obj);
    free(src);
    free(m);
    free(sl);
    free(sr);
    free(ol);
    free(or_);
    return ok;
}

static int test_output_gain(void)
{
    const size_t n_model = 71400;
    const double expected = 0.25 * pow(10.0, DP4_IO_OUT_GAIN_DB / 20.0);
    double *src;
    double *m;
    float *sl, *sr, *ol, *or_;
    dp4_io_stereo_in in;
    dp4_io_stereo_out out;
    dp4_io_output *obj;
    size_t cap, got, i;
    double amp;
    int ok = 0;

    obj = dp4_io_output_create(0);
    if (!obj)
        return 0;
    cap = dp4_io_output_max_out(obj, n_model);
    src = (double *)malloc(sizeof(double) * n_model);
    m = (double *)malloc(sizeof(double) * cap);
    sl = (float *)malloc(sizeof(float) * n_model);
    sr = (float *)malloc(sizeof(float) * n_model);
    ol = (float *)malloc(sizeof(float) * cap);
    or_ = (float *)malloc(sizeof(float) * cap);
    if (!src || !m || !sl || !sr || !ol || !or_)
        goto done;

    dp4_io_sine_fill_double(src, n_model, 0.25, 1000.0, 35700.0, 0.0);
    for (i = 0; i < n_model; ++i)
        sl[i] = sr[i] = (float)src[i];

    in.l = sl;
    in.r = sr;
    out.l = ol;
    out.r = or_;
    out.cap = cap;
    got = dp4_io_output_process(obj, &in, &out, n_model);
    if (got < ANALYSIS_HOST)
        goto done;

    for (i = 0; i < got; ++i)
        m[i] = (double)ol[i];
    amp = measure_tail(m, got, ANALYSIS_HOST, K_BIN);
    TEST_CHECK_MSG(fabs(amp - expected) / expected < 0.02,
                   "output-only chain reflects +9.84 dB gain");
    ok = 1;

done:
    dp4_io_output_destroy(obj);
    free(src);
    free(m);
    free(sl);
    free(sr);
    free(ol);
    free(or_);
    return ok;
}

static int test_chain_unity(void)
{
    const size_t n_host_in = 88200;
    double *src;
    double *m;
    float *sl, *sr, *ol, *or_, *ml, *mr;
    dp4_io_stereo_in in;
    dp4_io_stereo_out out;
    dp4_io_input *inp;
    dp4_io_output *outp;
    size_t cap_in, cap_out, got_in, got_out, i;
    double amp;
    int ok = 0;

    inp = dp4_io_input_create(DP4_IO_IN_DEFAULT);
    outp = dp4_io_output_create(DP4_IO_OUT_DEFAULT);
    if (!inp || !outp)
        goto done_obj;

    cap_in = dp4_io_input_max_out(inp, n_host_in);
    cap_out = dp4_io_output_max_out(outp, cap_in);
    src = (double *)malloc(sizeof(double) * n_host_in);
    m = (double *)malloc(sizeof(double) * cap_out);
    sl = (float *)malloc(sizeof(float) * n_host_in);
    sr = (float *)malloc(sizeof(float) * n_host_in);
    ml = (float *)malloc(sizeof(float) * cap_in);
    mr = (float *)malloc(sizeof(float) * cap_in);
    ol = (float *)malloc(sizeof(float) * cap_out);
    or_ = (float *)malloc(sizeof(float) * cap_out);
    if (!src || !m || !sl || !sr || !ml || !mr || !ol || !or_)
        goto done;

    dp4_io_sine_fill_double(src, n_host_in, 0.25, 1000.0, 44100.0, 0.0);
    for (i = 0; i < n_host_in; ++i)
        sl[i] = sr[i] = (float)src[i];

    in.l = sl;
    in.r = sr;
    out.l = ml;
    out.r = mr;
    out.cap = cap_in;
    got_in = dp4_io_input_process(inp, &in, &out, n_host_in);
    if (got_in == 0)
        goto done;

    in.l = ml;
    in.r = mr;
    out.l = ol;
    out.r = or_;
    out.cap = cap_out;
    got_out = dp4_io_output_process(outp, &in, &out, got_in);
    if (got_out < ANALYSIS_HOST)
        goto done;

    for (i = 0; i < got_out; ++i)
        m[i] = (double)ol[i];
    amp = measure_tail(m, got_out, ANALYSIS_HOST, K_BIN);
    TEST_CHECK_MSG(fabs(amp - 0.25) / 0.25 < 0.02,
                   "default input->output chain is unity at 1 kHz");
    ok = 1;

done:
    free(src);
    free(m);
    free(sl);
    free(sr);
    free(ml);
    free(mr);
    free(ol);
    free(or_);
done_obj:
    dp4_io_input_destroy(inp);
    dp4_io_output_destroy(outp);
    return ok;
}

int main(void)
{
    TEST_CHECK(DP4_IO_IN_GAIN_DB == -9.84);
    TEST_CHECK(DP4_IO_OUT_GAIN_DB == 9.84);

    TEST_CHECK(test_input_gain());
    TEST_CHECK(test_output_gain());
    TEST_CHECK(test_chain_unity());

    return dp4_io_test_done("test_gain");
}
