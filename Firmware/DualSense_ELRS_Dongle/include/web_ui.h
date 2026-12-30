#pragma once
#include <Arduino.h>

const char WEB_UI_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>DualSense ELRS TX Tuner</title>
<style>
:root{--bg:#0f172a;--card:#1e293b;--border:#334155;--text:#f1f5f9;--muted:#94a3b8;--accent:#38bdf8;--green:#22c55e;--red:#ef4444;--amber:#f59e0b}
*{box-sizing:border-box;font-family:-apple-system,BlinkMacSystemFont,"Segoe UI",Roboto,sans-serif}
body{margin:0;background:var(--bg);color:var(--text);font-size:14px}
header{background:#0b1120;border-bottom:1px solid var(--border);padding:10px 16px;position:sticky;top:0;z-index:20}
.top-row{display:flex;flex-wrap:wrap;align-items:center;justify-content:space-between;gap:10px;margin-bottom:8px}
.brand{font-weight:700;font-size:16px;letter-spacing:.4px;display:flex;align-items:center;gap:8px}
.pill{padding:3px 9px;border-radius:999px;font-size:11px;font-weight:600;background:#334155;color:#e2e8f0}
.pill.ok{background:#14532d;color:#86efac}.pill.warn{background:#78350f;color:#fde68a}.pill.bad{background:#7f1d1d;color:#fca5a5}
.batt-wrap{display:inline-flex;align-items:center;gap:0;vertical-align:middle}
.batt-body{position:relative;min-width:96px;height:22px;border:1.5px solid #64748b;border-radius:5px;background:#0f172a;overflow:hidden;display:flex;align-items:center;justify-content:center;padding:0 6px}
.batt-nub{width:3px;height:10px;background:#64748b;border-radius:0 2px 2px 0;margin-left:1px}
.batt-fill{position:absolute;left:0;top:0;bottom:0;width:0%;transition:width .25s ease,background-color .25s ease;opacity:.85}
.batt-txt{position:relative;z-index:1;font-size:11px;font-weight:700;font-family:monospace;color:#f8fafc;text-shadow:0 1px 2px rgba(0,0,0,.85);white-space:nowrap}
.batt-wrap.ok .batt-fill{background:var(--green)}.batt-wrap.ok .batt-body{border-color:#22c55e}.batt-wrap.ok .batt-nub{background:#22c55e}
.batt-wrap.warn .batt-fill{background:var(--amber)}.batt-wrap.warn .batt-body{border-color:#f59e0b}.batt-wrap.warn .batt-nub{background:#f59e0b}
.batt-wrap.bad .batt-fill{background:var(--red)}.batt-wrap.bad .batt-body{border-color:#ef4444}.batt-wrap.bad .batt-nub{background:#ef4444}
.batt-wrap.na .batt-fill{background:#475569;width:0%}.batt-wrap.na .batt-body{border-color:#475569}.batt-wrap.na .batt-nub{background:#475569}.batt-wrap.na .batt-txt{color:#94a3b8}
.ch-strip{display:grid;grid-template-columns:repeat(auto-fit,minmax(88px,1fr));gap:6px}
.ch-box{background:var(--card);border:1px solid var(--border);border-radius:6px;padding:4px 6px}
.ch-lbl{display:flex;justify-content:space-between;font-size:11px;color:var(--muted);margin-bottom:3px}
.ch-bar{height:5px;background:#0f172a;border-radius:3px;overflow:hidden}
.ch-fill{height:100%;background:var(--accent);width:50%;transition:width 60ms linear}
nav{display:flex;gap:6px;padding:10px 16px 0;border-bottom:1px solid var(--border);background:#0b1120}
nav button{background:none;border:none;color:var(--muted);padding:10px 14px;cursor:pointer;font-weight:600;border-bottom:2px solid transparent}
nav button.active{color:var(--accent);border-bottom-color:var(--accent)}
main{max-width:1100px;margin:0 auto;padding:16px}
.tab{display:none}.tab.active{display:block}
.grid{display:grid;gap:16px}
.g2{grid-template-columns:repeat(auto-fit,minmax(320px,1fr))}
.card{background:var(--card);border:1px solid var(--border);border-radius:10px;padding:14px}
.card h3{margin:0 0 12px;font-size:15px;color:#e2e8f0;display:flex;justify-content:space-between;align-items:center}
.btn{background:var(--accent);color:#0f172a;border:none;border-radius:6px;padding:8px 14px;font-weight:600;cursor:pointer;font-size:13px}
.btn:hover{filter:brightness(1.1)}
.btn.sec{background:#334155;color:var(--text)}
.btn.ok{background:var(--green);color:#052e16}
.btn.danger{background:var(--red);color:#fff}
.btn.rec{background:#f59e0b;color:#451a03;animation:pulse 1s infinite}
@keyframes pulse{0%,100%{opacity:1}50%{opacity:.55}}
.row{display:flex;align-items:center;justify-content:space-between;gap:10px;margin-bottom:10px;flex-wrap:wrap}
label{color:var(--muted);font-size:13px}
input[type=text],input[type=password],input[type=number],select{background:#0f172a;color:var(--text);border:1px solid var(--border);border-radius:6px;padding:6px 9px;font-size:13px}
input[type=range]{accent-color:var(--accent);cursor:pointer}
.bind-row{display:grid;grid-template-columns:130px 1fr auto;gap:8px;align-items:center;padding:6px 0;border-bottom:1px solid #283548}
.bind-row:last-child{border-bottom:none}
.bind-name{font-weight:600;font-size:13px}
.bind-val{font-family:monospace;font-size:12px;color:var(--accent)}
.zones{display:grid;grid-template-columns:repeat(10,1fr);gap:4px;align-items:end;height:140px;padding:6px 0}
.zcol{display:flex;flex-direction:column;align-items:center;height:100%;justify-content:flex-end;gap:3px}
.zcol input[type=range]{writing-mode:vertical-lr;direction:rtl;height:88px;width:20px}
.zcol span{font-size:10px;color:var(--muted);text-align:center;line-height:1.1}
canvas{width:100%;height:210px;background:#0b1120;border:1px solid var(--border);border-radius:8px;display:block}
#trigCanvas{height:195px;cursor:pointer;touch-action:none}
.rpm-row{display:flex;gap:10px;align-items:center;flex-wrap:wrap;margin:8px 0;padding:8px 10px;background:#0f172a;border:1px solid var(--border);border-radius:6px}
.rpm-row input[type=number]{width:82px;padding:4px 7px}
.wpn-box{padding:8px 10px;background:#0f172a;border:1px solid var(--border);border-radius:6px;margin:8px 0}
.svg-wrap{background:#0b1120;border:1px solid var(--border);border-radius:8px;padding:8px}
svg{width:100%;height:auto;display:block}
.warn-box{background:#451a03;border:1px solid var(--amber);color:#fde68a;padding:8px 10px;border-radius:6px;font-size:12px;margin-bottom:10px;display:none}
.toast{position:fixed;bottom:16px;right:16px;background:#0b1120;border:1px solid var(--accent);color:var(--text);padding:10px 14px;border-radius:8px;font-weight:600;display:none;z-index:50}
.prog{width:100%;height:10px;background:#0f172a;border-radius:5px;overflow:hidden;margin-top:8px;display:none}
.prog-bar{height:100%;background:var(--green);width:0%;transition:width .15s}
</style>
</head>
<body>
<header>
  <div class="top-row">
    <div class="brand">DualSense ELRS TX <span id="stConn" class="pill bad">No Controller</span> <span class="pill warn">TUNING · DISARMED</span> <span id="stBatt" class="batt-wrap na" style="display:none"><span class="batt-body"><span id="stBattFill" class="batt-fill"></span><span id="stBattTxt" class="batt-txt">USB / N/A</span></span><span class="batt-nub"></span></span></div>
    <div style="display:flex;gap:8px;align-items:center">
      <span id="stBtns" class="pill" style="font-family:monospace">Buttons: None</span>
      <button class="btn danger" onclick="exitTuning()">Exit &amp; Wi-Fi OFF</button>
    </div>
  </div>
  <div class="ch-strip" id="chStrip"></div>
</header>

<nav>
  <button class="active" onclick="openTab('tKeys',this)">Keybinds</button>
  <button onclick="openTab('tCurves',this)">Curves &amp; Triggers</button>
  <button onclick="openTab('tSettings',this)">Settings &amp; OTA</button>
</nav>

<main>
  <!-- TAB 1: KEYBINDS -->
  <section id="tKeys" class="tab active">
    <div class="grid g2">
      <div class="card">
        <h3>Live Controller Map</h3>
        <div class="svg-wrap">
          <svg viewBox="0 0 640 380" xmlns="http://www.w3.org/2000/svg">
            <!-- Shoulders -->
            <rect x="195" y="18" width="70" height="24" rx="8" fill="#334155" stroke="#64748b"/>
            <rect x="195" y="48" width="70" height="20" rx="6" fill="#475569" stroke="#64748b"/>
            <rect x="375" y="18" width="70" height="24" rx="8" fill="#334155" stroke="#64748b"/>
            <rect x="375" y="48" width="70" height="20" rx="6" fill="#475569" stroke="#64748b"/>
            <text x="230" y="34" fill="#cbd5e1" font-size="11" text-anchor="middle">L2</text>
            <text x="230" y="62" fill="#cbd5e1" font-size="11" text-anchor="middle">L1</text>
            <text x="410" y="34" fill="#cbd5e1" font-size="11" text-anchor="middle">R2</text>
            <text x="410" y="62" fill="#cbd5e1" font-size="11" text-anchor="middle">R1</text>
            <!-- Body -->
            <path d="M185,105 C160,105 140,145 128,225 C120,275 135,315 162,318 C186,320 202,280 220,255 L420,255 C438,280 454,320 478,318 C505,315 520,275 512,225 C500,145 480,105 455,105 Z" fill="#1e293b" stroke="#94a3b8" stroke-width="2"/>
            <!-- Touchpad -->
            <rect x="260" y="112" width="120" height="58" rx="8" fill="#0f172a" stroke="#38bdf8" stroke-width="1.5"/>
            <!-- Create / Options -->
            <rect x="238" y="122" width="10" height="20" rx="4" fill="#64748b"/>
            <rect x="392" y="122" width="10" height="20" rx="4" fill="#64748b"/>
            <!-- D-Pad -->
            <g fill="#475569" stroke="#94a3b8">
              <rect x="196" y="148" width="18" height="20" rx="3"/>
              <rect x="196" y="186" width="18" height="20" rx="3"/>
              <rect x="176" y="168" width="20" height="18" rx="3"/>
              <rect x="214" y="168" width="20" height="18" rx="3"/>
            </g>
            <!-- Face Buttons -->
            <g fill="#0f172a" stroke="#94a3b8" stroke-width="1.5">
              <circle cx="435" cy="154" r="11"/><circle cx="457" cy="176" r="11"/>
              <circle cx="435" cy="198" r="11"/><circle cx="413" cy="176" r="11"/>
            </g>
            <text x="435" y="158" fill="#e2e8f0" font-size="10" text-anchor="middle">&#9651;</text>
            <text x="457" y="180" fill="#e2e8f0" font-size="10" text-anchor="middle">&#9675;</text>
            <text x="435" y="202" fill="#e2e8f0" font-size="10" text-anchor="middle">&#10005;</text>
            <text x="413" y="180" fill="#e2e8f0" font-size="10" text-anchor="middle">&#9633;</text>
            <!-- Sticks -->
            <circle cx="262" cy="218" r="22" fill="#0f172a" stroke="#64748b" stroke-width="2"/>
            <circle cx="378" cy="218" r="22" fill="#0f172a" stroke="#64748b" stroke-width="2"/>
            <text x="262" y="222" fill="#94a3b8" font-size="10" text-anchor="middle">YAW</text>
            <text x="378" y="222" fill="#94a3b8" font-size="10" text-anchor="middle">R/P</text>
            <!-- Dynamic Labels Left -->
            <g font-size="11" fill="#f1f5f9">
              <text x="10" y="34" fill="#94a3b8">L2: <tspan id="svg_L2" fill="#38bdf8">Safety Spring</tspan></text>
              <text x="10" y="62">L1: <tspan id="svg_L1" fill="#38bdf8">-</tspan></text>
              <text x="10" y="125">Create: <tspan id="svg_CREATE" fill="#38bdf8">-</tspan></text>
              <text x="10" y="156">D-Up: <tspan id="svg_UP" fill="#38bdf8">-</tspan></text>
              <text x="10" y="180">D-Left: <tspan id="svg_LEFT" fill="#38bdf8">-</tspan></text>
              <text x="10" y="204">D-Down: <tspan id="svg_DOWN" fill="#38bdf8">-</tspan></text>
              <text x="10" y="228">D-Right: <tspan id="svg_RIGHT" fill="#38bdf8">-</tspan></text>
              <text x="10" y="348" fill="#94a3b8">L-Stick X: <tspan fill="#e2e8f0">Yaw</tspan></text>
            </g>
            <!-- Dynamic Labels Right -->
            <g font-size="11" fill="#f1f5f9" text-anchor="end">
              <text x="630" y="34" fill="#94a3b8">R2: <tspan fill="#22c55e">Throttle (Adaptive)</tspan></text>
              <text x="630" y="62">R1: <tspan id="svg_R1" fill="#38bdf8">-</tspan></text>
              <text x="630" y="125">Options: <tspan id="svg_OPTIONS" fill="#38bdf8">-</tspan></text>
              <text x="630" y="156">Triangle: <tspan id="svg_TRIANGLE" fill="#38bdf8">-</tspan></text>
              <text x="630" y="180">Circle: <tspan id="svg_CIRCLE" fill="#38bdf8">-</tspan></text>
              <text x="630" y="204">Square: <tspan id="svg_SQUARE" fill="#38bdf8">-</tspan></text>
              <text x="630" y="228">Cross: <tspan id="svg_CROSS" fill="#38bdf8">-</tspan></text>
              <text x="630" y="348" fill="#94a3b8">R-Stick: <tspan fill="#e2e8f0">Roll &amp; Pitch</tspan></text>
            </g>
          </svg>
        </div>
        <p style="color:var(--muted);font-size:12px;margin:8px 0 0">Click <b>Record</b> next to any action, then press a button or 2-button chord on your DualSense and release to assign.</p>
      </div>

      <div class="card">
        <h3>Action Assignments <button class="btn ok" onclick="saveKeybinds()">Save Keybinds</button></h3>
        <div id="bindWarn" class="warn-box"></div>
        <div id="bindList"></div>
      </div>
    </div>
  </section>

  <!-- TAB 2: CURVES & TRIGGERS -->
  <section id="tCurves" class="tab">
    <div class="card" style="margin-bottom:16px">
      <div class="row" style="margin:0">
        <div style="display:flex;align-items:center;gap:10px">
          <b>Active Profile:</b>
          <select id="profSel" onchange="switchProfile(this.value)">
            <option value="0">Profile 1: 3S Indoor</option>
            <option value="1">Profile 2: 4S Freestyle</option>
            <option value="2">Profile 3: Custom</option>
          </select>
        </div>
        <div style="display:flex;gap:8px">
          <button class="btn" onclick="applyProfile(false)">Apply Live</button>
          <button class="btn ok" onclick="applyProfile(true)">Save to Flash</button>
        </div>
      </div>
    </div>

    <div class="grid g2">
      <div class="card">
        <h3>Throttle &amp; Stick Curves</h3>
        <canvas id="curveCanvas" width="460" height="210"></canvas>
        <div style="margin-top:12px">
          <div class="row"><label>R2 Idle Deadband: <b id="vR2Db">10</b></label><input id="sR2Db" type="range" min="0" max="40" value="10" oninput="onCurveUI()"></div>
          <div class="row"><label>Throttle Expo: <b id="vTExpo">0.50</b></label><input id="sTExpo" type="range" min="0" max="90" value="50" oninput="onCurveUI()"></div>
          <div class="row"><label>Throttle Cap: <b id="vTCap">100%</b></label><input id="sTCap" type="range" min="50" max="100" value="100" oninput="onCurveUI()"></div>
          <div class="row"><label>Stick Deadband: <b id="vSDb">4</b></label><input id="sSDb" type="range" min="0" max="20" value="4" oninput="onCurveUI()"></div>
          <div class="row"><label>Stick Expo: <b id="vSExpo">0.00</b></label><input id="sSExpo" type="range" min="0" max="80" value="0" oninput="onCurveUI()"></div>
        </div>
      </div>

      <div class="card">
        <h3>Adaptive Trigger Studio</h3>
        <div class="row">
          <label>R2 Trigger Mode:</label>
          <select id="sR2Mode" onchange="onTrigUI()">
            <option value="1">Weapon (Hard Detent)</option>
            <option value="2">Multi-Zone (Curve)</option>
            <option value="0">Off</option>
          </select>
        </div>

        <canvas id="trigCanvas" width="460" height="195"></canvas>
        <div id="trigHint" style="color:var(--muted);font-size:11px;margin:4px 0 8px">Drag points on the graph to adjust resistance across motor RPM.</div>

        <div class="rpm-row">
          <label>Idle RPM: <input id="sRpmIdle" type="number" min="0" max="20000" step="100" value="3000" oninput="onTrigUI()"></label>
          <label>Max Loaded RPM: <input id="sRpmMax" type="number" min="5000" max="80000" step="500" value="30000" oninput="onTrigUI()"></label>
          <button class="btn sec" style="padding:4px 8px;font-size:11px" onclick="setRpmPreset(3000,30000)">3S (30k)</button>
          <button class="btn sec" style="padding:4px 8px;font-size:11px" onclick="setRpmPreset(3000,42000)">4S (42k)</button>
        </div>

        <!-- Weapon Mode Controls -->
        <div id="wpnCtrl" class="wpn-box" style="display:none">
          <div class="row" style="margin-bottom:6px"><label>Detent Start: <b id="vWpnStart">2</b></label><input id="sWpnStart" type="range" min="0" max="8" value="2" oninput="onWpnUI('start')"></div>
          <div class="row" style="margin-bottom:6px"><label>Detent End: <b id="vWpnEnd">3</b></label><input id="sWpnEnd" type="range" min="1" max="9" value="3" oninput="onWpnUI('end')"></div>
          <div class="row" style="margin-bottom:0"><label>Strength (1-7): <b id="vWpnStr">7</b></label><input id="sWpnStr" type="range" min="1" max="7" value="7" oninput="onWpnUI('str')"></div>
        </div>

        <!-- Multi-Zone Mode Controls -->
        <div id="mzCtrl">
          <div class="row">
            <label>R2 Quick Preset:</label>
            <div style="display:flex;gap:6px;flex-wrap:wrap">
              <button class="btn sec" onclick="setZ([0,1,1,2,3,4,5,6,7,8])">Progressive</button>
              <button class="btn sec" onclick="setZ([0,1,1,1,2,2,3,3,4,5])">Light</button>
              <button class="btn sec" onclick="setZ([0,0,7,7,2,3,4,5,6,7])">Hover Shelf</button>
              <button class="btn sec" onclick="setZ([0,0,0,0,0,0,0,0,0,0])">Off</button>
            </div>
          </div>
          <div class="zones" id="zoneBox"></div>
        </div>

        <div class="row" style="margin-top:10px">
          <label>L2 Safety Trigger Mode:</label>
          <select id="sL2Mode">
            <option value="0">Off (Free)</option>
            <option value="1">Light Resistance</option>
            <option value="2">Medium Resistance</option>
            <option value="3">Stiff Safety Spring</option>
          </select>
        </div>
        <p style="color:var(--muted);font-size:12px;margin:4px 0 0">Click <b>Apply Live</b> to feel the new R2/L2 resistance immediately in your hand.</p>
      </div>
    </div>
  </section>

  <!-- TAB 3: SETTINGS & OTA -->
  <section id="tSettings" class="tab">
    <div class="grid g2">
      <div class="card">
        <h3>Wi-Fi Settings (ExpressLRS-Style)</h3>
        <p style="color:var(--muted);font-size:12px;margin-top:0">When Tuning Mode starts, the XIAO tries Home Wi-Fi for 10s (<code>http://dualsense-tx.local</code>), then falls back to Temp AP (<code>192.168.4.1</code>).</p>
        <div class="row"><label>Home SSID</label><input id="wHomeSsid" type="text" placeholder="Optional"></div>
        <div class="row"><label>Home Password</label><input id="wHomePass" type="password" placeholder="Optional"></div>
        <div class="row"><label>Temp AP SSID</label><input id="wApSsid" type="text"></div>
        <div class="row"><label>Temp AP Password (8+ chars or blank)</label><input id="wApPass" type="text"></div>
        <button class="btn ok" onclick="saveWifi()">Save Wi-Fi Settings</button>
      </div>

      <div class="card">
        <h3>1S Battery Monitor (D0 / GPIO1)</h3>
        <div class="row"><label>Enable Battery Readout</label><input id="bEn" type="checkbox"></div>
        <div class="row"><label>Divider Ratio (e.g. 2.00 for equal R)</label><input id="bMult" type="number" step="0.01" min="1" max="5" value="2.00" style="width:90px"></div>
        <div class="row"><label>Live Reading:</label><b id="bLive">Disabled</b></div>
        <button class="btn ok" onclick="saveBatt()">Save Battery Settings</button>
      </div>

      <div class="card">
        <h3>Web OTA Firmware Update</h3>
        <p style="color:var(--muted);font-size:12px;margin-top:0">Upload <code>.pio/build/seeed_xiao_esp32s3/firmware.bin</code> without opening the box.</p>
        <input type="file" id="otaFile" accept=".bin" style="margin-bottom:10px;width:100%">
        <button class="btn" onclick="uploadOta()">Upload &amp; Flash Firmware</button>
        <div class="prog" id="otaProg"><div class="prog-bar" id="otaBar"></div></div>
        <div id="otaMsg" style="font-size:12px;margin-top:6px;color:var(--muted)"></div>
      </div>

      <div class="card">
        <h3>Backup, Restore &amp; Reset</h3>
        <div style="display:flex;gap:8px;flex-wrap:wrap">
          <button class="btn sec" onclick="exportCfg()">Export JSON</button>
          <button class="btn sec" onclick="document.getElementById('impFile').click()">Import JSON</button>
          <input type="file" id="impFile" accept=".json" style="display:none" onchange="importCfg(this)">
          <button class="btn danger" onclick="factoryReset()">Factory Reset</button>
        </div>
      </div>
    </div>
  </section>
</main>
<div class="toast" id="toast"></div>

<script>
const BTNS=['UP','RIGHT','DOWN','LEFT','SQUARE','CROSS','CIRCLE','TRIANGLE','L1','R1','CREATE','OPTIONS','L3','R3','PS','TOUCHPAD'];
const ACTIONS=[
  {k:'arm',n:'Arm / Toggle'},
  {k:'disarm',n:'Instant Disarm 1'},
  {k:'disarm2',n:'Instant Disarm 2'},
  {k:'angle',n:'Angle Mode'},
  {k:'horizon',n:'Horizon Mode'},
  {k:'acro',n:'Acro Mode'},
  {k:'beeper',n:'Beeper (Hold)'},
  {k:'turtle',n:'Turtle Mode (Hold)'},
  {k:'roll',n:'Right Roll Macro'},
  {k:'flip',n:'Backflip Macro'},
  {k:'wifi',n:'Tuning Mode (2s)'}
];
const PRESET_BINDS=[
  {v:0,l:'Unbound'},{v:1<<0,l:'UP'},{v:1<<1,l:'RIGHT'},{v:1<<2,l:'DOWN'},{v:1<<3,l:'LEFT'},
  {v:1<<4,l:'SQUARE'},{v:1<<5,l:'CROSS'},{v:1<<6,l:'CIRCLE'},{v:1<<7,l:'TRIANGLE'},
  {v:1<<8,l:'L1'},{v:1<<9,l:'R1'},{v:1<<10,l:'CREATE'},{v:1<<11,l:'OPTIONS'},
  {v:(1<<8)|(1<<11),l:'L1 + OPTIONS'},{v:(1<<1)|(1<<4),l:'RIGHT + SQUARE'},
  {v:(1<<1)|(1<<5),l:'RIGHT + CROSS'},{v:(1<<10)|(1<<11),l:'CREATE + OPTIONS'}
];

let cfg=null, live={ch:[1500,1500,988,1500,988,988,988,988],r2:0,rx:128,mask:0,conn:0,batt:0};
let recKey=null, recPeak=0;
let trigDrag=null;

const BATT_LUT=[[4.20,100],[4.10,90],[4.00,80],[3.92,70],[3.85,60],[3.80,50],[3.75,40],[3.70,30],[3.65,20],[3.55,10],[3.40,5],[3.25,0]];
function calcBattPct(v){
  if(v>=BATT_LUT[0][0])return 100;
  if(v<=BATT_LUT[BATT_LUT.length-1][0])return 0;
  for(let i=0;i<BATT_LUT.length-1;i++){
    const [vH,pH]=BATT_LUT[i],[vL,pL]=BATT_LUT[i+1];
    if(v<=vH && v>=vL)return Math.round(pL+(v-vL)/(vH-vL)*(pH-pL));
  }
  return 0;
}

function zoneRpm(i,p){
  const idle=(p.rpmIdle!==undefined)?p.rpmIdle:3000;
  const max=(p.rpmMax!==undefined)?p.rpmMax:30000;
  return Math.round(idle+(i/9)*(max-idle));
}
function fmtRpmShort(rpm){return rpm>=1000?(rpm/1000).toFixed(rpm%1000===0?0:1)+'k':String(rpm);}
function fmtRpmLabel(i,p){
  const rpm=zoneRpm(i,p);
  return i===0?(rpm.toLocaleString()+' RPM (idle)'):(rpm.toLocaleString()+' RPM');
}

function toast(m){const t=document.getElementById('toast');t.textContent=m;t.style.display='block';setTimeout(()=>t.style.display='none',2200);}
function openTab(id,btn){document.querySelectorAll('.tab').forEach(e=>e.classList.remove('active'));document.querySelectorAll('nav button').forEach(e=>e.classList.remove('active'));document.getElementById(id).classList.add('active');btn.classList.add('active');if(id==='tCurves'){drawCurve();drawTriggerGraph();}}
function maskToText(m){if(!m)return 'Unbound';let a=[];for(let i=0;i<16;i++)if(m&(1<<i))a.push(BTNS[i]);return a.join(' + ');}

function initUI(){
  const chNames=['CH1 Roll','CH2 Pitch','CH3 Thr','CH4 Yaw','CH5 Arm','CH6 Mode','CH7 Beep','CH8 Turt','R2 Raw'];
  document.getElementById('chStrip').innerHTML=chNames.map((n,i)=>`<div class="ch-box"><div class="ch-lbl"><span>${n}</span><b id="cv${i}">-</b></div><div class="ch-bar"><div class="ch-fill" id="cf${i}"></div></div></div>`).join('');
  document.getElementById('zoneBox').innerHTML=Array.from({length:10},(_,i)=>`<div class="zcol"><span id="zv${i}">0</span><input id="zr${i}" type="range" min="0" max="8" value="0" oninput="onZoneSlider(${i},this.value)"><span id="zl${i}">-</span></div>`).join('');
  initTrigCanvasEvents();
}

function renderBinds(){
  const bl=document.getElementById('bindList');
  bl.innerHTML=ACTIONS.map(a=>{
    const val=cfg.binds[a.k]||0;
    let opts=PRESET_BINDS.map(p=>`<option value="${p.v}" ${p.v===val?'selected':''}>${p.l}</option>`).join('');
    if(!PRESET_BINDS.some(p=>p.v===val)) opts+=`<option value="${val}" selected>${maskToText(val)}</option>`;
    return `<div class="bind-row"><div class="bind-name">${a.n}</div><select onchange="setBind('${a.k}',parseInt(this.value))">${opts}</select><button class="btn sec ${recKey===a.k?'rec':''}" onclick="startRec('${a.k}')">${recKey===a.k?'Press...':'Record'}</button></div>`;
  }).join('');
  updateSvg();
  checkConflicts();
}

function setBind(k,v){cfg.binds[k]=v;renderBinds();}
function startRec(k){if(recKey===k){recKey=null;recPeak=0;renderBinds();return;}recKey=k;recPeak=0;renderBinds();toast('Press button or combo on DualSense...');}

function updateSvg(){
  const map={};BTNS.forEach(b=>map[b]=[]);
  ACTIONS.forEach(a=>{
    const m=cfg.binds[a.k]||0;if(!m)return;
    for(let i=0;i<16;i++)if(m&(1<<i))map[BTNS[i]].push(a.n.split(' ')[0]);
  });
  BTNS.forEach(b=>{const el=document.getElementById('svg_'+b);if(el)el.textContent=map[b].length?map[b].join(' / '):'Unused';});
  const l2t=['Off','Light','Medium','Safety Spring'][cfg.profiles[cfg.activeProfile].l2Mode]||'-';
  const el2=document.getElementById('svg_L2');if(el2)el2.textContent=l2t;
}

function checkConflicts(){
  const w=document.getElementById('bindWarn');let msgs=[];
  if(!cfg.binds.disarm && !cfg.binds.disarm2) msgs.push('Safety: At least one Instant Disarm button should be bound!');
  const seen={};
  ACTIONS.forEach(a=>{const v=cfg.binds[a.k];if(!v)return;if(seen[v])msgs.push(`Conflict: "${a.n}" and "${seen[v]}" share ${maskToText(v)}.`);else seen[v]=a.n;});
  w.style.display=msgs.length?'block':'none';w.innerHTML=msgs.join('<br>');
}

function ensureProfExt(p){
  if(p.r2Mode===undefined)p.r2Mode=2;
  if(p.wpnStart===undefined)p.wpnStart=2;
  if(p.wpnEnd===undefined)p.wpnEnd=3;
  if(p.wpnStrength===undefined)p.wpnStrength=7;
  if(p.rpmIdle===undefined)p.rpmIdle=3000;
  if(p.rpmMax===undefined)p.rpmMax=30000;
}

function loadProfileToUI(){
  const p=cfg.profiles[cfg.activeProfile];
  ensureProfExt(p);
  document.getElementById('profSel').value=cfg.activeProfile;
  document.getElementById('sR2Db').value=p.r2Db;
  document.getElementById('sTExpo').value=Math.round(p.tExpo*100);
  document.getElementById('sTCap').value=p.tCap;
  document.getElementById('sSDb').value=p.sDb;
  document.getElementById('sSExpo').value=Math.round(p.sExpo*100);
  document.getElementById('sL2Mode').value=p.l2Mode;
  document.getElementById('sR2Mode').value=p.r2Mode;
  document.getElementById('sWpnStart').value=p.wpnStart;
  document.getElementById('sWpnEnd').value=p.wpnEnd;
  document.getElementById('sWpnStr').value=p.wpnStrength;
  document.getElementById('sRpmIdle').value=p.rpmIdle;
  document.getElementById('sRpmMax').value=p.rpmMax;
  for(let i=0;i<10;i++){document.getElementById('zr'+i).value=p.z[i];document.getElementById('zv'+i).textContent=p.z[i];}
  onCurveUI();
  syncTrigControls();
}

function readProfileFromUI(){
  const p=cfg.profiles[cfg.activeProfile];
  ensureProfExt(p);
  p.r2Db=parseInt(document.getElementById('sR2Db').value);
  p.tExpo=parseInt(document.getElementById('sTExpo').value)/100;
  p.tCap=parseInt(document.getElementById('sTCap').value);
  p.sDb=parseInt(document.getElementById('sSDb').value);
  p.sExpo=parseInt(document.getElementById('sSExpo').value)/100;
  p.l2Mode=parseInt(document.getElementById('sL2Mode').value);
  p.r2Mode=parseInt(document.getElementById('sR2Mode').value);
  p.wpnStart=parseInt(document.getElementById('sWpnStart').value);
  p.wpnEnd=parseInt(document.getElementById('sWpnEnd').value);
  if(p.wpnEnd<=p.wpnStart)p.wpnEnd=Math.min(9,p.wpnStart+1);
  p.wpnStrength=parseInt(document.getElementById('sWpnStr').value);
  const ri=parseInt(document.getElementById('sRpmIdle').value);
  const rm=parseInt(document.getElementById('sRpmMax').value);
  p.rpmIdle=isNaN(ri)?3000:Math.max(0,Math.min(20000,ri));
  p.rpmMax=isNaN(rm)?30000:Math.max(p.rpmIdle+1000,Math.min(80000,rm));
  for(let i=0;i<10;i++)p.z[i]=parseInt(document.getElementById('zr'+i).value);
}

function onZoneSlider(i,val){
  const p=cfg.profiles[cfg.activeProfile];
  p.z[i]=parseInt(val);
  document.getElementById('zv'+i).textContent=val;
  drawTriggerGraph();
}

function setRpmPreset(idle,max){
  document.getElementById('sRpmIdle').value=idle;
  document.getElementById('sRpmMax').value=max;
  onTrigUI();
}

function onWpnUI(which){
  let s=parseInt(document.getElementById('sWpnStart').value);
  let e=parseInt(document.getElementById('sWpnEnd').value);
  if(which==='start' && e<=s){e=Math.min(9,s+1);document.getElementById('sWpnEnd').value=e;}
  if(which==='end' && s>=e){s=Math.max(0,e-1);document.getElementById('sWpnStart').value=s;}
  onTrigUI();
}

function syncTrigControls(){
  const p=cfg.profiles[cfg.activeProfile];
  document.getElementById('wpnCtrl').style.display=(p.r2Mode===1)?'block':'none';
  document.getElementById('mzCtrl').style.display=(p.r2Mode===2)?'block':'none';
  const pct=Math.round(((p.wpnStart+p.wpnEnd)/18)*100);
  document.getElementById('vWpnStart').textContent=fmtRpmLabel(p.wpnStart,p);
  document.getElementById('vWpnEnd').textContent=fmtRpmLabel(p.wpnEnd,p)+' (~'+pct+'% pull)';
  document.getElementById('vWpnStr').textContent=p.wpnStrength;
  const hint=document.getElementById('trigHint');
  if(p.r2Mode===1)hint.textContent='Weapon mode: drag the left/right edges for Start/End or the top plateau for Strength (1-7).';
  else if(p.r2Mode===2)hint.textContent='Multi-Zone mode: drag any of the 10 RPM control points vertically (0-8).';
  else hint.textContent='R2 adaptive trigger resistance is OFF (read-only).';
  for(let i=0;i<10;i++){
    const lbl=document.getElementById('zl'+i);
    if(lbl)lbl.innerHTML=i===0?(fmtRpmShort(zoneRpm(0,p))+'<br>(idle)'):fmtRpmShort(zoneRpm(i,p));
  }
  drawTriggerGraph();
}

function onTrigUI(){
  readProfileFromUI();
  syncTrigControls();
}

function setZ(arr){
  for(let i=0;i<10;i++){document.getElementById('zr'+i).value=arr[i];document.getElementById('zv'+i).textContent=arr[i];}
  readProfileFromUI();
  drawTriggerGraph();
}
function switchProfile(idx){cfg.activeProfile=parseInt(idx);loadProfileToUI();applyProfile(false);}

const TG_PAD={l:30,r:14,t:16,b:34};
function tgGeom(c){const w=c.width,h=c.height;return {w,h,pw:w-TG_PAD.l-TG_PAD.r,ph:h-TG_PAD.t-TG_PAD.b};}
function tgX(i,g){return TG_PAD.l+(i/9)*g.pw;}
function tgY(v,g){return TG_PAD.t+(1-v/8)*g.ph;}

function drawTriggerGraph(){
  const c=document.getElementById('trigCanvas');if(!c||!cfg)return;
  const ctx=c.getContext('2d'),g=tgGeom(c),p=cfg.profiles[cfg.activeProfile];
  ensureProfExt(p);
  ctx.clearRect(0,0,g.w,g.h);

  // Grid lines & Y-axis force labels (0..8)
  ctx.font='10px monospace';
  for(let f=0;f<=8;f+=2){
    const y=tgY(f,g);
    ctx.strokeStyle='#1e293b';ctx.lineWidth=1;
    ctx.beginPath();ctx.moveTo(TG_PAD.l,y);ctx.lineTo(g.w-TG_PAD.r,y);ctx.stroke();
    ctx.fillStyle='#64748b';ctx.textAlign='right';ctx.fillText(String(f),TG_PAD.l-6,y+3);
  }
  // Vertical zone ticks + RPM X-axis labels
  for(let i=0;i<10;i++){
    const x=tgX(i,g);
    ctx.strokeStyle='#1e293b';ctx.lineWidth=1;
    ctx.beginPath();ctx.moveTo(x,TG_PAD.t);ctx.lineTo(x,TG_PAD.t+g.ph);ctx.stroke();
    if(i===0||i===3||i===6||i===9){
      ctx.fillStyle=i===0?'#38bdf8':'#94a3b8';
      ctx.textAlign=i===0?'left':i===9?'right':'center';
      const rpm=zoneRpm(i,p);
      const txt=i===0?(rpm.toLocaleString()+' RPM (idle)'):(i===9?(rpm.toLocaleString()+' RPM'):fmtRpmShort(rpm));
      ctx.fillText(txt,x,g.h-10);
    }
  }

  // Live R2 pull cursor
  const r2x=TG_PAD.l+(live.r2/255)*g.pw;
  ctx.strokeStyle='rgba(34,197,94,0.45)';ctx.lineWidth=1.5;ctx.setLineDash([3,3]);
  ctx.beginPath();ctx.moveTo(r2x,TG_PAD.t);ctx.lineTo(r2x,TG_PAD.t+g.ph);ctx.stroke();
  ctx.setLineDash([]);

  if(p.r2Mode===0){
    // Off: dimmed flat zero line
    const y0=tgY(0,g);
    ctx.strokeStyle='#475569';ctx.lineWidth=2.5;
    ctx.beginPath();ctx.moveTo(TG_PAD.l,y0);ctx.lineTo(g.w-TG_PAD.r,y0);ctx.stroke();
    ctx.fillStyle='#64748b';ctx.font='12px sans-serif';ctx.textAlign='center';
    ctx.fillText('R2 Adaptive Trigger OFF',TG_PAD.l+g.pw/2,TG_PAD.t+g.ph/2);
  } else if(p.r2Mode===1){
    // Weapon: high-torque plateau between wpnStart and wpnEnd at wpnStrength, dropping to 0 outside
    const xS=tgX(p.wpnStart,g),xE=tgX(p.wpnEnd,g),y0=tgY(0,g),yF=tgY(p.wpnStrength,g);
    ctx.fillStyle='rgba(245,158,11,0.22)';
    ctx.fillRect(xS,yF,xE-xS,y0-yF);
    ctx.strokeStyle='#f59e0b';ctx.lineWidth=2.5;
    ctx.beginPath();
    ctx.moveTo(TG_PAD.l,y0);ctx.lineTo(xS,y0);ctx.lineTo(xS,yF);ctx.lineTo(xE,yF);ctx.lineTo(xE,y0);ctx.lineTo(g.w-TG_PAD.r,y0);
    ctx.stroke();
    // Draggable handles: Start, End, Strength plateau center
    const drawH=(x,y,col)=>{ctx.fillStyle=col;ctx.beginPath();ctx.arc(x,y,6,0,Math.PI*2);ctx.fill();ctx.strokeStyle='#0f172a';ctx.lineWidth=1.5;ctx.stroke();};
    drawH(xS,yF,'#38bdf8');
    drawH(xE,yF,'#38bdf8');
    drawH((xS+xE)/2,yF,'#f59e0b');
  } else {
    // Multi-Zone: 10 adjustable control points across zones 0..9
    ctx.fillStyle='rgba(56,189,248,0.14)';
    ctx.beginPath();ctx.moveTo(tgX(0,g),tgY(0,g));
    for(let i=0;i<10;i++)ctx.lineTo(tgX(i,g),tgY(p.z[i],g));
    ctx.lineTo(tgX(9,g),tgY(0,g));ctx.closePath();ctx.fill();

    ctx.strokeStyle='#38bdf8';ctx.lineWidth=2.5;ctx.beginPath();
    for(let i=0;i<10;i++){const x=tgX(i,g),y=tgY(p.z[i],g);if(i===0)ctx.moveTo(x,y);else ctx.lineTo(x,y);}
    ctx.stroke();

    for(let i=0;i<10;i++){
      const x=tgX(i,g),y=tgY(p.z[i],g);
      ctx.fillStyle='#38bdf8';ctx.beginPath();ctx.arc(x,y,5.5,0,Math.PI*2);ctx.fill();
      ctx.strokeStyle='#0f172a';ctx.lineWidth=1.5;ctx.stroke();
    }
  }
}

function initTrigCanvasEvents(){
  const c=document.getElementById('trigCanvas');if(!c)return;
  const getPt=e=>{
    const r=c.getBoundingClientRect();
    return {x:(e.clientX-r.left)*(c.width/r.width),y:(e.clientY-r.top)*(c.height/r.height)};
  };
  const applyDrag=pt=>{
    if(!cfg||!trigDrag)return;
    const p=cfg.profiles[cfg.activeProfile],g=tgGeom(c);
    const zFloat=((pt.x-TG_PAD.l)/g.pw)*9;
    const fFloat=(1-(pt.y-TG_PAD.t)/g.ph)*8;
    if(p.r2Mode===2 && trigDrag.type==='mz'){
      const idx=Math.max(0,Math.min(9,Math.round(zFloat)));
      const fv=Math.max(0,Math.min(8,Math.round(fFloat)));
      p.z[idx]=fv;
      document.getElementById('zr'+idx).value=fv;
      document.getElementById('zv'+idx).textContent=fv;
      drawTriggerGraph();
    } else if(p.r2Mode===1){
      if(trigDrag.type==='start'){
        const s=Math.max(0,Math.min(p.wpnEnd-1,Math.round(zFloat)));
        p.wpnStart=s;document.getElementById('sWpnStart').value=s;
      } else if(trigDrag.type==='end'){
        const en=Math.max(p.wpnStart+1,Math.min(9,Math.round(zFloat)));
        p.wpnEnd=en;document.getElementById('sWpnEnd').value=en;
      } else if(trigDrag.type==='str'){
        const st=Math.max(1,Math.min(7,Math.round(fFloat)));
        p.wpnStrength=st;document.getElementById('sWpnStr').value=st;
      }
      syncTrigControls();
    }
  };
  c.addEventListener('pointerdown',e=>{
    if(!cfg)return;
    const p=cfg.profiles[cfg.activeProfile];
    if(p.r2Mode===0)return;
    c.setPointerCapture(e.pointerId);
    const pt=getPt(e),g=tgGeom(c);
    if(p.r2Mode===2){
      trigDrag={type:'mz'};
      applyDrag(pt);
    } else if(p.r2Mode===1){
      const xS=tgX(p.wpnStart,g),xE=tgX(p.wpnEnd,g),yF=tgY(p.wpnStrength,g);
      const dS=Math.hypot(pt.x-xS,pt.y-yF),dE=Math.hypot(pt.x-xE,pt.y-yF),dM=Math.hypot(pt.x-(xS+xE)/2,pt.y-yF);
      if(dS<=16 && dS<=dE && dS<=dM)trigDrag={type:'start'};
      else if(dE<=16 && dE<=dM)trigDrag={type:'end'};
      else if(Math.abs(pt.x-xS)<12)trigDrag={type:'start'};
      else if(Math.abs(pt.x-xE)<12)trigDrag={type:'end'};
      else trigDrag={type:'str'};
      applyDrag(pt);
    }
  });
  c.addEventListener('pointermove',e=>{if(trigDrag)applyDrag(getPt(e));});
  const endDrag=()=>{trigDrag=null;};
  c.addEventListener('pointerup',endDrag);
  c.addEventListener('pointercancel',endDrag);
}

function onCurveUI(){
  readProfileFromUI();
  const p=cfg.profiles[cfg.activeProfile];
  document.getElementById('vR2Db').textContent=p.r2Db;
  document.getElementById('vTExpo').textContent=p.tExpo.toFixed(2);
  document.getElementById('vTCap').textContent=p.tCap+'%';
  document.getElementById('vSDb').textContent=p.sDb;
  document.getElementById('vSExpo').textContent=p.sExpo.toFixed(2);
  drawCurve();
}

function calcThr(r2,p){
  if(r2<=p.r2Db)return 0;
  let t=(r2-p.r2Db)/(255-p.r2Db);if(t>1)t=1;
  return ((1-p.tExpo)*t+p.tExpo*t*t)*(p.tCap/100);
}

function drawCurve(){
  const c=document.getElementById('curveCanvas');if(!c||!cfg)return;
  const ctx=c.getContext('2d'),w=c.width,h=c.height,p=cfg.profiles[cfg.activeProfile];
  ctx.clearRect(0,0,w,h);
  ctx.strokeStyle='#1e293b';ctx.lineWidth=1;
  for(let i=1;i<4;i++){ctx.beginPath();ctx.moveTo(0,h*i/4);ctx.lineTo(w,h*i/4);ctx.stroke();ctx.beginPath();ctx.moveTo(w*i/4,0);ctx.lineTo(w*i/4,h);ctx.stroke();}
  // Throttle curve (cyan)
  ctx.strokeStyle='#38bdf8';ctx.lineWidth=2.5;ctx.beginPath();
  for(let x=0;x<=255;x++){const px=(x/255)*w,py=h-calcThr(x,p)*h;if(x===0)ctx.moveTo(px,py);else ctx.lineTo(px,py);}
  ctx.stroke();
  // Stick curve (amber, half-side mapped 0..1)
  ctx.strokeStyle='#f59e0b';ctx.lineWidth=1.5;ctx.setLineDash([4,4]);ctx.beginPath();
  for(let x=0;x<=127;x++){
    let n=x<=p.sDb?0:(x-p.sDb)/(127-p.sDb);
    let s=(1-p.sExpo)*n+p.sExpo*n*n*n;
    const px=(x/127)*w,py=h-s*h;if(x===0)ctx.moveTo(px,py);else ctx.lineTo(px,py);
  }
  ctx.stroke();ctx.setLineDash([]);
  // Live R2 dot
  const lx=(live.r2/255)*w,ly=h-calcThr(live.r2,p)*h;
  ctx.fillStyle='#22c55e';ctx.beginPath();ctx.arc(lx,ly,5.5,0,Math.PI*2);ctx.fill();
}

async function postForm(url,obj){
  const body=new URLSearchParams(obj).toString();
  const r=await fetch(url,{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body});
  return r.ok;
}

async function saveKeybinds(){
  if(!cfg.binds.disarm && !cfg.binds.disarm2){toast('Bind an Instant Disarm button first!');return;}
  if(await postForm('/api/binds',cfg.binds))toast('Keybinds saved to Flash!');
}

async function applyProfile(save){
  readProfileFromUI();
  const p=cfg.profiles[cfg.activeProfile];
  const ok=await postForm('/api/profile',{
    idx:cfg.activeProfile,save:save?1:0,r2Db:p.r2Db,tExpo:Math.round(p.tExpo*100),
    tCap:p.tCap,sDb:p.sDb,sExpo:Math.round(p.sExpo*100),l2Mode:p.l2Mode,
    r2Mode:p.r2Mode,wpnStart:p.wpnStart,wpnEnd:p.wpnEnd,wpnStrength:p.wpnStrength,
    rpmIdle:p.rpmIdle,rpmMax:p.rpmMax,z:p.z.join(',')
  });
  updateSvg();
  if(ok)toast(save?'Profile saved to Flash!':'Applied live to controller!');
}

async function saveWifi(){
  const ok=await postForm('/api/wifi',{
    hSsid:document.getElementById('wHomeSsid').value,
    hPass:document.getElementById('wHomePass').value,
    aSsid:document.getElementById('wApSsid').value,
    aPass:document.getElementById('wApPass').value
  });
  if(ok)toast('Wi-Fi settings saved!');
}

async function saveBatt(){
  const ok=await postForm('/api/batt',{
    en:document.getElementById('bEn').checked?1:0,
    mult:Math.round(parseFloat(document.getElementById('bMult').value)*100)
  });
  if(ok)toast('Battery settings saved!');
}

function uploadOta(){
  const f=document.getElementById('otaFile').files[0];if(!f){toast('Choose a .bin file first');return;}
  const fd=new FormData();fd.append('update',f);
  const xhr=new XMLHttpRequest();
  document.getElementById('otaProg').style.display='block';
  document.getElementById('otaMsg').textContent='Uploading...';
  xhr.upload.onprogress=e=>{if(e.lengthComputable)document.getElementById('otaBar').style.width=Math.round(e.loaded/e.total*100)+'%';};
  xhr.onload=()=>{document.getElementById('otaMsg').textContent=xhr.status===200?'Success! Rebooting XIAO...':'Upload failed: '+xhr.responseText;};
  xhr.onerror=()=>{document.getElementById('otaMsg').textContent='Connection lost during upload.';};
  xhr.open('POST','/update',true);xhr.send(fd);
}

function exportCfg(){
  const b=new Blob([JSON.stringify(cfg,null,2)],{type:'application/json'});
  const a=document.createElement('a');a.href=URL.createObjectURL(b);a.download='dualsense_tx_backup.json';a.click();
}

function importCfg(inp){
  const f=inp.files[0];if(!f)return;
  const r=new FileReader();
  r.onload=async()=>{
    try{
      const j=JSON.parse(r.result);
      if(!j.binds||!j.profiles)throw 0;
      cfg=j;renderBinds();loadProfileToUI();
      await saveKeybinds();await applyProfile(true);
      toast('Backup imported & saved!');
    }catch(e){toast('Invalid backup JSON');}
  };r.readAsText(f);
}

async function factoryReset(){if(!confirm('Reset all keybinds, profiles, and Wi-Fi settings to defaults?'))return;await fetch('/api/reset',{method:'POST'});toast('Resetting...');setTimeout(()=>location.reload(),1500);}
async function exitTuning(){await fetch('/api/exit',{method:'POST'});toast('Wi-Fi turning OFF. Ready to fly!');}

async function pollStatus(){
  try{
    const r=await fetch('/api/status');if(!r.ok)return;
    live=await r.json();
    const sc=document.getElementById('stConn');
    sc.textContent=live.conn?'DualSense Connected':'No Controller';
    sc.className='pill '+(live.conn?'ok':'bad');
    document.getElementById('stBtns').textContent='Buttons: '+maskToText(live.mask);
    const sb=document.getElementById('stBatt'),sbf=document.getElementById('stBattFill'),sbt=document.getElementById('stBattTxt'),bl=document.getElementById('bLive');
    if(live.bEn){
      sb.style.display='inline-flex';
      if(live.batt<2.50){
        sb.className='batt-wrap na';sbf.style.width='0%';sbt.textContent='USB / N/A';bl.textContent='USB / N/A';
      }else{
        const pct=calcBattPct(live.batt);
        const cls=live.batt<3.50?'bad':live.batt<3.70?'warn':'ok';
        sb.className='batt-wrap '+cls;
        sbf.style.width=pct+'%';
        const txt=pct+'% · '+live.batt.toFixed(2)+'V';
        sbt.textContent=txt;bl.textContent=txt;
      }
    }else{sb.style.display='none';bl.textContent='Disabled';}
    for(let i=0;i<8;i++){
      const v=live.ch[i];document.getElementById('cv'+i).textContent=v;
      document.getElementById('cf'+i).style.width=Math.max(0,Math.min(100,(v-988)/10.24))+'%';
    }
    document.getElementById('cv8').textContent=live.r2;
    document.getElementById('cf8').style.width=(live.r2/2.55)+'%';
    if(recKey){
      if(live.mask!==0){recPeak|=live.mask;}
      else if(recPeak!==0){setBind(recKey,recPeak);toast('Assigned '+maskToText(recPeak));recKey=null;recPeak=0;renderBinds();}
    }
    if(document.getElementById('tCurves').classList.contains('active')){drawCurve();drawTriggerGraph();}
  }catch(e){}
}

async function boot(){
  initUI();
  const r=await fetch('/api/config');cfg=await r.json();
  document.getElementById('wHomeSsid').value=cfg.wifi.hSsid||'';
  document.getElementById('wHomePass').value=cfg.wifi.hPass||'';
  document.getElementById('wApSsid').value=cfg.wifi.aSsid||'DualSense-TX';
  document.getElementById('wApPass').value=cfg.wifi.aPass||'';
  document.getElementById('bEn').checked=!!cfg.batt.en;
  document.getElementById('bMult').value=(cfg.batt.mult/100).toFixed(2);
  renderBinds();loadProfileToUI();
  setInterval(pollStatus,100);
}
boot();
</script>
</body>
</html>
)rawliteral";