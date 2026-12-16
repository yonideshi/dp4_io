/* test_measure.c - Goertzel, THD and measurement-grid helpers. */
#include <math.h>
#include <stdlib.h>

#include "dsp_util.h"
#include "test_util.h"

#define N 2100
#define K 7

int main(void)
{
    double *x = (double *)malloc(sizeof(double) * N);
    double *thd = (double *)malloc(sizeof(double) * N);
    double fs = 44100.0;
    double f0 = K * fs / N;
    double a1, a2, a3, thd_fund;
    size_t i;
    double pts[64];
    size_t count;
    int m;
    double df;

    TEST_CHECK(x && thd);
    if (!x || !thd)
        return dp4_io_test_done("test_measure");

    dp4_io_sine_fill_double(x, N, 0.5, f0, fs, 0.0);
    a1 = dp4_io_goertzel_amplitude(x, N, K);
    TEST_NEAR(a1, 0.5, 1.0e-3);

    /* Known 2nd/3rd harmonics on exact bins. */
    for (i = 0; i < N; ++i) {
        double w1 = 2.0 * M_PI * (double)K * (double)i / (double)N;
        double w2 = 2.0 * M_PI * (double)(2 * K) * (double)i / (double)N;
        double w3 = 2.0 * M_PI * (double)(3 * K) * (double)i / (double)N;
        thd[i] = 0.5 * sin(w1) + 0.010 * sin(w2) + 0.003 * sin(w3);
    }
    thd_fund = dp4_io_goertzel_amplitude(thd, N, K);
    a2 = dp4_io_goertzel_amplitude(thd, N, 2 * K);
    a3 = dp4_io_goertzel_amplitude(thd, N, 3 * K);
    TEST_NEAR(thd_fund, 0.5, 1.0e-3);
    TEST_NEAR(a2, 0.010, 1.0e-3);
    TEST_NEAR(a3, 0.003, 1.0e-3);
    TEST_NEAR(sqrt(a2 * a2 + a3 * a3) / thd_fund,
              sqrt(0.010 * 0.010 + 0.003 * 0.003) / 0.5, 1.0e-4);

    /* Common 21:17 grid snapping. */
    m = dp4_io_measure_m(0.5);
    TEST_CHECK(m == 1050);
    df = dp4_io_measure_df(m);
    TEST_NEAR(df, 2.0, 1.0e-12);
    TEST_NEAR(dp4_io_measure_snap(997.0, df), 998.0, 1.0e-12);
    TEST_NEAR(dp4_io_measure_snap(1000.0, df), 1000.0, 1.0e-12);
    TEST_NEAR(dp4_io_measure_snap(0.1, df), 2.0, 1.0e-12);
    TEST_CHECK(dp4_io_measure_k(997.0, df) == 499);

    /* Log-spaced frequencies snap to real bins and stay in range. */
    count = dp4_io_logspace_snapped(100.0, 1000.0, 1, df, pts,
                                 sizeof(pts) / sizeof(pts[0]));
    TEST_CHECK(count == 4);
    if (count == 4) {
        TEST_NEAR(pts[0], 100.0, 1.0e-12);
        TEST_NEAR(pts[1], 200.0, 1.0e-12);
        TEST_NEAR(pts[2], 400.0, 1.0e-12);
        TEST_NEAR(pts[3], 800.0, 1.0e-12);
        for (i = 0; i < count; ++i) {
            double q = pts[i] / df;
            TEST_CHECK(fabs(q - round(q)) < 1.0e-9);
            TEST_CHECK(pts[i] >= 1.0);
            TEST_CHECK(pts[i] <= 1000.0);
        }
    }

    free(x);
    free(thd);
    return dp4_io_test_done("test_measure");
}
