# Changelog

All notable changes to **FPV-Drone & DualSense-TX** are documented in this file, starting from the initial commit in this repository.

---

## [Unreleased]

### Public Release Prep & GitHub Pages Consolidation
- **Fixed** intermittent "Unknown or Unsupported Device" BLE name by placing the 128-bit service UUID in the primary advertisement packet and `"DualSense-TX"` in the Scan Response packet (restored on every disconnect via `configureAndStartBleAdvertising()`).
- **Added** CRSF Link Statistics (`0x14`) telemetry parsing (`uplinkLq`, `uplinkRssi`, `uplinkSnr` with 2000 ms stale reset) appended to BLE `...0001` and displayed as a color-coded `LQ` status pill in `web_tuner/index.html`.
- **Changed** `Network / ipconfig` labels across the repo to `Network Status`, embedded the DualSense SVG favicon data-URI in `include/web_ui.h` (`< 4 KB`), upgraded the dark-theme DualSense controller SVG map with leader-line callouts in `web_tuner/index.html`, and added a dedicated `Firmware Version` display in both `web_tuner/index.html` and `include/web_ui.h`.
- **Fixed** Local Wi-Fi OTA crash by replacing in-place BLE deinit with a clean-heap `localOtaPending` (`"lota"`) NVS reboot flow into `startTuningWifi()` before USB-Host/NimBLE start.
- **Added** persistent `lastNetError[48]` status reporting (`"neterr"` NVS key, `/api/net`, and BLE `...0003` offset `369`) displayed in both `web_tuner/index.html` and `include/web_ui.h` (`< 4 KB`).
- **Added** BLE control opcode `0x06` (`wifiTestPending`) and `Test Wi-Fi / Refresh IP` button in `web_tuner/index.html` to test Wi-Fi and cache live IPv4/Subnet/Gateway/DNS/RSSI without triggering OTA.
- **Changed** Wi-Fi credential labels to `Wi-Fi SSID` / `Wi-Fi Password` with an inside-right show/hide eye toggle across `web_tuner/index.html` and `Firmware/DualSense_ELRS_Dongle/include/web_ui.h`.
- **Added** `.github/workflows/pages.yml` to deploy `web_tuner/` directly to GitHub Pages (`https://caydluther.github.io/FPV-Drone/`).
- **Changed** `readme.md` and `GEMINI.md` to reference `https://caydluther.github.io/FPV-Drone/` and document blank `ghToken` Pull-OTA for the public repository.
- **Fixed** pre-public privacy audit findings by scrubbing Windows `.lnk` shortcuts (`Firmware/Betaflight.lnk`, `Firmware/ExpressLRS Configurator.lnk`) and personal commit author email from git history.

### Firmware Stability, DualSense Battery & USB Transfer Guard
- **Fixed** an unsigned integer underflow in `loop()` step 5b that could trigger immediate idle deep sleep after `markActivity()` updated `lastActivityTime`, by capturing a fresh `sleepNow = millis()` before the timeout check and calling `markActivity()` after Wi-Fi startup.
- **Added** DualSense controller battery level and charging-state decoding from byte `53` of USB Input Report `0x01` (`dsBattValid`, `dsBattPct`, `dsBattState`), reset cleanly on USB disconnect.
- **Added** an `outXferBusy` / `outXferPending` transfer guard around `sendDualSenseHidReport()`, `usb_out_xfer_cb()`, and `loop()` so concurrent HID output updates never corrupt `out_xfer->data_buffer`.

### Rolling GitHub Releases & Automated Footprint Stats
- **Added** a `## Firmware Footprint & Resource Usage` section with `<!-- BUILD_STATS_START -->` / `<!-- BUILD_STATS_END -->` markers to `readme.md`.
- **Changed** `.github/workflows/build.yml` to inject `-DFW_VERSION="<short_sha>"`, generate `version.json`, parse PlatformIO `RAM:`/`Flash:` usage into 20-character Unicode progress bars in `readme.md` (committed with `[skip ci]`), and publish rolling `latest` GitHub Releases (`firmware.bin` + `version.json`) via `softprops/action-gh-release@v2` while keeping artifact uploads intact.

### NimBLE GATT Migration, GitHub Pull-OTA & Network Diagnostics
- **Changed** `Firmware/DualSense_ELRS_Dongle/platformio.ini` to add `h2zero/NimBLE-Arduino@^2.1.2` and peripheral-only flags (`CONFIG_BT_NIMBLE_ROLE_CENTRAL=0`, `CONFIG_BT_NIMBLE_ROLE_OBSERVER=0`).
- **Added** a peripheral-only NimBLE GATT server (`DualSense-TX`, service `d5e10000-1fb5-459e-8fcc-c5c9c331914b`) with packed binary characteristics `...0001` (10 Hz telemetry notify), `...0002` (active profile & adaptive triggers), `...0003` (binds, battery, `bleInFlight`, Wi-Fi/DHCP/Static IP, cached Network Status, GitHub OTA config, `FW_VERSION`), and `...0004` (control opcodes `0x01`–`0x05`).
- **Added** hard armed-state safety lockout rejecting all GATT writes while armed, `bleInFlight` read-only telemetry mode (`-6 dBm` while armed vs. BLE off on arm), and strict BLE/Wi-Fi coexistence (`NimBLEDevice::deinit(true)` before Local Wi-Fi OTA; reboot cleanly to BLE on exit).
- **Added** separate `NetConfig` NVS persistence (`"netcfg"`, magic `0xD5E30001`) for DHCP/Static IP configuration, STA lease caching, and 1-tap GitHub Releases Pull-OTA (`runGithubPullOta()`) with ESP32 rollback protection (`esp_ota_mark_app_valid_cancel_rollback()`).
- **Added** live runtime diagnostics tracking EMA-smoothed `loop()` CPU % of the `4000 us` 250 Hz frame budget and `ESP.getFreeHeap()` / `ESP.getMinFreeHeap()`.
- **Changed** `Firmware/DualSense_ELRS_Dongle/include/web_ui.h` from the 43 KB embedded Web Tuner to a minimal Local Wi-Fi OTA, DHCP/Static IP config, and live Network Status / heap / CPU diagnostics page.

### Offline-Capable Web Bluetooth Tuner (`web_tuner/`)
- **Added** standalone Web Bluetooth PWA (`web_tuner/index.html`, `web_tuner/sw.js`, `web_tuner/manifest.json`, `web_tuner/icon.svg`) matching the firmware's exact NimBLE GATT binary layouts, featuring live DualSense SVG keybinds, Curves & Adaptive Trigger Studio, Settings & 1-tap GitHub/Local OTA controls, `READ-ONLY · ARMED` auto-lockout, and cache-first offline support.

---

## Phase 1: Initial Repository & CI/CD Setup (2026-12-30)

Commits: `16196df` → `2aca612`

### Added
- **Initial Firmware & Hardware Docs (`16196df`):** Added `Firmware/DualSense_ELRS_Dongle/` (`src/main.cpp`, `include/web_ui.h`, `platformio.ini`) with USB-Host DualSense to 250 Hz ELRS CRSF bridge, unified HID `0x02` output state, R2 adaptive trigger tuner, `D0` 1S battery monitor, non-blocking `D7` CRSF telemetry & 45° 3D tilt watchdog, idle deep sleep, and embedded Wi-Fi Web Tuner/OTA; added `Printables/` OpenSCAD & STL files, `Firmware/petg_toothpick_4s.txt`, PDF build/field manuals, and `GEMINI.md`.
- **Cross-Platform Line Endings (`2005ac9`):** Added `.gitattributes` to enforce `LF` line endings across Linux and Windows.
- **Automated Cloud Builds (`b1c6533`, `6c3066b`):** Added `.github/workflows/build.yml` to compile `firmware.bin` via PlatformIO on pushes to `Firmware/DualSense_ELRS_Dongle/**` and upload the `DualSense-TX-firmware` build artifact.
- **Project Hub & Guardrails (`ecc939b`, `2aca612`):** Added `readme.md` with quicklinks, manuals, repository map, and phone-only OTA flash workflow; refined `GEMINI.md` reserved pinout and firmware guardrails.
