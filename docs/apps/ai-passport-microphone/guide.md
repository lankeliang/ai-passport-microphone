<p align="right">
  <a href="guide.zh_CN.md">简体中文</a> · <strong>English</strong>
</p>

# Build, Install, Use

This is the replacement route: the Mac installs a small Audio Server plug-in
and a command-line helper. It is not a zero-install UAC microphone.
The firmware only captures and transmits; the helper only receives audio and
feeds the virtual input; the plug-in only presents that input to CoreAudio.

## Prerequisites

- FoloToy AI Passport, ESP32-C3, 8 MB Flash, no PSRAM, with its built-in
  microphone. No rewiring, new chip, or PCB change is required.
- A data-capable USB-C cable. A charge-only cable will power the board but will
  not enumerate the USB Serial/JTAG CDC port.
- ESP-IDF 5.5.3 for firmware builds. The repository's environment guide has the
  local toolchain details.
- An Apple Silicon or Intel Mac with macOS 13 or newer, Xcode command-line
  tools, `clang`, `make`, and the installed macOS SDK.
Do not flash a device until you have explicitly approved the exact build. The
instructions below separate build, install, and flash so none is implicit.

## 1. Build and verify the firmware

The firmware is USB Serial/JTAG CDC only:

```bash
cd /path/to/ai-passport
source /path/to/esp-idf-v5.5.3/export.sh
./tools/validate.sh --static
./tools/validate.sh --firmware
```

`validate.sh --firmware` performs an isolated ESP-IDF 5.5.3 build, merges the
bootloader, partition table, and application, verifies the configured layout,
and copies the verified image to `build/FoloToy-AI-Passport-full.bin`. It does
not flash.

It sends 16 kHz, 16-bit mono PCM. The normal output is the one merged image at:

```text
build/FoloToy-AI-Passport-full.bin
```

The device boots directly into this single USB-C microphone transport.

## 2. Build and verify the Mac side

From the repository root:

```bash
make -C mac build
make -C mac test
make -C mac verify
```

`make build` compiles a universal x86_64/arm64 Audio Server plug-in bundle and
helper, ad-hoc signs them, and runs only Apple SDK tools. Outputs:

```text
mac/build/AI Passport Microphone.driver
mac/build/ai-passport-mic-helper
```

`make test` runs the stream-parser and resampler host tests with sanitizers.
`make verify` checks the plist, signatures, Mach-O architectures, and linked
frameworks. These checks do not load the driver or capture audio.

## 3. Install the Mac replacement software

The installer is explicit:

```bash
mac/scripts/install.sh
```

It installs the driver in Apple's documented `/Library/Audio/Plug-Ins/HAL`
location using an explicit `sudo` prompt for that driver copy and its ad-hoc
signature. It copies the helper into the user's Application Support directory
and loads a user LaunchAgent so the helper waits for the device at login. It
does not change default audio devices or restart `coreaudiod`.

After installation, run the command the installer prints, explicitly:

```bash
sudo killall coreaudiod
```

Core Audio automatically restarts and reloads the plug-in. Close active calls
or recording applications first if an audio interruption matters. If the
device does not appear after that restart, log out and back in or reboot. Use
the matching uninstaller in [the recovery guide](recovery.md) to remove both the
system driver (with administrator approval) and the per-user helper files.

No separate GUI application is installed. The helper is a background
command-line process. After installation, inspect it with:

```bash
launchctl print "gui/$(id -u)/com.aipassport.microphone.helper"
log show --last 2m --predicate 'process == "ai-passport-mic-helper"' --style compact
```

The launch agent label is `com.aipassport.microphone.helper`. The default helper
command uses `--uid com.aipassport.microphone.receiver` and auto-discovers
`/dev/cu.usbmodem*` or `/dev/cu.usbserial*`.

## 4. Flash with explicit approval only

First identify the Passport port read-only:

```bash
ls /dev/cu.usbmodem* /dev/cu.usbserial*
```

For this machine the matching Passport was observed as Espressif
`USB JTAG_serial debug unit`, vendor `0x303A`, product `0x1001`, at
`/dev/cu.usbmodem21201`. Recheck after reconnecting; do not assume the number
never changes.

Only after explicit approval for the exact firmware build:

```bash
source /path/to/esp-idf-v5.5.3/export.sh
esptool.py --chip esp32c3 --port /dev/cu.usbmodem21201 --baud 460800 \
  write_flash 0x0 build/FoloToy-AI-Passport-full.bin
```

This writes the merged image from offset `0x0` and can reset NVS. If the current
device state matters, save the optional exact backup described in the
[recovery guide](recovery.md) before writing. A full-chip erase is not part of
this procedure.

## 5. Start and select the input

1. Plug the AI Passport into the Mac mini with a data-capable USB-C cable.
2. The device boots directly into USB-C. On the Passport screen, confirm it
   shows `Microphone` and `WIRED USB-C MIC`.
3. Confirm the Passport display changes from `READY` to `LINKED` and then
   `LIVE` when the helper is running.
4. Open **System Settings → Sound → Input** and select **AI Passport
   Microphone**.
5. Speak while watching the glow meter inside the status card. The bars should
   move only while the device is unmuted and the Mac is receiving audio.
6. In ChatGPT, WeChat, Safari, FaceTime, or another microphone application,
   grant that application microphone access and choose **AI Passport
   Microphone** as its input. Browser pages also need site-level microphone
   permission.

Click `OK` for mute/unmute. Hold `OK` for about half a second to ask Siri: the
device sends a one-shot `event=siri` status frame over USB, and the running
helper opens the system Siri assistant (`com.apple.Siri`), the same “Hey Siri”
interface available from the menu bar or keyboard shortcut. On a mainland-China
macOS 27.3 setup this traditional Siri interface is the Apple Intelligence Siri
surface; the separate Siri AI application (`com.apple.campo`) is not used. This
needs the helper running, the Mac unlocked, and Siri already set up. It does not
require Accessibility permission. A long press suppresses the click, so it does
not change the mute state.

The helper does not make the virtual device the system default automatically.
Choose it in the application or System Settings. If no input appears, first
check that `coreaudiod` was restarted after installation and that the helper is
reading the expected serial port.

## 6. Display and button behavior

The new screen is not the repository hardware-test menu.

| Element | Meaning |
| --- | --- |
| `Microphone` / `WIRED USB-C MIC` | The screen identifies the single wired USB microphone. |
| `MIC STATUS` | Title of the translucent amber glass status card. |
| `READY` / `CONNECT USB-C TO MAC` | Firmware is waiting for a helper session. |
| `LINKED` / `STARTING STREAM...` | The USB handshake is complete. |
| `LIVE` / `STREAMING TO MAC` | Audio frames are being sent over USB. |
| `16 kHz` | The capture-to-wire PCM sample rate. |
| `MUTED` / `MIC PAUSED / SILENT` | OK was clicked; zero PCM is still sent at the normal cadence. |
| `ERROR` / `AUDIO PATH UNAVAILABLE` | Audio, button, or USB driver initialization failed. |
| Amber level bars | Smoothed display of the captured RMS level. |
| `HOLD OK  /  ASK SIRI` | Hold the physical OK button for about 0.5 s to ask Siri. |
| `TAP OK  /  MUTE` | Click the physical OK button to toggle mute. |
| `NO RECORDING SAVED` | The application has no audio file or persistent PCM path. |

Only `OK` has an action: click for mute/unmute, hold for Siri. The display shows
battery state when CW2017 reports a valid percentage; a `--` reading means the
optional measurement is unavailable, not that the microphone path failed.

## 7. Capture the screen for a community listing

The firmware answers the official `FAP_SCREENSHOT_V1` serial request
(240×320 RGB565LE) so the AI Passport publisher can make a recent screen capture.
The USB port is shared with the microphone stream: stop the helper for the
capture, stop any residual stream, then restore the helper.

```bash
launchctl bootout "gui/$(id -u)/com.aipassport.microphone.helper"
python3 tools/stop_mic_stream.py --port /dev/cu.usbmodemXXXX
python3 /path/to/folotoy-ai-passport-publisher/scripts/publisher.py \
  capture-screen --port /dev/cu.usbmodemXXXX --output ai-passport-screen.png
launchctl bootstrap "gui/$(id -u)" \
  "$HOME/Library/LaunchAgents/com.aipassport.microphone.helper.plist"
```

The stop helper sends `STOP\n` and waits for `streaming=0`. It needs pyserial
(use a Python environment that has it). This step matters because a helper
stopped with `launchctl bootout` can leave the last audio stream active; those
audio frames would precede the screenshot header and confuse the official
line-based capture. The script is harmless when the stream is already idle.

The resulting PNG and adjacent `.fap-capture.json` receipt prove the capture.
After a STOP the link is `READY`, which the UI labels `LINKED / STARTING
STREAM...`; after a fresh boot with no helper it shows `READY / CONNECT USB-C TO
MAC`. Both are expected when the helper is stopped. Inspect the image for
personal data before using it in public artwork. The capture receipt is valid
for 24 hours; recapture if it has expired. The community release kit contains
the prepared copy and artwork references.

## 8. Privacy and resource limits

- The firmware does not use a filesystem, NVS recording, Wi-Fi, a cloud SDK,
  speech recognition, AI, transcription, or text output for this application.
- Audio lives only in RAM: I2S DMA, the 640-byte USB PCM frame, a 4096-byte USB
  TX ring, or the helper's bounded heap/ring buffers. Power loss or USB removal
  discards the audio.
- The helper does not write audio files or network data. It counts sequence
  gaps and overruns; these counters are not audio.
- The internal ESP32-C3 RAM is limited and there is no PSRAM. The display UI
  and LVGL pool, I2S DMA, USB ring, and application buffers all compete for it;
  longer caches are not added.
- USB uses 16 kHz mono 16-bit PCM at 32,000 bytes/s. See the test report for the
  measured results and remaining limits.

## 9. Common failures

| Observation | Check |
| --- | --- |
| Mac never lists a port | Try a data cable, reconnect, and confirm the Passport is powered; a charge-only cable only supplies power. |
| Port exists but helper reports `HELLO/INFO probe failed` | Wait for the firmware to boot, close other programs using the port, and pass `--port` explicitly. The helper must see the protocol info frame. |
| `AI Passport Microphone` does not appear | Restart Core Audio after install (`sudo killall coreaudiod`) or sign out/in; verify the driver bundle location and LaunchAgent. |
| Display says `ERROR` | Use the display state and rebuild/reflash only with approval; check the audio BSP and button initialization. |
| Display says `LIVE` but the level is flat | Check the selected input in System Settings, the application's microphone permission, and whether the device is muted. |
| No sound in one app | Grant that app microphone permission and select the virtual input there; Safari also needs site permission. |
| Audio stops after unplugging | Reconnect, then the helper sends `HELLO`, validates `INFO`, sends `START`, and resets its ring; no old PCM is replayed. |
| Hold OK does not open Siri | Confirm the helper is running and the Mac is unlocked, then test Siri from the Mac normally. The helper needs the matching firmware. |

See [the protocol](protocol.md) for exact framing and [the recovery guide](recovery.md)
for restoring firmware or removing the Mac software.
