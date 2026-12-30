#pragma once
#include <Arduino.h>

const char WEB_UI_HTML[] PROGMEM = R"rawliteral(<!DOCTYPE html><meta charset=utf-8><meta name=viewport content="width=device-width,initial-scale=1"><title>DualSense-TX OTA</title><style>
*{box-sizing:border-box;font:13px sans-serif}body{margin:0;background:#112;color:#eef;padding:8px}.w{max-width:440px;margin:auto;display:grid;gap:7px}.r{display:flex;justify-content:space-between;align-items:center;gap:6px}.c{background:#1e293b;border:1px solid #345;border-radius:7px;padding:8px}h3{margin:0 0 5px}label{color:#9ab}input{background:#112;color:#eef;border:1px solid #345;border-radius:4px;padding:4px 6px;width:58%}[type=checkbox],[type=file]{width:auto;border:0;padding:0}.pw{position:relative;display:inline-flex;align-items:center;width:58%}.pw input{width:100%;padding-right:26px}.eye{position:absolute;right:3px;background:0;border:0;color:#9ab;padding:2px;cursor:pointer}button{background:#38bdf8;color:#112;border:0;border-radius:4px;padding:5px 9px;font-weight:700;cursor:pointer}.g{background:#22c55e}.rd{background:#ef4444;color:#fff}pre{margin:0;background:#112;border:1px solid #345;border-radius:5px;padding:6px;font:12px/1.4 monospace;color:#cde;white-space:pre-wrap}.p{height:5px;background:#112;border-radius:3px;overflow:hidden;margin-top:5px}.b{height:100%;width:0;background:#22c55e}
</style><div class=w><div class=r><b>DualSense-TX OTA <span id=fw style=color:#38bdf8></span></b><button class=rd onclick=ex()>Exit</button></div>
<div class=c><h3>Diagnostics</h3><pre id=dg>...</pre></div>
<div class=c><h3>OTA (.bin)</h3><input type=file id=f accept=.bin> <button onclick=up()>Flash</button><div class=p id=pb hidden><div class=b id=br></div></div><div id=mg style=color:#9ab></div></div>
<div class=c><h3>Wi-Fi &amp; Static IP</h3>
<div class=r><label>Wi-Fi SSID</label><input id=hs></div>
<div class=r><label>Wi-Fi Password</label><span class=pw><input id=hpw type=password><button type=button class=eye onclick="tp('hpw',this)">&#128065;</button></span></div>
<div class=r><label>AP SSID</label><input id=as></div><div class=r><label>AP Pass</label><input id=apw type=password></div>
<div class=r><label>Static IP</label><input id=us type=checkbox onchange="$('st').hidden=!this.checked"></div><div id=st hidden>
<div class=r><label>IP</label><input id=si></div><div class=r><label>Subnet</label><input id=ss></div>
<div class=r><label>Gateway</label><input id=sg></div><div class=r><label>DNS</label><input id=sd></div></div>
<button class=g onclick=sv()>Save</button><span id=wm style=color:#22c55e;margin-left:8px></span></div></div><script>
const $=i=>document.getElementById(i),V=i=>$(i).value,S=(i,v)=>$(i).value=v||'',T=(i,t)=>$(i).innerText=t,tp=(i,b)=>{let e=$(i),s=e.type=='password';e.type=s?'text':'password';b.style.color=s?'#38bdf8':'#9ab';};
async function pn(a){try{let d=await(await fetch('/api/net')).json();T('fw','v'+d.fw);T('dg',`Mode: ${d.mode}\nIPv4: ${d.ip}/${d.sub}\nGW/DNS: ${d.gw}/${d.dns}\nRSSI: ${d.rssi}dBm Heap:${d.heapKB}/${d.minHeapKB}KB CPU:${d.cpu}%\nStatus: ${d.netErr||'None'}`);if(a){S('hs',d.hSsid);S('as',d.aSsid||'DualSense-TX');$('us').checked=!!d.useStat;$('st').hidden=!d.useStat;S('si',d.sIp);S('ss',d.sSub||'255.255.255.0');S('sg',d.sGw);S('sd',d.sDns||'1.1.1.1');}}catch(e){}}
async function sv(){let r=await fetch('/api/wifi',{method:'POST',body:new URLSearchParams({hSsid:V('hs'),hPass:V('hpw'),aSsid:V('as'),aPass:V('apw'),useStat:$('us').checked?1:0,sIp:V('si'),sSub:V('ss'),sGw:V('sg'),sDns:V('sd')})});T('wm',r.ok?'Saved':'Err');setTimeout(()=>T('wm',''),2e3);}
function up(){let f=$('f').files[0];if(!f)return;let d=new FormData(),x=new XMLHttpRequest();d.append('update',f);$('pb').hidden=0;T('mg','Uploading...');x.upload.onprogress=e=>{if(e.lengthComputable)$('br').style.width=(e.loaded/e.total*100|0)+'%';};x.onload=()=>T('mg',x.status==200?'OK! Rebooting...':'Fail:'+x.responseText);x.open('POST','/update',1);x.send(d);}
async function ex(){await fetch('/api/exit',{method:'POST'});T('mg','Rebooting...');}
pn(1);setInterval(()=>pn(0),2e3);
</script>)rawliteral";