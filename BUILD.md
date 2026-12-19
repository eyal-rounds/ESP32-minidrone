# Building XW-Drone

Install Docker and GNU Make on the host. No Arduino IDE or SDK installation is needed.

- `make` builds the Docker image and compiles the original ESP32 Dev Module target.
- `make all` builds ESP32, ESP32-C3 and ESP32-S3.
- `make build TARGET=esp32c3` builds only C3.
- `make build TARGET=esp32s3` builds only S3.
- `make compile TARGET=esp32` reuses an already built Docker image.
- Override `FQBN` to select a different board or board options.
- `make clean` removes generated dist files.

The original Windows build metadata identifies Espressif Arduino core 3.3.8 and the generic ESP32 board with 4 MB flash, QIO, 80 MHz flash and default partitions. The default ESP32 build matches those compile settings. C3 and S3 use generic board defaults; check actual hardware and flash configuration before flashing.

Docker pins Arduino CLI 1.3.1, ESP32 core 3.3.8, FlixPeriph 1.10.3 (includes SBUS and IMU drivers), and MAVLink 2.0.29. The exact original library versions were not recorded; these are releases available around the original firmware date.

Generated firmware is placed under dist/<target>/, including the application, bootloader, partitions and merged binary. The merged image is intended for flash address 0x0 on the matching board. Do not flash a different target's image. Existing checked-in binaries are not overwritten.

GitHub Actions builds all three targets and uploads separate firmware artifacts. Builds do not flash hardware or publish releases. Compilation alone does not validate flight behavior.

## GitHub Releases

Every successful branch push or manual branch build publishes a release tagged with the workflow run number (a plain integer, e.g. `6`). Pull request runs still compile and upload Actions artifacts but do not publish releases, avoiding duplicate releases and write permissions on PR code. Builds on non-default branches are prereleases. Failed or PR-only runs can leave gaps in the numbering. Rerunning a workflow retains the same number and replaces assets only if its release tag points to the same commit. Tag pushes do not start builds.

Each release includes three target-specific ZIP archives containing the CI firmware artifacts and a SHA256SUMS file for integrity verification.
