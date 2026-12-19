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

GitHub Actions builds all three targets and uploads only the merged flashable binary for each. Builds do not flash hardware. Compilation alone does not validate flight behavior.

## GitHub Releases

Every successful branch push or manual branch build publishes a release tagged with the workflow run number (a plain integer, e.g. `6`). Pull request runs still compile and upload Actions artifacts but do not publish releases, avoiding duplicate releases and write permissions on PR code. Builds on non-default branches are prereleases. Failed or PR-only runs can leave gaps in the numbering. Rerunning a workflow retains the same number and replaces assets only if its release tag points to the same commit. Tag pushes do not start builds.

Each release includes exactly three custom assets: `XW-Drone-esp32-<version>.bin`, `XW-Drone-esp32c3-<version>.bin`, and `XW-Drone-esp32s3-<version>.bin`. Download only the binary for your chip. These are complete merged images; flash at address `0x0`, not `0x10000`. No extraction or separate bootloader or partition files are needed. GitHub automatically attaches source-code archives; ignore those. Actions artifact downloads may still be ZIP-wrapped by GitHub, but each contains only the merged binary. Use Releases for direct `.bin` downloads.

For example, with esptool v5 and an ESP32-C3, run:

```sh
esptool --chip esp32c3 --port /dev/ttyACM0 write-flash 0x0 XW-Drone-esp32c3-12.bin
```

Substitute the actual chip, serial port, and downloaded filename. Disconnect motor power or remove propellers before testing. A full merged flash image can overwrite existing flash settings.

The Arduino sketch is located at `source/XW-Drone-main/XW-Drone/XW-Drone.ino`. Original hardware schematics, Windows USB driver and archived firmware are under `schematics/`, `CH340-driver/` and `firmware/` respectively. Archived binaries are unchanged; use current CI releases for updated firmware.
