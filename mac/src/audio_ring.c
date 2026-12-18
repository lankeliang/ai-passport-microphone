#include "audio_ring.h"

#include <stddef.h>
#include <string.h>

_Static_assert((AUDIO_RING_CAPACITY & (AUDIO_RING_CAPACITY - 1u)) == 0,
               "AUDIO_RING_CAPACITY must be a power of two");

void audio_ring_init(audio_ring_t *ring) {
    if (ring == NULL) {
        return;
    }
    atomic_store_explicit(&ring->write_pos, 0, memory_order_relaxed);
    atomic_store_explicit(&ring->read_pos, 0, memory_order_relaxed);
    atomic_store_explicit(&ring->flush_floor, 0, memory_order_relaxed);
    atomic_store_explicit(&ring->prefill_target, 0, memory_order_relaxed);
    atomic_store_explicit(&ring->playout_started, 0, memory_order_relaxed);
    atomic_store_explicit(&ring->dropped_new, 0, memory_order_relaxed);
    atomic_store_explicit(&ring->dropped_old, 0, memory_order_relaxed);
    atomic_store_explicit(&ring->underrun_frames, 0, memory_order_relaxed);
    atomic_store_explicit(&ring->output_frames, 0, memory_order_relaxed);
}

void audio_ring_flush(audio_ring_t *ring) {
    if (ring == NULL) {
        return;
    }
    uint64_t write_pos =
        atomic_load_explicit(&ring->write_pos, memory_order_acquire);
    atomic_store_explicit(&ring->flush_floor, write_pos, memory_order_release);
    atomic_store_explicit(&ring->playout_started, 0, memory_order_release);
}

void audio_ring_set_prefill(audio_ring_t *ring, uint32_t frames) {
    if (ring == NULL) {
        return;
    }
    atomic_store_explicit(&ring->prefill_target, frames, memory_order_relaxed);
    atomic_store_explicit(&ring->playout_started, 0, memory_order_release);
}

void audio_ring_write(audio_ring_t *ring, const float *frames, uint32_t count) {
    if (ring == NULL || frames == NULL || count == 0) {
        return;
    }

    uint64_t write_pos =
        atomic_load_explicit(&ring->write_pos, memory_order_relaxed);
    uint64_t floor = atomic_load_explicit(&ring->flush_floor, memory_order_acquire);
    uint64_t read_pos =
        atomic_load_explicit(&ring->read_pos, memory_order_acquire);
    if (read_pos < floor) {
        read_pos = floor;
    }
    if (read_pos > write_pos) {
        read_pos = write_pos;
    }

    uint64_t available = write_pos - read_pos;
    if ((uint64_t)count > (uint64_t)AUDIO_RING_CAPACITY - available) {
        atomic_fetch_add_explicit(&ring->dropped_new, count, memory_order_relaxed);
        return;
    }

    for (uint32_t i = 0; i < count; ++i) {
        uint64_t index = (write_pos + i) & (AUDIO_RING_CAPACITY - 1u);
        atomic_store_explicit(&ring->samples[index], frames[i], memory_order_relaxed);
    }
    atomic_store_explicit(&ring->write_pos, write_pos + count, memory_order_release);
}

void audio_ring_read(audio_ring_t *ring, float *frames, uint32_t count,
                     uint32_t max_backlog_frames) {
    if (ring == NULL || frames == NULL || count == 0) {
        return;
    }

    uint64_t floor = atomic_load_explicit(&ring->flush_floor, memory_order_acquire);
    uint64_t write_pos =
        atomic_load_explicit(&ring->write_pos, memory_order_acquire);
    uint64_t read_pos =
        atomic_load_explicit(&ring->read_pos, memory_order_relaxed);

    if (read_pos < floor) {
        read_pos = floor;
    }
    if (read_pos > write_pos) {
        read_pos = write_pos;
    }

    uint64_t available = write_pos - read_pos;
    if (atomic_load_explicit(&ring->playout_started, memory_order_acquire) == 0) {
        uint32_t prefill =
            atomic_load_explicit(&ring->prefill_target, memory_order_relaxed);
        if (prefill == 0 || available >= (uint64_t)prefill) {
            atomic_store_explicit(&ring->playout_started, 1, memory_order_release);
        } else {
            memset(frames, 0, (size_t)count * sizeof(float));
            atomic_fetch_add_explicit(&ring->underrun_frames, count,
                                      memory_order_relaxed);
            atomic_fetch_add_explicit(&ring->output_frames, count,
                                      memory_order_relaxed);
            return;
        }
    }

    if (max_backlog_frames != 0 &&
        available > (uint64_t)max_backlog_frames + (uint64_t)count) {
        uint64_t drop_to =
            write_pos - ((uint64_t)(max_backlog_frames / 2u) + (uint64_t)count);
        if (drop_to > read_pos) {
            atomic_fetch_add_explicit(&ring->dropped_old, drop_to - read_pos,
                                      memory_order_relaxed);
            read_pos = drop_to;
            available = write_pos - read_pos;
        }
    }

    uint32_t copied =
        available < (uint64_t)count ? (uint32_t)available : count;
    for (uint32_t i = 0; i < copied; ++i) {
        uint64_t index = (read_pos + i) & (AUDIO_RING_CAPACITY - 1u);
        frames[i] = atomic_load_explicit(&ring->samples[index], memory_order_relaxed);
    }
    if (copied < count) {
        memset(frames + copied, 0, (size_t)(count - copied) * sizeof(float));
        atomic_fetch_add_explicit(&ring->underrun_frames, count - copied,
                                  memory_order_relaxed);
    }

    atomic_store_explicit(&ring->read_pos, read_pos + copied, memory_order_release);
    atomic_fetch_add_explicit(&ring->output_frames, count, memory_order_relaxed);
}
