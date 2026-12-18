// AI Passport Microphone: a capture-and-transmit-only wired USB-C microphone.
//
// The ESP32-C3 sends framed 16 kHz PCM to the Mac helper over USB Serial/JTAG
// CDC. The OK button toggles mute. The Mac helper and Audio Server plug-in
// present the system virtual input.
#include "bsp_audio.h"
#include "bsp_battery.h"
#include "bsp_button.h"
#include "bsp_display.h"
#include "bsp_i2c.h"
#include "esp_err.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "mic_runtime.h"
#include "mic_transport_usb.h"
#include "mic_ui.h"

#define MIC_SAMPLE_RATE_HZ 16000
#define MIC_BITS_PER_SAMPLE 16
#define MIC_CHANNELS 1

static const char *TAG = "mic_app";

static void on_button(bsp_btn_t button, bsp_btn_ev_t event, void *user) {
    (void)user;
    // Runs in the shared button timer task: only publish lightweight requests.
    if (button != BSP_BTN_OK) return;
    if (event == BSP_BTN_CLICK) {
        mic_runtime_toggle_mute();
    } else if (event == BSP_BTN_LONG) {
        // The button component suppresses the single-click event after a long
        // press, so holding OK does not also toggle mute.
        mic_runtime_request_siri();
    }
}

static void battery_monitor_task(void *arg) {
    (void)arg;
    for (;;) {
        mic_runtime_set_battery_soc(bsp_battery_soc());
        vTaskDelay(pdMS_TO_TICKS(5000));
    }
}

void app_main(void) {
    ESP_LOGI(TAG, "AI Passport Microphone starting");
    mic_runtime_init();
    (void)bsp_i2c_init();

    bool ui_ok = false;
    if (bsp_display_init() == ESP_OK) {
        bsp_display_backlight(100);
        if (bsp_lvgl_init() != NULL && bsp_lvgl_lock(1000)) {
            ui_ok = (mic_ui_init() == ESP_OK);
            bsp_lvgl_unlock();
        }
    }
    if (!ui_ok) {
        ESP_LOGE(TAG, "UI unavailable; USB audio will still start if possible");
    }

    bool audio_ok = bsp_audio_init() == ESP_OK;
    if (audio_ok) {
        audio_ok = bsp_audio_set_format(MIC_SAMPLE_RATE_HZ,
                                        MIC_BITS_PER_SAMPLE,
                                        MIC_CHANNELS) == ESP_OK;
    }

    if (bsp_battery_init() == ESP_OK) {
        (void)xTaskCreate(battery_monitor_task, "mic_battery", 3072, NULL, 3, NULL);
    } else {
        mic_runtime_set_battery_soc(-1);
    }

    bool button_ok = bsp_button_init(on_button, NULL) == ESP_OK;
    if (!audio_ok || !button_ok) {
        ESP_LOGE(TAG, "microphone path unavailable: audio=%d button=%d",
                 audio_ok, button_ok);
        mic_runtime_set_link_state(MIC_LINK_ERROR);
        return;
    }

    if (mic_transport_usb_start() != ESP_OK) {
        mic_runtime_set_link_state(MIC_LINK_ERROR);
        ESP_LOGE(TAG, "USB microphone transport did not start");
    }
}
