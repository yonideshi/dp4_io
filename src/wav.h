/* wav.h - thin streaming wrapper around libsndfile for the demo tool */
#ifndef TDA_WAV_H
#define TDA_WAV_H

#include <stddef.h>
#include <sndfile.h>

typedef struct {
    SNDFILE  *f;
    int       channels;
    int       sample_rate;
    sf_count_t frames_left;
} wav_reader;

/* Returns 0 on success; msg (static string) on failure via *err. */
int  wav_open_read(wav_reader *r, const char *path, const char **err);
/* Reads up to max_frames frames, de-interleaved to ch[c][frame] in [-1,1). */
size_t wav_read(wav_reader *r, double **ch, size_t max_frames);
void wav_close_read(wav_reader *r);

typedef struct {
    SNDFILE *f;
    int      channels;
    int      sample_rate;
    int      bits;           /* 16, 24 or 32 (PCM) or 32 (float) */
    int      is_float;
    unsigned long frames;
} wav_writer;

int  wav_open_write(wav_writer *w, const char *path, int channels,
                    int sample_rate, int bits, int is_float);
/* Writes frames from ch[c][frame] (values clipped to [-1,1] for PCM). */
int  wav_write(wav_writer *w, double *const *ch, size_t frames);
int  wav_close_write(wav_writer *w);

#endif
