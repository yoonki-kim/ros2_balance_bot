#ifndef INDEX_HTML_H
#define INDEX_HTML_H

static const char index_html[] = R"rawhtml(
<!DOCTYPE html>
<html lang="ko">
<head>
    <meta charset="UTF-8">
    <meta name="viewport" content="width=device-width, initial-scale=1.0">
    <title>ESP32-S3 Balance Bot Dashboard</title>
    <style>
        :root {
            --bg-color: #0f0f13;
            --card-bg: #1a1a24;
            --border-color: #2b2b3a;
            --text-color: #e2e8f0;
            --text-muted: #94a3b8;
            --primary: #3b82f6;
            --primary-hover: #2563eb;
            --success: #10b981;
            --danger: #ef4444;
            --accent: #8b5cf6;
        }
        * {
            box-sizing: border-box;
            margin: 0;
            padding: 0;
            font-family: system-ui, -apple-system, BlinkMacSystemFont, "Segoe UI", Roboto, sans-serif;
        }
        body {
            background-color: var(--bg-color);
            color: var(--text-color);
            padding: 20px;
            display: flex;
            justify-content: center;
        }
        .container {
            width: 100%;
            max-width: 1200px;
            display: grid;
            grid-template-columns: 1fr;
            gap: 20px;
        }
        @media(min-width: 900px) {
            .container {
                grid-template-columns: 2fr 1fr;
            }
            .span-full {
                grid-column: span 2;
            }
        }
        header {
            display: flex;
            justify-content: space-between;
            align-items: center;
            padding: 15px 20px;
            background: linear-gradient(135deg, var(--card-bg), #202030);
            border: 1px solid var(--border-color);
            border-radius: 12px;
            box-shadow: 0 4px 15px rgba(0,0,0,0.3);
        }
        h1 {
            font-size: 1.5rem;
            font-weight: 700;
            background: linear-gradient(to right, #3b82f6, #8b5cf6);
            -webkit-background-clip: text;
            -webkit-text-fill-color: transparent;
        }
        .status-badge {
            padding: 6px 12px;
            border-radius: 20px;
            font-size: 0.85rem;
            font-weight: 600;
            background-color: #27273a;
            color: var(--text-muted);
            display: flex;
            align-items: center;
            gap: 6px;
        }
        .status-badge.connected {
            background-color: rgba(16, 185, 129, 0.15);
            color: var(--success);
            border: 1px solid rgba(16, 185, 129, 0.3);
        }
        .status-badge.disconnected {
            background-color: rgba(239, 68, 68, 0.15);
            color: var(--danger);
            border: 1px solid rgba(239, 68, 68, 0.3);
        }
        .card {
            background-color: var(--card-bg);
            border: 1px solid var(--border-color);
            border-radius: 12px;
            padding: 20px;
            box-shadow: 0 4px 6px rgba(0,0,0,0.15);
            display: flex;
            flex-direction: column;
            gap: 15px;
        }
        h2 {
            font-size: 1.2rem;
            color: #f1f5f9;
            border-bottom: 2px solid var(--border-color);
            padding-bottom: 8px;
        }
        .grid-2 {
            display: grid;
            grid-template-columns: 1fr 1fr;
            gap: 15px;
        }
        .data-box {
            background-color: rgba(255,255,255,0.03);
            border: 1px solid var(--border-color);
            border-radius: 8px;
            padding: 12px;
            text-align: center;
        }
        .data-label {
            font-size: 0.8rem;
            color: var(--text-muted);
            margin-bottom: 4px;
        }
        .data-value {
            font-size: 1.4rem;
            font-weight: 700;
            font-family: monospace;
            color: var(--primary);
        }
        .btn {
            padding: 10px 16px;
            border: none;
            border-radius: 6px;
            font-weight: 600;
            cursor: pointer;
            transition: all 0.2s ease;
            text-align: center;
        }
        .btn-primary {
            background-color: var(--primary);
            color: white;
        }
        .btn-primary:hover {
            background-color: var(--primary-hover);
        }
        .btn-success {
            background-color: var(--success);
            color: white;
        }
        .btn-success:hover {
            opacity: 0.9;
        }
        .btn-danger {
            background-color: var(--danger);
            color: white;
        }
        .btn-danger:hover {
            opacity: 0.9;
        }
        .btn-secondary {
            background-color: #334155;
            color: white;
        }
        .btn-secondary:hover {
            background-color: #475569;
        }
        .control-panel {
            display: flex;
            flex-direction: column;
            gap: 10px;
        }
        .slider-container {
            display: flex;
            flex-direction: column;
            gap: 6px;
        }
        input[type="range"] {
            width: 100%;
            height: 6px;
            background: #334155;
            border-radius: 3px;
            outline: none;
            accent-color: var(--primary);
        }
        .input-group {
            display: flex;
            flex-direction: column;
            gap: 6px;
        }
        .input-row {
            display: flex;
            gap: 8px;
        }
        input[type="number"], input[type="text"], input[type="password"], select {
            background-color: #0f0f13;
            border: 1px solid var(--border-color);
            color: var(--text-color);
            padding: 8px 12px;
            border-radius: 6px;
            font-size: 0.9rem;
            outline: none;
            width: 100%;
        }
        input[type="number"]:focus, input[type="text"]:focus, select:focus {
            border-color: var(--primary);
        }
        .terminal-container {
            display: flex;
            flex-direction: column;
            gap: 8px;
        }
        .terminal {
            background-color: #050508;
            border: 1px solid var(--border-color);
            border-radius: 8px;
            padding: 10px;
            height: 200px;
            overflow-y: auto;
            font-family: monospace;
            font-size: 0.85rem;
            color: #38bdf8;
            white-space: pre-wrap;
        }
        .terminal-input-bar {
            display: flex;
            gap: 8px;
        }
        .graph-container {
            height: 180px;
            background-color: #050508;
            border: 1px solid var(--border-color);
            border-radius: 8px;
            position: relative;
            overflow: hidden;
        }
        canvas {
            width: 100%;
            height: 100%;
            display: block;
        }
        .wifi-list {
            max-height: 120px;
            overflow-y: auto;
            border: 1px solid var(--border-color);
            border-radius: 6px;
            background-color: #0f0f13;
        }
        .wifi-item {
            padding: 8px 12px;
            cursor: pointer;
            font-size: 0.9rem;
            border-bottom: 1px solid var(--border-color);
            display: flex;
            justify-content: space-between;
        }
        .wifi-item:last-child {
            border-bottom: none;
        }
        .wifi-item:hover {
            background-color: rgba(255,255,255,0.05);
        }
        .ota-dropzone {
            border: 2px dashed var(--border-color);
            border-radius: 8px;
            padding: 20px;
            text-align: center;
            cursor: pointer;
            transition: border-color 0.2s;
            color: var(--text-muted);
        }
        .ota-dropzone:hover {
            border-color: var(--primary);
        }
        .progress-bar {
            width: 100%;
            background-color: #27273a;
            height: 8px;
            border-radius: 4px;
            overflow: hidden;
            display: none;
        }
        .progress-fill {
            height: 100%;
            background-color: var(--success);
            width: 0%;
            transition: width 0.1s;
        }
    </style>
</head>
<body>
    <div class="container">
        <!-- Header -->
        <header class="span-full">
            <h1>Balance Bot Dashboard</h1>
            <div id="connectionStatus" class="status-badge disconnected">
                <span style="display:inline-block; width:8px; height:8px; border-radius:50%; background:currentColor;"></span>
                연결 안 됨
            </div>
        </header>

        <!-- Left Column (Main Control & Telemetry) -->
        <div style="display:flex; flex-direction:column; gap:20px;">
            <!-- Realtime Telemetry -->
            <div class="card">
                <h2>실시간 데이터</h2>
                <div class="grid-2">
                    <div class="data-box">
                        <div class="data-label">M2 속도 (m/s)</div>
                        <div id="m2Speed" class="data-value">0.00</div>
                    </div>
                    <div class="data-box">
                        <div class="data-label">M4 속도 (m/s)</div>
                        <div id="m4Speed" class="data-value">0.00</div>
                    </div>
                    <div class="data-box">
                        <div class="data-label">M2 엔코더</div>
                        <div id="m2Enc" class="data-value" style="color:var(--accent);">0</div>
                    </div>
                    <div class="data-box">
                        <div class="data-label">M4 엔코더</div>
                        <div id="m4Enc" class="data-value" style="color:var(--accent);">0</div>
                    </div>
                </div>
            </div>

            <!-- Graph View -->
            <div class="card">
                <h2>속도 모니터링 그래프</h2>
                <div class="graph-container">
                    <canvas id="speedChart"></canvas>
                </div>
            </div>

            <!-- Manual Control Panel -->
            <div class="card">
                <h2>로봇 제어</h2>
                <div class="control-panel">
                    <div class="slider-container">
                        <div style="display:flex; justify-content:space-between;">
                            <label>속도 설정 (m/s)</label>
                            <span id="speedVal" style="font-weight:bold; color:var(--primary);">0.15</span>
                        </div>
                        <input type="range" id="targetSpeed" min="0.01" max="0.5" step="0.01" value="0.15">
                    </div>
                    <div class="grid-2" style="margin-top:10px;">
                        <button class="btn btn-primary" id="btnForward">전진 (Forward)</button>
                        <button class="btn btn-primary" id="btnBackward">후진 (Backward)</button>
                    </div>
                    <button class="btn btn-danger span-full" style="width:100%; font-size:1.1rem; padding:12px;" id="btnStop">급정지 (STOP / BRAKE)</button>
                </div>
            </div>

            <!-- Terminal Console -->
            <div class="card">
                <h2>웹 시리얼 콘솔</h2>
                <div class="terminal-container">
                    <div id="consoleTerminal" class="terminal">로그 대기 중...</div>
                    <div class="terminal-input-bar">
                        <input type="text" id="cmdInput" placeholder="명령어를 입력하세요... (예: help)">
                        <button class="btn btn-primary" id="btnSend">전송</button>
                        <button class="btn btn-secondary" id="btnToggleMon">모니터 ON/OFF</button>
                    </div>
                </div>
            </div>
        </div>

        <!-- Right Column (System Configurations, WiFi, OTA) -->
        <div style="display:flex; flex-direction:column; gap:20px;">
            <!-- PID Parameters -->
            <div class="card">
                <h2>PID 파라미터</h2>
                <div class="input-group">
                    <label>Kp (비례 이득)</label>
                    <input type="number" id="pidP" step="0.01" value="1.0">
                </div>
                <div class="input-group">
                    <label>Ki (적분 이득)</label>
                    <input type="number" id="pidI" step="0.01" value="0.2">
                </div>
                <div class="input-group">
                    <label>Kd (미분 이득)</label>
                    <input type="number" id="pidD" step="0.01" value="0.2">
                </div>
                <button class="btn btn-success" id="btnUpdatePID">PID 설정 적용</button>
            </div>

            <!-- Wi-Fi Settings -->
            <div class="card">
                <h2>Wi-Fi 설정 (공유기 연결)</h2>
                <button class="btn btn-secondary" id="btnScanWiFi">주변 Wi-Fi 스캔</button>
                <div id="wifiList" class="wifi-list" style="display:none;">
                    <div style="padding:8px; text-align:center; color:var(--text-muted);">검색 중...</div>
                </div>
                <div class="input-group">
                    <label>공유기 SSID</label>
                    <input type="text" id="wifiSSID" placeholder="SSID 입력">
                </div>
                <div class="input-group">
                    <label>비밀번호</label>
                    <input type="password" id="wifiPass" placeholder="비밀번호 입력">
                </div>
                <button class="btn btn-success" id="btnConnectWiFi">공유기 연결 및 저장</button>
            </div>

            <!-- OTA Firmware Update -->
            <div class="card">
                <h2>무선 OTA 업데이트</h2>
                <input type="file" id="otaFileInput" style="display:none;" accept=".bin">
                <div class="ota-dropzone" id="otaDropzone">
                    여기에 .bin 파일 드래그 & 드롭<br>또는 클릭하여 파일 선택
                </div>
                <div style="font-size:0.8rem; color:var(--text-muted); text-align:center;" id="otaFileName"></div>
                <div class="progress-bar" id="otaProgressBar">
                    <div class="progress-fill" id="otaProgressFill"></div>
                </div>
                <button class="btn btn-primary" id="btnUploadOTA" style="display:none;">펌웨어 업데이트 시작</button>
            </div>
        </div>
    </div>

    <script>
        let ws;
        let speedHistory = { m2: [], m4: [] };
        const maxHistoryLen = 50;

        // UI References
        const connStatus = document.getElementById('connectionStatus');
        const terminal = document.getElementById('consoleTerminal');
        const cmdInput = document.getElementById('cmdInput');
        const targetSpeed = document.getElementById('targetSpeed');
        const speedVal = document.getElementById('speedVal');
        const m2SpeedText = document.getElementById('m2Speed');
        const m4SpeedText = document.getElementById('m4Speed');
        const m2EncText = document.getElementById('m2Enc');
        const m4EncText = document.getElementById('m4Enc');
        const canvas = document.getElementById('speedChart');
        const ctx = canvas.getContext('2d');

        // Target Speed Slider
        targetSpeed.addEventListener('input', () => {
            speedVal.innerText = targetSpeed.value;
        });

        // Initialize Canvas Size
        function resizeCanvas() {
            canvas.width = canvas.parentElement.clientWidth;
            canvas.height = canvas.parentElement.clientHeight;
        }
        window.addEventListener('resize', resizeCanvas);
        resizeCanvas();

        // Connect to WebSocket
        function connectWS() {
            const proto = window.location.protocol === 'https:' ? 'wss:' : 'ws:';
            const host = window.location.host || '192.168.4.1';
            ws = new WebSocket(`${proto}//${host}/ws`);

            ws.onopen = () => {
                connStatus.innerText = '연결됨';
                connStatus.className = 'status-badge connected';
                terminal.innerHTML += '<span style="color: #10b981;">[WS] 연결되었습니다.</span>\n';
                ws.send("help");
                
                // Initialize toggle button UI
                const btnToggleMon = document.getElementById('btnToggleMon');
                btnToggleMon.classList.remove('bg-red-500');
            };

            ws.onclose = () => {
                connStatus.innerText = '연결 안 됨';
                connStatus.className = 'status-badge disconnected';
                terminal.innerHTML += '\n[WS] 웹소켓 연결이 유실되었습니다. 재연결 시도 중...\n';
                terminal.scrollTop = terminal.scrollHeight;
                setTimeout(connectWS, 2000);
            };

            ws.onmessage = (event) => {
                const data = event.data;
                
                // Only print to terminal if it's not a periodic monitoring log
                if (!data.includes("[MON]")) {
                    appendTerminal(data);
                }

                // Parse feedback: [MON] M2: Speed=-0.36 m/s, Enc=-321143 | M4: ...
                const monRegex = /\[MON\]\s*M2:\s*Speed=\s*([-\d.]+)\s*m\/s,\s*Enc=\s*([-\d.]+)\s*\|\s*M4:\s*Speed=\s*([-\d.]+)\s*m\/s,\s*Enc=\s*([-\d.]+)\s*\(Kp=\s*([-\d.]+)\s*Ki=\s*([-\d.]+)\s*Kd=\s*([-\d.]+)\)/;
                const match = data.match(monRegex);
                if (match) {
                    const m2Spd = parseFloat(match[1]);
                    const m2Enc = parseInt(match[2]);
                    const m4Spd = parseFloat(match[3]);
                    const m4Enc = parseInt(match[4]);
                    const pVal = parseFloat(match[5]);
                    const iVal = parseFloat(match[6]);
                    const dVal = parseFloat(match[7]);

                    m2SpeedText.innerText = m2Spd.toFixed(2);
                    m4SpeedText.innerText = m4Spd.toFixed(2);
                    m2EncText.innerText = m2Enc;
                    m4EncText.innerText = m4Enc;

                    document.getElementById('pidP').value = pVal;
                    document.getElementById('pidI').value = iVal;
                    document.getElementById('pidD').value = dVal;

                    updateGraph(m2Spd, m4Spd);
                }
            };
        }

        function ansiToHtml(text) {
            let html = text.replace(/</g, '&lt;').replace(/>/g, '&gt;');
            // ESP_LOG color mappings
            html = html.replace(/\x1B\[0;31m/g, '<span style="color: #ef4444;">'); // Error
            html = html.replace(/\x1B\[0;32m/g, '<span style="color: #10b981;">'); // Info
            html = html.replace(/\x1B\[0;33m/g, '<span style="color: #f59e0b;">'); // Warning
            html = html.replace(/\x1B\[0;34m/g, '<span style="color: #3b82f6;">'); // Blue
            html = html.replace(/\x1B\[0;36m/g, '<span style="color: #06b6d4;">'); // Cyan
            html = html.replace(/\x1B\[0m/g, '</span>'); // Reset
            // Remove any other unmapped ANSI codes
            html = html.replace(/\x1B\[[0-9;]*[a-zA-Z]/g, '');
            return html;
        }

        function appendTerminal(text) {
            const htmlText = ansiToHtml(text);
            terminal.innerHTML += htmlText + '\n';
            // Limit terminal text lines
            const lines = terminal.innerHTML.split('\n');
            if (lines.length > 200) {
                terminal.innerHTML = lines.slice(lines.length - 200).join('\n');
            }
            terminal.scrollTop = terminal.scrollHeight;
        }

        // Draw graph
        function updateGraph(s2, s4) {
            speedHistory.m2.push(s2);
            speedHistory.m4.push(s4);
            if (speedHistory.m2.length > maxHistoryLen) {
                speedHistory.m2.shift();
                speedHistory.m4.shift();
            }

            ctx.clearRect(0, 0, canvas.width, canvas.height);

            // Draw Grid
            ctx.strokeStyle = '#222';
            ctx.lineWidth = 1;
            for (let i = 1; i < 4; i++) {
                let y = (canvas.height / 4) * i;
                ctx.beginPath();
                ctx.moveTo(0, y);
                ctx.lineTo(canvas.width, y);
                ctx.stroke();
            }

            // Draw Zero line
            ctx.strokeStyle = '#444';
            ctx.beginPath();
            ctx.moveTo(0, canvas.height / 2);
            ctx.lineTo(canvas.width, canvas.height / 2);
            ctx.stroke();

            // Plot curves
            const drawCurve = (data, color) => {
                if (data.length < 2) return;
                ctx.strokeStyle = color;
                ctx.lineWidth = 2.5;
                ctx.beginPath();
                for (let i = 0; i < data.length; i++) {
                    const x = (canvas.width / (maxHistoryLen - 1)) * i;
                    // Max speed mapping to ±0.6 m/s
                    const y = (canvas.height / 2) - (data[i] / 0.6) * (canvas.height / 2);
                    if (i === 0) ctx.moveTo(x, y);
                    else ctx.lineTo(x, y);
                }
                ctx.stroke();
            };

            drawCurve(speedHistory.m2, '#3b82f6'); // M2 Blue
            drawCurve(speedHistory.m4, '#10b981'); // M4 Green
        }

        // Commands send Helper
        function sendCommand(cmdStr) {
            if (ws && ws.readyState === WebSocket.OPEN) {
                ws.send(cmdStr);
            } else {
                appendTerminal('[Error] 웹소켓이 연결되어 있지 않습니다.');
            }
        }

        // Button Listeners
        document.getElementById('btnSend').onclick = () => {
            const val = cmdInput.value.trim();
            if (val) {
                sendCommand(val);
                cmdInput.value = '';
            }
        };
        cmdInput.onkeydown = (e) => {
            if (e.key === 'Enter') {
                document.getElementById('btnSend').click();
            }
        };

        let currentMoveMode = 's'; // 's': stop, 'f': forward, 'b': backward

        document.getElementById('btnToggleMon').onclick = () => sendCommand('m');
        document.getElementById('btnStop').onclick = () => {
            currentMoveMode = 's';
            sendCommand('s');
        };
        document.getElementById('btnForward').onclick = () => {
            currentMoveMode = 'f';
            const spd = targetSpeed.value;
            sendCommand(`f ${spd}`);
        };
        document.getElementById('btnBackward').onclick = () => {
            currentMoveMode = 'b';
            const spd = targetSpeed.value;
            sendCommand(`b ${spd}`);
        };

        // 실시간 속도 조절 반영
        targetSpeed.oninput = () => {
            document.getElementById('speedVal').innerText = targetSpeed.value;
            if (currentMoveMode === 'f') {
                sendCommand(`f ${targetSpeed.value}`);
            } else if (currentMoveMode === 'b') {
                sendCommand(`b ${targetSpeed.value}`);
            }
        };

        document.getElementById('btnUpdatePID').onclick = () => {
            const p = document.getElementById('pidP').value;
            const i = document.getElementById('pidI').value;
            const d = document.getElementById('pidD').value;
            sendCommand(`pid ${p} ${i} ${d}`);
        };

        // Wi-Fi Scan & Provisioning
        const wifiListDiv = document.getElementById('wifiList');
        document.getElementById('btnScanWiFi').onclick = () => {
            wifiListDiv.style.display = 'block';
            wifiListDiv.innerHTML = '<div style="padding:8px; text-align:center; color:var(--text-muted);">Wi-Fi 스캔 중...</div>';
            fetch('/api/scan')
                .then(res => res.json())
                .then(data => {
                    wifiListDiv.innerHTML = '';
                    if (data.length === 0) {
                        wifiListDiv.innerHTML = '<div style="padding:8px; text-align:center; color:var(--text-muted);">Wi-Fi 네트워크 없음</div>';
                    }
                    data.forEach(ap => {
                        const item = document.createElement('div');
                        item.className = 'wifi-item';
                        item.innerHTML = `<span>${ap.ssid}</span><span style="color:var(--text-muted);">${ap.rssi} dBm</span>`;
                        item.onclick = () => {
                            document.getElementById('wifiSSID').value = ap.ssid;
                        };
                        wifiListDiv.appendChild(item);
                    });
                })
                .catch(err => {
                    wifiListDiv.innerHTML = `<div style="padding:8px; text-align:center; color:var(--danger);">스캔 실패: ${err.message}</div>`;
                });
        };

        document.getElementById('btnConnectWiFi').onclick = () => {
            const ssid = document.getElementById('wifiSSID').value.trim();
            const pass = document.getElementById('wifiPass').value.trim();
            if (!ssid) {
                alert('SSID를 입력해 주세요.');
                return;
            }
            if (confirm(`공유기 [ ${ssid} ] 에 연결하고 저장하시겠습니까? 로봇이 재시작됩니다.`)) {
                fetch('/api/wifi', {
                    method: 'POST',
                    headers: { 'Content-Type': 'application/json' },
                    body: JSON.stringify({ ssid, pass })
                })
                .then(res => res.text())
                .then(msg => {
                    alert(msg);
                })
                .catch(err => {
                    alert(`요청 오류: ${err.message}`);
                });
            }
        };

        // OTA Handler
        const otaFileInput = document.getElementById('otaFileInput');
        const otaDropzone = document.getElementById('otaDropzone');
        const otaFileName = document.getElementById('otaFileName');
        const otaProgressBar = document.getElementById('otaProgressBar');
        const otaProgressFill = document.getElementById('otaProgressFill');
        const btnUploadOTA = document.getElementById('btnUploadOTA');
        let selectedOtaFile = null;

        otaDropzone.onclick = () => otaFileInput.click();
        otaFileInput.onchange = (e) => {
            if (e.target.files.length > 0) {
                setOtaFile(e.target.files[0]);
            }
        };

        otaDropzone.ondragover = (e) => { e.preventDefault(); otaDropzone.style.borderColor = 'var(--primary)'; };
        otaDropzone.ondragleave = () => { otaDropzone.style.borderColor = 'var(--border-color)'; };
        otaDropzone.ondrop = (e) => {
            e.preventDefault();
            otaDropzone.style.borderColor = 'var(--border-color)';
            if (e.dataTransfer.files.length > 0) {
                setOtaFile(e.dataTransfer.files[0]);
            }
        };

        function setOtaFile(file) {
            if (!file.name.endsWith('.bin')) {
                alert('올바른 펌웨어 파일(.bin)이 아닙니다.');
                return;
            }
            selectedOtaFile = file;
            otaFileName.innerText = `${file.name} (${(file.size / 1024 / 1024).toFixed(2)} MB)`;
            btnUploadOTA.style.display = 'block';
        }

        btnUploadOTA.onclick = () => {
            if (!selectedOtaFile) return;

            otaProgressBar.style.display = 'block';
            btnUploadOTA.disabled = true;

            const xhr = new XMLHttpRequest();
            xhr.open('POST', '/ota');
            xhr.setRequestHeader('Content-Type', 'application/octet-stream');

            xhr.upload.onprogress = (e) => {
                if (e.lengthComputable) {
                    const percent = (e.loaded / e.total) * 100;
                    otaProgressFill.style.width = percent + '%';
                }
            };

            xhr.onload = () => {
                if (xhr.status === 200) {
                    alert('업로드 완료! 로봇이 재시작됩니다.');
                    window.location.reload();
                } else {
                    alert(`업로드 실패 (에러코드: ${xhr.status}): ${xhr.responseText}`);
                    otaProgressBar.style.display = 'none';
                    btnUploadOTA.disabled = false;
                }
            };

            xhr.onerror = () => {
                alert('서버 전송 중 네트워크 에러 발생');
                otaProgressBar.style.display = 'none';
                btnUploadOTA.disabled = false;
            };

            xhr.send(selectedOtaFile);
        };

        // Station 모드 진입 시 Wi-Fi 설정 숨김 처리
        const wifiCard = document.querySelector('.card:has(#btnScanWiFi)');
        if (wifiCard && window.location.hostname !== '192.168.4.1') {
            wifiCard.style.display = 'none';
        }

        // Start connection
        connectWS();
    </script>
</body>
</html>
)rawhtml";

#endif
