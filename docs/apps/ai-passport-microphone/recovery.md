<p align="right">
  <a href="recovery.zh_CN.md">简体中文</a> · <strong>English</strong>
</p>

# Original Firmware and System Recovery

This guide covers two separate things:

1. restore the exact firmware that was on the AI Passport before this project;
2. remove the Mac virtual-input driver and helper.

Neither operation happens automatically. Flashing always needs the user's
explicit approval. Do not run a full-chip erase as a routine step.

## 1. Save an exact restore point (optional, recommended)

An exact restore is possible only if the current 8 MB flash is read before
flashing. This is not a prerequisite for flashing in this repository, but it is
the only way to restore the device's exact pre-existing firmware and stored
settings later.

With the AI Passport connected by a data-capable USB-C cable:

```bash
source /path/to/esp-idf-v5.5.3/export.sh
ls /dev/cu.usbmodem* /dev/cu.usbserial*
./tools/backup_firmware.sh /dev/cu.usbmodem21201 \
    build/restore/original-8MB.bin
```

Replace the example port with the one that belongs to the Passport. The script
only executes `read_flash`; it writes to the Mac file, never to the device. It
also prints the SHA-256 of the saved file. Keep this file private because it can
contain the original application and non-audio user data.

The backup is a full 8 MB image for this board. Restore it from offset `0x0`:

```bash
source /path/to/esp-idf-v5.5.3/export.sh
esptool.py --chip esp32c3 --port /dev/cu.usbmodem21201 --baud 460800 \
    write_flash 0x0 build/restore/original-8MB.bin
```

This is a normal write, not an erase-chip operation. After the tool reports
success, unplug and reconnect the device; if the original application needs
additional setup, use its own instructions. If the port is not present, use a
data-capable USB cable and verify the board is powered and enumerated.

## 2. Restore the repository's pre-change baseline

The work in this project is on the `feature/ai-passport-microphone` branch. The
`main` branch still contains the original hardware-test baseline in Git. The
repository's pre-change build archive was verified and copied to:

```text
build/restore/FoloToy-AI-Passport-baseline-full.bin
```

Its SHA-256 is:

```text
b4dc02ca9d95a1b3bf1f9f4fbf55c3294e1f9e8c32c4f6ab26e869cc3175bf59
```

With explicit approval, write that merged image from offset `0x0`:

```bash
source /path/to/esp-idf-v5.5.3/export.sh
esptool.py --chip esp32c3 --port /dev/cu.usbmodem21201 --baud 460800 \
    write_flash 0x0 build/restore/FoloToy-AI-Passport-baseline-full.bin
```

This is the repository baseline, **not necessarily the exact factory firmware
that shipped on this particular Passport**. It also may reset NVS state; save
the exact backup above if those settings matter.

To rebuild the baseline from its original source without changing the current
working tree:

```bash
git worktree add ../ai-passport-baseline main
cd ../ai-passport-baseline
source /path/to/esp-idf-v5.5.3/export.sh
./tools/validate.sh --firmware
```

The verified merged image is then
`build/FoloToy-AI-Passport-full.bin` in that worktree.

## 3. Official FoloToy firmware

If an exact backup was not made and the repository baseline is not the desired
restore, use the official FoloToy distribution for this board:

<https://ai-passport.folotoy.cn/tools/web-flasher/>

Follow the official flasher's directions and select a firmware release intended
for the AI Passport ESP32-C3 hardware. Do not flash a generic ESP32-C3 firmware
or a firmware for another board. An official release may not match the exact
factory version or settings that were on the device.

## 4. Remove the Mac helper

To uninstall the Mac-side replacement software without touching the Passport's
firmware, use the uninstall script shipped under `mac/scripts/`. It removes only
the files installed by this project and stops this project's LaunchAgent. The
driver is installed at `/Library/Audio/Plug-Ins/HAL/AI Passport Microphone.driver`;
the script asks for administrator access to remove that driver if it is present.
It does not restart `coreaudiod` automatically.

```bash
cd mac
./scripts/uninstall.sh
sudo killall coreaudiod
```

Run the printed `sudo killall coreaudiod` explicitly after the uninstall. Do not
delete unrelated audio plug-ins or other applications' LaunchAgents. After
removal and Core Audio restart, `AI Passport Microphone` should no longer appear
in macOS sound settings. No audio file is created by the uninstaller because the
helper never records microphone data.
