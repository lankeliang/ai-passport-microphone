#!/bin/bash
set -euo pipefail

MAC_DIR="$(cd "$(dirname "$0")/.." && pwd)"
BUILD_DIR="$MAC_DIR/build"
DRIVER_SOURCE="$BUILD_DIR/AI Passport Microphone.driver"
HELPER_SOURCE="$BUILD_DIR/ai-passport-mic-helper"

LABEL="com.aipassport.microphone.helper"
SINK_UID="com.aipassport.microphone.receiver"
HAL_DIR="/Library/Audio/Plug-Ins/HAL"
DRIVER_DEST="$HAL_DIR/AI Passport Microphone.driver"
APP_SUPPORT_DIR="$HOME/Library/Application Support/AI Passport Microphone"
BIN_DIR="$APP_SUPPORT_DIR/bin"
HELPER_DEST="$BIN_DIR/ai-passport-mic-helper"
AGENTS_DIR="$HOME/Library/LaunchAgents"
PLIST_DEST="$AGENTS_DIR/$LABEL.plist"
GUI_DOMAIN="gui/$(id -u)"

case "${1:-}" in
    -h|--help)
        echo "Usage: $0"
        echo "Installs the AudioServerPlugIn driver system-wide under $HAL_DIR"
        echo "(using sudo for that copy and its signature), and installs the helper"
        echo "and its LaunchAgent for the current user. It never restarts coreaudiod."
        echo "Run 'make -C mac build' first. Run as your normal user, not with sudo."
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
    echo "Run this installer as your normal user, not with sudo." >&2
    echo "It uses sudo only for the /Library driver copy, keeping the LaunchAgent in your user session." >&2
    exit 1
fi
if [ -z "${HOME:-}" ] || [ "$HOME" = "/" ]; then
    echo "HOME is not a normal user home directory." >&2
    exit 1
fi
if [ ! -d "$DRIVER_SOURCE" ] || [ ! -x "$HELPER_SOURCE" ]; then
    echo "Build artifacts are missing. Run: cd \"$MAC_DIR\" && make build" >&2
    exit 1
fi

# Apple documents /Library/Audio/Plug-Ins/HAL as the AudioServerPlugIn location.
# The visible sudo prompt covers only the driver copy and its ad-hoc signature.
echo "Administrator access is required to install the HAL driver in $HAL_DIR"
/usr/bin/sudo /bin/mkdir -p "$HAL_DIR"
/usr/bin/sudo /bin/rm -rf "$DRIVER_DEST"
/usr/bin/sudo /bin/cp -R "$DRIVER_SOURCE" "$DRIVER_DEST"
/usr/bin/sudo /usr/bin/codesign --force --sign - "$DRIVER_DEST"
/usr/bin/sudo /usr/bin/codesign --verify --deep --strict --verbose=2 "$DRIVER_DEST"

# Replace an earlier copy of this helper's LaunchAgent before changing user files.
if launchctl print "$GUI_DOMAIN/$LABEL" >/dev/null 2>&1; then
    launchctl bootout "$GUI_DOMAIN/$LABEL"
fi

mkdir -p "$BIN_DIR" "$AGENTS_DIR"
cp "$HELPER_SOURCE" "$HELPER_DEST"
chmod 0755 "$HELPER_DEST"

codesign --force --sign - "$HELPER_DEST"
codesign --verify --strict --verbose=2 "$HELPER_DEST"

PLIST_TEMP="$(mktemp "${TMPDIR:-/tmp}/aipassport-helper.XXXXXX")"
trap 'rm -f -- "$PLIST_TEMP"' EXIT
/usr/bin/plutil -create xml1 "$PLIST_TEMP"
/usr/bin/plutil -insert Label -string "$LABEL" "$PLIST_TEMP"
/usr/bin/plutil -insert ProgramArguments -array "$PLIST_TEMP"
/usr/bin/plutil -insert ProgramArguments.0 -string "$HELPER_DEST" "$PLIST_TEMP"
/usr/bin/plutil -insert ProgramArguments.1 -string "--uid" "$PLIST_TEMP"
/usr/bin/plutil -insert ProgramArguments.2 -string "$SINK_UID" "$PLIST_TEMP"
/usr/bin/plutil -insert RunAtLoad -bool YES "$PLIST_TEMP"
/usr/bin/plutil -insert KeepAlive -bool YES "$PLIST_TEMP"
/usr/bin/plutil -insert ThrottleInterval -integer 2 "$PLIST_TEMP"
plutil -lint "$PLIST_TEMP" >/dev/null
mv "$PLIST_TEMP" "$PLIST_DEST"
trap - EXIT
chmod 0644 "$PLIST_DEST"

if ! launchctl bootstrap "$GUI_DOMAIN" "$PLIST_DEST"; then
    echo "The files were installed but launchctl bootstrap failed." >&2
    echo "Inspect with: launchctl print $GUI_DOMAIN/$LABEL" >&2
    exit 1
fi

echo "Installed system-wide driver: $DRIVER_DEST"
echo "Installed helper: $HELPER_DEST"
echo "Loaded LaunchAgent: $PLIST_DEST"
echo
echo "IMPORTANT: Core Audio must be restarted so coreaudiod loads the driver."
echo "This installer did not do that. Run explicitly:"
echo "  sudo killall coreaudiod"
echo
echo "Afterward choose 'AI Passport Microphone' as the input in System Settings"
echo "> Sound, or in the call application. No default device was changed."
echo "The helper waits for USB CDC and the hidden sink and reconnects automatically."
