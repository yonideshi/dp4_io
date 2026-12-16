/* test_stages.c - public stage API, aliasing and stereo independence. */
#include <math.h>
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

#define N 64

static void fill_signals(float *l, float *r)
{
    size_t i;
    for (i = 0; i < N; ++i) {
        l[i] = 0.7f * sinf(0.071f * (float)i) + 0.1f;
        r[i] = 0.5f * cosf(0.113f * (float)i) - 0.05f;
    }
}

static void check_same_rate_stage(const char *name, void *obj,
                                  void (*reset)(void *),
                                  size_t (*process)(void *,
                                                    const dp4_io_stereo_in *,
                                                    dp4_io_stereo_out *,
                                                    size_t),
                                  int seeded)
{
    float il[N], ir[N], ol[N], orr[N], pl[N], pr[N];
    float cl[N], cr[N], rl[N], rr[N];
    dp4_io_stereo_in in;
    dp4_io_stereo_out out;
    size_t i;

    fill_signals(il, ir);
    in.l = il;
    in.r = ir;

    reset(obj);
    out.l = ol;
    out.r = orr;
    out.cap = N;
    TEST_CHECK(process(obj, &in, &out, N) == N);
    for (i = 0; i < N; ++i)
        TEST_CHECK(isfinite(ol[i]) && isfinite(orr[i]));

    /* NULL and zero-frame handling. */
    TEST_CHECK(process(NULL, &in, &out, N) == 0);
    TEST_CHECK(process(obj, NULL, &out, N) == 0);
    TEST_CHECK(process(obj, &in, NULL, N) == 0);
    TEST_CHECK(process(obj, &in, &out, 0) == 0);

    /* Short capacity leaves the object untouched. */
    out.cap = N - 1;
    TEST_CHECK(process(obj, &in, &out, N) == 0);

    /* Cross-channel swap aliasing is rejected. */
    out.l = ir;
    out.r = il;
    out.cap = N;
    TEST_CHECK(process(obj, &in, &out, N) == 0);

    /* Exact in-place is allowed and matches out-of-place. */
    memcpy(pl, il, sizeof(pl));
    memcpy(pr, ir, sizeof(pr));
    reset(obj);
    {
        dp4_io_stereo_in pin;
        dp4_io_stereo_out pout;
        pin.l = pl;
        pin.r = pr;
        pout.l = pl;
        pout.r = pr;
        pout.cap = N;
        TEST_CHECK(process(obj, &pin, &pout, N) == N);
    }
    TEST_CHECK(memcmp(ol, pl, sizeof(pl)) == 0);
    TEST_CHECK(memcmp(orr, pr, sizeof(pr)) == 0);

    if (!seeded) {
        /* Identical channels stay identical through deterministic stages. */
        for (i = 0; i < N; ++i) {
            cl[i] = il[i];
            cr[i] = il[i];
        }
        in.l = cl;
        in.r = cr;
        out.l = ol;
        out.r = orr;
        out.cap = N;
        reset(obj);
        TEST_CHECK(process(obj, &in, &out, N) == N);
        TEST_CHECK(memcmp(ol, orr, sizeof(ol)) == 0);
    }

    /* Left and right channels are independent. */
    in.l = il;
    in.r = ir;
    out.l = ol;
    out.r = orr;
    out.cap = N;
    reset(obj);
    TEST_CHECK(process(obj, &in, &out, N) == N);

    for (i = 0; i < N; ++i) {
        cl[i] = il[i];
        cr[i] = 0.0f;
    }
    in.l = cl;
    in.r = cr;
    out.l = rl;
    out.r = rr;
    out.cap = N;
    reset(obj);
    TEST_CHECK(process(obj, &in, &out, N) == N);
    for (i = 0; i < N; ++i)
        TEST_CHECK(rl[i] == ol[i]);

    (void)name;
}

typedef size_t (*process_fn)(void *, const dp4_io_stereo_in *,
                             const dp4_io_stereo_out *, size_t);
#define WRAP_PROCESS(type, prefix)                                          \
    static size_t prefix##_process_wrap(void *obj, const dp4_io_stereo_in *in, \
                                        dp4_io_stereo_out *out, size_t frames) \
    {                                                                        \
        return prefix##_process((type *)obj, in, out, frames);              \
    }

#define WRAP_RESET(type, prefix)                     \
    static void prefix##_reset_wrap(void *obj)       \
    {                                                \
        prefix##_reset((type *)obj);                 \
    }

WRAP_PROCESS(dp4_io_preemphasis, dp4_io_preemphasis)
WRAP_PROCESS(dp4_io_softclip, dp4_io_softclip)
WRAP_PROCESS(dp4_io_adc, dp4_io_adc)
WRAP_PROCESS(dp4_io_deemphasis, dp4_io_deemphasis)
WRAP_PROCESS(dp4_io_dac, dp4_io_dac)
WRAP_RESET(dp4_io_preemphasis, dp4_io_preemphasis)
WRAP_RESET(dp4_io_softclip, dp4_io_softclip)
WRAP_RESET(dp4_io_adc, dp4_io_adc)
WRAP_RESET(dp4_io_deemphasis, dp4_io_deemphasis)
WRAP_RESET(dp4_io_dac, dp4_io_dac)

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
    dp4_io_input *inp;
    dp4_io_output *outp;

    TEST_CHECK(pre && clip && adc && de && dec && interp && dac);
    TEST_CHECK(dp4_io_resampler_create((dp4_io_resampler_mode)99) == NULL);

    check_same_rate_stage("preemphasis", pre, dp4_io_preemphasis_reset_wrap,
                          dp4_io_preemphasis_process_wrap, 0);
    check_same_rate_stage("softclip", clip, dp4_io_softclip_reset_wrap,
                          dp4_io_softclip_process_wrap, 0);
    check_same_rate_stage("adc", adc, dp4_io_adc_reset_wrap,
                          dp4_io_adc_process_wrap, 1);
    check_same_rate_stage("deemphasis", de, dp4_io_deemphasis_reset_wrap,
                          dp4_io_deemphasis_process_wrap, 0);
    check_same_rate_stage("dac", dac, dp4_io_dac_reset_wrap,
                          dp4_io_dac_process_wrap, 1);

    /* Rate-changing in-place is always rejected. */
    {
        float l[128], r[128];
        dp4_io_stereo_in in;
        dp4_io_stereo_out out;
        size_t i;

        for (i = 0; i < 128; ++i) {
            l[i] = 0.1f;
            r[i] = -0.1f;
        }
        in.l = l;
        in.r = r;
        out.l = l;
        out.r = r;
        out.cap = 128;
        TEST_CHECK(dp4_io_resampler_process(dec, &in, &out, 21) == 0);
        TEST_CHECK(dp4_io_resampler_process(interp, &in, &out, 17) == 0);

        out.l = l;
        out.r = r + 64;
        out.cap = 64;
        TEST_CHECK(dp4_io_resampler_process(dec, &in, &out, 21) == 0);
    }

    /* Chains: invalid masks and in-place rejection. */
    TEST_CHECK(dp4_io_input_create(0x80000000u) == NULL);
    TEST_CHECK(dp4_io_output_create(0x80000000u) == NULL);
    inp = dp4_io_input_create(DP4_IO_IN_DEFAULT);
    outp = dp4_io_output_create(DP4_IO_OUT_DEFAULT);
    TEST_CHECK(inp && outp);
    {
        float l[128], r[128];
        dp4_io_stereo_in in;
        dp4_io_stereo_out out;

        in.l = l;
        in.r = r;
        out.l = l;
        out.r = r;
        out.cap = 128;
        TEST_CHECK(dp4_io_input_process(inp, &in, &out, 21) == 0);
        TEST_CHECK(dp4_io_output_process(outp, &in, &out, 17) == 0);
    }

    dp4_io_input_destroy(inp);
    dp4_io_output_destroy(outp);
    dp4_io_preemphasis_destroy(pre);
    dp4_io_softclip_destroy(clip);
    dp4_io_adc_destroy(adc);
    dp4_io_deemphasis_destroy(de);
    dp4_io_resampler_destroy(dec);
    dp4_io_resampler_destroy(interp);
    dp4_io_dac_destroy(dac);

    /* Destroy/reset NULL are no-ops. */
    dp4_io_preemphasis_destroy(NULL);
    dp4_io_preemphasis_reset(NULL);
    dp4_io_softclip_destroy(NULL);
    dp4_io_softclip_reset(NULL);
    dp4_io_adc_destroy(NULL);
    dp4_io_adc_reset(NULL);
    dp4_io_deemphasis_destroy(NULL);
    dp4_io_deemphasis_reset(NULL);
    dp4_io_resampler_destroy(NULL);
    dp4_io_resampler_reset(NULL);
    dp4_io_dac_destroy(NULL);
    dp4_io_dac_reset(NULL);
    dp4_io_input_destroy(NULL);
    dp4_io_input_reset(NULL);
    dp4_io_output_destroy(NULL);
    dp4_io_output_reset(NULL);

    return dp4_io_test_done("test_stages");
}
