/* test_softclip.c - threshold-based Pade [3/2] limiter transfer. */
#include <math.h>

#include "dp4_io/softclip.h"
#include "test_util.h"

static int apply(dp4_io_softclip *obj, float x, float *yl, float *yr)
{
    float il = x, ir = x;
    float ol = 0.0f, orr = 0.0f;
    dp4_io_stereo_in in;
    dp4_io_stereo_out out;
    size_t got;

    in.l = &il;
    in.r = &ir;
    out.l = &ol;
    out.r = &orr;
    out.cap = 1;
    got = dp4_io_softclip_process(obj, &in, &out, 1);
    *yl = ol;
    *yr = orr;
    return got == 1;
}

int main(void)
{
    dp4_io_softclip *clip = dp4_io_softclip_create(0.95);
    float yl, yr;
    const double knee = 0.95 + 0.05 * (28.0 / 36.0);
    const double dknee = 0.98 + 0.02 * (28.0 / 36.0);
    int i;

    TEST_CHECK(clip != NULL);
    if (!clip)
        return dp4_io_test_done("test_softclip");

    /* Exact linear pass-through below the threshold, including 0. */
    {
        const float values[] = { 0.0f, 0.5f, -0.5f, 0.95f, -0.95f };
        for (i = 0; i < (int)(sizeof(values) / sizeof(values[0])); ++i) {
            TEST_CHECK(apply(clip, values[i], &yl, &yr));
            TEST_CHECK(yl == values[i] && yr == values[i]);
        }
    }

    /* Pade knee at x = 1.0. */
    TEST_CHECK(apply(clip, 1.0f, &yl, &yr));
    TEST_NEAR(yl, knee, 1.0e-5);
    TEST_NEAR(yr, knee, 1.0e-5);
    TEST_CHECK(apply(clip, -1.0f, &yl, &yr));
    TEST_NEAR(yl, -knee, 1.0e-5);
    TEST_NEAR(yr, -knee, 1.0e-5);

    /* Exact ceiling at T + 3*(1-T) = 1.10, then held at +/-1.0. */
    TEST_CHECK(apply(clip, 1.10f, &yl, &yr));
    TEST_NEAR(yl, 1.0, 1.0e-6);
    TEST_NEAR(yr, 1.0, 1.0e-6);
    TEST_CHECK(apply(clip, -1.10f, &yl, &yr));
    TEST_NEAR(yl, -1.0, 1.0e-6);
    TEST_NEAR(yr, -1.0, 1.0e-6);
    {
        const float over[] = { 1.5f, 2.0f, 100.0f, 1.0e6f };
        for (i = 0; i < (int)(sizeof(over) / sizeof(over[0])); ++i) {
            TEST_CHECK(apply(clip, over[i], &yl, &yr));
            TEST_NEAR(yl, 1.0, 1.0e-6);
            TEST_NEAR(yr, 1.0, 1.0e-6);
            TEST_CHECK(apply(clip, -over[i], &yl, &yr));
            TEST_NEAR(yl, -1.0, 1.0e-6);
            TEST_NEAR(yr, -1.0, 1.0e-6);
        }
    }

    /* Negative symmetry through the whole curve. */
    {
        const float probes[] = { 0.2f, 0.9f, 0.99f, 1.02f, 1.09f, 3.0f };
        for (i = 0; i < (int)(sizeof(probes) / sizeof(probes[0])); ++i) {
            float pl, pr, nl, nr;
            TEST_CHECK(apply(clip, probes[i], &pl, &pr));
            TEST_CHECK(apply(clip, -probes[i], &nl, &nr));
            TEST_NEAR(nl, -pl, 1.0e-6);
            TEST_NEAR(nr, -pr, 1.0e-6);
        }
    }

    /* Lanes above the knee are shaped independently. */
    {
        float il = 1.0f, ir = -2.0f;
        float ol = 0.0f, orr = 0.0f;
        dp4_io_stereo_in in;
        dp4_io_stereo_out out;

        in.l = &il;
        in.r = &ir;
        out.l = &ol;
        out.r = &orr;
        out.cap = 1;
        TEST_CHECK(dp4_io_softclip_process(clip, &in, &out, 1) == 1);
        TEST_NEAR(ol, knee, 1.0e-5);
        TEST_NEAR(orr, -1.0, 1.0e-6);
    }

    /* reset() is stateless and preserves the threshold. */
    dp4_io_softclip_reset(clip);
    TEST_CHECK(apply(clip, 1.0f, &yl, &yr));
    TEST_NEAR(yl, knee, 1.0e-5);

    dp4_io_softclip_destroy(clip);

    /* Default threshold 0.98: ceiling reaches 1.04. */
    clip = dp4_io_softclip_create(DP4_IO_SOFTCLIP_DEFAULT_THRESHOLD);
    TEST_CHECK(clip != NULL);
    if (clip) {
        TEST_CHECK(apply(clip, 0.5f, &yl, &yr));
        TEST_CHECK(yl == 0.5f && yr == 0.5f);
        TEST_CHECK(apply(clip, 0.98f, &yl, &yr));
        TEST_CHECK(yl == 0.98f && yr == 0.98f);
        TEST_CHECK(apply(clip, 1.0f, &yl, &yr));
        TEST_NEAR(yl, dknee, 1.0e-5);
        TEST_CHECK(apply(clip, 1.04f, &yl, &yr));
        TEST_NEAR(yl, 1.0, 1.0e-6);
        TEST_CHECK(apply(clip, 1.05f, &yl, &yr));
        TEST_NEAR(yl, 1.0, 1.0e-6);
        dp4_io_softclip_reset(clip);
        dp4_io_softclip_destroy(clip);
    }

    /* Invalid thresholds and valid bounds. */
    TEST_CHECK(dp4_io_softclip_create(NAN) == NULL);
    TEST_CHECK(dp4_io_softclip_create(INFINITY) == NULL);
    TEST_CHECK(dp4_io_softclip_create(-INFINITY) == NULL);
    TEST_CHECK(dp4_io_softclip_create(-0.01) == NULL);
    TEST_CHECK(dp4_io_softclip_create(1.0) == NULL);
    TEST_CHECK(dp4_io_softclip_create(0.9991) == NULL);
    clip = dp4_io_softclip_create(0.0);
    TEST_CHECK(clip != NULL);
    if (clip) {
        /* With T = 0 the curve is the plain Pade shaper. */
        TEST_CHECK(apply(clip, 0.0f, &yl, &yr));
        TEST_NEAR(yl, 0.0, 0.0);
        TEST_CHECK(apply(clip, 3.0f, &yl, &yr));
        TEST_NEAR(yl, 1.0, 1.0e-6);
        dp4_io_softclip_destroy(clip);
    }
    clip = dp4_io_softclip_create(DP4_IO_SOFTCLIP_MAX_THRESHOLD);
    TEST_CHECK(clip != NULL);
    if (clip) {
        TEST_CHECK(apply(clip, 0.5f, &yl, &yr));
        TEST_CHECK(yl == 0.5f);
        dp4_io_softclip_destroy(clip);
    }

    /* NULL handling. */
    dp4_io_softclip_destroy(NULL);
    dp4_io_softclip_reset(NULL);

    return dp4_io_test_done("test_softclip");
}
