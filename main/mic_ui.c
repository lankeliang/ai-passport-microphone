#include "mic_ui.h"

#include "lvgl.h"
#include "mic_runtime.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

// Warm amber glass palette derived from the supplied dark/orange reference.
#define MIC_UI_BG_TOP 0x2B150B
#define MIC_UI_BG_BOTTOM 0x060403
#define MIC_UI_GLASS_TOP 0x3A2117
#define MIC_UI_GLASS_BOTTOM 0x170E0B
#define MIC_UI_GLASS_WARM 0x572313
#define MIC_UI_BORDER 0xC77A4E
#define MIC_UI_TEXT 0xFFF5EA
#define MIC_UI_MUTED_TEXT 0xC7A792
#define MIC_UI_ACCENT 0xFF7A2D
#define MIC_UI_ACCENT_HOT 0xFFA953
#define MIC_UI_ACCENT_DEEP 0xA23612
#define MIC_UI_BAR_OFF 0x3D281D
#define MIC_UI_AMBER 0xFFC078
#define MIC_UI_RED 0xFF6D5D

#define MIC_UI_BAR_COUNT 18
#define MIC_UI_BAR_WIDTH 6
#define MIC_UI_BAR_GAP 4
#define MIC_UI_BAR_BASELINE 114

static lv_obj_t *s_screen;
static lv_obj_t *s_status_card;
static lv_obj_t *s_status_dot;
static lv_obj_t *s_status_label;
static lv_obj_t *s_detail_label;
static lv_obj_t *s_accent_line;
static lv_obj_t *s_battery_label;
static lv_obj_t *s_bars[MIC_UI_BAR_COUNT];
static lv_timer_t *s_timer;

static uint32_t s_last_accent;
static int s_last_battery = -2;
static int s_smoothed_level;
static mic_link_state_t s_last_link = (mic_link_state_t)-1;
static bool s_last_muted;
static char s_last_status[24];
static char s_last_detail[40];

static bool (*s_capture_write)(const void *data, size_t length, void *context);
static void *s_capture_context;
static bool s_capture_active;
static bool s_capture_failed;
static bool s_capture_cb_added;
static int32_t s_capture_expected_y;
static size_t s_capture_bytes;

static lv_obj_t *add_label(lv_obj_t *parent, const char *text, int x, int y,
                           const lv_font_t *font, uint32_t colour) {
    lv_obj_t *label = lv_label_create(parent);
    lv_label_set_text(label, text);
    lv_obj_set_pos(label, x, y);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(colour), 0);
    return label;
}

static void remove_scrollbar(lv_obj_t *obj) {
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_CLICKABLE);
}

static lv_obj_t *add_glass_panel(lv_obj_t *parent, int x, int y, int w, int h,
                                 int radius, bool glow) {
    lv_obj_t *panel = lv_obj_create(parent);
    lv_obj_remove_style_all(panel);
    lv_obj_set_pos(panel, x, y);
    lv_obj_set_size(panel, w, h);
    lv_obj_set_style_radius(panel, radius, 0);
    lv_obj_set_style_bg_opa(panel, LV_OPA_90, 0);
    lv_obj_set_style_bg_color(panel, lv_color_hex(MIC_UI_GLASS_TOP), 0);
    lv_obj_set_style_bg_grad_color(panel, lv_color_hex(MIC_UI_GLASS_BOTTOM), 0);
    lv_obj_set_style_bg_grad_dir(panel, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_border_width(panel, 1, 0);
    lv_obj_set_style_border_color(panel, lv_color_hex(MIC_UI_BORDER), 0);
    lv_obj_set_style_border_opa(panel, glow ? LV_OPA_40 : LV_OPA_20, 0);
    lv_obj_set_style_pad_all(panel, 0, 0);
    remove_scrollbar(panel);
    return panel;
}

static lv_obj_t *add_glow(lv_obj_t *parent, int x, int y, int size,
                          uint32_t colour, lv_opa_t fill_opa, int blur) {
    lv_obj_t *glow = lv_obj_create(parent);
    lv_obj_remove_style_all(glow);
    lv_obj_set_pos(glow, x, y);
    lv_obj_set_size(glow, size, size);
    lv_obj_set_style_radius(glow, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(glow, lv_color_hex(colour), 0);
    lv_obj_set_style_bg_opa(glow, fill_opa, 0);
    (void)blur;
    remove_scrollbar(glow);
    return glow;
}

static void add_highlight(lv_obj_t *parent, int x, int y, int width) {
    lv_obj_t *line = lv_obj_create(parent);
    lv_obj_remove_style_all(line);
    lv_obj_set_pos(line, x, y);
    lv_obj_set_size(line, width, 1);
    lv_obj_set_style_radius(line, 1, 0);
    lv_obj_set_style_bg_color(line, lv_color_hex(MIC_UI_ACCENT_HOT), 0);
    lv_obj_set_style_bg_opa(line, LV_OPA_30, 0);
    remove_scrollbar(line);
}

static void set_status(const mic_runtime_snapshot_t *snap, const char **title,
                       const char **detail, uint32_t *accent) {
    if (snap->muted) {
        *title = "MUTED";
        *detail = "MIC PAUSED / SILENT";
        *accent = MIC_UI_AMBER;
        return;
    }
    switch (snap->link) {
        case MIC_LINK_READY:
            *title = "LINKED";
            *detail = "STARTING STREAM...";
            *accent = MIC_UI_ACCENT_HOT;
            break;
        case MIC_LINK_STREAMING:
            *title = "LIVE";
            *detail = "STREAMING TO MAC";
            *accent = MIC_UI_ACCENT;
            break;
        case MIC_LINK_ERROR:
            *title = "ERROR";
            *detail = "AUDIO PATH UNAVAILABLE";
            *accent = MIC_UI_RED;
            break;
        case MIC_LINK_WAITING:
        default:
            *title = "READY";
            *detail = "CONNECT USB-C TO MAC";
            *accent = MIC_UI_ACCENT_HOT;
            break;
    }
}

static void update_meter(uint16_t permille, uint32_t accent) {
    // Smooth at the UI refresh rate so the glow meter remains readable without
    // adding latency to the audio path.
    s_smoothed_level = (s_smoothed_level * 2 + (int)permille + 1) / 3;
    int active = (s_smoothed_level * MIC_UI_BAR_COUNT + 999) / 1000;
    if (permille == 0) active = 0;
    for (int i = 0; i < MIC_UI_BAR_COUNT; ++i) {
        int height = (i < active)
                         ? (6 + (i * 18) / (MIC_UI_BAR_COUNT - 1))
                         : 4;
        lv_obj_set_height(s_bars[i], height);
        lv_obj_set_y(s_bars[i], MIC_UI_BAR_BASELINE - height);
        uint32_t colour = (i < active)
                              ? ((i >= MIC_UI_BAR_COUNT - 3) ? MIC_UI_AMBER : accent)
                              : MIC_UI_BAR_OFF;
        lv_obj_set_style_bg_color(s_bars[i], lv_color_hex(colour), 0);
    }
}

static void ui_timer(lv_timer_t *timer) {
    (void)timer;
    mic_runtime_snapshot_t snap;
    mic_runtime_snapshot(&snap);

    const char *title = "";
    const char *detail = "";
    uint32_t accent = MIC_UI_ACCENT_HOT;
    set_status(&snap, &title, &detail, &accent);

    if (strcmp(s_last_status, title) != 0) {
        lv_label_set_text(s_status_label, title);
        snprintf(s_last_status, sizeof(s_last_status), "%s", title);
    }
    if (strcmp(s_last_detail, detail) != 0) {
        lv_label_set_text(s_detail_label, detail);
        snprintf(s_last_detail, sizeof(s_last_detail), "%s", detail);
    }
    if (accent != s_last_accent || s_last_link != snap.link ||
        s_last_muted != snap.muted) {
        lv_obj_set_style_bg_color(s_status_dot, lv_color_hex(accent), 0);
        lv_obj_set_style_bg_color(s_accent_line, lv_color_hex(accent), 0);
        lv_obj_set_style_border_color(s_status_card, lv_color_hex(accent), 0);
        s_last_accent = accent;
        s_last_link = snap.link;
        s_last_muted = snap.muted;
    }
    if (snap.battery_soc != s_last_battery) {
        if (snap.battery_soc >= 0 && snap.battery_soc <= 100) {
            char battery[16];
            snprintf(battery, sizeof(battery), "BAT %d%%", snap.battery_soc);
            lv_label_set_text(s_battery_label, battery);
        } else {
            lv_label_set_text(s_battery_label, "BAT --");
        }
        s_last_battery = snap.battery_soc;
    }
    update_meter(snap.level_permille, accent);
}

static void capture_flush_event(lv_event_t *event) {
    if (!s_capture_active || s_capture_failed) return;
    lv_display_t *disp = lv_event_get_target(event);
    const lv_area_t *area = lv_event_get_param(event);
    lv_draw_buf_t *buffer =
        disp ? lv_display_get_buf_active(disp) : NULL;
    int32_t width = area ? lv_area_get_width(area) : 0;
    int32_t height = area ? lv_area_get_height(area) : 0;
    if (disp == NULL || area == NULL || buffer == NULL || buffer->data == NULL ||
        lv_display_get_color_format(disp) != LV_COLOR_FORMAT_RGB565 ||
        width != 240 || height <= 0 || area->x1 != 0 ||
        area->y1 != s_capture_expected_y ||
        buffer->header.stride < (uint32_t)width * 2u) {
        s_capture_failed = true;
        return;
    }
    for (int32_t row = 0; row < height; ++row) {
        const uint8_t *pixels =
            buffer->data + (size_t)row * buffer->header.stride;
        if (!s_capture_write(pixels, (size_t)width * 2u, s_capture_context)) {
            s_capture_failed = true;
            return;
        }
        s_capture_bytes += (size_t)width * 2u;
    }
    s_capture_expected_y = area->y2 + 1;
}

void mic_ui_refresh_now(void) {
    if (s_timer != NULL) ui_timer(s_timer);
}

bool mic_ui_capture_screen(mic_ui_capture_write_t write, void *context) {
    if (write == NULL || s_screen == NULL) return false;
    lv_display_t *disp = lv_obj_get_display(s_screen);
    if (disp == NULL ||
        lv_display_get_horizontal_resolution(disp) != 240 ||
        lv_display_get_vertical_resolution(disp) != 320 ||
        lv_display_get_color_format(disp) != LV_COLOR_FORMAT_RGB565) {
        return false;
    }
    if (!s_capture_cb_added) {
        lv_display_add_event_cb(disp, capture_flush_event,
                                LV_EVENT_FLUSH_START, NULL);
        s_capture_cb_added = true;
    }

    s_capture_write = write;
    s_capture_context = context;
    s_capture_active = true;
    s_capture_failed = false;
    s_capture_expected_y = 0;
    s_capture_bytes = 0;

    lv_obj_invalidate(s_screen);
    lv_refr_now(disp);

    bool ok = !s_capture_failed && s_capture_expected_y == 320 &&
              s_capture_bytes == 240u * 320u * 2u;
    s_capture_active = false;
    s_capture_write = NULL;
    s_capture_context = NULL;
    return ok;
}

esp_err_t mic_ui_init(void) {
    s_screen = lv_obj_create(NULL);
    if (!s_screen) return ESP_ERR_NO_MEM;
    lv_obj_remove_style_all(s_screen);
    lv_obj_set_style_bg_color(s_screen, lv_color_hex(MIC_UI_BG_TOP), 0);
    lv_obj_set_style_bg_grad_color(s_screen, lv_color_hex(MIC_UI_BG_BOTTOM), 0);
    lv_obj_set_style_bg_grad_dir(s_screen, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_bg_opa(s_screen, LV_OPA_COVER, 0);
    remove_scrollbar(s_screen);

    // Soft amber light leaks behind the glass, echoing the supplied reference.
    add_glow(s_screen, 74, -106, 232, MIC_UI_ACCENT, 10, 0);
    add_glow(s_screen, 96, -84, 188, MIC_UI_ACCENT, 10, 0);
    add_glow(s_screen, 116, -64, 148, MIC_UI_ACCENT_HOT, 12, 0);
    add_glow(s_screen, 135, -43, 108, MIC_UI_ACCENT_HOT, 14, 0);
    add_glow(s_screen, -82, 178, 226, MIC_UI_ACCENT_DEEP, 12, 0);
    add_glow(s_screen, -55, 195, 174, MIC_UI_ACCENT_DEEP, 12, 0);
    add_glow(s_screen, -30, 213, 124, MIC_UI_ACCENT, 14, 0);

    add_label(s_screen, "AI PASSPORT", 18, 14, &lv_font_montserrat_14,
              MIC_UI_ACCENT_HOT);
    s_battery_label = add_label(s_screen, "BAT --", 153, 17,
                                &lv_font_montserrat_14, MIC_UI_MUTED_TEXT);
    lv_obj_set_width(s_battery_label, 69);
    lv_obj_set_style_text_align(s_battery_label, LV_TEXT_ALIGN_RIGHT, 0);

    lv_obj_t *title = add_label(s_screen, "Microphone", 0, 38,
                                &lv_font_montserrat_28, MIC_UI_TEXT);
    lv_obj_set_width(title, 240);
    lv_obj_set_style_text_align(title, LV_TEXT_ALIGN_CENTER, 0);

    lv_obj_t *wire = add_label(s_screen, "WIRED USB-C MIC", 0, 70,
                               &lv_font_montserrat_14, MIC_UI_ACCENT_HOT);
    lv_obj_set_width(wire, 240);
    lv_obj_set_style_text_align(wire, LV_TEXT_ALIGN_CENTER, 0);

    s_status_card = add_glass_panel(s_screen, 13, 91, 214, 122, 26, true);
    add_highlight(s_status_card, 20, 1, 174);

    add_label(s_status_card, "MIC STATUS", 17, 10, &lv_font_montserrat_14,
              MIC_UI_MUTED_TEXT);
    lv_obj_t *rate = add_label(s_status_card, "16 kHz", 128, 10,
                               &lv_font_montserrat_14, MIC_UI_MUTED_TEXT);
    lv_obj_set_width(rate, 59);
    lv_obj_set_style_text_align(rate, LV_TEXT_ALIGN_RIGHT, 0);

    s_status_dot = lv_obj_create(s_status_card);
    lv_obj_remove_style_all(s_status_dot);
    lv_obj_set_pos(s_status_dot, 190, 18);
    lv_obj_set_size(s_status_dot, 8, 8);
    lv_obj_set_style_radius(s_status_dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(s_status_dot, lv_color_hex(MIC_UI_ACCENT), 0);
    lv_obj_set_style_bg_opa(s_status_dot, LV_OPA_COVER, 0);
    remove_scrollbar(s_status_dot);

    s_status_label = add_label(s_status_card, "READY", 16, 27,
                               &lv_font_montserrat_28, MIC_UI_TEXT);
    s_detail_label = add_label(s_status_card, "CONNECT USB-C TO MAC", 17, 61,
                               &lv_font_montserrat_14, MIC_UI_MUTED_TEXT);

    s_accent_line = lv_obj_create(s_status_card);
    lv_obj_remove_style_all(s_accent_line);
    lv_obj_set_pos(s_accent_line, 17, 80);
    lv_obj_set_size(s_accent_line, 180, 3);
    lv_obj_set_style_radius(s_accent_line, 2, 0);
    lv_obj_set_style_bg_color(s_accent_line, lv_color_hex(MIC_UI_ACCENT), 0);
    lv_obj_set_style_bg_opa(s_accent_line, LV_OPA_COVER, 0);
    remove_scrollbar(s_accent_line);

    int total_width = MIC_UI_BAR_COUNT * MIC_UI_BAR_WIDTH +
                      (MIC_UI_BAR_COUNT - 1) * MIC_UI_BAR_GAP;
    int start_x = (214 - total_width) / 2;
    for (int i = 0; i < MIC_UI_BAR_COUNT; ++i) {
        lv_obj_t *bar = lv_obj_create(s_status_card);
        lv_obj_remove_style_all(bar);
        lv_obj_set_size(bar, MIC_UI_BAR_WIDTH, 4);
        lv_obj_set_pos(bar, start_x + i * (MIC_UI_BAR_WIDTH + MIC_UI_BAR_GAP),
                       MIC_UI_BAR_BASELINE - 4);
        lv_obj_set_style_radius(bar, 2, 0);
        lv_obj_set_style_bg_color(bar, lv_color_hex(MIC_UI_BAR_OFF), 0);
        lv_obj_set_style_bg_grad_color(bar, lv_color_hex(MIC_UI_ACCENT_DEEP), 0);
        lv_obj_set_style_bg_grad_dir(bar, LV_GRAD_DIR_VER, 0);
        lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
        remove_scrollbar(bar);
        s_bars[i] = bar;
    }

    lv_obj_t *siri = add_glass_panel(s_screen, 13, 220, 214, 39, 19, true);
    lv_obj_set_style_bg_color(siri, lv_color_hex(MIC_UI_ACCENT_HOT), 0);
    lv_obj_set_style_bg_grad_color(siri, lv_color_hex(MIC_UI_ACCENT_DEEP), 0);
    lv_obj_set_style_bg_opa(siri, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(siri, lv_color_hex(0xFFD0A2), 0);
    lv_obj_set_style_border_opa(siri, LV_OPA_40, 0);
    lv_obj_t *siri_label = add_label(siri, "HOLD OK  /  ASK SIRI", 0, 0,
                                     &lv_font_montserrat_14, MIC_UI_TEXT);
    lv_obj_center(siri_label);

    add_label(s_screen, "TAP OK  /  MUTE", 17, 269,
              &lv_font_montserrat_14, MIC_UI_TEXT);
    add_label(s_screen, "NO RECORDING SAVED", 17, 292,
              &lv_font_montserrat_14, MIC_UI_MUTED_TEXT);

    s_last_accent = 0;
    s_last_battery = -2;
    s_last_link = (mic_link_state_t)-1;
    s_last_muted = false;
    s_last_status[0] = '\0';
    s_last_detail[0] = '\0';
    s_smoothed_level = 0;
    s_timer = lv_timer_create(ui_timer, 100, NULL);
    if (!s_timer) return ESP_ERR_NO_MEM;

    lv_screen_load(s_screen);
    ui_timer(s_timer);
    return ESP_OK;
}
