FROM ubuntu:24.04
ARG ARDUINO_CLI_VERSION=1.3.1
ARG ESP32_CORE_VERSION=3.3.8
ARG FLIXPERIPH_VERSION=1.10.3
ARG MAVLINK_VERSION=2.0.29
ENV ARDUINO_DIRECTORIES_DATA=/opt/arduino/data \
    ARDUINO_DIRECTORIES_DOWNLOADS=/opt/arduino/downloads \
    ARDUINO_DIRECTORIES_USER=/opt/arduino/user \
    ARDUINO_NETWORK_CONNECTION_TIMEOUT=300s \
    ESP32_INDEX=https://espressif.github.io/arduino-esp32/package_esp32_index.json
RUN apt-get update && apt-get install -y --no-install-recommends ca-certificates curl make g++ python3 xz-utils unzip && rm -rf /var/lib/apt/lists/*
RUN set -eux; \
    arch="$(dpkg --print-architecture)"; \
    case "$arch" in amd64) suffix=Linux_64bit;; arm64) suffix=Linux_ARM64;; *) exit 1;; esac; \
    curl -fsSL "https://github.com/arduino/arduino-cli/releases/download/v${ARDUINO_CLI_VERSION}/arduino-cli_${ARDUINO_CLI_VERSION}_${suffix}.tar.gz" -o /tmp/cli.tar.gz; \
    tar -xzf /tmp/cli.tar.gz -C /usr/local/bin arduino-cli; \
    rm /tmp/cli.tar.gz
RUN arduino-cli core update-index --additional-urls "$ESP32_INDEX" && \
    arduino-cli core install "esp32:esp32@$ESP32_CORE_VERSION" --additional-urls "$ESP32_INDEX" && \
    arduino-cli lib update-index && \
    arduino-cli lib install "FlixPeriph@$FLIXPERIPH_VERSION" "MAVLink@$MAVLINK_VERSION" && \
    arduino-cli cache clean && chmod -R a+rX /opt/arduino
WORKDIR /workspace
