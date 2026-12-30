# DualSense-TX — Project Context & Guardrails

## 1. Project Overview & Repo Layout
Custom ESP32-S3 firmware (`DualSense-TX`) converting a PS5 DualSense controller (USB-Host) into an ExpressLRS / CRSF FPV drone transmitter, with a peripheral-only NimBLE GATT tuning & telemetry interface, a minimal Local Wi-Fi OTA fallback at `http://dualsense-tx.local`, and 1-tap GitHub Releases Pull-OTA with rollback protection.

* **PlatformIO Project Root:** `Firmware/DualSense_ELRS_Dongle/`
  * `platformio.ini` — Board config (`seeed_xiao_esp32s3`, `default_8MB.csv`, `NimBLE-Arduino@^2.1.2`, peripheral-only flags)
  * `src/main.cpp` — USB-Host DualSense, CRSF TX/RX, NimBLE GATT peripheral, NVS config (`cfg`/`tcfg`/`netcfg`), watchdog, deep sleep, GitHub Pull-OTA, minimal Local Wi-Fi OTA server
  * `include/web_ui.h` — Minimal (`< 4 KB`) Local Wi-Fi OTA, DHCP/Static IP config, inline DualSense SVG favicon, and live Network Status / heap / CPU diagnostics page (`WEB_UI_HTML`)
* **Web Bluetooth Tuner (Offline PWA):** `web_tuner/` (`index.html`, `sw.js`, `manifest.json`, `icon.svg`) — Deployed directly to `https://caydluther.github.io/FPV-Drone/` via `.github/workflows/pages.yml`
* **CI/CD:**
  * `.github/workflows/build.yml` — Auto-builds `firmware.bin` with injected `FW_VERSION`, updates `readme.md` footprint bars, and publishes rolling `latest` GitHub Releases (`firmware.bin` + `version.json`)
  * `.github/workflows/pages.yml` — Deploys `./web_tuner` to GitHub Pages (`https://caydluther.github.io/FPV-Drone/`) on pushes touching `web_tuner/**`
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
* **Primary Powertrain:** 3S 3500KV (`3,000 RPM` idle to `30,000 RPM` max loaded; configurable up to `80,000 RPM` for 4S+)
* **Telemetry:** Auto-detects 3S vs. 4S pack cell count from CRSF `0x08` (`BATTERY_SENSOR`) and parses CRSF `0x14` (`LINK_STATISTICS`) for ELRS LQ, RSSI, and SNR

## 4. Implemented Firmware Features (Preserve on All Edits)
* **Unified DualSense HID Output State (`0x02`) + Transfer Guard:** All R2 adaptive trigger bytes, Lightbar RGB, Player LEDs, and rumble commands route through `dsHidState` and `sendDualSenseHidReport()` with an `outXferBusy` / `outXferPending` guard so concurrent USB transfers never corrupt `out_xfer->data_buffer` and telemetry feedback never overwrites R2 trigger effects.
* **DualSense Controller Battery Decoding:** Decodes byte 53 of USB Input Report `0x01` (`dsBattValid`, `dsBattPct`, `dsBattState`: `0`=discharging, `1`=charging, `2`=full) and resets on disconnect.
* **NimBLE GATT Tuning & Telemetry Architecture:**
  * Peripheral-only (`CONFIG_BT_NIMBLE_ROLE_CENTRAL=0`, `CONFIG_BT_NIMBLE_ROLE_OBSERVER=0`), advertising the 128-bit service UUID `d5e10000-1fb5-459e-8fcc-c5c9c331914b` in the primary advertisement packet and `"DualSense-TX"` in the Scan Response packet (restored on every disconnect via `configureAndStartBleAdvertising()`):
    * `...0001` (`NOTIFY`, 10 Hz when subscribed): packed `BleTelemetryPkt` (`chUs[8]`, `r2Raw`, `btnMask`, `flags`, `txBattMv`, `dsBattPct`, `dronePackDeciV`, `droneCells`, `tiltDeg`, `activeProfile`, `freeHeapKB`, `minHeapKB`, `loopCpuPct`, `uplinkLq`, `uplinkRssi`, `uplinkSnr`).
    * `...0002` (`READ`/`WRITE`): packed `BleProfilePkt` (active profile + R2 trigger extension + `saveFlag`); writes immediately apply adaptive triggers and save NVS if `saveFlag == 1`.
    * `...0003` (`READ`/`WRITE`): packed `BleSettingsPkt` (binds, `battEnabled`/`battMultPct`, `bleInFlight`, `homeSsid`/`homePass`, `NetConfig` DHCP/Static + cached Network Status, `ghRepo`/`ghToken`, read-only `FW_VERSION`, and `lastNetError[48]`).
    * `...0004` (`WRITE`): control opcodes (`0x01` Save NVS, `0x02 <idx>` Switch Profile, `0x03` Enter Local Wi-Fi OTA, `0x04` Factory Reset, `0x05` Trigger GitHub Pull-OTA, `0x06` Test Wi-Fi / Refresh Cached IP Lease).
  * **Hard Safety & `bleInFlight` Read-Only Mode:** All GATT writes to `...0002`/`...0003`/`...0004` are rejected whenever `isArmed == true`. When `bleInFlight == 0` (default), BLE stops completely on arm and restarts on disarm. When `bleInFlight == 1`, BLE stays active while armed at `-6 dBm` in read-only telemetry mode.
  * **Strict Radio Coexistence:** BLE and Wi-Fi never run simultaneously—entering Local Wi-Fi OTA (via BLE opcode `0x03` or 2s `CREATE + OPTIONS` disarmed) persists `localOtaPending` (`"lota" = 1`) to NVS and performs a clean-heap reboot into `startTuningWifi()` before USB-Host/NimBLE start; exiting Local Wi-Fi OTA reboots cleanly into BLE mode.
* **Network NVS Config (`NetConfig`, key `"netcfg"`, magic `0xD5E30001`) & Local Wi-Fi OTA Fallback:**
  * Persists DHCP/Static IP settings (`useStaticIp`, `staticIp`, `subnet`, `gateway`, `dns`), cached last-known STA lease (`lastIp`, `lastSubnet`, `lastGateway`, `lastDns`, `lastRssi`, `lastMode`), `bleInFlight`, `otaPending`, `ghRepo`, and optional `ghToken` (never hardcoded; leave blank for public `caydluther/FPV-Drone`), plus persistent `lastNetError[48]` (dedicated NVS key `"neterr"`, exposed via `/api/net` and BLE `...0003` offset `369`).
  * Entered disarmed via BLE opcode `0x03` or holding `CREATE + OPTIONS` for 2s; serves minimal `< 4 KB` `include/web_ui.h` with `/update`, `/api/net` (live Network Status + heap/CPU + `netErr` + `fw` diagnostics), `/api/wifi`, and `/api/exit`.
* **1-Tap GitHub Releases Pull-OTA & Rollback Protection:**
  * Triggered via BLE opcode `0x05` (`otaPending = 1`, save NVS, `ESP.restart()`). Because `caydluther/FPV-Drone` is public, `ghToken` / PAT can be left blank.
  * On boot before starting USB-Host or NimBLE, clears `otaPending = 0` in NVS immediately (preventing boot loops), connects to Home Wi-Fi (15s timeout, honoring Static/DHCP), fetches `version.json` from the `latest` release via `WiFiClientSecure` + `HTTPClient` (`HTTPC_STRICT_FOLLOW_REDIRECTS` + optional `Authorization: Bearer <ghToken>`), streams `firmware.bin` into `Update` if `sha != FW_VERSION` while blinking `LED_BUILTIN` rapidly, and reboots.
  * Calls `esp_ota_mark_app_valid_cancel_rollback()` at the end of normal `setup()` after USB-Host and NimBLE initialize cleanly so any boot-crashing build auto-reverts to the previous OTA slot.
* **Dongle Battery Monitoring (`D0`) & Runtime Diagnostics:** `analogReadMilliVolts(D0)` 16-sample burst average at 4 Hz, configurable NVS divider ratio (`2.00x` default), seeded EMA (`alpha = 0.10f`), plus EMA-smoothed `loop()` CPU % of the `4000 us` 250 Hz frame budget and `ESP.getFreeHeap()` / `ESP.getMinFreeHeap()`.
* **Idle Deep Sleep:** Enters `esp_deep_sleep_start()` after `180000 ms` with no DualSense connected, no active disconnect ramp, and no BLE/WebUI activity (using a fresh `millis()` check to prevent unsigned underflow). Shuts down NimBLE, Wi-Fi, and active-LOW `LED_BUILTIN` before sleeping. Option 3 wake hooks (`GPIO_NUM_2` `EXT0` HIGH, `GPIO_NUM_3` `EXT1` `ESP_EXT1_WAKEUP_ALL_LOW`) remain commented out until wired.
* **Non-Blocking CRSF Telemetry & Safety (`D7`):**
  * Fixed static byte buffer (`crsfRxBuf[64]`) parsing with CRC8 validation (no blocking UART reads or heap `String` churn).
  * **3S/4S Battery Feedback:** Auto-detects cell count (`<= 13.2V` = 3S, `> 13.2V` = 4S); updates DualSense Lightbar (`>= 3.70V/cell` green, `3.50–3.69V/cell` yellow, `< 3.50V/cell` red + rate-limited low-voltage rumble pulse).
  * **3D-Tilt-Aware USB-Disconnect Watchdog:** Uses fresh CRSF `0x1E` (`ATTITUDE`, `< 500 ms` old) to compute `cosf(pitch) * cosf(roll)` only during an active disconnect ramp. If `<= 45°` (`>= 0.7071f`), leaves `AUX2` (`rcChannels[5]`) unchanged (never forces Angle Mode), centers R/P/Y to `1500`, ramps throttle down to `1000` over `1500 ms`, then disarms (`AUX1 -> 1000`). If tilt exceeds `45°` at any point during the ramp or telemetry goes stale, immediately drops throttle to `1000` and disarms.

## 5. Repo & Build Conventions
* **Cross-Platform Repo:** Hosted on GitHub (`main` branch) and edited across Linux (Antigravity Remote Agents, GitHub Actions) and Windows (local VS Code/PlatformIO).
* **No OS-Specific Paths:** Keep `Firmware/DualSense_ELRS_Dongle/platformio.ini` portable—do **not** hardcode Windows `build_dir` paths (use PlatformIO's default `.pio/build/`). Keep `LF` line endings (enforced via `.gitattributes`).
* **Build Verification:** Run `pio run` from `Firmware/DualSense_ELRS_Dongle/` to verify compilation and report `Firmware/DualSense_ELRS_Dongle/.pio/build/seeed_xiao_esp32s3/firmware.bin`.
* **Changelog Maintenance:** Append a brief entry to `CHANGELOG.md` after significant feature or architecture changes.
* **Git Auto-Commit & Push (Mandatory):**
  * After completing any task and verifying that builds/checks pass (including `pio run` for any firmware edits), immediately stage all modified and newly created project files, commit them directly to `main` with a concise, descriptive commit message, and push to `origin main` without waiting for manual confirmation.
  * Never commit or push if `pio run` or verification fails, and never commit secrets, Wi-Fi passwords, or GitHub tokens.
  * Never add `[skip ci]` to normal commits (reserve `[skip ci]` strictly for automated CI bot commits).
  * Confirm `git status` is clean after pushing and report the pushed commit hash in the final response.

## 6. Hardware Backlog (Waiting on Parts)
* **Option 2 (Inline XT30 + Always-Readable Divider):** Add XT30 storage disconnect and move `D0` divider `R1` from SPDT `RUN` to `COM` so dongle battery reads in both `RUN` and `OFF-CHARGE`.
* **Option 3 (Auto Switch-Wake + Bench Button):** Wire `D1` (`GPIO2`) and `D2` (`GPIO3`), then uncomment the Option 3 wake hooks in `Firmware/DualSense_ELRS_Dongle/src/main.cpp`.
