#ifndef AI_PASSPORT_MIC_RECEIVER_H
#define AI_PASSPORT_MIC_RECEIVER_H

#include "audio_ring.h"
#include "mic_stream.h"
#include "mic_protocol.h"
#include "pcm_resampler.h"

#include <stdbool.h>
#include <stdint.h>

/*
 * Receive state for the USB CDC helper. The stream feeds framed protocol
 * payloads to process_frame; it applies validation, sequence-gap accounting,
 * int16 decoding, resampling, and ring buffering.
 */
typedef struct {
    audio_ring_t *ring;
    pcm_resampler_t *resampler;
    uint64_t audio_frames;
    uint64_t input_samples;
    uint64_t missing_frames;
    uint64_t sequence_anomalies;
    uint64_t overrun_flags;
    uint64_t silent_flags;
    uint64_t format_errors;
    bool have_sequence;
    uint32_t last_sequence;
} mic_receiver_t;

void mic_receiver_init(mic_receiver_t *receiver, audio_ring_t *ring,
                       pcm_resampler_t *resampler);

/* Clear per-session statistics and sequence state, and reset interpolation. */
void mic_receiver_begin_session(mic_receiver_t *receiver);

/* Validates and processes an AUDIO frame; INFO/STATUS frames are ignored. */
void mic_receiver_process_frame(mic_receiver_t *receiver,
                                const mic_protocol_frame_t *frame,
                                const uint8_t *payload);

/* mic_stream_feed callback that forwards frames to mic_receiver_process_frame. */
int mic_receiver_frame_callback(const mic_protocol_frame_t *frame,
                                const uint8_t *payload, void *context);

/* Text protocol helpers for the USB CDC connection state machine. */
bool mic_receiver_payload_has_line(const uint8_t *payload, uint16_t payload_length,
                                   const char *wanted);
bool mic_receiver_info_matches(const uint8_t *payload, uint16_t payload_length);
bool mic_receiver_is_pong(const mic_protocol_frame_t *frame, const uint8_t *payload);

/* Print the fixed-width, verbose-session statistics line to stderr. */
void mic_receiver_print_stats(const mic_receiver_t *receiver,
                              uint64_t discarded_bytes, const audio_ring_t *ring);

#endif
