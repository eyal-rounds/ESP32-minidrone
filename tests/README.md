# Native software-in-the-loop tests

Run `make tests` or `make test-native` after building the SDK image. The harness compiles the actual battery, motor, estimator, control, safety and time sketch files with deterministic Arduino API substitutes. It runs for all three board configurations, with undefined behavior sanitizer. No network or hardware is needed. A failing assertion blocks firmware compilation and release in CI.

ADC readings are injected in millivolts; gyro and acceleration vectors are injected at the estimator boundary; PWM writes are recorded and attachment failure can be injected. This does not emulate the ESP32 CPU, SPI registers, Wi-Fi, RTOS, or flight physics. Hardware and MCU-level tests are still needed. No test code is linked into release firmware.
