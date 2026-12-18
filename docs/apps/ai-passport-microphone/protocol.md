<p align="right">
  <a href="protocol.zh_CN.md">简体中文</a> · <strong>English</strong>
</p>

# Microphone Stream Protocol

This document defines the private link between AI Passport Microphone firmware
and its Mac helper over USB Serial/JTAG CDC. It is **not** USB Audio Class: the
ESP32-C3 controller is fixed-function, so the helper and Audio Server plug-in
create the system virtual input.

The normative implementation is the pure-C code in
[`components/mic_protocol`](../../../components/mic_protocol/include/mic_protocol.h).
The firmware and Mac helper must agree on this byte layout.

## Audio format

| Property | Value |
| --- | --- |
| Sample rate | 16000 Hz |
| Audio encoding | signed 16-bit little-endian PCM, mono |
| Samples per audio frame | 320 |
| Audio duration per frame | 20 ms |
| Payload bytes per frame | 640 |
| Wire bytes per frame | 664 (24-byte header + 640-byte PCM) |
| Sustained PCM rate | 32,000 bytes/s |
| Sustained wire rate | 33,200 bytes/s, before USB transport framing |

Each audio frame is independent. `sample_index` is the absolute sample offset
since the last `START`; it advances by 320 for every produced audio frame and
wraps as an unsigned 32-bit value. `sequence` starts at zero after `START`,
advances for every produced audio frame, and also wraps at 32 bits.

When the physical OK click selects mute, the firmware keeps producing audio
frames with the same size and cadence, fills their PCM payload with zeros, and
sets `MIC_PROTOCOL_FLAG_SILENT`. This keeps the host stream alive while sending
no microphone content.

## Byte order and header

All integer fields are unsigned little-endian unless stated otherwise. The
24-byte header is:

| Offset | Size | Field | Meaning |
| ---: | ---: | --- | --- |
| 0 | 2 | magic | `0xA5 0x5A` |
| 2 | 1 | version | `1` |
| 3 | 1 | type | `1` audio, `2` info, `3` status |
| 4 | 2 | payload_len | payload bytes; `1..640` |
| 6 | 4 | sequence | audio frame counter |
| 10 | 4 | sample_index | sample offset since `START` |
| 14 | 4 | sample_rate_hz | `16000` |
| 18 | 1 | channels | `1` |
| 19 | 1 | bits_per_sample | `16` |
| 20 | 2 | flags | bit 0 `SILENT`, bit 1 `OVERRUN`; other bits reserved |
| 22 | 2 | crc16 | CRC-16/CCITT-FALSE over header bytes 0..21, then payload |

The CRC is polynomial `0x1021`, initial value `0xFFFF`, no reflection, no final
xor. The standard test vector `123456789` yields `0x29B1`.

An audio frame must have an even payload length, one channel, 16 bits per
sample, and a non-zero sample rate. A receiver must reject a frame whose magic,
version, type, lengths, audio fields, or CRC are invalid. It should resynchronize
by discarding one byte and searching again for `0xA5 0x5A`; it must not assume
that a USB read contains a whole frame.

## Info and status frames

Type `2` (info) carries UTF-8 ASCII `key=value` lines, one per line. The
firmware responds to `HELLO` with:

```text
protocol=ai-passport-mic/1
name=AI Passport Microphone
firmware=0.1.0
transport=usb-cdc
sample_rate=16000
channels=1
bits=16
frame_samples=320
frame_bytes=640
```

The helper must require `protocol=ai-passport-mic/1`, `sample_rate=16000`,
`channels=1`, and `bits=16` before starting a stream.

Type `3` (status) carries the reply `pong=1\n` for `PING`, or these lines for
`STATUS`:

```text
muted=<0|1>
streaming=<0|1>
sequence=<decimal>
```

The firmware can also send an unsolicited type `3` frame whose payload is
`event=siri\n`. It is emitted once when physical OK is held for at least 0.5 s;
it does not change mute or the audio stream. The Mac helper recognises that
line and opens Siri. This status frame may arrive before or during streaming.

All frames use the same header and CRC. `payload_len` is the number of bytes in
the text payload only.

## USB CDC control channel

The firmware transports the byte stream over the ESP32-C3 USB Serial/JTAG
CDC-ACM port. The port is a serial byte stream; it is not a standard audio-class
endpoint.

Host-to-device commands are ASCII lines terminated by `\n`:

| Command | Effect |
| --- | --- |
| `HELLO` | Request an info frame |
| `START` | Reset the stream at sequence/sample index zero and start audio frames |
| `STOP` | Stop audio frames until the next `START` |
| `PING` | Request a status frame containing `pong=1` |
| `STATUS` | Request a status frame with mute and stream state |
| `FAP_SCREENSHOT_V1` | Return one community screen-capture response, described below |

The device ignores unknown commands. The Mac side should configure the
`/dev/cu.usbmodem*` or `/dev/cu.usbserial*` port as a raw, non-blocking serial
stream, set a nominal 115200 baud rate, and still search for the frame magic:
boot ROM output or a partial write can precede the first valid frame. The baud
rate is nominal for this USB CDC transport.

The device driver reserves a 4096-byte TX ring and a 256-byte RX ring. It reads
the already-open I2S path in 320-sample blocks. The existing BSP I2S DMA holds
six descriptors of 240 frames (up to about 90 ms of capture capacity at
16 kHz). The host helper must keep reading; a stalled host causes the firmware
to drop audio frames and increment `OVERRUN` counts rather than write them to
storage.

### Community screen capture

For the AI Passport community publisher, the firmware answers `FAP_SCREENSHOT_V1`
with one ASCII header followed immediately by RGB565LE pixels in row-major
order:

```text
FAP_SCREENSHOT_V1 <width> <height> RGB565LE <byte_length>\n
<binary payload>
```

This board returns `240 320 RGB565LE 153600`. Each pixel is two bytes, little
endian; the payload is the full 240×320 screen snapshot in LVGL's RGB565
format. The request is observational only: it does not reboot, flash or persist
anything. The USB CDC port is shared with the microphone stream, so stop the
Mac helper and send `STOP` (confirm `streaming=0`) before invoking the
publisher's `capture-screen`; then restore the helper and let the normal
INFO/START/PING handshake reconnect. The firmware ends a still-active local
stream when it receives the screenshot request, but audio frames already
written before that request can still precede the header and must be drained
for the official line-based capture tool. [`tools/stop_mic_stream.py`](../../../tools/stop_mic_stream.py)
handles this.

## Connection and loss behavior

`START` begins a new session. After a USB disconnect or device restart, the host
must clear its source buffer, wait for a fresh info frame, and send `START`
again; old PCM must never be replayed. The device discards three initial
20 ms blocks after `START` so the I2S DMA queue cannot replay audio captured
while the host was idle. A host that misses the start of a frame resynchronizes
at the next valid magic and CRC. A sequence gap is reported as loss; it is never
concealed by repeating old audio. The USB helper also drops a port session after
three seconds without audio frames, then revalidates INFO and repeats the
START/PING barrier on reconnect.
