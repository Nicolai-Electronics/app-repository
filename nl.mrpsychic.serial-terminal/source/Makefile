# SPDX-License-Identifier: MIT
# Purpose: build and install the Tanmatsu serial terminal app.
# Relation: CMakeLists.txt defines the firmware; main/ holds sources. The install
# target uploads the resulting application.bin to AppFS through BadgeLink.
#
# Typical use:
#   make build
#   make install BADGELINK=/path/to/badgelink/tools/badgelink.sh
#   make run     BADGELINK=/path/to/badgelink/tools/badgelink.sh

DEVICE          ?= tanmatsu
IDF_TARGET      ?= esp32p4
IDF_VERSION     ?= v6.0.2
BUILD           ?= build/$(DEVICE)
SDKCONFIG       ?= sdkconfig_$(DEVICE)
SDKCONFIG_DEFAULTS ?= sdkconfigs/general;sdkconfigs/$(DEVICE)

# BadgeLink command-line client (clone badgeteam/esp32-component-badgelink).
BADGELINK       ?= badgelink/tools/badgelink.sh

# AppFS identity shown by the launcher.
APP_SLUG        ?= serialterminal
APP_TITLE       ?= Serial terminal
APP_VERSION     ?= 13

# ESP-IDF discovery. The default matches the layout used by the Badge.Team
# templates; override IDF_PATH / IDF_TOOLS_PATH or use the Docker target.
IDF_PATH        ?= $(shell if [ -f .IDF_PATH ]; then cat .IDF_PATH; elif [ -d "$(HOME)/.espressif/$(IDF_VERSION)/esp-idf" ]; then echo "$(HOME)/.espressif/$(IDF_VERSION)/esp-idf"; else echo "$(HOME)/esp-idf"; fi)
IDF_TOOLS_PATH  ?= $(shell if [ -f .IDF_TOOLS_PATH ]; then cat .IDF_TOOLS_PATH; elif [ -d "$(HOME)/.espressif/tools" ]; then echo "$(HOME)/.espressif/tools"; else echo "$(HOME)/.espressif/tools"; fi)
IDF_SOURCE      ?= $(IDF_PATH)/export.sh

MAKEFLAGS += --silent
SHELL := /usr/bin/env bash

IDF_PARAMS := -B $(BUILD) -DDEVICE=$(DEVICE) \
	-DSDKCONFIG_DEFAULTS="$(SDKCONFIG_DEFAULTS)" \
	-DSDKCONFIG=$(SDKCONFIG) -DIDF_TARGET=$(IDF_TARGET)

export IDF_TOOLS_PATH

.PHONY: all build clean install run flash monitor flashmonitor check-sdk print-sdk docker-build

all: build

build: check-sdk
	source "$(IDF_SOURCE)" >/dev/null && \
		idf.py $(IDF_PARAMS) build

clean:
	rm -rf $(BUILD) managed_components dependencies.lock

install: build
	$(BADGELINK) appfs upload $(APP_SLUG) "$(APP_TITLE)" $(APP_VERSION) $(BUILD)/application.bin

run:
	$(BADGELINK) start $(APP_SLUG)

flash: build
	source "$(IDF_SOURCE)" >/dev/null && \
		idf.py $(IDF_PARAMS) -p $(PORT) flash

monitor:
	source "$(IDF_SOURCE)" >/dev/null && \
		idf.py $(IDF_PARAMS) -p $(PORT) monitor

flashmonitor: build
	source "$(IDF_SOURCE)" >/dev/null && \
		idf.py $(IDF_PARAMS) -p $(PORT) flash monitor

# Build inside the official ESP-IDF container, so only Docker is required on
# the host. Output stays in ./build/tanmatsu as usual.
docker-build:
	../scripts/build-serial-terminal.sh

check-sdk:
	@if [ -f "$(IDF_SOURCE)" ]; then \
		echo "ESP-IDF $(IDF_VERSION) found at $(IDF_PATH)"; \
	else \
		echo "ESP-IDF $(IDF_VERSION) not found at $(IDF_PATH)."; \
		echo "Install it, set IDF_PATH/IDF_TOOLS_PATH, or run 'make docker-build'."; \
		exit 1; \
	fi

print-sdk:
	@echo "IDF_PATH=$(IDF_PATH)"
	@echo "IDF_TOOLS_PATH=$(IDF_TOOLS_PATH)"
	@echo "IDF_SOURCE=$(IDF_SOURCE)"
