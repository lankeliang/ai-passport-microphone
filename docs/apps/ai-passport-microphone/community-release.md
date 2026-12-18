<p align="right">
  <a href="community-release.zh_CN.md">简体中文</a> · <strong>English</strong>
</p>

# AI Passport Community Release Kit

Prepared 2026-12-18, hardware-verified 2026-12-19, and submitted with the
creator's one-time authorization. The first releases were approved and published;
a follow-up update fixing Mac distribution was submitted for review.

| Site | Project ID | Published revision | Pending update | Slug |
| --- | ---: | ---: | ---: | --- |
| China (`--profile cn`) | 3461 | 8864 | 8867 | `ai-passport-siri` |
| Overseas (`--profile com`) | 189 | 254 | 255 | `ai-passport-microphone-tap-to-mute-hold-fo` |

Both sites read back `deviceCompatibility: standard` for the pending update. The
server assigned category `productivity` on the China site and `developer` on the
overseas site. The overseas project is linked to `originSite: cn`,
`originProjectId: 3461`. The initial play was published on 2026-12-19 (machine
review at 2026-12-18 17:27 UTC). The pending update is **not published yet**.

**Mac distribution fix in the pending update:** the new revision points to the
public source repository `https://github.com/lankeliang/ai-passport-microphone`,
whose [v1.0.0 Release](https://github.com/lankeliang/ai-passport-microphone/releases/tag/v1.0.0)
contains the Mac driver, helper, install scripts, firmware and instructions. The
instructions now tell users to download the Mac package from Releases, run the
install script and restart Core Audio. The published revisions still lack that
download until this update is approved. The firmware alone cannot provide the
macOS virtual input.

The prepared firmware is `build/FoloToy-AI-Passport-full.bin` (a merged image,
SHA-256 `8aa217447523f0f71c00108188b11bcb6efbfb10c06b5a184f0385e722dd9c08`).
It passed the local build and host gate, was flashed with explicit approval for
that exact hash, and was verified on the device: USB audio, the amber glass UI,
short-press mute, long-press system Siri and the `FAP_SCREENSHOT_V1` serial
capture all passed. The Mac helper now opens the `com.apple.Siri` assistant
interface (the "Hey Siri" / mainland-China Apple Intelligence Siri surface), not
the separate Siri AI application.

## Prepared listing

| Field | Prepared value |
| --- | --- |
| English title | see `community/title-en.txt` |
| Chinese title | see `community/title-zh.txt` |
| English description | see `community/description-en.txt` |
| Chinese description | see `community/description-zh.txt` |
| English instructions | see `community/instructions-en.txt` |
| Chinese instructions | see `community/instructions-zh.txt` |
| Device compatibility | `standard` — all controls work without a motion sensor |
| Suggested category | `productivity` (the service assigns its own category) |
| Source URL | `https://gitee.com/FoloToy/ai-passport` is the configured remote, but this feature branch has not been pushed; include the source only after the public branch exists |
| Tags | none — the official live tag list at preparation time offered only `multiplayer` and `family`, neither applicable |

The two English/Chinese fields convey the same product experience. The English
copy is written as product copy, not a literal translation. Neither description
names a chip, bus, codec, display controller or other implementation detail.

### English title

```text
AI Passport Microphone — Tap to Mute, Hold for Siri
```

### English description

```text
Turn your AI Passport into a wired microphone for your Mac. Plug it in, choose AI
Passport Microphone as your input, and talk in meetings, dictation, or chat apps.
Tap OK to mute; hold OK to ask Siri without reaching for the keyboard. The warm
amber glass-style screen shows your connection, input level, and battery, while
audio stays in memory and is never saved.
```

The submission instructions are the separate text files under
[`community/`](community/), suitable for the publisher's
`--instructions-zh-file` / `--instructions-en-file` options. They are five
concise first-use steps covering Mac preparation, selecting the input, mute,
the half-second long press for Siri, and reconnecting. The longer
[guide](guide.md) remains the detailed manual.

## Artwork and screenshots

| Asset | Dimensions | Purpose |
| --- | --- | --- |
| [`device-screen-linked.png`](../../../assets/images/ai-passport-microphone/device-screen-linked.png) | 240 × 320 | **Actual serial capture** from the final firmware (receipt alongside) |
| [`cover-zh.png`](../../../assets/images/ai-passport-microphone/cover-zh.png) | 1152 × 1536 | Chinese-site 3:4 cover |
| [`cover-en.png`](../../../assets/images/ai-passport-microphone/cover-en.png) | 1152 × 1536 | English-site 3:4 cover |
| [`ui-live.png`](../../../assets/images/ai-passport-microphone/ui-live.png) | 720 × 960 | UI preview: microphone streaming |
| [`ui-ready.png`](../../../assets/images/ai-passport-microphone/ui-ready.png) | 720 × 960 | UI preview: waiting for the Mac helper |
| [`ui-muted.png`](../../../assets/images/ai-passport-microphone/ui-muted.png) | 720 × 960 | UI preview: muted |

The covers are original design renders built around the new UI, in the supplied
reference's dark / amber-orange visual direction. The three 720 × 960 images
are **UI previews rendered on the Mac host from the same LVGL widget source at
240 × 320**, not photographs and not serial device captures; label them as
illustrations if used as optional `--image` assets. The actual device capture
`device-screen-linked.png` (240 × 320, SHA-256 `1e373bb1…`, captured
2026-12-19 01:04:42 +0800) and its `.fap-capture.json` receipt came from the
official `capture-screen` command after flashing the final firmware. It shows
`LINKED / STARTING STREAM...` after a `STOP` has made the stream idle. The
receipt is valid for 24 hours; recapture with the guide's command if expired.

A shorter announcement for a post or chat:

- English: “I made AI Passport a wired microphone for my Mac. Tap OK to mute,
  hold OK to ask Siri, and a warm glass screen shows the live level. Setup and
  the firmware are in this project.”

## Validation done

The official AI Passport publisher script was run locally in validate-only mode
(no account, upload or mutation):

```bash
python3 .../folotoy-ai-passport-publisher/scripts/publisher.py validate \
  --firmware build/FoloToy-AI-Passport-full.bin \
  --cover assets/images/ai-passport-microphone/cover-zh.png \
  --screen-capture assets/images/ai-passport-microphone/device-screen-linked.png
```

It reported `ok: true`: a 774,736-byte firmware with SHA-256 `8aa21744…`, a
1152 × 1536 3:4 cover, and the 240 × 320 serial capture with its receipt. The
English cover passed the same check. The three 720×960 preview images are exact
3:4 renders intended as optional `--image` illustrations, not physical
photographs.

## Submission status and follow-up

1. The hardware checks are complete for `8aa21744…`. The first release is
   published and the follow-up update is pending review; do not resubmit either.
   If the capture receipt is older than 24 hours, use the [guide](guide.md)
   procedure to recapture and update the receipt. Never present a host preview
   as a serial capture.
2. Review status and any moderation notes through `projects --profile cn` and
   `projects --profile com`.
3. The source is public at
   `https://github.com/lankeliang/ai-passport-microphone`, with the
   [Mac package](https://github.com/lankeliang/ai-passport-microphone/releases/tag/v1.0.0)
   in its Release.
4. For a future update, use a fresh official update authorization, re-run the
   live `tags` command, and preview the revised content before upload.

Notes for the actual publisher invocation: use `--device-compatibility standard`;
for the Chinese site use `--source-locale zh` with `cover-zh.png`; for the
English site use `--source-locale en` with `cover-en.png` and the English text
files. There is no remix flag. Do not pass any tag unless a current live tag
actually applies.
