#include "mic_protocol.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

int main(void) {
    static const uint8_t crc_vector[] = "123456789";
    assert(mic_protocol_crc16(crc_vector, sizeof(crc_vector) - 1) == 0x29B1U);

    int16_t samples[320];
    for (size_t i = 0; i < 320; ++i) samples[i] = (int16_t)(i * 17 - 2700);
    uint8_t wire[MIC_PROTOCOL_HEADER_SIZE + sizeof(samples)];
    mic_protocol_frame_t sent = {
        .type = MIC_PROTOCOL_TYPE_AUDIO,
        .sequence = 0x11223344U,
        .sample_index = 0xA1B2C3D4U,
        .sample_rate_hz = 16000U,
        .channels = 1,
        .bits_per_sample = 16,
        .flags = MIC_PROTOCOL_FLAG_OVERRUN,
        .payload_len = (uint16_t)sizeof(samples),
    };
    assert(mic_protocol_encode(wire, sizeof(wire), &sent, (const uint8_t *)samples) ==
           sizeof(wire));

    mic_protocol_frame_t parsed;
    const uint8_t *payload = NULL;
    size_t consumed = 0;
    assert(mic_protocol_parse(wire, sizeof(wire), &parsed, &payload, &consumed) ==
           MIC_PROTOCOL_RESULT_FRAME);
    assert(consumed == sizeof(wire));
    assert(parsed.type == sent.type);
    assert(parsed.sequence == sent.sequence);
    assert(parsed.sample_index == sent.sample_index);
    assert(parsed.sample_rate_hz == sent.sample_rate_hz);
    assert(parsed.channels == sent.channels);
    assert(parsed.bits_per_sample == sent.bits_per_sample);
    assert(parsed.flags == sent.flags);
    assert(parsed.payload_len == sent.payload_len);
    assert(payload == wire + MIC_PROTOCOL_HEADER_SIZE);
    assert(memcmp(payload, samples, sizeof(samples)) == 0);

    // A short read waits for the remaining bytes without consuming anything.
    for (size_t cut = 1; cut < sizeof(wire); cut += 37) {
        consumed = 99;
        assert(mic_protocol_parse(wire, cut, &parsed, &payload, &consumed) ==
               MIC_PROTOCOL_RESULT_NEED_MORE);
        assert(consumed == 0);
    }

    // Corrupt payload and corrupt header CRC are both rejected and advance one
    // byte so a streaming receiver can resynchronise on the next magic pair.
    uint8_t damaged[sizeof(wire)];
    memcpy(damaged, wire, sizeof(wire));
    damaged[100] ^= 0x40;
    assert(mic_protocol_parse(damaged, sizeof(damaged), &parsed, &payload, &consumed) ==
           MIC_PROTOCOL_RESULT_INVALID);
    assert(consumed == 1);
    memcpy(damaged, wire, sizeof(wire));
    damaged[22] ^= 1;
    assert(mic_protocol_parse(damaged, sizeof(damaged), &parsed, &payload, &consumed) ==
           MIC_PROTOCOL_RESULT_INVALID);
    assert(consumed == 1);

    // Junk before a valid frame is skipped one byte at a time.
    uint8_t stream[32 + sizeof(wire)];
    memset(stream, 0x33, 32);
    memcpy(stream + 32, wire, sizeof(wire));
    size_t offset = 0;
    for (;;) {
        mic_protocol_result_t result =
            mic_protocol_parse(stream + offset, sizeof(stream) - offset,
                               &parsed, &payload, &consumed);
        if (result == MIC_PROTOCOL_RESULT_FRAME) break;
        assert(result == MIC_PROTOCOL_RESULT_INVALID);
        assert(consumed == 1);
        offset += consumed;
        assert(offset < sizeof(stream));
    }
    assert(offset == 32);
    assert(consumed == sizeof(wire));

    // INFO text is framed with the same header.
    static const char info[] = "protocol=ai-passport-mic/1\nsample_rate=16000\n";
    mic_protocol_frame_t text = {
        .type = MIC_PROTOCOL_TYPE_INFO,
        .sample_rate_hz = 16000,
        .channels = 1,
        .bits_per_sample = 16,
        .payload_len = (uint16_t)(sizeof(info) - 1),
    };
    uint8_t text_wire[128];
    assert(mic_protocol_encode(text_wire, sizeof(text_wire), &text,
                               (const uint8_t *)info) ==
           MIC_PROTOCOL_HEADER_SIZE + sizeof(info) - 1);
    assert(mic_protocol_parse(text_wire, MIC_PROTOCOL_HEADER_SIZE + sizeof(info) - 1,
                              &parsed, &payload, &consumed) ==
           MIC_PROTOCOL_RESULT_FRAME);
    assert(parsed.type == MIC_PROTOCOL_TYPE_INFO);
    assert(parsed.payload_len == sizeof(info) - 1);
    assert(memcmp(payload, info, sizeof(info) - 1) == 0);

    // Bad format fields and undersized buffers are rejected before transmission.
    sent.channels = 2;
    assert(mic_protocol_encode(wire, sizeof(wire), &sent, (const uint8_t *)samples) == 0);
    sent.channels = 1;
    sent.payload_len = 0;
    assert(mic_protocol_encode(wire, sizeof(wire), &sent, (const uint8_t *)samples) == 0);
    sent.payload_len = 642;
    assert(mic_protocol_encode(wire, sizeof(wire), &sent, (const uint8_t *)samples) == 0);
    sent.payload_len = (uint16_t)sizeof(samples);
    assert(mic_protocol_encode(wire, sizeof(wire) - 1, &sent, (const uint8_t *)samples) == 0);

    puts("mic protocol tests passed");
    return 0;
}
