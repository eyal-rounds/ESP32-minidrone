SHELL := /bin/bash
.DEFAULT_GOAL := build
IMAGE ?= xw-drone-builder:3.3.8
TARGET ?= esp32
SKETCH := source/XW-Drone-main/XW-Drone
OUT := $(CURDIR)/dist/$(TARGET)
ESP32_FQBN := esp32:esp32:esp32:CPUFreq=240,FlashFreq=80,FlashMode=qio,FlashSize=4M,PartitionScheme=default,DebugLevel=none,PSRAM=disabled,LoopCore=1,EventsCore=1
FQBN ?= $(if $(filter esp32,$(TARGET)),$(ESP32_FQBN),esp32:esp32:$(TARGET))
.PHONY: image build compile all clean
image:
	docker build -t "$(IMAGE)" .
build: image
	$(MAKE) compile TARGET="$(TARGET)" FQBN="$(FQBN)"
compile:
	@mkdir -p "$(OUT)"
	docker run --rm --user "$$(id -u):$$(id -g)" -e HOME=/tmp -e ARDUINO_BUILD_CACHE_PATH=/tmp/arduino-cache -e ARDUINO_DIRECTORIES_DOWNLOADS=/tmp/arduino-downloads -v "$(CURDIR):/workspace:ro" -v "$(OUT):/out" "$(IMAGE)" arduino-cli compile --fqbn "$(FQBN)" --build-path /out "/workspace/$(SKETCH)"
	@test -s "$(OUT)/XW-Drone.ino.bin"
	@test -s "$(OUT)/XW-Drone.ino.merged.bin"
all: image
	$(MAKE) compile TARGET=esp32
	$(MAKE) compile TARGET=esp32c3
	$(MAKE) compile TARGET=esp32s3
clean:
	rm -rf "$(CURDIR)/dist"

.PHONY: tests test-native
tests: image
	$(MAKE) test-native
test-native:
	docker run --rm --network none -v "$(CURDIR):/workspace:ro" "$(IMAGE)" bash tests/run.sh
