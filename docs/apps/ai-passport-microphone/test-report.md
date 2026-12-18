<p align="right">
  <a href="test-report.zh_CN.md">简体中文</a> · <strong>English</strong>
</p>

# Test Report

Report date: 2026-12-19. This report covers the final flashed FoloToy AI Passport
microphone build and its Mac-side companion.

## Result summary

```text
Build: PASS
Host tests: PASS
Device tests: PASS for the final 8aa217… build
Unverified: ChatGPT/WeChat/Safari/FaceTime/System Settings capture;
            long-run latency/stability, repeated reconnect, 24/44.1/48 kHz source
            profiles, and Siri speech-recognition accuracy
```

The final firmware is
`8aa217447523f0f71c00108188b11bcb6efbfb10c06b5a184f0385e722dd9c08`
(app 709,200 bytes; merged image 774,736 bytes; static DRAM 85,262 / 321,296
bytes, 26.54%). It was flashed at `0x0` with explicit user approval for that
exact hash, and `esptool.py` reported `Hash of data verified.` The device booted
and the Mac helper reconnected automatically. The installed helper is the
`com.apple.Siri` entry-point build with SHA-256
`8ae5f1d32bcedd9a03414c93a68a8d23e8ecce5fff7c452ba4ac0b5f936f15b1`.

Two earlier candidates helped isolate issues: an initial host-render check found
large software shadows were too slow and they were replaced with layered
gradient light; the next on-device screenshot attempt found that a full-screen
LVGL snapshot could not be allocated. The final build streams the existing
40-line display flush buffer instead. After flashing the final firmware, the
Mac helper was also corrected from the separate Siri AI app (`com.apple.campo`)
to the system Siri assistant (`com.apple.Siri`) that this mainland-China
macOS 27.3 user asked for. No firmware change was needed for that correction.

## Environment and commands

| Item | Observed value |
| --- | --- |
| Host | Mac mini, arm64, macOS 27.3 (build 26C62) |
| Xcode / clang | Xcode 27.3; Apple clang 21.0.0 |
| ESP-IDF | v5.5.3 (local source checkout) |
| Board | FoloToy AI Passport, ESP32-C3, 8 MB Flash, no PSRAM |
| Connected device port | `/dev/cu.usbmodem21201` (Espressif USB Serial/JTAG) |
| Display/UI library | LVGL 9.5.0 through the repository BSP port |
| Firmware target | ESP32-C3, wired USB-C microphone only |

Commands and checks actually run:

```bash
./tools/validate.sh --static
./tools/validate.sh --firmware
./tools/validate.sh
make -C mac test
make -C mac build
make -C mac verify
python3 tools/stop_mic_stream.py --port /dev/cu.usbmodem21201
python3 .../folotoy-ai-passport-publisher/scripts/publisher.py \
  capture-screen --port /dev/cu.usbmodem21201 --output ai-passport-screen.png
python3 .../folotoy-ai-passport-publisher/scripts/publisher.py validate \
  --firmware build/FoloToy-AI-Passport-full.bin \
  --cover assets/images/ai-passport-microphone/cover-zh.png \
  --screen-capture assets/images/ai-passport-microphone/device-screen-linked.png
```

The static gate covers repository checks, preserved BSP/demo host tests, the
microphone protocol/runtime tests, button/UI contract checks, the Siri bundle
contract, and a flusher-capture contract. The firmware gate builds in an isolated
ESP-IDF directory, merges and verifies the image, and copies it to
`build/FoloToy-AI-Passport-full.bin`. The Mac tests compile with
`-Wall -Wextra -Werror` and AddressSanitizer/UndefinedBehaviorSanitizer.

## Firmware results

| Artifact | Result | Size / identity |
| --- | --- | --- |
| Final build | **Build PASS; flashed with explicit approval** | App 709,200 bytes; merged image 774,736 bytes |
| `build/FoloToy-AI-Passport-full.bin` | Layout PASS, 8 MB Flash image at `0x0` | SHA-256 `8aa217447523f0f71c00108188b11bcb6efbfb10c06b5a184f0385e722dd9c08` |
| Static DRAM | 85,262 / 321,296 bytes (26.54%) | Static accounting only; tasks, stack and runtime heap are not included |

The firmware contains only the USB microphone transport; the ELF has no radio
stack or transport-specific strings. The USB text console remains disabled so
log text cannot mix with PCM bytes, and coredump-to-flash is disabled.
Application audio exists only in RAM. The screenshot path uses the display's
existing 40-line flush buffer and emits eight 240 × 40 bands; it does not take a
full-screen LVGL snapshot or add a 153,600-byte allocation.

## Hardware results (final `8aa217…` build)

| Check | Result | Evidence |
| --- | --- | --- |
| Flash and boot | **PASS** | `esptool.py --chip esp32c3 --port /dev/cu.usbmodem21201 --baud 460800 write_flash 0x0 build/FoloToy-AI-Passport-full.bin` wrote 774,736 bytes and verified the hash. The helper LaunchAgent reconnected and CoreAudio returned to its normal device. |
| CoreAudio input | **PASS** | `audio_input_probe 2` reported `AI Passport Microphone`, 48 kHz, one channel, 97,792 frames, 97,728 nonzero, peak 0.046509, overall RMS −39.34 dBFS. A later 1 s probe reported 48,603 / 48,640 nonzero frames. |
| Physical short OK (mute / unmute) | **PASS (user-confirmed)** | The user confirmed the short click after the final flash; the UI shows MUTED while muted and returns to LIVE. The earlier instrumented baseline also showed helper `silent_flags` rising while muted and the next CoreAudio probe returning nonzero audio. |
| Physical long OK (Siri) | **PASS (user-confirmed)** | After the Mac helper changed, the user confirmed that holding OK for about 0.6 s opens the requested “Hey Siri” / Apple Intelligence Siri interface. The separate Siri AI app was rejected by the user as the wrong target for their region. |
| Siri helper integration | **PASS** | A host pseudo-serial test sent `HELLO`/INFO, audio frames and the STATUS `event=siri`; the helper logged `Siri requested by long-press OK` without a launch error. `open -b com.apple.Siri` made bundle `com.apple.Siri` the frontmost application, and the user confirmed the interface. |
| Device UI rendering | **PASS** | The actual 240 × 320 screenshot from the final firmware shows the amber glass layout, `Microphone`, `WIRED USB-C MIC`, `LINKED / STARTING STREAM...`, battery `BAT 98%`, the meter and both control hints. |
| `FAP_SCREENSHOT_V1` serial capture | **PASS after STOP** | With the helper stopped and `STOP` verified via `streaming=0`, the official `capture-screen` command returned `ok: true` for a 240 × 320 RGB565LE screenshot and wrote the adjacent `.fap-capture.json` receipt. Captured 2026-12-19 01:04:42 +0800; screenshot SHA-256 `1e373bb1c756ee868b9001b7e7b18b026ef78e04a8ed0570b088c2f2301fd29c`. |
| Driver/helper installation | **PASS** | The virtual input and helper were installed at the user LaunchAgent location, ad-hoc signed, and the helper was running. The final helper SHA-256 is `8ae5f1d32bcedd9a03414c93a68a8d23e8ecce5fff7c452ba4ac0b5f936f15b1`. |

The device serial number is not reproduced in this document. The test probe is a
diagnostic program and writes no audio file. Measurements prove a live, non-silent
wired virtual-input path on this Mac; they are not a guarantee for every
application's permission and input-selection behavior.

### Screenshot issue found and resolved during validation

A full-screen `lv_snapshot_take()` allocation returned NULL on the no-PSRAM
device, so the first screenshot command produced no response. The implementation
was replaced with an `LV_EVENT_FLUSH_START` capture callback on the existing
40-line partial display buffer. On the Mac host, using the same partial-buffer
mode, a 240 × 320 capture produced exactly 153,600 bytes and matched the
full-screen `MUTED` render byte for byte. On device, `launchctl bootout` could
leave the last microphone stream active, so its pending audio frames preceded
the screenshot header. Sending `STOP` and confirming `streaming=0` before the
official `capture-screen` solved that; the exact procedure is in the guide and
in [`tools/stop_mic_stream.py`](../../../tools/stop_mic_stream.py).

## Host-test results

| Check | Result |
| --- | --- |
| Repository static gate and preserved BSP/demo tests | **PASS** |
| `tests/test_mic_protocol.c` | **PASS**: CRC vector, encode/decode, partial input, corrupt CRC/payload, resync, INFO and invalid fields |
| `tests/test_mic_runtime.c` | **PASS**: mute, one-shot Siri request latch, link state, level/battery clamps, counters |
| Button/UI contract tests | **PASS**: OK click publishes mute; OK long-press publishes a Siri request; `WIRED USB-C MIC`, `HOLD OK / ASK SIRI`, `TAP OK / MUTE`; helper uses `com.apple.Siri` and not Siri AI; screenshot uses flush bands |
| Mac `test_mic_stream` | **PASS** with ASan/UBSan: incremental parser, resync, bad CRC/format rejection |
| Mac `test_pcm_resampler` | **PASS** with ASan/UBSan: normalization, 3× interpolation, chunk counts, reset and underflow behaviour |
| Mac `test_audio_ring` | **PASS** with ASan/UBSan: single-producer/single-consumer behavior, overflow/underflow, flushing, prefill |
| Mac `test_mic_receiver` | **PASS** with ASan/UBSan: USB receiver pipeline, stream-boundary splitting, INFO/pong detection, Siri event line detection, sequence gaps, flags, bad-frame rejection |
| Mac build verification | **PASS**: plist lint, ad-hoc `codesign --verify`, universal `x86_64 arm64` driver/helper, `file`/`lipo`/`otool` checks, CoreAudio/CoreFoundation-only linkage |
| Siri event integration (host pseudo-serial) | **PASS**: helper logged `Siri requested by long-press OK` and no launch error; the frontmost application after `open -b com.apple.Siri` had bundle ID `com.apple.Siri`; the user then confirmed the UI |
| Host LVGL capture | **PASS**: with a 240 × 40 partial display buffer, `mic_ui_capture_screen` emitted 153,600 bytes matching a full-screen `MUTED` render byte for byte |
| Host LVGL preview renders | **PASS (preview only)**: the same widget source rendered `READY`, `LIVE` and `MUTED` at 240 × 320; these `ui-*.png` assets are explicitly labelled UI previews, not serial captures |
| Community publisher local validation | **PASS**: 774,736-byte firmware, Chinese/English 1152 × 1536 3:4 covers and the real 240 × 320 serial capture with receipt; no account, upload or mutation |

## Audio choice

| Candidate | Wire PCM rate | Decision |
| --- | ---: | --- |
| 16 kHz / 16-bit / mono | 32,000 B/s | **Implemented and hardware-tested** in 20 ms frames (664 wire bytes including the header). |
| 24 kHz / 16-bit / mono | 48,000 B/s | **Theoretically feasible; not implemented or tested.** |
| 44.1 kHz / 16-bit / mono | 88,200 B/s | **Theoretically feasible; not implemented or tested.** Requires a new clock and host resampling test. |
| 48 kHz / 16-bit / mono | 96,000 B/s | **Theoretically feasible; not implemented or tested.** The virtual output is 48 kHz float; the wire source remains 16 kHz. |

USB Full-Speed line rate is 12 Mbit/s. The 16 kHz profile uses about 2.2% of that
raw rate. The ES8311/I2S path and USB bandwidth could theoretically carry the
higher-rate candidates, but they are outside this build.

## Hardware feasibility and delivered route

The ESP32-C3 USB Serial/JTAG controller is fixed-function and cannot implement
USB Audio Class. The delivered path therefore uses USB CDC plus a Mac Audio Server
plug-in and helper to create the system virtual input. This is explicitly a
replacement route, not a zero-install native USB microphone. No extra wiring,
chip replacement, PCB change, cloud service, or on-device recording is involved.

The Mac helper uses the system Siri assistant (`com.apple.Siri`) for the long-press
action. On this mainland-China macOS 27.3 Mac that is the “Hey Siri” / Apple
Intelligence Siri surface; it is not the separate next-generation Siri AI app.

## Remaining verification

- Capture from ChatGPT, WeChat, Safari, FaceTime and System Settings, including
  their microphone permissions and input selectors.
- Long-duration run, end-to-end latency, dropouts under CPU load, and cable-pull,
  process-restart and Mac-reboot reconnect behaviour.
- 24 kHz, 44.1 kHz and 48 kHz source profiles.
- Siri speech-recognition accuracy (this report verifies the requested interface
  opens, not transcription or answer quality).
- A serial screenshot receipt is valid for 24 hours; recapture it with the guide's
  procedure if a submission is prepared later.

The exact flash, install, recovery and interface details are in the
[guide](guide.md), [protocol](protocol.md) and [recovery guide](recovery.md).
The release copy and prepared artwork are in the [community release kit](community-release.md).
