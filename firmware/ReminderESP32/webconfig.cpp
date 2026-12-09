// Web config: a small HTTP server that shows/edits the schedule and uploads
// sounds. State is persisted to /config.json (see schedule.cpp).
#include "webconfig.h"
#include "config.h"
#include "schedule.h"
#include "ui.h"
#include "imu.h"
#include "ringlog.h"
#include "iot.h"
#include "hist.h"
#include "espnow.h"
#include <Arduino.h>
#include <time.h>
#include <WiFi.h>
#include <WebServer.h>
#include <LittleFS.h>
#include <ArduinoJson.h>

float boardTempRaw();            // defined in the .ino
static WebServer server(80);
static File      uploadFile;
static volatile bool scheduleDirty = false;
static volatile bool testPending   = false;
static volatile bool sleepPending  = false;
static volatile bool rebootPending = false;
static volatile bool wifiResetPending = false;

// ------------------------------ the page ------------------------------
static const char PAGE[] PROGMEM = R"HTML(<!doctype html><html lang=en><head>
<meta charset=utf-8>
<meta name=viewport content="width=device-width,initial-scale=1,viewport-fit=cover">
<meta name=theme-color content="#0b0c0f">
<meta name=apple-mobile-web-app-capable content=yes>
<meta name=mobile-web-app-capable content=yes>
<title>Alfred</title>
<style>
:root{--bg:#0b0c0f;--card:#15171c;--card2:#1c1f26;--line:#262a32;--fg:#eef0f3;--dim:#8f98a6;--acc:#4cc38a;--accd:#12301f;--blue:#5ac8fa;--dng:#e5645a;--r:16px;--tab:62px}
*{box-sizing:border-box;-webkit-tap-highlight-color:transparent}
html,body{margin:0;background:var(--bg);color:var(--fg);font-family:system-ui,-apple-system,'Segoe UI',Roboto,sans-serif;line-height:1.4;-webkit-text-size-adjust:100%}
body{padding-bottom:calc(var(--tab) + 86px + env(safe-area-inset-bottom))}
button{font:inherit;color:inherit;cursor:pointer;border:0;background:none}
.top{position:sticky;top:0;z-index:5;background:rgba(11,12,15,.92);backdrop-filter:blur(10px);-webkit-backdrop-filter:blur(10px);padding:calc(12px + env(safe-area-inset-top)) 18px 10px;border-bottom:1px solid var(--line)}
.top h1{font-size:22px;margin:0;letter-spacing:-.01em}
.top p{margin:1px 0 0;font-size:12.5px;color:var(--dim)}
main{max-width:620px;margin:0 auto;padding:14px 14px 0}
.page{display:none}.page.on{display:block}
.sec{font-size:11.5px;font-weight:700;letter-spacing:.08em;text-transform:uppercase;color:var(--dim);margin:20px 6px 8px}
.sec:first-child{margin-top:4px}
.card{background:var(--card);border:1px solid var(--line);border-radius:var(--r);padding:14px;margin-bottom:12px}
.hint{color:var(--dim);font-size:12.5px;margin:6px 0 0}
.empty{color:var(--dim);font-size:14px;text-align:center;padding:26px 10px}
/* reminder cards */
.rem{display:flex;align-items:center;gap:12px;width:100%;text-align:left;background:var(--card);border:1px solid var(--line);border-radius:var(--r);padding:13px 14px;margin-bottom:10px}
.rem:active{background:var(--card2)}
.rem .t{font-size:21px;font-weight:650;font-variant-numeric:tabular-nums;min-width:74px;line-height:1.1}
.rem .t small{display:block;font-size:11px;font-weight:600;color:var(--dim);letter-spacing:.06em}
.rem .b{flex:1;min-width:0}
.rem .n{font-size:15.5px;font-weight:600;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
.chips{display:flex;flex-wrap:wrap;gap:5px;margin-top:5px}
.chip{font-size:11.5px;padding:2px 8px;border-radius:99px;background:var(--card2);color:var(--dim);border:1px solid var(--line)}
.chip.a{background:var(--accd);color:var(--acc);border-color:transparent}
.chev{color:var(--dim);font-size:20px}
/* form bits */
label.f{display:block;font-size:12.5px;color:var(--dim);margin:14px 0 6px}
label.f:first-child{margin-top:0}
input,select{font:inherit;font-size:16px;color:var(--fg);background:#0e1014;border:1px solid #333842;border-radius:12px;padding:11px 12px;width:100%;min-height:46px}
input:focus,select:focus{outline:2px solid var(--acc);outline-offset:-1px}
input[type=range]{padding:0;min-height:34px;border:0;background:none;accent-color:var(--acc)}
input[type=file]{font-size:14px;padding:9px}
.two{display:grid;grid-template-columns:1fr 1fr;gap:10px}
.seg{display:flex;background:#0e1014;border:1px solid #333842;border-radius:12px;padding:3px;gap:3px}
.seg button{flex:1;min-height:42px;border-radius:9px;font-size:13.5px;font-weight:600;color:var(--dim);padding:4px 6px;line-height:1.15}
.seg button.on{background:var(--acc);color:#06140c}
.sw{display:flex;align-items:center;gap:12px;padding:4px 0}
.sw .l{flex:1}.sw .l b{display:block;font-size:15px;font-weight:600}.sw .l span{font-size:12.5px;color:var(--dim)}
.tg{position:relative;flex:none;width:52px;height:32px;border-radius:99px;background:#333842;transition:.15s}
.tg:after{content:"";position:absolute;top:3px;left:3px;width:26px;height:26px;border-radius:50%;background:#fff;transition:.15s}
.tg.on{background:var(--acc)}.tg.on:after{left:23px}
.btn{display:inline-flex;align-items:center;justify-content:center;gap:8px;min-height:46px;padding:10px 16px;border-radius:12px;font-weight:650;font-size:15px;background:var(--card2);border:1px solid var(--line)}
.btn.p{background:var(--acc);color:#06140c;border-color:transparent}
.btn.d{color:var(--dng)}
.btn.w{width:100%}
.grid2{display:grid;grid-template-columns:1fr 1fr;gap:10px}
.li{display:flex;align-items:center;gap:10px;padding:10px 0;border-top:1px solid var(--line);font-size:14.5px}
.li:first-child{border-top:0}
.li span{flex:1;word-break:break-all}
.x{flex:none;width:38px;height:38px;border-radius:10px;background:var(--card2);color:var(--dng);font-size:15px}
.win{display:grid;grid-template-columns:1fr 1fr;gap:8px;padding:12px 0;border-top:1px solid var(--line)}
.win:first-child{border-top:0;padding-top:0}
.win .m{grid-column:1/3;display:flex;gap:8px}
/* theme picker */
.themes{display:grid;grid-template-columns:1fr 1fr;gap:12px}
.th{background:var(--card);border:2px solid var(--line);border-radius:var(--r);padding:12px 10px 10px;text-align:center}
.th.on{border-color:var(--acc)}
.th b{display:block;font-size:14px;margin-top:9px}.th span{font-size:12px;color:var(--dim)}
.scr{width:96px;height:112px;margin:0 auto;background:#000;border:1px solid #2c3038;border-radius:16px;display:flex;flex-direction:column;align-items:center;padding:9px 8px;color:#fff;overflow:hidden}
.scr .big{font-size:26px;font-weight:600;line-height:1.05}
.scr .sm{font-size:8px;color:#8f98a6}
.scr .ic{border-radius:6px;background:linear-gradient(135deg,#f2c14e,#f2994a)}
.scr .row{display:flex;gap:6px;align-items:center;margin-top:auto;width:100%}
.scr hr{width:100%;border:0;border-top:1px solid #23262d;margin:7px 0 0}
/* screen designer */
.devw{margin:12px auto 4px}
.dev{position:relative;width:240px;height:280px;background:#000;border-radius:34px;overflow:hidden;transform-origin:0 0;touch-action:none;user-select:none;-webkit-user-select:none;box-shadow:0 0 0 1px #3a404b;font-family:Montserrat,system-ui,sans-serif;font-weight:500;line-height:1.15;color:#fff}
.dev .fx{position:absolute;font-size:14px;color:#5ac8fa;pointer-events:none}
.el{position:absolute;transform:translateX(-50%);white-space:nowrap;cursor:grab;outline:1px dashed transparent;outline-offset:3px;border-radius:4px}
.el.sel{outline-color:var(--acc)}
.el.off{opacity:.28;outline-color:#666}
.el i{position:absolute;left:100%;font-style:normal;color:#5ac8fa}
.el.ic{width:104px;height:104px;border-radius:22px;background:linear-gradient(135deg,#f2c14e,#f2994a);display:flex;align-items:center;justify-content:center;font-size:13px;color:#3a2606;font-weight:700}
.elbar{display:flex;align-items:center;gap:10px;margin-top:12px}
.elbar b{flex:1;font-size:15px}
.elbar input[type=number]{width:84px;flex:none;text-align:center}
.elbar small{color:var(--dim);font-size:12px;margin-left:-4px}
.elbar input[type=color]{width:48px;flex:none;padding:4px}
.it{display:flex;align-items:center;gap:10px;padding:6px 8px;border-radius:10px;font-size:14.5px;cursor:pointer}
.it span{flex:1}.it.sel{background:var(--card2)}.it.off span{color:var(--dim)}
.pb{height:6px;border-radius:99px;background:#333842;overflow:hidden;margin-top:8px}.pb i{display:block;height:100%;background:var(--acc);transition:width .4s}
/* history */
.hd{display:flex;justify-content:space-between;font-size:12.5px;font-weight:700;color:var(--dim);margin:14px 0 2px}.hd b{color:var(--fg)}
.ok{color:var(--acc)}.dimb{color:var(--dim);font-weight:600}
/* automation: bulbs */
.bulb{padding:12px 0;border-top:1px solid var(--line)}.bulb:first-child{border-top:0;padding-top:0}
.bh,.bf,.addr{display:flex;align-items:center;gap:10px}.bf{margin-top:8px}
.bf span{flex:1;font-size:13px;color:var(--dim)}.bf .btn{min-width:64px}.addr .btn{flex:none}
.dot{flex:none;width:11px;height:11px;border-radius:50%;background:#3a404b}
.dot.on{background:#f2c14e;box-shadow:0 0 8px #f2c14e}.dot.off{background:#6e7686}
.bl{display:flex;align-items:center;gap:12px;margin-top:10px}.bl input[type=color]{flex:none;width:56px;padding:4px}
.bs{flex:1;min-width:0}.bs label{display:block;font-size:12.5px;color:var(--dim)}
.warm{background:linear-gradient(90deg,#ffb35c,#fff,#cfe4ff)!important;border-radius:99px;height:10px;min-height:10px!important;margin:12px 0}
.bchips{display:flex;flex-wrap:wrap;gap:8px;margin-top:10px}
.bchip{min-height:40px;padding:6px 15px;border-radius:99px;background:#0e1014;border:1px solid #333842;color:var(--dim);font-size:14px;font-weight:600}
.bchip.on{background:var(--accd);color:var(--acc);border-color:var(--acc)}
/* fab, save bar, tabs, sheet, toast */
.fab{position:fixed;right:18px;bottom:calc(var(--tab) + 18px + env(safe-area-inset-bottom));z-index:6;width:58px;height:58px;border-radius:20px;background:var(--acc);color:#06140c;font-size:30px;line-height:1;box-shadow:0 8px 24px rgba(0,0,0,.5);display:none}
.fab.on{display:block}
.save{position:fixed;left:12px;right:12px;bottom:calc(var(--tab) + 10px + env(safe-area-inset-bottom));z-index:7;max-width:596px;margin:0 auto;display:none;align-items:center;gap:10px;background:#1f232b;border:1px solid #39404b;border-radius:16px;padding:9px 9px 9px 16px;box-shadow:0 10px 30px rgba(0,0,0,.55)}
.save.on{display:flex}.save span{flex:1;font-size:14px}
.tabs{position:fixed;left:0;right:0;bottom:0;z-index:8;display:flex;background:rgba(17,19,23,.97);border-top:1px solid var(--line);padding-bottom:env(safe-area-inset-bottom)}
.tabs button{flex:1;height:var(--tab);display:flex;flex-direction:column;align-items:center;justify-content:center;gap:3px;font-size:10.5px;font-weight:600;color:var(--dim)}
.tabs svg{width:23px;height:23px;fill:none;stroke:currentColor;stroke-width:1.9;stroke-linecap:round;stroke-linejoin:round}
.tabs button.on{color:var(--acc)}
.shade{position:fixed;inset:0;z-index:20;background:rgba(0,0,0,.6);display:none}
.shade.on{display:block}
.sheet{position:fixed;left:0;right:0;bottom:0;z-index:21;max-width:620px;margin:0 auto;max-height:92vh;overflow-y:auto;background:var(--card);border-radius:22px 22px 0 0;border:1px solid var(--line);border-bottom:0;padding:8px 16px calc(16px + env(safe-area-inset-bottom));transform:translateY(105%);transition:transform .22s ease}
.sheet.on{transform:none}
.grab{width:40px;height:4px;border-radius:9px;background:#3a404b;margin:0 auto 12px}
.sheet h2{font-size:18px;margin:0 0 14px}
.acts{display:flex;gap:10px;margin-top:20px}.acts .btn{flex:1}
.toast{position:fixed;left:50%;top:calc(14px + env(safe-area-inset-top));transform:translate(-50%,-90px);z-index:30;background:#eef0f3;color:#0b0c0f;font-size:14px;font-weight:600;padding:10px 16px;border-radius:99px;transition:transform .2s;max-width:90vw;text-align:center}
.toast.on{transform:translate(-50%,0)}
@media(prefers-reduced-motion:reduce){*{transition:none!important}}
</style></head><body>
<header class=top><h1 id=ttl>Reminders</h1><p id=sub>Alfred &mdash; the reminder</p></header>
<main>

<section class="page on" id=p0>
 <div id=rems></div>
 <div class=sec>Counters</div>
 <div id=cnts></div>
 <button class="btn w" onclick=addCnt()>+ Add counter</button>
 <p class=hint style="margin:8px 6px 0">A counter has no alarm. It only counts presses of its button &mdash; for example how many times the baby peed today.</p>
</section>

<section class=page id=p1>
 <div class=sec>Home screen pages</div>
  <div class=card>
   <div class=seg id=pgm><button data-v=0>Page 1 only</button><button data-v=1>Page 2 only</button><button data-v=2>Both, in turn</button></div>
   <div id=pgX><label class=f>Seconds on each page</label><input type=number id=pgS min=2 max=3600 inputmode=numeric></div>
   <p class=hint>The home screen has two pages. Design each one below &mdash; for example the clock and the next reminder on page 1, and your room sensors on page 2.</p>
  </div>

  <div class=sec>Screen designer</div>
  <div class=card>
   <div class=seg id=dvw><button data-v=0 class=on>Page 1</button><button data-v=1>Page 2</button><button data-v=2>Alert</button></div>
   <p class=hint><b>Drag</b> an item on the screen to move it. In the list below, switch items on or off and tap one to resize or recolour it. An item that is off is not drawn at all.</p>
   <div class=devw id=devw><div class=dev id=dev></div></div>
   <div class=elbar><b id=elN></b><input type=color id=elC aria-label=Colour><input type=number id=elS min=8 max=240 inputmode=numeric aria-label="Size in pixels"><small>px</small></div>
   <input id=elT maxlength=19 placeholder="Label text" aria-label="Label text" style=margin-top:10px>
   <p class=hint id=elH></p>
   <div class=sec style="margin:16px 0 4px">On this screen</div>
   <div id=items></div>
   <div class=grid2 style=margin-top:12px><button class=btn onclick=hideAll()>Hide everything</button><button class=btn onclick=resetLay()>Reset to default</button></div>
  </div>

 <div class=sec>Doorbell</div>
 <div class=card>
  <div class=sw><div class=l><b>Doorbell</b><span id=doorh></span></div><button class=tg id=doorOn aria-label="Doorbell on or off"></button></div>
  <div id=doorX>
   <div class=sw style=margin-top:10px><div class=l><b>Doorbell sound</b><span>Turn off to only show the door screen, without any sound.</span></div><button class=tg id=doorSnd aria-label="Doorbell sound"></button></div>
   <label class=f>Doorbell volume &mdash; <b id=dvolV></b></label>
   <input type=range id=dvol min=0 max=100 step=1>
   <label class=f>How long the door screen stays on &mdash; seconds</label>
   <input type=number id=ring min=2 max=180 inputmode=numeric>
  </div>
 </div>

 <div class=sec>Temperature</div>
 <div class=card>
  <div class=seg id=tunit><button data-v=0>&deg;C</button><button data-v=1>&deg;F</button></div>
  <p class=hint id=tnow></p>
  <label class=f>Correction &mdash; degrees C added to the board sensor&rsquo;s reading</label>
  <input type=number id=tofs step=0.5 min=-30 max=30 inputmode=decimal>
  <button class="btn w" style=margin-top:10px onclick=calTemp()>Calibrate from a real thermometer</button>
  <p class=hint>The board has no room sensor, so this is the board&rsquo;s own temperature, which runs a few degrees warm. Calibrate it once against a thermometer. Move, resize or hide it in the screen designer above. Room sensors are set up on the Automation tab.</p>
 </div>

 <div class=sec>Reminders</div>
 <div class=card>
  <div class=sw><div class=l><b>Wake-up mode</b><span>Shows &ldquo;Awake?&rdquo; until you tap; the day&rsquo;s reminders then shift to start from your wake time.</span></div><button class=tg id=wake></button></div>
 </div>
</section>

<section class=page id=p2>
 <div class=sec>Sleep schedule</div>
 <div class=card>
  <div id=wins></div>
  <button class="btn w" style=margin-top:10px onclick=addWin()>+ Add time window</button>
  <p class=hint><b>On</b> = screen on &middot; <b>Display off</b> = dark, still catches rings, alerts and taps &middot; <b>Deep sleep</b> = lowest power, wakes only for a timed reminder. Hours not covered stay On. On USB power the device never sleeps.</p>
 </div>
 <div class=sec>Low battery</div>
 <div class=card>
  <div class=two>
   <div><label class=f>Display off below %</label><input type=number id=boff min=0 max=100 inputmode=numeric></div>
   <div><label class=f>Deep sleep below %</label><input type=number id=bdeep min=0 max=100 inputmode=numeric></div>
  </div>
  <p class=hint>0 = off. On battery &ldquo;deep sleep&rdquo; is a light sleep that keeps the clock and reminders alive.</p>
 </div>
 <div class=sec>Wi-Fi</div>
 <div class=card>
  <select id=wifi><option value=0>Always on &mdash; this page always reachable</option><option value=1>Sync time at boot, then off &mdash; saves power</option></select>
  <p class=hint>With &ldquo;sync then off&rdquo; reminders and the doorbell still work; this page is reachable for about a minute after boot or after a save.</p>
 </div>
</section>

<section class=page id=p3>
 <div class=sec>Sounds</div>
 <div class=card>
  <input type=file id=f accept="audio/*,.wav,.mp3,.m4a,.ogg">
  <button class="btn w" style=margin-top:10px onclick=upSound()>Upload sound</button>
  <p class=hint>Any audio file works &mdash; it is converted to the device&rsquo;s format (16&nbsp;kHz mono WAV) in your browser before upload.</p>
  <div id=sounds style=margin-top:10px></div>
 </div>
 <div class=sec>Icon images</div>
 <div class=card>
  <input type=file id=img accept="image/*">
  <button class="btn w" style=margin-top:10px onclick=upImg()>Upload image</button>
  <p class=hint>PNG or JPG &mdash; resized in your browser, then selectable as a reminder icon.</p>
  <div id=images style=margin-top:10px></div>
 </div>
</section>

<section class=page id=p4>
 <div class=sec>Tap to dismiss</div>
 <div class=card>
  <input type=range id=tap min=0.2 max=1.5 step=0.01>
  <p class=hint>Sensitivity: <b id=tapv></b> &middot; live tap force: <b id=jerk style=color:var(--acc)>0.00</b> g. Tap the device and set the slider just below your peak; left = lighter tap.</p>
 </div>
 <div class=sec>Actions</div>
 <div class=grid2>
  <button class=btn onclick=act('test')>Test alert</button>
  <button class=btn onclick=act('reboot')>Reboot</button>
  <button class=btn onclick=act('sleep')>Deep sleep test</button>
  <button class="btn d" onclick=act('wifireset')>Reset Wi-Fi</button>
 </div>
 <p class=hint style="margin:8px 6px 0">Reset Wi-Fi forgets the network and reopens the &ldquo;Alfred-Setup&rdquo; hotspot.</p>
 <div class=sec>Doorbell ring log <button onclick=loadRings() style="color:var(--acc);font-weight:700;margin-left:8px">Refresh</button></div>
 <div class=card id=ringlog></div>
</section>

<section class=page id=p5>
 <div class=sec>Smart bulbs &mdash; WiZ</div>
 <div class=card>
  <div id=bulbs></div>
  <button class="btn p w" style=margin-top:12px id=scanB onclick=scanBulbs()>Scan for WiZ bulbs</button>
  <div id=found style=margin-top:6px></div>
  <label class=f>Or add one by its IP address</label>
  <div class=addr><input id=bIp placeholder="192.168.1.60" inputmode=decimal aria-label="Bulb IP address"><button class=btn onclick=addBulbIp()>Add</button></div>
  <p class=hint>Use <b>On</b> / <b>Off</b> to check you have the right bulb, give it a name, then press <b>Save</b>. Colour, white and brightness act on the bulb straight away.</p>
 </div>
 <div class=sec>Buttons</div>
 <div class=card>
  <div id=btns></div>
  <button class="btn p w" style=margin-top:12px id=findB onclick=findBtn()>Search for a button</button>
  <div id=heard style=margin-top:6px></div>
  <label class=f>Or add one by its MAC address</label>
  <div class=addr><input id=bMac placeholder="a1b2c3d4e5f6" autocapitalize=off autocomplete=off spellcheck=false aria-label="Button MAC address"><button class=btn onclick=addBtnMac()>Add</button></div>
  <p class=hint>A button is a small battery ESP32 running the <b>AlfredButton</b> sketch. Press <b>Search</b>, then press the button: it shows up here to add. Then pick it in a reminder as its <b>Done button</b>, or in a counter.</p>
 </div>
 <div class=sec>Room sensors</div>
 <div class=card>
  <div id=sens></div>
  <label class=f>Sensor used for the display&rsquo;s Temperature item</label>
  <select id=tsrc></select>
  <div class=sw style=margin-top:12px><div class=l><b>Show humidity</b><span>Adds the humidity after each sensor&rsquo;s temperature.</span></div><button class=tg id=shum aria-label="Show humidity"></button></div>
  <p class=hint>A room sensor is an ESP-01S with a DHT11 running the <b>AlfredSensor</b> sketch. Power it and it appears here by itself, and this list refreshes on its own. Give it a name, and switch on <b>On the display</b> to get a movable line for it in the screen designer (up to 4). The others are only watched here.</p>
 </div>

 <div class=sec>Sensor update</div>
 <div class=card>
  <label class=f>Address of the new sensor firmware (.bin) on your server</label>
  <input id=otaU maxlength=120 placeholder="http://192.168.1.10/AlfredSensor.bin" inputmode=url autocapitalize=off autocomplete=off spellcheck=false>
  <button class="btn w" style=margin-top:10px onclick=otaAll()>Update every sensor</button>
  <p class=hint>Alfred sends the sensor your Wi-Fi name and password (encrypted) and this address. The sensor joins Wi-Fi, downloads the file, restarts, and the progress shows in the list above. The address must start with <b>http://</b> and be reachable from your Wi-Fi.</p>
 </div>

 <div class=sec>Signing key</div>
 <div class=card>
  <input id=wkey maxlength=32 placeholder="32 letters and digits, or leave empty" autocapitalize=off autocomplete=off spellcheck=false aria-label="WiZ signing key">
  <p class=hint id=wkeyH></p>
  <p class=hint>Only needed if a bulb shows <b>Refused</b>. Bulbs with newer software obey only signed commands. Either allow all local control in the WiZ app&rsquo;s security settings, or paste your home&rsquo;s <b>udp_signing_key</b> here (from the WiZ app&rsquo;s local-integration export) and press Save.</p>
 </div>
 <div class=sec>Using them</div>
 <div class=card>
  <p class=hint style=margin:0>Open a reminder on the <b>Reminders</b> tab and look for <b>Smart bulbs</b>: choose Turn on or Turn off, pick which bulbs, and how many minutes later they switch back.</p>
  <p class=hint>The bulbs must be on the same Wi-Fi as Alfred, with <b>Allow local communication</b> turned on in the WiZ app (Settings &rarr; Security). Alfred talks to them directly &mdash; no cloud. WiZ smart plugs work the same way.</p>
  <p class=hint>Alfred needs Wi-Fi to reach a bulb. With Power &rarr; Wi-Fi set to &ldquo;sync then off&rdquo; it reconnects for a moment when a reminder fires, which takes a few seconds.</p>
 </div>
</section>
</main>

<button class="fab on" id=fab onclick=addRem() aria-label="Add reminder">+</button>
<div class=save id=save><span>Unsaved changes</span><button class="btn p" onclick=saveAll()>Save</button></div>

<nav class=tabs id=tabs>
 <button class=on><svg viewBox="0 0 24 24"><path d="M6 9a6 6 0 1 1 12 0c0 6 2 7 2 7H4s2-1 2-7M10 20a2 2 0 0 0 4 0"/></svg>Reminders</button>
 <button><svg viewBox="0 0 24 24"><rect x="6" y="3" width="12" height="18" rx="3"/><path d="M10 8h4M10 16h4"/></svg>Display</button>
 <button><svg viewBox="0 0 24 24"><path d="M20 14A8 8 0 1 1 10 4a6.5 6.5 0 0 0 10 10z"/></svg>Power</button>
 <button><svg viewBox="0 0 24 24"><path d="M9 18V6l10-2v12"/><circle cx="6.5" cy="18" r="2.5"/><circle cx="16.5" cy="16" r="2.5"/></svg>Media</button>
 <button><svg viewBox="0 0 24 24"><path d="M4 7h10M18 7h2M4 17h2M10 17h10"/><circle cx="16" cy="7" r="2"/><circle cx="8" cy="17" r="2"/></svg>Device</button>
 <button><svg viewBox="0 0 24 24"><path d="M9 18h6M10 21h4M12 3a6 6 0 0 0-4 10.4c.7.7 1 1.6 1 2.6h6c0-1 .3-1.9 1-2.6A6 6 0 0 0 12 3z"/></svg>Automation</button>
</nav>

<div class=shade id=shade onclick=closeSheet()></div>
<div class=sheet id=sheet>
 <div class=grab></div>
 <h2>Reminder</h2>
 <label class=f>Name</label><input id=eName maxlength=31>
 <div class=two>
  <div><label class=f>Time</label><input type=time id=eTime></div>
  <div><label class=f>Repeat</label><select id=eRep>
   <option value=0>Once a day</option><option value=15>Every 15 min</option><option value=30>Every 30 min</option>
   <option value=60>Every 1 hour</option><option value=120>Every 2 hours</option><option value=180>Every 3 hours</option>
   <option value=240>Every 4 hours</option><option value=360>Every 6 hours</option><option value=-1>Custom&hellip;</option></select></div>
 </div>
 <div class=two id=eRepX>
  <div id=eCusW><label class=f>Every &hellip; minutes</label><input type=number id=eCus min=1 max=1440 inputmode=numeric></div>
  <div><label class=f>Repeat until</label><select id=eUntilM><option value=0>A set time</option><option value=1>Forever (day &amp; night)</option></select>
   <input type=time id=eUntil style=margin-top:8px></div>
 </div>
 <label class=f>Alert</label>
 <div class=seg id=eSnd><button data-v=0>Keep ringing</button><button data-v=1>Ring once</button><button data-v=2>Silent</button></div>
 <p class=hint id=eSndH></p>
 <div class=sw style=margin-top:12px><div class=l><b>Wait for my tap</b><span id=eWaitH></span></div><button class=tg id=eWait></button></div>
 <div id=eSecsW><label class=f>Show on the display for</label><select id=eSecs>
  <option value=10>10 seconds</option><option value=20>20 seconds</option><option value=30>30 seconds</option><option value=60>1 minute</option>
  <option value=120>2 minutes</option><option value=180>3 minutes</option><option value=300>5 minutes</option></select></div>
 <div class=two>
  <div id=eSoundW><label class=f>Sound</label><select id=eSound></select></div>
  <div><label class=f>Icon</label><select id=eIcon></select></div>
 </div>
 <div id=eVolW><label class=f>Volume &mdash; <b id=eVolV></b></label><input type=range id=eVol min=0 max=100 step=1>
  <p class=hint>Around 75 is normal level. Higher boosts the sound, which can distort loud recordings; lower it if a sound crackles.</p></div>
 <label class=f>Smart bulbs</label>
 <div class=seg id=eBact><button data-v=0>Leave alone</button><button data-v=1>Turn on</button><button data-v=2>Turn off</button></div>
 <div id=eBulbW>
  <div class=bchips id=eBulbs></div>
  <div id=eLookW>
   <label class=f>Light</label>
   <div class=seg id=eBmode><button data-v=0>As it was</button><button data-v=1>White</button><button data-v=2>Colour</button></div>
   <div id=eBtempW><label class=f>White &mdash; warm to cool</label><input type=range class=warm id=eBtemp min=2200 max=6500 step=100></div>
   <div id=eBcolW><label class=f>Colour</label><input type=color id=eBcol></div>
   <label class=f>Brightness &mdash; <b id=eBdimV></b></label><input type=range id=eBdim min=0 max=100 step=5>
  </div>
  <label class=f id=eBminL></label>
  <input type=number id=eBmin min=0 max=1440 inputmode=numeric>
  <p class=hint id=eBulbH></p>
 </div>
 <label class=f>Done button</label>
 <select id=eBtn></select>
 <p class=hint>Press that button when the task is done: Alfred saves the time and shows it under the next reminder on the display. Without a button the display shows when this alarm last went off.</p>
 <div class=acts><button class="btn d" onclick=delRem()>Delete</button><button class=btn onclick=testRem()>Test</button><button class="btn p" onclick=closeSheet()>Done</button></div>
 <p class=hint style=text-align:center>Test shows this reminder on the device right now, exactly as set above &mdash; no need to save first.</p>
 <div class=sec>History &mdash; last 15 days</div>
 <div id=eHist></div>
</div>
<div class=sheet id=csheet>
 <div class=grab></div>
 <h2>Counter</h2>
 <label class=f>Name</label><input id=cName maxlength=23>
 <label class=f>Button that counts</label><select id=cBtn></select>
 <p class=hint id=cInfo></p>
 <div class=acts><button class="btn d" onclick=delCnt()>Delete</button><button class=btn onclick=plusCnt()>+1 now</button><button class="btn p" onclick=closeSheet()>Done</button></div>
 <div class=sec>History &mdash; last 15 days</div>
 <div id=cHist></div>
</div>
<div class=toast id=toast></div>

<script>
const $=id=>document.getElementById(id);
let S={reminders:[],power:[],btns:[],counters:[],bulbs:[],sens:[]},SOUNDS=[],ICONS=[],IMAGES=[],cur=-1,tab=0;
const TITLES=['Reminders','Display','Power','Media','Device','Automation · IoT'];
const MODES=['On','Display off','Deep sleep'];
const REPS=[0,15,30,60,120,180,240,360];
const esc=s=>String(s).replace(/[&<>"']/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]));
const pad=n=>('0'+n).slice(-2);
const m2t=m=>pad(Math.floor(m/60))+':'+pad(m%60);
const t2m=t=>{let p=(t||'0:0').split(':');return(+p[0])*60+(+p[1])};
const t12=m=>{let h=Math.floor(m/60);return[(h%12||12)+':'+pad(m%60),h<12?'AM':'PM']};
const repTxt=r=>!r?'Daily':r%60==0?'Every '+r/60+' h':'Every '+r+' min';
function toast(t){let e=$('toast');e.textContent=t;e.classList.add('on');clearTimeout(toast.t);toast.t=setTimeout(()=>e.classList.remove('on'),2400)}
function dirty(){$('save').classList.add('on')}
function post(u,b){return fetch(u,{method:'POST',headers:b?{'Content-Type':'application/json'}:{},body:b?JSON.stringify(b):null})}
function seg(el,v){[...el.children].forEach(b=>b.classList.toggle('on',b.dataset.v==v))}
function segOn(el,cb){el.onclick=e=>{let b=e.target.closest('button');if(!b)return;seg(el,b.dataset.v);cb(+b.dataset.v)}}

/* ---- tabs ---- */
[...$('tabs').children].forEach((b,i)=>b.onclick=()=>{tab=i;
 [...$('tabs').children].forEach((x,j)=>x.classList.toggle('on',i==j));
 for(let j=0;j<6;j++)$('p'+j).classList.toggle('on',i==j);
 $('ttl').textContent=TITLES[i];$('fab').classList.toggle('on',i==0);scrollTo(0,0);if(i==1)fitDev();if(i==4)loadRings();if(i==1)renderDev();if(i==5){bulbStatus();live()}});

/* ---- reminders ---- */
function renderRems(){let R=S.reminders,ix=R.map((r,i)=>i).sort((a,b)=>R[a].h*60+R[a].m-R[b].h*60-R[b].m);
 $('sub').textContent=R.length+' reminder'+(R.length==1?'':'s')+' on this device';
 $('rems').innerHTML=ix.length?ix.map(i=>{let r=R[i],t=t12(r.h*60+r.m),c='';
  c+=`<span class="chip${r.rep?' a':''}">${repTxt(r.rep)}${!r.rep?'':r.until==-2?', forever':' until '+t12(r.until<0?1439:r.until).join(' ')}</span>`;
  c+=`<span class=chip>${['Keeps ringing','Rings once','Silent'][r.snd]}</span>`;
  if(!r.wait)c+=`<span class=chip>On screen ${r.secs<60?r.secs+' s':r.secs/60+' min'}</span>`;
  if(r.lastDone)c+=`<span class="chip a">Done ${when(r.lastDone)}</span>`;else if(r.lastFire)c+=`<span class=chip>Last ${when(r.lastFire)}</span>`;
  if(r.bact&&r.bulbs)c+=`<span class="chip a">Bulb ${r.bact==1?'on':'off'}${r.bmin?' for '+r.bmin+' min':''}</span>`;
  return `<button class=rem onclick=openRem(${i})><div class=t>${t[0]}<small>${t[1]}</small></div><div class=b><div class=n>${esc(r.name||'Untitled')}</div><div class=chips>${c}</div></div><div class=chev>&rsaquo;</div></button>`}).join('')
  :'<div class=empty>No reminders yet.<br>Tap + to add your first one.</div>'}
function addRem(){if(S.reminders.length>=24){toast('Limit is 24 reminders');return}
 S.reminders.push({h:8,m:0,name:'New reminder',sound:'',icon:'',rep:0,until:-1,snd:0,wait:1,secs:30,vol:S.volume,bulbs:0,bact:0,bmin:0,bmode:0,bcol:0xFFB446,btemp:2700,bdim:0,id:0,btn:0});dirty();renderRems();openRem(S.reminders.length-1)}
function openRem(i){cur=i;let r=S.reminders[i];
 $('eName').value=r.name;$('eTime').value=pad(r.h)+':'+pad(r.m);
 $('eRep').value=REPS.includes(r.rep)?r.rep:-1;$('eCus').value=r.rep||45;
 $('eUntil').value=m2t(r.until<0?1439:r.until);$('eUntilM').value=r.until==-2?1:0;
 let sn=(r.sound||'').replace('/sounds/','');
 $('eSound').innerHTML='<option value="">Default chime</option>'+SOUNDS.map(x=>`<option${x==sn?' selected':''}>${esc(x)}</option>`).join('');
 $('eIcon').innerHTML=`<option value="">No image (big text)</option>`+ICONS.map(x=>`<option${x==r.icon?' selected':''}>${esc(x)}</option>`).join('');
 $('eSecs').value=[10,20,30,60,120,180,300].reduce((a,b)=>Math.abs(b-r.secs)<Math.abs(a-r.secs)?b:a);
 $('eVol').value=r.vol;$('eBtn').innerHTML=btnOpts(r.btn);loadHist(r.id,$('eHist'),remHist);
 $('eBmin').value=r.bmin;$('eBtemp').value=r.btemp;$('eBcol').value=hex(r.bcol);$('eBdim').value=r.bdim;
 sheetUI();$('shade').classList.add('on');$('sheet').classList.add('on')}
function sheetUI(){let r=S.reminders[cur];if(!r)return;
 $('eRepX').style.display=r.rep?'':'none';$('eUntil').style.display=r.until==-2?'none':'';$('eCusW').style.visibility=$('eRep').value==-1?'':'hidden';
 seg($('eSnd'),r.snd);$('eWait').classList.toggle('on',!!r.wait);
 $('eSoundW').style.visibility=r.snd==2?'hidden':'';
 $('eSndH').textContent=['Rings 10 s on, 10 s off until dismissed.','Plays the sound one time, then stays quiet.','No sound at all — the screen just shows the reminder.'][r.snd];
 $('eSecsW').style.display=r.wait?'none':'';$('eVolW').style.display=r.snd==2?'none':'';$('eVolV').textContent=r.vol+'%';
 $('eWaitH').textContent=r.wait?'Stays on the display until you tap the device.':'Leaves the display by itself — choose how long below.';
 seg($('eBact'),r.bact);$('eBulbW').style.display=r.bact?'':'none';let on=r.bact==1;
 $('eLookW').style.display=on?'':'none';seg($('eBmode'),r.bmode);$('eBtempW').style.display=r.bmode==1?'':'none';$('eBcolW').style.display=r.bmode==2?'':'none';$('eBdimV').textContent=r.bdim?r.bdim+'%':'as it was';
 $('eBulbs').innerHTML=S.bulbs.length?S.bulbs.map((b,i)=>`<button class="bchip${r.bulbs>>i&1?' on':''}" onclick=tbulb(${i})>${esc(b.name||'Bulb')}</button>`).join(''):'<span class=hint style=margin:0>No bulbs yet — add one on the Automation tab first.</span>';
 $('eBminL').textContent='Turn '+(on?'off':'on')+' again after … minutes (0 = leave '+(on?'on':'off')+')';
 $('eBulbH').textContent=!r.bulbs?'Tap the bulbs this reminder should switch.':'When this reminder fires the chosen bulbs turn '+(on?'on':'off')+(r.bmin?', then '+(on?'off':'on')+' again '+r.bmin+' min later.':' and stay that way.')+' Test switches them now'+(r.bmin?' and back after 10 seconds.':'.')}
function tbulb(i){let r=S.reminders[cur];if(r){r.bulbs^=1<<i;dirty();sheetUI()}}
function closeSheet(){$('shade').classList.remove('on');$('sheet').classList.remove('on');$('csheet').classList.remove('on');cur=-1;ccur=-1;renderRems();renderCnts()}
async function testRem(){let r=S.reminders[cur];if(!r)return;try{await post('/api/test',r);
 toast(r.wait?'On the device now — tap it to dismiss':'On the device now for '+(r.secs<60?r.secs+' s':r.secs/60+' min'))}catch(e){toast('Could not reach the device')}}
function delRem(){if(cur<0||!confirm('Delete this reminder?'))return;S.reminders.splice(cur,1);dirty();closeSheet()}
function ed(f){return e=>{let r=S.reminders[cur];if(!r)return;f(r,e.target.value);dirty();sheetUI()}}
$('eName').oninput=ed((r,v)=>r.name=v);
$('eTime').onchange=ed((r,v)=>{if(!v)return;let p=v.split(':');r.h=+p[0];r.m=+p[1]});
$('eRep').onchange=ed((r,v)=>{r.rep=v==-1?Math.max(1,+$('eCus').value||45):+v;if(r.rep&&r.until<0)r.until=1439});
$('eCus').oninput=ed((r,v)=>r.rep=Math.min(1440,Math.max(1,+v||1)));
$('eUntil').onchange=ed((r,v)=>{if(v)r.until=t2m(v)});
$('eUntilM').onchange=ed((r,v)=>r.until=v==1?-2:t2m($('eUntil').value||'23:59'));
$('eSound').onchange=ed((r,v)=>r.sound=v?'/sounds/'+v:'');
$('eIcon').onchange=ed((r,v)=>r.icon=v);
$('eSecs').onchange=ed((r,v)=>r.secs=+v);
$('eVol').oninput=ed((r,v)=>r.vol=+v);
$('eBtn').onchange=ed((r,v)=>r.btn=+v);
$('eBtemp').oninput=ed((r,v)=>r.btemp=+v);
$('eBcol').oninput=ed((r,v)=>r.bcol=parseInt(v.slice(1),16));
$('eBdim').oninput=ed((r,v)=>r.bdim=+v&&Math.max(10,+v));
segOn($('eBmode'),v=>{let r=S.reminders[cur];if(r){r.bmode=v;dirty();sheetUI()}});
$('eBmin').oninput=ed((r,v)=>r.bmin=Math.min(1440,Math.max(0,Math.round(+v)||0)));
segOn($('eBact'),v=>{let r=S.reminders[cur];if(r){r.bact=v;if(v&&!r.bulbs)r.bulbs=(1<<S.bulbs.length)-1;dirty();sheetUI()}});
segOn($('eSnd'),v=>{let r=S.reminders[cur];if(r){r.snd=v;dirty();sheetUI()}});
$('eWait').onclick=()=>{let r=S.reminders[cur];if(r){r.wait=r.wait?0:1;dirty();sheetUI()}};

/* ---- display ---- */
/* ---- temperature: board sensor + a correction the user calibrates once ---- */
let TRAW=null;
let SENS=[];
function curSens(){let m=S.tempSensor;if(m=='board')return null;let f=SENS.filter(x=>x.ago<300&&!x.nr);return (m?f.find(x=>x.mac==m):f.sort((a,b)=>a.ago-b.ago)[0])||null}
function tempTxt(){let cs=curSens();if(!cs&&S.tempSensor!='board')return 'NA';if(cs)return (S.tempUnit?Math.round(cs.t*9/5+32)+'°F':cs.t.toFixed(1)+'°C')+(S.showHum?'  '+Math.round(cs.h)+'%':'');
 if(TRAW==null)return '';let c=TRAW+(S.tempOfs||0);return S.tempUnit?Math.round(c*9/5+32)+'°F':c.toFixed(1)+'°C'}
function renderTemp(){seg($('tunit'),S.tempUnit||0);if(document.activeElement!=$('tofs'))$('tofs').value=S.tempOfs||0;
 $('tnow').textContent=curSens()?'Using the room sensor — the display shows '+tempTxt()+'. The correction below only applies to the board sensor.':S.tempSensor!='board'?'No room sensor is live, so the display shows NA. Choose "Board sensor" under Automation → Room sensors to show the thermometer inside Alfred instead.':TRAW==null?'No reading from the device yet.':'Board sensor reads '+TRAW.toFixed(1)+'°C now · the display shows '+tempTxt()}
function calTemp(){if(TRAW==null){toast('No reading from the device yet');return}
 let v=parseFloat(prompt('What is the real room temperature right now, in °C?'));if(isNaN(v))return;
 S.tempOfs=Math.max(-30,Math.min(30,Math.round((v-TRAW)*10)/10));dirty();renderTemp();renderDev()}

/* ---- screen designer: a live copy of the 240x280 device screen ---- */
/* each item = [centre x, top y, size px, shown, colour]; screens: home page 1, home page 2, alert */
/* items 0-7 are fixed; 8-11 are the four room-sensor lines (S.sens[].disp = 1..4) */
const CW=0xFFFFFF,CD=0x6E7686,CA=0x5AC8FA,SD=[0,1,2,3].map(k=>[120,124+18*k,14,0,CA]),NO=[0,1,2,3].map(()=>[0,0,14,0,0]);
const DEF=[[[108,40,48,1,CW],[120,100,16,1,CD],[56,150,14,1,CD],[64,166,104,1,0],[172,190,20,1,CW],[180,220,16,1,CD],[120,122,16,1,CA],[180,246,14,1,CD]].concat(SD),
 [[72,252,20,1,CW],[168,256,14,1,CD],[120,40,14,1,CD],[120,112,104,1,0],[108,56,48,1,CW],[120,222,20,1,CW],[40,44,14,1,CA],[120,242,14,1,CD]].concat(SD),
 [[0,0,14,0,0],[0,0,14,0,0],[120,4,14,1,CD],[120,28,196,1,0],[120,226,20,1,CW],[120,252,16,1,CW],[0,0,14,0,0],[0,0,14,0,0]].concat(NO)];
const ELN=['Current time','Date','Label','Event image','Event time','Event name','Temperature','Last done / last alarm'],ALN={2:'Top label',3:'Alert image',4:'Alert time',5:'Alert name'};
let view=0,sel=0,drag=null,K=1;
const lay=()=>S.layout[view];
const hex=c=>'#'+('00000'+(c>>>0).toString(16)).slice(-6);
const fmtT=c=>S.tempUnit?Math.round(c*9/5+32)+'°F':c.toFixed(1)+'°C';
const slotS=k=>(S.sens||[]).find(x=>x.disp==k+1);
const items=()=>view==2?[2,3,4,5]:[0,1,2,3,4,5,6,7].concat([0,1,2,3].filter(slotS).map(k=>8+k));
const elName=i=>view==2?ALN[i]:i<8?ELN[i]:'Sensor · '+(slotS(i-8).name||slotS(i-8).mac);
function sensTxt(c){let x=SENS.find(v=>v.mac==c.mac&&v.ago<300&&!v.nr);return (c.name?c.name+'  ':'')+(x?fmtT(x.t)+(S.showHum?'  '+Math.round(x.h)+'%':''):'NA')}
function timeEl(e,d,ap){let b=e[2]>=36;return `${d}<i style="font-size:${b?20:14}px;margin-left:${b?6:4}px;bottom:${b?Math.floor(e[2]/5):Math.floor(e[2]/12)}px">${ap}</i>`}
function renderDev(){let L=lay(),h='',IT=items();if(!IT.includes(sel))sel=IT[0];
 const el=(i,cls,st,inner)=>L[i][3]?`<div class="el ${cls}${i==sel?' sel':''}" data-i=${i} style="left:${L[i][0]}px;top:${L[i][1]}px;${st}">${inner}</div>`:'';
 const tx=i=>`font-size:${L[i][2]}px;color:${hex(L[i][4])}`;
 const blk=i=>`;width:${Math.max(48,2*Math.min(L[i][0],240-L[i][0])-8)}px;text-align:center;overflow:hidden;text-overflow:ellipsis`;
 const img=el(3,'ic',`width:${L[3][2]}px;height:${L[3][2]}px;border-radius:${Math.round(L[3][2]/5)}px`,'image');
 if(view<2){h+='<div class=fx style="left:0;right:0;top:6px;text-align:center">192.168.1.20</div><div class=fx style="right:10px;top:8px;color:#6e7686">82%</div>';
  h+=el(0,'',tx(0),timeEl(L[0],'8:30','AM'))+el(1,'',tx(1),'Fri, 04 Dec')+el(2,'',tx(2)+';letter-spacing:3px',esc(S.hdr))+img;
  h+=el(4,'',tx(4),timeEl(L[4],'10:30','AM'))+el(5,'',tx(5)+blk(5),'Breakfast')+el(6,'',tx(6),tempTxt()||'24.5°C')+el(7,'',tx(7),'Done 8:05 AM');
  [0,1,2,3].forEach(k=>{let c=slotS(k);if(c)h+=el(8+k,'',tx(8+k),esc(sensTxt(c)))});
 }else{h+='<div class=fx style="inset:0;border:2px solid #f2c14e;border-radius:34px"></div>';
  h+=el(2,'',tx(2)+';letter-spacing:4px','REMINDER')+img+el(4,'',`font-size:${L[4][2]}px;color:#f2c14e`,'10:30 AM')+el(5,'',tx(5)+blk(5)+';white-space:normal','Breakfast')}
 $('dev').innerHTML=h;
 $('items').innerHTML=IT.map(i=>`<div class="it${i==sel?' sel':''}${L[i][3]?'':' off'}" onclick="pick(${i})"><span>${esc(elName(i))}</span><button class="tg${L[i][3]?' on':''}" onclick="event.stopPropagation();tgl(${i})" aria-label="Show or hide ${esc(elName(i))}"></button></div>`).join('');
 let e=L[sel],isImg=sel==3;
 $('elN').textContent=elName(sel);if(document.activeElement!=$('elS'))$('elS').value=e[2];
 $('elC').style.display=isImg||(view==2&&sel==4)?'none':'';$('elC').value=hex(e[4]);
 $('elT').style.display=view<2&&sel==2?'':'none';if(document.activeElement!=$('elT'))$('elT').value=S.hdr;
 $('elH').textContent=(e[3]?'Position '+e[0]+', '+e[1]:'Hidden — switch it on in the list below')+(view==2&&sel==4?' · uses each reminder’s own colour':'')}
function fitDev(){let w=$('devw').parentNode.clientWidth-28;if(w<=0)return;K=Math.min(1.3,w/240);$('dev').style.transform='scale('+K+')';$('devw').style.width=240*K+'px';$('devw').style.height=280*K+'px'}
function pick(i){sel=i;renderDev()}
function tgl(i){let L=lay()[i];L[3]=L[3]?0:1;sel=i;dirty();renderDev()}
function hideAll(){items().forEach(i=>lay()[i][3]=0);dirty();renderDev()}
segOn($('dvw'),v=>{view=v;sel=v==2?3:0;renderDev()});
segOn($('tunit'),v=>{S.tempUnit=v;dirty();renderTemp();renderDev();renderSens()});
$('tofs').oninput=e=>{let v=parseFloat(e.target.value);if(isNaN(v))return;S.tempOfs=Math.max(-30,Math.min(30,v));dirty();renderTemp();renderDev()};
$('dvol').oninput=e=>{S.volume=+e.target.value;$('dvolV').textContent=S.volume+'%';dirty()};
$('elS').oninput=e=>{let v=Math.round(+e.target.value);if(!(v>=8))return;lay()[sel][2]=Math.min(240,v);dirty();renderDev()};
$('elS').onblur=()=>{$('elS').value=lay()[sel][2]};
$('elC').oninput=e=>{lay()[sel][4]=parseInt(e.target.value.slice(1),16);dirty();renderDev()};
$('elT').oninput=e=>{S.hdr=e.target.value;dirty();renderDev()};
function resetLay(){if(!confirm('Put this screen back to its default layout?'))return;let d=JSON.parse(JSON.stringify(DEF[view]));if(view<2)[8,9,10,11].forEach(i=>d[i][3]=lay()[i][3]);S.layout[view]=d;dirty();renderDev()}
$('dev').onpointerdown=e=>{let x=e.target.closest('.el');if(!x)return;sel=+x.dataset.i;let L=lay()[sel];drag={x:e.clientX,y:e.clientY,ox:L[0],oy:L[1]};try{$('dev').setPointerCapture(e.pointerId)}catch(_){}renderDev();e.preventDefault()};
$('dev').onpointermove=e=>{if(!drag)return;let L=lay()[sel],nx=Math.round(drag.ox+(e.clientX-drag.x)/K),ny=Math.round(drag.oy+(e.clientY-drag.y)/K);
 if(Math.abs(nx-120)<5)nx=120;L[0]=Math.min(240,Math.max(0,nx));L[1]=Math.min(268,Math.max(0,ny));dirty();renderDev()};
$('dev').onpointerup=$('dev').onpointercancel=()=>{drag=null};
/* ---- home screen pages ---- */
function renderPages(){let m=S.pageSecs>0?2:(S.theme||0);seg($('pgm'),m);$('pgX').style.display=m==2?'':'none';if(document.activeElement!=$('pgS'))$('pgS').value=S.pageSecs||8}
segOn($('pgm'),v=>{if(v==2){S.pageSecs=S.pageSecs||8;S.theme=0}else{S.pageSecs=0;S.theme=v}dirty();renderPages()});
$('pgS').oninput=e=>{let v=Math.round(+e.target.value);if(v>=2){S.pageSecs=Math.min(3600,v);dirty()}};
addEventListener('resize',()=>{fitDev()});
function renderDisp(){fitDev();renderDev();renderTemp();$('dvol').value=S.volume;$('dvolV').textContent=S.volume+'%';renderPages();
 let d=S.doorbell||0;$('doorOn').classList.toggle('on',d!=2);$('doorSnd').classList.toggle('on',d==0);$('doorX').style.display=d==2?'none':'';
 $('wake').classList.toggle('on',!!S.wakeMode);
 $('doorh').textContent=d==2?'Off — button presses are ignored completely.':'On — the door screen appears when someone presses the button.'}
$('doorOn').onclick=()=>{S.doorbell=S.doorbell==2?0:2;dirty();renderDisp()};
$('doorSnd').onclick=()=>{S.doorbell=S.doorbell==0?1:0;dirty();renderDisp()};
$('wake').onclick=()=>{S.wakeMode=S.wakeMode?0:1;dirty();renderDisp()};
function num(id,key){$(id).oninput=e=>{S[key]=+e.target.value;dirty()}}
num('ring','ringSecs');num('boff','battOff');num('bdeep','battDeep');
$('wifi').onchange=e=>{S.wifiMode=+e.target.value;dirty()};
$('tap').oninput=e=>{S.tapG=+e.target.value;$('tapv').textContent=S.tapG.toFixed(2)+' g';dirty()};

/* ---- power windows ---- */
function renderWins(){$('wins').innerHTML=S.power.length?S.power.map((w,i)=>`<div class=win>
 <div><label class=f>From</label><input type=time value=${m2t(w.s)} onchange="wset(${i},'s',t2m(this.value))"></div>
 <div><label class=f>To</label><input type=time value=${m2t(w.e)} onchange="wset(${i},'e',t2m(this.value))"></div>
 <div class=m><select onchange="wset(${i},'m',+this.value)">${MODES.map((x,j)=>`<option value=${j}${j==w.m?' selected':''}>${x}</option>`).join('')}</select>
 <button class=x onclick=delWin(${i}) aria-label=Remove>&#10005;</button></div></div>`).join(''):'<div class=empty style=padding:8px>Screen is always on.</div>'}
function wset(i,k,v){S.power[i][k]=v;dirty()}
function addWin(){if(S.power.length>=12){toast('Limit is 12 windows');return}S.power.push({s:1320,e:480,m:1});dirty();renderWins()}
function delWin(i){S.power.splice(i,1);dirty();renderWins()}

/* ---- media ---- */
function fileRow(n,t){return `<div class=li><span>${esc(n)}</span><button class=x data-t="${t}" data-n="${esc(n)}" onclick="delFile(this.dataset.t,this.dataset.n)" aria-label=Delete>&#10005;</button></div>`}
function renderMedia(){$('sounds').innerHTML=SOUNDS.length?SOUNDS.map(x=>fileRow(x,'sound')).join(''):'<p class=hint>No sounds uploaded yet.</p>';
 $('images').innerHTML=IMAGES.length?IMAGES.map(x=>fileRow(x,'image')).join(''):'<p class=hint>No images uploaded yet.</p>'}
async function delFile(t,n){if(!confirm('Delete '+n+' from the device?'))return;await post('/api/delete',{type:t,file:n});refreshFiles()}
async function refreshFiles(){let s=await(await fetch('/api/state')).json();SOUNDS=s.sounds||[];ICONS=s.icons||[];IMAGES=s.images||[];renderMedia()}
/* any audio the browser can decode (wav, mp3, m4a, ogg…) -> 16 kHz mono 16-bit WAV, the format the device plays */
async function toWav16(f){let AC=window.AudioContext||window.webkitAudioContext,OC=window.OfflineAudioContext||window.webkitOfflineAudioContext;
 let ac=new AC(),src=await ac.decodeAudioData(await f.arrayBuffer());ac.close();
 let oc=new OC(1,Math.max(1,Math.ceil(src.duration*16000)),16000),n=oc.createBufferSource();n.buffer=src;n.connect(oc.destination);n.start();
 let d=(await oc.startRendering()).getChannelData(0),v=new DataView(new ArrayBuffer(44+d.length*2)),w=(o,t)=>{for(let i=0;i<t.length;i++)v.setUint8(o+i,t.charCodeAt(i))};
 w(0,'RIFF');v.setUint32(4,36+d.length*2,true);w(8,'WAVEfmt ');v.setUint32(16,16,true);v.setUint16(20,1,true);v.setUint16(22,1,true);
 v.setUint32(24,16000,true);v.setUint32(28,32000,true);v.setUint16(32,2,true);v.setUint16(34,16,true);w(36,'data');v.setUint32(40,d.length*2,true);
 for(let i=0;i<d.length;i++){let x=Math.max(-1,Math.min(1,d[i]));v.setInt16(44+i*2,x<0?x*32768:x*32767,true)}
 return new Blob([v],{type:'audio/wav'})}
async function upSound(){let f=$('f').files[0];if(!f){toast('Choose a file first');return}
 let name=(f.name.replace(/\.[^.]+$/,'').replace(/[^a-z0-9_-]/gi,'')||'sound').slice(0,24)+'.wav',body=f;
 toast('Converting…');try{body=await toWav16(f)}catch(e){name=f.name}
 let fd=new FormData();fd.append('f',body,name);toast('Uploading…');await fetch('/api/upload',{method:'POST',body:fd});$('f').value='';await refreshFiles();toast('Sound uploaded')}
async function upImg(){let f=$('img').files[0];if(!f){toast('Choose an image first');return}
 let nm=(f.name.replace(/\.[^.]+$/,'').replace(/[^a-z0-9]/gi,'')||'img').slice(0,24);
 let bm=await createImageBitmap(f);toast('Converting…');
 for(let a of [[196,''],[104,'_h']]){let sz=a[0];
  let c=document.createElement('canvas');c.width=c.height=sz;let x=c.getContext('2d');
  x.fillStyle='#000';x.fillRect(0,0,sz,sz);
  let s=Math.min(sz/bm.width,sz/bm.height),w=bm.width*s,h=bm.height*s;
  x.drawImage(bm,(sz-w)/2,(sz-h)/2,w,h);let d=x.getImageData(0,0,sz,sz).data;
  let hdr=(4|(sz<<10)|(sz<<21))>>>0;let buf=new Uint8Array(4+sz*sz*2);
  buf[0]=hdr&255;buf[1]=(hdr>>>8)&255;buf[2]=(hdr>>>16)&255;buf[3]=(hdr>>>24)&255;let o=4;
  for(let i=0;i<sz*sz;i++){let v=((d[i*4]&0xF8)<<8)|((d[i*4+1]&0xFC)<<3)|(d[i*4+2]>>3);buf[o++]=v&255;buf[o++]=v>>8}
  let fd=new FormData();fd.append('f',new Blob([buf]),nm+a[1]+'.bin');
  await fetch('/api/upload',{method:'POST',body:fd})}
 $('img').value='';await refreshFiles();toast('Image added: '+nm+'.bin')}

/* ---- history (15 days, kept on the device) ---- */
const dfmt=ts=>new Date(ts*1000).toLocaleDateString(undefined,{weekday:'short',day:'numeric',month:'short'});
const tfmt=ts=>{let d=new Date(ts*1000);return t12(d.getHours()*60+d.getMinutes()).join(' ')};
const when=ts=>(new Date(ts*1000).toDateString()==new Date().toDateString()?'':dfmt(ts)+', ')+tfmt(ts);
function byDay(h){let o=[];h.forEach(e=>{let k=dfmt(e[0]);if(!o.length||o[o.length-1][0]!=k)o.push([k,[]]);o[o.length-1][1].push(e)});return o}
const remHist=h=>h.length?byDay(h).map(d=>`<div class=hd>${d[0]}</div>`+d[1].map(e=>`<div class=li><span>${tfmt(e[0])}</span><b class=${e[1]==1?'ok':'dimb'}>${e[1]==1?'Done':'Alarm'}</b></div>`).join('')).join(''):'<p class=hint>Nothing recorded yet.</p>';
const cntHist=h=>h.length?byDay(h).map(d=>`<div class=hd>${d[0]}<b>${d[1].length}</b></div><p class=hint style="margin:2px 0 8px">${d[1].map(e=>tfmt(e[0])).reverse().join(' · ')}</p>`).join(''):'<p class=hint>No presses recorded yet.</p>';
async function loadHist(id,el,fmt){if(!id){el.innerHTML='<p class=hint>Press Save first — the history starts after that.</p>';return}
 el.innerHTML='<p class=hint>Loading…</p>';try{let j=await(await fetch('/api/history?id='+id)).json();el.innerHTML=fmt(j.h||[])}catch(e){el.innerHTML='<p class=hint>Could not load the history.</p>'}}

/* ---- counters: no alarm, just count presses of a button ---- */
let ccur=-1;
const btnOpts=v=>'<option value=0>No button</option>'+S.btns.map((b,i)=>`<option value=${i+1}${v==i+1?' selected':''}>${esc(b.name||'Button '+(i+1))}</option>`).join('');
function renderCnts(){$('cnts').innerHTML=S.counters.length?S.counters.map((c,i)=>`<button class=rem onclick=openCnt(${i})><div class=t>${c.today||0}<small>TODAY</small></div><div class=b><div class=n>${esc(c.name||'Counter')}</div><div class=chips><span class="chip${c.btn&&S.btns[c.btn-1]?' a':''}">${c.btn&&S.btns[c.btn-1]?esc(S.btns[c.btn-1].name||'Button'):'No button yet'}</span>${c.last?`<span class=chip>Last ${when(c.last)}</span>`:''}</div></div><div class=chev>&rsaquo;</div></button>`).join(''):'<div class=empty style=padding:10px>No counters yet.</div>'}
function addCnt(){if(S.counters.length>=8){toast('Limit is 8 counters');return}S.counters.push({id:0,name:'New counter',btn:0,today:0,last:0});dirty();renderCnts();openCnt(S.counters.length-1)}
function openCnt(i){ccur=i;let c=S.counters[i];$('cName').value=c.name;$('cBtn').innerHTML=btnOpts(c.btn);cntUI();loadHist(c.id,$('cHist'),cntHist);$('shade').classList.add('on');$('csheet').classList.add('on')}
function cntUI(){let c=S.counters[ccur];if(!c)return;$('cInfo').textContent=(S.btns.length?'':'Add a button on the Automation tab first. ')+'Every press of the button adds one. Today: '+(c.today||0)+'.'}
$('cName').oninput=e=>{let c=S.counters[ccur];if(c){c.name=e.target.value;dirty()}};
$('cBtn').onchange=e=>{let c=S.counters[ccur];if(c){c.btn=+e.target.value;dirty()}};
function delCnt(){if(ccur<0||!confirm('Delete this counter?'))return;S.counters.splice(ccur,1);dirty();closeSheet()}
async function plusCnt(){let c=S.counters[ccur];if(!c)return;if(!c.id){toast('Press Save first, then count');return}
 try{let r=await post('/api/count',{id:c.id});if(!r.ok)throw 0;c.today=(c.today||0)+1;c.last=Date.now()/1000|0;cntUI();loadHist(c.id,$('cHist'),cntHist);toast('Counted')}catch(e){toast('Could not count — save first, and check the device is reachable')}}

/* ---- buttons: battery ESP32s that send a press over ESP-NOW; a reminder / counter keeps 1 + the index here ---- */
let HEARD=null,findT=null;
function renderBtns(){$('btns').innerHTML=S.btns.length?S.btns.map((b,i)=>`<div class=bulb><div class=bh><input value="${esc(b.name)}" maxlength=19 aria-label="Button name" oninput="bnName(${i},this.value)"><button class=x onclick=delBtn(${i}) aria-label="Remove button">&#10005;</button></div><div class=bf><span>${esc(b.mac)}</span></div></div>`).join(''):'<div class=empty style=padding:8px>No buttons added yet.</div>';renderHeard()}
function renderHeard(){if(HEARD==null){$('heard').innerHTML='';return}let N=HEARD.filter(h=>!S.btns.some(b=>b.mac==h.mac));
 $('heard').innerHTML=N.length?N.map(h=>`<div class=li><span>Button ${esc(h.mac)} · pressed ${h.ago} s ago</span><button class="btn p" data-mac="${esc(h.mac)}" onclick="addBtn(this.dataset.mac)">Add</button></div>`).join(''):`<p class=hint>${findT?'Listening — press the button now.':'No new button heard. Press Search, then press the button.'}</p>`}
function bnName(i,v){S.btns[i].name=v;dirty()}
function addBtn(mac){mac=(mac||'').toLowerCase().replace(/[^0-9a-f]/g,'');if(mac.length!=12){toast('A MAC address has 12 characters, like a1b2c3d4e5f6');return}
 if(S.btns.some(b=>b.mac==mac)){toast('That button is already in the list');return}if(S.btns.length>=8){toast('Limit is 8 buttons');return}
 S.btns.push({name:'Button '+(S.btns.length+1),mac:mac});dirty();renderBtns();toast('Added — name it, then press Save')}
function addBtnMac(){let v=$('bMac').value;$('bMac').value='';addBtn(v)}
function delBtn(i){if(!confirm('Remove '+(S.btns[i].name||'this button')+'?'))return;S.btns.splice(i,1);
 let fx=o=>{if(o.btn==i+1)o.btn=0;else if(o.btn>i+1)o.btn--};S.reminders.forEach(fx);S.counters.forEach(fx);dirty();renderBtns();renderCnts()}
function findBtn(){if(findT)return;let n=0,b=$('findB');b.textContent='Listening — press the button…';HEARD=[];
 findT=setInterval(async()=>{try{HEARD=(await(await fetch('/api/btn/heard')).json()).filter(h=>h.ago<60)}catch(e){}
  if(++n>=30){clearInterval(findT);findT=null;b.textContent='Search for a button'}renderHeard()},1000);renderHeard()}

/* ---- room sensors (ESP-01S + DHT11 over ESP-NOW): S.sens = named / on-display ones, SENS = heard live ---- */
const OTAT={1:'joining Wi-Fi…',2:'downloading',3:'done — the sensor restarted on the new firmware',4:'failed',9:'sending the command…'};
const OTAE={'-100':'the sensor did not answer','-101':'no confirmation came back from the sensor','-102':'the address must start with http://','-103':'the sensor could not join Wi-Fi','-104':'the server had no file to give'};
const otaBusy=()=>SENS.some(x=>x.ota&&(x.ota.p==1||x.ota.p==2||x.ota.p==9));
function scfg(mac,make){let c=S.sens.find(x=>x.mac==mac);if(!c&&make){if(S.sens.length>=8){toast('Limit is 8 sensors');return null}c={name:'',mac:mac,disp:0};S.sens.push(c)}return c}
function renderSens(){let A=S.sens.map(c=>({c:c,l:SENS.find(x=>x.mac==c.mac)}));SENS.forEach(x=>{if(!S.sens.some(c=>c.mac==x.mac))A.push({c:null,l:x})});
 $('sens').innerHTML=A.length?A.map(({c,l})=>{let mac=(c||l).mac,o=l&&l.ota,
   st=!l?'not heard since Alfred started':l.ago<300?'heard '+l.ago+' s ago':'silent for '+Math.round(l.ago/60)+' min',
   val=!l?'':l.nr?'DHT11 not answering':fmtT(l.t)+' · '+Math.round(l.h)+'%';
  return `<div class=bulb><div class=bh><input value="${esc(c?c.name:'')}" maxlength=15 placeholder="Name, e.g. Bedroom" aria-label="Sensor name" oninput="snName('${mac}',this.value)"><b style=white-space:nowrap>${val}</b>${c?`<button class=x onclick="snDel('${mac}')" aria-label="Forget this sensor">&#10005;</button>`:''}</div>
  <p class=hint>${mac}${l&&l.fw?' · firmware '+(l.fw/100).toFixed(2):''} · ${st}</p>
  <div class=sw style=margin-top:6px><div class=l><b>On the display</b></div><button class="tg${c&&c.disp?' on':''}" onclick="snDisp('${mac}')" aria-label="Show on the display"></button></div>
  ${o?`<p class=hint>Update: ${OTAT[o.p]||''}${o.p==2?' '+o.pct+'%':''}${o.p==4?' — '+(OTAE[o.err]||'error '+o.err):''}</p>`+(o.p==4?'':`<div class=pb><i style="width:${o.p==3?100:o.p==2?Math.max(3,o.pct):2}%"></i></div>`):''}
  ${l&&l.fw?`<button class="btn w" style=margin-top:10px onclick="otaGo(['${mac}'])">Update this sensor</button>`:''}</div>`}).join(''):'<div class=empty style=padding:8px>No sensor heard yet.</div>';
 let m=S.tempSensor||'',nm=x=>(scfg(x)||{}).name||'Sensor '+x,o=[['','Automatic — the freshest room sensor (NA when none is live)'],['board','Board sensor (inside Alfred, runs warm)']].concat(A.map(a=>[(a.c||a.l).mac,nm((a.c||a.l).mac)]));
 if(m&&!o.some(x=>x[0]==m))o.push([m,nm(m)+' (not heard)']);
 if(document.activeElement!=$('tsrc'))$('tsrc').innerHTML=o.map(x=>`<option value="${esc(x[0])}"${x[0]==m?' selected':''}>${esc(x[1])}</option>`).join('');
 $('shum').classList.toggle('on',!!S.showHum);if(document.activeElement!=$('otaU'))$('otaU').value=S.otaUrl||''}
function snName(m,v){let c=scfg(m,1);if(!c)return;c.name=v;dirty();renderDev()}
function snDisp(m){let c=scfg(m,1);if(!c)return;
 if(c.disp)c.disp=0;else{let k=[1,2,3,4].find(k=>!S.sens.some(x=>x.disp==k));if(!k){toast('The display can show 4 sensors');return}
  c.disp=k;let p=view<2?view:0;S.layout[p][7+k][3]=1;toast('Added to page '+(p+1)+' — place it on the Display tab')}
 dirty();renderSens();renderDev()}
function snDel(m){if(!confirm('Forget this sensor? If it is still sending, it shows up again without its name.'))return;S.sens=S.sens.filter(x=>x.mac!=m);dirty();renderSens();renderDev()}
$('tsrc').onchange=e=>{S.tempSensor=e.target.value;dirty();renderSens();renderTemp();renderDev()};
$('shum').onclick=()=>{S.showHum=S.showHum?0:1;dirty();renderSens();renderTemp();renderDev()};
$('otaU').oninput=e=>{S.otaUrl=e.target.value.trim()};
async function otaGo(macs){let u=$('otaU').value.trim();if(!/^http:\/\/\S+$/.test(u)){toast('Type the file address first, starting with http://');$('otaU').focus();return}
 if(!macs.length){toast('No sensor to update');return}
 if(!confirm('Update '+(macs.length>1?macs.length+' sensors':'this sensor')+' from\n'+u+' ?\n\nAlfred sends your Wi-Fi name and password to the sensor, encrypted.'))return;
 let bad='';for(let m of macs){try{let r=await post('/api/sensor/ota',{mac:m,url:u});if(!r.ok)bad=await r.text()}catch(e){bad='Alfred is not reachable'}}
 toast(bad||'Update started');live()}
function otaAll(){otaGo(SENS.filter(x=>x.fw&&x.ago<300).map(x=>x.mac))}

/* ---- live refresh: sensors, counters and "last done" times change by themselves, no reload ---- */
let LIVE='',liveN=0;
async function live(){if(document.hidden)return;let t;try{t=await(await fetch('/api/live')).text()}catch(e){return}
 if(t==LIVE)return;LIVE=t;let j;try{j=JSON.parse(t)}catch(e){return}
 SENS=j.sensors||[];TRAW=j.tempRaw==undefined?null:+j.tempRaw;
 (j.rem||[]).forEach(a=>{let r=S.reminders.find(r=>r.id==a[0]);if(r){r.lastFire=a[1];r.lastDone=a[2]}});
 (j.cnt||[]).forEach(a=>{let c=S.counters.find(c=>c.id==a[0]);if(c){c.today=a[1];c.last=a[2]}});
 if(!$('sens').contains(document.activeElement))renderSens();
 if(tab==1){renderTemp();if(!drag)renderDev()}
 if(tab==0&&cur<0&&ccur<0){renderRems();renderCnts()}}
setInterval(()=>{if(++liveN%3==0||otaBusy())live()},1000);

/* ---- automation / IoT: WiZ bulbs. A reminder keeps its bulbs as a bit mask of this list ---- */
let BST=[],FOUND=null,BCTL=[];
const ctl=i=>BCTL[i]||(BCTL[i]={mode:0,col:0xFFB446,temp:2700,dim:100});
function renderBulbs(){let B=S.bulbs;$('bulbs').innerHTML=B.length?B.map((b,i)=>{let s=BST[i]||{},c=ctl(i),t=s.err==-32602?'Refused — needs the signing key below':s.err?'Refused — wrong signing key (or clock not set)':s.online?(s.on==undefined?'Online':s.on?'On':'Off'):s.online===false?'Not answering':'';
 return `<div class=bulb><div class=bh><i class="dot${s.online?s.on?' on':' off':''}"></i><input value="${esc(b.name)}" maxlength=19 aria-label="Bulb name" oninput="bname(${i},this.value)"><button class=x onclick=delBulb(${i}) aria-label="Remove bulb">&#10005;</button></div>
 <div class=bf><span>${esc(b.ip)}${t?' · '+t:''}</span><button class=btn onclick=bset(${i},1)>On</button><button class=btn onclick=bset(${i},0)>Off</button></div>
 <div class=bl><input type=color value="${hex(c.col)}" aria-label="Bulb colour" onchange="bctl(${i},'col',parseInt(this.value.slice(1),16))"><div class=bs><label>Brightness &mdash; ${c.dim}%</label><input type=range min=10 max=100 value=${c.dim} aria-label=Brightness onchange="bctl(${i},'dim',+this.value)"></div></div>
 <div class=bs style=margin-top:6px><label>White &mdash; warm to cool</label><input type=range class=warm min=2200 max=6500 step=100 value=${c.temp} aria-label="White warmth" onchange="bctl(${i},'temp',+this.value)"></div></div>`}).join(''):'<div class=empty style=padding:8px>No bulbs added yet.</div>';
 renderFound();renderKey()}
function renderKey(){let k=S.wizKey||'';if(document.activeElement!=$('wkey'))$('wkey').value=k;$('wkeyH').textContent=!k?'No key — commands are sent unsigned.':/^[0-9a-f]{32}$/i.test(k)?'Key looks right — commands will be signed.':'A key is exactly 32 characters, 0–9 and a–f. This one has '+k.length+'.'}
$('wkey').oninput=e=>{S.wizKey=e.target.value.trim();dirty();renderKey()};
function renderFound(){if(!FOUND){$('found').innerHTML='';return}
 let N=FOUND.filter(f=>!S.bulbs.some(b=>(b.mac&&b.mac==f.mac)||b.ip==f.ip));
 $('found').innerHTML=N.length?N.map(f=>`<div class=li><span>WiZ light at ${esc(f.ip)}</span><button class="btn p" data-ip="${esc(f.ip)}" data-mac="${esc(f.mac)}" onclick="addBulb(this.dataset.ip,this.dataset.mac)">Add</button></div>`).join('')
  :`<p class=hint>${FOUND.length?'Every bulb that answered is already in your list.':'No WiZ bulb answered. Check it is powered, on this Wi-Fi, and that local communication is allowed in the WiZ app — or add it by IP address below.'}</p>`}
function bname(i,v){S.bulbs[i].name=v;dirty()}
function addBulb(ip,mac){if(S.bulbs.length>=16){toast('Limit is 16 bulbs');return}
 if(S.bulbs.some(b=>b.ip==ip)){toast('That bulb is already in the list');return}
 S.bulbs.push({name:'Bulb '+(S.bulbs.length+1),ip:ip,mac:mac||''});dirty();renderBulbs();toast('Added — name it, then press Save')}
function addBulbIp(){let v=$('bIp').value.trim();if(!/^(\d{1,3}\.){3}\d{1,3}$/.test(v)){toast('Type an address like 192.168.1.60');return}$('bIp').value='';addBulb(v,'')}
function delBulb(i){if(!confirm('Remove '+(S.bulbs[i].name||'this bulb')+'?'))return;S.bulbs.splice(i,1);BST.splice(i,1);BCTL.splice(i,1);
 S.reminders.forEach(r=>{let m=r.bulbs||0;r.bulbs=(m&((1<<i)-1))|((m>>(i+1))<<i);if(!r.bulbs)r.bact=0});dirty();renderBulbs();renderRems()}
async function bset(i,on){try{let r=await post('/api/iot/set',{ip:S.bulbs[i].ip,on:!!on});if(!r.ok)throw 0;toast('Sent '+(on?'on':'off')+' to '+(S.bulbs[i].name||'the bulb'));setTimeout(bulbStatus,700)}
 catch(e){toast('Could not send — is that address on this Wi-Fi?')}}
async function bctl(i,k,v){let c=ctl(i);c[k]=v;if(k=='col')c.mode=2;if(k=='temp')c.mode=1;renderBulbs();
 try{let r=await post('/api/iot/set',{ip:S.bulbs[i].ip,on:true,mode:c.mode,col:c.col,temp:c.temp,dim:c.dim});if(!r.ok)throw 0;setTimeout(bulbStatus,700)}catch(e){toast('Could not send — is that address on this Wi-Fi?')}}
async function bulbStatus(){try{let a=await(await fetch('/api/iot/status')).json();BST=S.bulbs.map(b=>a.find(x=>x.ip==b.ip)||{});
 BST.forEach((s,i)=>{let c=ctl(i);if(s.dim)c.dim=Math.max(10,s.dim);if(s.col!=undefined){c.col=s.col;c.mode=2}else if(s.temp){c.temp=s.temp;c.mode=1}});if(!$('bulbs').contains(document.activeElement))renderBulbs()}catch(e){}}
async function scanBulbs(){let b=$('scanB');b.disabled=true;b.textContent='Scanning…';try{FOUND=await(await fetch('/api/iot/scan')).json()}catch(e){toast('Could not reach the device')}
 b.disabled=false;b.textContent='Scan for WiZ bulbs';renderFound()}

/* ---- device ---- */
const ACT={test:[null,'Alert triggered on the device'],
 reboot:['Reboot the device now?','Rebooting…'],
 sleep:['Deep sleep now for a test? It wakes itself in about 20 s on USB. On battery the board powers OFF — press the PWR button to turn it back on.','Sleeping for about 20 s…'],
 wifireset:['Forget the saved Wi-Fi and reopen the "Alfred-Setup" hotspot? Join it from your phone to pick a new network.','Reopening Wi-Fi setup — join "Alfred-Setup"']};
async function act(a){if(ACT[a][0]&&!confirm(ACT[a][0]))return;await post('/api/'+a);toast(ACT[a][1])}
async function loadRings(){try{let r=await(await fetch('/api/ringlog')).json(),R=r.rings||[];
 $('ringlog').innerHTML=R.length?R.map(x=>`<div class=li><span>${esc(x)}</span></div>`).join(''):'<div class=empty style=padding:8px>No rings recorded yet.</div>'}catch(e){}}
setInterval(async()=>{if(tab!=4||document.hidden)return;try{let j=await(await fetch('/api/jerk')).json();$('jerk').textContent=j.jerk.toFixed(2)}catch(e){}},500);

/* ---- load / save ---- */
async function load(){let s=await(await fetch('/api/state')).json();SENS=s.sensors||[];TRAW=s.tempRaw==undefined?null:+s.tempRaw;
 SOUNDS=s.sounds||[];ICONS=s.icons||[];IMAGES=s.images||[];
 S={reminders:(s.reminders||[]).map(r=>({h:r.h,m:r.m,name:r.name||'',sound:r.sound||'',icon:r.icon||'',rep:r.rep||0,until:r.until==undefined?-1:r.until,snd:r.snd||0,wait:r.wait==undefined?1:r.wait,secs:r.secs||s.autoSecs||30,vol:r.vol==undefined?90:r.vol,bulbs:r.bulbs||0,bact:r.bact||0,bmin:r.bmin||0,bmode:r.bmode||0,bcol:r.bcol==undefined?0xFFB446:r.bcol,btemp:r.btemp||2700,bdim:r.bdim||0,id:r.id||0,btn:r.btn||0,lastFire:r.lastFire||0,lastDone:r.lastDone||0})),
  btns:(s.btns||[]).map(b=>({name:b.name||'',mac:b.mac||''})),counters:(s.counters||[]).map(c=>({id:c.id||0,name:c.name||'',btn:c.btn||0,today:c.today||0,last:c.last||0})),
  tempSensor:s.tempSensor||'',showHum:s.showHum==undefined?1:s.showHum,pageSecs:s.pageSecs||0,otaUrl:s.otaUrl||'',
  sens:(s.sens||[]).map(c=>({name:c.name||'',mac:String(c.mac||'').toLowerCase().replace(/[^0-9a-f]/g,''),disp:c.disp||0})).filter(c=>c.mac.length==12),wizKey:s.wizKey||'',bulbs:(s.bulbs||[]).map(b=>({name:b.name||'',ip:b.ip||'',mac:b.mac||''})),
  power:s.power||[],tapG:s.tapG||0.45,ringSecs:s.ringSecs||10,battOff:s.battOff==undefined?10:s.battOff,battDeep:s.battDeep||0,
  wifiMode:s.wifiMode||0,wakeMode:s.wakeMode||0,theme:s.theme||0,doorbell:s.doorbell||0,autoSecs:s.autoSecs||30,
  hdr:s.hdr==undefined?'UP NEXT':s.hdr,volume:s.volume==undefined?90:s.volume,tempOfs:s.tempOfs||0,tempUnit:s.tempUnit||0,
  layout:DEF.map((d,t)=>d.map((e,i)=>{let v=s.layout&&s.layout[t]&&s.layout[t][i];return Array.isArray(v)&&v.length>=4?[v[0],v[1],v[2],v[3],v.length>4?v[4]:e[4]]:[...e]}))};
 $('ring').value=S.ringSecs;$('boff').value=S.battOff;$('bdeep').value=S.battDeep;$('wifi').value=S.wifiMode;
 $('tap').value=S.tapG;$('tapv').textContent=(+S.tapG).toFixed(2)+' g';
 renderSens();renderRems();renderCnts();renderDisp();renderWins();renderMedia();renderBulbs();renderBtns()}
/* new reminders / counters get their history number from the device when saved */
async function syncIds(){try{let s=await(await fetch('/api/state')).json();(s.reminders||[]).forEach((r,i)=>{if(S.reminders[i])S.reminders[i].id=r.id});(s.counters||[]).forEach((c,i)=>{if(S.counters[i])S.counters[i].id=c.id})}catch(e){}}
async function saveAll(){try{let r=await post('/api/save',S);if(!r.ok)throw 0;$('save').classList.remove('on');toast('Saved to the device');syncIds()}catch(e){toast('Could not save — is the device reachable?')}}
load().catch(()=>toast('Could not reach the device'));
</script></body></html>)HTML";

// ------------------------------ handlers ------------------------------
// room sensors heard over ESP-NOW: [{mac, t (C), h (%), ago (s), fw, nr (alive but no DHT11 reading), ota:{p,pct,err}}]
static void sensorsJson(JsonArray a) {
  SensorReading s[MAX_SENSORS];
  int n = espnow_sensors(s, MAX_SENSORS);
  uint32_t now = millis();
  for (int i = 0; i < n; i++) {
    char m[13];
    snprintf(m, sizeof(m), "%02x%02x%02x%02x%02x%02x", s[i].mac[0], s[i].mac[1], s[i].mac[2], s[i].mac[3], s[i].mac[4], s[i].mac[5]);
    JsonObject o = a.add<JsonObject>();
    bool nr = s[i].t10 == SENSOR_NO_READING;
    o["mac"] = m; o["t"] = nr ? 0.0f : s[i].t10 / 10.0f; o["h"] = s[i].h10 / 10.0f; o["ago"] = (now - s[i].at) / 1000;
    if (nr) o["nr"] = 1;
    if (s[i].fw) o["fw"] = s[i].fw;
    if (s[i].otaPhase && now - s[i].otaAt < 600000UL) {       // an update, shown for 10 minutes after its last news
      JsonObject t = o["ota"].to<JsonObject>();
      t["p"] = s[i].otaPhase; t["pct"] = s[i].otaPct; t["err"] = s[i].otaErr;
    }
  }
}

// Everything on the page that changes by itself; the page polls this every few seconds.
static void handleLive() {
  JsonDocument doc;
  sensorsJson(doc["sensors"].to<JsonArray>());
  float traw = boardTempRaw();
  if (!isnan(traw)) doc["tempRaw"] = serialized(String(traw, 1));
  JsonArray rem = doc["rem"].to<JsonArray>();               // [id, last rang, last done]
  for (int i = 0; i < g_scheduleCount; i++) {
    JsonArray e = rem.add<JsonArray>();
    e.add(g_schedule[i].id); e.add(hist_last(g_schedule[i].id, H_FIRED)); e.add(hist_last(g_schedule[i].id, H_DONE));
  }
  JsonArray cnt = doc["cnt"].to<JsonArray>();               // [id, presses today, last press]
  uint32_t day0 = hist_today_start();
  for (int i = 0; i < g_counterCount; i++) {
    JsonArray e = cnt.add<JsonArray>();
    e.add(g_counters[i].id); e.add(hist_count_since(g_counters[i].id, H_COUNT, day0)); e.add(hist_last(g_counters[i].id, H_COUNT));
  }
  String out; serializeJson(doc, out); server.send(200, "application/json", out);
}

// {mac, url}: tell that sensor to update itself from the .bin at url
static void handleSensorOta() {
  JsonDocument doc;
  if (deserializeJson(doc, server.arg("plain"))) { server.send(400, "text/plain", "bad json"); return; }
  const char *mac = doc["mac"] | "", *url = doc["url"] | "";
  if (strncmp(url, "http://", 7) != 0) { server.send(400, "text/plain", "The address must start with http://"); return; }
  if (!espnow_ota_start(mac, url)) {
    server.send(400, "text/plain", "Could not start: the sensor is not known, or the Wi-Fi details and address are too long");
    return;
  }
  if (strcmp(g_otaUrl, url)) { strncpy(g_otaUrl, url, sizeof(g_otaUrl) - 1); g_otaUrl[sizeof(g_otaUrl) - 1] = 0; schedule_save(); }
  server.send(200, "text/plain", "ok");
}

static void handleRoot() { server.send_P(200, "text/html; charset=utf-8", PAGE); }

static void handleState() {
  JsonDocument doc;
  JsonArray rem = doc["reminders"].to<JsonArray>();
  for (int i = 0; i < g_scheduleCount; i++) {
    JsonObject o = rem.add<JsonObject>();
    rem_to_json(g_schedule[i], o);       // time, name, sound, icon, repeat, alert style
    uint32_t lf = hist_last(g_schedule[i].id, H_FIRED), ld = hist_last(g_schedule[i].id, H_DONE);
    if (lf) o["lastFire"] = lf;          // for the card: when it last rang / was last marked done
    if (ld) o["lastDone"] = ld;
  }
  JsonArray snd = doc["sounds"].to<JsonArray>();
  File dir = LittleFS.open("/sounds");
  if (dir) { for (File e = dir.openNextFile(); e; e = dir.openNextFile()) { String n = e.name(); snd.add(n); } }
  JsonArray ic = doc["icons"].to<JsonArray>();
  char keys[192]; strncpy(keys, icon_keys(), sizeof(keys) - 1); keys[sizeof(keys) - 1] = 0;
  for (char *t = strtok(keys, ","); t; t = strtok(nullptr, ",")) ic.add(t);
  JsonArray im = doc["images"].to<JsonArray>();    // uploaded images, for the delete list
  File idir = LittleFS.open("/images");    // uploaded custom images (big ones only)
  if (idir) for (File e = idir.openNextFile(); e; e = idir.openNextFile()) {
    String n = e.name(); int s = n.lastIndexOf('/'); if (s >= 0) n = n.substring(s + 1);
    if (n.endsWith(".bin") && !n.endsWith("_h.bin")) { ic.add(n); im.add(n); }
  }
  doc["tapG"] = g_tapThreshold;

  JsonArray pw = doc["power"].to<JsonArray>();     // power/sleep windows
  for (int i = 0; i < g_powerCount; i++) {
    JsonObject o = pw.add<JsonObject>();
    o["s"] = g_power[i].start; o["e"] = g_power[i].end; o["m"] = g_power[i].mode;
  }
  doc["ringSecs"] = g_ringSecs;
  doc["battOff"]  = g_battDispOff;
  doc["battDeep"] = g_battDeepSleep;
  doc["wifiMode"] = g_wifiMode;
  doc["wakeMode"] = g_wakeupMode;
  doc["theme"]    = g_theme;
  doc["doorbell"] = g_doorbellMode;
  doc["autoSecs"] = g_autoHideSecs;
  layout_to_json(doc["layout"].to<JsonArray>());
  doc["hdr"] = g_hdrText;
  doc["volume"] = g_volume; doc["tempOfs"] = g_tempOffset; doc["tempUnit"] = g_tempUnit;
  bulbs_to_json(doc["bulbs"].to<JsonArray>());
  doc["wizKey"] = g_wizKey;
  doc["tempSensor"] = g_tempSensor; doc["showHum"] = g_showHum;
  doc["pageSecs"] = g_pageSecs; doc["otaUrl"] = g_otaUrl;
  sens_to_json(doc["sens"].to<JsonArray>());
  sensorsJson(doc["sensors"].to<JsonArray>());
  btns_to_json(doc["btns"].to<JsonArray>());
  JsonArray cn = doc["counters"].to<JsonArray>();
  uint32_t day0 = hist_today_start();
  for (int i = 0; i < g_counterCount; i++) {
    JsonObject o = cn.add<JsonObject>();
    o["id"] = g_counters[i].id; o["name"] = g_counters[i].name; o["btn"] = g_counters[i].btn;
    o["today"] = hist_count_since(g_counters[i].id, H_COUNT, day0);
    o["last"]  = hist_last(g_counters[i].id, H_COUNT);
  }
  float traw = boardTempRaw();
  if (!isnan(traw)) doc["tempRaw"] = serialized(String(traw, 1));   // live board reading, before the offset

  String out; serializeJson(doc, out);
  server.send(200, "application/json", out);
}

static void handleSave() {
  JsonDocument doc;
  if (deserializeJson(doc, server.arg("plain"))) { server.send(400, "text/plain", "bad json"); return; }
  if (!doc["volume"].isNull())   { g_volume = doc["volume"].as<int>(); if (g_volume < 0) g_volume = 0; if (g_volume > 100) g_volume = 100; }
  if (!doc["tempOfs"].isNull())  { g_tempOffset = doc["tempOfs"].as<float>(); if (g_tempOffset < -30) g_tempOffset = -30; if (g_tempOffset > 30) g_tempOffset = 30; }
  if (!doc["tempUnit"].isNull()) { g_tempUnit = doc["tempUnit"].as<int>() ? 1 : 0; }
  int n = 0;
  for (JsonObject o : doc["reminders"].as<JsonArray>()) {
    if (n >= MAX_REM) break;
    Rem &r = g_schedule[n++];
    rem_from_json(r, o);
    r.accent = icon_accent(r.icon);
  }
  g_scheduleCount = n;
  if (!doc["tapG"].isNull()) {
    g_tapThreshold = doc["tapG"].as<float>();
    if (g_tapThreshold < TAP_MIN_G) g_tapThreshold = TAP_MIN_G;   // keep noise from reading as taps
  }

  if (doc["power"].is<JsonArray>()) {              // power/sleep windows
    g_powerCount = 0;
    for (JsonObject o : doc["power"].as<JsonArray>()) {
      if (g_powerCount >= MAX_PWIN) break;
      PowerWin &w = g_power[g_powerCount++];
      w.start = o["s"] | 0; w.end = o["e"] | 0; w.mode = o["m"] | 0;
    }
  }
  if (!doc["ringSecs"].isNull()) { g_ringSecs = doc["ringSecs"].as<int>(); if (g_ringSecs < 2) g_ringSecs = 2; }
  if (!doc["battOff"].isNull())  { g_battDispOff   = doc["battOff"].as<int>();  if (g_battDispOff   > 100) g_battDispOff   = 100; if (g_battDispOff   < 0) g_battDispOff   = 0; }
  if (!doc["battDeep"].isNull()) { g_battDeepSleep = doc["battDeep"].as<int>(); if (g_battDeepSleep > 100) g_battDeepSleep = 100; if (g_battDeepSleep < 0) g_battDeepSleep = 0; }
  if (!doc["wifiMode"].isNull()) { g_wifiMode = doc["wifiMode"].as<int>(); }
  if (!doc["wakeMode"].isNull()) { g_wakeupMode = doc["wakeMode"].as<int>(); }
  if (!doc["theme"].isNull())    { g_theme = doc["theme"].as<int>() == 1 ? 1 : 0; }
  if (!doc["doorbell"].isNull()) { g_doorbellMode = doc["doorbell"].as<int>(); if (g_doorbellMode < 0 || g_doorbellMode > 2) g_doorbellMode = 0; }
  if (!doc["autoSecs"].isNull()) { g_autoHideSecs = doc["autoSecs"].as<int>(); if (g_autoHideSecs < 5) g_autoHideSecs = 5; if (g_autoHideSecs > 300) g_autoHideSecs = 300; }
  layout_from_json(doc["layout"]);
  if (doc["hdr"].is<const char *>()) { strncpy(g_hdrText, doc["hdr"] | "", sizeof(g_hdrText) - 1); g_hdrText[sizeof(g_hdrText) - 1] = 0; }

  bulbs_from_json(doc["bulbs"]);
  if (doc["wizKey"].is<const char *>()) { strncpy(g_wizKey, doc["wizKey"] | "", sizeof(g_wizKey) - 1); g_wizKey[sizeof(g_wizKey) - 1] = 0; }

  if (doc["tempSensor"].is<const char *>()) { strncpy(g_tempSensor, doc["tempSensor"] | "", sizeof(g_tempSensor) - 1); g_tempSensor[sizeof(g_tempSensor) - 1] = 0; }
  if (!doc["showHum"].isNull()) g_showHum = doc["showHum"].as<int>() ? 1 : 0;
  if (!doc["pageSecs"].isNull()) { g_pageSecs = doc["pageSecs"].as<int>(); if (g_pageSecs < 0) g_pageSecs = 0; if (g_pageSecs > 3600) g_pageSecs = 3600; if (g_pageSecs == 1) g_pageSecs = 2; }
  sens_from_json(doc["sens"]);
  if (doc["otaUrl"].is<const char *>()) { strncpy(g_otaUrl, doc["otaUrl"] | "", sizeof(g_otaUrl) - 1); g_otaUrl[sizeof(g_otaUrl) - 1] = 0; }
  btns_from_json(doc["btns"]);
  counters_from_json(doc["counters"]);
  ids_fix();

  schedule_save();
  scheduleDirty = true;
  server.send(200, "text/plain", "ok");
}

static void handleJerk() {
  char buf[32];
  snprintf(buf, sizeof(buf), "{\"jerk\":%.2f}", imu_peak_jerk());
  server.send(200, "application/json", buf);
}

// "Test": with a reminder in the body (the editor's Test button) that exact reminder is
// shown on the device, saved or not; with no body it's the generic sample alert.
static Rem  testRem;
static bool testHasRem = false;
static void handleTest() {
  testHasRem = false;
  JsonDocument doc;
  if (server.hasArg("plain") && !deserializeJson(doc, server.arg("plain")) && doc["name"].is<const char *>()) {
    rem_from_json(testRem, doc.as<JsonObject>());
    testRem.accent = icon_accent(testRem.icon);
    testHasRem = true;
  }
  testPending = true;
  server.send(200, "text/plain", "ok");
}
const Rem *webconfig_test_rem() { return testHasRem ? &testRem : nullptr; }
static void handleSleep()  { sleepPending  = true; server.send(200, "text/plain", "ok"); }
static void handleReboot() { rebootPending = true; server.send(200, "text/plain", "ok"); }
static void handleWifiReset() { wifiResetPending = true; server.send(200, "text/plain", "ok"); }

// ---- automation / IoT (WiZ bulbs, see iot.cpp) ----
static void sendJson(JsonDocument &doc) { String out; serializeJson(doc, out); server.send(200, "application/json", out); }
static void handleIotScan()   { JsonDocument doc; iot_scan(doc.to<JsonArray>());   sendJson(doc); }   // blocks ~1.3 s
static void handleIotStatus() { JsonDocument doc; iot_status(doc.to<JsonArray>()); sendJson(doc); }   // blocks ~0.5 s
static void handleIotSet() {                       // {ip, on, mode, col, temp, dim}: the page's bulb controls (works before saving)
  JsonDocument doc;
  if (deserializeJson(doc, server.arg("plain"))) { server.send(400, "text/plain", "bad json"); return; }
  BulbLook look = { (uint8_t)(doc["mode"] | 0), (uint32_t)(doc["col"] | 0L) & 0xFFFFFF, (uint16_t)(doc["temp"] | 2700), (uint8_t)(doc["dim"] | 0) };
  bool ok = iot_set_ip(doc["ip"] | "", doc["on"] | false, &look);
  server.send(ok ? 200 : 400, "text/plain", ok ? "ok" : "bad address");
}

// ---- history / buttons / counters (see hist.cpp) ----
static void handleHistory() {                      // ?id=N -> {"h":[[epoch,type],...]} newest first
  JsonDocument doc;
  hist_json((uint16_t)server.arg("id").toInt(), doc["h"].to<JsonArray>(), 400);
  sendJson(doc);
}
static void handleBtnHeard() { JsonDocument doc; btn_heard_json(doc.to<JsonArray>()); sendJson(doc); }
static void handleCount() {                        // {id}: the counter sheet's "+1 now"
  JsonDocument doc;
  if (deserializeJson(doc, server.arg("plain"))) { server.send(400, "text/plain", "bad json"); return; }
  uint16_t id = (uint16_t)(doc["id"] | 0);
  bool ok = false;
  for (int i = 0; i < g_counterCount; i++) if (id && g_counters[i].id == id) ok = true;
  if (ok) hist_add(id, H_COUNT);
  server.send(ok ? 200 : 404, "text/plain", ok ? "ok" : "no such counter");
}

// last 100 doorbell rings, newest first, formatted in the device's local time
static void handleRingLog() {
  JsonDocument doc;
  JsonArray a = doc["rings"].to<JsonArray>();
  for (int i = ringlog_count() - 1; i >= 0; i--) {
    time_t t = (time_t)ringlog_at(i);
    struct tm tm; localtime_r(&t, &tm);
    char buf[40]; strftime(buf, sizeof(buf), "%a %d %b %Y  %I:%M %p", &tm);
    a.add(buf);
  }
  String out; serializeJson(doc, out);
  server.send(200, "application/json", out);
}

static void handleUpload() {
  HTTPUpload &up = server.upload();
  if (up.status == UPLOAD_FILE_START) {
    String path = (up.filename.endsWith(".bin") ? "/images/" : "/sounds/") + up.filename;
    uploadFile = LittleFS.open(path, "w");
    Serial.printf("[web] upload %s\n", path.c_str());
  } else if (up.status == UPLOAD_FILE_WRITE) {
    if (uploadFile) uploadFile.write(up.buf, up.currentSize);
  } else if (up.status == UPLOAD_FILE_END) {
    if (uploadFile) uploadFile.close();
  }
}

// delete a sound or an uploaded image (plus its _h companion) from the filesystem
static void handleDelete() {
  JsonDocument doc;
  if (deserializeJson(doc, server.arg("plain"))) { server.send(400, "text/plain", "bad json"); return; }
  String type = doc["type"] | "";
  String file = doc["file"] | "";
  if (file.length() == 0 || file.indexOf('/') >= 0) { server.send(400, "text/plain", "bad name"); return; }
  bool ok = false;
  if (type == "sound") {
    ok = LittleFS.remove("/sounds/" + file);
  } else if (type == "image") {
    ok = LittleFS.remove("/images/" + file);
    String base = file; int dot = base.lastIndexOf('.'); if (dot >= 0) base = base.substring(0, dot);
    LittleFS.remove("/images/" + base + "_h.bin");     // also drop the 104px home version
  }
  Serial.printf("[web] delete %s/%s -> %s\n", type.c_str(), file.c_str(), ok ? "ok" : "miss");
  server.send(ok ? 200 : 404, "text/plain", ok ? "ok" : "not found");
}

// ------------------------------ api ------------------------------
void webconfig_begin() {
  server.on("/", HTTP_GET, handleRoot);
  server.on("/api/state", HTTP_GET, handleState);
  server.on("/api/jerk", HTTP_GET, handleJerk);
  server.on("/api/ringlog", HTTP_GET, handleRingLog);
  server.on("/api/test", HTTP_POST, handleTest);
  server.on("/api/sleep", HTTP_POST, handleSleep);
  server.on("/api/reboot", HTTP_POST, handleReboot);
  server.on("/api/wifireset", HTTP_POST, handleWifiReset);
  server.on("/api/save", HTTP_POST, handleSave);
  server.on("/api/delete", HTTP_POST, handleDelete);
  server.on("/api/iot/scan", HTTP_GET, handleIotScan);
  server.on("/api/iot/status", HTTP_GET, handleIotStatus);
  server.on("/api/iot/set", HTTP_POST, handleIotSet);
  server.on("/api/history", HTTP_GET, handleHistory);
  server.on("/api/btn/heard", HTTP_GET, handleBtnHeard);
  server.on("/api/count", HTTP_POST, handleCount);
  server.on("/api/live", HTTP_GET, handleLive);
  server.on("/api/sensor/ota", HTTP_POST, handleSensorOta);
  server.on("/api/upload", HTTP_POST, []() { server.send(200, "text/plain", "ok"); }, handleUpload);
  server.begin();
  Serial.print("[web] config server at http://");
  Serial.println(WiFi.localIP());
}

void webconfig_loop() { server.handleClient(); }

bool webconfig_schedule_dirty() {
  if (scheduleDirty) { scheduleDirty = false; return true; }
  return false;
}

bool webconfig_test_pending() {
  if (testPending) { testPending = false; return true; }
  return false;
}

bool webconfig_sleep_pending() {
  if (sleepPending) { sleepPending = false; return true; }
  return false;
}

bool webconfig_reboot_pending() {
  if (rebootPending) { rebootPending = false; return true; }
  return false;
}

bool webconfig_wifireset_pending() {
  if (wifiResetPending) { wifiResetPending = false; return true; }
  return false;
}
