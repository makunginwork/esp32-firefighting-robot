# Hardware Pinout & Power Isolation Architecture

## Verified GPIO Pinout (`FireFightingRobot_Relay_ESP32.ino`)

| ESP32 GPIO | Component | Mode / Notes |
| :---: | :--- | :--- |
| `GPIO 18` | Relay K1 — 4WD Drive Motors | `OUTPUT` (Active LOW) |
| `GPIO 19` | Relay K2 — Water Pump | `OUTPUT` (Active LOW) |
| `GPIO 13` | SG90 Nozzle Servo | PWM (`50 Hz`, `500–2400 us`, logical `30°–150°`) |
| `GPIO 35` | Flame Sensor (Left) | `INPUT` (Active LOW) |
| `GPIO 32` | Flame Sensor (Center) | `INPUT` (Active LOW) |
| `GPIO 33` | Flame Sensor (Right) | `INPUT` (Active LOW) |
| `GPIO 34` | MQ-2 Smoke / Gas Sensor | Analog `ADC1` (`analogRead`, `500 ms` cache) |
| `GPIO 25` | HC-SR04 Ultrasonic `TRIG` | `OUTPUT` (`80 ms` cache) |
| `GPIO 26` | HC-SR04 Ultrasonic `ECHO` | `INPUT` (`12 ms` timeout, `<240 us` echo filter) |
| `GPIO 2` | Onboard Status LED | Mirrors Water Pump state |

## Power & Brownout Mitigation
1. **7.4V–11.1V 18650 Battery Pack** feeds the **5V Step-Down Buck Converter** for clean regulated logic power.
2. **2-Channel 5V Optocoupler Relay Module** isolates inductive motor and water pump loads from the ESP32 logic rail.
3. Firmware applies **`setCpuFrequencyMhz(80)`** and **`WiFi.setTxPower(WIFI_POWER_17dBm)`** to reduce regulator heat and prevent SoftAP brownout resets during continuous operation.
