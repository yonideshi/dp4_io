/* Frequency-response and ADC/DAC THD measurement tool.
 * The dac measurement covers the model-rate 16-bit DAC quantiser only. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "dp4_io/adc.h"
#include "dp4_io/common.h"
#include "dp4_io/dac.h"
#include "dp4_io/input.h"
#include "dp4_io/output.h"
#include "dsp_util.h"

#define MEAS_BLOCK 1024
#define MAX_POINTS 4096

typedef enum {
    DUT_NONE = -1,
    DUT_INPUT = 0,
    DUT_OUTPUT,
    DUT_CHAIN,
    DUT_ADC,
    DUT_DAC
} dut_id;

typedef struct {
    dp4_io_input *in;
    dp4_io_output *out;
    float *seam_l;
    float *seam_r;
    size_t seam_cap;
} chain_obj;

typedef struct {
    const char *name;
    dut_id id;
    int fs_in;
    int fs_out;
    void *obj;
    size_t (*max_out)(void *, size_t);
    size_t (*process)(void *, const dp4_io_stereo_in *, dp4_io_stereo_out *,
                      size_t);
    void (*reset)(void *);
} sweep_dut;

typedef struct {
    int mode_response;
    int mode_thd;
    int dut_all;
    dut_id dut;
    double fmin;
    double fmax;
    int fmax_set;
    int ppo;
    double level_db;
    double thd_level_db;
    double thd_freq;
    double thd_level_start;
    double thd_level_stop;
    double thd_level_step;
    double duration;
    double settle;
    double thd_duration;
    uint32_t in_mask;
    uint32_t out_mask;
    const char *csv_path;
} sweep_opts;

static size_t input_max(void *o, size_t n)
{
    return dp4_io_input_max_out((dp4_io_input *)o, n);
}
static size_t output_max(void *o, size_t n)
{
    return dp4_io_output_max_out((dp4_io_output *)o, n);
}
static size_t adc_max(void *o, size_t n)
{
    (void)o;
    return n;
}
static size_t dac_max(void *o, size_t n)
{
    return dp4_io_dac_max_out((dp4_io_dac *)o, n);
}
static size_t input_process(void *o, const dp4_io_stereo_in *in,
                            dp4_io_stereo_out *out, size_t n)
{
    return dp4_io_input_process((dp4_io_input *)o, in, out, n);
}
static size_t output_process(void *o, const dp4_io_stereo_in *in,
                             dp4_io_stereo_out *out, size_t n)
{
    return dp4_io_output_process((dp4_io_output *)o, in, out, n);
}
static size_t adc_process(void *o, const dp4_io_stereo_in *in,
                          dp4_io_stereo_out *out, size_t n)
{
    return dp4_io_adc_process((dp4_io_adc *)o, in, out, n);
}
static size_t dac_process(void *o, const dp4_io_stereo_in *in,
                          dp4_io_stereo_out *out, size_t n)
{
    return dp4_io_dac_process((dp4_io_dac *)o, in, out, n);
}
static void input_reset(void *o) { dp4_io_input_reset((dp4_io_input *)o); }
static void output_reset(void *o) { dp4_io_output_reset((dp4_io_output *)o); }
static void adc_reset(void *o) { dp4_io_adc_reset((dp4_io_adc *)o); }
static void dac_reset(void *o) { dp4_io_dac_reset((dp4_io_dac *)o); }

static size_t chain_max(void *o, size_t n)
{
    chain_obj *c = (chain_obj *)o;
    return dp4_io_output_max_out(c->out, dp4_io_input_max_out(c->in, n));
}

static size_t chain_process(void *o, const dp4_io_stereo_in *in,
                            dp4_io_stereo_out *out, size_t n)
{
    chain_obj *c = (chain_obj *)o;
    dp4_io_stereo_in seam;
    dp4_io_stereo_out seam_out;
    size_t seam_n;

    seam_out.l = c->seam_l;
    seam_out.r = c->seam_r;
    seam_out.cap = c->seam_cap;
    seam_n = dp4_io_input_process(c->in, in, &seam_out, n);
    seam.l = c->seam_l;
    seam.r = c->seam_r;
    return dp4_io_output_process(c->out, &seam, out, seam_n);
}

static void chain_reset(void *o)
{
    chain_obj *c = (chain_obj *)o;
    dp4_io_input_reset(c->in);
    dp4_io_output_reset(c->out);
}

static void dut_close(sweep_dut *d)
{
    if (!d || !d->obj)
        return;
    switch (d->id) {
    case DUT_INPUT:
        dp4_io_input_destroy((dp4_io_input *)d->obj);
        break;
    case DUT_OUTPUT:
        dp4_io_output_destroy((dp4_io_output *)d->obj);
        break;
    case DUT_CHAIN: {
        chain_obj *c = (chain_obj *)d->obj;
        dp4_io_input_destroy(c->in);
        dp4_io_output_destroy(c->out);
        free(c->seam_l);
        free(c->seam_r);
        free(c);
        break;
    }
    case DUT_ADC:
        dp4_io_adc_destroy((dp4_io_adc *)d->obj);
        break;
    case DUT_DAC:
        dp4_io_dac_destroy((dp4_io_dac *)d->obj);
        break;
    default:
        break;
    }
    memset(d, 0, sizeof(*d));
}

static int dut_open(sweep_dut *d, dut_id id, const sweep_opts *opt)
{
    memset(d, 0, sizeof(*d));
    d->id = id;
    switch (id) {
    case DUT_INPUT:
        d->name = "input";
        d->fs_in = 44100;
        d->fs_out = 35700;
        d->obj = dp4_io_input_create(opt->in_mask);
        d->max_out = input_max;
        d->process = input_process;
        d->reset = input_reset;
        break;
    case DUT_OUTPUT:
        d->name = "output";
        d->fs_in = 35700;
        d->fs_out = 44100;
        d->obj = dp4_io_output_create(opt->out_mask);
        d->max_out = output_max;
        d->process = output_process;
        d->reset = output_reset;
        break;
    case DUT_CHAIN: {
        chain_obj *c = (chain_obj *)calloc(1, sizeof(*c));
        if (!c)
            return -1;
        c->in = dp4_io_input_create(opt->in_mask);
        c->out = dp4_io_output_create(opt->out_mask);
        c->seam_cap = dp4_io_input_max_out(c->in, MEAS_BLOCK);
        c->seam_l = (float *)malloc(sizeof(float) * c->seam_cap);
        c->seam_r = (float *)malloc(sizeof(float) * c->seam_cap);
        if (!c->in || !c->out || !c->seam_l || !c->seam_r) {
            if (c->in)
                dp4_io_input_destroy(c->in);
            if (c->out)
                dp4_io_output_destroy(c->out);
            free(c->seam_l);
            free(c->seam_r);
            free(c);
            return -1;
        }
        d->name = "chain";
        d->fs_in = 44100;
        d->fs_out = 44100;
        d->obj = c;
        d->max_out = chain_max;
        d->process = chain_process;
        d->reset = chain_reset;
        break;
    }
    case DUT_ADC:
        d->name = "adc";
        d->fs_in = 35700;
        d->fs_out = 35700;
        d->obj = dp4_io_adc_create();
        d->max_out = adc_max;
        d->process = adc_process;
        d->reset = adc_reset;
        break;
    case DUT_DAC:
        d->name = "dac";
        d->fs_in = 35700;
        d->fs_out = 35700;
        d->obj = dp4_io_dac_create();
        d->max_out = dac_max;
        d->process = dac_process;
        d->reset = dac_reset;
        break;
    default:
        return -1;
    }
    if (!d->obj) {
        dut_close(d);
        return -1;
    }
    return 0;
}

static size_t output_length(int fs_out, int m)
{
    if (fs_out == 44100)
        return 21u * (size_t)m;
    return 17u * (size_t)m;
}

static int measure_dut(sweep_dut *dut, double freq, double amp,
                       double duration, double settle, double *samples,
                       size_t want, size_t *got_out)
{
    float *in_l = NULL, *in_r = NULL;
    float *out_l = NULL, *out_r = NULL;
    double *block = NULL;
    size_t cap, collected = 0, in_pos = 0;
    size_t skip_left;
    size_t guard_in;
    int rc = -1;

    cap = dut->max_out(dut->obj, MEAS_BLOCK);
    in_l = (float *)malloc(sizeof(float) * MEAS_BLOCK);
    in_r = (float *)malloc(sizeof(float) * MEAS_BLOCK);
    out_l = (float *)malloc(sizeof(float) * cap);
    out_r = (float *)malloc(sizeof(float) * cap);
    block = (double *)malloc(sizeof(double) * MEAS_BLOCK);
    if (!in_l || !in_r || !out_l || !out_r || !block)
        goto done;

    skip_left = (size_t)llround(settle * (double)dut->fs_out);
    guard_in = (size_t)((settle + duration + 2.0) * (double)dut->fs_in) +
               8u * MEAS_BLOCK;

    dut->reset(dut->obj);

    while (collected < want && in_pos < guard_in) {
        size_t count = MEAS_BLOCK;
        double phase;
        size_t i, got;
        dp4_io_stereo_in in;
        dp4_io_stereo_out out;

        if (count > guard_in - in_pos)
            count = guard_in - in_pos;
        phase = 2.0 * M_PI * freq * (double)in_pos / (double)dut->fs_in;
        phase = fmod(phase, 2.0 * M_PI);
        dp4_io_sine_fill_double(block, count, amp, freq, (double)dut->fs_in,
                             phase);
        for (i = 0; i < count; ++i) {
            in_l[i] = (float)block[i];
            in_r[i] = (float)block[i];
        }

        in.l = in_l;
        in.r = in_r;
        out.l = out_l;
        out.r = out_r;
        out.cap = cap;
        got = dut->process(dut->obj, &in, &out, count);
        if (got == 0 && count != 0)
            goto done;

        for (i = 0; i < got && collected < want; ++i) {
            if (skip_left > 0) {
                skip_left--;
                continue;
            }
            samples[collected++] = (double)out_l[i];
        }
        in_pos += count;
    }

    if (collected != want)
        goto done;
    *got_out = collected;
    rc = 0;

done:
    free(in_l);
    free(in_r);
    free(out_l);
    free(out_r);
    free(block);
    return rc;
}

static void thd_metrics(const double *samples, size_t n, long k,
                        double *thd_pct, double *thd_db,
                        double *thdn_pct, double *thdn_db,
                        long *harmonics_used, double *fund_amp)
{
    double a1 = dp4_io_goertzel_amplitude(samples, n, k);
    double sum2 = 0.0;
    long h;
    long used = 0;

    for (h = 2; h * k < (long)(n / 2); ++h) {
        double a = dp4_io_goertzel_amplitude(samples, n, h * k);
        sum2 += a * a;
        used = h;
    }

    if (a1 > 0.0) {
        double thd = sqrt(sum2) / a1;
        double p_ac = dp4_io_ac_power(samples, n);
        double p_fund = a1 * a1 * 0.5;
        double thdn = sqrt(fmax(p_ac - p_fund, 0.0)) / sqrt(p_fund);
        *thd_pct = 100.0 * thd;
        *thd_db = 20.0 * log10(fmax(thd, 1.0e-30));
        *thdn_pct = 100.0 * thdn;
        *thdn_db = 20.0 * log10(fmax(thdn, 1.0e-30));
    } else {
        *thd_pct = 0.0;
        *thd_db = -300.0;
        *thdn_pct = 0.0;
        *thdn_db = -300.0;
    }
    *harmonics_used = used;
    *fund_amp = a1;
}

static void csv_response(FILE *csv, const char *dut, double freq,
                         double level_db, double gain_db)
{
    if (!csv)
        return;
    fprintf(csv, "%s,response,%.6f,%.2f,%.6f,,,,,\n", dut, freq, level_db,
            gain_db);
}

static void csv_thd(FILE *csv, const char *dut, const char *mode, double freq,
                    double level_db, double gain_db, double thd_pct,
                    double thd_db, double thdn_pct, double thdn_db,
                    long harmonics)
{
    if (!csv)
        return;
    fprintf(csv,
            "%s,%s,%.6f,%.2f,%.6f,%.8f,%.6f,%.8f,%.6f,%ld\n",
            dut, mode, freq, level_db, gain_db, thd_pct, thd_db, thdn_pct,
            thdn_db, harmonics);
}

static double find_gain_at(const double *freqs, const double *gains,
                           size_t count, double target)
{
    double best = 0.0;
    double best_d = 1.0e300;
    size_t i;
    int found = 0;

    for (i = 0; i < count; ++i) {
        double d = fabs(freqs[i] - target);
        if (d < best_d) {
            best_d = d;
            best = gains[i];
            found = 1;
        }
    }
    return found ? best : 0.0;
}

static int run_response(const sweep_dut *dut, const sweep_opts *opt,
                        FILE *csv)
{
    int m = dp4_io_measure_m(opt->duration);
    double df = dp4_io_measure_df(m);
    double top_freq = opt->fmax_set ? opt->fmax : 20000.0;
    double limit = dp4_io_measure_limit(dut->fs_in, dut->fs_out);
    double fmin = opt->fmin;
    double amps = pow(10.0, opt->level_db / 20.0);
    double *freqs = NULL;
    double *gains = NULL;
    double *samples = NULL;
    size_t count, i;
    size_t n_out = output_length(dut->fs_out, m);
    int rc = 1;
    double band_min = 0.0, band_max = 0.0, ref_gain = 0.0;
    int have_minmax = 0;
    static const double summary_freqs[] = {
        20.0, 100.0, 1000.0, 10000.0, 17000.0, 20000.0
    };

    if (top_freq > limit)
        top_freq = limit;
    freqs = (double *)malloc(sizeof(double) * MAX_POINTS);
    gains = (double *)malloc(sizeof(double) * MAX_POINTS);
    samples = (double *)malloc(sizeof(double) * n_out);
    if (!freqs || !gains || !samples)
        goto done;

    count = dp4_io_logspace_snapped(fmin, top_freq, opt->ppo, df, freqs,
                                 MAX_POINTS);
    if (count == 0) {
        fprintf(stderr, "%s: no response frequencies in range\n", dut->name);
        goto done;
    }

    printf("\nResponse: %s  (%d Hz -> %d Hz), %zu points\n", dut->name,
           dut->fs_in, dut->fs_out, count);
    printf("  %10s  %10s\n", "freq Hz", "gain dB");

    for (i = 0; i < count; ++i) {
        long k = dp4_io_measure_k(freqs[i], df);
        double aout, gain;
        size_t got = 0;

        if (measure_dut((sweep_dut *)dut, freqs[i], amps, opt->duration,
                        opt->settle, samples, n_out, &got) != 0) {
            fprintf(stderr, "%s: measurement failed at %.3f Hz\n", dut->name,
                    freqs[i]);
            goto done;
        }
        aout = dp4_io_goertzel_amplitude(samples, n_out, k);
        gain = 20.0 * log10(fmax(aout, 1.0e-30) / amps);
        gains[i] = gain;
        printf("  %10.3f  %10.4f\n", freqs[i], gain);
        csv_response(csv, dut->name, freqs[i], opt->level_db, gain);

        if (!have_minmax) {
            band_min = band_max = gain;
            ref_gain = gain;
            have_minmax = 1;
        } else {
            if (gain < band_min)
                band_min = gain;
            if (gain > band_max)
                band_max = gain;
        }
    }

    printf("Summary %s:\n", dut->name);
    for (i = 0; i < sizeof(summary_freqs) / sizeof(summary_freqs[0]); ++i) {
        if (summary_freqs[i] <= freqs[count - 1] + 0.5 * df)
            printf("  gain @ %7.0f Hz: %8.4f dB\n", summary_freqs[i],
                   find_gain_at(freqs, gains, count, summary_freqs[i]));
    }
    printf("  passband gain: min %.4f dB, max %.4f dB\n", band_min, band_max);
    {
        size_t idx;
        int found = 0;
        for (idx = 1; idx < count; ++idx) {
            if (gains[idx] <= ref_gain - 3.0) {
                printf("  -3 dB point:   %.3f Hz\n", freqs[idx]);
                found = 1;
                break;
            }
        }
        if (!found)
            printf("  -3 dB point:   not found in swept band\n");
    }

    rc = 0;

done:
    free(freqs);
    free(gains);
    free(samples);
    return rc;
}

static int run_thd_frequency(const sweep_dut *dut, const sweep_opts *opt,
                             FILE *csv, double *best_thd,
                             double *best_thd_freq, double *thd_1k)
{
    int m = dp4_io_measure_m(opt->thd_duration);
    double df = dp4_io_measure_df(m);
    double top_freq = opt->fmax_set ? opt->fmax : 17000.0;
    double limit = dp4_io_measure_limit(dut->fs_in, dut->fs_out);
    double amps = pow(10.0, opt->thd_level_db / 20.0);
    double *freqs = NULL;
    double *samples = NULL;
    size_t count, i;
    size_t n_out = output_length(dut->fs_out, m);
    int rc = 1;

    if (top_freq > limit)
        top_freq = limit;
    freqs = (double *)malloc(sizeof(double) * MAX_POINTS);
    samples = (double *)malloc(sizeof(double) * n_out);
    if (!freqs || !samples)
        goto done;

    count = dp4_io_logspace_snapped(opt->fmin, top_freq, opt->ppo, df, freqs,
                                 MAX_POINTS);
    if (count == 0) {
        fprintf(stderr, "%s: no THD frequencies in range\n", dut->name);
        goto done;
    }

    printf("\nTHD vs frequency: %s at %.2f dBFS, %zu points\n", dut->name,
           opt->thd_level_db, count);
    printf("  %10s  %10s  %10s  %10s  %6s\n", "freq Hz", "THD %", "THD dB",
           "THD+N %", "harm");

    *best_thd = -1.0;
    *best_thd_freq = 0.0;
    *thd_1k = -1.0;
    {
        double dmin = 1.0e300;

        for (i = 0; i < count; ++i) {
            long k = dp4_io_measure_k(freqs[i], df);
            double thd_pct, thd_db, thdn_pct, thdn_db, fund;
            double gain;
            long harm;
            size_t got = 0;

            if (measure_dut((sweep_dut *)dut, freqs[i], amps,
                            opt->thd_duration, opt->settle, samples, n_out,
                            &got) != 0) {
                fprintf(stderr, "%s: THD measurement failed at %.3f Hz\n",
                        dut->name, freqs[i]);
                goto done;
            }
            thd_metrics(samples, n_out, k, &thd_pct, &thd_db, &thdn_pct,
                        &thdn_db, &harm, &fund);
            gain = 20.0 * log10(fmax(fund, 1.0e-30) / amps);
            printf("  %10.3f  %10.6f  %10.3f  %10.6f  %6ld\n", freqs[i],
                   thd_pct, thd_db, thdn_pct, harm);
            csv_thd(csv, dut->name, "thd_freq", freqs[i], opt->thd_level_db,
                    gain, thd_pct, thd_db, thdn_pct, thdn_db, harm);
            if (thd_pct > *best_thd) {
                *best_thd = thd_pct;
                *best_thd_freq = freqs[i];
            }
            {
                double d = fabs(freqs[i] - 1000.0);
                if (d < dmin) {
                    dmin = d;
                    *thd_1k = thd_pct;
                }
            }
        }
    }
    rc = 0;

done:
    free(freqs);
    free(samples);
    return rc;
}

static int run_thd_level(const sweep_dut *dut, const sweep_opts *opt,
                         FILE *csv)
{
    int m = dp4_io_measure_m(opt->thd_duration);
    double df = dp4_io_measure_df(m);
    double limit = dp4_io_measure_limit(dut->fs_in, dut->fs_out);
    double freq = dp4_io_measure_snap(opt->thd_freq, df);
    long k;
    double *samples = NULL;
    size_t n_out = output_length(dut->fs_out, m);
    double level;
    int rc = 1;

    if (freq > limit)
        freq = dp4_io_measure_snap(limit, df);
    k = dp4_io_measure_k(freq, df);
    freq = (double)k * df;

    samples = (double *)malloc(sizeof(double) * n_out);
    if (!samples)
        goto done;

    printf("\nTHD vs level: %s at %.3f Hz\n", dut->name, freq);
    printf("  %10s  %10s  %10s  %10s  %6s\n", "level dBFS", "THD %", "THD dB",
           "THD+N %", "harm");

    for (level = opt->thd_level_start;
         level <= opt->thd_level_stop + 0.5 * opt->thd_level_step;
         level += opt->thd_level_step) {
        double amps = pow(10.0, level / 20.0);
        double thd_pct, thd_db, thdn_pct, thdn_db, fund, gain;
        long harm;
        size_t got = 0;

        if (measure_dut((sweep_dut *)dut, freq, amps, opt->thd_duration,
                        opt->settle, samples, n_out, &got) != 0) {
            fprintf(stderr, "%s: level measurement failed at %.2f dBFS\n",
                    dut->name, level);
            goto done;
        }
        thd_metrics(samples, n_out, k, &thd_pct, &thd_db, &thdn_pct,
                    &thdn_db, &harm, &fund);
        gain = 20.0 * log10(fmax(fund, 1.0e-30) / amps);
        printf("  %10.2f  %10.6f  %10.3f  %10.6f  %6ld\n", level, thd_pct,
               thd_db, thdn_pct, harm);
        csv_thd(csv, dut->name, "thd_level", freq, level, gain, thd_pct,
                thd_db, thdn_pct, thdn_db, harm);
    }

    rc = 0;

done:
    free(samples);
    return rc;
}

static const char *dut_name(dut_id id)
{
    switch (id) {
    case DUT_INPUT: return "input";
    case DUT_OUTPUT: return "output";
    case DUT_CHAIN: return "chain";
    case DUT_ADC: return "adc";
    case DUT_DAC: return "dac";
    default: return "?";
    }
}

static int parse_dut(const char *s, dut_id *id)
{
    if (strcmp(s, "input") == 0)
        *id = DUT_INPUT;
    else if (strcmp(s, "output") == 0)
        *id = DUT_OUTPUT;
    else if (strcmp(s, "chain") == 0)
        *id = DUT_CHAIN;
    else if (strcmp(s, "adc") == 0)
        *id = DUT_ADC;
    else if (strcmp(s, "dac") == 0)
        *id = DUT_DAC;
    else
        return -1;
    return 0;
}

static void usage(const char *argv0)
{
    fprintf(stderr,
            "usage: %s [response|thd|all]\n"
            "  [--dut input|output|chain|adc|dac|all]\n"
            "  [--fmin 20] [--fmax 20000] [--ppo 12]\n"
            "  [--level-db -20] [--thd-level-db -1] [--thd-freq 1000]\n"
            "  [--thd-level-start -60] [--thd-level-stop 0]\n"
            "  [--thd-level-step 3]\n"
            "  [--duration 0.5] [--settle 0.25] [--thd-duration 1.0]\n"
            "  [--in-mask N] [--out-mask N] [--csv FILE]\n",
            argv0);
}

static int parse_double(const char *s, double *v)
{
    char *end = NULL;
    double d;
    if (!s || !*s)
        return -1;
    d = strtod(s, &end);
    if (!end || *end != '\0' || !isfinite(d))
        return -1;
    *v = d;
    return 0;
}

static int parse_long(const char *s, long *v)
{
    char *end = NULL;
    long l;
    if (!s || !*s)
        return -1;
    l = strtol(s, &end, 0);
    if (!end || *end != '\0')
        return -1;
    *v = l;
    return 0;
}

static int parse_u32(const char *s, uint32_t *v)
{
    long l;
    if (parse_long(s, &l) != 0 || l < 0 || l > 0xffffffffL)
        return -1;
    *v = (uint32_t)l;
    return 0;
}

int main(int argc, char **argv)
{
    sweep_opts opt;
    FILE *csv = NULL;
    int argi = 1;
    int rc = 0;
    static const dut_id response_duts[] = {
        DUT_INPUT, DUT_OUTPUT, DUT_CHAIN
    };
    static const dut_id thd_duts[] = { DUT_ADC, DUT_DAC };
    size_t i;

    memset(&opt, 0, sizeof(opt));
    opt.mode_response = 0;
    opt.mode_thd = 0;
    opt.dut_all = 1;
    opt.dut = DUT_NONE;
    opt.fmin = 20.0;
    opt.fmax = 20000.0;
    opt.ppo = 12;
    opt.level_db = -20.0;
    opt.thd_level_db = -1.0;
    opt.thd_freq = 1000.0;
    opt.thd_level_start = -60.0;
    opt.thd_level_stop = 0.0;
    opt.thd_level_step = 3.0;
    opt.duration = 0.5;
    opt.settle = 0.25;
    opt.thd_duration = 1.0;
    opt.in_mask = DP4_IO_IN_DEFAULT;
    opt.out_mask = DP4_IO_OUT_DEFAULT;

    if (argi < argc && argv[argi][0] != '-') {
        if (strcmp(argv[argi], "response") == 0)
            opt.mode_response = 1;
        else if (strcmp(argv[argi], "thd") == 0)
            opt.mode_thd = 1;
        else if (strcmp(argv[argi], "all") == 0) {
            opt.mode_response = 1;
            opt.mode_thd = 1;
        } else {
            usage(argv[0]);
            return 2;
        }
        argi++;
    } else {
        opt.mode_response = 1;
        opt.mode_thd = 1;
    }

    for (; argi < argc; ++argi) {
        const char *a = argv[argi];
        if (strcmp(a, "--dut") == 0 && argi + 1 < argc) {
            const char *v = argv[++argi];
            if (strcmp(v, "all") == 0) {
                opt.dut_all = 1;
                opt.dut = DUT_NONE;
            } else {
                if (parse_dut(v, &opt.dut) != 0) {
                    usage(argv[0]);
                    return 2;
                }
                opt.dut_all = 0;
            }
        } else if (strcmp(a, "--fmin") == 0 && argi + 1 < argc) {
            if (parse_double(argv[++argi], &opt.fmin) != 0)
                return 2;
        } else if (strcmp(a, "--fmax") == 0 && argi + 1 < argc) {
            if (parse_double(argv[++argi], &opt.fmax) != 0)
                return 2;
            opt.fmax_set = 1;
        } else if (strcmp(a, "--ppo") == 0 && argi + 1 < argc) {
            long l;
            if (parse_long(argv[++argi], &l) != 0 || l < 1 || l > 1000)
                return 2;
            opt.ppo = (int)l;
        } else if (strcmp(a, "--level-db") == 0 && argi + 1 < argc) {
            if (parse_double(argv[++argi], &opt.level_db) != 0)
                return 2;
        } else if (strcmp(a, "--thd-level-db") == 0 && argi + 1 < argc) {
            if (parse_double(argv[++argi], &opt.thd_level_db) != 0)
                return 2;
        } else if (strcmp(a, "--thd-freq") == 0 && argi + 1 < argc) {
            if (parse_double(argv[++argi], &opt.thd_freq) != 0)
                return 2;
        } else if (strcmp(a, "--thd-level-start") == 0 && argi + 1 < argc) {
            if (parse_double(argv[++argi], &opt.thd_level_start) != 0)
                return 2;
        } else if (strcmp(a, "--thd-level-stop") == 0 && argi + 1 < argc) {
            if (parse_double(argv[++argi], &opt.thd_level_stop) != 0)
                return 2;
        } else if (strcmp(a, "--thd-level-step") == 0 && argi + 1 < argc) {
            if (parse_double(argv[++argi], &opt.thd_level_step) != 0)
                return 2;
            if (!(opt.thd_level_step > 0.0))
                return 2;
        } else if (strcmp(a, "--duration") == 0 && argi + 1 < argc) {
            if (parse_double(argv[++argi], &opt.duration) != 0 ||
                !(opt.duration > 0.0))
                return 2;
        } else if (strcmp(a, "--settle") == 0 && argi + 1 < argc) {
            if (parse_double(argv[++argi], &opt.settle) != 0 ||
                opt.settle < 0.0)
                return 2;
        } else if (strcmp(a, "--thd-duration") == 0 && argi + 1 < argc) {
            if (parse_double(argv[++argi], &opt.thd_duration) != 0 ||
                !(opt.thd_duration > 0.0))
                return 2;
        } else if (strcmp(a, "--in-mask") == 0 && argi + 1 < argc) {
            if (parse_u32(argv[++argi], &opt.in_mask) != 0)
                return 2;
        } else if (strcmp(a, "--out-mask") == 0 && argi + 1 < argc) {
            if (parse_u32(argv[++argi], &opt.out_mask) != 0)
                return 2;
        } else if (strcmp(a, "--csv") == 0 && argi + 1 < argc) {
            opt.csv_path = argv[++argi];
        } else {
            usage(argv[0]);
            return 2;
        }
    }

    if (opt.csv_path) {
        csv = fopen(opt.csv_path, "w");
        if (!csv) {
            fprintf(stderr, "cannot open CSV file %s\n", opt.csv_path);
            return 1;
        }
        fprintf(csv,
                "dut,mode,frequency_hz,level_dbfs,gain_db,thd_pct,thd_db,"
                "thd_n_pct,thd_n_db,harmonics\n");
    }

    if (opt.mode_response) {
        if (!opt.dut_all) {
            if (opt.dut == DUT_ADC || opt.dut == DUT_DAC) {
                fprintf(stderr, "%s is not a response DUT\n",
                        dut_name(opt.dut));
                rc = 2;
                goto done;
            }
            {
                sweep_dut d;
                if (dut_open(&d, opt.dut, &opt) != 0) {
                    fprintf(stderr, "cannot create DUT %s\n",
                            dut_name(opt.dut));
                    rc = 1;
                    goto done;
                }
                if (run_response(&d, &opt, csv) != 0)
                    rc = 1;
                dut_close(&d);
            }
        } else {
            for (i = 0; i < sizeof(response_duts) / sizeof(response_duts[0]);
                 ++i) {
                sweep_dut d;
                if (dut_open(&d, response_duts[i], &opt) != 0) {
                    fprintf(stderr, "cannot create DUT %s\n",
                            dut_name(response_duts[i]));
                    rc = 1;
                    continue;
                }
                if (run_response(&d, &opt, csv) != 0)
                    rc = 1;
                dut_close(&d);
            }
        }
    }

    if (opt.mode_thd) {
        if (!opt.dut_all) {
            if (opt.dut != DUT_ADC && opt.dut != DUT_DAC) {
                fprintf(stderr, "%s is not a THD DUT\n", dut_name(opt.dut));
                rc = 2;
                goto done;
            }
            {
                sweep_dut d;
                double best = 0.0, best_f = 0.0, thd_1k = 0.0;
                if (dut_open(&d, opt.dut, &opt) != 0) {
                    fprintf(stderr, "cannot create DUT %s\n",
                            dut_name(opt.dut));
                    rc = 1;
                    goto done;
                }
                if (run_thd_frequency(&d, &opt, csv, &best, &best_f,
                                      &thd_1k) != 0)
                    rc = 1;
                if (run_thd_level(&d, &opt, csv) != 0)
                    rc = 1;
                if (rc == 0) {
                    printf("\nTHD summary %s: max THD %.6f %% at %.3f Hz; "
                           "THD near 1k %.6f %%\n",
                           d.name, best, best_f, thd_1k);
                }
                dut_close(&d);
            }
        } else {
            for (i = 0; i < sizeof(thd_duts) / sizeof(thd_duts[0]); ++i) {
                sweep_dut d;
                double best = 0.0, best_f = 0.0, thd_1k = 0.0;
                if (dut_open(&d, thd_duts[i], &opt) != 0) {
                    fprintf(stderr, "cannot create DUT %s\n",
                            dut_name(thd_duts[i]));
                    rc = 1;
                    continue;
                }
                if (run_thd_frequency(&d, &opt, csv, &best, &best_f,
                                      &thd_1k) != 0)
                    rc = 1;
                if (run_thd_level(&d, &opt, csv) != 0)
                    rc = 1;
                if (rc == 0) {
                    printf("\nTHD summary %s: max THD %.6f %% at %.3f Hz; "
                           "THD near 1k %.6f %%\n",
                           d.name, best, best_f, thd_1k);
                }
                dut_close(&d);
            }
        }
    }

done:
    if (csv)
        fclose(csv);
    return rc;
}
