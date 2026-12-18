#include "mic_runtime.h"

#include <stdatomic.h>
#include <stddef.h>

static atomic_bool s_muted;
static atomic_bool s_siri_requested;
static atomic_int s_link;
static atomic_int s_level;
static atomic_int s_battery;
static atomic_uint s_frames;
static atomic_uint s_overruns;

void mic_runtime_init(void) {
    atomic_store_explicit(&s_muted, false, memory_order_relaxed);
    atomic_store_explicit(&s_siri_requested, false, memory_order_relaxed);
    atomic_store_explicit(&s_link, MIC_LINK_WAITING, memory_order_relaxed);
    atomic_store_explicit(&s_level, 0, memory_order_relaxed);
    atomic_store_explicit(&s_battery, -1, memory_order_relaxed);
    atomic_store_explicit(&s_frames, 0, memory_order_relaxed);
    atomic_store_explicit(&s_overruns, 0, memory_order_relaxed);
}

bool mic_runtime_muted(void) {
    return atomic_load_explicit(&s_muted, memory_order_relaxed);
}

void mic_runtime_toggle_mute(void) {
    bool current = atomic_load_explicit(&s_muted, memory_order_relaxed);
    atomic_store_explicit(&s_muted, !current, memory_order_relaxed);
}

void mic_runtime_request_siri(void) {
    atomic_store_explicit(&s_siri_requested, true, memory_order_release);
}

bool mic_runtime_take_siri_request(void) {
    return atomic_exchange_explicit(&s_siri_requested, false,
                                    memory_order_acq_rel);
}

void mic_runtime_set_link_state(mic_link_state_t state) {
    atomic_store_explicit(&s_link, (int)state, memory_order_relaxed);
}

mic_link_state_t mic_runtime_link_state(void) {
    return (mic_link_state_t)atomic_load_explicit(&s_link, memory_order_relaxed);
}

void mic_runtime_set_level(uint16_t permille) {
    if (permille > 1000) permille = 1000;
    atomic_store_explicit(&s_level, (int)permille, memory_order_relaxed);
}

void mic_runtime_note_frame_sent(void) {
    atomic_fetch_add_explicit(&s_frames, 1, memory_order_relaxed);
}

void mic_runtime_note_overrun(void) {
    atomic_fetch_add_explicit(&s_overruns, 1, memory_order_relaxed);
}

void mic_runtime_set_battery_soc(int soc) {
    if (soc < 0 || soc > 100) soc = -1;
    atomic_store_explicit(&s_battery, soc, memory_order_relaxed);
}

void mic_runtime_snapshot(mic_runtime_snapshot_t *out) {
    if (!out) return;
    out->muted = atomic_load_explicit(&s_muted, memory_order_relaxed);
    out->link = (mic_link_state_t)atomic_load_explicit(&s_link, memory_order_relaxed);
    out->level_permille =
        (uint16_t)atomic_load_explicit(&s_level, memory_order_relaxed);
    out->battery_soc = atomic_load_explicit(&s_battery, memory_order_relaxed);
    out->frames_sent = atomic_load_explicit(&s_frames, memory_order_relaxed);
    out->overruns = atomic_load_explicit(&s_overruns, memory_order_relaxed);
}
