#ifndef AI_PASSPORT_AUDIO_RING_H
#define AI_PASSPORT_AUDIO_RING_H

#include <stdatomic.h>
#include <stdint.h>

#ifndef AUDIO_RING_CAPACITY
#define AUDIO_RING_CAPACITY 32768u
#endif

/* Retain at most this much unconsumed audio, so a stalled consumer cannot
 * turn into an unbounded queue of stale samples. */
#define AUDIO_RING_MAX_BACKLOG_FRAMES 4800u
#define AUDIO_RING_PREFILL_FRAMES 960u

typedef struct {
    _Atomic float samples[AUDIO_RING_CAPACITY];
    _Atomic uint64_t write_pos;
    _Atomic uint64_t read_pos;
    _Atomic uint64_t flush_floor;
    _Atomic uint32_t prefill_target;
    _Atomic uint32_t playout_started;
    _Atomic uint64_t dropped_new;
    _Atomic uint64_t dropped_old;
    _Atomic uint64_t underrun_frames;
    _Atomic uint64_t output_frames;
} audio_ring_t;

/* Initialize before the producer or real-time consumer can run. */
void audio_ring_init(audio_ring_t *ring);

/*
 * Require this many queued frames before the consumer starts draining audio.
 * Zero disables prefill. Call before the consumer starts; flush() re-arms it.
 */
void audio_ring_set_prefill(audio_ring_t *ring, uint32_t frames);

/*
 * Drop all audio currently queued. The producer never rewrites read_pos:
 * the single consumer advances to flush_floor on its next read, keeping the
 * real-time side lock-free. Positions stay monotonic across reconnects.
 */
void audio_ring_flush(audio_ring_t *ring);

/* Single-producer call. Drops the whole block when the ring has no room. */
void audio_ring_write(audio_ring_t *ring, const float *frames, uint32_t count);

/*
 * Single-consumer, real-time-safe call. Always writes exactly count floats,
 * zero-filling unavailable samples. Never allocates, logs, or blocks.
 */
void audio_ring_read(audio_ring_t *ring, float *frames, uint32_t count,
                     uint32_t max_backlog_frames);

#endif
