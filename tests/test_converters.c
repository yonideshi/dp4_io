/* test_converters.c - ADC/DAC numeric calibration checks. */
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "dp4_io/adc.h"
#include "dp4_io/dac.h"
#include "dsp_util.h"
#include "internal/internal_api.h"
#include "test_util.h"

#define CONV_FS 35700.0
#define CONV_N  16384u
#define CONV_K  459u /* coherent ~1 kHz bin at 35.7 kHz */

/* Full-band noise sigma targets (FS units). */
#define ADC_NOISE_SIGMA 2.9839e-5
#define DAC_NOISE_SIGMA 2.1125e-6

static void fill_tone(float *l, float *r, size_t n, long k, double amp)
{
    size_t i;
    for (i = 0; i < n; ++i) {
        float v = (float)(amp * sin(2.0 * M_PI * (double)k * (double)i /
                                   (double)n));
        l[i] = v;
        r[i] = v;
    }
}

static void to_double(const float *f, double *d, size_t n)
{
    size_t i;
    for (i = 0; i < n; ++i)
        d[i] = (double)f[i];
}

static double thd_pct(const double *y, size_t n, long k)
{
    double fund = dp4_io_goertzel_amplitude(y, n, k);
    double sumsq = 0.0;
    long h;

    if (!(fund > 0.0))
        return 0.0;
    for (h = 2; h * k < (long)(n / 2); ++h) {
        double a = dp4_io_goertzel_amplitude(y, n, h * k);
        sumsq += a * a;
    }
    return 100.0 * sqrt(sumsq) / fund;
}

static double thdn_pct(const double *y, size_t n, long k)
{
    double fund = dp4_io_goertzel_amplitude(y, n, k);
    double p_ac = dp4_io_ac_power(y, n);
    double p_fund = fund * fund / 2.0;
    double excess = p_ac - p_fund;

    if (!(p_fund > 0.0))
        return 0.0;
    if (excess < 0.0)
        excess = 0.0;
    return 100.0 * sqrt(excess) / sqrt(p_fund);
}

static double block_rms(const float *y, size_t n)
{
    double sum = 0.0;
    size_t i;
    for (i = 0; i < n; ++i)
        sum += (double)y[i] * (double)y[i];
    return sqrt(sum / (double)n);
}

static double block_ac_rms(const float *y, size_t n)
{
    /* Remove the block mean: the fixed mismatch table has a small
       zero-code offset, so the noise floor must be measured AC-coupled. */
    double mean = 0.0, sum = 0.0;
    size_t i;
    for (i = 0; i < n; ++i)
        mean += (double)y[i];
    mean /= (double)n;
    for (i = 0; i < n; ++i) {
        double d = (double)y[i] - mean;
        sum += d * d;
    }
    return sqrt(sum / (double)n);
}

static void test_adc(void)
{
    dp4_io_adc *adc = dp4_io_adc_create();
    float *xl, *xr, *yl, *yr;
    double *yd;
    dp4_io_stereo_in in;
    dp4_io_stereo_out out;
    size_t n = CONV_N;
    struct { double amp; double lo, hi; const char *tag; } thdn_lv[] = {
        { 0.1,   0.02, 0.09, "-20 dBFS" },
        { 0.01,  0.2,  0.9,  "-40 dBFS" },
        { 0.001, 2.0,  9.0,  "-60 dBFS" },
    };
    size_t i;

    xl = (float *)malloc(sizeof(float) * n);
    xr = (float *)malloc(sizeof(float) * n);
    yl = (float *)malloc(sizeof(float) * n);
    yr = (float *)malloc(sizeof(float) * n);
    yd = (double *)malloc(sizeof(double) * n);
    TEST_CHECK(adc && xl && xr && yl && yr && yd);
    if (!adc || !xl || !xr || !yl || !yr || !yd) {
        free(xl);
        free(xr);
        free(yl);
        free(yr);
        free(yd);
        dp4_io_adc_destroy(adc);
        return;
    }

    in.l = xl;
    in.r = xr;
    out.l = yl;
    out.r = yr;
    out.cap = n;

    /* THD / THD+N at 0 dBFS. */
    dp4_io_adc_reset(adc);
    fill_tone(xl, xr, n, (long)CONV_K, 1.0);
    TEST_CHECK(dp4_io_adc_process(adc, &in, &out, n) == n);
    to_double(yl, yd, n);
    {
        double thd = thd_pct(yd, n, (long)CONV_K);
        double thdn = thdn_pct(yd, n, (long)CONV_K);
        printf("  ADC THD @ 0 dBFS   : %.5f%%\n", thd);
        printf("  ADC THD+N @ 0 dBFS : %.5f%%\n", thdn);
        TEST_CHECK(thd > 0.002 && thd < 0.012);
        TEST_CHECK(thdn > 0.003 && thdn < 0.015);
    }

    /* THD+N vs level: fixed noise floor dominates below full scale. */
    for (i = 0; i < sizeof thdn_lv / sizeof thdn_lv[0]; ++i) {
        double thdn;
        dp4_io_adc_reset(adc);
        fill_tone(xl, xr, n, (long)CONV_K, thdn_lv[i].amp);
        TEST_CHECK(dp4_io_adc_process(adc, &in, &out, n) == n);
        to_double(yl, yd, n);
        thdn = thdn_pct(yd, n, (long)CONV_K);
        printf("  ADC THD+N @ %-8s: %.4f%%\n", thdn_lv[i].tag, thdn);
        TEST_CHECK(thdn > thdn_lv[i].lo && thdn < thdn_lv[i].hi);
    }

    /* Idle noise: full-band sigma, -87 dB in a 20 kHz band. */
    dp4_io_adc_reset(adc);
    memset(xl, 0, sizeof(float) * n);
    memset(xr, 0, sizeof(float) * n);
    TEST_CHECK(dp4_io_adc_process(adc, &in, &out, n) == n);
    {
        double rms = block_rms(yl, n);
        double db = 20.0 * log10(rms / ADC_NOISE_SIGMA);
        printf("  ADC idle noise     : %.6e FS (%+.2f dB vs sigma %.6e)\n",
               rms, db, ADC_NOISE_SIGMA);
        TEST_CHECK(fabs(db) <= 1.5);
    }

    free(xl);
    free(xr);
    free(yl);
    free(yr);
    free(yd);
    dp4_io_adc_destroy(adc);
}

static void test_dac(void)
{
    dp4_io_dac *dac = dp4_io_dac_create();
    float *xl, *xr, *yl, *yr;
    double *yd;
    dp4_io_stereo_in in;
    dp4_io_stereo_out out;
    size_t n = CONV_N;
    size_t i;
    int ch, code;
    int differs = 0;

    xl = (float *)malloc(sizeof(float) * n);
    xr = (float *)malloc(sizeof(float) * n);
    yl = (float *)malloc(sizeof(float) * n);
    yr = (float *)malloc(sizeof(float) * n);
    yd = (double *)malloc(sizeof(double) * n);
    TEST_CHECK(dac && xl && xr && yl && yr && yd);
    if (!dac || !xl || !xr || !yl || !yr || !yd) {
        free(xl);
        free(xr);
        free(yl);
        free(yr);
        free(yd);
        dp4_io_dac_destroy(dac);
        return;
    }

    /* Static transfer: INL/DNL over the full code range, both channels. */
    for (ch = 0; ch < 2; ++ch) {
        double inl = 0.0, dnl = 0.0;
        double prev = dp4_io_dac_code_transfer(dac, ch, -32768);
        for (code = -32768; code <= 32767; ++code) {
            double t = dp4_io_dac_code_transfer(dac, ch, (int16_t)code);
            double e = fabs((t - (double)code / 32768.0) * 32768.0);
            if (e > inl)
                inl = e;
            if (code > -32768) {
                double step = fabs((t - prev) * 32768.0 - 1.0);
                if (step > dnl)
                    dnl = step;
            }
            prev = t;
        }
        printf("  DAC ch%d INL/DNL    : %.3f / %.3f LSB\n", ch, inl, dnl);
        TEST_CHECK(inl <= 1.0);
        TEST_CHECK(dnl <= 1.0);
    }

    /* Channel mismatch must be per-channel. */
    for (code = -32768; code <= 32767 && !differs; ++code) {
        if (dp4_io_dac_code_transfer(dac, 0, (int16_t)code) !=
            dp4_io_dac_code_transfer(dac, 1, (int16_t)code))
            differs = 1;
    }
    TEST_CHECK(differs);

    in.l = xl;
    in.r = xr;
    out.l = yl;
    out.r = yr;
    out.cap = n;

    /* THD / THD+N at 0 dBFS. */
    dp4_io_dac_reset(dac);
    fill_tone(xl, xr, n, (long)CONV_K, 1.0);
    TEST_CHECK(dp4_io_dac_process(dac, &in, &out, n) == n);
    to_double(yl, yd, n);
    {
        double thd = thd_pct(yd, n, (long)CONV_K);
        double thdn = thdn_pct(yd, n, (long)CONV_K);
        printf("  DAC THD @ 0 dBFS   : %.5f%%\n", thd);
        printf("  DAC THD+N @ 0 dBFS : %.5f%%\n", thdn);
        TEST_CHECK(thd > 0.0002 && thd < 0.003);
        TEST_CHECK(thdn > 0.0004 && thdn < 0.01);
    }

    /* THD+N at -60 dBFS is dominated by the 16-bit quantiser. */
    dp4_io_dac_reset(dac);
    fill_tone(xl, xr, n, (long)CONV_K, 0.001);
    TEST_CHECK(dp4_io_dac_process(dac, &in, &out, n) == n);
    to_double(yl, yd, n);
    {
        double thdn = thdn_pct(yd, n, (long)CONV_K);
        printf("  DAC THD+N @ -60 dB : %.4f%%\n", thdn);
        TEST_CHECK(thdn > 0.2 && thdn < 2.0);
    }

    /* Idle noise and per-channel seed independence. */
    dp4_io_dac_reset(dac);
    memset(xl, 0, sizeof(float) * n);
    memset(xr, 0, sizeof(float) * n);
    TEST_CHECK(dp4_io_dac_process(dac, &in, &out, n) == n);
    {
        double rms_l = block_ac_rms(yl, n);
        double rms_r = block_ac_rms(yr, n);
        double db_l = 20.0 * log10(rms_l / DAC_NOISE_SIGMA);
        double db_r = 20.0 * log10(rms_r / DAC_NOISE_SIGMA);
        int stream_diff = 0;
        for (i = 0; i < n; ++i) {
            if (yl[i] != yr[i]) {
                stream_diff = 1;
                break;
            }
        }
        printf("  DAC idle noise L/R : %.6e / %.6e FS "
               "(%+.2f / %+.2f dB vs sigma %.6e)\n",
               rms_l, rms_r, db_l, db_r, DAC_NOISE_SIGMA);
        TEST_CHECK(fabs(db_l) <= 1.5);
        TEST_CHECK(fabs(db_r) <= 1.5);
        TEST_CHECK(stream_diff);
    }

    free(xl);
    free(xr);
    free(yl);
    free(yr);
    free(yd);
    dp4_io_dac_destroy(dac);
}

int main(void)
{
    test_adc();
    test_dac();
    return dp4_io_test_done("test_converters");
}
