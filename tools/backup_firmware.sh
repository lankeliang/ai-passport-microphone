#!/usr/bin/env bash
# Read back the complete 8 MB flash as a restore point. This script never writes
# to the device. Run it while the target is connected and not being used.
set -euo pipefail

if [[ $# -lt 1 || $# -gt 2 ]]; then
    echo "Usage: $0 <serial-port> [output.bin]" >&2
    echo "Example: $0 /dev/cu.usbmodem21201 build/restore/original-8MB.bin" >&2
    exit 2
fi

port="$1"
output="${2:-build/restore/original-8MB.bin}"

if [[ "$port" != /dev/* ]]; then
    echo "Serial port must be an absolute /dev path: $port" >&2
    exit 2
fi
if [[ -e "$output" ]]; then
    echo "Refusing to overwrite existing restore image: $output" >&2
    exit 1
fi

if command -v esptool.py >/dev/null 2>&1; then
    tool=(esptool.py)
elif command -v esptool >/dev/null 2>&1; then
    tool=(esptool)
else
    tool=(python3 -m esptool)
fi

mkdir -p "$(dirname -- "$output")"
echo "Reading 8 MB flash from $port to $output (no writes)."
"${tool[@]}" --chip esp32c3 --port "$port" --baud 460800 \
    read_flash 0 0x800000 "$output"

if command -v shasum >/dev/null 2>&1; then
    shasum -a 256 "$output"
elif command -v sha256sum >/dev/null 2>&1; then
    sha256sum "$output"
fi
echo "Keep this file private: it contains the device's original firmware and data."
