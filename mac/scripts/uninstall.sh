#!/bin/bash
set -euo pipefail

LABEL="com.aipassport.microphone.helper"
HAL_DIR="/Library/Audio/Plug-Ins/HAL"
DRIVER_DEST="$HAL_DIR/AI Passport Microphone.driver"
APP_SUPPORT_DIR="$HOME/Library/Application Support/AI Passport Microphone"
BIN_DIR="$APP_SUPPORT_DIR/bin"
HELPER_DEST="$BIN_DIR/ai-passport-mic-helper"
PLIST_DEST="$HOME/Library/LaunchAgents/$LABEL.plist"
GUI_DOMAIN="gui/$(id -u)"

case "${1:-}" in
    -h|--help)
        echo "Usage: $0"
        echo "Stops this user's helper LaunchAgent, removes its user files, and removes"
        echo "the system-wide HAL driver (using sudo if present). It does not restart"
        echo "coreaudiod automatically."
        exit 0
        ;;
    "")
        ;;
    *)
        echo "Unknown argument: $1" >&2
        exit 2
        ;;
esac

if [ "$(id -u)" -eq 0 ]; then
    echo "Run this uninstaller as your normal user, not with sudo." >&2
    exit 1
fi
if [ -z "${HOME:-}" ] || [ "$HOME" = "/" ]; then
    echo "HOME is not a normal user home directory." >&2
    exit 1
fi

if launchctl print "$GUI_DOMAIN/$LABEL" >/dev/null 2>&1; then
    launchctl bootout "$GUI_DOMAIN/$LABEL"
fi

rm -f "$PLIST_DEST"
if [ -d "$DRIVER_DEST" ]; then
    echo "Administrator access is required to remove the HAL driver in $HAL_DIR"
    /usr/bin/sudo /bin/rm -rf "$DRIVER_DEST"
fi
rm -f "$HELPER_DEST"
rmdir "$BIN_DIR" "$APP_SUPPORT_DIR" 2>/dev/null || true

echo "Removed the AI Passport Microphone helper and (if present) system-wide driver."
echo "Restart Core Audio to unload the driver (not done automatically):"
echo "  sudo killall coreaudiod"
