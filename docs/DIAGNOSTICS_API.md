# XW Drone diagnostics and telemetry interfaces

Scope: PR #6 flight safety firmware at 1854a8c. This is a source-derived inventory, not a tested API contract. No new endpoints, telemetry or firmware functionality are introduced. See [web UI guide](WEB_UI.md).

## Transport overview

| Interface | Connection | Format |
|---|---|---|
| HTTP | http://192.168.4.1:8080 in default AP mode | JSON snapshots, text command submission and polled console logs |
| UART console | Serial at 115200 baud; newline-terminated commands | Human-readable text |
| MAVLink | UDP local/remote port 14550 by default, configurable | Binary MAVLink messages |
| Flight log | RAM ring buffer, available via console and MAVLink log requests | CSV text or LOG_DATA packets |

No WebSocket, SSE, MQTT, dedicated sensor streaming HTTP endpoint or authentication is implemented. Use a trusted isolated network. HTTP reads may consume CPU time in the same main loop; avoid aggressive polling. Remove propellers for bench tests.

## HTTP read interfaces

### GET /web_rc/status

Example:
```sh
curl -s http://192.168.4.1:8080/web_rc/status
```

Illustrative response:
```json
{"enabled":false,"active":false,"voltage":3.91,"throttle":0.0,"roll":0.0,"pitch":0.0,"yaw":0.0}
```

- enabled: fresh Web RC joystick input exists; active: Web RC currently selected and fresh.
- voltage: freshly sampled estimated battery terminal voltage in volts, rounded to 2 decimals.
- throttle: processed Web RC request in percent; roll/pitch/yaw: processed stick values in nominal degrees (-30 to +30), not measured angles or angular rates. These can be stale when disabled; firmware applies additional axis scales before control.
- No armed, mode, raw ADC, IMU or motor fields in this endpoint.

### Console command and log API

| Method/path | Request | Response |
|---|---|---|
| POST /console/enable | Empty | {"ok":1}; enables capture of future print output |
| POST /console/disable | Empty | {"ok":1}; disables capture |
| POST /console/cmd | text/plain command | {"ok":1,"queued":1}; asynchronous, not execution success |
| GET /console?since=0&limit=20 | Cursor and page size | {"total":N,"next":N,"has_more":false,"lines":[...]} |

Empty command returns HTTP 400. A full queue or rejected enqueue (including armed/maintenance or overlong command on PR #6) returns HTTP 503 with queue-full error. Four queue slots, 63-character maximum. Log ring holds 50 lines, each up to 239 characters; limit defaults to 20 and is capped at 50. The cursor is a line counter, not a timestamp. If behind the ring, older lines disappear; reset cursor on reboot. Capture is global, not per client; no request IDs or structured command result. Long parameter/log dumps can overrun the ring.

Read-only example while disarmed:
```sh
BASE=http://192.168.4.1:8080
curl -s -X POST "$BASE/console/enable"
curl -s -X POST -H 'Content-Type: text/plain' --data 'imu' "$BASE/console/cmd"
curl -s "$BASE/console?since=0&limit=20"
```

Poll using the returned next cursor until the expected output arrives; an empty page may mean the queued command has not executed yet. UART is preferable for full dumps. A console command submitted over HTTP is not a synchronous RPC.

The control endpoints POST /web_rc and POST /web_rc/heartbeat accept JSON and return current mode (m), armed flag (arm), status (s) and optional one-shot warning (warn). They are control-plane endpoints, not passive telemetry: joystick/buttons update pilot input. Do not use them merely to monitor a live aircraft. The heartbeat is not fresh joystick data on PR #6. GET / serves the HTML UI.

## Data availability matrix

| Information | Existing interface | Meaning / limitations |
|---|---|---|
| Battery voltage | GET /web_rc/status | Terminal voltage estimate, not regulated rail voltage. |
| ADC raw counts / individual mV samples | Not exposed | Firmware averages 16 analogReadMilliVolts samples. |
| 3.3 V / 5 V rail, regulator status, current, power, charge, SOC | Not implemented | No corresponding telemetry or sensor interface. |
| Motor outputs | Console mot; MAVLink ACTUATOR_CONTROL_TARGET | Four requested normalized outputs, not physical measurement. |
| Motor RPM/current/temperature/faults | Not implemented | No feedback sensors or ESC telemetry. |
| PWM frequency/resolution/pins | Console p NAME; MAVLink PARAM_VALUE | Configured values, not measured output or per-channel LEDC health. |
| Live accelerometer | MAVLink SCALED_IMU; console imu snapshot | Calibrated body-frame acceleration; console also reads raw sample. |
| Live gyro | MAVLink SCALED_IMU; console imu | Bias-corrected gyro; console also raw sample. |
| Filtered rates / estimated attitude | ATTITUDE_QUATERNION; ps/psq; flight log | Computed, not ground-truth orientation. |
| IMU identity/status | imu | Driver status/model/WHO_AM_I; not a structured runtime imuOK/imuSampleValid field. |
| Accelerometer calibration | imu; p IMU_ACC_BIAS_* / IMU_ACC_SCALE_*; PARAM_VALUE | Current RAM values loaded from NVS at startup, subsequently mutable. No independent saved-value readback. |
| Gyro bias | imu | Runtime estimate, not persisted. |
| IMU mounting orientation | p IMU_ROT_ROLL/PITCH/YAW | Radians; default yaw -pi/2. |
| Receiver channels | rc; RC_CHANNELS_RAW | Console 16 channels; MAVLink first eight only. |
| Armed/mode/landed | rc, imu, HEARTBEAT, EXTENDED_SYS_STATE | Landed is heuristic; HEARTBEAT custom_mode is internal mode. |
| CPU/heap/loop timing | sys, time | Text snapshots; no dedicated periodic stream. |
| Logs | GET /console; log dump; LOG_DATA | Text ring or flight sample ring; not persistent black-box storage. |
| GPS, altitude, barometer, optical flow | Not implemented | No position or altitude telemetry. |

Battery conversion: average of 16 ADC readings in mV / 1000 × 43/33. Default ADC pin is GPIO36 on ESP32, GPIO1 on ESP32-C3/S3. Internal cached battery estimate refreshes about every 0.5 s; HTTP status samples separately. Thresholds: absent below 0.5 V, warning 3.5 V, low 3.3 V, critical 3.0 V. Actual accuracy depends on board divider and ADC calibration. No battery calibration parameter is registered.

## MAVLink telemetry

Default system ID 1, autopilot component ID 1. Drone initially sends to broadcast 255.255.255.255:14550; incoming UDP packets update peer IP, destination port remains configured WIFI_REM_PORT. The firmware sets mavlinkConnected after receiving a nonempty packet; full telemetry is enabled thereafter, without a verified-session handshake. A ground station can listen on UDP 14550 and send its normal heartbeat. The following messages are generated by the sketch; no subscription request is required. Rates are nominal, governed by MAV_RATE_SLOW and MAV_RATE_FAST, and actual timing depends on loop load. No MAVLink signing/authentication is configured.

| Message (ID) | Nominal rate | Fields / units |
|---|---:|---|
| HEARTBEAT (0) | 2 Hz | QUADROTOR, GENERIC autopilot, armed flag, custom_mode 0–4; system_status always STANDBY. |
| EXTENDED_SYS_STATE (245) | 2 Hz after peer input | landed_state from heuristic; VTOL undefined. |
| ATTITUDE_QUATERNION (31) | 10 Hz | w,x,-y,-z; filtered roll/pitch/yaw rates x,-y,-z rad/s; time_boot_ms. |
| RC_CHANNELS_RAW (35) | 10 Hz if channel 0 nonzero | First 8 SBUS values, time of last controls update, RSSI UINT8_MAX (unknown). |
| ACTUATOR_CONTROL_TARGET (140) | 10 Hz | controls[0..3] = rear-left, rear-right, front-right, front-left, normalized 0–1; remaining four zero on safety branch. group 0. Standard time_usec field receives firmware milliseconds, not microseconds: do not interpret as standard microsecond time. |
| SCALED_IMU (26) | 10 Hz | xacc/yacc/zacc in milli-g; xgyro/ygyro/zgyro in millirad/s; y and z negated to FRD; magnetometer and temperature zero placeholders. time_boot_ms. |
| SERIAL_CONTROL (126) | As printed | Shell text in chunks (not a structured sensor stream); emitted by print buffer flush. |
| PARAM_VALUE (22) | On request | Parameter name, current runtime float value, count/index. |
| LOG_DATA (120) | On request | Binary flight records; implementation-specific, see below. |

Native console gyro/accel use firmware FLU convention, rad/s and m/s² respectively. MAVLink SCALED_IMU uses FRD (x, -y, -z) and integer-scaled units; divide gyro fields by 1000 and multiply acceleration fields by 9.80665/1000. These are not unprocessed sensor register counts. The console raw values are driver-converted physical units before calibration/rotation, sampled separately. No raw IMU MAVLink stream, magnetometer measurement stream, SYS_STATUS battery voltage/current, BATTERY_STATUS, ESC_STATUS or ESC_TELEMETRY is emitted by this code.

Parameter queries: PARAM_REQUEST_LIST (21) returns the table; PARAM_REQUEST_READ (20) accepts target_system (0 or configured ID), param_index or param_id (index -1 for name). Prefer full list or valid name. PARAM_SET (23) is a write, not a diagnostic read; safety branch rejects writes while armed and nonfinite values. No independent NVS readback or guaranteed persistence ACK. UART and HTTP commands use the same parameter table.

## Registered diagnostic/configuration parameters

Read with `p NAME` or MAVLink PARAM_REQUEST_READ. All listed keys are in the actual table; grouped suffix notation below denotes separate keys.

| Keys | Meaning |
|---|---|
| IMU_ACC_BIAS_X/Y/Z | Accelerometer offsets in m/s². |
| IMU_ACC_SCALE_X/Y/Z | Dimensionless per-axis scale; processed acceleration = (raw - bias) / scale before rotation. |
| IMU_ROT_ROLL/PITCH/YAW | Mounting orientation in radians. |
| IMU_GYRO_BIAS_A | Runtime gyro-bias LPF smoothing coefficient; not the bias itself. |
| EST_ACC_WEIGHT, EST_RATES_LPF_A | Gravity correction weight, rate filter smoothing. |
| MOT_PIN_FL/FR/RL/RR | Motor GPIO assignments. |
| MOT_PWM_FREQ, MOT_PWM_RES | Requested PWM Hz and resolution bits (safety branch defaults 25000 Hz, 10 bits). |
| MOT_PWM_STOP/MIN/MAX | ESC pulse width configuration in microseconds; max -1 selects direct duty mode. |
| MOT_THR_MIN/MAX | Normalized thrust request limits, not measured power. |
| CTL_R_RATE_P/I/D/WU, CTL_P_RATE_P/I/D/WU, CTL_Y_RATE_P/I/D | Rate loop gains and registered windup limits. |
| CTL_R_P/I/D, CTL_P_P/I/D, CTL_Y_P | Attitude loop gains. |
| CTL_P_RATE_MAX, CTL_R_RATE_MAX, CTL_Y_RATE_MAX, CTL_TILT_MAX | Rate limits in rad/s and tilt limit in radians. |
| CTL_FLT_MODE_0/1/2 | RC switch mode mapping (0 Direct, 1 Acro, 2 Stabilize, 3 Alt Hold, 4 Auto). |
| RC_ZERO_0..7, RC_MAX_0..7 | Persisted RC channel calibration endpoints. |
| RC_ROLL/PITCH/THROTTLE/YAW/MODE, RC_RX_PIN | RC channel indices and receiver pin. |
| WIFI_MODE, WIFI_LOC_PORT, WIFI_REM_PORT | 0 disabled, 1 AP, 2 STA; UDP ports. |
| MAV_SYS_ID, MAV_RATE_SLOW, MAV_RATE_FAST | System ID and nominal telemetry rates Hz. |
| SF_RC_LOSS_TIME, SF_DESCEND_TIME | Failsafe timing settings in seconds. |

Wi-Fi SSID/password are stored separately as strings in Preferences; not in the float parameter table. Web stick scaling/deadzone, ADC divider and voltage thresholds are not registered parameters. Parameters sync to the flix NVS namespace nominally every second when disarmed and motors inactive. `preset` clears the namespace and restarts; it is not a save command.

## Flight log format

100 Hz nominal while armed; 8 seconds on classic ESP32 on PR #6, 10 seconds on C3/S3. RAM only. CSV columns: t, rates.x/y/z, ratesTarget.x/y/z, attitude.x/y/z, attitudeTarget.x/y/z, thrustTarget. Time seconds, rates rad/s, Euler angles radians, thrust normalized. No battery/ADC/raw IMU/motor RPM columns. Ring dumps are array order, not chronological after wrap. Console skips zero-time rows.

MAVLink LOG_REQUEST_DATA (119) returns all slots as LOG_DATA (120), regardless of requested range; id=0, ofs=slot index (not byte offset), count=56 bytes, payload is 14 native little-endian float32 values in the above order. Unused slots can contain zeros. This is not a standard interoperable MAVLink log-file transfer. For reliable extraction use a dedicated disarmed session; large dumps can block or overflow text/transport buffers.

## Source locations

All files below reside under `source/XW-Drone-main/XW-Drone/`: web_rc.ino (HTTP), web_rc_html.h (browser), cli.ino (console), mavlink.ino and wifi.ino (UDP), battery.ino (ADC), imu.ino (sensor/calibration), parameters.ino (NVS), motors.ino (outputs), log.ino (flight log), control.ino/safety.ino (mode and arming), board_config.h (pins). No new API is proposed here.

## Automatic Wi-Fi serial diagnostics

Connection events also appear automatically on Serial at 115200 baud as `[WIFI <uptime>ms] <event> reason=<code> heap=<bytes> min=<bytes>`. These records are not sent via MAVLink or the web console. See [Wi-Fi troubleshooting](WIFI_TROUBLESHOOTING.md) for event semantics and queue limitations.
