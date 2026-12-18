# AI Passport Microphone for macOS

English | [简体中文](README.zh_CN.md)

This directory contains the macOS side of the AI Passport microphone path:

- `AI Passport Microphone.driver`: a C AudioServerPlugIn bundle that exposes a
  visible input-only virtual device named `AI Passport Microphone` and a hidden
  output sink.
- `ai-passport-mic-helper`: a helper that reads the USB Serial/JTAG (CDC) framed
  stream by default, validates and resamples it, and feeds that hidden sink
  through a CoreAudio IOProc.

A long-press of the device's OK button sends a one-shot `event=siri` status
frame. The helper opens the system Siri assistant (`com.apple.Siri`), the same
“Hey Siri” interface you get from the menu bar or a shortcut. On a
mainland-China macOS 27.3 setup this traditional Siri interface is the Apple
Intelligence Siri surface; the helper deliberately does not launch the separate
next-generation Siri AI app (`com.apple.campo`). Siri must be set up and the Mac
unlocked. The helper does not require Accessibility permission for this launch.

The helper never writes audio files, records to disk, uses the network, performs
speech recognition, or changes the default input/output devices. Audio lives only
in memory, in a bounded single-producer/single-consumer ring.

## Layout

| Path | Purpose |
| --- | --- |
| `driver/` | AudioServerPlugIn C source and `Info.plist` |
| `src/` | Helper, receiver pipeline, parser, resampler, ring, serial, and CoreAudio sink code |
| `tests/` | Pure C host tests for stream parsing, resampling, the ring, and the receiver pipeline |
| `scripts/` | Build, explicit install, and uninstall scripts |
| `THIRD_PARTY_NOTICES` | MIT license and upstream source notice for the driver adaptation |

The helper and tests compile the existing
`components/mic_protocol/mic_protocol.c` and its header unchanged, so framing,
header layout, and CRC-16/CCITT-FALSE validation are shared with the firmware.

## Build and test

Requirements: macOS 13 or newer and Xcode/Command Line Tools with Apple clang.
The build uses only the installed SDK and the repository sources. It does not use
sudo, install anything, or restart Core Audio.

From the repository root:

```sh
make -C mac test     # -Wall -Wextra -Werror host tests, with ASan/UBSan by default
make -C mac build    # universal x86_64 + arm64 bundle and helper, ad-hoc signed
make -C mac verify   # plist, codesign, file/lipo, otool checks
```

`make -C mac` runs both build and test. Outputs are:

```text
mac/build/AI Passport Microphone.driver
mac/build/ai-passport-mic-helper
```

Set `ARCHS=arm64` (or another space-separated architecture list) to override the
default universal build. `scripts/build.sh` invokes `clang` with `-Wall -Wextra -Werror`,
links `CoreAudio` and `CoreFoundation`, and ad-hoc signs the driver and helper.
Generated files are under `mac/build/` and are ignored by Git.

## Run the helper without installing

```sh
mac/build/ai-passport-mic-helper --verbose
mac/build/ai-passport-mic-helper --port /dev/cu.usbmodemXXXX --verbose
mac/build/ai-passport-mic-helper --once --port /dev/cu.usbmodemXXXX
```

Without `--port`, the helper retries the first available `/dev/cu.usbmodem*` or
`/dev/cu.usbserial*` port. It also waits for the hidden sink to appear. `--uid`
overrides the sink UID (default `com.aipassport.microphone.receiver`). `--once`
exits after one connection session and also exits 0 when no serial port is
present. `--verbose`
prints connection events and one bounded statistics line every five seconds
(frames, gaps, flags, discards, drops, and underrun counts).

The helper exits cleanly on SIGINT or SIGTERM, sends a best-effort `STOP\n`, and
does not install or uninstall anything.

## Install system-wide driver and per-user helper

Run these only when you choose to install. The scripts are never called by the
build or tests.

```sh
mac/scripts/install.sh
# The installer prints, but does not run:
sudo killall coreaudiod
```

The installer copies and ad-hoc signs:

| Installed item | Location |
| --- | --- |
| Driver bundle | `/Library/Audio/Plug-Ins/HAL/AI Passport Microphone.driver` |
| Helper | `~/Library/Application Support/AI Passport Microphone/bin/ai-passport-mic-helper` |
| LaunchAgent | `~/Library/LaunchAgents/com.aipassport.microphone.helper.plist` |

Apple's `AudioServerPlugIn.h` documents `/Library/Audio/Plug-Ins/HAL` as the
AudioServerPlugIn location, so the script asks `sudo` for that driver copy and its
ad-hoc signature. The helper and its LaunchAgent stay in your user account and do
not require root. The script never runs `sudo` as part of the build.

The installer then loads the LaunchAgent with `launchctl bootstrap`; the agent
runs the helper at load time and keeps it alive. The helper waits for both the
hidden sink and a USB CDC port, so it is safe to start before Core Audio is
restarted. The installer does not restart `coreaudiod` and does not change default
audio devices. After the restart, choose `AI Passport Microphone` as the input in
System Settings > Sound, or in the call application.

To unload the LaunchAgent, remove the user files, and remove the system-wide
driver (using `sudo` if present):

```sh
mac/scripts/uninstall.sh
# The uninstaller prints, but does not run:
sudo killall coreaudiod
```

These scripts install the HAL driver in the system-wide path only; no
`~/Library/Audio/Plug-Ins/HAL` path is used. Neither script is run by the build or
tests.

## Audio and protocol behavior

Wire format (24-byte little-endian header, then payload):

- magic `A5 5A`, version `1`, type (`1` audio, `2` info, `3` status), payload
  length, sequence, sample index, sample rate, channels, bits, flags, CRC16 at
  offset 22;
- audio payload is 16 kHz, signed 16-bit little-endian mono, 0–640 bytes in
  even lengths (up to 320 samples, 20 ms per full frame);
- CRC-16/CCITT-FALSE covers header bytes 0–21 and the payload;
- host commands are ASCII lines: `HELLO\n`, `START\n`, `STOP\n`, `PING\n`.

### USB CDC control

On each USB connection the helper sends `HELLO`, waits for a type-2 INFO frame
whose text advertises all of `protocol=ai-passport-mic/1`, `sample_rate=16000`,
`channels=1`, and `bits=16`, then sends `START`. It sends `PING` as a stream
barrier and ignores audio until the `pong=1` STATUS frame, after which it flushes
already-received bytes and resets the parser, resampler, and audio ring. This
prevents stale or pre-reconnect PCM from reaching the sink.

If the port stays open but no audio frames arrive for 3 seconds, the helper drops
the session and rescans. A reconnect repeats `HELLO`/INFO validation and the
`START`/`PING` barrier instead of leaving a silent stale session.

The helper also watches type 3 status text for the exact line `event=siri`. That
line is sent by the firmware when OK is held for at least 0.5 s. The helper
launches Siri once for the event; it does not treat the event as audio and does
not change mute.

The parser buffers at most one maximum-size frame, rejects CRC/format failures,
and advances one byte at a time to resynchronize on the next magic pair. Sequence
forward gaps are counted and break interpolation history; overrun and silent flags
are counted. The streaming linear interpolator emits three 48 kHz float32 frames
per 16 kHz input sample, scaling with `sample / 32768.0f`. The helper waits
for 960 newly queued frames (20 ms) before starting playout and re-arms that
prefill on flush, absorbing transport arrival jitter. Missing USB data
produces silence through ring underruns. Disconnects flush the ring and reset
state; reconnects repeat the INFO validation and stream barrier.

## CoreAudio object model

The driver exposes:

| Role | Name | UID | Format | Visibility |
| --- | --- | --- | --- | --- |
| Input | `AI Passport Microphone` | `com.aipassport.microphone` | 48 kHz mono float32 | Visible, input-only, may be default input |
| Output sink | `AI Passport Microphone Receiver` | `com.aipassport.microphone.receiver` | 48 kHz mono float32 | Hidden |

Both devices use transport type `virtual`, latency 0, safety offset 64 frames, and
a 4800-frame zero-timestamp period. The visible device has no output stream and
advertises itself as eligible to be the default input; the sink is marked hidden
and is not default-eligible. A hidden AudioDevice is not present in
`kAudioHardwarePropertyDevices`; the helper locates it by translating its UID with
`kAudioHardwarePropertyTranslateUIDToDevice`.

The bundle identifier is `com.aipassport.microphone.driver`; manufacturer and
bundle name are `AI Passport`. See `THIRD_PARTY_NOTICES` for the MIT-licensed
upstream driver and the list of changes.

## Validation status and limitations

Local host tests cover stream parsing, resampling, the ring, and the USB receiver
pipeline (including stream-boundary splitting, INFO/pong parsing, sequence gaps,
and flags). The universal build, plist lint, ad-hoc signature verification, and
`file`/`lipo`/`otool` checks are the validation performed for this directory.
The driver installation, CoreAudio enumeration, live USB capture and mute checks
are recorded in the main [test report](../docs/apps/ai-passport-microphone/test-report.md).
Application routing and audible output in every call application remain separate
acceptance checks.
