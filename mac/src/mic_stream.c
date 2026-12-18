#include "mic_stream.h"

#include <string.h>

void mic_stream_init(mic_stream_t *stream) {
    if (stream == NULL) {
        return;
    }
    memset(stream, 0, sizeof(*stream));
}

void mic_stream_reset(mic_stream_t *stream) {
    mic_stream_init(stream);
}

size_t mic_stream_append(mic_stream_t *stream, const uint8_t *bytes, size_t length) {
    if (stream == NULL || (bytes == NULL && length != 0) ||
        stream->length > sizeof(stream->data)) {
        return 0;
    }

    size_t room = sizeof(stream->data) - stream->length;
    size_t accepted = length < room ? length : room;
    if (accepted != 0) {
        memcpy(stream->data + stream->length, bytes, accepted);
        stream->length += accepted;
    }
    return accepted;
}

mic_protocol_result_t mic_stream_next(mic_stream_t *stream,
                                      mic_protocol_frame_t *frame,
                                      uint8_t payload[MIC_PROTOCOL_MAX_PAYLOAD]) {
    if (stream == NULL || frame == NULL || payload == NULL ||
        stream->length > sizeof(stream->data)) {
        return MIC_PROTOCOL_RESULT_INVALID;
    }

    const uint8_t *wire_payload = NULL;
    size_t consumed = 0;
    mic_protocol_result_t result =
        mic_protocol_parse(stream->data, stream->length, frame, &wire_payload, &consumed);
    if (result == MIC_PROTOCOL_RESULT_NEED_MORE) {
        return result;
    }

    if (consumed == 0 || consumed > stream->length) {
        consumed = 1;
    }
    if (result == MIC_PROTOCOL_RESULT_FRAME) {
        if (frame->payload_len > MIC_PROTOCOL_MAX_PAYLOAD ||
            consumed != MIC_PROTOCOL_HEADER_SIZE + frame->payload_len) {
            result = MIC_PROTOCOL_RESULT_INVALID;
        } else {
            memcpy(payload, wire_payload, frame->payload_len);
        }
    }
    if (result != MIC_PROTOCOL_RESULT_FRAME) {
        stream->discarded_bytes += consumed;
    }

    stream->length -= consumed;
    if (stream->length != 0) {
        memmove(stream->data, stream->data + consumed, stream->length);
    }
    return result;
}

size_t mic_stream_buffered(const mic_stream_t *stream) {
    return stream == NULL ? 0 : stream->length;
}

int mic_stream_feed(mic_stream_t *stream, const uint8_t *bytes, size_t length,
                    mic_frame_callback_t callback, void *context) {
    if (stream == NULL || (bytes == NULL && length != 0) || callback == NULL) {
        return -1;
    }

    size_t offset = 0;
    uint8_t payload[MIC_PROTOCOL_MAX_PAYLOAD];
    while (offset < length) {
        size_t length_before = stream->length;
        size_t accepted = mic_stream_append(stream, bytes + offset, length - offset);
        offset += accepted;

        for (;;) {
            mic_protocol_frame_t frame;
            mic_protocol_result_t result = mic_stream_next(stream, &frame, payload);
            if (result == MIC_PROTOCOL_RESULT_NEED_MORE) {
                break;
            }
            if (result == MIC_PROTOCOL_RESULT_INVALID) {
                continue;
            }
            int action = callback(&frame, payload, context);
            if (action != 0) {
                return action;
            }
        }
        if (accepted == 0 && stream->length == length_before) {
            // Even a full maximum-size frame must yield progress above.
            return -1;
        }
    }
    return 0;
}
