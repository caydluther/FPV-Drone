# DualSense-TX — Project Context & Hardware Constraints

## Project Overview
Custom ESP32-S3 transmitter dongle (`DualSense-TX`) that bridges a wired PS5 DualSense controller (USB-Host) to an ExpressLRS (ELRS) receiver module flashed as a transmitter over CRSF/UART to fly a 130mm 4S toothpick FPV drone.

- **IDE / Build System:** PlatformIO (VS Code / Antigravity)
- **Local Build Path:** `C:/pio_builds/DualSense-TX` (configured via `platformio.ini` `build_dir` to avoid Google Drive sync locks)
- **WebUI / OTA URL:** `http://dualsense-tx.local` (Settings & OTA tab)

---

## Hardware Setup
- **MCU:** Seeed Studio XIAO ESP32-S3 (`LED_BUILTIN` on `GPIO21`, active-LOW)
- **RF Module:** ELRS EP1 RX flashed as TX (`2_DONGLE_TRANSMITTER_EP1.bin`), CRSF over UART
- **5V Boost Converter:** TPS61023 breakout (`EN` left floating / always enabled when `VIN` is powered)
- **Battery:** 1S 350mAh LiPo (unprotected — avoid continuous drain or over-discharge below 3.0V)
- **Power Switch:** 2-position SPDT (`RUN` / `OFF-CHARGE`)
- **Voltage Divider:** `10kΩ` (`R1`) + `10kΩ` (`R2`) → **`2.0` divider ratio**
- **Current Construction:** Direct point-to-point wiring (future transfer to a 15-row / ~42×51mm solderable breadboard)

---

## Power Architecture (Critical Constraints)
- **SPDT `COM`:** Raw 1S LiPo `+`
- **`RUN` Position:** Connects LiPo `+` → TPS61023 `VIN` and voltage divider `R1`. TPS61023 outputs `5V` to XIAO `5V` pin (powering the ESP32-S3 and USB-C Host port for the DualSense) and to EP1 `5V`.
  - **DO NOT** assume `BAT+` is connected in `RUN`. It is intentionally disconnected so the XIAO's onboard LiPo charger does not try to charge the 1S battery from its own 5V boost rail.
  - Deep sleep does **not** save battery in `RUN` mode because the TPS61023 and EP1 stay powered (~60–100+ mA).
- **`OFF-CHARGE` Position:** Disconnects TPS61023, EP1, and (currently) the voltage divider; connects LiPo `+` → XIAO bottom `BAT+` pad. Plugging USB-C charges the 1S pack normally.
  - Because `BAT+` stays live in `OFF-CHARGE`, the XIAO will drain the 350mAh pack if deep sleep is disabled.

---

## XIAO ESP32-S3 Pinout
| Pin | GPIO | Function | Notes |
| :--- | :--- | :--- | :--- |
| `D0` | `GPIO1` | Battery ADC (`ADC1_CH0`) | Wi-Fi safe. `10kΩ/10kΩ` divider (`2.0` ratio). Currently on switched `RUN` rail. |
| `D1` | `GPIO2` | **RESERVED (Option 3)** | Future `EXT0` HIGH switch-wake (`5V OUT` → `10kΩ` → `D1` → `15kΩ` → `GND` = `3.0V`). **Do not reassign.** |
| `D2` | `GPIO3` | **RESERVED (Option 3)** | Future `EXT1` LOW case-mounted wake button (`D2` to `GND`). **Do not reassign.** |
| `D6` | `GPIO43` | UART TX | Wired to EP1 `RX` (CRSF). |
| `D7` | `GPIO44` | UART RX | Wired to EP1 `TX` (CRSF). |
| `5V` | — | 5V Rail | Connected to TPS61023 `5V OUT`. |
| `GND` | — | Common Ground | LiPo `-`, TPS61023 `GND`, EP1 `GND`, divider `R2`. |
| `BAT+` | — | LiPo Charge/Power Pad | Bottom pad; connected to SPDT `OFF-CHARGE` terminal. |

---

## Planned Hardware Mods (Hold Until Parts Arrive)
1. **Option 2 (Inline XT30 + Always-Readable Divider):** Once XT30 connectors arrive (female on LiPo, male on adapter), move `R1` top leg from SPDT `RUN` to SPDT `COM` so battery voltage reads in both `RUN` and `OFF-CHARGE` modes. Ratio stays `2.0`; XT30 provides physical storage disconnect to prevent ~0.21 mA drain.
2. **Option 3 (Auto Switch-Wake + Bench Button):** Wire `D1` (`GPIO2`) `10kΩ/15kΩ` divider from `5V OUT` to wake automatically on flipping to `RUN`, plus a case-mounted momentary button on `D2` (`GPIO3`) to `GND` for bench-test waking in `OFF-CHARGE`.

---

## Immediate Firmware Backlog (`src/main.cpp`)
Implement these three changes without breaking existing DualSense USB-Host, CRSF/ELRS output, or WebUI OTA upload:

1. **Battery Voltage Smoothing (`D0` / `GPIO1`):**
   - Use `analogReadMilliVolts(D0)` with a **16-sample burst average** to reject Wi-Fi and boost switching ripple.
   - Feed the burst average into an **Exponential Moving Average (EMA)** (`alpha = 0.10f`), seeded on the first read so it does not ramp up from `0.00V`.
   - Keep the configurable divider ratio (`2.0` default) in Settings & OTA.

2. **WebUI Battery Fill Widget (`%` + Voltage):**
   - Upgrade the header battery readout into a battery-shaped CSS fill box displaying both percentage and voltage (e.g., `72% · 3.94V`).
   - Compute `%` client-side in JS from the existing telemetry voltage field (no breaking JSON schema changes) using a non-linear 1S LiPo lookup table (`4.20V=100%`, `4.10V=90%`, `4.00V=80%`, `3.92V=70%`, `3.85V=60%`, `3.80V=50%`, `3.75V=40%`, `3.70V=30%`, `3.65V=20%`, `3.55V=10%`, `3.40V=5%`, `3.25V=0%`).
   - Color thresholds: green (`>= 3.70V`), yellow/orange (`< 3.70V`), red (`< 3.50V`).

3. **Temporary Idle Deep-Sleep Timer (Pre-Option 3):**
   - Enter `esp_deep_sleep_start()` after **3 minutes** (`180000 ms`) with no DualSense connected and no WebUI HTTP activity.
   - Reset the activity timer whenever a DualSense report is active or any WebUI route is hit.
   - Before sleeping: disconnect Wi-Fi (`WiFi.disconnect(true); WiFi.mode(WIFI_OFF);`) and turn off `LED_BUILTIN` (`HIGH`, active-LOW).
   - Include commented-out Option 3 wake hooks (`GPIO_NUM_2` `EXT0` HIGH and `GPIO_NUM_3` `EXT1` ANY_LOW) ready to uncomment once hardware is wired. (Until then, wake via `RST` or USB-C replug.)

---

## Coding & Build Rules for Agents
- Preserve OTA partition layout and `platformio.ini` `build_dir = C:/pio_builds/DualSense-TX`.
- Never reassign `D0`, `D1`, `D2`, `D6`, or `D7`.
- After editing `src/main.cpp`, run `pio run` to verify a clean build and report the exact output path of the OTA `firmware.bin`.