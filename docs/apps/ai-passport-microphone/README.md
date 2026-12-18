<p align="right">
  <a href="README.zh_CN.md">简体中文</a> · <strong>English</strong>
</p>

# AI Passport Microphone

This application turns a FoloToy AI Passport into a Mac mini microphone over a
wired USB-C connection. It captures audio only: ES8311 microphone → I2S →
framed 16 kHz PCM → USB Serial/JTAG CDC → Mac virtual input device. It has no
speech recognition, AI processing, transcription, cloud upload, text results,
or on-device recording files. Tap `OK` to mute; hold `OK` to ask Siri on the Mac.

## Final decision

The ESP32-C3 USB Serial/JTAG controller is fixed-function CDC/JTAG and cannot
implement USB Audio Class. The delivered route is therefore USB-C CDC plus a Mac
Audio Server plug-in and helper. This is explicitly a replacement route, not a
zero-install native USB microphone.

| Route | Mac software | Native macOS input | Hardware verdict |
| --- | --- | --- | --- |
| USB-C + USB Audio Class | None required | Yes | **Hardware unsupported.** The ESP32-C3 has no configurable USB OTG controller or UAC endpoints. |
| USB-C CDC + Mac helper | Helper and virtual-input plug-in required | No; system virtual input device | **Implemented and hardware-tested.** 16 kHz/16-bit/mono PCM is framed and carried over the fixed USB CDC port. This is the only microphone transport. |

The device name `AI Passport Microphone` in macOS is created by the Mac-side
virtual-input plug-in. It is not a USB Audio Class device name and does not
exist before that software is installed.

### Device behavior

The device boots directly into its single wired USB-C transport. The screen
uses warm amber glass cards echoing the supplied reference: a `Microphone`
heading, a `WIRED USB-C MIC` label, the USB status (`READY`, `LINKED`, `LIVE`,
`MUTED` or `ERROR`), the input-level glow meter and the battery percentage when
the battery monitor reports it. A short click on physical `OK` toggles
mute/unmute. Holding `OK` for about half a second sends a one-shot Siri request
to the Mac helper; a long press does not toggle mute.

The Mac helper waits for both the USB CDC port and the hidden virtual-input
sink. On connection it sends `HELLO`, verifies the INFO frame, then sends
`START` and `PING`; it ignores audio until the `pong=1` status frame. If the
port stays open without audio for 3 seconds, it closes the session and
reconnects, repeating the INFO validation and START/PING barrier.

When the helper receives the long-press event it opens the system Siri
assistant (`com.apple.Siri`) — the same “Hey Siri” interface you get from the
menu bar or keyboard shortcut. On a mainland-China macOS 27.3 setup this
traditional Siri interface is the Apple Intelligence Siri surface; the separate
next-generation Siri AI application (`com.apple.campo`) is not used. Siri itself
must already be set up and the Mac unlocked. No Accessibility permission is
required for this launch path.

The supporting hardware evidence is in:

- [ESP-IDF 5.5.3 — USB Serial/JTAG Controller Console](https://docs.espressif.com/projects/esp-idf/en/v5.5.3/esp32c3/api-guides/usb-serial-jtag-console.html):
  fixed-function serial/JTAG controller, cannot be reconfigured for other USB device classes.
- [FoloToy AI Passport audio BSP](../../../components/bsp/include/bsp_pins.h):
  ES8311 microphone, I2S0, and the hardware pins used by this application.

## Audio profile

USB mode uses **16 kHz, 16-bit signed little-endian, mono PCM** in **20 ms**
frames (320 samples, 640 PCM bytes; 664 wire bytes including the 24-byte
header). The sustained PCM rate is 32,000 bytes/s and the sustained wire rate
is 33,200 bytes/s before USB transport overhead.

The ES8311/I2S path and USB bandwidth can theoretically carry 24 kHz, 44.1 kHz
or 48 kHz mono, but those profiles are not implemented or device-tested here.
The Mac helper presents a 48 kHz float virtual input so ordinary macOS
applications need not know the 16 kHz device protocol.

## Delivery status

| Status label | Scope |
| --- | --- |
| **Completed** | Hardware/protocol research; one USB-only firmware with on-device status UI; Mac virtual-audio driver and helper; protocol, build, installation, usage, and recovery documentation. |
| **PASS on hardware (final build)** | The flashed build uses USB-C; CDC INFO/START/STOP/PING and 16 kHz PCM framing passed; the virtual input was listed at 48 kHz and CoreAudio captured non-silent audio. The amber glass UI was photographed over serial, short OK toggled mute/unmute, and long OK opened the system Siri “Hey Siri” interface. |
| **Not yet verified** | ChatGPT, WeChat, Safari, FaceTime and System Settings capture; long-run stability and latency; repeated cable-reconnect recovery; 24 kHz, 44.1 kHz and 48 kHz source profiles; Siri voice-recognition accuracy. |
| **Hardware unsupported** | Native USB Audio Class on the ESP32-C3 USB Serial/JTAG controller. |

The detailed results are in the [test report](test-report.md). Device tests were
run only after explicit user approval for the flashed image.

## Documents

- [Installation and usage guide](guide.md): build and install the Mac route,
  flash with consent, select the microphone, and interpret the display/button.
- [Protocol](protocol.md): exact frame header, CRC, commands and USB CDC
  transport details.
- [Test report](test-report.md): environment, observed results, evidence, and
  the real-device acceptance checklist.
- [Recovery guide](recovery.md): exact backup, repository-baseline restore, and
  official-firmware recovery paths.
- [Mac implementation notes](../../../mac/README.md): CoreAudio object model,
  helper internals and host-validation limits.
- [Community release kit](community-release.md): prepared bilingual title,
  description, instructions, cover artwork and screenshots for the AI Passport
  community submission.

The source layout is:

- `main/`: microphone application, runtime state, display UI and USB transport.
- `components/mic_protocol/`: pure-C frame encoder, parser, and CRC.
- `mac/`: Audio Server plug-in, CoreAudio helper, serial/stream/resampler
  modules, build scripts, and host tests.
- `tests/`: host protocol/runtime tests and repository contract checks.
- `tools/backup_firmware.sh`: optional exact 8 MB readback before a flash.
- `build/` (ignored by Git): firmware, build archives, and local deliverables.

No extra hardware purchase, chip replacement, PCB change, extra wiring, cloud
service, or on-device persistent audio storage is part of this design.
