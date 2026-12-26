# ESP32 wireless PID position controller

[العربية](README.ar.md)

Closed-loop **position control of a DC gear motor** on an ESP32, with a live web dashboard and an on-device OLED menu.

![Web dashboard: setpoint, Kp/Ki/Kd and the live setpoint vs. actual graph](docs/screenshots/web-ui.webp)

<sub>Screenshot of the real web page from `webpage.h`, served by a small script that simulates the ESP32 (demo data).</sub>

- **PID at 100 Hz** (every 10 ms) on the angle measured by a quadrature encoder, read with hardware interrupts so no pulse is lost
- **Anti-windup**: the integral term is clamped to ±1000
- **5 kHz PWM** through an H-bridge (ENA/IN1/IN2), with a minimum duty so the gearbox does not stall
- **Web UI**: the ESP32 runs its own Wi-Fi access point and captive portal at `192.168.4.1`; change setpoint, Kp, Ki, Kd and watch a live setpoint vs. actual graph to read overshoot and settling time
- **Hardware UI**: five buttons and SH1106 128×64 OLED screens (through a TCA9548A I²C multiplexer) to edit every parameter without a phone

## Pins

| Function | GPIO |
|---|---|
| Encoder A / B | 26 / 27 (internal pull-up) |
| Motor ENA / IN1 / IN2 | 32 / 33 / 25 |
| Buttons SELECT / UP / DOWN / STEP | 16 / 17 / 18 / 19 |
| Reset | 0 (BOOT) |
| I²C (OLED via TCA9548A @ 0x70) | default SDA / SCL |

The buttons sit on GPIO 16 to 19 because 25, 26 and 27 are taken by the encoder and the motor driver. The encoder uses 26 and 27 rather than 34 and 35 because 34 and 35 have no internal pull-up.

## Defaults

`TICKS_PER_REV = 1350`, Kp 8.0, Ki 0.1, Kd 0.05 (limits 10 / 5 / 1). Set `TICKS_PER_REV` for your motor and encoder.

## Build

Arduino IDE with the ESP32 core and the **U8g2** library. Open `pid_controller/pid_controller.ino`, select your ESP32 board and upload. Join the `PID_Controller` Wi-Fi network (change `AP_PASS` in the code before you use it anywhere real) and open `192.168.4.1`.

A full design report in Arabic is in [docs/report-ar.html](docs/report-ar.html).

## Author

Hussein Fadhel Ahmed, control and automation engineer, Basra, Iraq. [husseinfadhel.com](https://husseinfadhel.com) · MIT licence.
