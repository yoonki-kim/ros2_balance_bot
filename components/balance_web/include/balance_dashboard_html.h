#pragma once

static const char balance_dashboard_html[] = R"rawhtml(
<!DOCTYPE html>
<html lang="ko">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1.0">
<title>ESP32-S3 Balance Bot</title>
<style>
:root{--bg:#0b1020;--card:#131a2e;--line:#25304d;--txt:#e5ecf8;--mut:#8b9bb8;--blue:#3b82f6;--amber:#f59e0b;--green:#10b981;--red:#ef4444;--purple:#a855f7;--cyan:#06b6d4}
*{box-sizing:border-box;margin:0;padding:0;font-family:system-ui,-apple-system,Segoe UI,Roboto,sans-serif}
body{background:var(--bg);color:var(--txt);padding:14px;display:flex;justify-content:center}
.wrap{width:100%;max-width:1280px;display:grid;grid-template-columns:1fr;gap:14px}
@media(min-width:960px){.wrap{grid-template-columns:1.6fr 1fr}.full{grid-column:span 2}}
header{display:flex;flex-wrap:wrap;justify-content:space-between;align-items:center;gap:10px;padding:14px 18px;background:linear-gradient(135deg,#131a2e,#1b2540);border:1px solid var(--line);border-radius:12px}
.title{display:flex;align-items:center;gap:10px}
h1{font-size:1.25rem;background:linear-gradient(90deg,#60a5fa,#a78bfa);-webkit-background-clip:text;-webkit-text-fill-color:transparent}
.ver{font-size:.75rem;padding:2px 8px;border-radius:99px;background:#1e293b;color:var(--cyan);border:1px solid var(--line)}
.badges{display:flex;gap:8px;flex-wrap:wrap;align-items:center}
.badge{padding:5px 11px;border-radius:99px;font-size:.8rem;font-weight:700;background:#1e293b;color:var(--mut);border:1px solid var(--line)}
.badge.ok{background:rgba(16,185,129,.15);color:var(--green);border-color:rgba(16,185,129,.4)}
.badge.warn{background:rgba(245,158,11,.15);color:var(--amber);border-color:rgba(245,158,11,.4)}
.badge.err{background:rgba(239,68,68,.15);color:var(--red);border-color:rgba(239,68,68,.4)}
.badge.info{background:rgba(59,130,246,.15);color:#60a5fa;border-color:rgba(59,130,246,.4)}
.card{background:var(--card);border:1px solid var(--line);border-radius:12px;padding:15px;display:flex;flex-direction:column;gap:12px}
.card h2{font-size:1rem;color:#f1f5f9;border-bottom:1px solid var(--line);padding-bottom:7px;display:flex;justify-content:space-between;align-items:center}
.actions{display:grid;grid-template-columns:repeat(2,1fr);gap:10px}
@media(min-width:640px){.actions{grid-template-columns:repeat(4,1fr)}}
.btn{padding:10px 12px;border:none;border-radius:8px;font-weight:700;font-size:.88rem;cursor:pointer;color:#fff;transition:opacity .15s,transform .05s}
.btn:hover{opacity:.9}.btn:active{transform:scale(.98)}.btn:disabled{opacity:.45;cursor:not-allowed}
.b-green{background:var(--green)}.b-red{background:var(--red)}.b-blue{background:var(--blue)}.b-amber{background:#d97706}.b-slate{background:#334155}.b-purple{background:#7c3aed}
.tgrid{display:grid;grid-template-columns:repeat(2,1fr);gap:8px}
@media(min-width:560px){.tgrid{grid-template-columns:repeat(4,1fr)}}
.box{background:rgba(255,255,255,.03);border:1px solid var(--line);border-radius:8px;padding:9px;text-align:center}
.lbl{font-size:.73rem;color:var(--mut);margin-bottom:2px}
.val{font-size:1.18rem;font-weight:700;font-family:ui-monospace,monospace;color:#60a5fa}
.val.sub{font-size:.95rem;color:#cbd5e1}
.chart-box{height:150px;background:#060913;border:1px solid var(--line);border-radius:8px;overflow:hidden;position:relative}
.chart-lbl{position:absolute;top:5px;left:8px;font-size:.72rem;color:var(--mut);pointer-events:none}
canvas{width:100%;height:100%;display:block}
.fgrid{display:grid;grid-template-columns:1fr 1fr;gap:8px}
.fg{display:flex;flex-direction:column;gap:4px}
.fg label{font-size:.76rem;color:var(--mut)}
.row{display:flex;gap:6px;align-items:center}
input[type=number],input[type=text],input[type=password],select{background:#090d1a;border:1px solid var(--line);color:var(--txt);padding:7px 9px;border-radius:6px;font-size:.86rem;width:100%;outline:none}
input:focus,select:focus{border-color:var(--blue)}
.term{background:#050811;border:1px solid var(--line);border-radius:8px;padding:9px;height:170px;overflow-y:auto;font-family:ui-monospace,monospace;font-size:.78rem;color:#7dd3fc;white-space:pre-wrap;line-height:1.35}
.ota-drop{border:2px dashed var(--line);border-radius:8px;padding:16px;text-align:center;cursor:pointer;color:var(--mut);font-size:.85rem}
.ota-drop:hover{border-color:var(--blue)}
.pbar{width:100%;height:8px;background:#1e293b;border-radius:4px;overflow:hidden;display:none}
.pfill{width:0;height:100%;background:var(--green);transition:width .1s}
.warn-note{font-size:.75rem;color:var(--amber);background:rgba(245,158,11,.1);border:1px solid rgba(245,158,11,.25);padding:6px 9px;border-radius:6px}
.wifi-list{max-height:120px;overflow-y:auto;border:1px solid var(--line);border-radius:6px;background:#090d1a;display:none}
.wifi-item{padding:7px 10px;font-size:.82rem;border-bottom:1px solid var(--line);display:flex;justify-content:space-between;cursor:pointer}
.wifi-item:hover{background:rgba(255,255,255,.05)}.wifi-item:last-child{border-bottom:none}
summary{cursor:pointer;font-weight:700;font-size:.98rem;color:#f1f5f9;list-style:none}
summary::-webkit-details-marker{display:none}
.col{display:flex;flex-direction:column;gap:14px}
.mtest{display:grid;grid-template-columns:repeat(3,1fr);gap:7px}
</style>
</head>
<body>
<div class="wrap">
  <header class="full">
    <div class="title">
      <h1>ESP32-S3 Balance Bot</h1>
      <span id="fwVer" class="ver">...</span>
      <span id="ipBadge" class="ver">M2 &amp; M4 · 68mm</span>
    </div>
    <div class="badges">
      <span id="stateBadge" class="badge">DISARMED</span>
      <span id="wsBadge" class="badge err">WS 연결 안 됨</span>
    </div>
  </header>

  <div class="card full">
    <div class="actions">
      <button class="btn b-green" id="btnArm">ARM (밸런싱 시작)</button>
      <button class="btn b-red" id="btnDisarm">긴급정지 / DISARM</button>
      <button class="btn b-amber" id="btnCal">자이로 캘리브레이션</button>
      <button class="btn b-blue" id="btnZero">현재 각도 0° 영점 설정</button>
    </div>
  </div>

  <!-- Left column -->
  <div class="col">
    <div class="card">
      <h2>실시간 텔레메트리 (10 Hz) <span id="loopUs" style="font-size:.75rem;color:var(--mut)">Loop: - µs</span></h2>
      <div class="tgrid">
        <div class="box"><div class="lbl">Pitch 각도 (°)</div><div id="tPitch" class="val">0.00</div></div>
        <div class="box"><div class="lbl">목표 Pitch (°)</div><div id="tTgtPitch" class="val" style="color:var(--amber)">0.00</div></div>
        <div class="box"><div class="lbl">Pitch 각속도 (°/s)</div><div id="tRate" class="val sub">0.0</div></div>
        <div class="box"><div class="lbl">PWM 출력 M2/M4 (%)</div><div id="tPwm" class="val" style="color:var(--purple)">0 / 0</div></div>
        <div class="box"><div class="lbl">M2 속도 (m/s)</div><div id="tSpd2" class="val sub" style="color:var(--cyan)">0.00</div></div>
        <div class="box"><div class="lbl">M4 속도 (m/s)</div><div id="tSpd4" class="val sub" style="color:var(--green)">0.00</div></div>
        <div class="box"><div class="lbl">M2 엔코더</div><div id="tEnc2" class="val sub">0</div></div>
        <div class="box"><div class="lbl">M4 엔코더</div><div id="tEnc4" class="val sub">0</div></div>
      </div>
    </div>

    <div class="card">
      <h2>실시간 그래프</h2>
      <div class="chart-box">
        <div class="chart-lbl">Pitch (°): <span style="color:#60a5fa">실측</span> / <span style="color:#f59e0b">목표</span> (±40° 범위)</div>
        <canvas id="pitchChart"></canvas>
      </div>
      <div class="chart-box">
        <div class="chart-lbl">출력 &amp; 속도: <span style="color:#a855f7">M2 PWM%</span> / <span style="color:#06b6d4">M2 m/s</span> / <span style="color:#10b981">M4 m/s</span></div>
        <canvas id="pwmChart"></canvas>
      </div>
    </div>

    <div class="card">
      <h2>M2 / M4 극성 &amp; 방향 테스트 (DISARM 전용, 20% PWM · 1.5s)</h2>
      <div class="mtest">
        <button class="btn b-slate" onclick="mtest(20,0)">M2 정방향(+)</button>
        <button class="btn b-slate" onclick="mtest(-20,0)">M2 역방향(-)</button>
        <button class="btn b-blue" onclick="mtest(20,20)">양쪽 전진(+)</button>
        <button class="btn b-slate" onclick="mtest(0,20)">M4 정방향(+)</button>
        <button class="btn b-slate" onclick="mtest(0,-20)">M4 역방향(-)</button>
        <button class="btn b-red" onclick="mtest(0,0)">정지</button>
      </div>
    </div>

    <div class="card">
      <h2>웹 시리얼 콘솔</h2>
      <div id="term" class="term">연결 대기 중...</div>
      <div class="row">
        <input type="text" id="cmdIn" placeholder="명령 입력 (예: help, status, arm, s, cal, zero, imu)">
        <button class="btn b-blue" id="btnCmd" style="width:80px">전송</button>
        <button class="btn b-slate" id="btnClr" style="width:74px">지우기</button>
      </div>
    </div>
  </div>

  <!-- Right column -->
  <div class="col">
    <div class="card">
      <h2>밸런싱 파라미터 튜닝</h2>
      <div class="fgrid">
        <div class="fg"><label>Angle Kp (직립 P, %/°)</label><input id="p_akp" type="number" step="0.1"></div>
        <div class="fg"><label>Angle Kd (직립 D, %/dps)</label><input id="p_akd" type="number" step="0.01"></div>
        <div class="fg"><label>Vel Kp (속도 P)</label><input id="p_vkp" type="number" step="0.1"></div>
        <div class="fg"><label>Vel Ki (속도 I)</label><input id="p_vki" type="number" step="0.1"></div>
        <div class="fg"><label>Max Tilt (°)</label><input id="p_mtilt" type="number" step="0.5"></div>
        <div class="fg"><label>Turn Kd (회전 댐핑)</label><input id="p_tkd" type="number" step="0.01"></div>
        <div class="fg" style="grid-column:span 2">
          <label>Pitch Offset (기계적 영점 °)</label>
          <div class="row">
            <button class="btn b-slate" type="button" onclick="nudgeOffset(-0.1)" style="width:62px">-0.1</button>
            <input id="p_poff" type="number" step="0.05">
            <button class="btn b-slate" type="button" onclick="nudgeOffset(0.1)" style="width:62px">+0.1</button>
          </div>
        </div>
        <div class="fg"><label>PWM Deadzone (0~400)</label><input id="p_dz" type="number" step="5"></div>
        <div class="fg"><label>Fall Cutoff (°)</label><input id="p_fall" type="number" step="1"></div>
        <div class="fg"><label>Comp Alpha (0.90~0.999)</label><input id="p_alpha" type="number" step="0.001"></div>
        <div class="fg"><label>바퀴 지름 (mm)</label><input id="p_wdia" type="number" step="0.5"></div>
        <div class="fg"><label>IMU Pitch 축</label><select id="p_axis"><option value="0">Y축 (atan2(-ax,az))</option><option value="1">X축 (atan2(ay,az))</option></select></div>
        <div class="fg"><label>IMU 부호</label><select id="p_isign"><option value="1">+1 (정방향)</option><option value="-1">-1 (반전)</option></select></div>
        <div class="fg"><label>M2 방향/엔코더 부호</label><select id="p_m2s"><option value="1">+1 (정방향)</option><option value="-1">-1 (반전)</option></select></div>
        <div class="fg"><label>M4 방향/엔코더 부호</label><select id="p_m4s"><option value="1">+1 (정방향)</option><option value="-1">-1 (반전)</option></select></div>
      </div>
      <div class="row" style="margin-top:4px">
        <button class="btn b-blue" id="btnApply" style="flex:1">적용 (RAM)</button>
        <button class="btn b-green" id="btnSave" style="flex:1">NVS 저장</button>
        <button class="btn b-slate" id="btnReset" style="flex:1">기본값 복원</button>
      </div>
    </div>

    <div class="card">
      <h2>무선 OTA 펌웨어 업데이트</h2>
      <div class="warn-note">안전 인터락: OTA 시작 시 모터가 자동으로 즉시 정지(DISARM)됩니다.</div>
      <input type="file" id="otaIn" accept=".bin" style="display:none">
      <div id="otaDrop" class="ota-drop">.bin 파일을 여기에 드래그&amp;드롭하거나 클릭하여 선택</div>
      <div id="otaName" style="font-size:.78rem;color:var(--mut);text-align:center"></div>
      <div id="otaBar" class="pbar"><div id="otaFill" class="pfill"></div></div>
      <button id="btnOta" class="btn b-purple" style="display:none">펌웨어 업로드 시작</button>
    </div>

    <div class="card">
      <details id="wifiDetails">
        <summary>Wi-Fi 설정 (공유기 연결 / 변경) ▾</summary>
        <div style="display:flex;flex-direction:column;gap:9px;margin-top:10px">
          <button class="btn b-slate" id="btnScan">주변 Wi-Fi 스캔</button>
          <div id="wifiList" class="wifi-list"></div>
          <div class="fg"><label>SSID</label><input id="wifiSsid" type="text" placeholder="공유기 이름"></div>
          <div class="fg"><label>비밀번호</label><input id="wifiPass" type="password" placeholder="비밀번호"></div>
          <button class="btn b-green" id="btnWifiSave">저장 및 재부팅</button>
        </div>
      </details>
    </div>
  </div>
</div>

<script>
const MAX_PTS = 100;
let ws = null;
let cfgLoaded = false;
let hist = { pitch: [], tgt: [], pwm: [], s2: [], s4: [] };

const $ = id => document.getElementById(id);
const pCanvas = $('pitchChart'), pCtx = pCanvas.getContext('2d');
const wCanvas = $('pwmChart'), wCtx = wCanvas.getContext('2d');

function resizeCharts() {
  [pCanvas, wCanvas].forEach(c => {
    c.width = c.parentElement.clientWidth || 300;
    c.height = c.parentElement.clientHeight || 150;
  });
}
window.addEventListener('resize', resizeCharts);
resizeCharts();

if (window.location.hostname === '192.168.4.1') {
  $('wifiDetails').open = true;
}

function setStateBadge(st) {
  const b = $('stateBadge');
  b.innerText = st;
  b.className = 'badge ' + (
    st === 'BALANCING' ? 'ok' :
    st === 'WAIT_UPRIGHT' || st === 'CALIBRATING' || st === 'MANUAL_TEST' ? 'warn' :
    st === 'FALLEN' ? 'err' : 'info'
  );
}

function ansiToHtml(t) {
  return t.replace(/&/g,'&amp;').replace(/</g,'&lt;').replace(/>/g,'&gt;')
    .replace(/\x1B\[0;31m/g,'<span style="color:#ef4444">')
    .replace(/\x1B\[0;32m/g,'<span style="color:#10b981">')
    .replace(/\x1B\[0;33m/g,'<span style="color:#f59e0b">')
    .replace(/\x1B\[0;34m/g,'<span style="color:#60a5fa">')
    .replace(/\x1B\[0;36m/g,'<span style="color:#06b6d4">')
    .replace(/\x1B\[0m/g,'</span>')
    .replace(/\x1B\[[0-9;]*[a-zA-Z]/g,'');
}

function logTerm(msg) {
  const el = $('term');
  el.innerHTML += ansiToHtml(msg) + (msg.endsWith('\n') ? '' : '\n');
  if (el.innerHTML.length > 18000) {
    el.innerHTML = el.innerHTML.slice(-14000);
  }
  el.scrollTop = el.scrollHeight;
}

function sendJson(obj) {
  if (ws && ws.readyState === WebSocket.OPEN) {
    ws.send(JSON.stringify(obj));
  } else {
    logTerm('[WS] 연결되어 있지 않습니다.');
  }
}

function fillCfg(c) {
  if (c.ver) $('fwVer').innerText = c.ver;
  $('p_akp').value = c.akp;
  $('p_akd').value = c.akd;
  $('p_vkp').value = c.vkp;
  $('p_vki').value = c.vki;
  $('p_tkd').value = c.tkd;
  $('p_poff').value = c.poff;
  $('p_mtilt').value = c.mtilt;
  $('p_fall').value = c.fall;
  $('p_alpha').value = c.alpha;
  $('p_wdia').value = c.wdia;
  $('p_dz').value = c.dz;
  $('p_axis').value = String(c.axis);
  $('p_isign').value = String(c.isign);
  $('p_m2s').value = String(c.m2s);
  $('p_m4s').value = String(c.m4s);
  cfgLoaded = true;
}

function readCfgPayload() {
  return {
    cmd: 'set_cfg',
    akp: parseFloat($('p_akp').value) || 0,
    akd: parseFloat($('p_akd').value) || 0,
    vkp: parseFloat($('p_vkp').value) || 0,
    vki: parseFloat($('p_vki').value) || 0,
    tkd: parseFloat($('p_tkd').value) || 0,
    poff: parseFloat($('p_poff').value) || 0,
    mtilt: parseFloat($('p_mtilt').value) || 8,
    fall: parseFloat($('p_fall').value) || 35,
    alpha: parseFloat($('p_alpha').value) || 0.988,
    wdia: parseFloat($('p_wdia').value) || 68,
    dz: parseInt($('p_dz').value, 10) || 0,
    axis: parseInt($('p_axis').value, 10) || 0,
    isign: parseInt($('p_isign').value, 10) >= 0 ? 1 : -1,
    m2s: parseInt($('p_m2s').value, 10) >= 0 ? 1 : -1,
    m4s: parseInt($('p_m4s').value, 10) >= 0 ? 1 : -1
  };
}

function nudgeOffset(delta) {
  const cur = parseFloat($('p_poff').value) || 0;
  $('p_poff').value = (cur + delta).toFixed(2);
  sendJson(readCfgPayload());
}

function mtest(m2, m4) {
  if (m2 === 0 && m4 === 0) {
    sendJson({ cmd: 'disarm' });
  } else {
    sendJson({ cmd: 'test', m2, m4, ms: 1500 });
  }
}

function drawGrid(ctx, w, h, zeroY) {
  ctx.clearRect(0, 0, w, h);
  ctx.strokeStyle = '#1b243b';
  ctx.lineWidth = 1;
  for (let i = 1; i < 4; i++) {
    const y = (h / 4) * i;
    ctx.beginPath(); ctx.moveTo(0, y); ctx.lineTo(w, y); ctx.stroke();
  }
  ctx.strokeStyle = '#3b4b6b';
  ctx.beginPath(); ctx.moveTo(0, zeroY); ctx.lineTo(w, zeroY); ctx.stroke();
}

function drawLine(ctx, data, w, h, maxAbs, color, lw) {
  if (data.length < 2) return;
  ctx.strokeStyle = color;
  ctx.lineWidth = lw;
  ctx.beginPath();
  for (let i = 0; i < data.length; i++) {
    const x = (w / (MAX_PTS - 1)) * i;
    const norm = Math.max(-1, Math.min(1, data[i] / maxAbs));
    const y = h / 2 - norm * (h / 2 - 4);
    if (i === 0) ctx.moveTo(x, y); else ctx.lineTo(x, y);
  }
  ctx.stroke();
}

function renderCharts() {
  drawGrid(pCtx, pCanvas.width, pCanvas.height, pCanvas.height / 2);
  // ±35° cutoff lines
  pCtx.strokeStyle = 'rgba(239,68,68,.35)';
  pCtx.setLineDash([4, 4]);
  [35, -35].forEach(deg => {
    const y = pCanvas.height / 2 - (deg / 40) * (pCanvas.height / 2 - 4);
    pCtx.beginPath(); pCtx.moveTo(0, y); pCtx.lineTo(pCanvas.width, y); pCtx.stroke();
  });
  pCtx.setLineDash([]);
  drawLine(pCtx, hist.tgt, pCanvas.width, pCanvas.height, 40, '#f59e0b', 1.6);
  drawLine(pCtx, hist.pitch, pCanvas.width, pCanvas.height, 40, '#60a5fa', 2.2);

  drawGrid(wCtx, wCanvas.width, wCanvas.height, wCanvas.height / 2);
  drawLine(wCtx, hist.pwm, wCanvas.width, wCanvas.height, 100, '#a855f7', 1.8);
  drawLine(wCtx, hist.s2.map(v => v * 100), wCanvas.width, wCanvas.height, 100, '#06b6d4', 1.8);
  drawLine(wCtx, hist.s4.map(v => v * 100), wCanvas.width, wCanvas.height, 100, '#10b981', 1.8);
}

function connectWS() {
  const proto = location.protocol === 'https:' ? 'wss:' : 'ws:';
  const host = location.host || '192.168.4.1';
  ws = new WebSocket(`${proto}//${host}/ws`);
  ws.onopen = () => {
    $('wsBadge').innerText = 'WS 연결됨';
    $('wsBadge').className = 'badge ok';
    const el = $('term');
    if (el.innerText.trim() === '연결 대기 중...') {
      el.innerHTML = '';
    }
    el.innerHTML += '<span style="color:#10b981">[WS] 연결됨 — 명령 예: help, status, imu</span>\n';
    el.scrollTop = el.scrollHeight;
    sendJson({ cmd: 'get_cfg' });
  };
  ws.onclose = () => {
    $('wsBadge').innerText = 'WS 연결 안 됨';
    $('wsBadge').className = 'badge err';
    setTimeout(connectWS, 1500);
  };
  ws.onmessage = e => {
    const s = e.data;
    if (s[0] === '{') {
      try {
        const j = JSON.parse(s);
        if (j.t === 'tel') {
          setStateBadge(j.st);
          $('tPitch').innerText = j.p.toFixed(2);
          $('tTgtPitch').innerText = j.tp.toFixed(2);
          $('tRate').innerText = j.pr.toFixed(1);
          $('tPwm').innerText = `${j.w2.toFixed(0)} / ${j.w4.toFixed(0)}`;
          $('tSpd2').innerText = j.s2.toFixed(2);
          $('tSpd4').innerText = j.s4.toFixed(2);
          $('tEnc2').innerText = j.e2;
          $('tEnc4').innerText = j.e4;
          $('loopUs').innerText = `Loop: ${j.lu} µs${j.imu ? '' : ' (IMU ERR)'}`;
          hist.pitch.push(j.p); hist.tgt.push(j.tp); hist.pwm.push(j.w2);
          hist.s2.push(j.s2); hist.s4.push(j.s4);
          if (hist.pitch.length > MAX_PTS) {
            hist.pitch.shift(); hist.tgt.shift(); hist.pwm.shift(); hist.s2.shift(); hist.s4.shift();
          }
          renderCharts();
          return;
        }
        if (j.t === 'cfg') {
          fillCfg(j);
          return;
        }
      } catch (_) {}
    }
    logTerm(s);
  };
}

$('btnArm').onclick = () => sendJson({ cmd: 'arm' });
$('btnDisarm').onclick = () => sendJson({ cmd: 'disarm' });
$('btnCal').onclick = () => sendJson({ cmd: 'cal' });
$('btnZero').onclick = () => sendJson({ cmd: 'zero' });
$('btnApply').onclick = () => sendJson(readCfgPayload());
$('btnSave').onclick = () => { sendJson(readCfgPayload()); setTimeout(() => sendJson({ cmd: 'save_nvs' }), 80); };
$('btnReset').onclick = () => { if (confirm('모든 밸런싱 파라미터를 기본값으로 초기화할까요?')) sendJson({ cmd: 'reset_nvs' }); };
$('btnClr').onclick = () => { $('term').innerHTML = ''; };
$('btnCmd').onclick = () => {
  const v = $('cmdIn').value.trim();
  if (v) { logTerm('> ' + v); sendJson({ cmd: 'cli', line: v }); $('cmdIn').value = ''; }
};
$('cmdIn').onkeydown = e => { if (e.key === 'Enter') $('btnCmd').click(); };

// Wi-Fi
$('btnScan').onclick = () => {
  const wl = $('wifiList');
  wl.style.display = 'block';
  wl.innerHTML = '<div style="padding:8px;text-align:center;color:var(--mut)">스캔 중...</div>';
  fetch('/api/scan').then(r => r.json()).then(list => {
    wl.innerHTML = '';
    if (!list.length) wl.innerHTML = '<div style="padding:8px;text-align:center;color:var(--mut)">네트워크 없음</div>';
    list.forEach(ap => {
      const d = document.createElement('div');
      d.className = 'wifi-item';
      d.innerHTML = `<span>${ap.ssid}</span><span style="color:var(--mut)">${ap.rssi} dBm</span>`;
      d.onclick = () => { $('wifiSsid').value = ap.ssid; };
      wl.appendChild(d);
    });
  }).catch(err => { wl.innerHTML = `<div style="padding:8px;color:var(--red)">실패: ${err.message}</div>`; });
};

$('btnWifiSave').onclick = () => {
  const ssid = $('wifiSsid').value.trim();
  const pass = $('wifiPass').value;
  if (!ssid) return alert('SSID를 입력해 주세요.');
  if (!confirm(`[${ssid}]에 연결하고 재부팅할까요?`)) return;
  fetch('/api/wifi', {
    method: 'POST',
    headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify({ ssid, pass })
  }).then(r => r.text()).then(t => alert(t)).catch(e => alert(e.message));
};

// OTA
let otaFile = null;
const drop = $('otaDrop'), otaIn = $('otaIn');
drop.onclick = () => otaIn.click();
otaIn.onchange = e => { if (e.target.files[0]) pickOta(e.target.files[0]); };
drop.ondragover = e => { e.preventDefault(); drop.style.borderColor = '#3b82f6'; };
drop.ondragleave = () => { drop.style.borderColor = '#25304d'; };
drop.ondrop = e => { e.preventDefault(); drop.style.borderColor = '#25304d'; if (e.dataTransfer.files[0]) pickOta(e.dataTransfer.files[0]); };
function pickOta(f) {
  if (!f.name.endsWith('.bin')) return alert('.bin 펌웨어 파일만 업로드 가능합니다.');
  otaFile = f;
  $('otaName').innerText = `${f.name} (${(f.size / 1024).toFixed(1)} KB)`;
  $('btnOta').style.display = 'block';
}
$('btnOta').onclick = () => {
  if (!otaFile) return;
  $('otaBar').style.display = 'block';
  $('btnOta').disabled = true;
  const xhr = new XMLHttpRequest();
  xhr.open('POST', '/ota');
  xhr.setRequestHeader('Content-Type', 'application/octet-stream');
  xhr.upload.onprogress = e => {
    if (e.lengthComputable) $('otaFill').style.width = ((e.loaded / e.total) * 100).toFixed(1) + '%';
  };
  xhr.onload = () => {
    if (xhr.status === 200) {
      alert('OTA 업로드 성공! 약 2초 후 자동 재부팅됩니다.');
      setTimeout(() => location.reload(), 3000);
    } else {
      alert(`OTA 실패 (${xhr.status}): ${xhr.responseText}`);
      $('otaBar').style.display = 'none';
      $('btnOta').disabled = false;
    }
  };
  xhr.onerror = () => {
    alert('OTA 전송 중 네트워크 오류');
    $('otaBar').style.display = 'none';
    $('btnOta').disabled = false;
  };
  xhr.send(otaFile);
};

connectWS();
</script>
</body>
</html>
)rawhtml";
