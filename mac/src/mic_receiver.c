#include "mic_receiver.h"

#include <stdio.h>
#include <string.h>

#define MIC_RECEIVER_MAX_INPUT_SAMPLES (MIC_PROTOCOL_MAX_PAYLOAD / 2u)

static void mic_receiver_trim_line(char *line) {
    char *start = line;
    while (*start == ' ' || *start == '\t') {
        ++start;
    }
    size_t length = strlen(start);
    while (length > 0 &&
           (start[length - 1] == ' ' || start[length - 1] == '\t' ||
            start[length - 1] == '\r' || start[length - 1] == '\n')) {
        --length;
    }
    if (start != line) {
        memmove(line, start, length);
    }
    line[length] = '\0';
}

bool mic_receiver_payload_has_line(const uint8_t *payload, uint16_t payload_length,
                                   const char *wanted) {
    if (payload == NULL || payload_length == 0 ||
        payload_length > MIC_PROTOCOL_MAX_PAYLOAD || wanted == NULL) {
        return false;
    }
    char text[MIC_PROTOCOL_MAX_PAYLOAD + 1];
    memcpy(text, payload, payload_length);
    text[payload_length] = '\0';

    char *save = NULL;
    for (char *line = strtok_r(text, "\n", &save); line != NULL;
         line = strtok_r(NULL, "\n", &save)) {
        mic_receiver_trim_line(line);
        if (strcmp(line, wanted) == 0) {
            return true;
        }
    }
    return false;
}

bool mic_receiver_info_matches(const uint8_t *payload, uint16_t payload_length) {
    if (payload == NULL || payload_length == 0 ||
        payload_length > MIC_PROTOCOL_MAX_PAYLOAD) {
        return false;
    }
    char text[MIC_PROTOCOL_MAX_PAYLOAD + 1];
    memcpy(text, payload, payload_length);
    text[payload_length] = '\0';

    bool protocol = false;
    bool sample_rate = false;
    bool channels = false;
    bool bits = false;
    char *save = NULL;
    for (char *line = strtok_r(text, "\n", &save); line != NULL;
         line = strtok_r(NULL, "\n", &save)) {
        mic_receiver_trim_line(line);
        if (strcmp(line, "protocol=ai-passport-mic/1") == 0) {
            protocol = true;
        } else if (strcmp(line, "sample_rate=16000") == 0) {
            sample_rate = true;
        } else if (strcmp(line, "channels=1") == 0) {
            channels = true;
        } else if (strcmp(line, "bits=16") == 0) {
            bits = true;
        }
    }
    return protocol && sample_rate && channels && bits;
}

bool mic_receiver_is_pong(const mic_protocol_frame_t *frame, const uint8_t *payload) {
    return frame != NULL && frame->type == MIC_PROTOCOL_TYPE_STATUS &&
           mic_receiver_payload_has_line(payload, frame->payload_len, "pong=1");
}

void mic_receiver_begin_session(mic_receiver_t *receiver) {
    if (receiver == NULL) {
        return;
    }
    audio_ring_t *ring = receiver->ring;
    pcm_resampler_t *resampler = receiver->resampler;
    memset(receiver, 0, sizeof(*receiver));
    receiver->ring = ring;
    receiver->resampler = resampler;
    pcm_resampler_reset(resampler);
}

void mic_receiver_init(mic_receiver_t *receiver, audio_ring_t *ring,
                       pcm_resampler_t *resampler) {
    if (receiver == NULL) {
        return;
    }
    memset(receiver, 0, sizeof(*receiver));
    receiver->ring = ring;
    receiver->resampler = resampler;
    mic_receiver_begin_session(receiver);
}

static void mic_receiver_note_sequence(mic_receiver_t *receiver, uint32_t sequence) {
    if (!receiver->have_sequence) {
        receiver->have_sequence = true;
        receiver->last_sequence = sequence;
        return;
    }

    uint32_t expected = receiver->last_sequence + 1u;
    if (sequence != expected) {
        uint32_t delta = sequence - expected;
        if (delta != 0 && delta < 0x80000000u) {
            receiver->missing_frames += delta;
        } else {
            ++receiver->sequence_anomalies;
        }
        // Do not interpolate across a discontinuous pair of samples.
        pcm_resampler_reset(receiver->resampler);
    }
    receiver->last_sequence = sequence;
}

static void mic_receiver_process_audio_frame(mic_receiver_t *receiver,
                                             const mic_protocol_frame_t *frame,
                                             const uint8_t *payload) {
    if (frame->sample_rate_hz != PCM_RESAMPLER_INPUT_RATE ||
        frame->channels != 1 || frame->bits_per_sample != 16 ||
        (frame->payload_len & 1u) != 0 || frame->payload_len == 0 ||
        frame->payload_len > MIC_PROTOCOL_MAX_PAYLOAD) {
        ++receiver->format_errors;
        return;
    }

    size_t input_count = frame->payload_len / 2u;
    int16_t input[MIC_RECEIVER_MAX_INPUT_SAMPLES];
    for (size_t i = 0; i < input_count; ++i) {
        uint16_t raw = (uint16_t)payload[i * 2u] |
                       (uint16_t)((uint16_t)payload[i * 2u + 1u] << 8);
        input[i] = (raw & 0x8000u) != 0
                       ? (int16_t)((int32_t)raw - 65536)
                       : (int16_t)raw;
    }

    mic_receiver_note_sequence(receiver, frame->sequence);
    if ((frame->flags & MIC_PROTOCOL_FLAG_SILENT) != 0) {
        ++receiver->silent_flags;
    }
    if ((frame->flags & MIC_PROTOCOL_FLAG_OVERRUN) != 0) {
        ++receiver->overrun_flags;
    }

    float output[MIC_RECEIVER_MAX_INPUT_SAMPLES * PCM_RESAMPLER_FACTOR];
    size_t output_count = pcm_resampler_process(
        receiver->resampler, input, input_count, output,
        sizeof(output) / sizeof(output[0]));
    if (output_count != input_count * PCM_RESAMPLER_FACTOR) {
        ++receiver->format_errors;
        return;
    }
    audio_ring_write(receiver->ring, output, (uint32_t)output_count);
    ++receiver->audio_frames;
    receiver->input_samples += input_count;
}

void mic_receiver_process_frame(mic_receiver_t *receiver,
                                const mic_protocol_frame_t *frame,
                                const uint8_t *payload) {
    if (receiver == NULL || frame == NULL || payload == NULL) {
        return;
    }
    if (frame->type == MIC_PROTOCOL_TYPE_AUDIO) {
        mic_receiver_process_audio_frame(receiver, frame, payload);
    }
}

int mic_receiver_frame_callback(const mic_protocol_frame_t *frame,
                                const uint8_t *payload, void *context) {
    mic_receiver_process_frame((mic_receiver_t *)context, frame, payload);
    return 0;
}

void mic_receiver_print_stats(const mic_receiver_t *receiver,
                              uint64_t discarded_bytes, const audio_ring_t *ring) {
    if (receiver == NULL || ring == NULL) {
        return;
    }
    unsigned long long dropped_new = (unsigned long long)atomic_load_explicit(
        &ring->dropped_new, memory_order_relaxed);
    unsigned long long dropped_old = (unsigned long long)atomic_load_explicit(
        &ring->dropped_old, memory_order_relaxed);
    unsigned long long underrun = (unsigned long long)atomic_load_explicit(
        &ring->underrun_frames, memory_order_relaxed);
    unsigned long long output = (unsigned long long)atomic_load_explicit(
        &ring->output_frames, memory_order_relaxed);
    fprintf(stderr,
            "stats: frames=%llu samples=%llu missing_frames=%llu "
            "seq_anomalies=%llu overrun_flags=%llu silent_flags=%llu "
            "format_errors=%llu discarded_bytes=%llu ring_dropped_new=%llu "
            "ring_dropped_old=%llu underrun_frames=%llu output_frames=%llu\n",
            (unsigned long long)receiver->audio_frames,
            (unsigned long long)receiver->input_samples,
            (unsigned long long)receiver->missing_frames,
            (unsigned long long)receiver->sequence_anomalies,
            (unsigned long long)receiver->overrun_flags,
            (unsigned long long)receiver->silent_flags,
            (unsigned long long)receiver->format_errors,
            (unsigned long long)discarded_bytes,
            dropped_new, dropped_old, underrun, output);
}
