// Shared, allocation-free runtime state for the microphone application.
#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    MIC_LINK_WAITING = 0,
    MIC_LINK_READY,
    MIC_LINK_STREAMING,
    MIC_LINK_ERROR,
} mic_link_state_t;

typedef struct {
    bool muted;
    mic_link_state_t link;
    uint16_t level_permille;
    int battery_soc;
    uint32_t frames_sent;
    uint32_t overruns;
} mic_runtime_snapshot_t;

void mic_runtime_init(void);
bool mic_runtime_muted(void);
void mic_runtime_toggle_mute(void);
// The OK long-press publishes a one-shot Siri request for the USB task.
void mic_runtime_request_siri(void);
bool mic_runtime_take_siri_request(void);
void mic_runtime_set_link_state(mic_link_state_t state);
mic_link_state_t mic_runtime_link_state(void);
void mic_runtime_set_level(uint16_t permille);
void mic_runtime_note_frame_sent(void);
void mic_runtime_note_overrun(void);
void mic_runtime_set_battery_soc(int soc);
void mic_runtime_snapshot(mic_runtime_snapshot_t *out);
