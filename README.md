# AI Passport Microphone

Turn a FoloToy AI Passport into a wired microphone for your Mac. The Passport
captures and sends audio over USB-C; a small macOS AudioServerPlugIn and helper
make it appear as **AI Passport Microphone** in macOS.

- Tap `OK` to mute or unmute.
- Hold `OK` for about half a second to ask Siri.
- The screen shows the connection state, input level and battery in a warm amber
  glass-style layout.
- Audio lives only in memory and is never saved.

## Download and install

Get the latest package from
[GitHub Releases](https://github.com/lankeliang/ai-passport-microphone/releases/latest).
The release ZIP contains the Mac driver, helper, install/uninstall scripts,
firmware and documentation. It needs macOS 13 or newer and a data-capable USB-C
cable.

After unzipping, open Terminal in the extracted folder and run:

```bash
mac/scripts/install.sh
sudo killall coreaudiod
```

Enter your Mac password when prompted. The installer copies the system audio
driver into `/Library/Audio/Plug-Ins/HAL` and installs the helper and its
LaunchAgent for your user. It does not choose a default input.

Connect the Passport, then choose **AI Passport Microphone** under
**System Settings → Sound → Input** (and in the app you use). The first step of
the detailed guide explains what each component does:

- [English guide](docs/apps/ai-passport-microphone/README.md)
- [简体中文指南](docs/apps/ai-passport-microphone/README.zh_CN.md)

## Source

- `main/` and `components/mic_protocol/`: USB microphone firmware and protocol.
- `mac/`: macOS AudioServerPlugIn, helper, install scripts and host tests.
- `docs/apps/ai-passport-microphone/`: setup, protocol, recovery and test reports.
- `assets/images/ai-passport-microphone/`: covers, actual device screenshot and
  UI previews.

The driver is adapted from an MIT-licensed upstream; see
[mac/THIRD_PARTY_NOTICES](mac/THIRD_PARTY_NOTICES).
