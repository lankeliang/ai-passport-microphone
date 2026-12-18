#include "mic_protocol.h"

#include <stdbool.h>
#include <string.h>

static uint16_t read_le16(const uint8_t *src) {
    return (uint16_t)src[0] | ((uint16_t)src[1] << 8);
}

static uint32_t read_le32(const uint8_t *src) {
    return (uint32_t)src[0] | ((uint32_t)src[1] << 8) |
           ((uint32_t)src[2] << 16) | ((uint32_t)src[3] << 24);
}

static void write_le16(uint8_t *dst, uint16_t value) {
    dst[0] = (uint8_t)value;
    dst[1] = (uint8_t)(value >> 8);
}

static void write_le32(uint8_t *dst, uint32_t value) {
    dst[0] = (uint8_t)value;
    dst[1] = (uint8_t)(value >> 8);
    dst[2] = (uint8_t)(value >> 16);
    dst[3] = (uint8_t)(value >> 24);
}

static uint16_t crc16_update(uint16_t crc, const uint8_t *data, size_t length) {
    for (size_t i = 0; i < length; ++i) {
        crc ^= (uint16_t)data[i] << 8;
        for (unsigned bit = 0; bit < 8; ++bit) {
            crc = (crc & 0x8000U) ? (uint16_t)((crc << 1) ^ 0x1021U)
                                   : (uint16_t)(crc << 1);
        }
    }
    return crc;
}

uint16_t mic_protocol_crc16(const uint8_t *data, size_t length) {
    return crc16_update(0xFFFFU, data, length);
}

static bool valid_type(uint8_t type) {
    return type == MIC_PROTOCOL_TYPE_AUDIO ||
           type == MIC_PROTOCOL_TYPE_INFO ||
           type == MIC_PROTOCOL_TYPE_STATUS;
}

size_t mic_protocol_encode(uint8_t *out, size_t out_capacity,
                           const mic_protocol_frame_t *frame,
                           const uint8_t *payload) {
    if (!out || !frame || !payload) return 0;
    if (!valid_type(frame->type) || frame->payload_len == 0 ||
        frame->payload_len > MIC_PROTOCOL_MAX_PAYLOAD) {
        return 0;
    }
    if (frame->type == MIC_PROTOCOL_TYPE_AUDIO &&
        ((frame->payload_len & 1U) != 0 || frame->channels != 1 ||
         frame->bits_per_sample != 16 || frame->sample_rate_hz == 0)) {
        return 0;
    }
    size_t total = MIC_PROTOCOL_HEADER_SIZE + frame->payload_len;
    if (total > out_capacity) return 0;

    out[0] = MIC_PROTOCOL_MAGIC0;
    out[1] = MIC_PROTOCOL_MAGIC1;
    out[2] = MIC_PROTOCOL_VERSION;
    out[3] = frame->type;
    write_le16(out + 4, frame->payload_len);
    write_le32(out + 6, frame->sequence);
    write_le32(out + 10, frame->sample_index);
    write_le32(out + 14, frame->sample_rate_hz);
    out[18] = frame->channels;
    out[19] = frame->bits_per_sample;
    write_le16(out + 20, frame->flags);
    memcpy(out + MIC_PROTOCOL_HEADER_SIZE, payload, frame->payload_len);

    uint16_t crc = crc16_update(0xFFFFU, out, 22);
    crc = crc16_update(crc, out + MIC_PROTOCOL_HEADER_SIZE, frame->payload_len);
    write_le16(out + 22, crc);
    return total;
}

mic_protocol_result_t mic_protocol_parse(const uint8_t *buf, size_t length,
                                         mic_protocol_frame_t *frame,
                                         const uint8_t **payload,
                                         size_t *consumed) {
    if (consumed) *consumed = 0;
    if (!buf || !frame || !payload || !consumed) return MIC_PROTOCOL_RESULT_INVALID;
    if (length == 0) return MIC_PROTOCOL_RESULT_NEED_MORE;
    if (buf[0] != MIC_PROTOCOL_MAGIC0) {
        *consumed = 1;
        return MIC_PROTOCOL_RESULT_INVALID;
    }
    if (length < 2) return MIC_PROTOCOL_RESULT_NEED_MORE;
    if (buf[1] != MIC_PROTOCOL_MAGIC1) {
        *consumed = 1;
        return MIC_PROTOCOL_RESULT_INVALID;
    }
    if (length < MIC_PROTOCOL_HEADER_SIZE) return MIC_PROTOCOL_RESULT_NEED_MORE;

    if (buf[2] != MIC_PROTOCOL_VERSION || !valid_type(buf[3])) {
        *consumed = 1;
        return MIC_PROTOCOL_RESULT_INVALID;
    }
    uint16_t payload_len = read_le16(buf + 4);
    if (payload_len == 0 || payload_len > MIC_PROTOCOL_MAX_PAYLOAD) {
        *consumed = 1;
        return MIC_PROTOCOL_RESULT_INVALID;
    }
    if (buf[3] == MIC_PROTOCOL_TYPE_AUDIO &&
        ((payload_len & 1U) != 0 || buf[18] != 1 || buf[19] != 16 ||
         read_le32(buf + 14) == 0)) {
        *consumed = 1;
        return MIC_PROTOCOL_RESULT_INVALID;
    }
    size_t total = MIC_PROTOCOL_HEADER_SIZE + payload_len;
    if (length < total) return MIC_PROTOCOL_RESULT_NEED_MORE;

    uint16_t crc = crc16_update(0xFFFFU, buf, 22);
    crc = crc16_update(crc, buf + MIC_PROTOCOL_HEADER_SIZE, payload_len);
    if (crc != read_le16(buf + 22)) {
        *consumed = 1;
        return MIC_PROTOCOL_RESULT_INVALID;
    }

    frame->type = buf[3];
    frame->sequence = read_le32(buf + 6);
    frame->sample_index = read_le32(buf + 10);
    frame->sample_rate_hz = read_le32(buf + 14);
    frame->channels = buf[18];
    frame->bits_per_sample = buf[19];
    frame->flags = read_le16(buf + 20);
    frame->payload_len = payload_len;
    *payload = buf + MIC_PROTOCOL_HEADER_SIZE;
    *consumed = total;
    return MIC_PROTOCOL_RESULT_FRAME;
}
