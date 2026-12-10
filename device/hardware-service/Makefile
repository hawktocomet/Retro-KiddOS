CXX ?= g++
CPPFLAGS ?=
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -Wpedantic
LDFLAGS ?=

BUILD_DIR := build
SERVICE := $(BUILD_DIR)/retropixel-server
BRIGHTNESS_TEST := $(BUILD_DIR)/brightness-policy-test
VOLUME_TEST := $(BUILD_DIR)/volume-policy-test
TIMEOUT_TEST := $(BUILD_DIR)/music-screen-timeout-policy-test
BRIGHTNESS_STORE_TEST := $(BUILD_DIR)/brightness-settings-store-test
BRIGHTNESS_LIMIT_TEST := $(BUILD_DIR)/brightness-limit-store-test
POCKET_DISPLAY_TEST := $(BUILD_DIR)/music-pocket-display-policy-test

.PHONY: all test clean

all: $(SERVICE)

$(BUILD_DIR):
	mkdir -p $@

$(SERVICE): main.cpp VolumeController.cpp VolumeController.hpp BrightnessPolicy.hpp BrightnessSettingsStore.hpp BrightnessLimitStore.hpp VolumePolicy.hpp MusicScreenTimeoutPolicy.hpp MusicPocketDisplayPolicy.hpp ../shared/AudioPolicy.hpp ../shared/AudioOutputPolicy.hpp ../shared/AudioSettingsStore.hpp ../shared/MuteDebouncePolicy.hpp ../shared/HardwareControlProtocol.hpp ../shared/MusicPocketPolicy.hpp | $(BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) main.cpp VolumeController.cpp $(LDFLAGS) -o $@

$(BRIGHTNESS_TEST): tests/BrightnessPolicy_test.cpp BrightnessPolicy.hpp | $(BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/BrightnessPolicy_test.cpp $(LDFLAGS) -o $@

$(VOLUME_TEST): tests/VolumePolicy_test.cpp VolumePolicy.hpp | $(BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/VolumePolicy_test.cpp $(LDFLAGS) -o $@

$(TIMEOUT_TEST): tests/MusicScreenTimeoutPolicy_test.cpp MusicScreenTimeoutPolicy.hpp | $(BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/MusicScreenTimeoutPolicy_test.cpp $(LDFLAGS) -o $@

$(BRIGHTNESS_STORE_TEST): tests/BrightnessSettingsStore_test.cpp BrightnessSettingsStore.hpp BrightnessPolicy.hpp | $(BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/BrightnessSettingsStore_test.cpp $(LDFLAGS) -o $@

$(BRIGHTNESS_LIMIT_TEST): tests/BrightnessLimitStore_test.cpp BrightnessLimitStore.hpp | $(BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/BrightnessLimitStore_test.cpp $(LDFLAGS) -o $@

$(POCKET_DISPLAY_TEST): tests/MusicPocketDisplayPolicy_test.cpp MusicPocketDisplayPolicy.hpp MusicScreenTimeoutPolicy.hpp | $(BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/MusicPocketDisplayPolicy_test.cpp $(LDFLAGS) -o $@

test: $(BRIGHTNESS_TEST) $(VOLUME_TEST) $(TIMEOUT_TEST) $(BRIGHTNESS_STORE_TEST) $(BRIGHTNESS_LIMIT_TEST) $(POCKET_DISPLAY_TEST)
	$(BRIGHTNESS_TEST)
	$(VOLUME_TEST)
	$(TIMEOUT_TEST)
	$(BRIGHTNESS_STORE_TEST)
	$(BRIGHTNESS_LIMIT_TEST)
	$(POCKET_DISPLAY_TEST)

clean:
	rm -rf $(BUILD_DIR)
