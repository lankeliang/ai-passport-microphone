#ifndef AI_PASSPORT_PCM_RESAMPLER_H
#define AI_PASSPORT_PCM_RESAMPLER_H

#include <stddef.h>
#include <stdint.h>

#define PCM_RESAMPLER_INPUT_RATE 16000u
#define PCM_RESAMPLER_OUTPUT_RATE 48000u
#define PCM_RESAMPLER_FACTOR (PCM_RESAMPLER_OUTPUT_RATE / PCM_RESAMPLER_INPUT_RATE)

/*
 * Causal, streaming 3x linear interpolator. Each int16 input sample produces
 * exactly three float samples, including the first sample after reset (the
 * first sample is held for its first interval). No lookahead or flush path is
 * needed, so the output count is always exactly three times the input count.
 */
typedef struct {
    float previous;
    int has_previous;
} pcm_resampler_t;

void pcm_resampler_reset(pcm_resampler_t *resampler);

/* Convert one signed 16-bit sample to the nominal [-1, 1) float range. */
float pcm_i16_to_float(int16_t sample);

/*
 * Process count mono int16 samples. out_capacity is expressed in floats and
 * must be at least count * PCM_RESAMPLER_FACTOR. Returns the number of floats
 * written, or zero without changing state when the arguments are insufficient.
 */
size_t pcm_resampler_process(pcm_resampler_t *resampler,
                             const int16_t *input, size_t count,
                             float *output, size_t out_capacity);

#endif
