/* Native performance benchmark for the DP/4 I/O blocks. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "dp4_io/adc.h"
#include "dp4_io/common.h"
#include "dp4_io/dac.h"
#include "dp4_io/deemphasis.h"
#include "dp4_io/input.h"
#include "dp4_io/output.h"
#include "dp4_io/preemphasis.h"
#include "dp4_io/resampler.h"
#include "dp4_io/softclip.h"
#include "dsp_util.h"

typedef enum {
    BENCH_PREEMPHASIS = 0,
    BENCH_SOFTCLIP,
    BENCH_RESAMPLER_DECIM,
    BENCH_RESAMPLER_INTERP,
    BENCH_ADC,
    BENCH_DAC,
    BENCH_DEEMPHASIS,
    BENCH_INPUT_CHAIN,
    BENCH_OUTPUT_CHAIN_DAC,
    BENCH_OUTPUT_CHAIN_NO_DAC,
    BENCH_WHOLE_CHAIN_DAC,
    BENCH_WHOLE_CHAIN_NO_DAC
} bench_id;

typedef struct {
    dp4_io_input *in;
    dp4_io_output *out;
    float *seam_l;
    float *seam_r;
    size_t seam_cap;
} whole_obj;

typedef struct {
    const char *name;
    bench_id id;
    int fs_in;
    int fs_out;
    void *obj;
    void (*reset)(void *);
    size_t (*max_out)(void *, size_t);
    size_t (*process)(void *, const dp4_io_stereo_in *, dp4_io_stereo_out *,
                      size_t);
} bench_dut;

typedef struct {
    const char *dut_name;
    int dut_all;
    bench_id dut;
    size_t block;
    size_t reps;
    size_t warmup;
    int signal_noise;
    double level_db;
    const char *csv_path;
} bench_opts;

/* --- wrappers ----------------------------------------------------------- */
static void pre_reset(void *o) { dp4_io_preemphasis_reset((dp4_io_preemphasis *)o); }
static void clip_reset(void *o) { dp4_io_softclip_reset((dp4_io_softclip *)o); }
static void adc_reset(void *o) { dp4_io_adc_reset((dp4_io_adc *)o); }
static void dac_reset(void *o) { dp4_io_dac_reset((dp4_io_dac *)o); }
static void de_reset(void *o) { dp4_io_deemphasis_reset((dp4_io_deemphasis *)o); }
static void rs_reset(void *o) { dp4_io_resampler_reset((dp4_io_resampler *)o); }
static void input_reset(void *o) { dp4_io_input_reset((dp4_io_input *)o); }
static void output_reset(void *o) { dp4_io_output_reset((dp4_io_output *)o); }

static size_t same_max(void *o, size_t n) { (void)o; return n; }
static size_t rs_max(void *o, size_t n)
{
    return dp4_io_resampler_max_out((dp4_io_resampler *)o, n);
}
static size_t dac_max(void *o, size_t n)
{
    return dp4_io_dac_max_out((dp4_io_dac *)o, n);
}
static size_t input_max(void *o, size_t n)
{
    return dp4_io_input_max_out((dp4_io_input *)o, n);
}
static size_t output_max(void *o, size_t n)
{
    return dp4_io_output_max_out((dp4_io_output *)o, n);
}

static size_t pre_process(void *o, const dp4_io_stereo_in *in,
                          dp4_io_stereo_out *out, size_t n)
{
    return dp4_io_preemphasis_process((dp4_io_preemphasis *)o, in, out, n);
}
static size_t clip_process(void *o, const dp4_io_stereo_in *in,
                           dp4_io_stereo_out *out, size_t n)
{
    return dp4_io_softclip_process((dp4_io_softclip *)o, in, out, n);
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
static size_t de_process(void *o, const dp4_io_stereo_in *in,
                         dp4_io_stereo_out *out, size_t n)
{
    return dp4_io_deemphasis_process((dp4_io_deemphasis *)o, in, out, n);
}
static size_t rs_process(void *o, const dp4_io_stereo_in *in,
                         dp4_io_stereo_out *out, size_t n)
{
    return dp4_io_resampler_process((dp4_io_resampler *)o, in, out, n);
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

static size_t whole_max(void *o, size_t n)
{
    whole_obj *w = (whole_obj *)o;
    return dp4_io_output_max_out(w->out, dp4_io_input_max_out(w->in, n));
}

static size_t whole_process(void *o, const dp4_io_stereo_in *in,
                            dp4_io_stereo_out *out, size_t n)
{
    whole_obj *w = (whole_obj *)o;
    dp4_io_stereo_in seam;
    dp4_io_stereo_out seam_out;
    size_t seam_n;

    seam_out.l = w->seam_l;
    seam_out.r = w->seam_r;
    seam_out.cap = w->seam_cap;
    seam_n = dp4_io_input_process(w->in, in, &seam_out, n);
    seam.l = w->seam_l;
    seam.r = w->seam_r;
    return dp4_io_output_process(w->out, &seam, out, seam_n);
}

static void whole_reset(void *o)
{
    whole_obj *w = (whole_obj *)o;
    dp4_io_input_reset(w->in);
    dp4_io_output_reset(w->out);
}

static const char *bench_name(bench_id id)
{
    switch (id) {
    case BENCH_PREEMPHASIS: return "preemphasis";
    case BENCH_SOFTCLIP: return "softclip";
    case BENCH_RESAMPLER_DECIM: return "resampler-decim";
    case BENCH_RESAMPLER_INTERP: return "resampler-interp";
    case BENCH_ADC: return "adc";
    case BENCH_DAC: return "dac";
    case BENCH_DEEMPHASIS: return "deemphasis";
    case BENCH_INPUT_CHAIN: return "input-chain";
    case BENCH_OUTPUT_CHAIN_DAC: return "output-chain-dac";
    case BENCH_OUTPUT_CHAIN_NO_DAC: return "output-chain-no-dac";
    case BENCH_WHOLE_CHAIN_DAC: return "whole-chain-dac";
    case BENCH_WHOLE_CHAIN_NO_DAC: return "whole-chain-no-dac";
    default: return "?";
    }
}

static int bench_open(bench_dut *d, bench_id id, size_t block)
{
    memset(d, 0, sizeof(*d));
    d->id = id;
    d->name = bench_name(id);

    switch (id) {
    case BENCH_PREEMPHASIS:
        d->fs_in = d->fs_out = 44100;
        d->obj = dp4_io_preemphasis_create();
        d->reset = pre_reset;
        d->max_out = same_max;
        d->process = pre_process;
        break;
    case BENCH_SOFTCLIP:
        d->fs_in = d->fs_out = 44100;
        d->obj = dp4_io_softclip_create(DP4_IO_SOFTCLIP_DEFAULT_THRESHOLD);
        d->reset = clip_reset;
        d->max_out = same_max;
        d->process = clip_process;
        break;
    case BENCH_RESAMPLER_DECIM:
        d->fs_in = 44100;
        d->fs_out = 35700;
        d->obj = dp4_io_resampler_create(DP4_IO_RESAMPLE_DECIM_44100_35700);
        d->reset = rs_reset;
        d->max_out = rs_max;
        d->process = rs_process;
        break;
    case BENCH_RESAMPLER_INTERP:
        d->fs_in = 35700;
        d->fs_out = 44100;
        d->obj = dp4_io_resampler_create(DP4_IO_RESAMPLE_INTERP_35700_44100);
        d->reset = rs_reset;
        d->max_out = rs_max;
        d->process = rs_process;
        break;
    case BENCH_ADC:
        d->fs_in = d->fs_out = 35700;
        d->obj = dp4_io_adc_create();
        d->reset = adc_reset;
        d->max_out = same_max;
        d->process = adc_process;
        break;
    case BENCH_DAC:
        d->fs_in = 35700;
        d->fs_out = 35700;
        d->obj = dp4_io_dac_create();
        d->reset = dac_reset;
        d->max_out = dac_max;
        d->process = dac_process;
        break;
    case BENCH_DEEMPHASIS:
        d->fs_in = d->fs_out = 44100;
        d->obj = dp4_io_deemphasis_create();
        d->reset = de_reset;
        d->max_out = same_max;
        d->process = de_process;
        break;
    case BENCH_INPUT_CHAIN:
        d->fs_in = 44100;
        d->fs_out = 35700;
        d->obj = dp4_io_input_create(DP4_IO_IN_DEFAULT);
        d->reset = input_reset;
        d->max_out = input_max;
        d->process = input_process;
        break;
    case BENCH_OUTPUT_CHAIN_DAC:
        d->fs_in = 35700;
        d->fs_out = 44100;
        d->obj = dp4_io_output_create(DP4_IO_OUT_DEFAULT);
        d->reset = output_reset;
        d->max_out = output_max;
        d->process = output_process;
        break;
    case BENCH_OUTPUT_CHAIN_NO_DAC:
        d->fs_in = 35700;
        d->fs_out = 44100;
        d->obj = dp4_io_output_create(0);
        d->reset = output_reset;
        d->max_out = output_max;
        d->process = output_process;
        break;
    case BENCH_WHOLE_CHAIN_DAC:
    case BENCH_WHOLE_CHAIN_NO_DAC: {
        whole_obj *w = (whole_obj *)calloc(1, sizeof(*w));
        if (!w)
            return -1;
        w->in = dp4_io_input_create(DP4_IO_IN_DEFAULT);
        w->out = dp4_io_output_create(id == BENCH_WHOLE_CHAIN_DAC
                                       ? DP4_IO_OUT_DEFAULT
                                       : 0);
        w->seam_cap = dp4_io_input_max_out(w->in, block);
        w->seam_l = (float *)malloc(sizeof(float) * w->seam_cap);
        w->seam_r = (float *)malloc(sizeof(float) * w->seam_cap);
        if (!w->in || !w->out || !w->seam_l || !w->seam_r) {
            if (w->in)
                dp4_io_input_destroy(w->in);
            if (w->out)
                dp4_io_output_destroy(w->out);
            free(w->seam_l);
            free(w->seam_r);
            free(w);
            return -1;
        }
        d->fs_in = 44100;
        d->fs_out = 44100;
        d->obj = w;
        d->reset = whole_reset;
        d->max_out = whole_max;
        d->process = whole_process;
        break;
    }
    default:
        return -1;
    }

    if (!d->obj)
        return -1;
    return 0;
}

static void bench_close(bench_dut *d)
{
    if (!d || !d->obj)
        return;
    switch (d->id) {
    case BENCH_PREEMPHASIS: dp4_io_preemphasis_destroy(d->obj); break;
    case BENCH_SOFTCLIP: dp4_io_softclip_destroy(d->obj); break;
    case BENCH_RESAMPLER_DECIM:
    case BENCH_RESAMPLER_INTERP:
        dp4_io_resampler_destroy((dp4_io_resampler *)d->obj);
        break;
    case BENCH_ADC: dp4_io_adc_destroy(d->obj); break;
    case BENCH_DAC: dp4_io_dac_destroy(d->obj); break;
    case BENCH_DEEMPHASIS: dp4_io_deemphasis_destroy(d->obj); break;
    case BENCH_INPUT_CHAIN: dp4_io_input_destroy(d->obj); break;
    case BENCH_OUTPUT_CHAIN_DAC:
    case BENCH_OUTPUT_CHAIN_NO_DAC:
        dp4_io_output_destroy((dp4_io_output *)d->obj);
        break;
    case BENCH_WHOLE_CHAIN_DAC:
    case BENCH_WHOLE_CHAIN_NO_DAC: {
        whole_obj *w = (whole_obj *)d->obj;
        dp4_io_input_destroy(w->in);
        dp4_io_output_destroy(w->out);
        free(w->seam_l);
        free(w->seam_r);
        free(w);
        break;
    }
    default:
        break;
    }
    d->obj = NULL;
}

static void fill_signal(float *l, float *r, size_t n, int noise,
                        double amp, int rate)
{
    size_t i;
    if (noise) {
        dp4_io_rng rng;
        dp4_io_rng_seed(&rng, 0x12345678u);
        for (i = 0; i < n; ++i) {
            l[i] = (float)(amp * dp4_io_rng_uniform(&rng));
            r[i] = (float)(amp * dp4_io_rng_uniform(&rng));
        }
    } else {
        double *buf = (double *)malloc(sizeof(double) * n);
        if (!buf) {
            for (i = 0; i < n; ++i)
                l[i] = r[i] = 0.0f;
            return;
        }
        dp4_io_sine_fill_double(buf, n, amp, 1000.0, (double)rate, 0.0);
        for (i = 0; i < n; ++i)
            l[i] = r[i] = (float)buf[i];
        free(buf);
    }
}

static int run_bench(const bench_dut *dut, const bench_opts *opt, FILE *csv,
                     int print_header)
{
    float *in_l = NULL, *in_r = NULL, *out_l = NULL, *out_r = NULL;
    double *times = NULL;
    double amp = pow(10.0, opt->level_db / 20.0);
    size_t cap, i, r;
    size_t sum_out = 0;
    double checksum = 0.0;
    double avg_out, msa_s, ns_per_frame, ns_per_in, ns_per_out;
    double rt_in, rt_out;
    dp4_io_stats stats;
    dp4_io_stereo_in in;
    dp4_io_stereo_out out;
    int rc = 1;

    if (opt->block == 0 || opt->reps == 0)
        return 2;

    in_l = (float *)malloc(sizeof(float) * opt->block);
    in_r = (float *)malloc(sizeof(float) * opt->block);
    cap = dut->max_out(dut->obj, opt->block) + 8;
    out_l = (float *)malloc(sizeof(float) * cap);
    out_r = (float *)malloc(sizeof(float) * cap);
    times = (double *)malloc(sizeof(double) * opt->reps);
    if (!in_l || !in_r || !out_l || !out_r || !times)
        goto done;

    fill_signal(in_l, in_r, opt->block, opt->signal_noise, amp, dut->fs_in);
    in.l = in_l;
    in.r = in_r;
    out.l = out_l;
    out.r = out_r;
    out.cap = cap;

    dut->reset(dut->obj);
    for (i = 0; i < opt->warmup; ++i) {
        size_t got = dut->process(dut->obj, &in, &out, opt->block);
        if (got == 0) {
            fprintf(stderr, "%s: warmup process failed\n", dut->name);
            goto done;
        }
    }

    for (r = 0; r < opt->reps; ++r) {
        uint64_t t0, t1;
        size_t got;
        t0 = dp4_io_timer_ns();
        got = dut->process(dut->obj, &in, &out, opt->block);
        t1 = dp4_io_timer_ns();
        if (got == 0) {
            fprintf(stderr, "%s: process failed in rep %zu\n", dut->name, r);
            goto done;
        }
        times[r] = (double)(t1 - t0);
        sum_out += got;

        /*
         * Consume a few output samples so the call cannot be optimised away.
         * A full checksum loop here adds a long serial dependency chain
         * outside the timed region and perturbs the following measurement.
         */
        if (got) {
            checksum += (double)out_l[0] + (double)out_r[0];
            checksum += (double)out_l[got - 1] + (double)out_r[got - 1];
        }
    }

    stats = dp4_io_stats_compute(times, opt->reps);
    avg_out = (double)sum_out / (double)opt->reps;

    /*
     * Report per-channel rates computed from the best block time.  Dividing
     * by two channels makes these columns directly comparable with mono Speex
     * benchmark figures (ns/in, ns/out, Msa/s, realtime).  Median and p99 are
     * shown alongside so scheduler spread remains visible.
     */
    ns_per_frame = stats.min / avg_out;
    ns_per_in = stats.min / ((double)opt->block * 2.0);
    ns_per_out = stats.min / (avg_out * 2.0);
    msa_s = ((double)opt->block * 2.0) / (stats.min * 1.0e-9) / 1.0e6;
    rt_in = 1.0e9 / (ns_per_in * (double)dut->fs_in);
    rt_out = 1.0e9 / (ns_per_out * (double)dut->fs_out);

    if (print_header) {
        printf("%-20s %9s %9s %9s %9s %10s %10s %10s %10s\n", "dut",
               "in/out", "ns/in", "ns/out", "Msa/s", "realtime", "min ns",
               "median ns", "p99 ns");
    }
    printf("%-20s %4zu/%-4zu %9.2f %9.2f %9.2f %10.1f %10.1f %10.1f %10.1f\n",
           dut->name, opt->block, (size_t)(avg_out + 0.5), ns_per_in,
           ns_per_out, msa_s, rt_in, stats.min, stats.median, stats.p99);

    if (csv) {
        fprintf(csv,
                "%s,%zu,%.3f,%zu,%zu,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,"
                "%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.9g\n",
                dut->name, opt->block, avg_out, opt->reps, opt->warmup,
                stats.min, stats.median, stats.mean, stats.p95, stats.p99,
                stats.max, ns_per_in, ns_per_out, ns_per_frame, msa_s, rt_in,
                rt_out, checksum);
    }

    rc = 0;

done:
    free(in_l);
    free(in_r);
    free(out_l);
    free(out_r);
    free(times);
    return rc;
}

static int parse_bench_id(const char *s, bench_id *id)
{
    int i;
    for (i = 0; i <= (int)BENCH_WHOLE_CHAIN_NO_DAC; ++i) {
        if (strcmp(s, bench_name((bench_id)i)) == 0) {
            *id = (bench_id)i;
            return 0;
        }
    }
    return -1;
}

static int parse_ulong(const char *s, size_t *v)
{
    char *end = NULL;
    unsigned long x;
    if (!s || !*s)
        return -1;
    x = strtoul(s, &end, 0);
    if (!end || *end != '\0')
        return -1;
    *v = (size_t)x;
    return 0;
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

static void usage(const char *argv0)
{
    fprintf(stderr,
            "usage: %s [--dut name|all] [--block 256] [--reps 5000]\n"
            "          [--warmup 100] [--signal noise|sine] [--level-db -20]\n"
            "          [--csv FILE]\n",
            argv0);
}

int main(int argc, char **argv)
{
    bench_opts opt;
    FILE *csv = NULL;
    int i;
    int rc = 0;
    int header_printed = 0;

    memset(&opt, 0, sizeof(opt));
    opt.dut_all = 1;
    opt.dut = BENCH_PREEMPHASIS;
    opt.block = 256;
    opt.reps = 5000;
    opt.warmup = 100;
    opt.signal_noise = 1;
    opt.level_db = -20.0;

    for (i = 1; i < argc; ++i) {
        const char *a = argv[i];
        if (strcmp(a, "--dut") == 0 && i + 1 < argc) {
            const char *v = argv[++i];
            if (strcmp(v, "all") == 0) {
                opt.dut_all = 1;
            } else {
                if (parse_bench_id(v, &opt.dut) != 0) {
                    usage(argv[0]);
                    return 2;
                }
                opt.dut_all = 0;
            }
        } else if (strcmp(a, "--block") == 0 && i + 1 < argc) {
            if (parse_ulong(argv[++i], &opt.block) != 0 || opt.block == 0)
                return 2;
        } else if (strcmp(a, "--reps") == 0 && i + 1 < argc) {
            if (parse_ulong(argv[++i], &opt.reps) != 0 || opt.reps == 0)
                return 2;
        } else if (strcmp(a, "--warmup") == 0 && i + 1 < argc) {
            if (parse_ulong(argv[++i], &opt.warmup) != 0)
                return 2;
        } else if (strcmp(a, "--signal") == 0 && i + 1 < argc) {
            const char *v = argv[++i];
            if (strcmp(v, "noise") == 0)
                opt.signal_noise = 1;
            else if (strcmp(v, "sine") == 0)
                opt.signal_noise = 0;
            else
                return 2;
        } else if (strcmp(a, "--level-db") == 0 && i + 1 < argc) {
            if (parse_double(argv[++i], &opt.level_db) != 0)
                return 2;
        } else if (strcmp(a, "--csv") == 0 && i + 1 < argc) {
            opt.csv_path = argv[++i];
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
                "dut,input_frames,output_frames,reps,warmup,min_ns,median_ns,"
                "mean_ns,p95_ns,p99_ns,max_ns,ns_per_in_channel,"
                "ns_per_out_channel,ns_per_stereo_frame,msamples_per_s,"
                "realtime_ch_in,realtime_ch_out,checksum\n");
    }

    printf("dp4_io_bench: block=%zu reps=%zu warmup=%zu signal=%s level=%.2f "
           "dBFS\n",
           opt.block, opt.reps, opt.warmup,
           opt.signal_noise ? "noise" : "sine", opt.level_db);
    printf("           ns/in, ns/out, Msa/s and realtime are per channel; "
           "block time is per stereo call\n");

    if (opt.dut_all) {
        bench_id id;
        for (id = BENCH_PREEMPHASIS; id <= BENCH_WHOLE_CHAIN_NO_DAC;
             id = (bench_id)(id + 1)) {
            bench_dut d;
            if (bench_open(&d, id, opt.block) != 0) {
                fprintf(stderr, "cannot create DUT %s\n", bench_name(id));
                rc = 1;
                continue;
            }
            if (run_bench(&d, &opt, csv, !header_printed) != 0)
                rc = 1;
            header_printed = 1;
            bench_close(&d);
        }
    } else {
        bench_dut d;
        if (bench_open(&d, opt.dut, opt.block) != 0) {
            fprintf(stderr, "cannot create DUT %s\n", bench_name(opt.dut));
            rc = 1;
        } else {
            if (run_bench(&d, &opt, csv, !header_printed) != 0)
                rc = 1;
            bench_close(&d);
        }
    }

    if (csv)
        fclose(csv);
    return rc;
}
