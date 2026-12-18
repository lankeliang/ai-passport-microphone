MAC_DIR := $(CURDIR)/
REPO_DIR := $(CURDIR)/..
BUILD_DIR := $(MAC_DIR)build
TEST_DIR := $(BUILD_DIR)/tests
CC := $(shell xcrun --find clang)
SDKROOT ?= $(shell xcrun --show-sdk-path)
MACOSX_DEPLOYMENT_TARGET ?= 13.0
SANITIZERS ?= address,undefined

TEST_FLAGS := -std=c11 -O1 -g -Wall -Wextra -Werror \
	-isysroot "$(SDKROOT)" -mmacosx-version-min="$(MACOSX_DEPLOYMENT_TARGET)" \
	-I"$(MAC_DIR)src" -I"$(REPO_DIR)/components/mic_protocol/include"
ifneq ($(strip $(SANITIZERS)),)
TEST_FLAGS += -fsanitize=$(SANITIZERS) -fno-omit-frame-pointer
endif

.PHONY: all build test verify clean

all: build test

build:
	"$(MAC_DIR)scripts/build.sh"

test:
	@mkdir -p "$(TEST_DIR)"
	"$(CC)" $(TEST_FLAGS) \
		"$(MAC_DIR)tests/test_mic_stream.c" "$(MAC_DIR)src/mic_stream.c" \
		"$(REPO_DIR)/components/mic_protocol/mic_protocol.c" \
		-o "$(TEST_DIR)/test_mic_stream"
	"$(CC)" $(TEST_FLAGS) \
		"$(MAC_DIR)tests/test_pcm_resampler.c" "$(MAC_DIR)src/pcm_resampler.c" \
		-o "$(TEST_DIR)/test_pcm_resampler"
	"$(CC)" $(TEST_FLAGS) \
		"$(MAC_DIR)tests/test_audio_ring.c" "$(MAC_DIR)src/audio_ring.c" \
		-o "$(TEST_DIR)/test_audio_ring"
	"$(CC)" $(TEST_FLAGS) \
		"$(MAC_DIR)tests/test_mic_receiver.c" "$(MAC_DIR)src/mic_receiver.c" \
		"$(MAC_DIR)src/mic_stream.c" "$(MAC_DIR)src/pcm_resampler.c" \
		"$(MAC_DIR)src/audio_ring.c" \
		"$(REPO_DIR)/components/mic_protocol/mic_protocol.c" \
		-o "$(TEST_DIR)/test_mic_receiver"
	"$(TEST_DIR)/test_mic_stream"
	"$(TEST_DIR)/test_pcm_resampler"
	"$(TEST_DIR)/test_audio_ring"
	"$(TEST_DIR)/test_mic_receiver"

verify:
	@test -d "$(BUILD_DIR)/AI Passport Microphone.driver"
	@test -x "$(BUILD_DIR)/ai-passport-mic-helper"
	plutil -lint "$(BUILD_DIR)/AI Passport Microphone.driver/Contents/Info.plist"
	codesign --verify --deep --strict --verbose=2 "$(BUILD_DIR)/AI Passport Microphone.driver"
	codesign --verify --strict --verbose=2 "$(BUILD_DIR)/ai-passport-mic-helper"
	file "$(BUILD_DIR)/AI Passport Microphone.driver/Contents/MacOS/AIPassportMicrophoneDriver"
	file "$(BUILD_DIR)/ai-passport-mic-helper"
	lipo -archs "$(BUILD_DIR)/AI Passport Microphone.driver/Contents/MacOS/AIPassportMicrophoneDriver"
	lipo -archs "$(BUILD_DIR)/ai-passport-mic-helper"
	otool -L "$(BUILD_DIR)/AI Passport Microphone.driver/Contents/MacOS/AIPassportMicrophoneDriver"
	otool -L "$(BUILD_DIR)/ai-passport-mic-helper"

clean:
	rm -rf -- "$(MAC_DIR)build"
