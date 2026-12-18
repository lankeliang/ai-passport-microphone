// Wire protocol shared by the AI Passport microphone firmware and the Mac receiver.
// This layer is pure C so framing and validation can be tested without ESP-IDF.
#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define MIC_PROTOCOL_MAGIC0 0xA5
#define MIC_PROTOCOL_MAGIC1 0x5A
#define MIC_PROTOCOL_VERSION 1U
#define MIC_PROTOCOL_HEADER_SIZE 24U
#define MIC_PROTOCOL_MAX_PAYLOAD 640U

#define MIC_PROTOCOL_TYPE_AUDIO 1U
#define MIC_PROTOCOL_TYPE_INFO 2U
#define MIC_PROTOCOL_TYPE_STATUS 3U

#define MIC_PROTOCOL_FLAG_SILENT 0x0001U
#define MIC_PROTOCOL_FLAG_OVERRUN 0x0002U

typedef enum {
    MIC_PROTOCOL_RESULT_NEED_MORE = 0,
    MIC_PROTOCOL_RESULT_FRAME = 1,
    MIC_PROTOCOL_RESULT_INVALID = -1,
} mic_protocol_result_t;

typedef struct {
    uint8_t type;
    uint32_t sequence;
    uint32_t sample_index;
    uint32_t sample_rate_hz;
    uint8_t channels;
    uint8_t bits_per_sample;
    uint16_t flags;
    uint16_t payload_len;
} mic_protocol_frame_t;

// CRC-16/CCITT-FALSE: polynomial 0x1021, initial value 0xFFFF, no reflection.
uint16_t mic_protocol_crc16(const uint8_t *data, size_t length);

// Serialise one complete frame. Returns the number of bytes written, or zero when
// the frame is invalid or does not fit in out_capacity.
size_t mic_protocol_encode(uint8_t *out, size_t out_capacity,
                           const mic_protocol_frame_t *frame,
                           const uint8_t *payload);

// Parse one frame from a byte stream. On FRAME, *payload points into buf and
// *consumed is the complete frame size. NEED_MORE consumes nothing. INVALID
// consumes one byte so the caller can search for the next possible magic pair.
mic_protocol_result_t mic_protocol_parse(const uint8_t *buf, size_t length,
                                         mic_protocol_frame_t *frame,
                                         const uint8_t **payload,
                                         size_t *consumed);

#ifdef __cplusplus
}
#endif
