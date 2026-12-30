// ============================================================================
// PS5 DUALSENSE USB-HOST TO ELRS CRSF TRANSMITTER BRIDGE + WEB TUNER (ESP32-S3)
// Board: Seeed Studio XIAO ESP32-S3
// UART Out: TX = GPIO43 (D6) -> EP1 RX | RX = GPIO44 (D7) -> EP1 TX
// Optional 1S Battery Sense: GPIO1 (D0 / A0) via resistor divider
// ============================================================================

#include <Arduino.h>
#include <math.h>
#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <Update.h>
#include <Preferences.h>
#include <esp_sleep.h>
#include "usb/usb_host.h"
#include "web_ui.h"

// ---------------- PIN & SERIAL DEFINITIONS ----------------
#define CRSF_TX_PIN  43       // XIAO D6 -> Connect to EP1 RX pad
#define CRSF_RX_PIN  44       // XIAO D7 -> Connect to EP1 TX pad
#define CRSF_BAUD    420000   // Standard ELRS CRSF baud rate
#define BATT_ADC_PIN 1        // XIAO D0 (GPIO1 / A0) optional 1S divider input

// Auto-start WebUI after 15s if no DualSense connects at boot (e.g. USB-C charging)
#define AUTO_WIFI_DELAY_MS    15000UL
// Enter deep sleep after 3 minutes with no DualSense, ramp, or WebUI activity
#define IDLE_SLEEP_TIMEOUT_MS 180000UL

// Sony DualSense Vendor & Product ID
#define SONY_VID           0x054C
#define DUALSENSE_PID      0x0CE6
#define DUALSENSE_EDGE_PID 0x0DF2

// CRSF Protocol Constants
#define CRSF_ADDRESS_CRSF_TRANSMITTER  0xEE
#define CRSF_FRAMETYPE_BATTERY_SENSOR  0x08
#define CRSF_FRAMETYPE_RC_CHANNELS     0x16
#define CRSF_FRAMETYPE_ATTITUDE        0x1E
#define CRSF_CHANNEL_MIN 172   // 988us
#define CRSF_CHANNEL_MID 992   // 1500us
#define CRSF_CHANNEL_MAX 1811  // 2012us

// Button Bitmask Definitions (uint16_t)
#define BTN_UP       (1U << 0)
#define BTN_RIGHT    (1U << 1)
#define BTN_DOWN     (1U << 2)
#define BTN_LEFT     (1U << 3)
#define BTN_SQUARE   (1U << 4)
#define BTN_CROSS    (1U << 5)
#define BTN_CIRCLE   (1U << 6)
#define BTN_TRIANGLE (1U << 7)
#define BTN_L1       (1U << 8)
#define BTN_R1       (1U << 9)
#define BTN_CREATE   (1U << 10)
#define BTN_OPTIONS  (1U << 11)
#define BTN_L3       (1U << 12)
#define BTN_R3       (1U << 13)
#define BTN_PS       (1U << 14)
#define BTN_TOUCHPAD (1U << 15)

HardwareSerial crsfSerial(1);
WebServer server(80);
Preferences prefs;

// ---------------- CONFIG STRUCTURES (STORED IN NVS) ----------------
struct ProfileCfg {
    uint8_t r2Db;        // 0..40
    uint8_t tExpoPct;    // 0..90 (0.00..0.90)
    uint8_t tCapPct;     // 50..100
    uint8_t sDb;         // 0..20
    uint8_t sExpoPct;    // 0..80 (0.00..0.80)
    uint8_t l2Mode;      // 0=Off, 1=Light, 2=Med, 3=Stiff
    uint8_t zones[10];   // 0..8 progressive R2 resistance
};

struct BindCfg {
    uint16_t arm;
    uint16_t disarm;
    uint16_t disarm2;
    uint16_t angle;
    uint16_t horizon;
    uint16_t acro;
    uint16_t beeper;
    uint16_t turtle;
    uint16_t roll;
    uint16_t flip;
    uint16_t wifi;
};

struct AppConfig {
    uint32_t magic;
    uint8_t activeProfile;
    ProfileCfg profiles[3];
    BindCfg binds;
    char homeSsid[33];
    char homePass[65];
    char apSsid[33];
    char apPass[65];
    uint8_t battEnabled;
    uint16_t battMultPct; // e.g. 200 = 2.00x divider ratio
};

static const uint32_t CFG_MAGIC  = 0xD5E10001;
static const uint32_t TCFG_MAGIC = 0xD5E20001;

enum R2TriggerMode : uint8_t {
    R2_MODE_OFF       = 0, // DualSense HID 0x05
    R2_MODE_WEAPON    = 1, // DualSense HID 0x02 (Hard Detent)
    R2_MODE_MULTIZONE = 2  // DualSense HID 0x21 (10-Zone Curve)
};

struct ProfileTriggerExt {
    uint8_t r2Mode;       // 0=Off, 1=Weapon (0x02), 2=Multi-Zone (0x21)
    uint8_t wpnStart;     // 0..8 (default 2)
    uint8_t wpnEnd;       // 1..9 (default 3, always > wpnStart)
    uint8_t wpnStrength;  // 1..7 (default 7)
    uint16_t rpmIdle;     // default 3000
    uint16_t rpmMax;      // default 30000 (editable up to 60000+ for 4S)
};

struct TriggerExtConfig {
    uint32_t magic;
    ProfileTriggerExt profiles[3];
};

// Unified DualSense HID Output Report (0x02) State
struct DualSenseHidState {
    uint8_t rumbleRight;
    uint8_t rumbleLeft;
    uint8_t r2Effect[11];
    uint8_t l2Effect[11];
    uint8_t playerLeds;
    uint8_t ledR;
    uint8_t ledG;
    uint8_t ledB;
};

AppConfig cfg;
TriggerExtConfig tcfg;
DualSenseHidState dsHidState = {};

// ---------------- RUNTIME STATE ----------------
uint16_t rcChannels[16];
bool isArmed = false;
uint8_t flightMode = 0; // 0 = Angle, 1 = Horizon, 2 = Acro
uint32_t bootTime = 0;
uint32_t lastActivityTime = 0;
uint32_t lastCrsfTime = 0;
uint32_t lastInputPacketTime = 0;
bool controllerConnected = false;
bool everConnected = false;
bool triggerConfigured = false;
bool wifiActive = false;
bool autoWifiMode = false;
bool autoWifiAttempted = false;
bool pendingWifiStart = false;
bool pendingWifiStop = false;

// Dongle Battery EMA State
float battEmaVolts = 0.0f;
bool battEmaSeeded = false;
uint32_t lastBattSampleTime = 0;

// CRSF RX Telemetry State (D7)
static uint8_t crsfRxBuf[64];
static uint8_t crsfRxPos = 0;
float dronePackV = 0.0f;
uint8_t droneCells = 0;
uint32_t lastBattTelemTime = 0;
int16_t attPitchRaw = 0; // radians * 10000
int16_t attRollRaw  = 0; // radians * 10000
uint32_t lastAttTelemTime = 0;

// DualSense Battery Feedback State (Rate-limited)
uint8_t lastBattLedZone = 0xFF; // 0=none, 1=green, 2=yellow, 3=red
bool lowBattRumbleOn = false;
uint32_t lastLowBattPulseTime = 0;

// Level-Only Soft-Landing Ramp State
bool rampActive = false;
uint32_t rampStartTime = 0;
uint16_t rampStartThrottle = CRSF_CHANNEL_MIN;

static inline void markActivity() {
    lastActivityTime = millis();
}

uint16_t curBtnMask = 0;
uint16_t prevBtnMask = 0;
uint8_t curR2Raw = 0;
uint8_t curRxRaw = 128;
uint32_t wifiHoldStart = 0;
bool wifiHoldTriggered = false;

uint32_t trickStartTime = 0;
uint8_t activeTrick = 0; // 0 = None, 1 = Roll, 2 = Flip

// USB Host Diagnostic State (Yellow User LED, active-LOW)
// 0 = Host install failed (OFF)
// 1 = Waiting for device (Slow blink)
// 2 = Device seen, claim failed (Fast blink)
// 3 = DualSense connected (Solid ON)
volatile uint8_t usbDiagState = 0;

// USB Host Handles
usb_host_client_handle_t client_hdl = NULL;
usb_device_handle_t dev_hdl = NULL;
usb_transfer_t *in_xfer = NULL;
usb_transfer_t *out_xfer = NULL;
uint8_t ep_in_addr = 0x84;
uint8_t ep_out_addr = 0x03;

#pragma pack(push, 1)
struct DualSenseUSBReport {
    uint8_t reportId;
    uint8_t lx, ly, rx, ry;
    uint8_t l2, r2;
    uint8_t seqCounter;
    uint8_t buttons[4];
};
#pragma pack(pop)

// ============================================================================
// CONFIG DEFAULTS & NVS PERSISTENCE
// ============================================================================
void loadDefaults() {
    memset(&cfg, 0, sizeof(cfg));
    cfg.magic = CFG_MAGIC;
    cfg.activeProfile = 0;

    // Profile 0: 3S Indoor (gentle, smooth progressive trigger)
    cfg.profiles[0] = { 10, 50, 100, 4, 0, 3, {0,1,1,2,3,4,5,6,7,8} };
    // Profile 1: 4S Freestyle (crisper throttle, lighter trigger)
    cfg.profiles[1] = { 8,  35, 100, 3, 15, 3, {0,1,1,1,2,2,3,4,5,6} };
    // Profile 2: Custom (capped 80% trainer)
    cfg.profiles[2] = { 12, 60, 80,  5, 20, 3, {0,1,2,3,4,5,6,7,8,8} };

    cfg.binds.arm     = BTN_L1 | BTN_OPTIONS;
    cfg.binds.disarm  = BTN_CIRCLE;
    cfg.binds.disarm2 = BTN_L1;
    cfg.binds.angle   = BTN_UP;
    cfg.binds.horizon = BTN_LEFT;
    cfg.binds.acro    = BTN_DOWN;
    cfg.binds.beeper  = BTN_TRIANGLE;
    cfg.binds.turtle  = BTN_R1;
    cfg.binds.roll    = BTN_RIGHT | BTN_SQUARE;
    cfg.binds.flip    = BTN_RIGHT | BTN_CROSS;
    cfg.binds.wifi    = BTN_CREATE | BTN_OPTIONS;

    strncpy(cfg.apSsid, "DualSense-TX", sizeof(cfg.apSsid) - 1);
    strncpy(cfg.apPass, "12345678", sizeof(cfg.apPass) - 1);
    cfg.battEnabled = 0;
    cfg.battMultPct = 200; // 2.00x (equal resistors)
}

void loadTriggerExtDefaults() {
    memset(&tcfg, 0, sizeof(tcfg));
    tcfg.magic = TCFG_MAGIC;
    for (int i = 0; i < 3; i++) {
        tcfg.profiles[i].r2Mode      = R2_MODE_MULTIZONE;
        tcfg.profiles[i].wpnStart    = 2;
        tcfg.profiles[i].wpnEnd      = 3;
        tcfg.profiles[i].wpnStrength = 7;
        tcfg.profiles[i].rpmIdle     = 3000;
        tcfg.profiles[i].rpmMax      = 30000;
    }
}

void saveConfig() {
    prefs.begin("dstx", false);
    prefs.putBytes("cfg", &cfg, sizeof(cfg));
    prefs.putBytes("tcfg", &tcfg, sizeof(tcfg));
    prefs.end();
}

void loadConfig() {
    bool needSave = false;
    prefs.begin("dstx", true);
    size_t len = prefs.getBytesLength("cfg");
    if (len == sizeof(cfg)) {
        prefs.getBytes("cfg", &cfg, sizeof(cfg));
        if (cfg.magic != CFG_MAGIC) {
            loadDefaults();
            needSave = true;
        }
    } else {
        loadDefaults();
        needSave = true;
    }

    size_t tlen = prefs.getBytesLength("tcfg");
    if (tlen == sizeof(tcfg)) {
        prefs.getBytes("tcfg", &tcfg, sizeof(tcfg));
        if (tcfg.magic != TCFG_MAGIC) {
            loadTriggerExtDefaults();
            needSave = true;
        }
    } else {
        loadTriggerExtDefaults();
        needSave = true;
    }
    prefs.end();

    if (needSave) saveConfig();
}

// ============================================================================
// BATTERY VOLTAGE READOUT (D0 / GPIO1 — 16-SAMPLE BURST + EMA)
// ============================================================================
float sampleBatteryVoltage() {
    if (!cfg.battEnabled) {
        battEmaSeeded = false;
        battEmaVolts = 0.0f;
        return 0.0f;
    }
    uint32_t sumMv = 0;
    for (int i = 0; i < 16; i++) {
        sumMv += analogReadMilliVolts(BATT_ADC_PIN);
    }
    float avgMv = sumMv / 16.0f;
    float instVolts = (avgMv / 1000.0f) * (cfg.battMultPct / 100.0f);
    if (!battEmaSeeded) {
        battEmaVolts = instVolts;
        battEmaSeeded = true;
    } else {
        battEmaVolts = 0.10f * instVolts + 0.90f * battEmaVolts;
    }
    return battEmaVolts;
}

float readBatteryVoltage() {
    if (!cfg.battEnabled) return 0.0f;
    if (!battEmaSeeded) return sampleBatteryVoltage();
    return battEmaVolts;
}

// ============================================================================
// CRSF CRC8 & PACKET TRANSMITTER
// ============================================================================
uint8_t crsf_crc8(const uint8_t *ptr, uint8_t len) {
    uint8_t crc = 0;
    for (uint8_t i = 0; i < len; i++) {
        crc ^= *ptr++;
        for (uint8_t j = 0; j < 8; j++) {
            if (crc & 0x80) crc = (crc << 1) ^ 0xD5;
            else crc <<= 1;
        }
    }
    return crc;
}

void sendCrsfChannels() {
    uint8_t packet[26];
    packet[0] = CRSF_ADDRESS_CRSF_TRANSMITTER;
    packet[1] = 24;
    packet[2] = CRSF_FRAMETYPE_RC_CHANNELS;

    uint32_t bitBuffer = 0;
    uint8_t bitCount = 0;
    uint8_t byteIdx = 3;

    for (int i = 0; i < 16; i++) {
        bitBuffer |= ((uint32_t)(rcChannels[i] & 0x07FF)) << bitCount;
        bitCount += 11;
        while (bitCount >= 8) {
            packet[byteIdx++] = bitBuffer & 0xFF;
            bitBuffer >>= 8;
            bitCount -= 8;
        }
    }
    packet[25] = crsf_crc8(&packet[2], 23);
    crsfSerial.write(packet, 26);
}

uint16_t crsfToUs(uint16_t v) {
    return (uint16_t)(988.0f + ((float)(v - CRSF_CHANNEL_MIN) / (float)(CRSF_CHANNEL_MAX - CRSF_CHANNEL_MIN)) * 1024.0f);
}

// ============================================================================
// STICK & THROTTLE MAPPING (USES ACTIVE PROFILE)
// ============================================================================
uint16_t mapAxis(uint8_t val, bool invert) {
    const ProfileCfg &p = cfg.profiles[cfg.activeProfile];
    int16_t centered = (int16_t)val - 128;
    if (abs(centered) <= p.sDb) return CRSF_CHANNEL_MID;
    if (invert) centered = -centered;

    float sign = (centered < 0) ? -1.0f : 1.0f;
    float mag = (float)(abs(centered) - p.sDb) / (float)(127 - p.sDb);
    mag = constrain(mag, 0.0f, 1.0f);
    float expo = p.sExpoPct / 100.0f;
    float shaped = sign * ((1.0f - expo) * mag + expo * (mag * mag * mag));
    return (uint16_t)(CRSF_CHANNEL_MID + shaped * (CRSF_CHANNEL_MAX - CRSF_CHANNEL_MID));
}

uint16_t mapTriggerThrottle(uint8_t r2_raw) {
    const ProfileCfg &p = cfg.profiles[cfg.activeProfile];
    if (r2_raw <= p.r2Db) return CRSF_CHANNEL_MIN;

    float t = (float)(r2_raw - p.r2Db) / (float)(255 - p.r2Db);
    t = constrain(t, 0.0f, 1.0f);
    float expo = p.tExpoPct / 100.0f;
    float shaped = ((1.0f - expo) * t + expo * (t * t)) * (p.tCapPct / 100.0f);
    return (uint16_t)(CRSF_CHANNEL_MIN + shaped * (CRSF_CHANNEL_MAX - CRSF_CHANNEL_MIN));
}

// ============================================================================
// UNIFIED DUALSENSE HID OUTPUT REPORT (0x02) & ADAPTIVE TRIGGERS
// ============================================================================
void sendDualSenseHidReport() {
    if (!controllerConnected || !dev_hdl || !out_xfer) return;

    uint8_t *buf = out_xfer->data_buffer;
    memset(buf, 0, 48);

    buf[0] = 0x02;                          // USB Output Report ID
    buf[1] = 0x01 | 0x02 | 0x04 | 0x08;     // valid_flag0: Rumble + R2 + L2
    buf[2] = 0x04 | 0x10;                   // valid_flag1: Lightbar RGB + Player LEDs

    buf[3] = dsHidState.rumbleRight;
    buf[4] = dsHidState.rumbleLeft;

    memcpy(&buf[11], dsHidState.r2Effect, 11);
    memcpy(&buf[22], dsHidState.l2Effect, 11);

    buf[44] = dsHidState.playerLeds;
    buf[45] = dsHidState.ledR;
    buf[46] = dsHidState.ledG;
    buf[47] = dsHidState.ledB;

    out_xfer->num_bytes = 48;
    out_xfer->device_handle = dev_hdl;
    out_xfer->bEndpointAddress = ep_out_addr;
    usb_host_transfer_submit(out_xfer);
}

void sendAdaptiveTriggerConfig() {
    const ProfileCfg &p = cfg.profiles[cfg.activeProfile];
    const ProfileTriggerExt &pe = tcfg.profiles[cfg.activeProfile];

    memset(dsHidState.r2Effect, 0, sizeof(dsHidState.r2Effect));
    memset(dsHidState.l2Effect, 0, sizeof(dsHidState.l2Effect));

    // --- R2 Adaptive Trigger Mode ---
    if (pe.r2Mode == R2_MODE_OFF) {
        dsHidState.r2Effect[0] = 0x05; // Off
    } else if (pe.r2Mode == R2_MODE_WEAPON) {
        // HID 0x02: Weapon / Hard Detent (startPos, endPos, force in 0..255)
        uint8_t sZone = constrain(pe.wpnStart, 0, 8);
        uint8_t eZone = constrain(pe.wpnEnd, (uint8_t)(sZone + 1), 9);
        uint8_t str   = constrain(pe.wpnStrength, 1, 7);
        dsHidState.r2Effect[0] = 0x02;
        dsHidState.r2Effect[1] = (uint8_t)((sZone * 255U) / 9U);
        dsHidState.r2Effect[2] = (uint8_t)((eZone * 255U) / 9U);
        dsHidState.r2Effect[3] = (uint8_t)((str   * 255U) / 7U);
    } else {
        // HID 0x21: 10-Zone Multi-Zone Progressive Curve
        uint16_t activeZones = 0;
        uint32_t forceZones = 0;
        for (int i = 0; i < 10; i++) {
            uint8_t z = constrain(p.zones[i], 0, 8);
            if (z > 0) {
                uint8_t forceVal = (z - 1) & 0x07;
                activeZones |= (uint16_t)(1U << i);
                forceZones  |= ((uint32_t)forceVal << (3 * i));
            }
        }
        if (activeZones == 0) {
            dsHidState.r2Effect[0] = 0x05; // Off
        } else {
            dsHidState.r2Effect[0] = 0x21;
            dsHidState.r2Effect[1] = (activeZones >> 0) & 0xFF;
            dsHidState.r2Effect[2] = (activeZones >> 8) & 0xFF;
            dsHidState.r2Effect[3] = (forceZones >> 0)  & 0xFF;
            dsHidState.r2Effect[4] = (forceZones >> 8)  & 0xFF;
            dsHidState.r2Effect[5] = (forceZones >> 16) & 0xFF;
            dsHidState.r2Effect[6] = (forceZones >> 24) & 0xFF;
        }
    }

    // --- L2: Configurable Safety Spring ---
    if (p.l2Mode == 0) {
        dsHidState.l2Effect[0] = 0x05; // Off
    } else {
        dsHidState.l2Effect[0] = 0x01; // Continuous resistance
        dsHidState.l2Effect[1] = 0x00;
        dsHidState.l2Effect[2] = (p.l2Mode == 1) ? 0x40 : (p.l2Mode == 2) ? 0x80 : 0xB0;
    }

    // Player LED Bar: Outer LEDs in Wi-Fi Tuning Mode, Center LED in Flight Mode
    dsHidState.playerLeds = wifiActive ? 0x11 : 0x04;

    sendDualSenseHidReport();
}

// ============================================================================
// NON-BLOCKING CRSF RX TELEMETRY PARSER (D7 / GPIO44)
// ============================================================================
void handleCrsfTelemetryFrame(const uint8_t *frame, uint8_t frameLen) {
    uint8_t type = frame[2];
    const uint8_t *payload = &frame[3];
    uint8_t payloadLen = frameLen - 2; // excludes type and CRC

    if (type == CRSF_FRAMETYPE_BATTERY_SENSOR && payloadLen >= 2) {
        uint16_t rawDeciV = ((uint16_t)payload[0] << 8) | payload[1];
        dronePackV = rawDeciV / 10.0f;
        lastBattTelemTime = millis();
        if (dronePackV < 1.0f) {
            droneCells = 0;
        } else if (droneCells == 0 && dronePackV >= 6.0f) {
            droneCells = (dronePackV <= 13.2f) ? 3 : 4;
        }
    } else if (type == CRSF_FRAMETYPE_ATTITUDE && payloadLen >= 6) {
        attPitchRaw = (int16_t)(((uint16_t)payload[0] << 8) | payload[1]);
        attRollRaw  = (int16_t)(((uint16_t)payload[2] << 8) | payload[3]);
        lastAttTelemTime = millis();
    }
}

void pollCrsfTelemetry() {
    while (crsfSerial.available() > 0) {
        uint8_t b = (uint8_t)crsfSerial.read();

        if (crsfRxPos == 0) {
            // Accept standard CRSF sync/address bytes
            if (b == 0xC8 || b == 0xEA || b == 0xEE || b == 0xEC) {
                crsfRxBuf[crsfRxPos++] = b;
            }
            continue;
        }

        if (crsfRxPos == 1) {
            if (b >= 2 && b <= 62) {
                crsfRxBuf[crsfRxPos++] = b;
            } else {
                crsfRxPos = 0;
                if (b == 0xC8 || b == 0xEA || b == 0xEE || b == 0xEC) {
                    crsfRxBuf[crsfRxPos++] = b;
                }
            }
            continue;
        }

        crsfRxBuf[crsfRxPos++] = b;
        uint8_t expectedTotal = crsfRxBuf[1] + 2; // addr + len + payload_with_type_and_crc
        if (crsfRxPos >= expectedTotal) {
            uint8_t crcCalc = crsf_crc8(&crsfRxBuf[2], crsfRxBuf[1] - 1);
            if (crcCalc == crsfRxBuf[expectedTotal - 1]) {
                handleCrsfTelemetryFrame(crsfRxBuf, crsfRxBuf[1]);
            }
            crsfRxPos = 0;
        } else if (crsfRxPos >= sizeof(crsfRxBuf)) {
            crsfRxPos = 0;
        }
    }
}

// ============================================================================
// DRONE BATTERY FEEDBACK (LIGHTBAR + LOW-CELL RUMBLE, RATE-LIMITED)
// ============================================================================
void updateDroneBatteryFeedback() {
    uint32_t now = millis();
    bool telemFresh = (lastBattTelemTime != 0) && (now - lastBattTelemTime < 5000UL);
    if (!telemFresh || dronePackV < 1.0f) {
        droneCells = 0;
    }

    if (!controllerConnected || !triggerConfigured) return;

    uint8_t targetZone = 0; // 0=no telem, 1=green, 2=yellow, 3=red
    if (droneCells > 0) {
        float cellV = dronePackV / (float)droneCells;
        if (cellV >= 3.70f)      targetZone = 1;
        else if (cellV >= 3.50f) targetZone = 2;
        else                     targetZone = 3;
    }

    bool needSend = false;

    if (targetZone != lastBattLedZone) {
        lastBattLedZone = targetZone;
        if (targetZone == 1)      { dsHidState.ledR = 0;   dsHidState.ledG = 180; dsHidState.ledB = 0;  }
        else if (targetZone == 2) { dsHidState.ledR = 220; dsHidState.ledG = 160; dsHidState.ledB = 0;  }
        else if (targetZone == 3) { dsHidState.ledR = 255; dsHidState.ledG = 0;   dsHidState.ledB = 0;  }
        else                      { dsHidState.ledR = 0;   dsHidState.ledG = 24;  dsHidState.ledB = 64; }
        needSend = true;
    }

    // Brief periodic light rumble pulse when below 3.50V/cell
    if (targetZone == 3) {
        if (!lowBattRumbleOn && (now - lastLowBattPulseTime >= 5000UL)) {
            lowBattRumbleOn = true;
            lastLowBattPulseTime = now;
            dsHidState.rumbleRight = 60;
            dsHidState.rumbleLeft = 0;
            needSend = true;
        } else if (lowBattRumbleOn && (now - lastLowBattPulseTime >= 180UL)) {
            lowBattRumbleOn = false;
            dsHidState.rumbleRight = 0;
            dsHidState.rumbleLeft = 0;
            needSend = true;
        }
    } else if (lowBattRumbleOn) {
        lowBattRumbleOn = false;
        dsHidState.rumbleRight = 0;
        dsHidState.rumbleLeft = 0;
        needSend = true;
    }

    if (needSend) {
        sendDualSenseHidReport();
    }
}

// ============================================================================
// BUTTON DECODING & INPUT REPORT PROCESSING
// ============================================================================
uint16_t decodeButtonMask(const DualSenseUSBReport *rep) {
    uint16_t m = 0;
    uint8_t dpad = rep->buttons[0] & 0x0F;
    if (dpad == 0 || dpad == 1 || dpad == 7) m |= BTN_UP;
    if (dpad == 1 || dpad == 2 || dpad == 3) m |= BTN_RIGHT;
    if (dpad == 3 || dpad == 4 || dpad == 5) m |= BTN_DOWN;
    if (dpad == 5 || dpad == 6 || dpad == 7) m |= BTN_LEFT;

    if (rep->buttons[0] & 0x10) m |= BTN_SQUARE;
    if (rep->buttons[0] & 0x20) m |= BTN_CROSS;
    if (rep->buttons[0] & 0x40) m |= BTN_CIRCLE;
    if (rep->buttons[0] & 0x80) m |= BTN_TRIANGLE;

    if (rep->buttons[1] & 0x01) m |= BTN_L1;
    if (rep->buttons[1] & 0x02) m |= BTN_R1;
    if (rep->buttons[1] & 0x10) m |= BTN_CREATE;
    if (rep->buttons[1] & 0x20) m |= BTN_OPTIONS;
    if (rep->buttons[1] & 0x40) m |= BTN_L3;
    if (rep->buttons[1] & 0x80) m |= BTN_R3;

    if (rep->buttons[2] & 0x01) m |= BTN_PS;
    if (rep->buttons[2] & 0x02) m |= BTN_TOUCHPAD;
    return m;
}

static inline bool comboDown(uint16_t mask, uint16_t bind) {
    return (bind != 0) && ((mask & bind) == bind);
}
static inline bool comboFresh(uint16_t mask, uint16_t prev, uint16_t bind) {
    return comboDown(mask, bind) && !comboDown(prev, bind);
}

void processDualSenseReport(const uint8_t *data, size_t len) {
    if (len < sizeof(DualSenseUSBReport) || data[0] != 0x01) return;
    const DualSenseUSBReport *rep = (const DualSenseUSBReport *)data;

    lastInputPacketTime = millis();
    markActivity();
    curR2Raw = rep->r2;
    curRxRaw = rep->rx;
    curBtnMask = decodeButtonMask(rep);

    // 1. Primary Flight Axes
    rcChannels[0] = mapAxis(rep->rx, false);      // CH1: Roll
    rcChannels[1] = mapAxis(rep->ry, true);       // CH2: Pitch
    rcChannels[2] = mapTriggerThrottle(rep->r2);  // CH3: Throttle
    rcChannels[3] = mapAxis(rep->lx, false);      // CH4: Yaw

    // 2. Disarmed-only Wi-Fi Tuning Mode Toggle (Hold combo for 2s)
    if (!isArmed && comboDown(curBtnMask, cfg.binds.wifi)) {
        if (wifiHoldStart == 0) wifiHoldStart = millis();
        else if (!wifiHoldTriggered && (millis() - wifiHoldStart >= 2000)) {
            wifiHoldTriggered = true;
            if (wifiActive) pendingWifiStop = true;
            else            pendingWifiStart = true;
        }
    } else {
        wifiHoldStart = 0;
        wifiHoldTriggered = false;
    }

    // 3. Arming / Disarming Logic (Blocked while Wi-Fi Tuning Mode is active)
    if (wifiActive) {
        isArmed = false;
        activeTrick = 0;
    } else {
        bool armNow = comboDown(curBtnMask, cfg.binds.arm);
        if (comboFresh(curBtnMask, prevBtnMask, cfg.binds.arm)) {
            if (!isArmed && rep->r2 <= cfg.profiles[cfg.activeProfile].r2Db) {
                isArmed = true;
            } else {
                isArmed = false;
                activeTrick = 0;
            }
        } else if (isArmed && !armNow &&
                   (comboFresh(curBtnMask, prevBtnMask, cfg.binds.disarm) ||
                    comboFresh(curBtnMask, prevBtnMask, cfg.binds.disarm2))) {
            isArmed = false;
            activeTrick = 0;
        }
    }
    rcChannels[4] = isArmed ? CRSF_CHANNEL_MAX : CRSF_CHANNEL_MIN;

    // 4. Flight Mode Selection (CH6 / AUX2)
    if (comboFresh(curBtnMask, prevBtnMask, cfg.binds.angle))        flightMode = 0;
    else if (comboFresh(curBtnMask, prevBtnMask, cfg.binds.horizon)) flightMode = 1;
    else if (comboFresh(curBtnMask, prevBtnMask, cfg.binds.acro))    flightMode = 2;

    if (flightMode == 0)      rcChannels[5] = CRSF_CHANNEL_MIN;
    else if (flightMode == 1) rcChannels[5] = CRSF_CHANNEL_MID;
    else                      rcChannels[5] = CRSF_CHANNEL_MAX;

    // 5. Trick Macros (Armed only; releasing the combo aborts immediately)
    bool rollDown = comboDown(curBtnMask, cfg.binds.roll);
    bool flipDown = comboDown(curBtnMask, cfg.binds.flip);
    if (isArmed && (rollDown || flipDown)) {
        if (activeTrick == 0) {
            activeTrick = rollDown ? 1 : 2;
            trickStartTime = millis();
        }
        uint32_t elapsed = millis() - trickStartTime;
        rcChannels[5] = CRSF_CHANNEL_MAX; // Force Acro during trick
        if (elapsed < 120) {
            rcChannels[2] = 1480; // Throttle pop
        } else if (elapsed < 420) {
            rcChannels[2] = 550;
            if (activeTrick == 1) rcChannels[0] = CRSF_CHANNEL_MAX;
            if (activeTrick == 2) rcChannels[1] = CRSF_CHANNEL_MAX;
        } else {
            activeTrick = 0;
        }
    } else {
        activeTrick = 0;
    }

    // 6. Beeper (CH7) & Turtle Mode (CH8)
    rcChannels[6] = comboDown(curBtnMask, cfg.binds.beeper) ? CRSF_CHANNEL_MAX : CRSF_CHANNEL_MIN;
    rcChannels[7] = comboDown(curBtnMask, cfg.binds.turtle) ? CRSF_CHANNEL_MAX : CRSF_CHANNEL_MIN;

    prevBtnMask = curBtnMask;
}

// ============================================================================
// WEB SERVER API & OTA HANDLERS
// ============================================================================
void setupWebRoutes() {
    server.on("/", HTTP_GET, []() {
        markActivity();
        server.send_P(200, "text/html", WEB_UI_HTML);
    });

    server.on("/api/status", HTTP_GET, []() {
        markActivity();
        char buf[256];
        snprintf(buf, sizeof(buf),
            "{\"conn\":%d,\"mask\":%u,\"r2\":%u,\"rx\":%u,\"bEn\":%d,\"batt\":%.2f,\"ch\":[%u,%u,%u,%u,%u,%u,%u,%u]}",
            controllerConnected ? 1 : 0, curBtnMask, curR2Raw, curRxRaw,
            cfg.battEnabled ? 1 : 0, readBatteryVoltage(),
            crsfToUs(rcChannels[0]), crsfToUs(rcChannels[1]), crsfToUs(rcChannels[2]), crsfToUs(rcChannels[3]),
            crsfToUs(rcChannels[4]), crsfToUs(rcChannels[5]), crsfToUs(rcChannels[6]), crsfToUs(rcChannels[7]));
        server.send(200, "application/json", buf);
    });

    server.on("/api/config", HTTP_GET, []() {
        markActivity();
        String s = "{\"activeProfile\":" + String(cfg.activeProfile) + ",\"binds\":{";
        s += "\"arm\":" + String(cfg.binds.arm) + ",\"disarm\":" + String(cfg.binds.disarm);
        s += ",\"disarm2\":" + String(cfg.binds.disarm2) + ",\"angle\":" + String(cfg.binds.angle);
        s += ",\"horizon\":" + String(cfg.binds.horizon) + ",\"acro\":" + String(cfg.binds.acro);
        s += ",\"beeper\":" + String(cfg.binds.beeper) + ",\"turtle\":" + String(cfg.binds.turtle);
        s += ",\"roll\":" + String(cfg.binds.roll) + ",\"flip\":" + String(cfg.binds.flip);
        s += ",\"wifi\":" + String(cfg.binds.wifi) + "},\"profiles\":[";
        for (int p = 0; p < 3; p++) {
            if (p > 0) s += ",";
            s += "{\"r2Db\":" + String(cfg.profiles[p].r2Db);
            s += ",\"tExpo\":" + String(cfg.profiles[p].tExpoPct / 100.0f, 2);
            s += ",\"tCap\":" + String(cfg.profiles[p].tCapPct);
            s += ",\"sDb\":" + String(cfg.profiles[p].sDb);
            s += ",\"sExpo\":" + String(cfg.profiles[p].sExpoPct / 100.0f, 2);
            s += ",\"l2Mode\":" + String(cfg.profiles[p].l2Mode);
            s += ",\"r2Mode\":" + String(tcfg.profiles[p].r2Mode);
            s += ",\"wpnStart\":" + String(tcfg.profiles[p].wpnStart);
            s += ",\"wpnEnd\":" + String(tcfg.profiles[p].wpnEnd);
            s += ",\"wpnStrength\":" + String(tcfg.profiles[p].wpnStrength);
            s += ",\"rpmIdle\":" + String(tcfg.profiles[p].rpmIdle);
            s += ",\"rpmMax\":" + String(tcfg.profiles[p].rpmMax) + ",\"z\":[";
            for (int i = 0; i < 10; i++) { if (i > 0) s += ","; s += String(cfg.profiles[p].zones[i]); }
            s += "]}";
        }
        s += "],\"wifi\":{\"hSsid\":\"" + String(cfg.homeSsid) + "\",\"hPass\":\"" + String(cfg.homePass);
        s += "\",\"aSsid\":\"" + String(cfg.apSsid) + "\",\"aPass\":\"" + String(cfg.apPass) + "\"}";
        s += ",\"batt\":{\"en\":" + String(cfg.battEnabled) + ",\"mult\":" + String(cfg.battMultPct) + "}}";
        server.send(200, "application/json", s);
    });

    server.on("/api/binds", HTTP_POST, []() {
        markActivity();
        uint16_t d1 = server.arg("disarm").toInt();
        uint16_t d2 = server.arg("disarm2").toInt();
        if (d1 == 0 && d2 == 0) { server.send(400, "text/plain", "Disarm required"); return; }
        cfg.binds.arm     = server.arg("arm").toInt();
        cfg.binds.disarm  = d1;
        cfg.binds.disarm2 = d2;
        cfg.binds.angle   = server.arg("angle").toInt();
        cfg.binds.horizon = server.arg("horizon").toInt();
        cfg.binds.acro    = server.arg("acro").toInt();
        cfg.binds.beeper  = server.arg("beeper").toInt();
        cfg.binds.turtle  = server.arg("turtle").toInt();
        cfg.binds.roll    = server.arg("roll").toInt();
        cfg.binds.flip    = server.arg("flip").toInt();
        cfg.binds.wifi    = server.arg("wifi").toInt();
        saveConfig();
        server.send(200, "text/plain", "OK");
    });

    server.on("/api/profile", HTTP_POST, []() {
        markActivity();
        int idx = constrain(server.arg("idx").toInt(), 0, 2);
        cfg.activeProfile = idx;
        ProfileCfg &p = cfg.profiles[idx];
        ProfileTriggerExt &pe = tcfg.profiles[idx];
        p.r2Db     = constrain(server.arg("r2Db").toInt(), 0, 40);
        p.tExpoPct = constrain(server.arg("tExpo").toInt(), 0, 90);
        p.tCapPct  = constrain(server.arg("tCap").toInt(), 50, 100);
        p.sDb      = constrain(server.arg("sDb").toInt(), 0, 20);
        p.sExpoPct = constrain(server.arg("sExpo").toInt(), 0, 80);
        p.l2Mode   = constrain(server.arg("l2Mode").toInt(), 0, 3);
        if (server.hasArg("r2Mode"))      pe.r2Mode      = constrain(server.arg("r2Mode").toInt(), 0, 2);
        if (server.hasArg("wpnStart"))    pe.wpnStart    = constrain(server.arg("wpnStart").toInt(), 0, 8);
        if (server.hasArg("wpnEnd"))      pe.wpnEnd      = constrain(server.arg("wpnEnd").toInt(), (int)(pe.wpnStart + 1), 9);
        if (pe.wpnEnd <= pe.wpnStart)     pe.wpnEnd      = constrain((int)(pe.wpnStart + 1), 1, 9);
        if (server.hasArg("wpnStrength")) pe.wpnStrength = constrain(server.arg("wpnStrength").toInt(), 1, 7);
        if (server.hasArg("rpmIdle"))     pe.rpmIdle     = constrain(server.arg("rpmIdle").toInt(), 0, 20000);
        if (server.hasArg("rpmMax"))      pe.rpmMax      = constrain(server.arg("rpmMax").toInt(), (int)(pe.rpmIdle + 1000), 80000);
        String zs = server.arg("z");
        int pos = 0;
        for (int i = 0; i < 10; i++) {
            int comma = zs.indexOf(',', pos);
            String tok = (comma == -1) ? zs.substring(pos) : zs.substring(pos, comma);
            p.zones[i] = constrain(tok.toInt(), 0, 8);
            if (comma == -1) break;
            pos = comma + 1;
        }
        sendAdaptiveTriggerConfig(); // Apply live to DualSense immediately
        if (server.arg("save").toInt() == 1) saveConfig();
        server.send(200, "text/plain", "OK");
    });

    server.on("/api/wifi", HTTP_POST, []() {
        markActivity();
        strncpy(cfg.homeSsid, server.arg("hSsid").c_str(), sizeof(cfg.homeSsid) - 1);
        strncpy(cfg.homePass, server.arg("hPass").c_str(), sizeof(cfg.homePass) - 1);
        String aSsid = server.arg("aSsid");
        if (aSsid.length() > 0) strncpy(cfg.apSsid, aSsid.c_str(), sizeof(cfg.apSsid) - 1);
        strncpy(cfg.apPass, server.arg("aPass").c_str(), sizeof(cfg.apPass) - 1);
        saveConfig();
        server.send(200, "text/plain", "OK");
    });

    server.on("/api/batt", HTTP_POST, []() {
        markActivity();
        cfg.battEnabled = server.arg("en").toInt() ? 1 : 0;
        cfg.battMultPct = constrain(server.arg("mult").toInt(), 100, 500);
        battEmaSeeded = false; // Re-seed EMA with new calibration
        saveConfig();
        server.send(200, "text/plain", "OK");
    });

    server.on("/api/reset", HTTP_POST, []() {
        markActivity();
        loadDefaults();
        loadTriggerExtDefaults();
        saveConfig();
        server.send(200, "text/plain", "OK");
        delay(200);
        ESP.restart();
    });

    server.on("/api/exit", HTTP_POST, []() {
        markActivity();
        server.send(200, "text/plain", "OK");
        pendingWifiStop = true;
    });

    // Web OTA Upload Endpoint
    server.on("/update", HTTP_POST, []() {
        markActivity();
        bool ok = !Update.hasError();
        server.send(ok ? 200 : 500, "text/plain", ok ? "OK" : Update.errorString());
        if (ok) { delay(300); ESP.restart(); }
    }, []() {
        markActivity();
        HTTPUpload &upload = server.upload();
        if (upload.status == UPLOAD_FILE_START) {
            Update.begin(UPDATE_SIZE_UNKNOWN);
        } else if (upload.status == UPLOAD_FILE_WRITE) {
            Update.write(upload.buf, upload.currentSize);
        } else if (upload.status == UPLOAD_FILE_END) {
            Update.end(true);
        }
    });
}

void stopTuningWifi() {
    server.stop();
    MDNS.end();
    WiFi.disconnect(true);
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_OFF);
    wifiActive = false;
    autoWifiMode = false;
    pendingWifiStop = false;
    if (controllerConnected) sendAdaptiveTriggerConfig(); // Restore center LED
}

void startTuningWifi(bool isAuto) {
    isArmed = false;
    wifiActive = true;
    autoWifiMode = isAuto;
    if (controllerConnected) sendAdaptiveTriggerConfig(); // Switch player LEDs

    bool joinedHome = false;
    if (strlen(cfg.homeSsid) > 0) {
        WiFi.mode(WIFI_STA);
        WiFi.begin(cfg.homeSsid, cfg.homePass);
        uint32_t t0 = millis();
        while (WiFi.status() != WL_CONNECTED && (millis() - t0 < 10000)) {
            // Keep USB Host active so plugging in a DualSense aborts auto-Wi-Fi immediately
            uint32_t event_flags;
            usb_host_lib_handle_events(0, &event_flags);
            usb_host_client_handle_events(client_hdl, 0);
            if (autoWifiMode && controllerConnected) {
                stopTuningWifi();
                return;
            }
            delay(50);
        }
        joinedHome = (WiFi.status() == WL_CONNECTED);
    }
    if (!joinedHome) {
        WiFi.mode(WIFI_AP);
        if (strlen(cfg.apPass) >= 8) WiFi.softAP(cfg.apSsid, cfg.apPass);
        else                         WiFi.softAP(cfg.apSsid);
    }
    MDNS.begin("dualsense-tx");
    setupWebRoutes();
    server.begin();
}

// ============================================================================
// USB HOST CALLBACKS
// ============================================================================
void usb_in_xfer_cb(usb_transfer_t *transfer) {
    if (transfer->status == USB_TRANSFER_STATUS_COMPLETED) {
        processDualSenseReport(transfer->data_buffer, transfer->actual_num_bytes);
    }
    if (controllerConnected && dev_hdl) {
        usb_host_transfer_submit(transfer);
    }
}

void usb_out_xfer_cb(usb_transfer_t *transfer) {}

void client_event_cb(const usb_host_client_event_msg_t *event_msg, void *arg) {
    if (event_msg->event == USB_HOST_CLIENT_EVENT_NEW_DEV) {
        usbDiagState = 2;
        if (usb_host_device_open(client_hdl, event_msg->new_dev.address, &dev_hdl) == ESP_OK) {
            const usb_device_desc_t *dev_desc;
            usb_host_get_device_descriptor(dev_hdl, &dev_desc);
            if (dev_desc->idVendor == SONY_VID &&
               (dev_desc->idProduct == DUALSENSE_PID || dev_desc->idProduct == DUALSENSE_EDGE_PID)) {
                if (usb_host_interface_claim(client_hdl, dev_hdl, 3, 0) == ESP_OK) {
                    usbDiagState = 3;
                    controllerConnected = true;
                    everConnected = true;
                    triggerConfigured = false;
                    lastBattLedZone = 0xFF;
                    lowBattRumbleOn = false;
                    rampActive = false;
                    isArmed = false;
                    markActivity();
                    // If WebUI auto-started while idle/charging, turn Wi-Fi OFF immediately for flight
                    if (wifiActive && autoWifiMode) {
                        pendingWifiStop = true;
                    }
                    in_xfer->device_handle = dev_hdl;
                    in_xfer->bEndpointAddress = ep_in_addr;
                    in_xfer->num_bytes = 64;
                    usb_host_transfer_submit(in_xfer);
                }
            }
        }
    } else if (event_msg->event == USB_HOST_CLIENT_EVENT_DEV_GONE) {
        controllerConnected = false;
        // Leave isArmed to the Watchdog in loop() so level-only soft-landing ramp can evaluate tilt
        curBtnMask = 0;
        prevBtnMask = 0;
        droneCells = 0;
        lastBattLedZone = 0xFF;
        lowBattRumbleOn = false;
        dsHidState.rumbleLeft = 0;
        dsHidState.rumbleRight = 0;
        usbDiagState = 1;
        if (dev_hdl) {
            usb_host_interface_release(client_hdl, dev_hdl, 3);
            usb_host_device_close(client_hdl, dev_hdl);
            dev_hdl = NULL;
        }
    }
}

// ============================================================================
// IDLE DEEP SLEEP (PRE-OPTION 3)
// ============================================================================
void enterIdleDeepSleep() {
    WiFi.disconnect(true);
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_OFF);
    digitalWrite(LED_BUILTIN, HIGH); // active-LOW OFF

    // Option 3 Wake Hooks (uncomment once D1/D2 hardware is wired):
    // esp_sleep_enable_ext0_wakeup(GPIO_NUM_2, 1);                              // D1: 5V OUT divider HIGH on RUN
    // esp_sleep_enable_ext1_wakeup(1ULL << GPIO_NUM_3, ESP_EXT1_WAKEUP_ALL_LOW); // D2: case wake button LOW

    esp_deep_sleep_start();
}

// ============================================================================
// SETUP & MAIN 250Hz CONTROL LOOP
// ============================================================================
void setup() {
    pinMode(LED_BUILTIN, OUTPUT);
    digitalWrite(LED_BUILTIN, HIGH); // OFF (active-LOW)
    analogReadResolution(12);

    bootTime = millis();
    lastActivityTime = bootTime;

    // Ensure Wi-Fi starts completely OFF for clean 2.4GHz ELRS flight
    WiFi.mode(WIFI_OFF);

    loadConfig();

    rcChannels[0] = CRSF_CHANNEL_MID;
    rcChannels[1] = CRSF_CHANNEL_MID;
    rcChannels[2] = CRSF_CHANNEL_MIN;
    rcChannels[3] = CRSF_CHANNEL_MID;
    for (int i = 4; i < 16; i++) rcChannels[i] = CRSF_CHANNEL_MIN;

    crsfSerial.begin(CRSF_BAUD, SERIAL_8N1, CRSF_RX_PIN, CRSF_TX_PIN);

    const usb_host_config_t host_config = {
        .skip_phy_setup = false,
        .intr_flags = ESP_INTR_FLAG_LEVEL1,
    };
    if (usb_host_install(&host_config) == ESP_OK) usbDiagState = 1;

    const usb_host_client_config_t client_config = {
        .is_synchronous = false,
        .max_num_event_msg = 5,
        .async = { .client_event_callback = client_event_cb, .callback_arg = NULL }
    };
    usb_host_client_register(&client_config, &client_hdl);

    usb_host_transfer_alloc(64, 0, &in_xfer);
    in_xfer->callback = usb_in_xfer_cb;
    usb_host_transfer_alloc(64, 0, &out_xfer);
    out_xfer->callback = usb_out_xfer_cb;
}

void loop() {
    // 0. Yellow User LED Diagnostic State
    if (wifiActive) {
        // Double-blink pattern while Wi-Fi Tuning Mode is ON
        uint32_t m = millis() % 1000;
        bool on = (m < 80) || (m >= 160 && m < 240);
        digitalWrite(LED_BUILTIN, on ? LOW : HIGH);
    } else if (usbDiagState == 0) {
        digitalWrite(LED_BUILTIN, HIGH);
    } else if (usbDiagState == 1) {
        digitalWrite(LED_BUILTIN, (millis() / 500) % 2);
    } else if (usbDiagState == 2) {
        digitalWrite(LED_BUILTIN, (millis() / 100) % 2);
    } else {
        digitalWrite(LED_BUILTIN, LOW);
    }

    // 1. Pump USB Host Events & Non-Blocking CRSF RX Telemetry (D7)
    uint32_t event_flags;
    usb_host_lib_handle_events(0, &event_flags);
    usb_host_client_handle_events(client_hdl, 0);
    pollCrsfTelemetry();

    // 1b. Periodic Dongle Battery ADC Sampling (4Hz EMA update)
    uint32_t nowMs = millis();
    if (cfg.battEnabled && (nowMs - lastBattSampleTime >= 250UL)) {
        lastBattSampleTime = nowMs;
        sampleBatteryVoltage();
    }

    // 2. Auto-start WebUI after 15s if no DualSense connected since boot (charging/bench)
    if (!everConnected && !autoWifiAttempted && !wifiActive && (nowMs - bootTime >= AUTO_WIFI_DELAY_MS)) {
        autoWifiAttempted = true;
        startTuningWifi(true);
    }

    // 3. Handle Disarmed-Only Wi-Fi Tuning Mode Transitions
    if (pendingWifiStart) { pendingWifiStart = false; startTuningWifi(false); }
    if (pendingWifiStop)  { pendingWifiStop = false;  stopTuningWifi();  }
    if (wifiActive)       { server.handleClient(); }

    // 4. Configure Adaptive Triggers once DualSense packets start arriving
    if (controllerConnected && !triggerConfigured && (nowMs - lastInputPacketTime < 100)) {
        sendAdaptiveTriggerConfig();
        triggerConfigured = true;
    }

    // 4b. Rate-Limited Drone Battery Feedback (Lightbar + Low-Cell Rumble)
    updateDroneBatteryFeedback();

    // 5. Watchdog: Level-Only Soft-Landing Ramp or Instant Disarm on USB Disconnect
    bool usbLost = !controllerConnected || (nowMs - lastInputPacketTime > 150UL);
    if (usbLost) {
        if (isArmed && !rampActive) {
            bool attFresh = (lastAttTelemTime != 0) && (nowMs - lastAttTelemTime < 500UL);
            if (attFresh) {
                float cosTilt = cosf(attPitchRaw * 0.0001f) * cosf(attRollRaw * 0.0001f);
                if (cosTilt >= 0.7071f) {
                    rampActive = true;
                    rampStartTime = nowMs;
                    rampStartThrottle = rcChannels[2];
                    activeTrick = 0;
                }
            }
            if (!rampActive) {
                isArmed = false;
                activeTrick = 0;
                rcChannels[0] = CRSF_CHANNEL_MID;
                rcChannels[1] = CRSF_CHANNEL_MID;
                rcChannels[2] = CRSF_CHANNEL_MIN;
                rcChannels[3] = CRSF_CHANNEL_MID;
                rcChannels[4] = CRSF_CHANNEL_MIN;
            }
        }

        if (rampActive) {
            bool attFresh = (lastAttTelemTime != 0) && (nowMs - lastAttTelemTime < 500UL);
            float cosTilt = attFresh ? (cosf(attPitchRaw * 0.0001f) * cosf(attRollRaw * 0.0001f)) : -1.0f;
            uint32_t elapsed = nowMs - rampStartTime;

            if (!attFresh || cosTilt < 0.7071f || elapsed >= 1500UL) {
                // Tilt exceeded 45 deg, telemetry went stale, or 1500ms ramp finished -> disarm immediately
                rampActive = false;
                isArmed = false;
                rcChannels[0] = CRSF_CHANNEL_MID;
                rcChannels[1] = CRSF_CHANNEL_MID;
                rcChannels[2] = CRSF_CHANNEL_MIN;
                rcChannels[3] = CRSF_CHANNEL_MID;
                rcChannels[4] = CRSF_CHANNEL_MIN;
            } else {
                // Within 45 deg: keep AUX2 (rcChannels[5]) unchanged, center sticks, ramp throttle smoothly to min
                rcChannels[0] = CRSF_CHANNEL_MID;
                rcChannels[1] = CRSF_CHANNEL_MID;
                rcChannels[3] = CRSF_CHANNEL_MID;
                rcChannels[4] = CRSF_CHANNEL_MAX;
                rcChannels[6] = CRSF_CHANNEL_MIN;
                rcChannels[7] = CRSF_CHANNEL_MIN;
                float frac = (float)elapsed / 1500.0f;
                uint16_t delta = (rampStartThrottle > CRSF_CHANNEL_MIN) ? (rampStartThrottle - CRSF_CHANNEL_MIN) : 0;
                rcChannels[2] = (uint16_t)(rampStartThrottle - frac * (float)delta);
            }
        } else if (!isArmed) {
            rcChannels[0] = CRSF_CHANNEL_MID;
            rcChannels[1] = CRSF_CHANNEL_MID;
            rcChannels[2] = CRSF_CHANNEL_MIN;
            rcChannels[3] = CRSF_CHANNEL_MID;
            rcChannels[4] = CRSF_CHANNEL_MIN;
        }
    } else if (rampActive) {
        // Controller reconnected mid-ramp: abort ramp safely
        rampActive = false;
    }

    // 5b. 3-Minute Idle Deep-Sleep Timer (Pre-Option 3)
    if (!controllerConnected && !rampActive && (nowMs - lastActivityTime >= IDLE_SLEEP_TIMEOUT_MS)) {
        enterIdleDeepSleep();
    }

    // 6. Transmit CRSF RC Packet to ELRS Module at 250Hz (Every 4ms)
    uint32_t now = micros();
    if (now - lastCrsfTime >= 4000) {
        lastCrsfTime = now;
        sendCrsfChannels();
    }
}