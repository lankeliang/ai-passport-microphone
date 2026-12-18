#include "mic_transport_usb.h"

#include "bsp_audio.h"
#include "bsp_display.h"
#include "mic_protocol.h"
#include "mic_runtime.h"
#include "mic_ui.h"

#include "driver/usb_serial_jtag.h"
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lvgl.h"

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define MIC_SAMPLE_RATE_HZ 16000U
#define MIC_SAMPLES_PER_FRAME 320U
#define MIC_PCM_BYTES (MIC_SAMPLES_PER_FRAME * sizeof(int16_t))
#define MIC_FRAME_BYTES (MIC_PROTOCOL_HEADER_SIZE + MIC_PCM_BYTES)
#define MIC_COMMAND_MAX 64U
#define MIC_USB_WRITE_TIMEOUT_TICKS pdMS_TO_TICKS(20)
#define MIC_USB_IDLE_POLL_TICKS pdMS_TO_TICKS(50)

static const char INFO_TEXT[] =
    "protocol=ai-passport-mic/1\n"
    "name=AI Passport Microphone\n"
    "firmware=0.1.0\n"
    "transport=usb-cdc\n"
    "sample_rate=16000\n"
    "channels=1\n"
    "bits=16\n"
    "frame_samples=320\n"
    "frame_bytes=640\n";

static uint8_t s_frame[MIC_FRAME_BYTES];
static uint8_t s_pcm[MIC_PCM_BYTES];
static bool s_streaming;
static uint32_t s_sequence;
static uint32_t s_sample_index;
static uint8_t s_warmup_frames;
static bool s_overrun_pending;
static bool s_started;

static void stop_streaming(mic_link_state_t next_state);

static bool write_all(const uint8_t *data, size_t length, TickType_t timeout) {
    // usb_serial_jtag_write_bytes() can accept a prefix when the TX ring is full.
    // Retry that prefix briefly so one host stall does not corrupt every frame.
    size_t offset = 0;
    TickType_t deadline = xTaskGetTickCount() + timeout;
    while (offset < length) {
        TickType_t remaining = deadline - xTaskGetTickCount();
        if ((int32_t)remaining <= 0) return false;
        int written = usb_serial_jtag_write_bytes(data + offset, length - offset,
                                                  remaining);
        if (written <= 0) return false;
        offset += (size_t)written;
    }
    return true;
}

static bool send_text_frame(uint8_t type, const char *text) {
    size_t text_len = strlen(text);
    if (text_len == 0 || text_len > MIC_PROTOCOL_MAX_PAYLOAD) return false;
    mic_protocol_frame_t frame = {
        .type = type,
        .sequence = s_sequence,
        .sample_index = s_sample_index,
        .sample_rate_hz = MIC_SAMPLE_RATE_HZ,
        .channels = 1,
        .bits_per_sample = 16,
        .flags = 0,
        .payload_len = (uint16_t)text_len,
    };
    size_t total = mic_protocol_encode(s_frame, sizeof(s_frame), &frame,
                                       (const uint8_t *)text);
    if (total == 0) return false;
    return write_all(s_frame, total, MIC_USB_WRITE_TIMEOUT_TICKS);
}

static bool screenshot_write(const void *data, size_t length, void *context) {
    (void)context;
    return write_all((const uint8_t *)data, length, pdMS_TO_TICKS(2000));
}

static bool send_screenshot(void) {
    // A screenshot is available when the link is idle. If a helper died without
    // its best-effort STOP being processed, end that local stream here so the
    // reply is the only thing on the CDC port.
    if (s_streaming) stop_streaming(MIC_LINK_READY);

    if (!bsp_lvgl_lock(2000)) return false;
    mic_ui_refresh_now();
    char header[80];
    int written = snprintf(header, sizeof(header),
                           "FAP_SCREENSHOT_V1 240 320 RGB565LE 153600\n");
    bool ok = written > 0 && (size_t)written < sizeof(header) &&
              write_all((const uint8_t *)header, (size_t)written,
                        pdMS_TO_TICKS(1000)) &&
              mic_ui_capture_screen(screenshot_write, NULL);
    bsp_lvgl_unlock();
    return ok;
}

static uint16_t pcm_level_permille(const uint8_t *pcm, size_t byte_count) {
    // 16-bit mono little-endian PCM. dBFS is mapped from -60..-12 dB to 0..1000.
    const uint8_t *p = pcm;
    uint64_t sum_squares = 0;
    size_t samples = byte_count / 2;
    for (size_t i = 0; i < samples; ++i) {
        int16_t sample = (int16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
        int32_t value = sample;
        sum_squares += (uint64_t)(value * value);
        p += 2;
    }
    if (samples == 0) return 0;
    float rms = sqrtf((float)sum_squares / (float)samples);
    float dbfs = 20.0f * log10f((rms / 32768.0f) + 1.0e-7f);
    float scaled = (dbfs + 60.0f) * (1000.0f / 48.0f);
    if (scaled <= 0.0f) return 0;
    if (scaled >= 1000.0f) return 1000;
    return (uint16_t)(scaled + 0.5f);
}

static void stop_streaming(mic_link_state_t next_state) {
    s_streaming = false;
    s_warmup_frames = 0;
    // RAM-only buffers are cleared on session stop for the no-recording
    // guarantee; the USB hardware ring is drained/discarded by the reconnecting host.
    memset(s_pcm, 0, sizeof(s_pcm));
    memset(s_frame, 0, sizeof(s_frame));
    mic_runtime_set_level(0);
    mic_runtime_set_link_state(next_state);
}

static void start_streaming(void) {
    s_sequence = 0;
    s_sample_index = 0;
    s_overrun_pending = false;
    // The I2S RX DMA can hold audio captured while the host was idle. Read and
    // discard a few frames before sending so the Mac never receives stale audio.
    s_warmup_frames = 3;
    s_streaming = true;
    mic_runtime_set_link_state(MIC_LINK_STREAMING);
}

static void handle_command(const char *command) {
    if (strcmp(command, "HELLO") == 0) {
        if (!s_streaming && mic_runtime_link_state() == MIC_LINK_WAITING) {
            mic_runtime_set_link_state(MIC_LINK_READY);
        }
        (void)send_text_frame(MIC_PROTOCOL_TYPE_INFO, INFO_TEXT);
    } else if (strcmp(command, "START") == 0) {
        start_streaming();
    } else if (strcmp(command, "STOP") == 0) {
        stop_streaming(MIC_LINK_READY);
    } else if (strcmp(command, "PING") == 0) {
        (void)send_text_frame(MIC_PROTOCOL_TYPE_STATUS, "pong=1\n");
    } else if (strcmp(command, "FAP_SCREENSHOT_V1") == 0) {
        (void)send_screenshot();
    } else if (strcmp(command, "STATUS") == 0) {
        char status[96];
        int written = snprintf(status, sizeof(status),
                               "muted=%d\nstreaming=%d\nsequence=%u\n",
                               mic_runtime_muted() ? 1 : 0, s_streaming ? 1 : 0,
                               (unsigned)s_sequence);
        if (written > 0 && (size_t)written < sizeof(status)) {
            (void)send_text_frame(MIC_PROTOCOL_TYPE_STATUS, status);
        }
    }
}

static void consume_commands(const uint8_t *bytes, int count, char *line,
                             size_t *line_len) {
    for (int i = 0; i < count; ++i) {
        char ch = (char)bytes[i];
        if (ch == '\r' || ch == '\n') {
            if (*line_len > 0) {
                line[*line_len] = '\0';
                handle_command(line);
                *line_len = 0;
            }
        } else if (*line_len + 1 < MIC_COMMAND_MAX) {
            line[(*line_len)++] = ch;
        } else {
            // An overlong line is not a valid control command. Drop it until
            // the next terminator instead of interpreting a suffix.
            *line_len = 0;
        }
    }
}

// Commands are text lines and may arrive split across reads. Keep the partial
// line in the task loop so a fragmented "STOP" is still honoured.
static char s_command_line[MIC_COMMAND_MAX];
static size_t s_command_len;

static void drain_commands(bool wait) {
    uint8_t command_bytes[32];
    int count = usb_serial_jtag_read_bytes(command_bytes, sizeof(command_bytes),
                                           wait ? MIC_USB_IDLE_POLL_TICKS : 0);
    if (count > 0) {
        consume_commands(command_bytes, count, s_command_line, &s_command_len);
    }
}

static void audio_task(void *arg) {
    (void)arg;
    for (;;) {
        if (!usb_serial_jtag_is_connected()) {
            if (s_streaming) stop_streaming(MIC_LINK_READY);
            s_command_len = 0;
            mic_runtime_set_link_state(MIC_LINK_WAITING);
            vTaskDelay(pdMS_TO_TICKS(100));
            continue;
        }

        if (mic_runtime_take_siri_request()) {
            (void)send_text_frame(MIC_PROTOCOL_TYPE_STATUS, "event=siri\n");
        }

        if (!s_streaming) {
            drain_commands(true);
            continue;
        }

        esp_err_t read_result = bsp_audio_read(s_pcm, sizeof(s_pcm));
        if (read_result != ESP_OK) {
            stop_streaming(MIC_LINK_ERROR);
            vTaskDelay(pdMS_TO_TICKS(200));
            continue;
        }
        if (s_warmup_frames > 0) {
            s_warmup_frames--;
            continue;
        }

        bool muted = mic_runtime_muted();
        uint16_t flags = muted ? MIC_PROTOCOL_FLAG_SILENT : 0;
        if (s_overrun_pending) flags |= MIC_PROTOCOL_FLAG_OVERRUN;
        if (muted) {
            memset(s_pcm, 0, sizeof(s_pcm));
            mic_runtime_set_level(0);
        } else {
            mic_runtime_set_level(pcm_level_permille(s_pcm, sizeof(s_pcm)));
        }

        mic_protocol_frame_t frame = {
            .type = MIC_PROTOCOL_TYPE_AUDIO,
            .sequence = s_sequence++,
            .sample_index = s_sample_index,
            .sample_rate_hz = MIC_SAMPLE_RATE_HZ,
            .channels = 1,
            .bits_per_sample = 16,
            .flags = flags,
            .payload_len = (uint16_t)sizeof(s_pcm),
        };
        size_t total = mic_protocol_encode(s_frame, sizeof(s_frame), &frame, s_pcm);
        if (total == 0) {
            mic_runtime_note_overrun();
            stop_streaming(MIC_LINK_ERROR);
            continue;
        }
        if (write_all(s_frame, total, MIC_USB_WRITE_TIMEOUT_TICKS)) {
            s_overrun_pending = false;
            mic_runtime_note_frame_sent();
        } else {
            // A temporarily absent reader must not prevent the command channel
            // from working. Drop this frame, count it, and keep the session so
            // it can resume when the Mac opens the port and drains the USB ring.
            s_overrun_pending = true;
            mic_runtime_note_overrun();
        }
        s_sample_index += MIC_SAMPLES_PER_FRAME;
        drain_commands(false);
    }
}

esp_err_t mic_transport_usb_start(void) {
    if (s_started) return ESP_OK;
    if (!usb_serial_jtag_is_driver_installed()) {
        usb_serial_jtag_driver_config_t config = {
            .tx_buffer_size = 4096,
            .rx_buffer_size = 256,
        };
        esp_err_t err = usb_serial_jtag_driver_install(&config);
        if (err != ESP_OK) {
            mic_runtime_set_link_state(MIC_LINK_ERROR);
            return err;
        }
    }
    s_streaming = false;
    s_command_len = 0;
    if (xTaskCreate(audio_task, "mic_usb", 4096, NULL, 6, NULL) != pdPASS) {
        mic_runtime_set_link_state(MIC_LINK_ERROR);
        return ESP_ERR_NO_MEM;
    }
    s_started = true;
    mic_runtime_set_link_state(MIC_LINK_WAITING);
    return ESP_OK;
}
