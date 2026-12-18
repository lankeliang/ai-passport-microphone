#pragma once

#include "esp_err.h"

#include <stdbool.h>
#include <stddef.h>

// Build the dedicated microphone screen and register its refresh timer.
// Call from non-LVGL context while holding bsp_lvgl_lock().
esp_err_t mic_ui_init(void);

// Refresh the state text immediately from mic_runtime. Call while holding the
// LVGL lock.
void mic_ui_refresh_now(void);

// Write the current 240x320 RGB565 screen as consecutive top-to-bottom rows.
// The callback receives the frame in chunks and must return true for every
// chunk. Call while holding the LVGL lock. The display's normal flush path is
// reused, so no full-screen allocation is required.
typedef bool (*mic_ui_capture_write_t)(const void *data, size_t length,
                                        void *context);
bool mic_ui_capture_screen(mic_ui_capture_write_t write, void *context);
