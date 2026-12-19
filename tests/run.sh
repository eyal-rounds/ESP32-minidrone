#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT
for target in ESP32 ESP32C3 ESP32S3; do
  echo "Testing $target"
  g++ -std=c++17 -O1 -g -fsanitize=undefined -fno-sanitize-recover=all -D"CONFIG_IDF_TARGET_$target" -Itests/stubs -I"source/XW-Drone-main/XW-Drone" tests/flight.cpp -o "$out/test"
  "$out/test"
done
