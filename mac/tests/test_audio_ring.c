#include "audio_ring.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>

static float test_block[AUDIO_RING_CAPACITY];
static float test_readback[AUDIO_RING_CAPACITY];

static void test_empty_read_is_silence(void) {
    audio_ring_t ring;
    audio_ring_init(&ring);
    float output[16];
    for (size_t i = 0; i < sizeof(output) / sizeof(output[0]); ++i) {
        output[i] = 1.0f;
    }
    audio_ring_read(&ring, output, 16, AUDIO_RING_MAX_BACKLOG_FRAMES);
    for (size_t i = 0; i < sizeof(output) / sizeof(output[0]); ++i) {
        assert(output[i] == 0.0f);
    }
    assert(atomic_load_explicit(&ring.underrun_frames, memory_order_relaxed) == 16);
    assert(atomic_load_explicit(&ring.output_frames, memory_order_relaxed) == 16);
}

static void test_fifo_wrap(void) {
    audio_ring_t ring;
    audio_ring_init(&ring);
    for (uint32_t i = 0; i < AUDIO_RING_CAPACITY; ++i) {
        test_block[i] = (float)(i % 997u) * 0.001f;
    }

    // Advance both positions, then cross the end of the fixed storage.
    audio_ring_write(&ring, test_block, 32000);
    audio_ring_read(&ring, test_readback, 32000, AUDIO_RING_MAX_BACKLOG_FRAMES);
    for (uint32_t i = 0; i < 32000; ++i) {
        assert(test_readback[i] == test_block[i]);
    }

    for (uint32_t i = 0; i < 1000; ++i) {
        test_block[i] = 0.5f + (float)i * 0.0005f;
    }
    audio_ring_write(&ring, test_block, 1000);
    audio_ring_read(&ring, test_readback, 1000, AUDIO_RING_MAX_BACKLOG_FRAMES);
    for (uint32_t i = 0; i < 1000; ++i) {
        assert(test_readback[i] == test_block[i]);
    }
    assert(atomic_load_explicit(&ring.underrun_frames, memory_order_relaxed) == 0);
}

static void test_latency_drop_keeps_newer_audio(void) {
    audio_ring_t ring;
    audio_ring_init(&ring);
    const uint32_t frames_written = AUDIO_RING_MAX_BACKLOG_FRAMES + 512u + 1u;
    for (uint32_t i = 0; i < frames_written; ++i) {
        test_block[i] = (float)i;
    }
    audio_ring_write(&ring, test_block, frames_written);

    float output[512];
    audio_ring_read(&ring, output, 512, AUDIO_RING_MAX_BACKLOG_FRAMES);
    uint32_t first_kept =
        frames_written - (AUDIO_RING_MAX_BACKLOG_FRAMES / 2u + 512u);
    for (uint32_t i = 0; i < 512; ++i) {
        assert(output[i] == test_block[first_kept + i]);
    }
    assert(atomic_load_explicit(&ring.dropped_old, memory_order_relaxed) == first_kept);
    assert(atomic_load_explicit(&ring.dropped_new, memory_order_relaxed) == 0);
}

static void test_full_ring_drops_new_and_recovers(void) {
    audio_ring_t ring;
    audio_ring_init(&ring);
    for (uint32_t i = 0; i < AUDIO_RING_CAPACITY; ++i) {
        test_block[i] = (float)i;
    }
    audio_ring_write(&ring, test_block, AUDIO_RING_CAPACITY);

    float extra[16];
    for (uint32_t i = 0; i < 16; ++i) {
        extra[i] = -1.0f;
    }
    audio_ring_write(&ring, extra, 16);
    assert(atomic_load_explicit(&ring.dropped_new, memory_order_relaxed) == 16);

    audio_ring_read(&ring, test_readback, AUDIO_RING_CAPACITY, 0);
    for (uint32_t i = 0; i < AUDIO_RING_CAPACITY; ++i) {
        assert(test_readback[i] == test_block[i]);
    }
    audio_ring_write(&ring, extra, 16);
    audio_ring_read(&ring, test_readback, 16, AUDIO_RING_MAX_BACKLOG_FRAMES);
    for (uint32_t i = 0; i < 16; ++i) {
        assert(test_readback[i] == -1.0f);
    }
}

static void test_flush_discards_queued_audio(void) {
    audio_ring_t ring;
    audio_ring_init(&ring);
    for (uint32_t i = 0; i < 1000; ++i) {
        test_block[i] = 1.0f;
    }
    audio_ring_write(&ring, test_block, 1000);
    audio_ring_flush(&ring);

    for (uint32_t i = 0; i < 10; ++i) {
        test_block[i] = 0.25f;
    }
    audio_ring_write(&ring, test_block, 10);

    float output[20];
    audio_ring_read(&ring, output, 20, AUDIO_RING_MAX_BACKLOG_FRAMES);
    for (uint32_t i = 0; i < 10; ++i) {
        assert(output[i] == 0.25f);
    }
    for (uint32_t i = 10; i < 20; ++i) {
        assert(output[i] == 0.0f);
    }
    assert(atomic_load_explicit(&ring.underrun_frames, memory_order_relaxed) == 10);
}

static void test_prefill_waits_for_a_full_block(void) {
    audio_ring_t ring;
    audio_ring_init(&ring);
    audio_ring_set_prefill(&ring, 4);

    float input[3] = { 1.0f, 2.0f, 3.0f };
    float output[2] = { -1.0f, -1.0f };
    audio_ring_read(&ring, output, 2, AUDIO_RING_MAX_BACKLOG_FRAMES);
    assert(output[0] == 0.0f && output[1] == 0.0f);

    audio_ring_write(&ring, input, 3);
    audio_ring_read(&ring, output, 2, AUDIO_RING_MAX_BACKLOG_FRAMES);
    assert(output[0] == 0.0f && output[1] == 0.0f);

    float fourth = 4.0f;
    audio_ring_write(&ring, &fourth, 1);
    audio_ring_read(&ring, output, 2, AUDIO_RING_MAX_BACKLOG_FRAMES);
    assert(output[0] == 1.0f && output[1] == 2.0f);
    audio_ring_read(&ring, output, 2, AUDIO_RING_MAX_BACKLOG_FRAMES);
    assert(output[0] == 3.0f && output[1] == 4.0f);

    // A flush re-arms the prefill gate.
    audio_ring_flush(&ring);
    audio_ring_write(&ring, input, 3);
    audio_ring_read(&ring, output, 2, AUDIO_RING_MAX_BACKLOG_FRAMES);
    assert(output[0] == 0.0f && output[1] == 0.0f);
    audio_ring_write(&ring, &fourth, 1);
    audio_ring_read(&ring, output, 2, AUDIO_RING_MAX_BACKLOG_FRAMES);
    assert(output[0] == 1.0f && output[1] == 2.0f);
}

int main(void) {
    test_empty_read_is_silence();
    test_fifo_wrap();
    test_latency_drop_keeps_newer_audio();
    test_full_ring_drops_new_and_recovers();
    test_flush_discards_queued_audio();
    test_prefill_waits_for_a_full_block();
    puts("audio_ring tests passed");
    return 0;
}
