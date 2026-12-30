# FPV-Drone & DualSense-TX

Quick-access hub for the **130mm Toothpick** and **DualSense-TX** (XIAO ESP32-S3 USB-Host to ELRS CRSF transmitter).

---

## 🌐 Quicklinks (Browser Tabs & Web UIs)

| Tool / Interface | URL | Notes |
| :--- | :--- | :--- |
| **DualSense-TX BLE Web Tuner (Offline PWA)** | [https://caydluther.github.io/FPV-Drone/](https://caydluther.github.io/FPV-Drone/) | Primary Chrome/Edge Web Bluetooth tuner (works offline in the field) |
| **DualSense-TX Local Wi-Fi OTA (mDNS)** | [http://dualsense-tx.local](http://dualsense-tx.local) | Local Wi-Fi OTA fallback (Home Wi-Fi) |
| **DualSense-TX Local Wi-Fi OTA (AP Fallback)** | [http://192.168.4.1](http://192.168.4.1) | Local Wi-Fi OTA fallback (`DualSense-TX` AP) |
| **ExpressLRS RX Web UI (mDNS)** | [http://elrs_rx.local](http://elrs_rx.local) | EP1 receiver Wi-Fi mode (Home Wi-Fi) |
| **ExpressLRS Web UI (AP Fallback)** | [http://10.0.0.1](http://10.0.0.1) | EP1 / TX Wi-Fi AP fallback |
| **Betaflight Configurator (Web)** | [https://app.betaflight.com](https://app.betaflight.com) | Chrome/Edge WebSerial configurator |
| **Cloud OTA Builds & Releases** | [GitHub Actions](https://github.com/caydluther/FPV-Drone/actions) · [Latest Release](https://github.com/caydluther/FPV-Drone/releases/tag/latest) | Rolling `latest` release (`firmware.bin` + `version.json`) |

---

## 📄 Manuals & Field PDFs

* [Field Pre-Flight Checklist & Troubleshooting Card (PDF)](./Field%20Pre-Flight%20Checklist%20%26%20Troubleshooting%20Card.pdf) — Quick field reference & troubleshooting.
* [130mm 4S Toothpick & DualSense Dongle Build Manual (PDF)](./130mm%204S%20Toothpick%20%26%20DualSense%20Dongle%20Build%20Manual.pdf) — Full hardware build manual *(legacy 4S reference; active firmware defaults to 3S)*.

---

## 📂 Repository Map

* [`CHANGELOG.md`](./CHANGELOG.md) — Phase-by-phase project changelog from initial commit forward.
* [`GEMINI.md`](./GEMINI.md) — AI agent context, reserved pinout (`D0`/`D1`/`D2`/`D6`/`D7`), and firmware guardrails.
* [`web_tuner/`](./web_tuner/) — Standalone offline-capable Web Bluetooth PWA deployed to [https://caydluther.github.io/FPV-Drone/](https://caydluther.github.io/FPV-Drone/).
* [`Firmware/DualSense_ELRS_Dongle/`](./Firmware/DualSense_ELRS_Dongle/) — PlatformIO project (`src/main.cpp`, `include/web_ui.h`, `platformio.ini`).
* [`Firmware/petg_toothpick_4s.txt`](./Firmware/petg_toothpick_4s.txt) — Betaflight CLI reference dump (4S).
* [`Printables/`](./Printables/) — OpenSCAD source and STL files for the drone frame and DualSense dongle enclosure.
* [`.github/workflows/build.yml`](./.github/workflows/build.yml) — Automated cloud PlatformIO build, footprint stats, and rolling `latest` GitHub Releases.
* [`.github/workflows/pages.yml`](./.github/workflows/pages.yml) — Deploys `web_tuner/` to GitHub Pages (`https://caydluther.github.io/FPV-Drone/`).

---

## ⚡ Phone-Only OTA Flash Workflow

### 1-Tap GitHub Pull-OTA (Recommended)
1. Open [https://caydluther.github.io/FPV-Drone/](https://caydluther.github.io/FPV-Drone/) and tap **Connect BLE** while disarmed.
2. Go to **Settings & OTA**, ensure your Home Wi-Fi SSID/password are saved, and keep **GitHub Repo** set to `caydluther/FPV-Drone` *(this repo is public, so the optional GitHub PAT / `ghToken` field can be left blank)*.
3. Tap **Update from GitHub** — the XIAO reboots into a clean-heap HTTPS updater, downloads `firmware.bin` from the `latest` release, flashes with ESP32 rollback protection, and reboots back into BLE mode.

### Local Wi-Fi OTA Fallback
1. Enter Local Wi-Fi OTA via **Start Local Wi-Fi OTA** in the BLE tuner (or hold `CREATE + OPTIONS` for 2s while disarmed).
2. Open [http://dualsense-tx.local](http://dualsense-tx.local) (or [http://192.168.4.1](http://192.168.4.1)) and upload `firmware.bin`.

---

## Firmware Footprint & Resource Usage

<!-- BUILD_STATS_START -->
| Resource | Usage | Bar |
| :--- | :--- | :--- |
| **Flash (OTA App Slot)** | `1,426,195 / 3,342,336 bytes` (**42.7%**) | `█████████░░░░░░░░░░░` |
| **Static RAM (DRAM)** | `60,732 / 327,680 bytes` (**18.5%**) | `████░░░░░░░░░░░░░░░░` |
| **Estimated Runtime CPU (Flight 250 Hz)** | ~5–10% Core 1 for 250Hz CRSF + USB-Host; Core 0 handles NimBLE/Wi-Fi | `██░░░░░░░░░░░░░░░░░░` |

*Last built commit:* `0721f4a` · *Updated:* 2026-12-30 22:46 UTC
<!-- BUILD_STATS_END -->