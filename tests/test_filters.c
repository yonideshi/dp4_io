/* test_filters.c - emphasis shelf sanity. */
#include <math.h>
#include <stdlib.h>

#include "dp4_io/deemphasis.h"
#include "dp4_io/preemphasis.h"
#include "dsp_util.h"
#include "test_util.h"

#define FS 44100
#define MEAS_N 44100
#define SETTLE 8820
#define TOTAL (MEAS_N + SETTLE)

typedef size_t (*proc_fn)(void *, const dp4_io_stereo_in *, dp4_io_stereo_out *,
                          size_t);

typedef struct {
    void *obj;
    proc_fn process;
    void (*reset)(void *);
} stage_ref;

static void pre_reset(void *p) { dp4_io_preemphasis_reset((dp4_io_preemphasis *)p); }
static void de_reset(void *p) { dp4_io_deemphasis_reset((dp4_io_deemphasis *)p); }

static size_t pre_process(void *p, const dp4_io_stereo_in *in,
                          dp4_io_stereo_out *out, size_t n)
{
    return dp4_io_preemphasis_process((dp4_io_preemphasis *)p, in, out, n);
}

static size_t de_process(void *p, const dp4_io_stereo_in *in,
                         dp4_io_stereo_out *out, size_t n)
{
    return dp4_io_deemphasis_process((dp4_io_deemphasis *)p, in, out, n);
}

static double measure_stage_db(const stage_ref *stage, double freq,
                               double amp)
{
    float *il = (float *)malloc(sizeof(float) * TOTAL);
    float *ir = (float *)malloc(sizeof(float) * TOTAL);
    float *ol = (float *)malloc(sizeof(float) * TOTAL);
    float *or_ = (float *)malloc(sizeof(float) * TOTAL);
    double *din = (double *)malloc(sizeof(double) * TOTAL);
    double *dout = (double *)malloc(sizeof(double) * MEAS_N);
    dp4_io_stereo_in in;
    dp4_io_stereo_out out;
    size_t i, got;
    long k;
    double aout;
    double result = 0.0;

    TEST_CHECK(il && ir && ol && or_ && din && dout);
    if (!il || !ir || !ol || !or_ || !din || !dout)
        goto done;

    dp4_io_sine_fill_double(din, TOTAL, amp, freq, (double)FS, 0.0);
    for (i = 0; i < TOTAL; ++i) {
        il[i] = (float)din[i];
        ir[i] = (float)din[i];
    }

    stage->reset(stage->obj);
    in.l = il;
    in.r = ir;
    out.l = ol;
    out.r = or_;
    out.cap = TOTAL;
    got = stage->process(stage->obj, &in, &out, TOTAL);
    TEST_CHECK(got == TOTAL);
    if (got != TOTAL)
        goto done;

    for (i = 0; i < MEAS_N; ++i)
        dout[i] = (double)ol[SETTLE + i];
    k = lround(freq * (double)MEAS_N / (double)FS);
    aout = dp4_io_goertzel_amplitude(dout, MEAS_N, k);
    result = 20.0 * log10(aout / amp);

done:
    free(il);
    free(ir);
    free(ol);
    free(or_);
    free(din);
    free(dout);
    return result;
}

static double measure_cascade_db(dp4_io_preemphasis *pre, dp4_io_deemphasis *de,
                                 double freq, double amp)
{
    float *il = (float *)malloc(sizeof(float) * TOTAL);
    float *ir = (float *)malloc(sizeof(float) * TOTAL);
    float *ol = (float *)malloc(sizeof(float) * TOTAL);
    float *or_ = (float *)malloc(sizeof(float) * TOTAL);
    double *din = (double *)malloc(sizeof(double) * TOTAL);
    double *dout = (double *)malloc(sizeof(double) * MEAS_N);
    dp4_io_stereo_in in;
    dp4_io_stereo_out out;
    size_t i, got;
    long k;
    double aout;
    double result = 0.0;

    TEST_CHECK(il && ir && ol && or_ && din && dout);
    if (!il || !ir || !ol || !or_ || !din || !dout)
        goto done;

    dp4_io_sine_fill_double(din, TOTAL, amp, freq, (double)FS, 0.0);
    for (i = 0; i < TOTAL; ++i) {
        il[i] = (float)din[i];
        ir[i] = (float)din[i];
    }

    dp4_io_preemphasis_reset(pre);
    in.l = il;
    in.r = ir;
    out.l = ol;
    out.r = or_;
    out.cap = TOTAL;
    got = dp4_io_preemphasis_process(pre, &in, &out, TOTAL);
    TEST_CHECK(got == TOTAL);

    dp4_io_deemphasis_reset(de);
    in.l = ol;
    in.r = or_;
    out.l = ol;
    out.r = or_;
    out.cap = TOTAL;
    got = dp4_io_deemphasis_process(de, &in, &out, TOTAL);
    TEST_CHECK(got == TOTAL);
    if (got != TOTAL)
        goto done;

    for (i = 0; i < MEAS_N; ++i)
        dout[i] = (double)ol[SETTLE + i];
    k = lround(freq * (double)MEAS_N / (double)FS);
    aout = dp4_io_goertzel_amplitude(dout, MEAS_N, k);
    result = 20.0 * log10(aout / amp);

done:
    free(il);
    free(ir);
    free(ol);
    free(or_);
    free(din);
    free(dout);
    return result;
}

int main(void)
{
    dp4_io_preemphasis *pre = dp4_io_preemphasis_create();
    dp4_io_deemphasis *de = dp4_io_deemphasis_create();
    stage_ref pre_ref, de_ref;
    double pre_lf, pre_hf, de_lf, de_hf, pair_1k;

    TEST_CHECK(pre && de);
    if (!pre || !de)
        return dp4_io_test_done("test_filters");

    pre_ref = (stage_ref){ pre, pre_process, pre_reset };
    de_ref = (stage_ref){ de, de_process, de_reset };

    pre_lf = measure_stage_db(&pre_ref, 100.0, 0.05);
    pre_hf = measure_stage_db(&pre_ref, 15000.0, 0.05);
    de_lf = measure_stage_db(&de_ref, 100.0, 0.05);
    de_hf = measure_stage_db(&de_ref, 15000.0, 0.05);
    pair_1k = measure_cascade_db(pre, de, 1000.0, 0.05);

    TEST_CHECK_MSG(pre_hf > pre_lf + 3.0, "pre-emphasis boosts HF");
    TEST_CHECK_MSG(de_hf < de_lf - 3.0, "de-emphasis cuts HF");
    TEST_CHECK_MSG(fabs(pair_1k) < 0.05, "pre + de emphasis is near unity");

    printf("pre LF/HF: %.3f / %.3f dB\n", pre_lf, pre_hf);
    printf("de  LF/HF: %.3f / %.3f dB\n", de_lf, de_hf);
    printf("pre+de @1k: %.4f dB\n", pair_1k);

    dp4_io_preemphasis_destroy(pre);
    dp4_io_deemphasis_destroy(de);
    return dp4_io_test_done("test_filters");
}
