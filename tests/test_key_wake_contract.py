#!/usr/bin/env python3
"""Static contracts for the microphone application's USB-only physical button wiring."""

from pathlib import Path
import re
import unittest


ROOT = Path(__file__).resolve().parents[1]


def read(relative_path: str) -> str:
    return (ROOT / relative_path).read_text(encoding="utf-8")


def function_body(source: str, name: str) -> str:
    match = re.search(rf"\b{re.escape(name)}\s*\([^;]*?\)\s*\{{", source)
    if not match:
        raise AssertionError(f"function not found: {name}")
    start = match.end() - 1
    depth = 0
    for index in range(start, len(source)):
        if source[index] == "{":
            depth += 1
        elif source[index] == "}":
            depth -= 1
            if depth == 0:
                return source[start + 1:index]
    raise AssertionError(f"function is unterminated: {name}")


class MicrophoneButtonWiringTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.main = read("main/main.c")

    def test_on_button_publishes_mute_click_and_long_press_siri(self) -> None:
        # This application does not enter deep sleep, so it has no wake-guard
        # hand-off. Its button callback runs in the shared timer task and must
        # only publish lightweight requests.
        body = function_body(self.main, "on_button")
        self.assertIn("button != BSP_BTN_OK", body)
        self.assertIn("event == BSP_BTN_CLICK", body)
        self.assertIn("mic_runtime_toggle_mute();", body)
        self.assertIn("event == BSP_BTN_LONG", body)
        self.assertIn("mic_runtime_request_siri();", body)
        self.assertNotIn("BSP_BTN_UP", body)
        self.assertNotIn("BSP_BTN_DOWN", body)
        for blocking in ("bsp_audio_read", "bsp_audio_write", "lv_", "vTaskDelay"):
            self.assertNotIn(blocking, body)

    def test_ui_describes_the_usb_path_and_hold_to_siri(self) -> None:
        ui = read("main/mic_ui.c")
        self.assertIn('"WIRED USB-C MIC"', ui)
        self.assertIn('"HOLD OK  /  ASK SIRI"', ui)
        self.assertIn('"TAP OK  /  MUTE"', ui)

    def test_firmware_registers_the_usb_transport(self) -> None:
        cmake = read("main/CMakeLists.txt")
        self.assertIn("mic_transport_usb.c", cmake)
        self.assertIn("esp_driver_usb_serial_jtag", cmake)

    def test_mac_helper_uses_the_system_siri_assistant(self) -> None:
        helper = read("mac/src/helper_main.c")
        body = function_body(helper, "helper_launch_siri")
        self.assertIn('"com.apple.Siri"', body)
        self.assertNotIn("com.apple.campo", body)
        self.assertNotIn('"siri:"', body)

    def test_screenshot_uses_the_display_flush_bands(self) -> None:
        ui = read("main/mic_ui.c")
        transport = read("main/mic_transport_usb.c")
        self.assertIn("mic_ui_capture_screen", transport)
        self.assertIn("FAP_SCREENSHOT_V1 240 320 RGB565LE 153600", transport)
        self.assertNotIn("lv_snapshot", transport + ui)


if __name__ == "__main__":
    unittest.main()
