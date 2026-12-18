#include "pcm_resampler.h"

#include <stdbool.h>

void pcm_resampler_reset(pcm_resampler_t *resampler) {
    if (resampler == NULL) {
        return;
    }
    resampler->previous = 0.0f;
    resampler->has_previous = 0;
}

float pcm_i16_to_float(int16_t sample) {
    return (float)sample / 32768.0f;
}

size_t pcm_resampler_process(pcm_resampler_t *resampler,
                             const int16_t *input, size_t count,
                             float *output, size_t out_capacity) {
    if (resampler == NULL || output == NULL ||
        (input == NULL && count != 0) ||
        count > SIZE_MAX / PCM_RESAMPLER_FACTOR) {
        return 0;
    }

    size_t needed = count * PCM_RESAMPLER_FACTOR;
    if (out_capacity < needed) {
        return 0;
    }

    size_t out_index = 0;
    for (size_t i = 0; i < count; ++i) {
        float current = pcm_i16_to_float(input[i]);
        if (!resampler->has_previous) {
            resampler->previous = current;
            resampler->has_previous = 1;
        }

        float difference = current - resampler->previous;
        output[out_index++] = resampler->previous + difference * (1.0f / 3.0f);
        output[out_index++] = resampler->previous + difference * (2.0f / 3.0f);
        output[out_index++] = current;
        resampler->previous = current;
    }
    return out_index;
}
