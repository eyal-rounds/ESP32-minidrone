# XW Drone web controller — user guide

Scope: firmware on PR #6 at 1854a8c (flight safety branch). The older main firmware differs in arming checks, motor-test output and console restrictions. This guide documents existing behavior, not proposed features. See [diagnostic interfaces](DIAGNOSTICS_API.md) for programmatic access.

## Connect and prepare

Remove propellers and disconnect motor power where practical for all bench diagnostics and calibration. Use the configured drone Wi-Fi access point (default SSID `XW_Drone_WiFi`; factory password is `12345678` if unchanged). Open http://192.168.4.1:8080/ in a browser. In station mode use the drone's assigned IP and port 8080. The page is served directly by the ESP32. There is no separate application, cloud service or login. Use only a trusted isolated network; the control and console interfaces are not authenticated.

## Status bar

| Display | Meaning and limitations |
|---|---|
| Connected / Disconnected | Browser HTTP request success/failure; three consecutive failed control/heartbeat requests mark disconnected. Initially optimistic; not proof of a safe control link. |
| Armed / Disarmed | Firmware arm flag returned with control requests; not actual motor rotation feedback. |
| Mode | Direct (0), Acro (1), Stabilize (2), Alt Hold (3), Auto (4). Alt Hold and general autonomous flight are not implemented as usable flight modes. |
| Battery | Estimated battery terminal voltage, refreshed by HTTP polling every 2 s. A value at or below 0.5 V is displayed as a dash. Not percentage, current or regulator output. |
| Latency | Browser HTTP response latency, average of ten samples (initially zeros). Not IMU or motor control latency. |
| Packet loss | Browser display is not reliable: sent counter increments, but lost counter is never incremented in current code. |
| Throttle | Local joystick request, 0–100%; not actual PWM or thrust measurement. |
| Yaw, Roll, Pitch | Local curved stick values, -100 to +100; not measured attitude angles or rates. |

## Joysticks and buttons

Left stick requests throttle (vertical) and yaw (horizontal); right stick requests pitch (vertical) and roll (horizontal). The left stick starts at zero throttle and returns to zero on release in supported modes; other axes return to center. The browser applies 40% exponential shaping to attitude axes. Firmware applies its own dead zones and scaling. Input updates are checked every 50 ms and resent about every 200 ms when unchanged; browser scheduling/network delays can affect timing.

| Button | Existing behavior |
|---|---|
| Arm | Unlocks the motors so the drone can respond to the sticks. The propellers may start spinning immediately, even with the throttle down. |
| Disarm | Locks the motors and stops them. Use after landing or whenever you finish using the drone. |
| E-stop | Requests disarm and zero thrust. Software command over Wi-Fi, not a physical emergency stop or guaranteed delivery. |
| Mode | Cycles Stabilize to Acro; the next Alt Hold request is rejected and returns to Stabilize. Direct and Auto can be selected via console but are not normal web modes. |
| Debug | Opens/closes the text console and enables/disables capture of firmware print output. |

Stabilize requests attitude angles; Acro requests angular rates. Neither holds position or altitude. Direct bypasses the normal attitude/rate controller. Auto is also used internally for failsafe descent, which is open-loop, not altitude-controlled. Do not use unsupported modes as a substitute for a tested flight mode.

## Arm and Disarm — what you need to know

Think of **Arm** as unlocking the motors and **Disarm** as locking them again. Connecting to Wi-Fi does not unlock the motors.

Before you use the drone, keep it disarmed until you are ready. Put it on a stable surface, keep people clear of the propellers, and make sure the left stick is all the way down. Press Arm only when ready for the motors to turn. Check that the display changes to Armed. If it stays Disarmed, do not repeatedly press Arm: check that the battery is charged, the connection is stable, and the drone is resting still. If it still refuses, switch it off and ask for assistance.

After landing, lower the throttle and press Disarm. Check that the display says Disarmed and that the propellers actually stop. Keep it disarmed when carrying, adjusting or calibrating it. Disconnect the battery before touching the propellers. For bench checks remove the propellers entirely.

E-stop is for an emergency. It requests an immediate motor stop; in the air this can cause the drone to fall. It is not a physical switch and cannot guarantee delivery if Wi-Fi has failed.

## Debug console

Open Debug, enter a command and press Send or Enter. Up/down arrow keys recall up to 20 previous commands. The panel retains up to 200 displayed lines, while the firmware has only 50 lines of 239 characters each. It polls approximately every 500 ms, faster when catching up. Logs can be lost if output exceeds the ring capacity. Commands are queued asynchronously (four slots; maximum 63 characters on safety branch). On PR #6 web commands are rejected while armed or in maintenance, and CLI commands other than disarm are blocked while armed. Use the physical serial console for recovery/maintenance; do not rely on the web console for emergency stopping.

### Command reference

| Command | Purpose |
|---|---|
| help / motd | Command help. |
| p | List current runtime parameters (not a direct NVS dump). |
| p NAME | Read a named parameter, case-insensitive. |
| p NAME VALUE | Change parameter; some apply immediately, others only at restart. Parameter validation is incomplete. |
| preset | **Destructive:** clear parameter namespace and restart. Do not use as a save command. |
| ps | Estimated roll, pitch, yaw in degrees. |
| psq | Estimated quaternion w, x, y, z. |
| imu | Sensor status, model, WHO_AM_I, loop rate, processed and raw gyro/accel, calibration and landed flag. Raw sampling can fail; not a continuous stream. |
| time | Uptime in seconds, loop rate Hz, last dt seconds. |
| rc | 16 SBUS channel values, normalized inputs, last control timestamp, mode and armed flag. |
| mot | Requested normalized motor outputs, not RPM/current/physical feedback. |
| wifi | Wi-Fi mode, IP, MAC, SSID, connection information and MAVLink peer; password masked. |
| sys | Chip, chip temperature, free heap, FreeRTOS task information. |
| log | Print flight log CSV column names. |
| log dump | Print header and buffered flight log rows; ring order is not necessarily chronological. |
| ca | Six-position accelerometer calibration (see below). |
| cr | Guided external SBUS receiver calibration; not needed for browser joysticks. |
| mfr / mfl / mrr / mrl | Individual front-right/front-left/rear-right/rear-left motor test. Safety branch uses 30% normalized output for about 3 s; main previously used full output. Remove propellers. |
| arm / disarm | Request arm / disarm; use visible web buttons rather than console in ordinary operation. |
| raw / stab / acro / auto | Set firmware mode; not all modes are complete. |
| ap SSID PASSWORD / sta SSID PASSWORD | Configure AP or station credentials; reboot to apply, mode also depends on WIFI_MODE. Credentials can appear in console echo/logs. |
| reset | Reset attitude quaternion and gyro bias filter, not factory reset. |
| reboot | Restart ESP32. |

### Calibration and diagnostics

For bench calibration keep the aircraft disarmed and propellers removed. Use `imu` and `ps` to inspect sensor identification and attitude. The `ca` command walks through six stationary orientations: bottom down, nose up, nose down, right side down, left side down, inverted. Each prompt allows eight seconds before sampling 1000 accelerometer readings; intermediate pauses are about one second. Follow the on-device prompts and keep the sensor stationary. PR #6 resets extrema each session and commits the bias/scale only if the complete result passes its checks; it retains previous values on failure. Read `imu` or the individual IMU_ACC_BIAS_* and IMU_ACC_SCALE_* parameters afterwards. The gyro bias is separately estimated when landed for two seconds and is not persisted as a three-axis parameter. The landed flag is a heuristic (motors inactive and acceleration near gravity), not a physical landing sensor.

The `cr` procedure prompts for centered sticks, throttle extrema, yaw, pitch, roll and mode switch positions, and identifies the most changed channel. It does not calibrate browser joystick axes. RC calibration arrays contain 16 channels, but only endpoints for channels 0–7 are registered for persistence. Repeated or interrupted RC calibration is not transactional.

For motor diagnostics, `mot` reports normalized requested output, not measured speed. There is no motor RPM/current/fault sensor or live motor-health dashboard. Use external instrumentation for physical motor checks.

Parameters are saved periodically (nominally once per second) while disarmed and motors inactive. There is no explicit save button. Wait for persistence and verify values after a reboot; there is no exposed NVS commit acknowledgement. Never use `preset` to save.

## Known limitations

No artificial horizon, live accelerometer graph, individual motor feedback, regulator diagnostics, battery percentage or calibration wizard exists in the graphical UI. The text console and MAVLink provide the available diagnostics. The browser's connection indicator and command toasts are not proof of physical execution. Firmware safety and simulation changes are not a substitute for hardware validation.

Source files (under `source/XW-Drone-main/XW-Drone/`): web_rc_html.h, web_rc.ino, cli.ino, control.ino, safety.ino, imu.ino, rc.ino, motors.ino, parameters.ino, battery.ino, wifi.ino.
