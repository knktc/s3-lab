#pragma once

static const char INDEX_HTML[] = R"HTML(<!DOCTYPE html>
<html lang="zh-CN">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1.0">
<title>S3-Lab 控制台</title>
<style>
  :root {
    --bg: #0f172a; --card: #1e293b; --border: #334155;
    --text: #f8fafc; --muted: #94a3b8; --accent: #38bdf8;
    --green: #22c55e; --red: #ef4444; --amber: #f59e0b;
  }
  * { box-sizing: border-box; }
  body {
    margin: 0; padding: 16px; background: var(--bg); color: var(--text);
    font-family: -apple-system, BlinkMacSystemFont, "Segoe UI", Roboto, sans-serif;
  }
  .container { max-width: 840px; margin: 0 auto; display: grid; gap: 16px; }
  h1 { margin: 0; font-size: 1.3rem; display: flex; align-items: center; justify-content: space-between; flex-wrap: wrap; gap: 8px; }
  .badge { font-size: 0.8rem; background: #0284c7; padding: 4px 10px; border-radius: 999px; }
  .tabs { display: flex; gap: 8px; }
  .tab {
    flex: 1; padding: 10px 14px; border-radius: 10px; border: 1px solid var(--border);
    background: var(--card); color: var(--muted); font-weight: 600; cursor: pointer; text-align: center;
  }
  .tab.active { background: #0284c7; border-color: #0ea5e9; color: #fff; }
  .panel { display: none; gap: 16px; }
  .panel.active { display: grid; }
  .card {
    background: var(--card); border: 1px solid var(--border);
    border-radius: 12px; padding: 16px;
  }
  .card h2 { margin: 0 0 12px; font-size: 1rem; color: var(--accent); }
  .status-grid {
    display: grid; grid-template-columns: repeat(auto-fit, minmax(120px, 1fr)); gap: 10px;
    font-size: 0.86rem; color: var(--muted);
  }
  .status-item b { display: block; color: var(--text); font-size: 0.98rem; margin-top: 2px; }
  .row { display: flex; flex-wrap: wrap; gap: 10px; align-items: center; margin-bottom: 12px; }
  .row:last-child { margin-bottom: 0; }
  button {
    background: #334155; color: var(--text); border: 1px solid #475569;
    padding: 8px 14px; border-radius: 8px; cursor: pointer; font-size: 0.9rem;
    transition: background 0.15s, transform 0.05s; user-select: none;
  }
  button:hover { background: #475569; }
  button:active { transform: scale(0.96); }
  button.primary { background: #0284c7; border-color: #0ea5e9; }
  button.primary:hover { background: #0369a1; }
  button.danger { background: #b91c1c; border-color: #ef4444; }
  button.danger:hover { background: #991b1b; }
  button.success { background: #15803d; border-color: #22c55e; }
  button.success:hover { background: #166534; }
  .dpad {
    display: grid; grid-template-columns: repeat(3, minmax(84px, 120px));
    gap: 10px; justify-content: center; margin: 8px 0 16px;
  }
  .dpad button { height: 54px; font-size: 1rem; font-weight: 600; }
  .wheels-grid {
    display: grid; grid-template-columns: repeat(auto-fit, minmax(175px, 1fr)); gap: 10px;
  }
  .wheel-box {
    background: #0f172a; border: 1px solid var(--border); border-radius: 10px; padding: 10px;
  }
  .wheel-head { display: flex; justify-content: space-between; margin-bottom: 8px; font-size: 0.9rem; }
  .wheel-btns { display: flex; gap: 6px; }
  .wheel-btns button { flex: 1; padding: 6px 4px; font-size: 0.82rem; }
  .swatch { width: 38px; height: 34px; padding: 0; border-radius: 8px; border: 2px solid #64748b; }
  input[type="text"], input[type="number"] {
    background: #0f172a; color: var(--text); border: 1px solid var(--border);
    padding: 7px 10px; border-radius: 8px; font-size: 0.9rem;
  }
  input[type="number"] { width: 76px; }
  input[type="range"] { flex: 1; min-width: 160px; accent-color: var(--accent); }
  label { font-size: 0.88rem; color: var(--muted); display: flex; align-items: center; gap: 6px; }
  .hint { font-size: 0.82rem; color: var(--muted); text-align: center; margin-top: 6px; }
  #toast {
    position: fixed; bottom: 16px; right: 16px; background: #0ea5e9; color: #0f172a;
    padding: 8px 14px; border-radius: 8px; font-weight: 600; font-size: 0.88rem;
    opacity: 0; transition: opacity 0.2s; pointer-events: none;
  }
  #toast.show { opacity: 1; }
</style>
</head>
<body>
<div class="container">
  <h1>
    <span>S3-Lab 硬件调试台</span>
    <span class="badge" id="resBadge">240 × 320</span>
  </h1>

  <div class="tabs">
    <div class="tab active" id="tabCar" onclick="switchTab('car')">四驱小车控制 (2×DRV8833)</div>
    <div class="tab" id="tabDisp" onclick="switchTab('disp')">ST7789 显示屏调试</div>
  </div>

  <!-- ================= 四驱小车控制面板 ================= -->
  <div class="panel active" id="panelCar">
    <div class="card">
      <h2>四驱状态</h2>
      <div class="status-grid">
        <div class="status-item">当前动作<b id="carAction">STOP</b></div>
        <div class="status-item">目标速度<b id="carSpeed">60%</b></div>
        <div class="status-item">驱动使能 (STBY)<b id="carEn">ON</b></div>
        <div class="status-item">Xbox 手柄 (BLE)<b id="xboxStatus">扫描中...</b></div>
        <div class="status-item">Wi-Fi SSID<b id="carSsid">-</b></div>
      </div>
    </div>

    <div class="card">
      <h2>方向控制</h2>
      <div class="dpad">
        <div></div>
        <button class="primary" onclick="carCmd('forward')">↑ 前进</button>
        <div></div>
        <button class="primary" onclick="carCmd('left')">← 左转</button>
        <button class="danger" onclick="carCmd('stop')">■ 停止</button>
        <button class="primary" onclick="carCmd('right')">→ 右转</button>
        <div></div>
        <button class="primary" onclick="carCmd('backward')">↓ 后退</button>
        <div></div>
      </div>
      <div class="row">
        <label>速度 <span id="carSpeedVal">60%</span></label>
        <input type="range" id="carSpeedRange" min="20" max="100" value="60"
               oninput="document.getElementById('carSpeedVal').textContent=this.value+'%'"
               onchange="sendCar({action:'speed', value:Number(this.value)})">
      </div>
      <div class="row">
        <button class="danger" onclick="carCmd('brake')">紧急刹车 (Brake)</button>
        <button class="success" onclick="sendCar({action:'enable', value:true})">使能驱动 (STBY=HIGH)</button>
        <button onclick="sendCar({action:'enable', value:false})">待机断电 (STBY=LOW)</button>
      </div>
      <div class="hint">支持键盘控制：W 前进 / S 后退 / A 左转 / D 右转 / 空格 停止</div>
    </div>

    <div class="card">
      <h2>单轮独立测试（用于校准接线正反转）</h2>
      <div class="wheels-grid">
        <div class="wheel-box">
          <div class="wheel-head"><span>左前 FL (DRV1-A)</span><b id="wFL">0%</b></div>
          <div class="wheel-btns">
            <button class="success" onclick="testWheel(0, 1)">正转</button>
            <button onclick="testWheel(0, 0)">停</button>
            <button class="danger" onclick="testWheel(0, -1)">反转</button>
          </div>
        </div>
        <div class="wheel-box">
          <div class="wheel-head"><span>右前 FR (DRV1-B)</span><b id="wFR">0%</b></div>
          <div class="wheel-btns">
            <button class="success" onclick="testWheel(1, 1)">正转</button>
            <button onclick="testWheel(1, 0)">停</button>
            <button class="danger" onclick="testWheel(1, -1)">反转</button>
          </div>
        </div>
        <div class="wheel-box">
          <div class="wheel-head"><span>左后 RL (DRV2-A)</span><b id="wRL">0%</b></div>
          <div class="wheel-btns">
            <button class="success" onclick="testWheel(2, 1)">正转</button>
            <button onclick="testWheel(2, 0)">停</button>
            <button class="danger" onclick="testWheel(2, -1)">反转</button>
          </div>
        </div>
        <div class="wheel-box">
          <div class="wheel-head"><span>右后 RR (DRV2-B)</span><b id="wRR">0%</b></div>
          <div class="wheel-btns">
            <button class="success" onclick="testWheel(3, 1)">正转</button>
            <button onclick="testWheel(3, 0)">停</button>
            <button class="danger" onclick="testWheel(3, -1)">反转</button>
          </div>
        </div>
      </div>
    </div>
  </div>

  <!-- ================= ST7789 显示屏调试面板 ================= -->
  <div class="panel" id="panelDisp">
    <div class="card">
      <h2>设备状态</h2>
      <div class="status-grid">
        <div class="status-item">屏幕状态<b id="stPower">-</b></div>
        <div class="status-item">背光亮度<b id="stBright">-</b></div>
        <div class="status-item">旋转角度<b id="stRot">-</b></div>
        <div class="status-item">颜色反转<b id="stInvert">-</b></div>
        <div class="status-item">Wi-Fi SSID<b id="stSsid">-</b></div>
        <div class="status-item">可用内存<b id="stHeap">-</b></div>
      </div>
    </div>

    <div class="card">
      <h2>硬件控制</h2>
      <div class="row">
        <label>背光亮度 <span id="brightVal">80%</span></label>
        <input type="range" id="brightRange" min="0" max="100" value="80"
               oninput="document.getElementById('brightVal').textContent=this.value+'%'"
               onchange="sendCmd({action:'backlight', value:Number(this.value)})">
      </div>
      <div class="row">
        <button class="primary" onclick="sendCmd({action:'clear'})">清屏 (黑屏)</button>
        <button onclick="sendCmd({action:'home'})">显示状态页</button>
        <button onclick="sendCmd({action:'power', value:true})">开屏</button>
        <button onclick="sendCmd({action:'power', value:false})">关屏</button>
        <button onclick="sendCmd({action:'invert', value:true})">开启反色</button>
        <button onclick="sendCmd({action:'invert', value:false})">关闭反色</button>
      </div>
      <div class="row">
        <label>屏幕方向:</label>
        <button onclick="sendCmd({action:'rotation', value:0})">0° (竖屏)</button>
        <button onclick="sendCmd({action:'rotation', value:1})">90° (横屏)</button>
        <button onclick="sendCmd({action:'rotation', value:2})">180° (倒竖)</button>
        <button onclick="sendCmd({action:'rotation', value:3})">270° (倒横)</button>
      </div>
    </div>

    <div class="card">
      <h2>纯色填充测试</h2>
      <div class="row">
        <button class="swatch" style="background:#FF0000" title="红" onclick="fill('#FF0000')"></button>
        <button class="swatch" style="background:#00FF00" title="绿" onclick="fill('#00FF00')"></button>
        <button class="swatch" style="background:#0000FF" title="蓝" onclick="fill('#0000FF')"></button>
        <button class="swatch" style="background:#FFFFFF" title="白" onclick="fill('#FFFFFF')"></button>
        <button class="swatch" style="background:#000000" title="黑" onclick="fill('#000000')"></button>
        <button class="swatch" style="background:#FFFF00" title="黄" onclick="fill('#FFFF00')"></button>
        <button class="swatch" style="background:#00FFFF" title="青" onclick="fill('#00FFFF')"></button>
        <button class="swatch" style="background:#FF00FF" title="品红" onclick="fill('#FF00FF')"></button>
        <label>自定义 <input type="color" id="customColor" value="#38bdf8"></label>
        <button class="primary" onclick="fill(document.getElementById('customColor').value)">填充</button>
      </div>
    </div>

    <div class="card">
      <h2>测试图案</h2>
      <div class="row">
        <button onclick="sendCmd({action:'pattern', name:'bars'})">彩条 (Color Bars)</button>
        <button onclick="sendCmd({action:'pattern', name:'grid'})">网格 (Grid)</button>
        <button onclick="sendCmd({action:'pattern', name:'checker'})">棋盘格 (Checker)</button>
        <button onclick="sendCmd({action:'pattern', name:'gradient'})">RGB 渐变</button>
        <button onclick="sendCmd({action:'pattern', name:'border'})">边框与准星</button>
      </div>
    </div>

    <div class="card">
      <h2>文字与矩形绘制</h2>
      <div class="row">
        <input type="text" id="txtInput" value="Hello ESP32-S3!" style="flex:1; min-width:180px;">
        <label>X <input type="number" id="txtX" value="16"></label>
        <label>Y <input type="number" id="txtY" value="40"></label>
        <label>字号 <input type="number" id="txtScale" value="2" min="1" max="6"></label>
        <label>字色 <input type="color" id="txtFg" value="#FFFFFF"></label>
        <label>底色 <input type="color" id="txtBg" value="#0F172A"></label>
        <button class="primary" onclick="drawText()">显示文字</button>
      </div>
      <div class="row">
        <label>矩形 X <input type="number" id="rX" value="40"></label>
        <label>Y <input type="number" id="rY" value="100"></label>
        <label>W <input type="number" id="rW" value="120"></label>
        <label>H <input type="number" id="rH" value="80"></label>
        <label>颜色 <input type="color" id="rColor" value="#22C55E"></label>
        <button onclick="drawRect()">绘制矩形</button>
      </div>
    </div>
  </div>
</div>

<div id="toast">已发送</div>

<script>
function switchTab(name) {
  document.getElementById('tabCar').classList.toggle('active', name === 'car');
  document.getElementById('tabDisp').classList.toggle('active', name === 'disp');
  document.getElementById('panelCar').classList.toggle('active', name === 'car');
  document.getElementById('panelDisp').classList.toggle('active', name === 'disp');
}

function toast(msg) {
  const t = document.getElementById('toast');
  t.textContent = msg;
  t.classList.add('show');
  setTimeout(() => t.classList.remove('show'), 1000);
}

async function refreshStatus() {
  try {
    const res = await fetch('/api/status');
    const d = await res.json();
    document.getElementById('resBadge').textContent = d.width + ' × ' + d.height;
    document.getElementById('stPower').textContent = d.power_on ? '开启' : '关闭';
    document.getElementById('stBright').textContent = d.brightness + '%';
    document.getElementById('stRot').textContent = (d.rotation * 90) + '°';
    document.getElementById('stInvert').textContent = d.invert ? '开启' : '关闭';
    document.getElementById('stSsid').textContent = d.ssid || '-';
    document.getElementById('carSsid').textContent = d.ssid || '-';
    document.getElementById('stHeap').textContent = Math.round(d.free_heap / 1024) + ' KB';
    document.getElementById('brightRange').value = d.brightness;
    document.getElementById('brightVal').textContent = d.brightness + '%';

    if (d.car) {
      document.getElementById('carAction').textContent = d.car.action;
      document.getElementById('carSpeed').textContent = d.car.speed + '%';
      document.getElementById('carEn').textContent = d.car.enabled ? 'ON' : 'OFF';
      document.getElementById('carSpeedRange').value = d.car.speed;
      document.getElementById('carSpeedVal').textContent = d.car.speed + '%';
      document.getElementById('wFL').textContent = (d.car.fl > 0 ? '+' : '') + d.car.fl + '%';
      document.getElementById('wFR').textContent = (d.car.fr > 0 ? '+' : '') + d.car.fr + '%';
      document.getElementById('wRL').textContent = (d.car.rl > 0 ? '+' : '') + d.car.rl + '%';
      document.getElementById('wRR').textContent = (d.car.rr > 0 ? '+' : '') + d.car.rr + '%';
    }
    if (d.xbox) {
      const el = document.getElementById('xboxStatus');
      if (d.xbox.connected) el.textContent = '已连接 (' + (d.xbox.name || 'Xbox') + ')';
      else el.textContent = d.xbox.scanning ? 'BLE 扫描中...' : '未连接';
    }
  } catch (e) {}
}

async function sendCmd(payload) {
  try {
    const res = await fetch('/api/control', {
      method: 'POST',
      headers: {'Content-Type': 'application/json'},
      body: JSON.stringify(payload)
    });
    if (res.ok) { toast('执行成功'); refreshStatus(); }
    else { toast('请求失败'); }
  } catch (e) { toast('网络错误'); }
}

async function sendCar(payload) {
  try {
    const res = await fetch('/api/car', {
      method: 'POST',
      headers: {'Content-Type': 'application/json'},
      body: JSON.stringify(payload)
    });
    if (res.ok) { refreshStatus(); }
    else { toast('控制失败'); }
  } catch (e) { toast('网络错误'); }
}

function carCmd(cmd) {
  const speed = Number(document.getElementById('carSpeedRange').value);
  sendCar({action: 'move', cmd, speed});
}

function testWheel(id, dir) {
  const speed = Number(document.getElementById('carSpeedRange').value) * dir;
  sendCar({action: 'motor', id, speed});
}

function fill(color) { sendCmd({action: 'fill', color}); }

function drawText() {
  sendCmd({
    action: 'text',
    text: document.getElementById('txtInput').value,
    x: Number(document.getElementById('txtX').value),
    y: Number(document.getElementById('txtY').value),
    scale: Number(document.getElementById('txtScale').value),
    fg: document.getElementById('txtFg').value,
    bg: document.getElementById('txtBg').value
  });
}

function drawRect() {
  sendCmd({
    action: 'rect',
    x: Number(document.getElementById('rX').value),
    y: Number(document.getElementById('rY').value),
    w: Number(document.getElementById('rW').value),
    h: Number(document.getElementById('rH').value),
    color: document.getElementById('rColor').value
  });
}

document.addEventListener('keydown', (e) => {
  if (e.target.tagName === 'INPUT' || e.repeat) return;
  const k = e.key.toLowerCase();
  if (k === 'w') carCmd('forward');
  else if (k === 's') carCmd('backward');
  else if (k === 'a') carCmd('left');
  else if (k === 'd') carCmd('right');
  else if (k === ' ') { e.preventDefault(); carCmd('stop'); }
});

refreshStatus();
</script>
</body>
</html>)HTML";
