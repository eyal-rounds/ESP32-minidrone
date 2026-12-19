# Wi-Fi disconnection investigation

A browser reporting Disconnected is not proof of an ESP32 Wi-Fi association loss. This patch addresses source-level defects and adds diagnostics; the reported hardware symptom has not been reproduced.

- AP/STA modes are explicit; AP startup and UDP bind failures are reported. Station mode enables automatic reconnect.
- UDP receive no longer treats an empty/negative read as a peer packet.
- Browser joystick HTTP requests are limited to one outstanding request, with a 1.5 s timeout; failed joystick requests increment the displayed loss counter (HTTP request failures, not radio packet loss).
- Brownout protection is no longer explicitly disabled by the sketch. SDK/board configuration still determines whether it is active.
- A failed IMU no longer leaves the main loop continuously busy without a delay.
- The wifi console command reports association/disassociation counts, last reason, reset reason and heap statistics. Event callback only updates atomic counters.

## Bench test (propellers removed)

1. Connect USB serial at 115200 and capture output continuously, including boot messages.
2. Join the AP and open the page. Stay near the aircraft. Disable phone automatic switching to a network with internet if applicable.
3. When the symptom occurs, check whether the SSID disappeared, the phone left the AP, or only the browser says Disconnected. Run wifi via serial while disarmed, before and after the symptom. Record the counters and last reason, reset reason, battery voltage and minimum heap.
4. If boot messages repeat, investigate power/reset causes. Measure the 3.3 V rail with an oscilloscope during Wi-Fi traffic; battery ADC does not measure this rail. Compare stable bench supply versus battery, with motors disconnected.
5. If association remains but HTTP fails, check ping and HTTP status from the same client and collect browser network errors. The synchronous WebServer still shares the flight loop; long command processing can delay responses.
6. If association drops without reboot, use the disconnect reason and client logs to investigate RF interference, weak signal or client roaming. Test a second client.

No change to SDK version, flight algorithms or radio power is made. The existing control-loss safety behavior remains unchanged. Do not fly until the connection issue is resolved on actual hardware.
