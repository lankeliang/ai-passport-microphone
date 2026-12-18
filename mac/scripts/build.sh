#!/bin/bash
set -euo pipefail

MAC_DIR="$(cd "$(dirname "$0")/.." && pwd)"
REPO_DIR="$(cd "$MAC_DIR/.." && pwd)"
BUILD_DIR="$MAC_DIR/build"
OBJ_DIR="$BUILD_DIR/obj"
BUNDLE_DIR="$BUILD_DIR/AI Passport Microphone.driver"
HELPER_PATH="$BUILD_DIR/ai-passport-mic-helper"

CC="${CC:-$(xcrun --find clang)}"
SDKROOT="${SDKROOT:-$(xcrun --show-sdk-path)}"
DEPLOYMENT_TARGET="${MACOSX_DEPLOYMENT_TARGET:-13.0}"
ARCHS="${ARCHS:-arm64 x86_64}"

COMMON_FLAGS=(
    -std=c11
    -O2
    -g
    -Wall
    -Wextra
    -Werror
    -isysroot "$SDKROOT"
    -mmacosx-version-min="$DEPLOYMENT_TARGET"
    -I"$MAC_DIR/src"
    -I"$REPO_DIR/components/mic_protocol/include"
)

rm -rf "$OBJ_DIR"
rm -rf "$BUNDLE_DIR"
rm -f "$HELPER_PATH"
mkdir -p "$OBJ_DIR"
mkdir -p "$BUNDLE_DIR/Contents/MacOS"

HELPER_SOURCES=(helper_main audio_ring audio_sink mic_stream mic_receiver pcm_resampler serial_port)
DRIVER_SLICES=()
HELPER_SLICES=()

for arch in $ARCHS; do
    arch_dir="$OBJ_DIR/$arch"
    mkdir -p "$arch_dir"

    "$CC" "${COMMON_FLAGS[@]}" -arch "$arch" \
        -c "$MAC_DIR/driver/AIPassportMicrophoneDriver.c" \
        -o "$arch_dir/AIPassportMicrophoneDriver.o"

    for source in "${HELPER_SOURCES[@]}"; do
        "$CC" "${COMMON_FLAGS[@]}" -arch "$arch" \
            -c "$MAC_DIR/src/$source.c" -o "$arch_dir/$source.o"
    done
    "$CC" "${COMMON_FLAGS[@]}" -arch "$arch" \
        -c "$REPO_DIR/components/mic_protocol/mic_protocol.c" \
        -o "$arch_dir/mic_protocol.o"

    "$CC" "${COMMON_FLAGS[@]}" -arch "$arch" -bundle \
        "$arch_dir/AIPassportMicrophoneDriver.o" \
        -framework CoreAudio -framework CoreFoundation \
        -o "$arch_dir/AIPassportMicrophoneDriver"

    helper_objects=()
    for source in "${HELPER_SOURCES[@]}"; do
        helper_objects+=("$arch_dir/$source.o")
    done
    helper_objects+=("$arch_dir/mic_protocol.o")
    "$CC" "${COMMON_FLAGS[@]}" -arch "$arch" \
        "${helper_objects[@]}" \
        -framework CoreAudio -framework CoreFoundation \
        -o "$arch_dir/ai-passport-mic-helper"

    DRIVER_SLICES+=("$arch_dir/AIPassportMicrophoneDriver")
    HELPER_SLICES+=("$arch_dir/ai-passport-mic-helper")
done

DRIVER_PATH="$BUNDLE_DIR/Contents/MacOS/AIPassportMicrophoneDriver"
if [ "${#DRIVER_SLICES[@]}" -gt 1 ]; then
    lipo -create "${DRIVER_SLICES[@]}" -output "$DRIVER_PATH"
    lipo -create "${HELPER_SLICES[@]}" -output "$HELPER_PATH"
else
    cp "${DRIVER_SLICES[0]}" "$DRIVER_PATH"
    cp "${HELPER_SLICES[0]}" "$HELPER_PATH"
fi

cp "$MAC_DIR/driver/Info.plist" "$BUNDLE_DIR/Contents/Info.plist"
chmod 0755 "$DRIVER_PATH" "$HELPER_PATH"

plutil -lint "$BUNDLE_DIR/Contents/Info.plist" >/dev/null
codesign --force --sign - "$BUNDLE_DIR"
codesign --force --sign - "$HELPER_PATH"
codesign --verify --strict --verbose=2 "$BUNDLE_DIR"
codesign --verify --strict --verbose=2 "$HELPER_PATH"

echo "Built: $BUNDLE_DIR"
echo "Built: $HELPER_PATH"
echo "Architectures: $(lipo -archs "$HELPER_PATH")"
