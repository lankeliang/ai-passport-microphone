#ifndef AI_PASSPORT_MIC_STREAM_H
#define AI_PASSPORT_MIC_STREAM_H

#include <stddef.h>
#include <stdint.h>

#include "mic_protocol.h"

/*
 * Bounded, single-threaded byte-stream parser for the microphone wire format.
 * It owns just enough storage for one maximum-size frame, discards invalid
 * bytes one at a time so the next magic pair can be found, and copies valid
 * payloads out before compacting.
 */
typedef struct {
    uint8_t data[MIC_PROTOCOL_HEADER_SIZE + MIC_PROTOCOL_MAX_PAYLOAD];
    size_t length;
    uint64_t discarded_bytes;
} mic_stream_t;

void mic_stream_init(mic_stream_t *stream);
void mic_stream_reset(mic_stream_t *stream);

/* Append as much as fits and return the number of bytes accepted. */
size_t mic_stream_append(mic_stream_t *stream, const uint8_t *bytes, size_t length);

/*
 * Extract the next frame from buffered bytes. On MIC_PROTOCOL_RESULT_FRAME,
 * the frame metadata is stored in *frame and payload_len bytes are copied to
 * payload. INVALID means one or more bytes were discarded; call again.
 * NEED_MORE means no bytes were consumed.
 */
mic_protocol_result_t mic_stream_next(mic_stream_t *stream,
                                      mic_protocol_frame_t *frame,
                                      uint8_t payload[MIC_PROTOCOL_MAX_PAYLOAD]);

size_t mic_stream_buffered(const mic_stream_t *stream);

/*
 * Callback return values for mic_stream_feed: 0 = continue, 1 = done,
 * -1 = error. The parser owns at most one maximum frame of buffered bytes.
 */
typedef int (*mic_frame_callback_t)(const mic_protocol_frame_t *frame,
                                    const uint8_t *payload, void *context);

/*
 * Feed arbitrary transport chunks through the parser. Returns a callback's
 * non-zero value, or 0 after all bytes are consumed.
 */
int mic_stream_feed(mic_stream_t *stream, const uint8_t *bytes, size_t length,
                    mic_frame_callback_t callback, void *context);

#endif
