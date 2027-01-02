// Web page served at http://<display-ip>/ : screenshot on request + all SETUP options.
// Kept in a header: the .ino prototype scanner would otherwise read the
// JavaScript functions below as C++ declarations.
#pragma once
#include <pgmspace.h>

const char SHOT_PAGE[] PROGMEM = R"HTML(<!doctype html><html><head><meta charset=utf-8>
<meta name=viewport content="width=device-width,initial-scale=1"><title>jeSDR display</title>
<style>
body{background:#0b0f14;color:#e6edf3;font:14px system-ui,sans-serif;margin:0;padding:16px}
main{max-width:720px;margin:0 auto}
h2{font-size:16px;margin:24px 0 10px;color:#4fc3f7}
.card{background:#161d26;border:1px solid #2c3846;border-radius:10px;padding:14px}
#shot{text-align:center}
#s{image-rendering:pixelated;border:1px solid #2c3846;max-width:100%;display:none;margin:0 auto 10px}
#ph{color:#7d8a99;padding:40px 0}
button{padding:7px 16px;background:#0b0f14;color:#4fc3f7;border:1px solid #4fc3f7;border-radius:6px;font-size:14px;cursor:pointer;margin:4px 4px 0 0}
button:disabled{opacity:.4;cursor:default}
button.danger{color:#f85149;border-color:#f85149}
label{display:grid;grid-template-columns:150px 1fr;align-items:center;gap:10px;margin:8px 0}
input,select{background:#0b0f14;color:#e6edf3;border:1px solid #2c3846;border-radius:6px;padding:6px 8px;font-size:14px;width:100%;box-sizing:border-box}
input[type=checkbox]{width:auto;justify-self:start}
.row{display:flex;gap:6px}
.hint{color:#7d8a99;font-size:12px}
#msg{min-height:18px;margin-top:10px;color:#3fb950}
#msg.err{color:#f85149}
</style></head><body><main>
<h1 style="font-size:18px;margin:0">jeSDR display <span id=board class=hint></span></h1>

<h2>Screen</h2>
<div class="card" id=shot>
  <img id=s alt="screen"><div id=ph>Press <b>Get screen</b> to capture what the display shows right now.</div>
  <button id=get onclick="getShot()">Get screen</button>
  <button id=png onclick="savePng()" disabled>Save PNG</button>
  <div class=hint id=when></div>
</div>

<h2>Settings</h2>
<div class=card>
  <label>Wi-Fi network<span class=row><input id=ssid autocomplete=off><button onclick="scan()" id=scanb>Scan</button></span></label>
  <label id=netsl style="display:none">Networks found<select id=nets onchange="pickNet()"></select></label>
  <label>Wi-Fi password<input id=pass type=password placeholder="leave empty to keep the current one" autocomplete=new-password></label>
  <label>Open network<input id=open type=checkbox></label>
  <label id=radiol>Radio<select id=radio><option value=0>jeSDR</option><option value=1>Hermes Lite 2 / HPSDR P1, directly</option></select></label>
  <label id=smcall style="display:none">S-meter offset, dB<input id=smcal type=number min=-40 max=40 step=1></label>
  <label>Radio IP<input id=host placeholder="192.168.1.50 (HPSDR: empty finds it)"></label>
  <label>Rotation<select id=rot>
    <option value=1>Landscape</option><option value=3>Landscape flip</option>
    <option value=0>Portrait</option><option value=2>Portrait flip</option></select></label>
  <label class=popt>Invert colors<input id=invert type=checkbox></label>
  <label class=popt>Swap red/blue<input id=swaprb type=checkbox></label>
  <label>Waterfall<input id=wf type=checkbox></label>
  <label>Span<select id=span>
    <option value=48000>48 kHz</option><option value=24000>24 kHz</option>
    <option value=12000>12 kHz</option><option value=6000>6 kHz</option><option value=96000 id=span96>96 kHz</option><option value=192000 id=span192>192 kHz</option></select></label>
  <label>Flip IQ<input id=iqinv type=checkbox></label>
  <label>Peak hold<select id=peak><option value=0>Off</option><option value=1>1 s</option>
    <option value=2>2 s</option><option value=3>3 s</option><option value=4>5 s</option></select></label>
  <label>Waterfall black level<select id=wfblk><option value=0>-6 dB (brighter)</option><option value=1>-3 dB</option>
    <option value=2>0 dB</option><option value=3>+3 dB</option><option value=4>+6 dB</option>
    <option value=5>+9 dB (darker)</option></select></label>
  <label>Waterfall contrast<select id=wfcon><option value=0>Low</option><option value=1>Normal</option>
    <option value=2>High</option><option value=3>Max</option></select></label>
  <label>Band plan<select id=bplan><option value=0>Off</option><option value=1>Auto (from your grid)</option>
    <option value=2>IARU Region 1</option><option value=3>IARU Region 2</option><option value=4>IARU Region 3</option></select></label>
  <label>POTA spots<input id=pota type=checkbox></label>
  <label>Spot cluster<select id=cluster><option value=0>Off</option><option value=1>VE7CC (DX cluster)</option>
    <option value=2>RBN CW / RTTY skimmers</option><option value=3>RBN digital (FT8 / FT4)</option>
    <option value=4>Custom (below)</option></select></label>
  <label>Custom cluster<input id=chost placeholder="host:port"></label>
  <div class=hint id=spotst></div>
  <label>SWR guard<select id=swrmax><option value=0>Off</option><option value=1>Stop above 2.0</option>
    <option value=2>Stop above 2.5</option><option value=3>Stop above 3.0</option></select></label>
  <label>Band guard<input id=bguard type=checkbox></label>
  <div class=hint>SWR guard stops any transmission whose SWR stays above the limit. Band guard refuses macros
  and ANSWER outside the band plan of your region.</div>
  <label>Brightness<select id=bright><option value=0>100%</option><option value=1>75%</option>
    <option value=2>50%</option><option value=3>25%</option></select></label>
  <label>Dim after<select id=dim><option value=0>Never</option><option value=1>1 min</option><option value=2>2 min</option>
    <option value=3>5 min</option><option value=4>10 min</option><option value=5>30 min</option></select></label>
  <label>Night theme<input id=night type=checkbox></label>
  <label>Solar data<input id=solar type=checkbox></label>
  <div class=hint>Dimming: the first touch only wakes the screen; transmitting wakes it too. Night theme turns the
  whole display red. Solar data comes from hamqsl.com every 30 minutes; tap the clock to see it.</div>
  <div id=audiobox style="display:none">
  <h2 style="margin-top:20px">Speaker</h2>
  <label>Speaker<input id=audio type=checkbox></label>
  <label>Speaker volume<select id=vol></select></label>
  <label>Speaker volume, data modes<select id=vold></select></label>
  <label>jeSDR web password<input id=wpass type=password placeholder="only if jeSDR asks (WEBPASS)" autocomplete=off></label>
  <div class=hint id=audiost></div>
  <div class=hint>Plays the radio's receive audio (after its noise reduction and EQ) on this display's speaker
  or headphones, and a PTT button sends the display's microphones in the voice modes, the same way the jeSDR web
  page's speaker button and "This device's mic" do. Hold PTT to talk; letting go, or losing the network, un-keys.
  WEBTXLVL on the radio sets the microphone level.</div>
  </div>
  <h2 style="margin-top:20px">Tuning knob</h2>
  <label>Knob<input id=knob type=checkbox></label>
  <label>Pin A (CLK)<input id=kna type=number min=-1 max=63></label>
  <label>Pin B (DT)<input id=knb type=number min=-1 max=63></label>
  <label>Button (SW)<input id=kns type=number min=-1 max=63></label>
  <label>Steps per click<select id=kndiv><option value=0>4 (most encoders)</option><option value=1>2</option>
    <option value=2>1</option></select></label>
  <label>Reverse<input id=knrev type=checkbox></label>
  <div class=hint id=knmsg></div>
  <div class=hint>A rotary encoder such as a KY-040. Turn to tune (or to adjust an open control), press for the
  next tuning step, hold for LOCK. -1 = not connected. The 2.8in CYD boards default to A 35, B 22 (connector P3)
  and button 27 (CN1). If each click moves two or four steps, lower "Steps per click".</div>
  <label>FT8 distances<select id=miles><option value=0>Kilometers</option><option value=1>Miles</option></select></label>
  <h2 style="margin-top:20px">Backup</h2>
  <div class=row><button type=button onclick="location.href='/api/backup'">Download settings</button>
    <button type=button onclick="$('restfile').click()">Restore from file</button>
    <input type=file id=restfile accept=".txt,text/plain" style="display:none" onchange="restore(this)"></div>
  <div class=hint>Everything the display saves: Wi-Fi, calibration, memories, macros and settings. The file holds
  your Wi-Fi password, so keep it private. Restoring replaces all settings and restarts the display; from a
  different board the touch calibration and knob pins are left out.</div>
  <h2 style="margin-top:20px">Firmware</h2>
  <div class=hint id=otast>-</div>
  <div class=row><button type=button id=otachk onclick="ota('check')">Check for update</button>
    <button type=button id=otains onclick="ota('install')" style="display:none">Install update</button></div>
  <h2 style="margin-top:20px">FT8 / FT4 / FT2 macros</h2>
  <div class=hint>Written as <b>LABEL|text</b>, e.g. <b>TNX|TNX 73 GL</b>. {MYCALL} and {MYGRID} are filled in from jeSDR.
  Sent as FT free text, which carries at most 13 characters.</div>
  <label>M1<input id=ftm1 maxlength=60></label>
  <label>M2<input id=ftm2 maxlength=60></label>
  <label>M3<input id=ftm3 maxlength=60></label>
  <label>M4<input id=ftm4 maxlength=60></label>
  <button onclick="saveSettings()">Save settings</button>
  <div class=hint>Changing the Wi-Fi network, password or radio IP makes the display reconnect.</div>
  <div id=msg></div>
  <h2 style="margin-top:20px">Touch and reset</h2>
  <label>Touch calibration<span id=cal class=hint></span></label>
  <button onclick="calibrate()">Calibrate touch (on the display)</button>
  <button class=danger onclick="resetAll()">Reset all settings</button>
</div>
</main>
<script>
const $=id=>document.getElementById(id);
const img=$('s');
function msg(t,err){const m=$('msg');m.textContent=t;m.className=err?'err':'';}
function getShot(){
  $('get').disabled=true;$('get').textContent='Capturing...';
  img.src='/screen.bmp?t='+Date.now();
}
img.onload=()=>{img.style.display='block';$('ph').style.display='none';
  img.style.width=(img.naturalWidth*2)+'px';
  $('get').disabled=false;$('get').textContent='Get screen';$('png').disabled=false;
  $('when').textContent='captured '+new Date().toLocaleTimeString();};
img.onerror=()=>{$('get').disabled=false;$('get').textContent='Get screen';$('when').textContent='capture failed';};
function savePng(){const c=document.createElement('canvas');c.width=img.naturalWidth;c.height=img.naturalHeight;
  c.getContext('2d').drawImage(img,0,0);const a=document.createElement('a');
  a.download='jesdr-'+new Date().toISOString().slice(0,19).replace(/[:T]/g,'-')+'.png';
  a.href=c.toDataURL('image/png');a.click();}
async function load(){
  try{const s=await (await fetch('/api/settings')).json();
    $('ssid').value=s.ssid;$('host').value=s.host;$('rot').value=s.rot;$('radio').value=s.radio||0;$('radiol').style.display=s.hpsdrok?'':'none';$('span96').style.display=s.radio==1?'':'none';$('span192').style.display=s.radio==1?'':'none';$('smcall').style.display=s.radio==1?'':'none';$('smcal').value=s.smcal||0;
    $('invert').checked=s.invert;$('swaprb').checked=!!s.swaprb;
    document.querySelectorAll('.popt').forEach(e=>{e.style.display=s.panelopts===false?'none':'';});$('wf').checked=s.wf;$('span').value=s.span;$('iqinv').checked=s.iqinv;
    ['peak','wfblk','wfcon','bplan'].forEach(k=>{if(s[k]!==undefined)$(k).value=s[k];});$('miles').value=s.miles?'1':'0';
    $('pota').checked=!!s.pota;$('cluster').value=s.cluster||0;$('chost').value=s.chost||'';$('spotst').textContent=s.spotstatus||'';
    $('swrmax').value=s.swrmax===undefined?3:s.swrmax;$('bguard').checked=s.bguard!==false;
    if(s.hasaudio){$('audiobox').style.display='';const v=$('vol'),vd=$('vold');if(!v.options.length)for(let i=0;i<=100;i+=5){v.add(new Option(i+'%',i));vd.add(new Option(i+'%',i));}
      v.value=s.vol;vd.value=s.vold;$('audio').checked=!!s.audio;$('audiost').textContent=s.audio?'Status: '+s.audiost:'';
      $('wpass').placeholder=s.wpassset?'(saved; type to change)':'only if jeSDR asks (WEBPASS)';}
    $('knob').checked=!!s.knob;['kna','knb','kns','kndiv'].forEach(k=>{if(s[k]!==undefined)$(k).value=s[k];});
    $('knrev').checked=!!s.knrev;$('knmsg').textContent=s.knmsg||'';
    $('bright').value=s.bright||0;$('dim').value=s.dim||0;$('night').checked=!!s.night;$('solar').checked=s.solar!==false;
    (s.ftm||[]).forEach((m,i)=>{$('ftm'+(i+1)).value=m;});
    $('open').checked=!s.pass_set;$('pass').placeholder=s.pass_set?'leave empty to keep the current one':'no password set';
    $('cal').textContent=s.cal?'custom calibration saved':'default (not calibrated)';
    $('board').textContent=s.board+' - v'+s.version+' - '+s.ip;
    otaShow(s.ota,s.version);
  }catch(e){msg('Could not read the settings',true);}
}
async function scan(){
  $('scanb').disabled=true;$('scanb').textContent='...';
  try{const l=await (await fetch('/api/scan')).json();const sel=$('nets');sel.innerHTML='<option value="">choose...</option>';
    l.sort((a,b)=>b.rssi-a.rssi).forEach(n=>{const o=document.createElement('option');o.value=n.ssid;
      o.dataset.open=n.open;o.textContent=n.ssid+'  ('+n.rssi+' dBm'+(n.open?', open':'')+')';sel.appendChild(o);});
    $('netsl').style.display='grid';
  }catch(e){msg('Scan failed',true);}
  $('scanb').disabled=false;$('scanb').textContent='Scan';
}
function pickNet(){const o=$('nets').selectedOptions[0];if(!o||!o.value)return;$('ssid').value=o.value;
  $('open').checked=o.dataset.open==='true';$('pass').value='';$('pass').focus();}
async function saveSettings(){
  const f=new URLSearchParams();
  f.set('ssid',$('ssid').value.trim());f.set('host',$('host').value.trim());f.set('radio',$('radio').value);f.set('smcal',$('smcal').value||0);
  if($('open').checked)f.set('open','1');else if($('pass').value)f.set('pass',$('pass').value);
  f.set('rot',$('rot').value);f.set('invert',$('invert').checked?'1':'0');f.set('swaprb',$('swaprb').checked?'1':'0');f.set('wf',$('wf').checked?'1':'0');
  f.set('span',$('span').value);f.set('iqinv',$('iqinv').checked?'1':'0');
  ['peak','wfblk','wfcon','bplan','miles','cluster','chost'].forEach(k=>f.set(k,$(k).value.trim()));
  f.set('pota',$('pota').checked?'1':'0');f.set('swrmax',$('swrmax').value);f.set('bguard',$('bguard').checked?'1':'0');
  if($('audiobox').style.display!=='none'){f.set('audio',$('audio').checked?'1':'0');f.set('vol',$('vol').value);f.set('vold',$('vold').value);
    if($('wpass').value)f.set('wpass',$('wpass').value);}
  f.set('knob',$('knob').checked?'1':'0');['kna','knb','kns','kndiv'].forEach(k=>f.set(k,$(k).value));
  f.set('knrev',$('knrev').checked?'1':'0');
  f.set('bright',$('bright').value);f.set('dim',$('dim').value);f.set('night',$('night').checked?'1':'0');f.set('solar',$('solar').checked?'1':'0');
  for(let i=1;i<=4;i++)f.set('ftm'+i,$('ftm'+i).value.trim());
  try{const j=await (await fetch('/api/settings',{method:'POST',body:f})).json();
    $('pass').value='';
    if(j.reconnect)msg('Saved. The display is reconnecting - if you changed the network, find its new address on its SETUP screen.');
    else{msg('Saved.');load();}
  }catch(e){msg('Saving failed',true);}
}
const OTA_TXT=['','checking...','up to date','update available','','installing - the display restarts when done'];
function otaShow(o,v){if(!o)return;
  if(!o.supported){$('otast').textContent='v'+v+': this build updates over USB only (use the web flasher).';
    $('otachk').style.display='none';$('otains').style.display='none';return;}
  let t='Installed v'+v+'. ';
  if(o.state==3)t+='v'+o.remote+' is available.';else if(o.state==4)t+=o.msg;else t+=OTA_TXT[o.state]||'';
  $('otast').textContent=t;$('otains').style.display=o.state==3?'':'none';}
async function restore(inp){
  const f=inp.files[0];inp.value='';if(!f)return;
  if(!confirm('Replace all settings with '+f.name+' and restart the display?'))return;
  try{const r=await fetch('/api/restore',{method:'POST',headers:{'Content-Type':'text/plain'},body:await f.text()});
    msg(await r.text(),!r.ok);}catch(e){msg('Failed',true);}}
async function ota(a){
  if(a=='install'&&!confirm('Install the update now? The display downloads it and restarts.'))return;
  try{const r=await fetch('/api/ota',{method:'POST',body:new URLSearchParams({action:a})});
    msg(await r.text(),!r.ok);setTimeout(load,a=='check'?4000:1000);}catch(e){msg('Failed',true);}}
async function calibrate(){try{await fetch('/api/calibrate',{method:'POST'});
  msg('Calibration started: press the center of each target on the display.');}catch(e){msg('Failed',true);}}
async function resetAll(){
  if(!confirm('Reset every setting (Wi-Fi, radio IP, rotation, calibration...) and restart the display?'))return;
  const f=new URLSearchParams();f.set('confirm','yes');
  try{await fetch('/api/reset',{method:'POST',body:f});msg('Settings cleared. The display is restarting and will open SETUP.');}catch(e){msg('Failed',true);}
}
load();
</script></body></html>)HTML";
