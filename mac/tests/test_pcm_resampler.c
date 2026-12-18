#include "pcm_resampler.h"

#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>

static void assert_close(float actual, float expected) {
    assert(fabsf(actual - expected) < 1.0e-5f);
}

static void test_int16_scaling(void) {
    assert(pcm_i16_to_float(0) == 0.0f);
    assert(pcm_i16_to_float(-32768) == -1.0f);
    assert_close(pcm_i16_to_float(32767), 32767.0f / 32768.0f);
    assert_close(pcm_i16_to_float(16384), 0.5f);
    assert_close(pcm_i16_to_float(-16384), -0.5f);
}

static void test_first_sample_and_linear_interpolation(void) {
    pcm_resampler_t resampler;
    pcm_resampler_reset(&resampler);
    int16_t input[] = {0, 32767, 0};
    float output[9];
    assert(pcm_resampler_process(&resampler, input, 3, output, 9) == 9);

    // First sample is held for three frames.
    assert_close(output[0], 0.0f);
    assert_close(output[1], 0.0f);
    assert_close(output[2], 0.0f);
    // 0 -> 32767 gives 1/3 and 2/3 points before the destination sample.
    assert_close(output[3], 32767.0f / 32768.0f * (1.0f / 3.0f));
    assert_close(output[4], 32767.0f / 32768.0f * (2.0f / 3.0f));
    assert_close(output[5], 32767.0f / 32768.0f);
    // 32767 -> 0 interpolation.
    assert_close(output[6], 32767.0f / 32768.0f * (2.0f / 3.0f));
    assert_close(output[7], 32767.0f / 32768.0f * (1.0f / 3.0f));
    assert_close(output[8], 0.0f);
}

static void test_16k_to_48k_counts_across_chunks(void) {
    enum { INPUT_COUNT = 1000, OUTPUT_COUNT = INPUT_COUNT * 3 };
    int16_t input[INPUT_COUNT];
    float output[OUTPUT_COUNT];
    for (size_t i = 0; i < INPUT_COUNT; ++i) {
        input[i] = (int16_t)(-20000 + (int32_t)i * 40);
    }

    const size_t chunk_sizes[] = {1, 2, 7, 320, 19, 1, 650};
    pcm_resampler_t resampler;
    pcm_resampler_reset(&resampler);
    size_t consumed = 0;
    size_t produced = 0;
    size_t chunk_index = 0;
    while (consumed < INPUT_COUNT) {
        size_t remaining = INPUT_COUNT - consumed;
        size_t chunk = chunk_sizes[chunk_index % (sizeof(chunk_sizes) / sizeof(chunk_sizes[0]))];
        if (chunk > remaining) {
            chunk = remaining;
        }
        float scratch[650 * 3];
        size_t wrote = pcm_resampler_process(&resampler, input + consumed, chunk,
                                             scratch, sizeof(scratch) / sizeof(scratch[0]));
        assert(wrote == chunk * 3);
        for (size_t i = 0; i < wrote; ++i) {
            output[produced + i] = scratch[i];
        }
        consumed += chunk;
        produced += wrote;
        ++chunk_index;
    }
    assert(produced == OUTPUT_COUNT);

    for (size_t i = 1; i < OUTPUT_COUNT; ++i) {
        assert(output[i] >= output[i - 1]);
    }
    for (size_t i = 0; i < OUTPUT_COUNT; ++i) {
        assert(output[i] >= -1.0f && output[i] <= 1.0f);
        assert(isfinite(output[i]));
    }
    // Each original sample is the third point of its triplet.
    for (size_t i = 0; i < INPUT_COUNT; ++i) {
        assert_close(output[i * 3 + 2], pcm_i16_to_float(input[i]));
    }
}

static void test_requested_sample_count_and_reset(void) {
    pcm_resampler_t resampler;
    pcm_resampler_reset(&resampler);
    int16_t one = 8192;
    float output[6];
    assert(pcm_resampler_process(&resampler, &one, 1, output, 2) == 0);
    assert(pcm_resampler_process(&resampler, &one, 1, output, 3) == 3);
    assert_close(output[0], 0.25f);
    assert_close(output[1], 0.25f);
    assert_close(output[2], 0.25f);

    int16_t next = -8192;
    assert(pcm_resampler_process(&resampler, &next, 1, output, 3) == 3);
    assert_close(output[0], 0.25f + (-0.5f) * (1.0f / 3.0f));
    assert_close(output[1], 0.25f + (-0.5f) * (2.0f / 3.0f));
    assert_close(output[2], -0.25f);

    // Reset drops interpolation history; the next sample is held first.
    pcm_resampler_reset(&resampler);
    assert(pcm_resampler_process(&resampler, &one, 1, output, 3) == 3);
    assert_close(output[0], 0.25f);
    assert_close(output[1], 0.25f);
    assert_close(output[2], 0.25f);
}

static void test_empty_input(void) {
    pcm_resampler_t resampler;
    pcm_resampler_reset(&resampler);
    float output[1];
    assert(pcm_resampler_process(&resampler, NULL, 0, output, 1) == 0);
}

int main(void) {
    test_int16_scaling();
    test_first_sample_and_linear_interpolation();
    test_16k_to_48k_counts_across_chunks();
    test_requested_sample_count_and_reset();
    test_empty_input();
    puts("pcm_resampler tests passed");
    return 0;
}
