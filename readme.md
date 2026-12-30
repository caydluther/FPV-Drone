# FPV-Drone & DualSense-TX

Quick-access hub for the **130mm Toothpick** and **DualSense-TX** (XIAO ESP32-S3 USB-Host to ELRS CRSF transmitter).

---

## 🌐 Quicklinks (Browser Tabs & Web UIs)

| Tool / Interface | URL | Notes |
| :--- | :--- | :--- |
| **DualSense-TX Web Tuner (mDNS)** | [http://dualsense-tx.local](http://dualsense-tx.local) | Use when dongle joins Home Wi-Fi |
| **DualSense-TX Web Tuner (AP Fallback)** | [http://192.168.4.1](http://192.168.4.1) | Use when connected to `DualSense-TX` Wi-Fi AP |
| **ExpressLRS RX Web UI (mDNS)** | [http://elrs_rx.local](http://elrs_rx.local) | EP1 receiver Wi-Fi mode (Home Wi-Fi) |
| **ExpressLRS Web UI (AP Fallback)** | [http://10.0.0.1](http://10.0.0.1) | EP1 / TX Wi-Fi AP fallback |
| **Betaflight Configurator (Web)** | [https://app.betaflight.com](https://app.betaflight.com) | Chrome/Edge WebSerial configurator |
| **Cloud OTA Builds (GitHub Actions)** | [GitHub Actions](https://github.com/caydlyuther/FPV-drone/actions) | Download latest `DualSense-TX-firmware` (`firmware.bin`) |

---

## 📄 Manuals & Field PDFs

* [Field Pre-Flight Checklist & Troubleshooting Card (PDF)](./Field%20Pre-Flight%20Checklist%20%26%20Troubleshooting%20Card.pdf) — Quick field reference & troubleshooting.
* [130mm 4S Toothpick & DualSense Dongle Build Manual (PDF)](./130mm%204S%20Toothpick%20%26%20DualSense%20Dongle%20Build%20Manual.pdf) — Full hardware build manual *(legacy 4S reference; active firmware defaults to 3S)*.

---

## 📂 Repository Map

* [`CHANGELOG.md`](./CHANGELOG.md) — Phase-by-phase project changelog from initial commit forward.
* [`GEMINI.md`](./GEMINI.md) — AI agent context, reserved pinout (`D0`/`D1`/`D2`/`D6`/`D7`), and firmware guardrails.
* [`Firmware/DualSense_ELRS_Dongle/`](./Firmware/DualSense_ELRS_Dongle/) — PlatformIO project (`src/main.cpp`, `include/web_ui.h`, `platformio.ini`).
* [`Firmware/petg_toothpick_4s.txt`](./Firmware/petg_toothpick_4s.txt) — Betaflight CLI reference dump (4S).
* [`Printables/`](./Printables/) — OpenSCAD source and STL files for the drone frame and DualSense dongle enclosure.
* [`.github/workflows/build.yml`](./.github/workflows/build.yml) — Automated cloud PlatformIO build for OTA `firmware.bin`.

---

## ⚡ Phone-Only OTA Flash Workflow

1. Open [GitHub Actions](https://github.com/caydlyuther/FPV-drone/actions) and tap the latest green **Build DualSense-TX Firmware** run.
2. Download the **`DualSense-TX-firmware`** artifact and unzip `firmware.bin`.
3. Put the dongle in Tuning Mode (wait 15s at boot with no controller, or hold `CREATE + OPTIONS` for 2s while disarmed).
4. Open [http://dualsense-tx.local](http://dualsense-tx.local) (or [http://192.168.4.1](http://192.168.4.1)) → **Settings & OTA** → upload `firmware.bin`.

---

## Firmware Footprint & Resource Usage

<!-- BUILD_STATS_START -->
*Build stats will be populated automatically by GitHub Actions on the next firmware build.*
<!-- BUILD_STATS_END -->