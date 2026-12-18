#include "mic_receiver.h"
#include "mic_stream.h"
#include "pcm_resampler.h"

#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static audio_ring_t test_ring;
static pcm_resampler_t test_resampler;
static mic_receiver_t test_receiver;

static void fill_samples(int16_t *samples, size_t count, int16_t value) {
    for (size_t i = 0; i < count; ++i) {
        samples[i] = value;
    }
}

static size_t encode_audio(uint8_t *wire, size_t capacity, const int16_t *samples,
                           size_t count, uint32_t sequence, uint16_t flags) {
    uint8_t payload[MIC_PROTOCOL_MAX_PAYLOAD];
    assert(count * 2u <= sizeof(payload));
    for (size_t i = 0; i < count; ++i) {
        uint16_t raw = (uint16_t)samples[i];
        payload[i * 2u] = (uint8_t)(raw & 0xffu);
        payload[i * 2u + 1u] = (uint8_t)(raw >> 8);
    }
    mic_protocol_frame_t frame = {
        .type = MIC_PROTOCOL_TYPE_AUDIO,
        .sequence = sequence,
        .sample_index = sequence * (uint32_t)count,
        .sample_rate_hz = PCM_RESAMPLER_INPUT_RATE,
        .channels = 1,
        .bits_per_sample = 16,
        .flags = flags,
        .payload_len = (uint16_t)(count * 2u),
    };
    size_t length = mic_protocol_encode(wire, capacity, &frame, payload);
    assert(length == MIC_PROTOCOL_HEADER_SIZE + count * 2u);
    return length;
}

static void reset_receiver(void) {
    audio_ring_init(&test_ring);
    pcm_resampler_reset(&test_resampler);
    mic_receiver_init(&test_receiver, &test_ring, &test_resampler);
}

static void test_info_and_pong_parsing(void) {
    static const char info[] =
        "protocol=ai-passport-mic/1\n"
        "transport=usb-cdc\n"
        "sample_rate=16000\n"
        "channels=1\n"
        "bits=16\n";
    assert(mic_receiver_info_matches((const uint8_t *)info,
                                     (uint16_t)(sizeof(info) - 1)));

    static const char no_bits[] =
        "protocol=ai-passport-mic/1\nsample_rate=16000\nchannels=1\n";
    assert(!mic_receiver_info_matches((const uint8_t *)no_bits,
                                      (uint16_t)(sizeof(no_bits) - 1)));
    static const char wrong_rate[] =
        "protocol=ai-passport-mic/1\nsample_rate=48000\nchannels=1\nbits=16\n";
    assert(!mic_receiver_info_matches((const uint8_t *)wrong_rate,
                                      (uint16_t)(sizeof(wrong_rate) - 1)));

    static const char pong[] = "pong=1\r\n";
    mic_protocol_frame_t status = {
        .type = MIC_PROTOCOL_TYPE_STATUS,
        .payload_len = (uint16_t)(sizeof(pong) - 1),
    };
    assert(mic_receiver_is_pong(&status, (const uint8_t *)pong));
    assert(!mic_receiver_is_pong(&status, (const uint8_t *)"pong=0\n"));
    status.type = MIC_PROTOCOL_TYPE_INFO;
    assert(!mic_receiver_is_pong(&status, (const uint8_t *)pong));
    assert(mic_receiver_payload_has_line((const uint8_t *)pong,
                                         (uint16_t)(sizeof(pong) - 1), "pong=1"));
    static const char siri[] = "event=siri\n";
    assert(mic_receiver_payload_has_line((const uint8_t *)siri,
                                         (uint16_t)(sizeof(siri) - 1),
                                         "event=siri"));

}

static void test_notification_chunks_use_the_stream_parser(void) {
    reset_receiver();
    mic_stream_t stream;
    mic_stream_init(&stream);

    int16_t samples[320];
    uint8_t wire[2048];
    size_t wire_length = 0;
    fill_samples(samples, 320, 16384);
    wire_length += encode_audio(wire + wire_length, sizeof(wire) - wire_length,
                                samples, 320, 0, 0);
    fill_samples(samples, 320, 0);
    wire_length += encode_audio(wire + wire_length, sizeof(wire) - wire_length,
                                samples, 320, 1, 0);

    // These are deliberately not aligned to protocol-frame boundaries.
    const size_t chunk_sizes[] = { 7, 31, 5, 113, 1, 64, 19 };
    size_t offset = 0;
    size_t chunk_index = 0;
    while (offset < wire_length) {
        size_t chunk = chunk_sizes[chunk_index % (sizeof(chunk_sizes) / sizeof(chunk_sizes[0]))];
        if (chunk > wire_length - offset) {
            chunk = wire_length - offset;
        }
        assert(mic_stream_feed(&stream, wire + offset, chunk,
                               mic_receiver_frame_callback, &test_receiver) == 0);
        offset += chunk;
        ++chunk_index;
    }

    assert(test_receiver.audio_frames == 2);
    assert(test_receiver.input_samples == 640);
    assert(test_receiver.missing_frames == 0);
    assert(test_receiver.format_errors == 0);
    assert(test_receiver.silent_flags == 0);
    assert(test_receiver.overrun_flags == 0);

    float output[1920];
    audio_ring_read(&test_ring, output, 1920, 0);
    for (size_t i = 0; i < 960; ++i) {
        assert(output[i] == 0.5f);
    }
    assert(fabsf(output[960] - (0.5f * 2.0f / 3.0f)) < 1.0e-5f);
    assert(fabsf(output[961] - (0.5f / 3.0f)) < 1.0e-5f);
    assert(fabsf(output[962]) < 1.0e-5f);
    for (size_t i = 963; i < 1920; ++i) {
        assert(output[i] == 0.0f);
    }
    assert(atomic_load_explicit(&test_ring.underrun_frames,
                                memory_order_relaxed) == 0);
}

static void test_sequence_gaps_and_flags_reset_state(void) {
    reset_receiver();
    mic_stream_t stream;
    mic_stream_init(&stream);
    int16_t samples[320];
    fill_samples(samples, 320, 1000);
    uint8_t wire[MIC_PROTOCOL_HEADER_SIZE + 640];

    size_t length = encode_audio(wire, sizeof(wire), samples, 320, 10, 0);
    assert(mic_stream_feed(&stream, wire, length, mic_receiver_frame_callback,
                           &test_receiver) == 0);
    length = encode_audio(wire, sizeof(wire), samples, 320, 13, 0);
    assert(mic_stream_feed(&stream, wire, length, mic_receiver_frame_callback,
                           &test_receiver) == 0);
    assert(test_receiver.missing_frames == 2);
    assert(test_receiver.sequence_anomalies == 0);

    length = encode_audio(wire, sizeof(wire), samples, 320, 14,
                          MIC_PROTOCOL_FLAG_SILENT | MIC_PROTOCOL_FLAG_OVERRUN);
    assert(mic_stream_feed(&stream, wire, length, mic_receiver_frame_callback,
                           &test_receiver) == 0);
    assert(test_receiver.silent_flags == 1);
    assert(test_receiver.overrun_flags == 1);

    mic_receiver_begin_session(&test_receiver);
    assert(test_receiver.audio_frames == 0);
    assert(test_receiver.missing_frames == 0);
    assert(!test_receiver.have_sequence);

    uint8_t dummy[2] = { 0, 0 };
    mic_protocol_frame_t bad = {
        .type = MIC_PROTOCOL_TYPE_AUDIO,
        .sample_rate_hz = 16000,
        .channels = 2,
        .bits_per_sample = 16,
        .payload_len = 2,
    };
    mic_receiver_process_frame(&test_receiver, &bad, dummy);
    assert(test_receiver.format_errors == 1);
    assert(test_receiver.audio_frames == 0);
}

static void test_corrupt_frame_counts_as_discarded_bytes(void) {
    reset_receiver();
    mic_stream_t stream;
    mic_stream_init(&stream);
    int16_t samples[320];
    fill_samples(samples, 320, 2000);
    uint8_t wire[MIC_PROTOCOL_HEADER_SIZE + 640];
    size_t damaged_length = encode_audio(wire, sizeof(wire), samples, 320, 1, 0);
    wire[MIC_PROTOCOL_HEADER_SIZE + 10] ^= 0x01;

    uint8_t good[MIC_PROTOCOL_HEADER_SIZE + 640];
    size_t good_length = encode_audio(good, sizeof(good), samples, 320, 2, 0);
    uint8_t combined[2 * (MIC_PROTOCOL_HEADER_SIZE + 640)];
    memcpy(combined, wire, damaged_length);
    memcpy(combined + damaged_length, good, good_length);
    assert(mic_stream_feed(&stream, combined, damaged_length + good_length,
                           mic_receiver_frame_callback, &test_receiver) == 0);
    assert(test_receiver.audio_frames == 1);
    assert(test_receiver.missing_frames == 0);
    assert(stream.discarded_bytes >= damaged_length);
}

int main(void) {
    test_info_and_pong_parsing();
    test_notification_chunks_use_the_stream_parser();
    test_sequence_gaps_and_flags_reset_state();
    test_corrupt_frame_counts_as_discarded_bytes();
    puts("mic_receiver tests passed");
    return 0;
}
