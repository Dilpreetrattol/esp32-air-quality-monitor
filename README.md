# Smart Air Quality Monitoring System (ESP32)

A Smart Air Quality Monitoring System built with an **ESP32** microcontroller, **MQ135** (CO2 / air quality) sensor, and **MQ2** (combustible gas) sensor. The system measures CO2 concentration and combustible gas levels in real time, calculates an Air Quality Index (AQI), displays data on a rotating 16x2 I2C LCD, and transmits live readings to the **Blynk IoT** cloud dashboard over Wi-Fi. Visual and audio alerts (buzzer and Blynk push notification) are triggered when air quality deteriorates beyond safe thresholds.

## Features

- Real-time CO2 (MQ135) and combustible gas (MQ2) sensing via ESP32 ADC
- Power-law PPM conversion using sensor-specific calibration constants
- Auto-calibration of baseline resistance (RO) on startup after a 30s warm-up
- 10-sample rolling average smoothing + 20-sample per-reading averaging for noise reduction
- Air Quality Index (AQI) calculated via linear interpolation across CO2 breakpoints
- 16x2 I2C LCD rotating through 6 info pages (AQI, CO2, Gas, Uptime, Peak CO2, Wi-Fi RSSI)
- Live dashboard on Blynk IoT (gauges + peak values) updated every 2 seconds
- Buzzer + Blynk push notification alerts when AQI > 150 or gas > 350 ppm

## Hardware

| Component | Qty | Description |
|---|---|---|
| ESP32 Development Board | 1 | Dual-core 240 MHz MCU with Wi-Fi & Bluetooth |
| MQ135 Gas Sensor | 1 | Detects CO2, NH3, benzene, smoke |
| MQ2 Gas Sensor | 1 | Detects LPG, propane, methane, smoke, hydrogen |
| 16x2 I2C LCD Display | 1 | Shows AQI, gas PPM, uptime, Wi-Fi RSSI |
| Piezo Buzzer | 1 | Audio alert when AQI > 150 or gas PPM > 350 |
| Breadboard | 1 | Prototyping platform |
| Jumper Wires | Several | Circuit connections |
| USB Cable / 5V Supply | 1 | Power for ESP32 |

## Wiring

| Component Pin | ESP32 Pin | Notes |
|---|---|---|
| MQ135 VCC | 3.3V | Power supply |
| MQ135 GND | GND | Ground |
| MQ135 AOUT | GPIO 34 | Analog in — CO2 sensing |
| MQ2 VCC | 3.3V | Power supply |
| MQ2 GND | GND | Ground |
| MQ2 AOUT | GPIO 35 | Analog in — combustible gas |
| LCD SDA | GPIO 21 | I2C Data |
| LCD SCL | GPIO 22 | I2C Clock |
| LCD VCC | 3.3V / 5V | Power supply |
| LCD GND | GND | Ground |
| Buzzer (+) | GPIO 25 | Digital alert output |
| Buzzer (-) | GND | Ground |

LCD I2C address: `0x27`.

## Software Setup

1. Open Arduino IDE and install **ESP32 board support**.
2. Install libraries: `Blynk` (BlynkSimpleEsp32), `LiquidCrystal_I2C`.
3. Open [`AirQualityMonitor/AirQualityMonitor.ino`](AirQualityMonitor/AirQualityMonitor.ino).
4. Update `ssid`, `pass`, and `BLYNK_AUTH_TOKEN` with your own Wi-Fi credentials and Blynk auth token (do **not** commit real secrets — see Security note below).
5. In Blynk, create a template named `air` with gauge widgets for V0, V1, V3 and value displays for V2, V4, V5 (see table below).
6. Compile and upload to the ESP32 via USB.
7. On boot: LCD shows "Connecting WiFi" → "Connected!" → 30s warm-up countdown → auto-calibration → live readings begin.

## Blynk Virtual Pin Mapping

| Virtual Pin | Data | Range | Widget |
|---|---|---|---|
| V0 | AQI Value | 0–300 | Gauge (0–500) |
| V1 | Gas Level (PPM) | 0–5000 | Gauge (0–5000) |
| V2 | AQI Label (String) | Good/Moderate/Unhealthy... | Value Display |
| V3 | CO2 Level (PPM) | 350–2000 | Gauge (0–5000) |
| V4 | Peak AQI | Session max | Value Display |
| V5 | Peak CO2 (PPM) | Session max | Value Display |

## AQI Breakpoints

| CO2 (PPM) | AQI | Label | Action |
|---|---|---|---|
| ≤ 350 | 10 | Good | No action |
| 351–600 | 10–50 | Good | No action |
| 601–1000 | 50–100 | Moderate | No action |
| 1001–1500 | 100–150 | Unhealthy | Caution advised |
| 1501–2000 | 150–200 | Very Unhealthy | Buzzer + Blynk Alert |
| > 2000 | 300 | Hazardous | Buzzer + Blynk Alert |

## Precautions

- Ensure all connections are firm and correct before powering the circuit.
- Allow the 30-second warm-up before readings — enforced automatically by the code.
- Do not exceed 3.3V on ESP32 analog input pins (GPIO 34, 35).
- Keep MQ sensors away from direct air currents during auto-calibration.
- Avoid prolonged exposure to extremely high gas concentrations — can permanently shift baseline resistance.
- Disconnect power before making circuit changes.
- Ensure correct Wi-Fi credentials before upload; `Blynk.begin()` blocks indefinitely without Wi-Fi.

## Security Note

The original lab report embeds a live Blynk auth token. That token has **not** been committed here — `BLYNK_AUTH_TOKEN`, `ssid`, and `pass` in the sketch are placeholders. Generate your own token in the Blynk console and fill in your Wi-Fi credentials locally before uploading; avoid committing real secrets (consider a `secrets.h` excluded via `.gitignore` if you fork this).

## Possible Enhancements

- Add a DHT22 temperature/humidity sensor for environment-corrected PPM readings
- Integrate additional gas sensors (MQ7 for CO, MQ9 for methane)
- Log historical trends to Blynk SuperChart or a cloud database
- Deploy multiple sensor nodes for room-by-room air quality mapping

## References

- [ESP32 Official Documentation](https://docs.espressif.com/projects/esp-idf/en/latest/)
- [Blynk IoT Platform Documentation](https://docs.blynk.io/)
- MQ135 Datasheet — Hanwei Electronics Co. Ltd.
- MQ2 Datasheet — Hanwei Electronics Co. Ltd.
- LiquidCrystal_I2C Library Reference — Arduino IDE
- BlynkSimpleEsp32 Library — Blynk GitHub Repository
