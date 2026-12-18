#include "mic_protocol.h"
#include "mic_stream.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static size_t encode_audio(uint8_t *wire, size_t capacity, uint32_t sequence,
                           const uint8_t *payload, size_t payload_length) {
    mic_protocol_frame_t frame = {
        .type = MIC_PROTOCOL_TYPE_AUDIO,
        .sequence = sequence,
        .sample_index = sequence * 160u,
        .sample_rate_hz = 16000u,
        .channels = 1,
        .bits_per_sample = 16,
        .flags = 0,
        .payload_len = (uint16_t)payload_length,
    };
    size_t length = mic_protocol_encode(wire, capacity, &frame, payload);
    assert(length == MIC_PROTOCOL_HEADER_SIZE + payload_length);
    return length;
}

static void fill_pattern(uint8_t *payload, size_t length, uint8_t seed) {
    for (size_t i = 0; i < length; ++i) {
        payload[i] = (uint8_t)((i * 7u + seed) & 0x7fu);
    }
}

static void test_complete_frame(void) {
    uint8_t payload[320];
    fill_pattern(payload, sizeof(payload), 1);
    uint8_t wire[MIC_PROTOCOL_HEADER_SIZE + sizeof(payload)];
    size_t wire_length = encode_audio(wire, sizeof(wire), 0x10203040u,
                                      payload, sizeof(payload));

    mic_stream_t stream;
    mic_stream_init(&stream);
    assert(mic_stream_append(&stream, wire, wire_length) == wire_length);

    mic_protocol_frame_t frame;
    uint8_t received[MIC_PROTOCOL_MAX_PAYLOAD];
    assert(mic_stream_next(&stream, &frame, received) == MIC_PROTOCOL_RESULT_FRAME);
    assert(frame.type == MIC_PROTOCOL_TYPE_AUDIO);
    assert(frame.sequence == 0x10203040u);
    assert(frame.payload_len == sizeof(payload));
    assert(memcmp(received, payload, sizeof(payload)) == 0);
    assert(mic_stream_buffered(&stream) == 0);
    assert(stream.discarded_bytes == 0);
}

static void test_partial_frames_one_byte_at_a_time(void) {
    uint8_t payload[160];
    fill_pattern(payload, sizeof(payload), 9);
    uint8_t wire[MIC_PROTOCOL_HEADER_SIZE + sizeof(payload)];
    size_t wire_length = encode_audio(wire, sizeof(wire), 77, payload, sizeof(payload));

    mic_stream_t stream;
    mic_stream_init(&stream);
    mic_protocol_frame_t frame;
    uint8_t received[MIC_PROTOCOL_MAX_PAYLOAD];

    for (size_t i = 0; i + 1 < wire_length; ++i) {
        assert(mic_stream_append(&stream, &wire[i], 1) == 1);
        assert(mic_stream_buffered(&stream) == i + 1);
        assert(mic_stream_next(&stream, &frame, received) == MIC_PROTOCOL_RESULT_NEED_MORE);
        assert(mic_stream_buffered(&stream) == i + 1);
    }
    assert(mic_stream_append(&stream, &wire[wire_length - 1], 1) == 1);
    assert(mic_stream_next(&stream, &frame, received) == MIC_PROTOCOL_RESULT_FRAME);
    assert(frame.sequence == 77);
    assert(memcmp(received, payload, sizeof(payload)) == 0);
    assert(mic_stream_buffered(&stream) == 0);
}

static void test_junk_resync_and_multiple_frames(void) {
    uint8_t first_payload[64];
    uint8_t second_payload[32];
    fill_pattern(first_payload, sizeof(first_payload), 3);
    fill_pattern(second_payload, sizeof(second_payload), 11);

    uint8_t first[MIC_PROTOCOL_HEADER_SIZE + sizeof(first_payload)];
    uint8_t second[MIC_PROTOCOL_HEADER_SIZE + sizeof(second_payload)];
    size_t first_length = encode_audio(first, sizeof(first), 100,
                                       first_payload, sizeof(first_payload));
    size_t second_length = encode_audio(second, sizeof(second), 101,
                                        second_payload, sizeof(second_payload));

    const uint8_t junk[] = {
        0x00, 0xa5, 0x00, 0xa5, 0x5a, 0x02, 0xff, 0xff,
        0xa5, 0x5a, 0x01, 0x03, 0x01, 0x00, 0x00, 0x00,
        0x33, 0x44,
    };
    uint8_t input[(sizeof(junk) / sizeof(junk[0])) +
                  MIC_PROTOCOL_HEADER_SIZE + sizeof(first_payload) +
                  MIC_PROTOCOL_HEADER_SIZE + sizeof(second_payload)];
    size_t input_length = 0;
    memcpy(input + input_length, junk, sizeof(junk));
    input_length += sizeof(junk);
    memcpy(input + input_length, first, first_length);
    input_length += first_length;
    memcpy(input + input_length, second, second_length);
    input_length += second_length;

    mic_stream_t stream;
    mic_stream_init(&stream);
    uint8_t received[MIC_PROTOCOL_MAX_PAYLOAD];
    mic_protocol_frame_t frame;
    size_t offset = 0;
    unsigned frames = 0;
    while (offset < input_length) {
        size_t accepted = mic_stream_append(&stream, input + offset,
                                            input_length - offset);
        assert(accepted > 0);
        offset += accepted;
        for (;;) {
            mic_protocol_result_t result = mic_stream_next(&stream, &frame, received);
            if (result == MIC_PROTOCOL_RESULT_NEED_MORE) {
                break;
            }
            if (result == MIC_PROTOCOL_RESULT_INVALID) {
                continue;
            }
            assert(result == MIC_PROTOCOL_RESULT_FRAME);
            if (frames == 0) {
                assert(frame.sequence == 100);
                assert(frame.payload_len == sizeof(first_payload));
                assert(memcmp(received, first_payload, sizeof(first_payload)) == 0);
            } else {
                assert(frame.sequence == 101);
                assert(frame.payload_len == sizeof(second_payload));
                assert(memcmp(received, second_payload, sizeof(second_payload)) == 0);
            }
            ++frames;
        }
    }
    assert(frames == 2);
    assert(stream.discarded_bytes == sizeof(junk));
    assert(mic_stream_buffered(&stream) == 0);
}

static void test_corrupt_frame_rejected_then_resync(void) {
    uint8_t payload[320];
    fill_pattern(payload, sizeof(payload), 17);
    uint8_t damaged[MIC_PROTOCOL_HEADER_SIZE + sizeof(payload)];
    size_t damaged_length = encode_audio(damaged, sizeof(damaged), 500,
                                         payload, sizeof(payload));
    damaged[MIC_PROTOCOL_HEADER_SIZE + 31] ^= 0x01;

    uint8_t good[MIC_PROTOCOL_HEADER_SIZE + sizeof(payload)];
    size_t good_length = encode_audio(good, sizeof(good), 600,
                                      payload, sizeof(payload));
    uint8_t input[sizeof(damaged) + sizeof(good)];
    memcpy(input, damaged, damaged_length);
    memcpy(input + damaged_length, good, good_length);
    size_t input_length = damaged_length + good_length;

    mic_stream_t stream;
    mic_stream_init(&stream);
    uint8_t received[MIC_PROTOCOL_MAX_PAYLOAD];
    mic_protocol_frame_t frame;
    unsigned valid = 0;
    size_t offset = 0;
    while (offset < input_length) {
        size_t accepted = mic_stream_append(&stream, input + offset,
                                            input_length - offset);
        assert(accepted > 0);
        offset += accepted;
        for (;;) {
            mic_protocol_result_t result = mic_stream_next(&stream, &frame, received);
            if (result == MIC_PROTOCOL_RESULT_NEED_MORE) {
                break;
            }
            if (result == MIC_PROTOCOL_RESULT_INVALID) {
                continue;
            }
            assert(result == MIC_PROTOCOL_RESULT_FRAME);
            ++valid;
            assert(frame.sequence == 600);
            assert(memcmp(received, payload, sizeof(payload)) == 0);
        }
    }
    assert(valid == 1);
    assert(stream.discarded_bytes == damaged_length);
}

static void test_header_crc_and_truncated_tail(void) {
    uint8_t payload[32];
    fill_pattern(payload, sizeof(payload), 23);
    uint8_t wire[MIC_PROTOCOL_HEADER_SIZE + sizeof(payload)];
    size_t wire_length = encode_audio(wire, sizeof(wire), 9, payload, sizeof(payload));

    mic_stream_t stream;
    mic_stream_init(&stream);
    mic_protocol_frame_t frame;
    uint8_t received[MIC_PROTOCOL_MAX_PAYLOAD];

    assert(mic_stream_append(&stream, wire, wire_length - 1) == wire_length - 1);
    assert(mic_stream_next(&stream, &frame, received) == MIC_PROTOCOL_RESULT_NEED_MORE);
    // Simulate losing the connection: reset clears the incomplete frame, and a
    // fresh frame starts cleanly.
    mic_stream_reset(&stream);
    assert(mic_stream_buffered(&stream) == 0);
    uint8_t second[32];
    fill_pattern(second, sizeof(second), 2);
    uint8_t second_wire[MIC_PROTOCOL_HEADER_SIZE + sizeof(second)];
    size_t second_length = encode_audio(second_wire, sizeof(second_wire), 10,
                                        second, sizeof(second));
    assert(mic_stream_append(&stream, second_wire, second_length) == second_length);
    assert(mic_stream_next(&stream, &frame, received) == MIC_PROTOCOL_RESULT_FRAME);
    assert(frame.sequence == 10);
    assert(memcmp(received, second, sizeof(second)) == 0);

    uint8_t bad_crc[MIC_PROTOCOL_HEADER_SIZE + sizeof(payload)];
    memcpy(bad_crc, wire, sizeof(wire));
    bad_crc[22] ^= 0x80;
    mic_stream_t bad_stream;
    mic_stream_init(&bad_stream);
    assert(mic_stream_append(&bad_stream, bad_crc, sizeof(bad_crc)) == sizeof(bad_crc));
    unsigned invalid = 0;
    while (mic_stream_buffered(&bad_stream) != 0) {
        mic_protocol_result_t result = mic_stream_next(&bad_stream, &frame, received);
        if (result == MIC_PROTOCOL_RESULT_INVALID) {
            ++invalid;
        } else {
            assert(result == MIC_PROTOCOL_RESULT_NEED_MORE);
        }
    }
    assert(invalid > 0);
    assert(bad_stream.discarded_bytes == sizeof(bad_crc));
}

static void test_info_and_status_frames(void) {
    static const char info[] = "protocol=ai-passport-mic/1\nsample_rate=16000\nchannels=1\nbits=16\n";
    static const char pong[] = "pong=1\n";
    mic_protocol_frame_t info_frame = {
        .type = MIC_PROTOCOL_TYPE_INFO,
        .sequence = 1,
        .sample_rate_hz = 16000,
        .channels = 1,
        .bits_per_sample = 16,
        .payload_len = (uint16_t)(sizeof(info) - 1),
    };
    mic_protocol_frame_t status_frame = {
        .type = MIC_PROTOCOL_TYPE_STATUS,
        .sequence = 2,
        .payload_len = (uint16_t)(sizeof(pong) - 1),
    };
    uint8_t wire[256];
    size_t info_length = mic_protocol_encode(wire, sizeof(wire), &info_frame,
                                             (const uint8_t *)info);
    size_t status_length = mic_protocol_encode(wire + info_length,
                                               sizeof(wire) - info_length,
                                               &status_frame,
                                               (const uint8_t *)pong);
    assert(info_length != 0 && status_length != 0);
    size_t total = info_length + status_length;

    mic_stream_t stream;
    mic_stream_init(&stream);
    assert(mic_stream_append(&stream, wire, total) == total);
    uint8_t received[MIC_PROTOCOL_MAX_PAYLOAD];
    mic_protocol_frame_t frame;
    assert(mic_stream_next(&stream, &frame, received) == MIC_PROTOCOL_RESULT_FRAME);
    assert(frame.type == MIC_PROTOCOL_TYPE_INFO);
    assert(frame.payload_len == sizeof(info) - 1);
    assert(memcmp(received, info, sizeof(info) - 1) == 0);
    assert(mic_stream_next(&stream, &frame, received) == MIC_PROTOCOL_RESULT_FRAME);
    assert(frame.type == MIC_PROTOCOL_TYPE_STATUS);
    assert(frame.payload_len == sizeof(pong) - 1);
    assert(memcmp(received, pong, sizeof(pong) - 1) == 0);
}

int main(void) {
    test_complete_frame();
    test_partial_frames_one_byte_at_a_time();
    test_junk_resync_and_multiple_frames();
    test_corrupt_frame_rejected_then_resync();
    test_header_crc_and_truncated_tail();
    test_info_and_status_frames();
    puts("mic_stream tests passed");
    return 0;
}
