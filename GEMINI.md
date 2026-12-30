# DualSense-TX — Project Context & Guardrails

## 1. Project Overview & Repo Layout
Custom ESP32-S3 firmware (`DualSense-TX`) converting a PS5 DualSense controller (USB-Host) into an ExpressLRS / CRSF FPV drone transmitter, with an embedded Wi-Fi Web Tuner and OTA updater at `http://dualsense-tx.local`.

* **PlatformIO Project Root:** `Firmware/DualSense_ELRS_Dongle/`
  * `platformio.ini` — Board config (`seeed_xiao_esp32s3`, `default_8MB.csv`)
  * `src/main.cpp` — USB-Host DualSense, CRSF TX/RX, NVS config, watchdog, deep sleep, WebServer/OTA
  * `include/web_ui.h` — Embedded HTML/CSS/JS Web Tuner (`WEB_UI_HTML`)
* **CI/CD:** `.github/workflows/build.yml` — Auto-builds `firmware.bin` on pushes to `Firmware/DualSense_ELRS_Dongle/**`
* **CAD / Printables:** `Printables/` — OpenSCAD & STL files for drone frame and dongle enclosure
* **Legacy 4S Reference Docs (Do NOT override 3S firmware defaults):** `130mm 4S Toothpick & DualSense Dongle Build Manual.pdf`, `Firmware/petg_toothpick_4s.txt`

## 2. Hardware & Reserved Pinout
* **MCU:** Seeed Studio XIAO ESP32-S3
* **Power:** 1S LiPo -> SPDT Run/Charge switch -> TPS61023 5V boost (powers DualSense USB-Host + EP1 RX)
* **RF Link:** ExpressLRS EP1 RX running CRSF
* **Reserved Pins (Do NOT reassign):**
  * `D0` (`GPIO1` / `ADC1_CH0`): 1S dongle battery ADC via `10kΩ/10kΩ` voltage divider (currently on switched `RUN` rail; reads `< 2.50V` on USB-C in `OFF-CHARGE`)
  * `D1` (`GPIO2`): Reserved for future Option 3 auto-wake (`EXT0` HIGH from `5V OUT` via `10kΩ/15kΩ` divider)
  * `D2` (`GPIO3`): Reserved for future Option 3 momentary bench wake button (`EXT1` `ALL_LOW` to `GND`)
  * `D6` (`GPIO43`) / `D7` (`GPIO44`): Hardware UART for CRSF TX (`D6`) and CRSF telemetry RX (`D7`)

## 3. Flight & Powertrain Profile
* **Primary Powertrain:** 3S 3500KV (`3,000 RPM` idle to `30,000 RPM` max loaded; configurable in Web Tuner up to `80,000 RPM` for 4S+)
* **Telemetry:** Auto-detects 3S vs. 4S pack cell count from CRSF `0x08` (`BATTERY_SENSOR`)

## 4. Implemented Firmware Features (Preserve on All Edits)
* **Unified DualSense HID Output State (`0x02`):** All R2 adaptive trigger bytes, Lightbar RGB, Player LEDs, and rumble commands route through `dsHidState` and `sendDualSenseHidReport()` so telemetry feedback never overwrites R2 trigger effects.
* **R2 Adaptive Trigger Tuner (`include/web_ui.h` + `src/main.cpp`):** Web Tuner mode switcher (`Weapon 0x02`, `Multi-Zone 0x21`, `Off 0x05`), mode-aware interactive canvas graph, configurable RPM X-axis scale (`3,000 RPM (idle)` to max loaded RPM), persisted in NVS (`Preferences` namespace `"dstx"`, keys `"cfg"` and `"tcfg"`).
* **Dongle Battery Monitoring (`D0`):** `analogReadMilliVolts(D0)` 16-sample burst average at 4 Hz, configurable NVS divider ratio (`2.00x` default), seeded EMA (`alpha = 0.10f`), and WebUI header CSS battery fill widget (`% · V` via 1S LiPo lookup table; neutral `USB / N/A` fallback below `2.50V`).
* **Idle Deep Sleep:** Enters `esp_deep_sleep_start()` after `180000 ms` with no DualSense connected, no active disconnect ramp, and no WebUI HTTP activity. Disables Wi-Fi and turns off active-LOW `LED_BUILTIN` before sleeping. Option 3 wake hooks (`GPIO_NUM_2` `EXT0` HIGH, `GPIO_NUM_3` `EXT1` `ESP_EXT1_WAKEUP_ALL_LOW`) remain commented out until wired.
* **Non-Blocking CRSF Telemetry & Safety (`D7`):**
  * Fixed static byte buffer (`crsfRxBuf[64]`) parsing with CRC8 validation (no blocking UART reads or heap `String` churn).
  * **3S/4S Battery Feedback:** Auto-detects cell count (`<= 13.2V` = 3S, `> 13.2V` = 4S); updates DualSense Lightbar (`>= 3.70V/cell` green, `3.50–3.69V/cell` yellow, `< 3.50V/cell` red + rate-limited low-voltage rumble pulse).
  * **3D-Tilt-Aware USB-Disconnect Watchdog:** Uses fresh CRSF `0x1E` (`ATTITUDE`, `< 500 ms` old) to compute `cosf(pitch) * cosf(roll)` only during an active disconnect ramp. If `<= 45°` (`>= 0.7071f`), leaves `AUX2` (`rcChannels[5]`) unchanged (never forces Angle Mode), centers R/P/Y to `1500`, ramps throttle down to `1000` over `1500 ms`, then disarms (`AUX1 -> 1000`). If tilt exceeds `45°` at any point during the ramp or telemetry goes stale, immediately drops throttle to `1000` and disarms.

## 5. Repo & Build Conventions
* **Cross-Platform Repo:** Hosted on GitHub (`main` branch) and edited across Linux (Antigravity Remote Agents, GitHub Actions) and Windows (local VS Code/PlatformIO).
* **No OS-Specific Paths:** Keep `Firmware/DualSense_ELRS_Dongle/platformio.ini` portable—do **not** hardcode Windows `build_dir` paths (use PlatformIO's default `.pio/build/`). Keep `LF` line endings (enforced via `.gitattributes`).
* **Build Verification:** Run `pio run` from `Firmware/DualSense_ELRS_Dongle/` to verify compilation and report `Firmware/DualSense_ELRS_Dongle/.pio/build/seeed_xiao_esp32s3/firmware.bin`.

## 6. Hardware Backlog (Waiting on Parts)
* **Option 2 (Inline XT30 + Always-Readable Divider):** Add XT30 storage disconnect and move `D0` divider `R1` from SPDT `RUN` to `COM` so dongle battery reads in both `RUN` and `OFF-CHARGE`.
* **Option 3 (Auto Switch-Wake + Bench Button):** Wire `D1` (`GPIO2`) and `D2` (`GPIO3`), then uncomment the Option 3 wake hooks in `Firmware/DualSense_ELRS_Dongle/src/main.cpp`.
