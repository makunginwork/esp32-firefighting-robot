# ESP32-Based Web-Controlled Tactical Firefighting Robot

Standalone 4WD firefighting robot powered by **ESP32 (C++ / Arduino)** hosting an embedded **Wi-Fi SoftAP (`192.168.4.1`)** web control console and **Multi-OS DNS Captive Portal** (Android, iOS, Windows) with live multi-sensor telemetry and zero external network dependencies.

- **Interactive Exhibition Manual:** https://fire-robot-manual.vercel.app/

## System Architecture

```mermaid
flowchart LR
    subgraph Sensors["Multi-Sensor Array"]
        F["3-Way Flame Sensors<br/>(GPIO 35 / 32 / 33)"]
        S["MQ-2 Smoke/Gas ADC1<br/>(GPIO 34)"]
        U["HC-SR04 Ultrasonic<br/>(Trig 25 / Echo 26)"]
    end

    subgraph MCU["ESP32 @ 80 MHz | Wi-Fi TX 17 dBm"]
        AP["Wi-Fi SoftAP + DNS Captive Portal<br/>(192.168.4.1)"]
        API["Embedded WebServer (PROGMEM UI + /status & /api)"]
    end

    subgraph Actuators["Actuators (5V Step-Down Buck + Optocoupler Relays)"]
        D["K1 Drive Relay (GPIO 18)"]
        P["K2 Water Pump Relay (GPIO 19)"]
        SV["SG90 Nozzle Servo (GPIO 13)"]
    end

    Phone["Operator Smartphone Browser"] <-->|"HTTP JSON Telemetry & Commands"| AP
    AP <--> API
    Sensors -->|"Time-Sliced Non-Blocking Polling"| API
    API --> Actuators
```

## Key Engineering Highlights
- **Thermal & Wi-Fi Brownout Mitigation:** Downclocked ESP32 CPU to **80 MHz** (`setCpuFrequencyMhz(80)`), tuned Wi-Fi TX power to **17 dBm** (`WIFI_POWER_17dBm`), and isolated actuator power through a **5V Step-Down Buck Converter** + **2-Channel 5V Optocoupler Relay** module (`Active LOW`).
- **Non-Blocking Sensor Telemetry:** Time-sliced polling (`80 ms` ultrasonic with `<240 us` false-echo rejection, `500 ms` MQ-2 ADC1 reads) streamed via `/status` JSON with `AbortController` client timeouts (`1200 ms`).
- **SG90 Servo Aim-Assist & Safety:** Manual `30°–150°` slider control, one-click `aim_flame` auto-aim assist from 3-way flame sensors, 2-second timed water pulse (`pulse_pump`), and instant `ALL STOP` kill switch.

## Repository Structure
- `firmware/FireFightingRobot_Relay_ESP32/FireFightingRobot_Relay_ESP32.ino` — Complete 652-line ESP32 firmware
- `docs/index.html` — Exhibition web manual (`fire-robot-manual.vercel.app`)
- `hardware/POWER_AND_PINOUT.md` — Verified GPIO pinout and dual-rail power isolation diagram
