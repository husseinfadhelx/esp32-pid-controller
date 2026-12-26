const char HTML_PAGE[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width,initial-scale=1,user-scalable=no">
<title>PID Controller</title>
<style>
*{margin:0;padding:0;box-sizing:border-box}
:root{
  --bg:#0a0e1a;--card:rgba(255,255,255,0.04);--border:rgba(255,255,255,0.08);
  --cyan:#00d4ff;--purple:#7c4dff;--coral:#ff6b6b;--gold:#ffa502;--red:#ff4757;
  --green:#2ed573;--text:#e8e8e8;--dim:rgba(255,255,255,0.45);
}
body{
  font-family:-apple-system,BlinkMacSystemFont,'Segoe UI',system-ui,sans-serif;
  background:linear-gradient(135deg,#0a0e1a 0%,#141825 50%,#0d1220 100%);
  color:var(--text);min-height:100vh;padding:12px;
  -webkit-tap-highlight-color:transparent;
  -webkit-user-select:none;user-select:none;
}
.app{max-width:520px;margin:0 auto}

/* Header */
.header{
  display:flex;align-items:center;justify-content:space-between;
  padding:16px 0 12px;
}
.header h1{font-size:1.15rem;font-weight:700;letter-spacing:1px}
.header h1 span{color:var(--cyan)}
.status{
  display:flex;align-items:center;gap:6px;
  font-size:.72rem;color:var(--dim);
}
.status .dot{
  width:7px;height:7px;border-radius:50%;background:var(--green);
  box-shadow:0 0 6px var(--green);
}
.status.off .dot{background:var(--red);box-shadow:0 0 6px var(--red)}

/* Parameter Cards */
.params{display:grid;grid-template-columns:1fr 1fr;gap:10px;margin-bottom:14px}
.pcard{
  background:var(--card);border:1px solid var(--border);
  border-radius:14px;padding:14px;cursor:pointer;
  transition:all .25s ease;position:relative;overflow:hidden;
}
.pcard:active{transform:scale(.97)}
.pcard.active{
  border-color:var(--cyan);
  box-shadow:0 0 18px rgba(0,212,255,.15),inset 0 0 18px rgba(0,212,255,.03);
}
.pcard.active::before{
  content:'';position:absolute;top:0;left:0;right:0;height:2px;
  background:linear-gradient(90deg,transparent,var(--cyan),transparent);
  animation:glow 2s ease-in-out infinite;
}
@keyframes glow{0%,100%{opacity:.4}50%{opacity:1}}
.pcard .label{
  font-size:.65rem;font-weight:600;letter-spacing:1.5px;
  color:var(--dim);text-transform:uppercase;margin-bottom:8px;
}
.pcard.active .label{color:var(--cyan)}
.pcard .value{
  font-size:1.5rem;font-weight:700;
  font-family:'SF Mono',Consolas,'Courier New',monospace;
  margin-bottom:10px;line-height:1;
}
.pcard .bar-bg{
  height:4px;background:rgba(255,255,255,.06);border-radius:2px;overflow:hidden;
}
.pcard .bar-fill{
  height:100%;border-radius:2px;transition:width .2s ease;
  background:linear-gradient(90deg,var(--cyan),var(--purple));
}
.pcard.active .bar-fill{
  background:linear-gradient(90deg,var(--cyan),#00f0ff);
}

/* Step Selector */
.step-row{
  display:flex;align-items:center;gap:8px;margin-bottom:14px;
  flex-wrap:wrap;
}
.step-row .lbl{font-size:.7rem;color:var(--dim);font-weight:600;letter-spacing:1px}
.step-chips{display:flex;gap:5px;flex:1}
.schip{
  flex:1;padding:7px 0;text-align:center;
  font-size:.75rem;font-weight:600;
  font-family:'SF Mono',Consolas,monospace;
  background:var(--card);border:1px solid var(--border);
  border-radius:8px;color:var(--dim);cursor:pointer;
  transition:all .2s ease;
}
.schip:active{transform:scale(.93)}
.schip.active{
  background:rgba(0,212,255,.12);border-color:var(--cyan);
  color:var(--cyan);box-shadow:0 0 10px rgba(0,212,255,.15);
}

/* Control Buttons */
.controls{display:grid;grid-template-columns:1fr 1fr 1fr;gap:8px;margin-bottom:14px}
.cbtn{
  padding:14px 8px;border:none;border-radius:12px;
  font-size:.82rem;font-weight:700;cursor:pointer;
  transition:all .15s ease;color:#fff;letter-spacing:.5px;
  display:flex;align-items:center;justify-content:center;gap:6px;
}
.cbtn:active{transform:scale(.93)}
.cbtn.select{background:linear-gradient(135deg,#7c4dff,#6c5ce7)}
.cbtn.up{background:linear-gradient(135deg,#00d4ff,#00b4d8)}
.cbtn.down{background:linear-gradient(135deg,#ff6b6b,#ee5a24)}
.cbtn.pressed{transform:scale(.91);filter:brightness(1.2)}
.reset-row{margin-bottom:16px}
.rbtn{
  width:100%;padding:12px;border:2px solid var(--red);
  border-radius:12px;background:transparent;color:var(--red);
  font-size:.8rem;font-weight:700;cursor:pointer;
  transition:all .2s ease;letter-spacing:1px;
}
.rbtn:active{background:var(--red);color:#fff;transform:scale(.97)}

/* Graph */
.graph-box{
  background:var(--card);border:1px solid var(--border);
  border-radius:14px;padding:14px;
}
.graph-head{
  display:flex;justify-content:space-between;align-items:center;
  margin-bottom:10px;
}
.graph-head .title{font-size:.75rem;font-weight:600;letter-spacing:1px}
.legend{display:flex;gap:12px}
.legend span{font-size:.65rem;font-weight:600;display:flex;align-items:center;gap:4px}
.legend .lsp{color:var(--cyan)}
.legend .lpv{color:var(--coral)}
.legend .ln{width:14px;height:2px;border-radius:1px;display:inline-block}
.legend .lsp .ln{background:var(--cyan)}
.legend .lpv .ln{background:var(--coral)}
canvas{width:100%;height:180px;border-radius:8px;display:block}
.graph-vals{
  display:flex;justify-content:center;gap:24px;margin-top:10px;
  font-size:.75rem;color:var(--dim);
}
.graph-vals strong{font-family:'SF Mono',Consolas,monospace}
.graph-vals .sv{color:var(--cyan)}
.graph-vals .pv{color:var(--coral)}

/* Footer */
.footer{
  text-align:center;padding:14px 0;font-size:.6rem;
  color:rgba(255,255,255,.2);letter-spacing:.5px;
}
</style>
</head>
<body>
<div class="app">

  <div class="header">
    <h1>&#127899; <span>PID</span> Controller</h1>
    <div class="status" id="status"><div class="dot"></div><span>Connected</span></div>
  </div>

  <div class="params">
    <div class="pcard active" data-p="0" onclick="selParam(0)">
      <div class="label">SETPOINT</div>
      <div class="value" id="v0">180.0</div>
      <div class="bar-bg"><div class="bar-fill" id="b0" style="width:50%"></div></div>
    </div>
    <div class="pcard" data-p="1" onclick="selParam(1)">
      <div class="label">Kp GAIN</div>
      <div class="value" id="v1">1.0000</div>
      <div class="bar-bg"><div class="bar-fill" id="b1" style="width:10%"></div></div>
    </div>
    <div class="pcard" data-p="2" onclick="selParam(2)">
      <div class="label">Ki GAIN</div>
      <div class="value" id="v2">0.1000</div>
      <div class="bar-bg"><div class="bar-fill" id="b2" style="width:2%"></div></div>
    </div>
    <div class="pcard" data-p="3" onclick="selParam(3)">
      <div class="label">Kd GAIN</div>
      <div class="value" id="v3">0.0500</div>
      <div class="bar-bg"><div class="bar-fill" id="b3" style="width:5%"></div></div>
    </div>
  </div>

  <div class="step-row">
    <span class="lbl">STEP</span>
    <div class="step-chips">
      <div class="schip" data-s="0" onclick="selStep(0)">100</div>
      <div class="schip" data-s="1" onclick="selStep(1)">10</div>
      <div class="schip active" data-s="2" onclick="selStep(2)">1</div>
      <div class="schip" data-s="3" onclick="selStep(3)">0.1</div>
      <div class="schip" data-s="4" onclick="selStep(4)">0.01</div>
    </div>
  </div>

  <div class="controls">
    <button class="cbtn select" onclick="cmd('select')">&#9654; SEL</button>
    <button class="cbtn up" id="btnUp">&#9650; UP</button>
    <button class="cbtn down" id="btnDn">&#9660; DOWN</button>
  </div>
  <div class="reset-row">
    <button class="rbtn" onclick="cmd('reset')">&#8635; RESET ALL</button>
  </div>

  <div class="graph-box">
    <div class="graph-head">
      <span class="title">SP vs PV</span>
      <div class="legend">
        <span class="lsp"><span class="ln"></span>SP</span>
        <span class="lpv"><span class="ln"></span>PV</span>
      </div>
    </div>
    <canvas id="graph"></canvas>
    <div class="graph-vals">
      <span>SP: <strong class="sv" id="gsp">180.0&deg;</strong></span>
      <span>PV: <strong class="pv" id="gpv">0.0&deg;</strong></span>
    </div>
  </div>

  <div class="footer">ESP32 PID Controller &bull; 192.168.4.1</div>
</div>

<script>
const MAX=[360,10,5,1], DEC=[1,4,4,4];
let spHist=[],pvHist=[];
const MAXPTS=200;
let holdT=null,holdI=null;

function cmd(a){
  fetch('/cmd?action='+a).then(r=>r.json()).then(upd).catch(()=>{
    document.getElementById('status').classList.add('off');
  });
}

function selParam(p){cmd('select&param='+p)}
function selStep(s){cmd('step&idx='+s)}

function upd(d){
  document.getElementById('status').classList.remove('off');
  document.getElementById('v0').textContent=d.sp.toFixed(1);
  document.getElementById('v1').textContent=d.kp.toFixed(4);
  document.getElementById('v2').textContent=d.ki.toFixed(4);
  document.getElementById('v3').textContent=d.kd.toFixed(4);
  document.getElementById('b0').style.width=(d.sp/360*100)+'%';
  document.getElementById('b1').style.width=(d.kp/10*100)+'%';
  document.getElementById('b2').style.width=(d.ki/5*100)+'%';
  document.getElementById('b3').style.width=(d.kd/1*100)+'%';
  document.getElementById('gsp').innerHTML=d.sp.toFixed(1)+'&deg;';
  document.getElementById('gpv').innerHTML=d.pv.toFixed(1)+'&deg;';

  document.querySelectorAll('.pcard').forEach((c,i)=>{
    c.classList.toggle('active',i===d.active);
  });
  document.querySelectorAll('.schip').forEach((c,i)=>{
    c.classList.toggle('active',i===d.step);
  });

  spHist.push(d.sp);pvHist.push(d.pv);
  if(spHist.length>MAXPTS){spHist.shift();pvHist.shift();}
}

function poll(){
  fetch('/data').then(r=>r.json()).then(upd).catch(()=>{
    document.getElementById('status').classList.add('off');
  });
}
setInterval(poll,400);

function startHold(action){
  cmd(action);
  holdT=setTimeout(()=>{
    holdI=setInterval(()=>cmd(action),90);
  },450);
}
function stopHold(){clearTimeout(holdT);clearInterval(holdI);holdT=null;holdI=null;}

const bU=document.getElementById('btnUp');
const bD=document.getElementById('btnDn');
['mousedown','touchstart'].forEach(ev=>{
  bU.addEventListener(ev,e=>{e.preventDefault();bU.classList.add('pressed');startHold('up');});
  bD.addEventListener(ev,e=>{e.preventDefault();bD.classList.add('pressed');startHold('down');});
});
['mouseup','mouseleave','touchend','touchcancel'].forEach(ev=>{
  bU.addEventListener(ev,()=>{bU.classList.remove('pressed');stopHold();});
  bD.addEventListener(ev,()=>{bD.classList.remove('pressed');stopHold();});
});

/* Graph */
const cv=document.getElementById('graph');
const ctx=cv.getContext('2d');
function resizeCanvas(){
  const r=cv.getBoundingClientRect();
  cv.width=r.width*window.devicePixelRatio;
  cv.height=r.height*window.devicePixelRatio;
  ctx.scale(window.devicePixelRatio,window.devicePixelRatio);
}
resizeCanvas();
window.addEventListener('resize',resizeCanvas);

function drawGraph(){
  const w=cv.width/window.devicePixelRatio, h=cv.height/window.devicePixelRatio;
  ctx.clearRect(0,0,w,h);
  ctx.fillStyle='#0d1117';ctx.fillRect(0,0,w,h);

  // Grid
  ctx.strokeStyle='rgba(255,255,255,0.06)';ctx.lineWidth=1;
  ctx.fillStyle='rgba(255,255,255,0.25)';ctx.font='10px monospace';
  for(let v=0;v<=360;v+=90){
    let y=h-(v/360)*h;
    ctx.beginPath();ctx.moveTo(30,y);ctx.lineTo(w,y);ctx.stroke();
    ctx.fillText(v+'',2,y+3);
  }

  if(spHist.length<2){requestAnimationFrame(drawGraph);return;}

  // SP line (dashed)
  ctx.save();ctx.setLineDash([6,4]);ctx.strokeStyle='#00d4ff';ctx.lineWidth=2;
  ctx.beginPath();
  for(let i=0;i<spHist.length;i++){
    let x=30+(i/(spHist.length-1))*(w-30);
    let y=h-(spHist[i]/360)*h;
    i===0?ctx.moveTo(x,y):ctx.lineTo(x,y);
  }
  ctx.stroke();ctx.restore();

  // SP fill
  ctx.lineTo(30+(spHist.length-1)/(spHist.length-1)*(w-30),h);
  ctx.lineTo(30,h);ctx.closePath();
  ctx.fillStyle='rgba(0,212,255,0.06)';ctx.fill();

  // PV line (solid)
  ctx.strokeStyle='#ff6b6b';ctx.lineWidth=2;ctx.setLineDash([]);
  ctx.beginPath();
  for(let i=0;i<pvHist.length;i++){
    let x=30+(i/(pvHist.length-1))*(w-30);
    let y=h-(pvHist[i]/360)*h;
    i===0?ctx.moveTo(x,y):ctx.lineTo(x,y);
  }
  ctx.stroke();

  requestAnimationFrame(drawGraph);
}
drawGraph();
poll();
</script>
</body>
</html>
)rawliteral";
