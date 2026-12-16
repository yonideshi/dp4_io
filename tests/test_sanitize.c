/* test_sanitize.c - input-boundary NaN and range handling. */
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "dp4_io/input.h"
#include "test_util.h"

#define N 128

static size_t run_input(dp4_io_input *obj, const float *l, const float *r,
                        float *ol, float *or_)
{
    dp4_io_stereo_in in;
    dp4_io_stereo_out out;
    size_t cap;

    cap = dp4_io_input_max_out(obj, N);
    in.l = l;
    in.r = r;
    out.l = ol;
    out.r = or_;
    out.cap = cap;
    return dp4_io_input_process(obj, &in, &out, N);
}

int main(void)
{
    float base_l[N], base_r[N];
    float mod_l[N], mod_r[N];
    float a_l[N * 2 + 128], a_r[N * 2 + 128];
    float b_l[N * 2 + 128], b_r[N * 2 + 128];
    dp4_io_input *a;
    dp4_io_input *b;
    size_t i, got_a, got_b;

    for (i = 0; i < N; ++i) {
        base_l[i] = 0.2f * sinf(0.07f * (float)i);
        base_r[i] = 0.15f * cosf(0.05f * (float)i);
    }

    a = dp4_io_input_create(DP4_IO_IN_DEFAULT);
    b = dp4_io_input_create(DP4_IO_IN_DEFAULT);
    TEST_CHECK(a && b);
    if (!a || !b)
        return dp4_io_test_done("test_sanitize");

    /* NaN is replaced by zero before the chain. */
    for (i = 0; i < N; ++i) {
        base_l[i] = 0.2f * sinf(0.07f * (float)i);
        base_r[i] = 0.15f * cosf(0.05f * (float)i);
        mod_l[i] = base_l[i];
        mod_r[i] = base_r[i];
    }
    mod_l[3] = NAN;
    mod_r[17] = NAN;
    mod_l[99] = NAN;
    base_l[3] = 0.0f;
    base_r[17] = 0.0f;
    base_l[99] = 0.0f;

    dp4_io_input_reset(a);
    got_a = run_input(a, mod_l, mod_r, a_l, a_r);
    dp4_io_input_reset(b);
    got_b = run_input(b, base_l, base_r, b_l, b_r);
    TEST_CHECK(got_a == got_b);
    TEST_CHECK(memcmp(a_l, b_l, got_a * sizeof(float)) == 0);
    TEST_CHECK(memcmp(a_r, b_r, got_a * sizeof(float)) == 0);

    /* +Inf and very large positive finite values equal +2.0. */
    for (i = 0; i < N; ++i) {
        mod_l[i] = INFINITY;
        mod_r[i] = 1.0e30f;
        base_l[i] = 2.0f;
        base_r[i] = 2.0f;
    }
    dp4_io_input_reset(a);
    got_a = run_input(a, mod_l, mod_r, a_l, a_r);
    dp4_io_input_reset(b);
    got_b = run_input(b, base_l, base_r, b_l, b_r);
    TEST_CHECK(got_a == got_b);
    TEST_CHECK(memcmp(a_l, b_l, got_a * sizeof(float)) == 0);
    TEST_CHECK(memcmp(a_r, b_r, got_a * sizeof(float)) == 0);

    /* -Inf and very large negative finite values equal -2.0. */
    for (i = 0; i < N; ++i) {
        mod_l[i] = -INFINITY;
        mod_r[i] = -1.0e30f;
        base_l[i] = -2.0f;
        base_r[i] = -2.0f;
    }
    dp4_io_input_reset(a);
    got_a = run_input(a, mod_l, mod_r, a_l, a_r);
    dp4_io_input_reset(b);
    got_b = run_input(b, base_l, base_r, b_l, b_r);
    TEST_CHECK(got_a == got_b);
    TEST_CHECK(memcmp(a_l, b_l, got_a * sizeof(float)) == 0);
    TEST_CHECK(memcmp(a_r, b_r, got_a * sizeof(float)) == 0);

    /* All-NaN input does not poison the output. */
    for (i = 0; i < N; ++i) {
        mod_l[i] = NAN;
        mod_r[i] = NAN;
    }
    dp4_io_input_reset(a);
    got_a = run_input(a, mod_l, mod_r, a_l, a_r);
    TEST_CHECK(got_a > 0);
    for (i = 0; i < got_a; ++i) {
        TEST_CHECK(!isnan(a_l[i]));
        TEST_CHECK(!isnan(a_r[i]));
    }

    dp4_io_input_destroy(a);
    dp4_io_input_destroy(b);
    return dp4_io_test_done("test_sanitize");
}
