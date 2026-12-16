/* Stereo WAV file demo using libsndfile. */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "dp4_io/common.h"
#include "dp4_io/input.h"
#include "dp4_io/output.h"
#include "wav.h"

#define BLOCK 4096

static void usage(const char *argv0)
{
    fprintf(stderr,
            "usage: %s [--in-mask N] [--out-mask N] [--bits 16|24|32]\n"
            "          input.wav output.wav\n",
            argv0);
}

static int parse_u32(const char *s, uint32_t *out)
{
    char *end = NULL;
    unsigned long v;

    errno = 0;
    v = strtoul(s, &end, 0);
    if (errno || !end || *end != '\0' || v > 0xffffffffUL)
        return -1;
    *out = (uint32_t)v;
    return 0;
}

int main(int argc, char **argv)
{
    uint32_t in_mask = DP4_IO_IN_DEFAULT;
    uint32_t out_mask = DP4_IO_OUT_DEFAULT;
    int bits = 32;
    int is_float = 1;
    int positional = 0;
    const char *in_path = NULL;
    const char *out_path = NULL;
    wav_reader reader;
    wav_writer writer;
    const char *err = NULL;
    dp4_io_input *inp = NULL;
    dp4_io_output *outp = NULL;
    double *read_ch[2] = { NULL, NULL };
    float *l = NULL;
    float *r = NULL;
    float *seam_l = NULL;
    float *seam_r = NULL;
    float *out_l = NULL;
    float *out_r = NULL;
    double *write_ch[2] = { NULL, NULL };
    size_t in_frames = 0;
    size_t out_frames = 0;
    size_t guard = 0;
    int rc = 1;
    int i;

    for (i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--in-mask") == 0 && i + 1 < argc) {
            if (parse_u32(argv[++i], &in_mask) != 0) {
                usage(argv[0]);
                return 2;
            }
        } else if (strcmp(argv[i], "--out-mask") == 0 && i + 1 < argc) {
            if (parse_u32(argv[++i], &out_mask) != 0) {
                usage(argv[0]);
                return 2;
            }
        } else if (strcmp(argv[i], "--bits") == 0 && i + 1 < argc) {
            bits = atoi(argv[++i]);
            if (bits != 16 && bits != 24 && bits != 32) {
                usage(argv[0]);
                return 2;
            }
            is_float = (bits == 32);
        } else if (argv[i][0] == '-') {
            usage(argv[0]);
            return 2;
        } else if (positional == 0) {
            in_path = argv[i];
            positional++;
        } else if (positional == 1) {
            out_path = argv[i];
            positional++;
        } else {
            usage(argv[0]);
            return 2;
        }
    }
    if (positional != 2) {
        usage(argv[0]);
        return 2;
    }

    if (wav_open_read(&reader, in_path, &err) != 0) {
        fprintf(stderr, "cannot open %s: %s\n", in_path,
                err ? err : "unknown error");
        return 1;
    }
    if (reader.sample_rate != DP4_IO_HOST_RATE) {
        fprintf(stderr, "input must be %d Hz, got %d Hz\n", DP4_IO_HOST_RATE,
                reader.sample_rate);
        wav_close_read(&reader);
        return 1;
    }
    if (reader.channels != 1 && reader.channels != 2) {
        fprintf(stderr, "input must be mono or stereo\n");
        wav_close_read(&reader);
        return 1;
    }

    inp = dp4_io_input_create(in_mask);
    outp = dp4_io_output_create(out_mask);
    if (!inp || !outp) {
        fprintf(stderr, "cannot create DP/4 chain (invalid mask?)\n");
        goto done;
    }

    for (i = 0; i < 2; ++i) {
        read_ch[i] = (double *)malloc(sizeof(double) * BLOCK);
        write_ch[i] = (double *)malloc(sizeof(double) * BLOCK);
        if (!read_ch[i] || !write_ch[i]) {
            fprintf(stderr, "out of memory\n");
            goto done;
        }
    }
    l = (float *)malloc(sizeof(float) * BLOCK);
    r = (float *)malloc(sizeof(float) * BLOCK);
    seam_l = (float *)malloc(sizeof(float) * dp4_io_input_max_out(inp, BLOCK));
    seam_r = (float *)malloc(sizeof(float) * dp4_io_input_max_out(inp, BLOCK));
    out_l = (float *)malloc(sizeof(float) * dp4_io_output_max_out(
                                                outp, dp4_io_input_max_out(
                                                          inp, BLOCK)));
    out_r = (float *)malloc(sizeof(float) * dp4_io_output_max_out(
                                                outp, dp4_io_input_max_out(
                                                          inp, BLOCK)));
    if (!l || !r || !seam_l || !seam_r || !out_l || !out_r) {
        fprintf(stderr, "out of memory\n");
        goto done;
    }

    if (wav_open_write(&writer, out_path, reader.channels, DP4_IO_HOST_RATE, bits,
                       is_float) != 0) {
        fprintf(stderr, "cannot open %s for writing\n", out_path);
        goto done;
    }

    for (;;) {
        size_t got = wav_read(&reader, read_ch, BLOCK);
        size_t seam_n, out_n, j;
        dp4_io_stereo_in si;
        dp4_io_stereo_out so;

        if (got == 0)
            break;
        for (j = 0; j < got; ++j) {
            l[j] = (float)read_ch[0][j];
            r[j] = (reader.channels == 2) ? (float)read_ch[1][j] : l[j];
        }
        si.l = l;
        si.r = r;
        so.l = seam_l;
        so.r = seam_r;
        so.cap = dp4_io_input_max_out(inp, got);
        seam_n = dp4_io_input_process(inp, &si, &so, got);
        if (seam_n == 0 && got != 0) {
            fprintf(stderr, "input chain rejected a block\n");
            goto done;
        }

        si.l = seam_l;
        si.r = seam_r;
        so.l = out_l;
        so.r = out_r;
        so.cap = dp4_io_output_max_out(outp, seam_n);
        out_n = dp4_io_output_process(outp, &si, &so, seam_n);

        for (j = 0; j < out_n; ++j) {
            write_ch[0][j] = (double)out_l[j];
            write_ch[1][j] = (double)out_r[j];
        }
        if (out_n > 0 &&
            wav_write(&writer, write_ch, out_n) != 0) {
            fprintf(stderr, "write failed\n");
            goto done;
        }
        in_frames += got;
        out_frames += out_n;
        guard++;
        if (guard > 100000000u) {
            fprintf(stderr, "processing loop guard hit\n");
            goto done;
        }
    }

    wav_close_write(&writer);
    printf("input frames:  %zu\n", in_frames);
    printf("output frames: %zu\n", out_frames);
    printf("latency:       input %.3f host frames, output %.3f host frames\n",
           dp4_io_input_latency_host_frames(inp),
           dp4_io_output_latency_host_frames(outp));
    rc = 0;

done:
    if (inp)
        dp4_io_input_destroy(inp);
    if (outp)
        dp4_io_output_destroy(outp);
    for (i = 0; i < 2; ++i) {
        free(read_ch[i]);
        free(write_ch[i]);
    }
    free(l);
    free(r);
    free(seam_l);
    free(seam_r);
    free(out_l);
    free(out_r);
    wav_close_read(&reader);
    return rc;
}
