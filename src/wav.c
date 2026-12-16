/*
 * wav.c - WAV I/O for the demo tool, implemented with libsndfile.
 *
 * libsndfile does all format parsing and sample-format conversion.  This
 * layer only adapts its interleaved double API to the de-interleaved
 * channel buffers used by the tool front-ends.
 */
#include "wav.h"

#include <stdlib.h>
#include <string.h>

int wav_open_read(wav_reader *r, const char *path, const char **err)
{
    SF_INFO info;

    memset(r, 0, sizeof *r);
    memset(&info, 0, sizeof info);
    r->f = sf_open(path, SFM_READ, &info);
    if (!r->f) {
        if (err)
            *err = sf_strerror(NULL);
        return -1;
    }
    if (info.channels < 1 || info.channels > 8 || info.samplerate <= 0) {
        sf_close(r->f);
        r->f = NULL;
        if (err)
            *err = "unsupported channel count or sample rate";
        return -1;
    }
    r->channels = info.channels;
    r->sample_rate = info.samplerate;
    r->frames_left = info.frames;
    return 0;
}

size_t wav_read(wav_reader *r, double **ch, size_t max_frames)
{
    sf_count_t want, got;
    double *buf;
    size_t i;
    int c;

    if (!r->f || max_frames == 0 || r->frames_left <= 0)
        return 0;
    want = (sf_count_t)max_frames < r->frames_left
               ? (sf_count_t)max_frames
               : r->frames_left;
    buf = (double *)malloc(sizeof(double) * (size_t)want * (size_t)r->channels);
    if (!buf)
        return 0;
    got = sf_readf_double(r->f, buf, want);
    if (got < 0)
        got = 0;
    for (i = 0; i < (size_t)got; i++) {
        for (c = 0; c < r->channels; c++)
            ch[c][i] = buf[i * (size_t)r->channels + (size_t)c];
    }
    r->frames_left -= got;
    free(buf);
    return (size_t)got;
}

void wav_close_read(wav_reader *r)
{
    if (r->f)
        sf_close(r->f);
    r->f = NULL;
}

int wav_open_write(wav_writer *w, const char *path, int channels,
                   int sample_rate, int bits, int is_float)
{
    SF_INFO info;
    int fmt;

    memset(w, 0, sizeof *w);
    if (channels < 1 || channels > 8 || sample_rate <= 0)
        return -1;
    if (is_float) {
        if (bits == 32)
            fmt = SF_FORMAT_FLOAT;
        else if (bits == 64)
            fmt = SF_FORMAT_DOUBLE;
        else
            return -1;
    } else {
        switch (bits) {
        case 16:
            fmt = SF_FORMAT_PCM_16;
            break;
        case 24:
            fmt = SF_FORMAT_PCM_24;
            break;
        case 32:
            fmt = SF_FORMAT_PCM_32;
            break;
        default:
            return -1;
        }
    }
    memset(&info, 0, sizeof info);
    info.channels = channels;
    info.samplerate = sample_rate;
    info.format = SF_FORMAT_WAV | fmt;
    w->channels = channels;
    w->sample_rate = sample_rate;
    w->bits = bits;
    w->is_float = is_float;
    w->f = sf_open(path, SFM_WRITE, &info);
    return w->f ? 0 : -1;
}

int wav_write(wav_writer *w, double *const *ch, size_t frames)
{
    double *buf;
    size_t i;
    int c;
    sf_count_t written;

    if (!w->f)
        return -1;
    if (frames == 0)
        return 0;
    buf = (double *)malloc(sizeof(double) * frames * (size_t)w->channels);
    if (!buf)
        return -1;
    for (i = 0; i < frames; i++) {
        for (c = 0; c < w->channels; c++) {
            double v = ch[c][i];
            if (!w->is_float) {
                if (v > 1.0)
                    v = 1.0;
                if (v < -1.0)
                    v = -1.0;
            }
            buf[i * (size_t)w->channels + (size_t)c] = v;
        }
    }
    written = sf_writef_double(w->f, buf, (sf_count_t)frames);
    free(buf);
    if (written != (sf_count_t)frames)
        return -1;
    w->frames += (unsigned long)frames;
    return 0;
}

int wav_close_write(wav_writer *w)
{
    if (!w->f)
        return -1;
    {
        int rc = sf_close(w->f);
        w->f = NULL;
        return rc == 0 ? 0 : -1;
    }
}
