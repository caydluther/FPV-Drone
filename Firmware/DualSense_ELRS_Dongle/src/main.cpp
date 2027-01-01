// ============================================================================
// PS5 DUALSENSE USB-HOST TO ELRS CRSF TRANSMITTER BRIDGE + NIMBLE TUNER (ESP32-S3)
// Board: Seeed Studio XIAO ESP32-S3
// UART Out: TX = GPIO43 (D6) -> EP1 RX | RX = GPIO44 (D7) -> EP1 TX
// Optional 1S Battery Sense: GPIO1 (D0 / A0) via resistor divider
// ============================================================================

#include <Arduino.h>
#include <math.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <Update.h>
#include <Preferences.h>
#include <esp_sleep.h>
#include <esp_ota_ops.h>
#include <esp_log.h>
#include <stdarg.h>
#include <NimBLEDevice.h>
#include "usb/usb_host.h"
#include "soc/soc.h"
#include "soc/rtc_cntl_reg.h"
#include "soc/usb_wrap_reg.h"
#include "web_ui.h"

#define ESP32S3_USB_HPRT_REG 0x60080440UL

#ifndef FW_VERSION
#define FW_VERSION "dev"
#endif

// ---------------- PIN & SERIAL DEFINITIONS ----------------
#define CRSF_TX_PIN  43       // XIAO D6 -> Connect to EP1 RX pad
#define CRSF_RX_PIN  44       // XIAO D7 -> Connect to EP1 TX pad
#define CRSF_BAUD    420000   // Standard ELRS CRSF baud rate
#define BATT_ADC_PIN 1        // XIAO D0 (GPIO1 / A0) optional 1S divider input

// Enter deep sleep after 3 minutes with no DualSense, ramp, BLE, or WebUI activity
#define IDLE_SLEEP_TIMEOUT_MS 180000UL

// Sony DualSense Vendor & Product ID
#define SONY_VID           0x054C
#define DUALSENSE_PID      0x0CE6
#define DUALSENSE_EDGE_PID 0x0DF2

// CRSF Protocol Constants
#define CRSF_ADDRESS_CRSF_TRANSMITTER  0xEE
#define CRSF_FRAMETYPE_BATTERY_SENSOR  0x08
#define CRSF_FRAMETYPE_LINK_STATISTICS 0x14
#define CRSF_FRAMETYPE_RC_CHANNELS     0x16
#define CRSF_FRAMETYPE_ATTITUDE        0x1E
#define CRSF_CHANNEL_MIN 172   // 988us
#define CRSF_CHANNEL_MID 992   // 1500us
#define CRSF_CHANNEL_MAX 1811  // 2012us

// NimBLE GATT UUIDs
#define BLE_SVC_UUID       "d5e10000-1fb5-459e-8fcc-c5c9c331914b"
#define BLE_CHAR_TELEM_UUID "d5e10001-1fb5-459e-8fcc-c5c9c331914b"
#define BLE_CHAR_PROF_UUID  "d5e10002-1fb5-459e-8fcc-c5c9c331914b"
#define BLE_CHAR_SET_UUID   "d5e10003-1fb5-459e-8fcc-c5c9c331914b"
#define BLE_CHAR_CTRL_UUID  "d5e10004-1fb5-459e-8fcc-c5c9c331914b"
#define BLE_CHAR_USBLOG_UUID "d5e10005-1fb5-459e-8fcc-c5c9c331914b"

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

static const uint32_t CFG_MAGIC    = 0xD5E10001;
static const uint32_t TCFG_MAGIC   = 0xD5E20001;
static const uint32_t NETCFG_MAGIC = 0xD5E30001;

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
    uint16_t rpmMax;      // default 30000 (editable up to 80000 for 4S+)
};

struct TriggerExtConfig {
    uint32_t magic;
    ProfileTriggerExt profiles[3];
};

// Separate Network, BLE-In-Flight & Pull-OTA NVS Config (key "netcfg")
struct NetConfig {
    uint32_t magic;
    uint8_t  useStaticIp;   // 0=DHCP, 1=Static
    uint32_t staticIp;
    uint32_t subnet;
    uint32_t gateway;
    uint32_t dns;
    uint32_t lastIp;
    uint32_t lastSubnet;
    uint32_t lastGateway;
    uint32_t lastDns;
    int8_t   lastRssi;
    uint8_t  lastMode;      // 0=None, 1=STA DHCP, 2=STA Static, 3=AP
    uint8_t  bleInFlight;   // 0=stop BLE on arm, 1=keep BLE RO @ -6dBm
    uint8_t  otaPending;    // 1=reboot into GitHub Pull-OTA flow
    char     ghRepo[65];    // default "caydluther/FPV-Drone"
    char     ghToken[129];  // optional Fine-Grained PAT (blank for public repos)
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

// Packed BLE GATT Payloads
#pragma pack(push, 1)
struct BleTelemetryPkt {
    uint16_t chUs[8];        // 16 B
    uint8_t  r2Raw;          //  1 B
    uint16_t btnMask;        //  2 B
    uint8_t  flags;          //  1 B: b0=conn, b1=armed, b2=battEn, b3=dsBattValid, b4..5=dsBattState, b6=bleInFlight
    uint16_t txBattMv;       //  2 B
    uint8_t  dsBattPct;      //  1 B
    uint16_t dronePackDeciV; //  2 B
    uint8_t  droneCells;     //  1 B
    uint8_t  tiltDeg;        //  1 B (0..180, 0xFF=stale)
    uint8_t  activeProfile;  //  1 B
    uint16_t freeHeapKB;     //  2 B
    uint16_t minHeapKB;      //  2 B
    uint8_t  loopCpuPct;     //  1 B
    uint8_t  uplinkLq;       //  1 B (byte 33: 0..100 %)
    int8_t   uplinkRssi;     //  1 B (byte 34: dBm)
    int8_t   uplinkSnr;      //  1 B (byte 35: dB)
    uint32_t usbRtcConf;     //  4 B (bytes 36..39: RTC_CNTL_USB_CONF_REG 0x60008120)
    uint32_t usbWrapConf;    //  4 B (bytes 40..43: USB_WRAP_OTG_CONF_REG 0x60039000)
    uint32_t usbHprt;        //  4 B (bytes 44..47: USB_HPRT_REG 0x60080440)
    uint8_t  usbDiag;        //  1 B (byte 48: usbDiagState 0..3)
    uint8_t  usbNumDevices;  //  1 B (byte 49: usb_host_lib_info num_devices)
    uint8_t  usbNumClients;  //  1 B (byte 50: usb_host_lib_info num_clients)
    uint16_t usbLogSeq;      //  2 B (bytes 51..52: increments on captured USB log)
};

struct BleProfilePkt {
    uint8_t  profileIdx;     //  1 B (0..2)
    uint8_t  r2Db;           //  1 B (0..40)
    uint8_t  tExpoPct;       //  1 B (0..90)
    uint8_t  tCapPct;        //  1 B (50..100)
    uint8_t  sDb;            //  1 B (0..20)
    uint8_t  sExpoPct;       //  1 B (0..80)
    uint8_t  l2Mode;         //  1 B (0..3)
    uint8_t  zones[10];      // 10 B (0..8)
    uint8_t  r2Mode;         //  1 B (0..2)
    uint8_t  wpnStart;       //  1 B (0..8)
    uint8_t  wpnEnd;         //  1 B (1..9)
    uint8_t  wpnStrength;    //  1 B (1..7)
    uint16_t rpmIdle;        //  2 B (0..20000)
    uint16_t rpmMax;         //  2 B (1000..80000)
    uint8_t  saveFlag;       //  1 B (1=save to NVS)
};

struct BleSettingsPkt {
    BindCfg  binds;          // 22 B
    uint8_t  battEnabled;    //  1 B
    uint16_t battMultPct;    //  2 B
    uint8_t  bleInFlight;    //  1 B
    char     homeSsid[33];   // 33 B
    char     homePass[65];   // 65 B
    uint8_t  useStaticIp;    //  1 B
    uint32_t staticIp;       //  4 B
    uint32_t subnet;         //  4 B
    uint32_t gateway;        //  4 B
    uint32_t dns;            //  4 B
    uint32_t lastIp;         //  4 B (read-only)
    uint32_t lastSubnet;     //  4 B (read-only)
    uint32_t lastGateway;    //  4 B (read-only)
    uint32_t lastDns;        //  4 B (read-only)
    int8_t   lastRssi;       //  1 B (read-only)
    uint8_t  lastMode;       //  1 B (read-only)
    char     ghRepo[65];     // 65 B
    char     ghToken[129];   //129 B
    char     fwVersion[16];  // 16 B (read-only)
    char     lastNetError[48]; // 48 B (read-only, offset 369..416)
};

struct DualSenseUSBReport {
    uint8_t reportId;
    uint8_t lx, ly, rx, ry;
    uint8_t l2, r2;
    uint8_t seqCounter;
    uint8_t buttons[4];
};
#pragma pack(pop)

AppConfig cfg;
TriggerExtConfig tcfg;
NetConfig netCfg;
DualSenseHidState dsHidState = {};
char lastNetError[48] = "";

// Forward declarations for clean-heap boot flows
void enterIdleDeepSleep();
void startTuningWifi();
void setLastNetError(const char *msg);

// ---------------- RUNTIME STATE ----------------
uint16_t rcChannels[16];
volatile bool isArmed = false;
bool prevArmedState = false;
uint8_t flightMode = 0; // 0 = Angle, 1 = Horizon, 2 = Acro
uint32_t bootTime = 0;
volatile uint32_t lastActivityTime = 0;
uint32_t lastCrsfTime = 0;
uint32_t lastInputPacketTime = 0;
bool controllerConnected = false;
bool everConnected = false;
bool triggerConfigured = false;
bool wifiActive = false;
bool wifiStaConnected = false;

// Deferred cross-core / mode-transition flags
volatile bool pendingWifiStart = false;
volatile bool pendingWifiExitReboot = false;
volatile bool pendingWifiTest = false;
volatile bool pendingTriggerApply = false;
volatile bool pendingNvsSave = false;
volatile bool pendingFactoryReset = false;
volatile bool pendingRestart = false;
uint32_t restartScheduleTime = 0;

// Dongle Battery EMA State
float battEmaVolts = 0.0f;
bool battEmaSeeded = false;
uint32_t lastBattSampleTime = 0;

// DualSense Controller Battery State (USB Input Report 0x01, byte 53)
uint8_t dsBattPct = 0;
uint8_t dsBattState = 0; // 0=discharging, 1=charging, 2=full
bool dsBattValid = false;

// CRSF RX Telemetry State (D7)
static uint8_t crsfRxBuf[64];
static uint8_t crsfRxPos = 0;
float dronePackV = 0.0f;
uint8_t droneCells = 0;
uint32_t lastBattTelemTime = 0;
int16_t attPitchRaw = 0; // radians * 10000
int16_t attRollRaw  = 0; // radians * 10000
uint32_t lastAttTelemTime = 0;
uint8_t uplinkLq = 0;    // 0..100 %
int8_t  uplinkRssi = 0;  // dBm (negated payload[0])
int8_t  uplinkSnr = 0;   // dB
uint32_t lastLinkStatsTime = 0;

// DualSense Battery Feedback State (Rate-limited)
uint8_t lastBattLedZone = 0xFF; // 0=none, 1=green, 2=yellow, 3=red
bool lowBattRumbleOn = false;
uint32_t lastLowBattPulseTime = 0;

// Level-Only Soft-Landing Ramp State
bool rampActive = false;
uint32_t rampStartTime = 0;
uint16_t rampStartThrottle = CRSF_CHANNEL_MIN;

// Runtime Diagnostics (Loop CPU % of 4000 us 250Hz budget & Heap)
float loopCpuEmaPct = 0.0f;
uint8_t loopCpuPct = 0;
uint16_t freeHeapKB = 0;
uint16_t minHeapKB = 0;
uint32_t lastDiagSampleTime = 0;

// NimBLE Runtime State
bool bleActive = false;
volatile bool bleConnected = false;
volatile bool bleSubscribed = false;
uint32_t lastBleNotifyTime = 0;
NimBLEServer *pBleServer = nullptr;
NimBLECharacteristic *pCharTelem = nullptr;
NimBLECharacteristic *pCharProf  = nullptr;
NimBLECharacteristic *pCharSet   = nullptr;
NimBLECharacteristic *pCharCtrl   = nullptr;
NimBLECharacteristic *pCharUsbLog = nullptr;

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
volatile bool outXferBusy = false;
bool outXferPending = false;
bool pendingDevClose = false;
uint8_t ep_in_addr = 0x84;
uint8_t ep_out_addr = 0x03;

// Live USB-OTG Register & Host Library Diagnostic Snapshot (sampled every 200 ms)
uint32_t usbRtcConfReg  = 0;
uint32_t usbWrapConfReg = 0;
uint32_t usbHprtReg     = 0;
uint8_t  usbNumDevices  = 0;
uint8_t  usbNumClients  = 0;
uint32_t lastUsbRegSampleTime = 0;

// Lightweight Ring Buffer for USB Host Library Log Capture (USBH/HUB/ENUM/HCD)
#define USB_LOG_RING_SIZE 384
static char usbLogRing[USB_LOG_RING_SIZE];
static size_t usbLogHead = 0;
static size_t usbLogLen  = 0;
static uint16_t usbLogSeq = 0;
static portMUX_TYPE usbLogMux = portMUX_INITIALIZER_UNLOCKED;
static vprintf_like_t origLogVprintf = NULL;

static void usbLogAppendStr(const char *s) {
    if (!s || !*s) return;
    portENTER_CRITICAL(&usbLogMux);
    for (const char *p = s; *p; p++) {
        if (*p == '\033' && p[1] == '[') {
            p += 2;
            while (*p && *p != 'm') p++;
            if (!*p) break;
            continue;
        }
        if (*p == '\r') continue;
        usbLogRing[usbLogHead] = *p;
        usbLogHead = (usbLogHead + 1) % USB_LOG_RING_SIZE;
        if (usbLogLen < USB_LOG_RING_SIZE) usbLogLen++;
    }
    usbLogSeq++;
    portEXIT_CRITICAL(&usbLogMux);
}

static size_t usbLogCopyOut(char *dst, size_t maxLen) {
    if (!dst || maxLen == 0) return 0;
    portENTER_CRITICAL(&usbLogMux);
    size_t n = (usbLogLen < maxLen - 1) ? usbLogLen : (maxLen - 1);
    size_t start = (usbLogHead + USB_LOG_RING_SIZE - n) % USB_LOG_RING_SIZE;
    for (size_t i = 0; i < n; i++) {
        dst[i] = usbLogRing[(start + i) % USB_LOG_RING_SIZE];
    }
    dst[n] = '\0';
    portEXIT_CRITICAL(&usbLogMux);
    return n;
}

static int usbLogVprintfHook(const char *fmt, va_list args) {
    if (!xPortInIsrContext()) {
        char line[160];
        va_list copy;
        va_copy(copy, args);
        int n = vsnprintf(line, sizeof(line), fmt, copy);
        va_end(copy);
        if (n > 0) {
            if (strstr(line, "USBH") || strstr(line, "HUB") ||
                strstr(line, "ENUM") || strstr(line, "HCD") ||
                strstr(line, "USB_")) {
                usbLogAppendStr(line);
            }
        }
    }
    return origLogVprintf ? origLogVprintf(fmt, args) : 0;
}

// Forward declarations
void sendAdaptiveTriggerConfig();
void saveConfig();
void saveNetConfig();
void stopBle();
void startBle();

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

void loadNetDefaults() {
    memset(&netCfg, 0, sizeof(netCfg));
    netCfg.magic       = NETCFG_MAGIC;
    netCfg.useStaticIp = 0;
    netCfg.subnet      = (uint32_t)IPAddress(255, 255, 255, 0);
    netCfg.dns         = (uint32_t)IPAddress(1, 1, 1, 1);
    netCfg.bleInFlight = 0;
    netCfg.otaPending  = 0;
    strncpy(netCfg.ghRepo, "caydluther/FPV-Drone", sizeof(netCfg.ghRepo) - 1);
    netCfg.ghToken[0]  = '\0';
}

void saveNetConfig() {
    prefs.begin("dstx", false);
    prefs.putBytes("netcfg", &netCfg, sizeof(netCfg));
    prefs.end();
}

void setLastNetError(const char *msg) {
    char tmp[48];
    memset(tmp, 0, sizeof(tmp));
    if (msg) strncpy(tmp, msg, sizeof(tmp) - 1);
    if (strncmp(lastNetError, tmp, sizeof(lastNetError)) != 0) {
        memcpy(lastNetError, tmp, sizeof(lastNetError));
        prefs.begin("dstx", false);
        prefs.putString("neterr", lastNetError);
        prefs.end();
    }
}

void saveConfig() {
    prefs.begin("dstx", false);
    prefs.putBytes("cfg", &cfg, sizeof(cfg));
    prefs.putBytes("tcfg", &tcfg, sizeof(tcfg));
    prefs.putBytes("netcfg", &netCfg, sizeof(netCfg));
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

    size_t nlen = prefs.getBytesLength("netcfg");
    if (nlen == sizeof(netCfg)) {
        prefs.getBytes("netcfg", &netCfg, sizeof(netCfg));
        if (netCfg.magic != NETCFG_MAGIC) {
            loadNetDefaults();
            needSave = true;
        }
    } else {
        loadNetDefaults();
        needSave = true;
    }

    memset(lastNetError, 0, sizeof(lastNetError));
    String errStr = prefs.getString("neterr", "");
    if (errStr.length() > 0) {
        strncpy(lastNetError, errStr.c_str(), sizeof(lastNetError) - 1);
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
    if (outXferBusy) {
        outXferPending = true;
        return;
    }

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
    outXferBusy = true;
    if (usb_host_transfer_submit(out_xfer) != ESP_OK) {
        outXferBusy = false;
    }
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

    // Player LED Bar: Outer LEDs in Wi-Fi OTA Mode, Center LED in Normal/Flight Mode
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
    } else if (type == CRSF_FRAMETYPE_LINK_STATISTICS && payloadLen >= 10) {
        int16_t rssiNeg = -(int16_t)payload[0];
        uplinkRssi = (int8_t)constrain(rssiNeg, -128, 0);
        uplinkLq   = payload[2];
        uplinkSnr  = (int8_t)payload[3];
        lastLinkStatsTime = millis();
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

    if (len >= 54) {
        uint8_t level = data[53] & 0x0F;
        dsBattState = (data[53] >> 4) & 0x0F;
        dsBattPct = (uint8_t)min((int)level * 10 + 5, 100);
        if (dsBattState == 2) dsBattPct = 100;
        dsBattValid = true;
    }

    // 1. Primary Flight Axes
    rcChannels[0] = mapAxis(rep->rx, false);      // CH1: Roll
    rcChannels[1] = mapAxis(rep->ry, true);       // CH2: Pitch
    rcChannels[2] = mapTriggerThrottle(rep->r2);  // CH3: Throttle
    rcChannels[3] = mapAxis(rep->lx, false);      // CH4: Yaw

    // 2. Disarmed-only Local Wi-Fi OTA Fallback Toggle (Hold combo for 2s)
    if (!isArmed && comboDown(curBtnMask, cfg.binds.wifi)) {
        if (wifiHoldStart == 0) wifiHoldStart = millis();
        else if (!wifiHoldTriggered && (millis() - wifiHoldStart >= 2000)) {
            wifiHoldTriggered = true;
            if (wifiActive) pendingWifiExitReboot = true;
            else            pendingWifiStart = true;
        }
    } else {
        wifiHoldStart = 0;
        wifiHoldTriggered = false;
    }

    // 3. Arming / Disarming Logic (Blocked while Local Wi-Fi OTA Mode is active)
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
// NETWORK HELPERS (DHCP / STATIC IP + LEASE CACHING)
// ============================================================================
static String ipToStr(uint32_t raw) {
    if (raw == 0) return String("0.0.0.0");
    return IPAddress(raw).toString();
}

static uint32_t strToIp(const String &s, uint32_t fallback) {
    IPAddress ip;
    if (s.length() > 0 && ip.fromString(s)) return (uint32_t)ip;
    return fallback;
}

void cacheStaLease() {
    uint32_t ip   = (uint32_t)WiFi.localIP();
    uint32_t sub  = (uint32_t)WiFi.subnetMask();
    uint32_t gw   = (uint32_t)WiFi.gatewayIP();
    uint32_t dns  = (uint32_t)WiFi.dnsIP();
    int8_t   rssi = (int8_t)constrain(WiFi.RSSI(), -127, 0);
    uint8_t  mode = netCfg.useStaticIp ? 2 : 1;

    if (netCfg.lastIp != ip || netCfg.lastSubnet != sub || netCfg.lastGateway != gw ||
        netCfg.lastDns != dns || netCfg.lastRssi != rssi || netCfg.lastMode != mode) {
        netCfg.lastIp      = ip;
        netCfg.lastSubnet  = sub;
        netCfg.lastGateway = gw;
        netCfg.lastDns     = dns;
        netCfg.lastRssi    = rssi;
        netCfg.lastMode    = mode;
        saveNetConfig();
    }
}

bool connectStaWifi(uint32_t timeoutMs, bool pumpUsbHost) {
    if (strlen(cfg.homeSsid) == 0) return false;

    WiFi.mode(WIFI_STA);
    if (netCfg.useStaticIp && netCfg.staticIp != 0) {
        IPAddress ip(netCfg.staticIp);
        IPAddress gw(netCfg.gateway);
        IPAddress sub(netCfg.subnet ? netCfg.subnet : (uint32_t)IPAddress(255, 255, 255, 0));
        IPAddress dns(netCfg.dns ? netCfg.dns : (uint32_t)IPAddress(1, 1, 1, 1));
        WiFi.config(ip, gw, sub, dns);
    }

    WiFi.begin(cfg.homeSsid, cfg.homePass);
    uint32_t t0 = millis();
    while (WiFi.status() != WL_CONNECTED && (millis() - t0 < timeoutMs)) {
        if (pumpUsbHost && client_hdl) {
            uint32_t event_flags;
            usb_host_lib_handle_events(0, &event_flags);
            usb_host_client_handle_events(client_hdl, 0);
        } else {
            digitalWrite(LED_BUILTIN, ((millis() / 250) % 2) ? HIGH : LOW);
        }
        delay(50);
    }

    if (WiFi.status() == WL_CONNECTED) {
        cacheStaLease();
        return true;
    }
    return false;
}

// ============================================================================
// 1-TAP GITHUB RELEASES PULL-OTA (CLEAN-HEAP BOOT FLOW)
// ============================================================================
static String extractJsonStringField(const String &json, const char *key) {
    String pat = String("\"") + key + "\"";
    int kIdx = json.indexOf(pat);
    if (kIdx < 0) return "";
    int colon = json.indexOf(':', kIdx + pat.length());
    if (colon < 0) return "";
    int q1 = json.indexOf('"', colon + 1);
    if (q1 < 0) return "";
    int q2 = json.indexOf('"', q1 + 1);
    if (q2 < 0) return "";
    return json.substring(q1 + 1, q2);
}

void runGithubPullOta() {
    digitalWrite(LED_BUILTIN, LOW); // ON

    if (strlen(cfg.homeSsid) == 0) {
        setLastNetError("No Wi-Fi SSID");
    } else if (strlen(netCfg.ghRepo) == 0) {
        setLastNetError("No GitHub repo");
    } else if (!connectStaWifi(15000UL, false)) {
        setLastNetError("Wi-Fi timeout");
    } else {
        WiFiClientSecure client;
        client.setInsecure();

        String baseUrl = String("https://github.com/") + netCfg.ghRepo + "/releases/download/latest/";
        String verUrl  = baseUrl + "version.json";

        HTTPClient http;
        http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
        http.setTimeout(15000);
        if (!http.begin(client, verUrl)) {
            setLastNetError("TLS/Connect fail");
        } else {
            if (netCfg.ghToken[0] != '\0') {
                http.addHeader("Authorization", String("Bearer ") + netCfg.ghToken);
            }
            int code = http.GET();
            String remoteSha;
            if (code == HTTP_CODE_OK) {
                String payload = http.getString();
                remoteSha = extractJsonStringField(payload, "sha");
                if (remoteSha.length() == 0) setLastNetError("JSON parse fail");
            } else if (code <= 0) {
                setLastNetError("TLS/Connect fail");
            } else {
                char errBuf[24];
                snprintf(errBuf, sizeof(errBuf), "HTTP %d", code);
                setLastNetError(errBuf);
            }
            http.end();

            if (remoteSha.length() > 0 && remoteSha == String(FW_VERSION)) {
                setLastNetError("Up to date");
            } else if (remoteSha.length() > 0) {
                String binUrl = baseUrl + "firmware.bin";
                HTTPClient binHttp;
                binHttp.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
                binHttp.setTimeout(25000);
                if (!binHttp.begin(client, binUrl)) {
                    setLastNetError("TLS/Connect fail");
                } else {
                    if (netCfg.ghToken[0] != '\0') {
                        binHttp.addHeader("Authorization", String("Bearer ") + netCfg.ghToken);
                    }
                    int binCode = binHttp.GET();
                    int totalLen = binHttp.getSize();
                    if (binCode <= 0) {
                        setLastNetError("TLS/Connect fail");
                    } else if (binCode != HTTP_CODE_OK) {
                        char errBuf[24];
                        snprintf(errBuf, sizeof(errBuf), "HTTP %d", binCode);
                        setLastNetError(errBuf);
                    } else if (totalLen <= 0 || !Update.begin((size_t)totalLen)) {
                        setLastNetError("Flash write fail");
                    } else {
                        WiFiClient *stream = binHttp.getStreamPtr();
                        uint8_t buf[1024];
                        size_t written = 0;
                        uint32_t lastBlink = millis();
                        bool ledState = false;
                        uint32_t lastDataMs = millis();

                        while (written < (size_t)totalLen) {
                            size_t avail = stream->available();
                            if (avail > 0) {
                                size_t toRead = (avail > sizeof(buf)) ? sizeof(buf) : avail;
                                int n = stream->readBytes(buf, toRead);
                                if (n > 0) {
                                    if (Update.write(buf, (size_t)n) != (size_t)n) break;
                                    written += (size_t)n;
                                    lastDataMs = millis();
                                }
                            } else {
                                if (!binHttp.connected() || (millis() - lastDataMs > 10000UL)) break;
                                delay(2);
                            }
                            if (millis() - lastBlink >= 60UL) {
                                lastBlink = millis();
                                ledState = !ledState;
                                digitalWrite(LED_BUILTIN, ledState ? LOW : HIGH);
                            }
                        }

                        if (written == (size_t)totalLen && Update.end(true)) {
                            setLastNetError("OTA flashed OK");
                        } else {
                            Update.abort();
                            setLastNetError("Flash write fail");
                        }
                    }
                    binHttp.end();
                }
            }
        }
    }

    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
    digitalWrite(LED_BUILTIN, HIGH);
    delay(150);
    ESP.restart();
}

void runWifiTestAndCache() {
    digitalWrite(LED_BUILTIN, LOW); // ON
    if (strlen(cfg.homeSsid) == 0) {
        setLastNetError("No Wi-Fi SSID");
    } else if (connectStaWifi(15000UL, false)) {
        setLastNetError(netCfg.useStaticIp ? "OK (Static)" : "OK (DHCP)");
    } else {
        setLastNetError("Wi-Fi timeout");
    }
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
    digitalWrite(LED_BUILTIN, HIGH);
    delay(150);
    ESP.restart();
}

// ============================================================================
// NIMBLE GATT PERIPHERAL (PRIMARY TUNER & TELEMETRY)
// ============================================================================
static void packProfilePkt(BleProfilePkt &pkt) {
    uint8_t idx = (cfg.activeProfile < 3) ? cfg.activeProfile : 0;
    const ProfileCfg &p = cfg.profiles[idx];
    const ProfileTriggerExt &pe = tcfg.profiles[idx];
    pkt.profileIdx  = idx;
    pkt.r2Db        = p.r2Db;
    pkt.tExpoPct    = p.tExpoPct;
    pkt.tCapPct     = p.tCapPct;
    pkt.sDb         = p.sDb;
    pkt.sExpoPct    = p.sExpoPct;
    pkt.l2Mode      = p.l2Mode;
    memcpy(pkt.zones, p.zones, 10);
    pkt.r2Mode      = pe.r2Mode;
    pkt.wpnStart    = pe.wpnStart;
    pkt.wpnEnd      = pe.wpnEnd;
    pkt.wpnStrength = pe.wpnStrength;
    pkt.rpmIdle     = pe.rpmIdle;
    pkt.rpmMax      = pe.rpmMax;
    pkt.saveFlag    = 0;
}

static void packSettingsPkt(BleSettingsPkt &pkt) {
    memset(&pkt, 0, sizeof(pkt));
    pkt.binds       = cfg.binds;
    pkt.battEnabled = cfg.battEnabled;
    pkt.battMultPct = cfg.battMultPct;
    pkt.bleInFlight = netCfg.bleInFlight;
    strncpy(pkt.homeSsid, cfg.homeSsid, sizeof(pkt.homeSsid) - 1);
    strncpy(pkt.homePass, cfg.homePass, sizeof(pkt.homePass) - 1);
    pkt.useStaticIp = netCfg.useStaticIp;
    pkt.staticIp    = netCfg.staticIp;
    pkt.subnet      = netCfg.subnet;
    pkt.gateway     = netCfg.gateway;
    pkt.dns         = netCfg.dns;
    pkt.lastIp      = netCfg.lastIp;
    pkt.lastSubnet  = netCfg.lastSubnet;
    pkt.lastGateway = netCfg.lastGateway;
    pkt.lastDns     = netCfg.lastDns;
    pkt.lastRssi    = netCfg.lastRssi;
    pkt.lastMode    = netCfg.lastMode;
    strncpy(pkt.ghRepo,  netCfg.ghRepo,  sizeof(pkt.ghRepo) - 1);
    strncpy(pkt.ghToken, netCfg.ghToken, sizeof(pkt.ghToken) - 1);
    strncpy(pkt.fwVersion, FW_VERSION, sizeof(pkt.fwVersion) - 1);
    strncpy(pkt.lastNetError, lastNetError, sizeof(pkt.lastNetError) - 1);
}

static void configureAndStartBleAdvertising() {
    NimBLEAdvertising *pAdvertising = NimBLEDevice::getAdvertising();
    pAdvertising->reset();

    NimBLEAdvertisementData advData;
    advData.setFlags(BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP);
    advData.addServiceUUID(BLE_SVC_UUID);
    pAdvertising->setAdvertisementData(advData);

    NimBLEAdvertisementData scanResp;
    scanResp.setName("DualSense-TX");
    pAdvertising->setScanResponseData(scanResp);
    pAdvertising->enableScanResponse(true);

    pAdvertising->start();
}

class TxBleServerCb : public NimBLEServerCallbacks {
    void onConnect(NimBLEServer *pServer, NimBLEConnInfo &connInfo) override {
        bleConnected = true;
        markActivity();
        // Request 30-60ms interval, 0 latency, 5000ms (500 * 10ms) supervision timeout
        pServer->updateConnParams(connInfo.getConnHandle(), 24, 48, 0, 500);
    }
    void onDisconnect(NimBLEServer *pServer, NimBLEConnInfo &connInfo, int reason) override {
        bleConnected = false;
        bleSubscribed = false;
        markActivity();
        if (bleActive && !wifiActive) {
            configureAndStartBleAdvertising();
        }
    }
};

class TxTelemCb : public NimBLECharacteristicCallbacks {
    void onSubscribe(NimBLECharacteristic *pChar, NimBLEConnInfo &connInfo, uint16_t subValue) override {
        bleSubscribed = (subValue != 0);
        markActivity();
    }
};

class TxProfileCb : public NimBLECharacteristicCallbacks {
    void onRead(NimBLECharacteristic *pChar, NimBLEConnInfo &connInfo) override {
        BleProfilePkt pkt;
        packProfilePkt(pkt);
        pChar->setValue((const uint8_t *)&pkt, sizeof(pkt));
    }
    void onWrite(NimBLECharacteristic *pChar, NimBLEConnInfo &connInfo) override {
        if (isArmed) return; // Hard safety: reject all writes while armed
        markActivity();
        std::string val = pChar->getValue();
        if (val.size() < sizeof(BleProfilePkt)) return;

        BleProfilePkt pkt;
        memcpy(&pkt, val.data(), sizeof(pkt));

        uint8_t idx = (pkt.profileIdx <= 2) ? pkt.profileIdx : 2;
        cfg.activeProfile = idx;
        ProfileCfg &p = cfg.profiles[idx];
        ProfileTriggerExt &pe = tcfg.profiles[idx];

        p.r2Db     = (pkt.r2Db <= 40) ? pkt.r2Db : 40;
        p.tExpoPct = (pkt.tExpoPct <= 90) ? pkt.tExpoPct : 90;
        p.tCapPct  = constrain(pkt.tCapPct, (uint8_t)50, (uint8_t)100);
        p.sDb      = (pkt.sDb <= 20) ? pkt.sDb : 20;
        p.sExpoPct = (pkt.sExpoPct <= 80) ? pkt.sExpoPct : 80;
        p.l2Mode   = (pkt.l2Mode <= 3) ? pkt.l2Mode : 3;
        for (int i = 0; i < 10; i++) p.zones[i] = (pkt.zones[i] <= 8) ? pkt.zones[i] : 8;

        pe.r2Mode      = (pkt.r2Mode <= 2) ? pkt.r2Mode : 2;
        pe.wpnStart    = (pkt.wpnStart <= 8) ? pkt.wpnStart : 8;
        pe.wpnEnd      = constrain(pkt.wpnEnd, (uint8_t)(pe.wpnStart + 1), (uint8_t)9);
        if (pe.wpnEnd <= pe.wpnStart) pe.wpnEnd = constrain((uint8_t)(pe.wpnStart + 1), (uint8_t)1, (uint8_t)9);
        pe.wpnStrength = constrain(pkt.wpnStrength, (uint8_t)1, (uint8_t)7);
        pe.rpmIdle     = (pkt.rpmIdle <= 20000) ? pkt.rpmIdle : 20000;
        uint16_t minMax = (uint16_t)(pe.rpmIdle + 1000);
        pe.rpmMax      = (pkt.rpmMax < minMax) ? minMax : pkt.rpmMax;

        pendingTriggerApply = true;
        if (pkt.saveFlag == 1) pendingNvsSave = true;
    }
};

class TxSettingsCb : public NimBLECharacteristicCallbacks {
    void onRead(NimBLECharacteristic *pChar, NimBLEConnInfo &connInfo) override {
        BleSettingsPkt pkt;
        packSettingsPkt(pkt);
        pChar->setValue((const uint8_t *)&pkt, sizeof(pkt));
    }
    void onWrite(NimBLECharacteristic *pChar, NimBLEConnInfo &connInfo) override {
        if (isArmed) return; // Hard safety: reject all writes while armed
        markActivity();
        std::string val = pChar->getValue();
        if (val.size() < offsetof(BleSettingsPkt, lastNetError)) return;

        BleSettingsPkt pkt;
        memset(&pkt, 0, sizeof(pkt));
        memcpy(&pkt, val.data(), (val.size() < sizeof(pkt)) ? val.size() : sizeof(pkt));

        if (pkt.binds.disarm != 0 || pkt.binds.disarm2 != 0) {
            cfg.binds = pkt.binds;
        }
        uint8_t newBattEn = pkt.battEnabled ? 1 : 0;
        uint16_t newBattMult = constrain(pkt.battMultPct, (uint16_t)100, (uint16_t)500);
        if (newBattEn != cfg.battEnabled || newBattMult != cfg.battMultPct) {
            cfg.battEnabled = newBattEn;
            cfg.battMultPct = newBattMult;
            battEmaSeeded = false;
        }

        netCfg.bleInFlight = pkt.bleInFlight ? 1 : 0;
        strncpy(cfg.homeSsid, pkt.homeSsid, sizeof(cfg.homeSsid) - 1);
        cfg.homeSsid[sizeof(cfg.homeSsid) - 1] = '\0';
        strncpy(cfg.homePass, pkt.homePass, sizeof(cfg.homePass) - 1);
        cfg.homePass[sizeof(cfg.homePass) - 1] = '\0';

        netCfg.useStaticIp = pkt.useStaticIp ? 1 : 0;
        netCfg.staticIp    = pkt.staticIp;
        netCfg.subnet      = pkt.subnet;
        netCfg.gateway     = pkt.gateway;
        netCfg.dns         = pkt.dns;

        strncpy(netCfg.ghRepo, pkt.ghRepo, sizeof(netCfg.ghRepo) - 1);
        netCfg.ghRepo[sizeof(netCfg.ghRepo) - 1] = '\0';
        strncpy(netCfg.ghToken, pkt.ghToken, sizeof(netCfg.ghToken) - 1);
        netCfg.ghToken[sizeof(netCfg.ghToken) - 1] = '\0';

        pendingNvsSave = true;
    }
};

class TxControlCb : public NimBLECharacteristicCallbacks {
    void onWrite(NimBLECharacteristic *pChar, NimBLEConnInfo &connInfo) override {
        if (isArmed) return; // Hard safety: reject all writes while armed
        markActivity();
        std::string val = pChar->getValue();
        if (val.empty()) return;

        uint8_t op = (uint8_t)val[0];
        if (op == 0x01) {
            // Save NVS
            pendingNvsSave = true;
        } else if (op == 0x02 && val.size() >= 2) {
            // Switch active profile (0..2)
            uint8_t idx = (uint8_t)val[1];
            cfg.activeProfile = (idx <= 2) ? idx : 2;
            pendingTriggerApply = true;
            pendingNvsSave = true;
        } else if (op == 0x03) {
            // Enter Local Wi-Fi OTA Mode
            pendingWifiStart = true;
        } else if (op == 0x04) {
            // Factory Reset
            pendingFactoryReset = true;
        } else if (op == 0x05) {
            // Trigger GitHub Releases Pull-OTA
            netCfg.otaPending = 1;
            pendingNvsSave = true;
            pendingRestart = true;
            restartScheduleTime = millis() + 200UL;
        } else if (op == 0x06) {
            // Test Wi-Fi / Refresh Cached Network Lease (no OTA)
            pendingWifiTest = true;
        }
    }
};

class TxUsbLogCb : public NimBLECharacteristicCallbacks {
    void onRead(NimBLECharacteristic *pChar, NimBLEConnInfo &connInfo) override {
        char buf[USB_LOG_RING_SIZE + 1];
        size_t n = usbLogCopyOut(buf, sizeof(buf));
        pChar->setValue((const uint8_t *)buf, n);
    }
};

static TxBleServerCb bleServerCb;
static TxTelemCb     bleTelemCb;
static TxProfileCb   bleProfileCb;
static TxSettingsCb  bleSettingsCb;
static TxControlCb   bleControlCb;
static TxUsbLogCb    bleUsbLogCb;

void startBle() {
    if (bleActive || wifiActive) return;

    NimBLEDevice::init("DualSense-TX");
    NimBLEDevice::setMTU(517);
    NimBLEDevice::setPower(isArmed ? -6 : 3);

    pBleServer = NimBLEDevice::createServer();
    pBleServer->setCallbacks(&bleServerCb);

    NimBLEService *pSvc = pBleServer->createService(BLE_SVC_UUID);

    pCharTelem = pSvc->createCharacteristic(BLE_CHAR_TELEM_UUID, NIMBLE_PROPERTY::NOTIFY);
    pCharTelem->setCallbacks(&bleTelemCb);

    pCharProf = pSvc->createCharacteristic(BLE_CHAR_PROF_UUID, NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::WRITE);
    pCharProf->setCallbacks(&bleProfileCb);

    pCharSet = pSvc->createCharacteristic(BLE_CHAR_SET_UUID, NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::WRITE);
    pCharSet->setCallbacks(&bleSettingsCb);

    pCharCtrl = pSvc->createCharacteristic(BLE_CHAR_CTRL_UUID, NIMBLE_PROPERTY::WRITE);
    pCharCtrl->setCallbacks(&bleControlCb);

    pCharUsbLog = pSvc->createCharacteristic(BLE_CHAR_USBLOG_UUID, NIMBLE_PROPERTY::READ);
    pCharUsbLog->setCallbacks(&bleUsbLogCb);

    pBleServer->start();

    configureAndStartBleAdvertising();

    bleActive = true;
}

void stopBle() {
    if (!bleActive) return;
    bleActive = false;
    bleConnected = false;
    bleSubscribed = false;
    pBleServer = nullptr;
    pCharTelem = nullptr;
    pCharProf  = nullptr;
    pCharSet   = nullptr;
    pCharCtrl   = nullptr;
    pCharUsbLog = nullptr;
    NimBLEDevice::deinit(true);
}

void sendBleTelemetry(uint32_t nowMs) {
    if (!bleActive || !bleConnected || !bleSubscribed || !pCharTelem) return;

    BleTelemetryPkt pkt;
    for (int i = 0; i < 8; i++) pkt.chUs[i] = crsfToUs(rcChannels[i]);
    pkt.r2Raw   = curR2Raw;
    pkt.btnMask = curBtnMask;

    uint8_t fl = 0;
    if (controllerConnected) fl |= (1U << 0);
    if (isArmed)             fl |= (1U << 1);
    if (cfg.battEnabled)     fl |= (1U << 2);
    if (dsBattValid)         fl |= (1U << 3);
    fl |= ((dsBattState & 0x03U) << 4);
    if (netCfg.bleInFlight)  fl |= (1U << 6);
    pkt.flags = fl;

    float txV = readBatteryVoltage();
    pkt.txBattMv = (txV > 0.0f) ? (uint16_t)lroundf(txV * 1000.0f) : 0;
    pkt.dsBattPct = dsBattPct;

    bool battFresh = (lastBattTelemTime != 0) && (nowMs - lastBattTelemTime < 5000UL);
    pkt.dronePackDeciV = battFresh ? (uint16_t)lroundf(dronePackV * 10.0f) : 0;
    pkt.droneCells     = battFresh ? droneCells : 0;

    bool attFresh = (lastAttTelemTime != 0) && (nowMs - lastAttTelemTime < 500UL);
    if (attFresh) {
        float cosTilt = constrain(cosf(attPitchRaw * 0.0001f) * cosf(attRollRaw * 0.0001f), -1.0f, 1.0f);
        pkt.tiltDeg = (uint8_t)constrain((int)lroundf(acosf(cosTilt) * 57.29578f), 0, 180);
    } else {
        pkt.tiltDeg = 0xFF;
    }

    pkt.activeProfile = cfg.activeProfile;
    pkt.freeHeapKB    = freeHeapKB;
    pkt.minHeapKB     = minHeapKB;
    pkt.loopCpuPct    = loopCpuPct;

    if (lastLinkStatsTime == 0 || (nowMs - lastLinkStatsTime > 2000UL)) {
        uplinkLq = 0;
        uplinkRssi = 0;
        uplinkSnr = 0;
    }
    pkt.uplinkLq      = uplinkLq;
    pkt.uplinkRssi    = uplinkRssi;
    pkt.uplinkSnr     = uplinkSnr;
    pkt.usbRtcConf    = usbRtcConfReg;
    pkt.usbWrapConf   = usbWrapConfReg;
    pkt.usbHprt       = usbHprtReg;
    pkt.usbDiag       = usbDiagState;
    pkt.usbNumDevices = usbNumDevices;
    pkt.usbNumClients = usbNumClients;
    pkt.usbLogSeq     = usbLogSeq;

    pCharTelem->setValue((const uint8_t *)&pkt, sizeof(pkt));
    pCharTelem->notify();
}

// ============================================================================
// MINIMAL LOCAL WI-FI OTA FALLBACK SERVER
// ============================================================================
void setupLocalOtaWebRoutes() {
    server.on("/", HTTP_GET, []() {
        markActivity();
        server.send_P(200, "text/html", WEB_UI_HTML);
    });

    server.on("/api/net", HTTP_GET, []() {
        const char *modeStr = wifiStaConnected ? (netCfg.useStaticIp ? "STA (Static)" : "STA (DHCP)") : "Temp AP";
        String ip  = wifiStaConnected ? WiFi.localIP().toString()     : WiFi.softAPIP().toString();
        String sub = wifiStaConnected ? WiFi.subnetMask().toString()  : String("255.255.255.0");
        String gw  = wifiStaConnected ? WiFi.gatewayIP().toString()   : WiFi.softAPIP().toString();
        String dns = wifiStaConnected ? WiFi.dnsIP().toString()       : String("0.0.0.0");
        int rssi   = wifiStaConnected ? WiFi.RSSI() : 0;

        String s = "{";
        s += "\"fw\":\"" + String(FW_VERSION) + "\"";
        s += ",\"mode\":\"" + String(modeStr) + "\"";
        s += ",\"ip\":\"" + ip + "\",\"sub\":\"" + sub + "\",\"gw\":\"" + gw + "\",\"dns\":\"" + dns + "\"";
        s += ",\"rssi\":" + String(rssi);
        s += ",\"heapKB\":" + String(freeHeapKB) + ",\"minHeapKB\":" + String(minHeapKB) + ",\"cpu\":" + String(loopCpuPct);
        s += ",\"hSsid\":\"" + String(cfg.homeSsid) + "\",\"aSsid\":\"" + String(cfg.apSsid) + "\"";
        s += ",\"useStat\":" + String(netCfg.useStaticIp);
        s += ",\"sIp\":\"" + ipToStr(netCfg.staticIp) + "\",\"sSub\":\"" + ipToStr(netCfg.subnet) + "\"";
        s += ",\"sGw\":\"" + ipToStr(netCfg.gateway) + "\",\"sDns\":\"" + ipToStr(netCfg.dns) + "\"";
        s += ",\"netErr\":\"" + String(lastNetError) + "\"}";
        server.send(200, "application/json", s);
    });

    server.on("/api/wifi", HTTP_POST, []() {
        markActivity();
        strncpy(cfg.homeSsid, server.arg("hSsid").c_str(), sizeof(cfg.homeSsid) - 1);
        cfg.homeSsid[sizeof(cfg.homeSsid) - 1] = '\0';
        if (server.arg("hPass").length() > 0) {
            strncpy(cfg.homePass, server.arg("hPass").c_str(), sizeof(cfg.homePass) - 1);
            cfg.homePass[sizeof(cfg.homePass) - 1] = '\0';
        }
        String aSsid = server.arg("aSsid");
        if (aSsid.length() > 0) {
            strncpy(cfg.apSsid, aSsid.c_str(), sizeof(cfg.apSsid) - 1);
            cfg.apSsid[sizeof(cfg.apSsid) - 1] = '\0';
        }
        if (server.arg("aPass").length() > 0) {
            strncpy(cfg.apPass, server.arg("aPass").c_str(), sizeof(cfg.apPass) - 1);
            cfg.apPass[sizeof(cfg.apPass) - 1] = '\0';
        }
        netCfg.useStaticIp = server.arg("useStat").toInt() ? 1 : 0;
        netCfg.staticIp    = strToIp(server.arg("sIp"),  netCfg.staticIp);
        netCfg.subnet      = strToIp(server.arg("sSub"), netCfg.subnet);
        netCfg.gateway     = strToIp(server.arg("sGw"),  netCfg.gateway);
        netCfg.dns         = strToIp(server.arg("sDns"), netCfg.dns);
        saveConfig();
        server.send(200, "text/plain", "OK");
    });

    server.on("/api/exit", HTTP_POST, []() {
        markActivity();
        server.send(200, "text/plain", "OK");
        pendingWifiExitReboot = true;
    });

    server.on("/update", HTTP_POST, []() {
        markActivity();
        bool ok = !Update.hasError();
        setLastNetError(ok ? "OTA flashed OK" : "Flash write fail");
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

void startTuningWifi() {
    isArmed = false;
    wifiActive = true;
    wifiStaConnected = false;

    if (strlen(cfg.homeSsid) > 0) {
        wifiStaConnected = connectStaWifi(10000UL, false);
    }

    if (wifiStaConnected) {
        setLastNetError(netCfg.useStaticIp ? "OK (Static)" : "OK (DHCP)");
    } else {
        WiFi.mode(WIFI_AP);
        if (strlen(cfg.apPass) >= 8) WiFi.softAP(cfg.apSsid, cfg.apPass);
        else                         WiFi.softAP(cfg.apSsid);
        netCfg.lastMode = 3;
        setLastNetError("AP Fallback");
    }

    MDNS.begin("dualsense-tx");
    setupLocalOtaWebRoutes();
    server.begin();
    markActivity();

    // Mark OTA app valid if we booted cleanly into Local Wi-Fi OTA
    esp_ota_mark_app_valid_cancel_rollback();

    // Stay in dedicated clean-heap Local Wi-Fi OTA loop until upload or Exit/Reboot
    while (true) {
        uint32_t loopStartUs = micros();

        uint32_t m = millis() % 1000;
        bool on = (m < 80) || (m >= 160 && m < 240);
        digitalWrite(LED_BUILTIN, on ? LOW : HIGH);

        server.handleClient();

        uint32_t nowMs = millis();
        if (nowMs - lastDiagSampleTime >= 500UL) {
            lastDiagSampleTime = nowMs;
            freeHeapKB = (uint16_t)(ESP.getFreeHeap() / 1024U);
            minHeapKB  = (uint16_t)(ESP.getMinFreeHeap() / 1024U);
        }

        if (pendingWifiExitReboot) {
            delay(150);
            ESP.restart();
        }

        uint32_t sleepNow = millis();
        if (sleepNow - lastActivityTime >= IDLE_SLEEP_TIMEOUT_MS) {
            enterIdleDeepSleep();
        }

        uint32_t loopDurUs = micros() - loopStartUs;
        float instPct = ((float)loopDurUs / 4000.0f) * 100.0f;
        if (instPct > 100.0f) instPct = 100.0f;
        loopCpuEmaPct = 0.05f * instPct + 0.95f * loopCpuEmaPct;
        loopCpuPct = (uint8_t)lroundf(loopCpuEmaPct);
        delay(2);
    }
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

void usb_out_xfer_cb(usb_transfer_t *transfer) {
    outXferBusy = false;
}

static void tryReleaseAndCloseUsbDev() {
    if (!dev_hdl) {
        pendingDevClose = false;
        return;
    }
    // Halt and flush endpoints so any in-flight transfer finishes before interface release
    usb_host_endpoint_halt(dev_hdl, ep_in_addr);
    usb_host_endpoint_flush(dev_hdl, ep_in_addr);
    usb_host_endpoint_halt(dev_hdl, ep_out_addr);
    usb_host_endpoint_flush(dev_hdl, ep_out_addr);

    esp_err_t relErr = usb_host_interface_release(client_hdl, dev_hdl, 3);
    if (relErr != ESP_OK && relErr != ESP_ERR_NOT_FOUND) {
        pendingDevClose = true;
        return;
    }
    esp_err_t clsErr = usb_host_device_close(client_hdl, dev_hdl);
    if (clsErr == ESP_OK || clsErr == ESP_ERR_NOT_FOUND) {
        dev_hdl = NULL;
        pendingDevClose = false;
    } else {
        pendingDevClose = true;
    }
}

void client_event_cb(const usb_host_client_event_msg_t *event_msg, void *arg) {
    if (event_msg->event == USB_HOST_CLIENT_EVENT_NEW_DEV) {
        usbDiagState = 2;
        if (dev_hdl) tryReleaseAndCloseUsbDev();
        usb_device_handle_t new_hdl = NULL;
        if (usb_host_device_open(client_hdl, event_msg->new_dev.address, &new_hdl) == ESP_OK && new_hdl) {
            const usb_device_desc_t *dev_desc = NULL;
            bool claimed = false;
            if (usb_host_get_device_descriptor(new_hdl, &dev_desc) == ESP_OK && dev_desc &&
                dev_desc->idVendor == SONY_VID &&
                (dev_desc->idProduct == DUALSENSE_PID || dev_desc->idProduct == DUALSENSE_EDGE_PID)) {
                if (usb_host_interface_claim(client_hdl, new_hdl, 3, 0) == ESP_OK) {
                    claimed = true;
                    dev_hdl = new_hdl;
                    pendingDevClose = false;
                    usbDiagState = 3;
                    controllerConnected = true;
                    everConnected = true;
                    triggerConfigured = false;
                    lastBattLedZone = 0xFF;
                    lowBattRumbleOn = false;
                    rampActive = false;
                    isArmed = false;
                    markActivity();
                    in_xfer->device_handle = dev_hdl;
                    in_xfer->bEndpointAddress = ep_in_addr;
                    in_xfer->num_bytes = 64;
                    usb_host_transfer_submit(in_xfer);
                }
            }
            if (!claimed) {
                usb_host_device_close(client_hdl, new_hdl);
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
        dsBattValid = false;
        dsBattPct = 0;
        dsBattState = 0;
        outXferBusy = false;
        outXferPending = false;
        dsHidState.rumbleLeft = 0;
        dsHidState.rumbleRight = 0;
        usbDiagState = 1;
        tryReleaseAndCloseUsbDev();
    }
}

// ============================================================================
// IDLE DEEP SLEEP (PRE-OPTION 3)
// ============================================================================
void enterIdleDeepSleep() {
    stopBle();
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

    // Clean-Heap Reboot-to-OTA Flow (before starting USB-Host or NimBLE)
    if (netCfg.otaPending == 1) {
        netCfg.otaPending = 0;
        saveNetConfig(); // Clear immediately to prevent boot loops
        runGithubPullOta();
    }

    // Dedicated Test Wi-Fi / Refresh Network Flow (no GitHub OTA)
    prefs.begin("dstx", true);
    uint8_t wifiTestPending = prefs.getUChar("wtest", 0);
    uint8_t localOtaPending = prefs.getUChar("lota", 0);
    prefs.end();
    if (wifiTestPending == 1) {
        prefs.begin("dstx", false);
        prefs.putUChar("wtest", 0); // Clear immediately to prevent boot loops
        prefs.end();
        runWifiTestAndCache();
    }

    // Clean-Heap Local Wi-Fi OTA Server Flow (before starting USB-Host or NimBLE)
    if (localOtaPending == 1) {
        prefs.begin("dstx", false);
        prefs.putUChar("lota", 0); // Clear immediately to prevent boot loops
        prefs.end();
        startTuningWifi(); // Stays in Local Wi-Fi OTA loop until upload or Exit/Reboot
    }

    rcChannels[0] = CRSF_CHANNEL_MID;
    rcChannels[1] = CRSF_CHANNEL_MID;
    rcChannels[2] = CRSF_CHANNEL_MIN;
    rcChannels[3] = CRSF_CHANNEL_MID;
    for (int i = 4; i < 16; i++) rcChannels[i] = CRSF_CHANNEL_MIN;

    crsfSerial.begin(CRSF_BAUD, SERIAL_8N1, CRSF_RX_PIN, CRSF_TX_PIN);

    // Enable verbose USB Host logging and capture recent USB lines into ring buffer
    origLogVprintf = esp_log_set_vprintf(usbLogVprintfHook);
    esp_log_level_set("USBH",     ESP_LOG_VERBOSE);
    esp_log_level_set("HUB",      ESP_LOG_VERBOSE);
    esp_log_level_set("ENUM",     ESP_LOG_VERBOSE);
    esp_log_level_set("HCD",      ESP_LOG_VERBOSE);
    esp_log_level_set("USB_HOST", ESP_LOG_VERBOSE);
    esp_log_level_set("USB_PHY",  ESP_LOG_VERBOSE);
    esp_log_level_set("EXT_HUB",  ESP_LOG_VERBOSE);
    esp_log_level_set("EXT_PORT", ESP_LOG_VERBOSE);

    const usb_host_config_t host_config = {
        .skip_phy_setup = false,
        .intr_flags = ESP_INTR_FLAG_LEVEL1,
    };
    esp_err_t instErr = usb_host_install(&host_config);
    if (instErr == ESP_OK) usbDiagState = 1;

    const usb_host_client_config_t client_config = {
        .is_synchronous = false,
        .max_num_event_msg = 5,
        .async = { .client_event_callback = client_event_cb, .callback_arg = NULL }
    };
    esp_err_t regErr = usb_host_client_register(&client_config, &client_hdl);

    char initLine[64];
    snprintf(initLine, sizeof(initLine), "USB_INIT: inst=0x%x reg=0x%x\n", (unsigned)instErr, (unsigned)regErr);
    usbLogAppendStr(initLine);

    usb_host_transfer_alloc(64, 0, &in_xfer);
    in_xfer->callback = usb_in_xfer_cb;
    usb_host_transfer_alloc(64, 0, &out_xfer);
    out_xfer->callback = usb_out_xfer_cb;

    // Start NimBLE Peripheral (primary tuner & telemetry)
    startBle();

    // Mark OTA app valid once USB-Host and NimBLE initialize cleanly (rollback protection)
    esp_ota_mark_app_valid_cancel_rollback();
}

void loop() {
    uint32_t loopStartUs = micros();

    // 0. Yellow User LED Diagnostic State
    if (wifiActive) {
        // Double-blink pattern while Local Wi-Fi OTA Mode is ON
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
    if (pendingDevClose && !controllerConnected) {
        tryReleaseAndCloseUsbDev();
    }
    pollCrsfTelemetry();

    // 1b. Periodic Dongle Battery ADC Sampling (4Hz EMA), Heap Diagnostics (2Hz), & USB-OTG Regs (5Hz)
    uint32_t nowMs = millis();
    if (cfg.battEnabled && (nowMs - lastBattSampleTime >= 250UL)) {
        lastBattSampleTime = nowMs;
        sampleBatteryVoltage();
    }
    if (nowMs - lastDiagSampleTime >= 500UL) {
        lastDiagSampleTime = nowMs;
        freeHeapKB = (uint16_t)(ESP.getFreeHeap() / 1024U);
        minHeapKB  = (uint16_t)(ESP.getMinFreeHeap() / 1024U);
    }
    if (nowMs - lastUsbRegSampleTime >= 200UL) {
        lastUsbRegSampleTime = nowMs;
        usbRtcConfReg  = REG_READ(RTC_CNTL_USB_CONF_REG);
        usbWrapConfReg = REG_READ(USB_WRAP_OTG_CONF_REG);
        usbHprtReg     = (usbDiagState >= 1) ? REG_READ(ESP32S3_USB_HPRT_REG) : 0;
        if (usbDiagState >= 1) {
            usb_host_lib_info_t info;
            if (usb_host_lib_info(&info) == ESP_OK) {
                usbNumDevices = (uint8_t)constrain(info.num_devices, 0, 255);
                usbNumClients = (uint8_t)constrain(info.num_clients, 0, 255);
            }
        }
    }

    // 2. Handle Deferred BLE / NVS / Local Wi-Fi OTA / Reboot Actions
    if (pendingNvsSave) {
        pendingNvsSave = false;
        saveConfig();
    }
    if (pendingTriggerApply) {
        pendingTriggerApply = false;
        if (controllerConnected) sendAdaptiveTriggerConfig();
    }
    if (pendingFactoryReset) {
        pendingFactoryReset = false;
        loadDefaults();
        loadTriggerExtDefaults();
        loadNetDefaults();
        saveConfig();
        delay(150);
        ESP.restart();
    }
    if (pendingWifiTest && !isArmed) {
        pendingWifiTest = false;
        prefs.begin("dstx", false);
        prefs.putUChar("wtest", 1);
        prefs.end();
        pendingRestart = true;
        restartScheduleTime = millis() + 150UL;
    }
    if (pendingWifiStart && !isArmed) {
        pendingWifiStart = false;
        prefs.begin("dstx", false);
        prefs.putUChar("lota", 1);
        prefs.end();
        pendingRestart = true;
        restartScheduleTime = millis() + 150UL;
    }
    if (pendingRestart && (int32_t)(nowMs - restartScheduleTime) >= 0) {
        pendingRestart = false;
        ESP.restart();
    }
    if (pendingWifiExitReboot) {
        pendingWifiExitReboot = false;
        delay(150);
        ESP.restart();
    }

    // 3. Handle Arm/Disarm BLE Radio Coexistence
    if (isArmed != prevArmedState) {
        prevArmedState = isArmed;
        if (isArmed) {
            if (netCfg.bleInFlight == 0) {
                stopBle();
            } else if (bleActive) {
                NimBLEDevice::setPower(-6);
            }
        } else if (!wifiActive) {
            if (netCfg.bleInFlight == 0 && !bleActive) {
                startBle();
            } else if (bleActive) {
                NimBLEDevice::setPower(3);
            }
        }
    }

    // 4. Configure Adaptive Triggers once DualSense packets start arriving
    if (controllerConnected && !triggerConfigured && (nowMs - lastInputPacketTime < 100)) {
        sendAdaptiveTriggerConfig();
        triggerConfigured = true;
    }

    // 4b. Rate-Limited Drone Battery Feedback (Lightbar + Low-Cell Rumble)
    updateDroneBatteryFeedback();

    // 4c. Flush Deferred DualSense HID Output Report once out_xfer completes
    if (!outXferBusy && outXferPending && controllerConnected) {
        outXferPending = false;
        sendDualSenseHidReport();
    }

    // 4d. NimBLE 10 Hz Packed Telemetry Notify
    if (bleActive && bleConnected && bleSubscribed && (nowMs - lastBleNotifyTime >= 100UL)) {
        lastBleNotifyTime = nowMs;
        sendBleTelemetry(nowMs);
    }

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
    uint32_t sleepNow = millis();
    if (!controllerConnected && !rampActive && !bleConnected && (sleepNow - lastActivityTime >= IDLE_SLEEP_TIMEOUT_MS)) {
        enterIdleDeepSleep();
    }

    // 6. Transmit CRSF RC Packet to ELRS Module at 250Hz (Every 4ms)
    uint32_t now = micros();
    if (now - lastCrsfTime >= 4000) {
        lastCrsfTime = now;
        sendCrsfChannels();
    }

    // 7. Measure Active Loop Execution Time (% of 4000 us 250Hz frame budget, EMA-smoothed)
    uint32_t loopDurUs = micros() - loopStartUs;
    float instPct = ((float)loopDurUs / 4000.0f) * 100.0f;
    if (instPct > 100.0f) instPct = 100.0f;
    loopCpuEmaPct = 0.05f * instPct + 0.95f * loopCpuEmaPct;
    loopCpuPct = (uint8_t)lroundf(loopCpuEmaPct);
}