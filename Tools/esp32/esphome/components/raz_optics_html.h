#pragma once
static const char RAZ_OPTICS_HTML[] = R"optics_eof(
<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,maximum-scale=1">
<title>RAZ SLM Optics &amp; Hologram Lab</title>
<style>
  :root { --bg:#0f172a; --card:#1e293b; --accent:#38bdf8; --ok:#22c55e; --warn:#f59e0b; --purp:#a78bfa; --teal:#2dd4bf; --err:#ef4444; --txt:#f1f5f9; --mut:#94a3b8; }
  * { box-sizing:border-box; }
  body { font-family:system-ui,-apple-system,sans-serif; background:var(--bg); color:var(--txt); margin:0; padding:12px; }
  .wrap { max-width:580px; margin:0 auto; }
  h1 { font-size:1.1rem; margin:0 0 10px; display:flex; justify-content:space-between; align-items:center; gap:6px; flex-wrap:wrap; }
  .badge { font-size:0.73rem; padding:4px 9px; border-radius:99px; background:#334155; font-weight:700; }
  .nav { display:flex; gap:6px; flex-wrap:wrap; margin-bottom:10px; }
  .nav a { flex:1 1 110px; text-align:center; text-decoration:none; padding:7px 6px; border-radius:7px; background:#1e293b; border:1px solid #334155; color:var(--mut); font-size:0.77rem; font-weight:700; }
  .nav a:hover { border-color:var(--accent); color:var(--txt); }
  .nav a.active { background:var(--accent); color:#0f172a; border-color:var(--accent); pointer-events:none; cursor:default; }
  .card { background:var(--card); border:1px solid #334155; border-radius:10px; padding:12px; margin-bottom:12px; }
  .card h2 { font-size:0.94rem; margin:0 0 8px; color:var(--accent); display:flex; justify-content:space-between; align-items:center; }
  .card.gal h2 { color:var(--purp); }
  .tabs { display:grid; grid-template-columns:1fr 1fr; gap:8px; margin-bottom:12px; }
  .tab { padding:10px; border:1px solid #334155; border-radius:8px; background:#1e293b; color:var(--mut); font-weight:700; cursor:pointer; text-align:center; font-size:0.86rem; }
  .tab.active { background:var(--accent); color:#0f172a; border-color:var(--accent); }
  .tab.active.teal { background:var(--teal); border-color:var(--teal); }
  label { display:block; font-size:0.76rem; color:var(--mut); margin-bottom:3px; }
  input[type="text"], input[type="number"], select { width:100%; padding:8px; border-radius:6px; border:1px solid #475569; background:#0f172a; color:var(--txt); font-family:monospace; margin-bottom:8px; font-size:0.83rem; }
  input[type="file"] { width:100%; padding:6px; border-radius:6px; border:1px dashed #475569; background:#0f172a; color:var(--txt); margin-bottom:8px; font-size:0.82rem; }
  input[type="range"] { width:100%; margin:2px 0 8px; accent-color:var(--accent); }
  input[type="color"] { width:100%; height:34px; border:1px solid #475569; border-radius:6px; background:#0f172a; padding:2px; margin-bottom:8px; }
  .chk-row { display:flex; align-items:center; gap:7px; font-size:0.78rem; color:var(--mut); margin:4px 0 8px; }
  .chk-row input { width:auto; margin:0; accent-color:var(--accent); }
  .row2 { display:grid; grid-template-columns:1fr 1fr; gap:8px; }
  .row3 { display:grid; grid-template-columns:1fr 1fr 1fr; gap:8px; }
  .btn-row { display:flex; gap:8px; flex-wrap:wrap; margin-top:6px; }
  button { flex:1; min-width:100px; padding:9px 10px; border:none; border-radius:7px; font-weight:700; font-size:0.82rem; cursor:pointer; background:var(--accent); color:#0f172a; }
  button.ok { background:var(--ok); }
  button.teal { background:var(--teal); }
  button.purp { background:var(--purp); }
  button.warn { background:var(--warn); }
  button.err { background:var(--err); color:#fff; }
  button.sec { background:#475569; color:var(--txt); }
  button:disabled { opacity:0.45; cursor:not-allowed; }
  .dual-preview { display:grid; grid-template-columns:1fr 1fr; gap:10px; background:#020617; border-radius:8px; padding:10px; border:1px solid #334155; margin-bottom:10px; }
  .pane { display:flex; flex-direction:column; align-items:center; text-align:center; }
  .pane-title { font-size:0.72rem; color:var(--mut); margin-bottom:5px; font-weight:700; }
  canvas { image-rendering:pixelated; border:1px solid #475569; background:#000; max-width:100%; }
  .bar-bg { width:100%; height:11px; background:#0f172a; border-radius:6px; overflow:hidden; margin:8px 0 2px; border:1px solid #334155; }
  .bar-fill { height:100%; width:0%; background:var(--ok); transition:width 0.1s; }
  .item { display:flex; align-items:center; justify-content:space-between; gap:8px; background:#0f172a; border:1px solid #334155; border-radius:7px; padding:8px; margin-bottom:6px; font-size:0.82rem; }
  .item-left { display:flex; align-items:center; gap:9px; min-width:0; cursor:pointer; flex:1; }
  .item-thumb { flex:0 0 auto; border:1px solid #475569; border-radius:4px; background:#000; }
  .item-thumb-remote { flex:0 0 auto; width:44px; height:44px; border:1px dashed #64748b; border-radius:4px; background:#020617; color:var(--warn); display:flex; flex-direction:column; align-items:center; justify-content:center; font-size:0.56rem; font-weight:700; line-height:1.15; text-align:center; font-family:monospace; }
  .item-actions { display:flex; gap:4px; flex:0 0 auto; align-items:center; }
  .item-meta { color:var(--mut); font-size:0.73rem; font-family:monospace; }
  .item button { flex:0 0 auto; min-width:30px; padding:5px 7px; font-size:0.78rem; }
  .toc-map { background:#020617; border:1px solid #334155; border-radius:7px; padding:8px; margin:6px 0 8px; font-family:monospace; font-size:0.72rem; color:var(--mut); line-height:1.4; max-height:120px; overflow:auto; white-space:pre-wrap; }
  .toc-status { font-size:0.75rem; font-family:monospace; background:#0f172a; border:1px solid #334155; border-radius:7px; padding:7px 9px; margin:4px 0 8px; color:var(--teal); line-height:1.35; }
  .toc-status.warn { border-color:var(--warn); color:var(--warn); }
  .toc-status.err { border-color:var(--err); color:var(--err); }
  .slot-prev-box { background:#020617; border:1px solid #334155; border-radius:8px; padding:9px; margin:8px 0; display:flex; flex-direction:column; align-items:center; gap:6px; }
  .slot-prev-hdr { width:100%; display:flex; justify-content:space-between; align-items:center; gap:6px; font-size:0.74rem; font-weight:700; color:var(--teal); }
  .slot-prev-hdr button { flex:0 0 auto; min-width:auto; padding:3px 8px; font-size:0.72rem; }
  .hint { font-size:0.76rem; color:var(--mut); margin-bottom:8px; line-height:1.35; }
  pre { background:#020617; padding:9px; border-radius:6px; font-size:0.74rem; max-height:150px; overflow:auto; margin:0; color:var(--mut); white-space:pre-wrap; word-break:break-word; }
  .hidden { display:none !important; }
</style>
</head>
<body>
<div class="wrap">
  <h1>
    RAZ SLM Optics Lab
    <span id="espBadge" class="badge">Ready</span>
  </h1>

  <div class="nav">
    <a href="/">Main Flasher</a>
    <a href="/studio">Image Studio</a>
    <a href="/optics" class="active" aria-current="page">Optics Lab</a>
    <a href="/settings">Settings &amp; Serial</a>
  </div>

  <!-- ESP32-C6 Connection -->
  <div class="card">
    <label>ESP32-C6 Bridge URL (Port 8080)</label>
    <div class="row2" style="grid-template-columns:1fr auto;align-items:center;">
      <input type="text" id="espUrl" value="http://192.168.1.50:8080" style="margin-bottom:0;">
      <button class="sec" id="btnProbe" onclick="probeVape()" style="flex:0 0 auto;">Probe Vape</button>
    </div>
  </div>

  <!-- Mode Switcher -->
  <div class="tabs">
    <div id="tabCgh" class="tab active" onclick="setTab('cgh')">Laser Hologram (CGH)</div>
    <div id="tabMask" class="tab" onclick="setTab('mask')">Optical Masks &amp; Gratings</div>
  </div>

  <!-- Live Dual Preview (SLM Pattern + Simulated Far-Field Laser Output) -->
  <div class="card">
    <div class="dual-preview">
      <div class="pane">
        <div class="pane-title">SLM Output (128×160)</div>
        <canvas id="slmCanvas" width="128" height="160" style="width:144px;height:180px;"></canvas>
      </div>
      <div class="pane">
        <div class="pane-title" id="simTitle">Simulated Laser Projection</div>
        <canvas id="simCanvas" width="256" height="256" style="width:180px;height:180px;"></canvas>
      </div>
    </div>

    <div class="row2">
      <div>
        <label>LCD Color Channel</label>
        <select id="lcdChannel" onchange="onChannelChange()">
          <option value="green">Green Only (532nm Laser)</option>
          <option value="gray">Grayscale RGB (Full Fill)</option>
          <option value="red">Red Only (650nm Laser)</option>
          <option value="blue">Blue Only (450nm Laser)</option>
        </select>
      </div>
      <div>
        <label>Laser Wavelength (nm)</label>
        <input type="number" id="lambdaNm" value="532" min="380" max="1064" onchange="onParamAutoUpdate()">
      </div>
    </div>

    <!-- Fast Flash & Playlist Actions -->
    <div class="btn-row">
      <button class="ok" id="btnFlashSingle" onclick="flashCurrentInstant()">Flash Live (~1.5s)</button>
      <button class="purp" onclick="addCurrentToPlaylist()">+ Add to Playlist</button>
      <button class="sec" onclick="downloadCurrentPng()">Save PNG</button>
    </div>
    <div class="hint" style="margin:6px 0 0;">Tip: <strong>Flash Live</strong> overwrites the full gallery from <code>0x000000</code>. To patch one existing slot safely, use <strong>Check TOC</strong> &rarr; <strong>&uarr;</strong> below.</div>
    <div class="bar-bg"><div id="progBar" class="bar-fill"></div></div>
  </div>

  <!-- TAB 1: GERCHBERG-SAXTON COMPUTER-GENERATED HOLOGRAM -->
  <div id="cghPanel" class="card">
    <h2>Gerchberg-Saxton Hologram Generator</h2>
    <div class="row2">
      <div>
        <label>Target Source</label>
        <select id="cghSrc" onchange="onCghSrcChange()">
          <option value="text">Text / Symbol</option>
          <option value="shape">Built-in Shape</option>
          <option value="image">Upload Image</option>
        </select>
      </div>
      <div>
        <label>SLM Modulation Mode</label>
        <select id="cghMod">
          <option value="phase">Phase-Only (1 Polarizer Peeled)</option>
          <option value="amp_gray">Amplitude Gray (2 Polarizers)</option>
          <option value="amp_bin">Amplitude Binary (High Contrast)</option>
        </select>
      </div>
    </div>

    <div id="cghTextRow">
      <label>Text to Project (1–5 bold characters work best)</label>
      <input type="text" id="cghText" value="RAZ" maxlength="10">
    </div>

    <div id="cghShapeRow" class="hidden">
      <label>Built-in Vector Target</label>
      <select id="cghShape">
        <option value="star">5-Point Star</option>
        <option value="heart">Heart</option>
        <option value="smile">Smiley Face</option>
        <option value="cross">Target Crosshair</option>
        <option value="spots">3×3 Multi-Spot Array</option>
        <option value="ring">Hollow Ring</option>
      </select>
    </div>

    <div id="cghImgRow" class="hidden">
      <label>Upload Target Image (high-contrast white-on-black works best)</label>
      <input type="file" id="cghFile" accept="image/*" onchange="loadCghImage(this.files[0])">
      <label class="chk-row"><input type="checkbox" id="cghInvert"> Invert target (use if dark drawing on white background)</label>
    </div>

    <div class="row3">
      <div>
        <label>Placement</label>
        <select id="cghPlace">
          <option value="offaxis">Off-Axis (Dodge DC)</option>
          <option value="center">Centered (Full FOV)</option>
        </select>
      </div>
      <div>
        <label>Iterations (<span id="iterVal">30</span>)</label>
        <input type="range" id="cghIters" min="10" max="60" step="5" value="30" oninput="document.getElementById('iterVal').textContent=this.value">
      </div>
      <div>
        <label>Phase Stroke (<span id="strokeVal">2.0</span>&pi;)</label>
        <input type="range" id="cghStroke" min="0.8" max="2.0" step="0.1" value="2.0" oninput="document.getElementById('strokeVal').textContent=Number(this.value).toFixed(1)">
      </div>
    </div>

    <div class="row2">
      <div>
        <label>Virtual Fresnel Lens Focus (m, 0 = &infin;)</label>
        <input type="number" id="cghFocusM" value="0" step="0.5" min="0" max="50">
      </div>
      <div>
        <label>Pixel Pitch (&mu;m)</label>
        <input type="number" id="pitchUm" value="200" step="5" min="50" max="500">
      </div>
    </div>

    <div class="btn-row">
      <button class="teal" id="btnComputeCgh" onclick="computeHologram()">Compute Hologram &amp; Simulate</button>
    </div>
  </div>

  <!-- TAB 2: PROCEDURAL OPTICAL MASKS & GRATINGS -->
  <div id="maskPanel" class="card hidden">
    <h2>Optical Masks, Zone Plates &amp; Gratings</h2>
    <label>Pattern Type</label>
    <select id="maskType" onchange="onMaskTypeChange()">
      <option value="fzp">Fresnel Zone Plate (Binary / Sine / Blazed)</option>
      <option value="sieve">Photon Sieve (Pinhole Rings)</option>
      <option value="grating">Diffraction / Talbot / Blazed Grating</option>
      <option value="vortex">Optical Vortex (Spiral Phase Donut)</option>
      <option value="schlieren">Schlieren Knife-Edge / Color Cutoff</option>
      <option value="condenser">Microscope Condenser (Darkfield / Rheinberg)</option>
      <option value="focusmask">Bahtinov / Scheiner Focus Mask</option>
    </select>

    <!-- FZP / Sieve controls -->
    <div id="m_fzp">
      <div class="row2">
        <div>
          <label>Focal Length (<span id="fzpFVal">10.0</span> m)</label>
          <input type="range" id="fzpF" min="1.0" max="25.0" step="0.5" value="10.0" oninput="renderMask()">
        </div>
        <div>
          <label>Profile</label>
          <select id="fzpProf" onchange="renderMask()">
            <option value="binary">Binary (0 / 1)</option>
            <option value="blazed">Blazed Phase (0..2&pi;)</option>
            <option value="sine">Cosine / Gabor</option>
          </select>
        </div>
      </div>
    </div>

    <!-- Grating / Talbot controls -->
    <div id="m_grating" class="hidden">
      <div class="row3">
        <div>
          <label>Style</label>
          <select id="grStyle" onchange="renderMask()">
            <option value="bars_v">1D Vertical Bars</option>
            <option value="bars_h">1D Horiz Bars</option>
            <option value="blazed_v">Blazed Sawtooth (Steer)</option>
            <option value="checker">2D Checkerboard</option>
            <option value="grid">2D Pin Grid</option>
          </select>
        </div>
        <div>
          <label>Period (<span id="grPerVal">4</span> px)</label>
          <input type="range" id="grPeriod" min="2" max="32" step="1" value="4" oninput="renderMask()">
        </div>
        <div>
          <label>Duty (<span id="grDutyVal">50</span>%)</label>
          <input type="range" id="grDuty" min="15" max="85" step="5" value="50" oninput="renderMask()">
        </div>
      </div>
      <div id="talbotInfo" class="hint"></div>
    </div>

    <!-- Vortex controls -->
    <div id="m_vortex" class="hidden">
      <div class="row2">
        <div>
          <label>Topological Charge &ell; (<span id="vorLVal">1</span>)</label>
          <input type="range" id="vorL" min="1" max="12" step="1" value="1" oninput="renderMask()">
        </div>
        <div>
          <label>Fork Grating Carrier (0 = pure spiral)</label>
          <input type="number" id="vorFork" value="0" min="0" max="20" onchange="renderMask()">
        </div>
      </div>
    </div>

    <!-- Schlieren controls -->
    <div id="m_schlieren" class="hidden">
      <div class="row2">
        <div>
          <label>Cutoff Style</label>
          <select id="schStyle" onchange="renderMask()">
            <option value="knife_v">Vertical Knife-Edge</option>
            <option value="knife_h">Horizontal Knife-Edge</option>
            <option value="color_split">Color Split (Red | Black | Cyan)</option>
            <option value="color_bull">Color Bullseye (Rainbow)</option>
            <option value="dark_dot">Central Darkfield Dot</option>
          </select>
        </div>
        <div>
          <label>Position / Radius (<span id="schPosVal">64</span> px)</label>
          <input type="range" id="schPos" min="2" max="158" step="1" value="64" oninput="renderMask()">
        </div>
      </div>
    </div>

    <!-- Condenser controls -->
    <div id="m_condenser" class="hidden">
      <div class="row3">
        <div>
          <label>Mode</label>
          <select id="conMode" onchange="renderMask()">
            <option value="darkfield">Darkfield Stop</option>
            <option value="rheinberg">Rheinberg Color</option>
            <option value="oblique">Oblique Crescent</option>
          </select>
        </div>
        <div>
          <label>Inner Radius (<span id="conRVal">28</span> px)</label>
          <input type="range" id="conR" min="4" max="62" step="1" value="28" oninput="renderMask()">
        </div>
        <div>
          <label>Angle (<span id="conAngVal">0</span>&deg;)</label>
          <input type="range" id="conAng" min="0" max="355" step="5" value="0" oninput="renderMask()">
        </div>
      </div>
      <div class="row2">
        <div><label>Center Color</label><input type="color" id="conColIn" value="#0022ff" onchange="renderMask()"></div>
        <div><label>Ring Color</label><input type="color" id="conColOut" value="#ffee00" onchange="renderMask()"></div>
      </div>
    </div>

    <!-- Bahtinov / Scheiner controls -->
    <div id="m_focusmask" class="hidden">
      <div class="row2">
        <div>
          <label>Focus Mask Type</label>
          <select id="fmType" onchange="renderMask()">
            <option value="bahtinov">Bahtinov Mask</option>
            <option value="scheiner2">2-Hole Scheiner Disk</option>
            <option value="scheiner3">3-Hole Hartmann Mask</option>
          </select>
        </div>
        <div>
          <label>Spacing / Hole Size (<span id="fmVal">10</span> px)</label>
          <input type="range" id="fmSize" min="4" max="28" step="1" value="10" oninput="renderMask()">
        </div>
      </div>
    </div>

    <div class="btn-row">
      <button class="sec" onclick="simulateCurrentSlm()">Simulate Far-Field Diffraction</button>
    </div>
  </div>

  <!-- ON-DEVICE GRAZ TOC INSPECTION & SINGLE-SLOT OPS -->
  <div class="card gal">
    <h2>
      On-Device Gallery TOC (0x3FE000)
      <button class="sec" id="btnOpticsCheckToc" onclick="checkOpticsTocFromVape()" style="flex:0 0 auto;min-width:auto;padding:5px 10px;font-size:0.76rem;">Check TOC</button>
    </h2>
    <div id="opticsTocUsage" class="hint">Tap <strong>Check TOC</strong> to inspect on-device GRAZ slots (4 KB peek, ~0.3s) without downloading pixels, then use <strong>&darr;</strong> or <strong>&uarr;</strong> per slot.</div>
    <div class="row2">
      <div>
        <label>In-Place Upload Source (&uarr;)</label>
        <select id="opticsUploadSrc" onchange="onOpticsUploadSrcChange()">
          <option value="current">Current Pattern (1f, 40 KB)</option>
          <option value="playlist">Optics Playlist (Multi-Frame Anim)</option>
        </select>
      </div>
      <div id="opticsDelayWrap" class="hidden">
        <label>Playlist Anim Delay (ms)</label>
        <input type="number" id="opticsAnimDelayMs" value="100" min="15" max="5000" step="5">
      </div>
    </div>
    <div id="opticsTocStatus" class="toc-status hidden"></div>
    <div id="opticsSlotPreviewWrap" class="slot-prev-box hidden">
      <div class="slot-prev-hdr">
        <span id="opticsSlotPreviewTitle">Downloaded Slot Preview</span>
        <button class="sec" onclick="closeOpticsSlotPreview()">Close</button>
      </div>
      <canvas id="opticsSlotPreviewCanvas" width="128" height="160" style="width:144px;height:180px;"></canvas>
    </div>
    <div id="opticsTocMap" class="toc-map hidden"></div>
    <div id="opticsTocList"></div>
  </div>

  <!-- MULTI-PATTERN GALLERY PLAYLIST -->
  <div class="card gal">
    <h2>Optics Playlist (Single-Click Cycles in Gallery Mode)</h2>
    <div id="plUsage" class="hint">0 / 102 patterns queued — add holograms &amp; masks above, then flash once to switch patterns on the vape with 1 click!</div>
    <div id="plList"></div>
    <div class="btn-row">
      <button class="ok" id="btnFlashPlaylist" onclick="flashPlaylistToVape()" disabled>Flash Playlist &rarr; Vape</button>
      <button class="teal" id="btnSavePlBin" onclick="savePlaylist4MBBin()" disabled>Save 4MB .bin</button>
      <button class="sec" onclick="clearPlaylist()">Clear</button>
    </div>
  </div>

  <div class="card">
    <h2>Log</h2>
    <pre id="logBox">Ready. Compute a hologram or pick an optical mask, then tap Flash Live (~1.5s).</pre>
  </div>
</div>

<script>
const W = 128, H = 160, N = 256;
const X0 = (N - W) >> 1; // 64
const Y0 = (N - H) >> 1; // 48
const FRAME_BYTES      = W * H * 2; // 40960 = 0xA000
const FLASH_SIZE          = 4 * 1024 * 1024;
const SECTOR_SIZE         = 4096;
const GALLERY_TOC_ADDR    = 0x3FE000;
const GALLERY_MAGIC       = 0x5A415247; // "GRAZ"
const GALLERY_VERSION     = 1;
const GALLERY_MAX_ENTRIES = 64;

const slmCanvas = document.getElementById('slmCanvas');
const slmCtx    = slmCanvas.getContext('2d', { willReadFrequently: true });
const simCanvas = document.getElementById('simCanvas');
const simCtx    = simCanvas.getContext('2d', { willReadFrequently: true });
const slotPrevCanvas = document.getElementById('opticsSlotPreviewCanvas');
const slotPrevCtx    = slotPrevCanvas.getContext('2d');

let activeTab    = 'cgh';
let cghUploadImg = null;
let currentName  = 'hologram';
let currentNorm  = new Float32Array(W * H); // grayscale [0..1] for channel re-mapping
let currentIsColor = false;                 // true for Rheinberg / Color Schlieren
let playlist     = [];                      // { name, bytes: Uint8Array(40960) }
let opticsTocItems = [];                    // On-device GRAZ TOC slots (may be remoteOnly)
let opticsSlotAnimTimer = null;

/* --- Bridge URL Auto-Binding (same-origin on :8080/optics) --- */
const isHostedOnBridge =
  location.protocol === 'http:' &&
  (location.port === '8080' || location.pathname.startsWith('/optics'));

if (isHostedOnBridge) {
  document.getElementById('espUrl').value = location.origin;
} else {
  const savedUrl = localStorage.getItem('raz_esp_url');
  if (savedUrl) document.getElementById('espUrl').value = savedUrl;
}
document.getElementById('espUrl').addEventListener('change', e => {
  const cleaned = e.target.value.trim().replace(/\/+$/, '');
  if (!isHostedOnBridge) localStorage.setItem('raz_esp_url', cleaned);
});

function espBase() {
  let u = document.getElementById('espUrl').value.trim().replace(/\/+$/, '');
  if (isHostedOnBridge && (!u || u === location.origin)) return '';
  if (u && !/^https?:\/\//i.test(u)) u = 'http://' + u;
  if (u && !/:\d+$/.test(u)) u += ':8080';
  return u;
}
function apiUrl(path) {
  const base = espBase();
  return (!base || base === location.origin) ? path : (base + path);
}
function log(msg) {
  const b = document.getElementById('logBox');
  b.textContent = `[${new Date().toLocaleTimeString()}] ${msg}\n` + b.textContent;
}
function setProgress(pct) {
  document.getElementById('progBar').style.width = Math.max(0, Math.min(100, pct)) + '%';
}

/* --- Pure-JS GRAZ TOC & Single-Slot RMW Helpers --- */

function formatFps(fps) {
  if (!Number.isFinite(fps) || fps <= 0) return 'Unknown';
  const roundedInt = Math.round(fps);
  if (Math.abs(fps - roundedInt) < 0.02) return String(roundedInt);
  return fps.toFixed(2).replace(/0$/, '');
}

function getGrazItemByteLen(it) {
  if (!it) return 0;
  if (it.bytes && it.bytes.length > 0) return it.bytes.length;
  if (typeof it.byteLen === 'number' && it.byteLen > 0) return it.byteLen >>> 0;
  const w = (it.w | 0) || 128;
  const h = (it.h | 0) || 160;
  const frames = Math.max(1, (it.frames | 0) || 1);
  const stride = (it.stride && it.stride >= w * h * 2) ? (it.stride >>> 0) : (w * h * 2);
  return frames * stride;
}

function getGrazResolvedItems(items) {
  let cursor = 0;
  return items.map((it, idx) => {
    const x = Math.max(0, Math.min(127, (it.x | 0)));
    const y = Math.max(0, Math.min(159, (it.y | 0)));
    const w = Math.max(1, Math.min(128 - x, (it.w | 0) || 128));
    const h = Math.max(1, Math.min(160 - y, (it.h | 0) || 160));
    const frames = Math.max(1, (it.frames | 0) || 1);
    const delayMs = frames > 1 ? Math.max(0, (it.delayMs | 0)) : 0;
    const stride = (it.stride && it.stride >= w * h * 2) ? (it.stride >>> 0) : (w * h * 2);
    const byteLen = getGrazItemByteLen({ ...it, w, h, frames, stride });
    const addr = (typeof it.flash_addr === 'number' && Number.isFinite(it.flash_addr))
      ? (it.flash_addr >>> 0)
      : cursor;
    cursor = Math.max(cursor, addr + byteLen);
    return { index: idx, addr, x, y, w, h, frames, delayMs, stride, byteLen };
  });
}

function packGrazTocSector(items) {
  const buf = new Uint8Array(SECTOR_SIZE);
  buf.fill(0xFF);
  const count = Math.min(items.length, GALLERY_MAX_ENTRIES);
  const dv = new DataView(buf.buffer, buf.byteOffset, buf.byteLength);
  dv.setUint32(0, GALLERY_MAGIC, true);
  dv.setUint16(4, GALLERY_VERSION, true);
  dv.setUint16(6, count, true);

  const resolved = getGrazResolvedItems(items.slice(0, count));
  for (let i = 0; i < count; i++) {
    const r = resolved[i];
    const off = 8 + i * 16;
    dv.setUint32(off + 0,  r.addr, true);
    dv.setUint8 (off + 4,  r.x);
    dv.setUint8 (off + 5,  r.y);
    dv.setUint8 (off + 6,  r.w);
    dv.setUint8 (off + 7,  r.h);
    dv.setUint16(off + 8,  r.frames, true);
    dv.setUint16(off + 10, r.delayMs, true);
    dv.setUint32(off + 12, r.stride, true);
  }
  return buf;
}

function parseGrazTocSector(toc4k) {
  if (!toc4k || toc4k.length < 24) return null;
  const dv = new DataView(toc4k.buffer, toc4k.byteOffset, toc4k.byteLength);
  const magic = dv.getUint32(0, true);
  const version = dv.getUint16(4, true);
  const entryCount = dv.getUint16(6, true);
  if (magic !== GALLERY_MAGIC || version !== GALLERY_VERSION) return null;
  if (entryCount < 1 || entryCount > GALLERY_MAX_ENTRIES) return null;
  if (8 + entryCount * 16 > toc4k.length) return null;

  const entries = [];
  let totalBytes = 0;
  let maxEnd = 0;
  for (let i = 0; i < entryCount; i++) {
    const off = 8 + i * 16;
    const flashAddr = dv.getUint32(off + 0, true);
    const x = dv.getUint8(off + 4);
    const y = dv.getUint8(off + 5);
    const w = dv.getUint8(off + 6);
    const h = dv.getUint8(off + 7);
    const frames = dv.getUint16(off + 8, true);
    const delayMs = dv.getUint16(off + 10, true);
    const rawStride = dv.getUint32(off + 12, true);

    if (w < 1 || w > 128 || h < 1 || h > 160) return null;
    if (x + w > 128 || y + h > 160) return null;
    if (frames < 1) return null;

    const minStride = w * h * 2;
    const stride = rawStride > 0 ? rawStride : minStride;
    if (stride < minStride) return null;

    const byteLen = frames * stride;
    if (byteLen <= 0 || flashAddr + byteLen > GALLERY_TOC_ADDR) return null;

    const fps = (frames > 1 && delayMs > 0) ? (1000 / delayMs) : 0;
    entries.push({
      index: i,
      flash_addr: flashAddr,
      x, y, w, h,
      frames,
      delayMs,
      stride,
      byteLen,
      fps
    });
    totalBytes += byteLen;
    if (flashAddr + byteLen > maxEnd) maxEnd = flashAddr + byteLen;
  }

  const maxEndAligned4k = Math.min(
    GALLERY_TOC_ADDR,
    Math.ceil(maxEnd / SECTOR_SIZE) * SECTOR_SIZE
  );

  return {
    magic,
    version,
    entryCount,
    entries,
    totalBytes,
    maxEnd,
    maxEndAligned4k
  };
}

function computeGrazSlotCapacity(items, targetIndex) {
  if (!Array.isArray(items) || targetIndex < 0 || targetIndex >= items.length) {
    return { slotAddr: 0, nextBoundary: 0, nextSlotIndex: -1, capacity: 0 };
  }
  const resolved = getGrazResolvedItems(items);
  const target = resolved[targetIndex];
  const sorted = resolved.slice().sort((a, b) => (a.addr - b.addr) || (a.index - b.index));

  let nextSlot = null;
  for (let i = 0; i < sorted.length; i++) {
    const s = sorted[i];
    if (s.index === targetIndex) continue;
    if (s.addr >= target.addr) {
      nextSlot = s;
      break;
    }
  }
  const nextBoundary = nextSlot ? Math.min(GALLERY_TOC_ADDR, nextSlot.addr) : GALLERY_TOC_ADDR;
  const capacity = Math.max(0, nextBoundary - target.addr);
  return {
    slotAddr: target.addr,
    nextBoundary,
    nextSlotIndex: nextSlot ? nextSlot.index : -1,
    capacity
  };
}

function validateGrazSlotReplacement(items, targetIndex, newByteLen) {
  const cap = computeGrazSlotCapacity(items, targetIndex);
  if (!Number.isFinite(newByteLen) || newByteLen <= 0) {
    return { ok: false, ...cap, newByteLen: 0, error: `Slot #${targetIndex + 1} upload blocked: empty pattern.` };
  }
  if (newByteLen <= cap.capacity) {
    return { ok: true, ...cap, newByteLen, error: null };
  }
  const reqKb = Math.round(newByteLen / 1024);
  const availKb = Math.round(cap.capacity / 1024);
  const boundHex = '0x' + cap.nextBoundary.toString(16).toUpperCase().padStart(6, '0');
  const boundDesc = (cap.nextSlotIndex >= 0)
    ? `Slot #${cap.nextSlotIndex + 1} (${boundHex})`
    : `TOC boundary (${boundHex})`;
  return {
    ok: false,
    ...cap,
    newByteLen,
    error: `Slot #${targetIndex + 1} upload blocked: new pattern is ${reqKb} KB, but Slot #${targetIndex + 1} only has ${availKb} KB available before ${boundDesc}. Clear space in the TOC and try again.`
  };
}

function planUnalignedSectorRMW(startAddr, payloadLen, maxEnd = GALLERY_TOC_ADDR) {
  const sAddr = startAddr >>> 0;
  const endAddr = sAddr + (payloadLen >>> 0);
  const sectorStart = (sAddr & ~0xFFF) >>> 0;
  const sectorEnd = Math.min(maxEnd >>> 0, ((endAddr + 0xFFF) & ~0xFFF) >>> 0);
  const totalBytes = Math.max(0, sectorEnd - sectorStart);
  const needLeadRead = (sAddr !== sectorStart);
  const needTrailRead = (endAddr !== sectorEnd);
  return {
    startAddr: sAddr,
    endAddr,
    sectorStart,
    sectorEnd,
    totalBytes,
    sectorCount: totalBytes / SECTOR_SIZE,
    needLeadRead,
    needTrailRead,
    singleSector: totalBytes === SECTOR_SIZE
  };
}

function mergeSectorRMW(startAddr, payload, leadSectorOrig, trailSectorOrig, maxEnd = GALLERY_TOC_ADDR) {
  const plan = planUnalignedSectorRMW(startAddr, payload.length, maxEnd);
  const out = new Uint8Array(plan.totalBytes);
  out.fill(0xFF);
  if (plan.needLeadRead && leadSectorOrig && leadSectorOrig.length === SECTOR_SIZE) {
    out.set(leadSectorOrig, 0);
  }
  if (plan.needTrailRead && trailSectorOrig && trailSectorOrig.length === SECTOR_SIZE) {
    if (plan.singleSector) {
      if (!plan.needLeadRead) out.set(trailSectorOrig, 0);
    } else {
      out.set(trailSectorOrig, plan.totalBytes - SECTOR_SIZE);
    }
  }
  out.set(payload, plan.startAddr - plan.sectorStart);
  return { plan, buffer: out };
}

function applyGrazSlotInPlace(items, targetIndex, replacement) {
  const newBytes = replacement.bytes;
  const w = (replacement.w | 0) || 128;
  const h = (replacement.h | 0) || 160;
  const x = Math.max(0, Math.min(127, (replacement.x | 0)));
  const y = Math.max(0, Math.min(159, (replacement.y | 0)));
  const frames = Math.max(1, (replacement.frames | 0) || 1);
  const delayMs = frames > 1 ? Math.max(0, (replacement.delayMs | 0)) : 0;
  const stride = (replacement.stride && replacement.stride >= w * h * 2) ? (replacement.stride >>> 0) : (w * h * 2);
  const byteLen = (newBytes && newBytes.length) ? newBytes.length : (frames * stride);

  const check = validateGrazSlotReplacement(items, targetIndex, byteLen);
  if (!check.ok) {
    return { ok: false, error: check.error, ...check };
  }

  const resolved = getGrazResolvedItems(items);
  const updatedItems = items.map((it, idx) => {
    const r = resolved[idx];
    if (idx !== targetIndex) {
      return {
        ...it,
        flash_addr: r.addr,
        x: r.x, y: r.y, w: r.w, h: r.h,
        frames: r.frames, delayMs: r.delayMs, stride: r.stride,
        byteLen: r.byteLen
      };
    }
    return {
      ...it,
      name: replacement.name || it.name,
      flash_addr: check.slotAddr,
      x, y, w, h,
      frames,
      delayMs,
      stride,
      fps: (frames > 1 && delayMs > 0) ? (1000 / delayMs) : 0,
      byteLen,
      bytes: newBytes,
      remoteOnly: false
    };
  });

  const tocSector = packGrazTocSector(updatedItems);
  return {
    ok: true,
    error: null,
    ...check,
    updatedItems,
    tocSector
  };
}

function hasRemoteOnlyGallerySlots(items) {
  const missing = [];
  if (!Array.isArray(items)) return missing;
  for (let i = 0; i < items.length; i++) {
    const it = items[i];
    const expected = getGrazItemByteLen(it);
    if (it.remoteOnly || !it.bytes || it.bytes.length < expected) {
      missing.push(i + 1);
    }
  }
  return missing;
}

/* --- End Pure-JS GRAZ TOC & Single-Slot RMW Helpers --- */

/* --- Fast Precomputed Radix-2 2D FFT (N = 256) --- */
const bitRev = new Uint8Array(N);
const cosT   = new Float32Array(N >> 1);
const sinT   = new Float32Array(N >> 1);
for (let i = 0; i < N; i++) {
  let r = 0, x = i;
  for (let b = 0; b < 8; b++) { r = (r << 1) | (x & 1); x >>= 1; }
  bitRev[i] = r;
}
for (let k = 0; k < (N >> 1); k++) {
  const a = (2 * Math.PI * k) / N;
  cosT[k] = Math.cos(a);
  sinT[k] = Math.sin(a);
}

const fftRowRe = new Float32Array(N);
const fftRowIm = new Float32Array(N);

function fft1d(re, im, inv) {
  for (let i = 0; i < N; i++) {
    const j = bitRev[i];
    if (j > i) {
      let t = re[i]; re[i] = re[j]; re[j] = t;
      t = im[i]; im[i] = im[j]; im[j] = t;
    }
  }
  for (let size = 2; size <= N; size <<= 1) {
    const half = size >> 1;
    const step = N / size;
    for (let i = 0; i < N; i += size) {
      for (let j = 0; j < half; j++) {
        const k = j * step;
        const wr = cosT[k];
        const wi = inv ? sinT[k] : -sinT[k];
        const i1 = i + j;
        const i2 = i1 + half;
        const tr = wr * re[i2] - wi * im[i2];
        const ti = wr * im[i2] + wi * re[i2];
        re[i2] = re[i1] - tr;
        im[i2] = im[i1] - ti;
        re[i1] += tr;
        im[i1] += ti;
      }
    }
  }
  if (inv) {
    const s = 1 / N;
    for (let i = 0; i < N; i++) { re[i] *= s; im[i] *= s; }
  }
}

function fft2d(re, im, inv) {
  // Rows
  for (let y = 0; y < N; y++) {
    const row = y * N;
    for (let x = 0; x < N; x++) { fftRowRe[x] = re[row + x]; fftRowIm[x] = im[row + x]; }
    fft1d(fftRowRe, fftRowIm, inv);
    for (let x = 0; x < N; x++) { re[row + x] = fftRowRe[x]; im[row + x] = fftRowIm[x]; }
  }
  // Columns
  for (let x = 0; x < N; x++) {
    for (let y = 0; y < N; y++) { fftRowRe[y] = re[y * N + x]; fftRowIm[y] = im[y * N + x]; }
    fft1d(fftRowRe, fftRowIm, inv);
    for (let y = 0; y < N; y++) { re[y * N + x] = fftRowRe[y]; im[y * N + x] = fftRowIm[y]; }
  }
}

/* --- Render Grayscale Array [0..1] to 128x160 SLM Canvas --- */
function drawNormToSlm(normArr) {
  currentIsColor = false;
  currentNorm.set(normArr);
  const ch = document.getElementById('lcdChannel').value;
  const img = slmCtx.createImageData(W, H);
  const d = img.data;
  for (let i = 0; i < W * H; i++) {
    const v = Math.max(0, Math.min(255, Math.round(normArr[i] * 255)));
    const o = i * 4;
    if (ch === 'green')     { d[o] = 0; d[o+1] = v; d[o+2] = 0; }
    else if (ch === 'red')  { d[o] = v; d[o+1] = 0; d[o+2] = 0; }
    else if (ch === 'blue') { d[o] = 0; d[o+1] = 0; d[o+2] = v; }
    else                    { d[o] = v; d[o+1] = v; d[o+2] = v; }
    d[o+3] = 255;
  }
  slmCtx.putImageData(img, 0, 0);
}

function onChannelChange() {
  if (!currentIsColor) drawNormToSlm(currentNorm);
}

function slmCanvasToRgb565BE() {
  const d = slmCtx.getImageData(0, 0, W, H).data;
  const out = new Uint8Array(FRAME_BYTES);
  let o = 0;
  for (let i = 0; i < d.length; i += 4) {
    const v = ((d[i] & 0xF8) << 8) | ((d[i+1] & 0xFC) << 3) | (d[i+2] >> 3);
    out[o++] = (v >> 8) & 0xFF;
    out[o++] = v & 0xFF;
  }
  return out;
}

/* --- Build 256x256 Target Amplitude for Gerchberg-Saxton --- */
function buildTargetAmp() {
  const c = document.createElement('canvas');
  c.width = N; c.height = N;
  const g = c.getContext('2d');
  g.fillStyle = '#000';
  g.fillRect(0, 0, N, N);

  const offAxis = document.getElementById('cghPlace').value === 'offaxis';
  const bx = offAxis ? 148 : 64;
  const by = offAxis ? 28  : 48;
  const bw = offAxis ? 80  : 128;
  const bh = offAxis ? 80  : 160;

  const src = document.getElementById('cghSrc').value;
  g.save();
  g.strokeStyle = '#fff';
  g.fillStyle   = '#fff';

  if (src === 'text') {
    const txt = (document.getElementById('cghText').value || 'RAZ').trim() || 'RAZ';
    currentName = 'CGH_' + txt.replace(/[^a-zA-Z0-9]/g, '').slice(0, 8);
    const fsize = Math.max(18, Math.floor((bw * 1.45) / Math.max(1.6, txt.length)));
    g.font = `900 ${fsize}px sans-serif`;
    g.textAlign = 'center';
    g.textBaseline = 'middle';
    g.fillText(txt, bx + bw / 2, by + bh / 2, bw - 4);
  } else if (src === 'shape') {
    const sh = document.getElementById('cghShape').value;
    currentName = 'CGH_' + sh;
    const cx = bx + bw / 2, cy = by + bh / 2;
    const r = Math.min(bw, bh) * 0.42;
    g.lineWidth = Math.max(3, Math.round(r * 0.14));

    if (sh === 'star') {
      g.beginPath();
      for (let i = 0; i < 10; i++) {
        const a = -Math.PI / 2 + i * Math.PI / 5;
        const rr = (i % 2 === 0) ? r : r * 0.42;
        const px = cx + Math.cos(a) * rr, py = cy + Math.sin(a) * rr;
        if (i === 0) g.moveTo(px, py); else g.lineTo(px, py);
      }
      g.closePath(); g.stroke();
    } else if (sh === 'heart') {
      g.beginPath();
      for (let t = 0; t <= 64; t++) {
        const a = (t / 64) * Math.PI * 2;
        const hx = 16 * Math.pow(Math.sin(a), 3);
        const hy = -(13 * Math.cos(a) - 5 * Math.cos(2*a) - 2 * Math.cos(3*a) - Math.cos(4*a));
        const px = cx + (hx / 18) * r, py = cy + (hy / 18) * r;
        if (t === 0) g.moveTo(px, py); else g.lineTo(px, py);
      }
      g.closePath(); g.stroke();
    } else if (sh === 'smile') {
      g.beginPath(); g.arc(cx, cy, r, 0, Math.PI * 2); g.stroke();
      g.beginPath(); g.arc(cx - r * 0.35, cy - r * 0.25, r * 0.11, 0, Math.PI * 2); g.fill();
      g.beginPath(); g.arc(cx + r * 0.35, cy - r * 0.25, r * 0.11, 0, Math.PI * 2); g.fill();
      g.beginPath(); g.arc(cx, cy + r * 0.05, r * 0.55, 0.15 * Math.PI, 0.85 * Math.PI); g.stroke();
    } else if (sh === 'cross') {
      g.beginPath(); g.arc(cx, cy, r * 0.72, 0, Math.PI * 2); g.stroke();
      g.beginPath(); g.moveTo(cx - r, cy); g.lineTo(cx + r, cy); g.moveTo(cx, cy - r); g.lineTo(cx, cy + r); g.stroke();
    } else if (sh === 'spots') {
      for (let iy = -1; iy <= 1; iy++) {
        for (let ix = -1; ix <= 1; ix++) {
          g.beginPath(); g.arc(cx + ix * r * 0.72, cy + iy * r * 0.72, Math.max(2, r * 0.09), 0, Math.PI * 2); g.fill();
        }
      }
    } else if (sh === 'ring') {
      g.beginPath(); g.arc(cx, cy, r * 0.82, 0, Math.PI * 2); g.stroke();
    }
  } else if (src === 'image' && cghUploadImg) {
    currentName = 'CGH_img';
    const sc = Math.min(bw / cghUploadImg.naturalWidth, bh / cghUploadImg.naturalHeight);
    const dw = cghUploadImg.naturalWidth * sc, dh = cghUploadImg.naturalHeight * sc;
    g.drawImage(cghUploadImg, bx + (bw - dw) / 2, by + (bh - dh) / 2, dw, dh);
  }
  g.restore();

  const invImg = (src === 'image') && document.getElementById('cghInvert').checked;
  const imgData = g.getImageData(0, 0, N, N).data;
  const amp = new Float32Array(N * N);
  for (let y = 0; y < N; y++) {
    for (let x = 0; x < N; x++) {
      const i = y * N + x;
      let lum = (0.299 * imgData[i*4] + 0.587 * imgData[i*4+1] + 0.114 * imgData[i*4+2]) / 255;
      if (invImg && x >= bx && x < bx + bw && y >= by && y < by + bh) lum = 1 - lum;
      // fftshift directly into unshifted FFT layout (x^128, y^128)
      amp[((y ^ 128) * N) + (x ^ 128)] = lum;
    }
  }
  return amp;
}

/* --- Run Gerchberg-Saxton CGH Solver + Render Simulation --- */
async function computeHologram() {
  const btn = document.getElementById('btnComputeCgh');
  btn.disabled = true;
  setProgress(2);

  try {
    const t0 = performance.now();
    const tgtAmp = buildTargetAmp();
    const iters  = parseInt(document.getElementById('cghIters').value, 10) || 30;
    const mod    = document.getElementById('cghMod').value;
    const strokePi = parseFloat(document.getElementById('cghStroke').value) || 2.0;
    const focusM = parseFloat(document.getElementById('cghFocusM').value) || 0;
    const lamM   = (parseFloat(document.getElementById('lambdaNm').value) || 532) * 1e-9;
    const pitchM = (parseFloat(document.getElementById('pitchUm').value) || 200) * 1e-6;

    const re = new Float32Array(N * N);
    const im = new Float32Array(N * N);

    // Deterministic seeded PRNG for consistent low-speckle random initial phase
    let seed = 1337;
    const rand = () => { seed = (seed * 1664525 + 1013904223) >>> 0; return seed / 4294967296; };
    for (let i = 0; i < N * N; i++) {
      const a = (rand() * 2 - 1) * Math.PI;
      re[i] = tgtAmp[i] * Math.cos(a);
      im[i] = tgtAmp[i] * Math.sin(a);
    }

    for (let it = 0; it < iters; it++) {
      // Inverse FFT -> SLM plane
      fft2d(re, im, true);

      // Enforce unit-amplitude phase-only inside 128x160 aperture, zero outside
      for (let y = 0; y < N; y++) {
        const inY = (y >= Y0 && y < Y0 + H);
        const row = y * N;
        for (let x = 0; x < N; x++) {
          const idx = row + x;
          if (inY && x >= X0 && x < X0 + W) {
            const mag = Math.hypot(re[idx], im[idx]) || 1e-9;
            re[idx] /= mag;
            im[idx] /= mag;
          } else {
            re[idx] = 0;
            im[idx] = 0;
          }
        }
      }

      // Forward FFT -> Fourier target plane
      fft2d(re, im, false);

      // Replace amplitude with target, keep phase
      for (let i = 0; i < N * N; i++) {
        const mag = Math.hypot(re[i], im[i]) || 1e-9;
        const s = tgtAmp[i] / mag;
        re[i] *= s;
        im[i] *= s;
      }

      if ((it % 5) === 4 || it + 1 === iters) {
        setProgress(Math.round(((it + 1) / iters) * 90));
        await new Promise(r => setTimeout(r, 0));
      }
    }

    // Final inverse FFT to extract SLM phase map
    fft2d(re, im, true);

    const slmNorm = new Float32Array(W * H);
    const lensCoef = (focusM > 0.05) ? (-Math.PI * pitchM * pitchM) / (lamM * focusM) : 0;

    for (let y = 0; y < H; y++) {
      const dy = y - H / 2;
      for (let x = 0; x < W; x++) {
        const dx = x - W / 2;
        const idx = (Y0 + y) * N + (X0 + x);
        let ph = Math.atan2(im[idx], re[idx]); // [-pi, pi]
        if (lensCoef !== 0) ph += lensCoef * (dx * dx + dy * dy);
        // Wrap to [0, 2pi)
        ph = ((ph % (2 * Math.PI)) + 2 * Math.PI) % (2 * Math.PI);

        if (mod === 'phase') {
          slmNorm[y * W + x] = ph / (2 * Math.PI);
        } else if (mod === 'amp_gray') {
          slmNorm[y * W + x] = 0.5 + 0.5 * Math.cos(ph);
        } else {
          slmNorm[y * W + x] = (Math.cos(ph) >= 0) ? 1.0 : 0.0;
        }
      }
    }

    drawNormToSlm(slmNorm);
    simulateSlmField(slmNorm, mod === 'phase', strokePi);
    setProgress(100);
    log(`Computed ${mod} CGH "${currentName}" (${iters} iters) in ${(performance.now() - t0).toFixed(0)} ms.`);
  } finally {
    btn.disabled = false;
  }
}

/* --- Simulate Actual Quantized 6-bit Far-Field Laser Projection --- */
function simulateSlmField(normArr, isPhase, strokePi = 2.0) {
  const re = new Float32Array(N * N);
  const im = new Float32Array(N * N);
  const maxRad = strokePi * Math.PI;

  for (let y = 0; y < H; y++) {
    for (let x = 0; x < W; x++) {
      // Quantize to 6-bit green LCD precision (64 levels)
      const q = Math.round(normArr[y * W + x] * 63) / 63;
      const idx = (Y0 + y) * N + (X0 + x);
      if (isPhase) {
        const ph = q * maxRad;
        re[idx] = Math.cos(ph);
        im[idx] = Math.sin(ph);
      } else {
        re[idx] = q;
        im[idx] = 0;
      }
    }
  }

  fft2d(re, im, false);

  // Compute intensity (ignoring central 5x5 DC peak for auto-exposure so hologram is clearly visible)
  const inten = new Float32Array(N * N);
  let maxVal = 1e-9;
  for (let y = 0; y < N; y++) {
    for (let x = 0; x < N; x++) {
      const si = ((y ^ 128) * N) + (x ^ 128);
      const val = re[si] * re[si] + im[si] * im[si];
      inten[y * N + x] = val;
      if (Math.abs(x - 128) > 4 || Math.abs(y - 128) > 4) {
        if (val > maxVal) maxVal = val;
      }
    }
  }

  const ch = document.getElementById('lcdChannel').value;
  const out = simCtx.createImageData(N, N);
  const d = out.data;
  for (let i = 0; i < N * N; i++) {
    // Gamma-compressed brightness like a real laser hitting a wall/camera
    const v = Math.min(255, Math.round(Math.pow(Math.min(1, inten[i] / maxVal), 0.55) * 255));
    const o = i * 4;
    if (ch === 'red')       { d[o] = v; d[o+1] = Math.round(v*0.12); d[o+2] = Math.round(v*0.08); }
    else if (ch === 'blue') { d[o] = Math.round(v*0.15); d[o+1] = Math.round(v*0.45); d[o+2] = v; }
    else if (ch === 'gray') { d[o] = v; d[o+1] = v; d[o+2] = v; }
    else                    { d[o] = Math.round(v*0.18); d[o+1] = v; d[o+2] = Math.round(v*0.28); }
    d[o+3] = 255;
  }
  simCtx.putImageData(out, 0, 0);
}

function simulateCurrentSlm() {
  const mtype = document.getElementById('maskType').value;
  const isPh = (mtype === 'vortex') ||
               (mtype === 'fzp' && document.getElementById('fzpProf').value === 'blazed') ||
               (mtype === 'grating' && document.getElementById('grStyle').value === 'blazed_v');
  const strokePi = parseFloat(document.getElementById('cghStroke').value) || 2.0;
  simulateSlmField(currentNorm, isPh, strokePi);
  log(`Simulated far-field diffraction (${isPh ? 'Phase' : 'Amplitude'} mode).`);
}

/* --- Procedural Optical Masks & Gratings --- */
function hexToRgb(hex) {
  const n = parseInt(hex.replace('#', ''), 16);
  return [(n >> 16) & 255, (n >> 8) & 255, n & 255];
}

function renderMask() {
  const type = document.getElementById('maskType').value;
  const lamM   = (parseFloat(document.getElementById('lambdaNm').value) || 532) * 1e-9;
  const pitchM = (parseFloat(document.getElementById('pitchUm').value) || 200) * 1e-6;
  const arr    = new Float32Array(W * H);

  if (type === 'fzp' || type === 'sieve') {
    const f = parseFloat(document.getElementById('fzpF').value);
    const prof = document.getElementById('fzpProf').value;
    document.getElementById('fzpFVal').textContent = f.toFixed(1);
    currentName = `${type}_${f.toFixed(1)}m`;

    if (type === 'fzp') {
      for (let y = 0; y < H; y++) {
        for (let x = 0; x < W; x++) {
          const r2 = ((x - W / 2) ** 2 + (y - H / 2) ** 2) * pitchM * pitchM;
          const phase = (Math.PI * r2) / (lamM * f);
          const frac = ((phase / (2 * Math.PI)) % 1 + 1) % 1;
          if (prof === 'blazed')    arr[y * W + x] = 1 - frac;
          else if (prof === 'sine') arr[y * W + x] = 0.5 + 0.5 * Math.cos(phase);
          else                      arr[y * W + x] = (Math.cos(phase) >= 0) ? 1 : 0;
        }
      }
      drawNormToSlm(arr);
    } else {
      // Photon sieve: discrete circular pinholes along odd Fresnel zones
      slmCtx.fillStyle = '#000';
      slmCtx.fillRect(0, 0, W, H);
      const ch = document.getElementById('lcdChannel').value;
      slmCtx.fillStyle = ch === 'green' ? '#0f0' : (ch === 'red' ? '#f00' : (ch === 'blue' ? '#00f' : '#fff'));
      const maxR = Math.hypot(W / 2, H / 2) * pitchM;
      for (let n = 1; ; n += 2) {
        const rIn  = Math.sqrt((n - 1) * lamM * f);
        const rOut = Math.sqrt(n * lamM * f);
        if (rIn > maxR) break;
        const rMid = 0.5 * (rIn + rOut);
        const wPx  = Math.max(1.0, ((rOut - rIn) / pitchM) * 0.9);
        const rPx  = rMid / pitchM;
        const count = Math.max(6, Math.floor((2 * Math.PI * rPx) / (wPx * 1.9)));
        for (let k = 0; k < count; k++) {
          const a = (k / count) * Math.PI * 2 + n * 0.37;
          slmCtx.beginPath();
          slmCtx.arc(W / 2 + Math.cos(a) * rPx, H / 2 + Math.sin(a) * rPx, wPx * 0.52, 0, Math.PI * 2);
          slmCtx.fill();
        }
      }
      const d = slmCtx.getImageData(0, 0, W, H).data;
      for (let i = 0; i < W * H; i++) currentNorm[i] = (d[i*4] + d[i*4+1] + d[i*4+2]) > 0 ? 1 : 0;
      currentIsColor = false;
    }
  } else if (type === 'grating') {
    const style = document.getElementById('grStyle').value;
    const per   = parseInt(document.getElementById('grPeriod').value, 10);
    const duty  = parseInt(document.getElementById('grDuty').value, 10) / 100;
    document.getElementById('grPerVal').textContent  = per;
    document.getElementById('grDutyVal').textContent = Math.round(duty * 100);
    currentName = `grating_${style}_${per}px`;

    const dM = per * pitchM;
    const zT = (2 * dM * dM) / lamM;
    document.getElementById('talbotInfo').textContent =
      `Period d=${(dM*1000).toFixed(2)} mm • 1st order=${((lamM/dM)*1000).toFixed(2)} mrad • Half-Talbot=${(zT*50).toFixed(1)} cm • Full Talbot=${(zT*100).toFixed(1)} cm`;

    for (let y = 0; y < H; y++) {
      for (let x = 0; x < W; x++) {
        const fx = (x % per) / per;
        const fy = (y % per) / per;
        let v = 0;
        if (style === 'bars_v')       v = (fx < duty) ? 1 : 0;
        else if (style === 'bars_h')  v = (fy < duty) ? 1 : 0;
        else if (style === 'blazed_v')v = fx;
        else if (style === 'checker') v = ((Math.floor(x / per) + Math.floor(y / per)) & 1) ? 1 : 0;
        else if (style === 'grid')    v = (fx < duty && fy < duty) ? 1 : 0;
        arr[y * W + x] = v;
      }
    }
    drawNormToSlm(arr);
  } else if (type === 'vortex') {
    const L    = parseInt(document.getElementById('vorL').value, 10);
    const fork = parseInt(document.getElementById('vorFork').value, 10) || 0;
    document.getElementById('vorLVal').textContent = L;
    currentName = `vortex_L${L}` + (fork ? `_fork${fork}` : '');

    for (let y = 0; y < H; y++) {
      for (let x = 0; x < W; x++) {
        const theta = Math.atan2(y - H / 2, x - W / 2);
        let ph = L * theta + (fork > 0 ? (2 * Math.PI * x * fork) / W : 0);
        ph = ((ph % (2 * Math.PI)) + 2 * Math.PI) % (2 * Math.PI);
        arr[y * W + x] = ph / (2 * Math.PI);
      }
    }
    drawNormToSlm(arr);
  } else if (type === 'schlieren') {
    const st  = document.getElementById('schStyle').value;
    const pos = parseInt(document.getElementById('schPos').value, 10);
    document.getElementById('schPosVal').textContent = pos;
    currentName = `schlieren_${st}_${pos}`;

    if (st === 'color_split' || st === 'color_bull') {
      currentIsColor = true;
      const img = slmCtx.createImageData(W, H);
      const d = img.data;
      for (let y = 0; y < H; y++) {
        for (let x = 0; x < W; x++) {
          const o = (y * W + x) * 4;
          if (st === 'color_split') {
            if (Math.abs(x - pos) <= 1) { d[o]=0; d[o+1]=0; d[o+2]=0; }
            else if (x < pos)           { d[o]=255; d[o+1]=0; d[o+2]=0; }
            else                        { d[o]=0; d[o+1]=255; d[o+2]=255; }
          } else {
            const r = Math.hypot(x - W / 2, y - H / 2);
            if (r < 3) { d[o]=0; d[o+1]=0; d[o+2]=0; }
            else {
              const h = ((r / Math.max(8, pos)) % 1) * 6;
              const f = h - Math.floor(h), q = Math.round(255 * (1 - f)), t = Math.round(255 * f);
              const hi = Math.floor(h) % 6;
              const rgb = [[255,t,0],[q,255,0],[0,255,t],[0,q,255],[t,0,255],[255,0,q]][hi];
              d[o]=rgb[0]; d[o+1]=rgb[1]; d[o+2]=rgb[2];
            }
          }
          d[o+3] = 255;
        }
      }
      slmCtx.putImageData(img, 0, 0);
    } else {
      for (let y = 0; y < H; y++) {
        for (let x = 0; x < W; x++) {
          if (st === 'knife_v')      arr[y * W + x] = (x >= pos) ? 1 : 0;
          else if (st === 'knife_h') arr[y * W + x] = (y >= pos) ? 1 : 0;
          else                       arr[y * W + x] = (Math.hypot(x - W/2, y - H/2) >= pos) ? 1 : 0;
        }
      }
      drawNormToSlm(arr);
    }
  } else if (type === 'condenser') {
    const cm  = document.getElementById('conMode').value;
    const rad = parseInt(document.getElementById('conR').value, 10);
    const ang = parseInt(document.getElementById('conAng').value, 10) * Math.PI / 180;
    document.getElementById('conRVal').textContent   = rad;
    document.getElementById('conAngVal').textContent = Math.round(ang * 180 / Math.PI);
    currentName = `condenser_${cm}_r${rad}`;

    if (cm === 'rheinberg') {
      currentIsColor = true;
      const cIn  = hexToRgb(document.getElementById('conColIn').value);
      const cOut = hexToRgb(document.getElementById('conColOut').value);
      const img  = slmCtx.createImageData(W, H);
      const d = img.data;
      for (let y = 0; y < H; y++) {
        for (let x = 0; x < W; x++) {
          const r = Math.hypot(x - W/2, y - H/2);
          const col = (r <= rad) ? cIn : (r <= 62 ? cOut : [0,0,0]);
          const o = (y * W + x) * 4;
          d[o]=col[0]; d[o+1]=col[1]; d[o+2]=col[2]; d[o+3]=255;
        }
      }
      slmCtx.putImageData(img, 0, 0);
    } else {
      for (let y = 0; y < H; y++) {
        for (let x = 0; x < W; x++) {
          const dx = x - W/2, dy = y - H/2, r = Math.hypot(dx, dy);
          if (cm === 'darkfield') {
            arr[y * W + x] = (r > rad && r <= 62) ? 1 : 0;
          } else {
            const ox = Math.cos(ang) * rad * 0.7, oy = Math.sin(ang) * rad * 0.7;
            arr[y * W + x] = (r <= 62 && Math.hypot(dx - ox, dy - oy) > rad) ? 1 : 0;
          }
        }
      }
      drawNormToSlm(arr);
    }
  } else if (type === 'focusmask') {
    const fm = document.getElementById('fmType').value;
    const sz = parseInt(document.getElementById('fmSize').value, 10);
    document.getElementById('fmVal').textContent = sz;
    currentName = `focus_${fm}_${sz}`;

    for (let y = 0; y < H; y++) {
      for (let x = 0; x < W; x++) {
        const dx = x - W/2, dy = y - H/2, r = Math.hypot(dx, dy);
        let v = 0;
        if (fm === 'bahtinov') {
          if (r <= 62) {
            if (dx < 0) v = (((dy % sz) + sz) % sz) < sz / 2 ? 1 : 0;
            else {
              const a = (dy < 0) ? (20 * Math.PI / 180) : (-20 * Math.PI / 180);
              const u = dx * Math.sin(a) + dy * Math.cos(a);
              v = (((u % sz) + sz) % sz) < sz / 2 ? 1 : 0;
            }
          }
        } else if (fm === 'scheiner2') {
          v = (Math.hypot(dx - 28, dy) <= sz || Math.hypot(dx + 28, dy) <= sz) ? 1 : 0;
        } else {
          for (let k = 0; k < 3; k++) {
            const a = k * 2 * Math.PI / 3 - Math.PI / 2;
            if (Math.hypot(dx - Math.cos(a) * 32, dy - Math.sin(a) * 32) <= sz) v = 1;
          }
        }
        arr[y * W + x] = v;
      }
    }
    drawNormToSlm(arr);
  }
}

/* --- UI Switching --- */
function setTab(t) {
  activeTab = t;
  document.getElementById('tabCgh').className  = 'tab' + (t === 'cgh' ? ' active' : '');
  document.getElementById('tabMask').className = 'tab' + (t === 'mask' ? ' active teal' : '');
  document.getElementById('cghPanel').classList.toggle('hidden', t !== 'cgh');
  document.getElementById('maskPanel').classList.toggle('hidden', t !== 'mask');
  if (t === 'mask') { renderMask(); simulateCurrentSlm(); }
}

function onCghSrcChange() {
  const s = document.getElementById('cghSrc').value;
  document.getElementById('cghTextRow').classList.toggle('hidden', s !== 'text');
  document.getElementById('cghShapeRow').classList.toggle('hidden', s !== 'shape');
  document.getElementById('cghImgRow').classList.toggle('hidden', s !== 'image');
}

function onMaskTypeChange() {
  const t = document.getElementById('maskType').value;
  ['fzp','grating','vortex','schlieren','condenser','focusmask'].forEach(k => {
    document.getElementById('m_' + k).classList.toggle('hidden', !(k === t || (k === 'fzp' && t === 'sieve')));
  });
  renderMask();
  simulateCurrentSlm();
}

function onParamAutoUpdate() {
  if (activeTab === 'mask') renderMask();
}

function loadCghImage(file) {
  if (!file) return;
  const img = new Image();
  img.onload = () => { cghUploadImg = img; log(`Loaded target "${file.name}" (${img.naturalWidth}×${img.naturalHeight})`); computeHologram(); };
  img.src = URL.createObjectURL(file);
}

/* --- Playlist & Downloads --- */
function addCurrentToPlaylist() {
  if (playlist.length >= 102) { alert('Max 102 full-screen patterns fit in 4 MB.'); return; }
  playlist.push({ name: currentName, bytes: slmCanvasToRgb565BE() });
  renderPlaylist();
  log(`Added "${currentName}" to Optics Playlist (#${playlist.length}).`);
}

function removePlItem(idx) { playlist.splice(idx, 1); renderPlaylist(); }
function clearPlaylist() { playlist = []; renderPlaylist(); }

function renderPlaylist() {
  const list = document.getElementById('plList');
  list.innerHTML = '';
  playlist.forEach((it, idx) => {
    const div = document.createElement('div');
    div.className = 'item';
    div.innerHTML = `
      <div>
        <div><strong>#${idx + 1} ${it.name}</strong></div>
        <div class="item-meta">0x${(idx * FRAME_BYTES).toString(16).padStart(6,'0')} • 128×160 RGB565</div>
      </div>
      <button class="err" onclick="removePlItem(${idx})">✕</button>`;
    list.appendChild(div);
  });
  document.getElementById('plUsage').textContent =
    `${playlist.length} / 102 patterns queued (${playlist.length * 40} KB / 4088 KB)`;
  document.getElementById('btnFlashPlaylist').disabled = playlist.length === 0;
  document.getElementById('btnSavePlBin').disabled     = playlist.length === 0;
  updateOpticsUploadSrcLabels();
}

function updateOpticsUploadSrcLabels() {
  const sel = document.getElementById('opticsUploadSrc');
  if (!sel) return;
  const plOpt = sel.querySelector('option[value="playlist"]');
  if (plOpt) {
    plOpt.textContent = playlist.length > 0
      ? `Optics Playlist (${playlist.length}f, ${playlist.length * 40} KB)`
      : 'Optics Playlist (empty — add patterns first)';
  }
}

function onOpticsUploadSrcChange() {
  const src = document.getElementById('opticsUploadSrc').value;
  document.getElementById('opticsDelayWrap').classList.toggle('hidden', src !== 'playlist');
}

function drawRgb565ToCtx(targetCtx, buf, offset, w, h) {
  if (!buf || offset + w * h * 2 > buf.length) return;
  const imgData = targetCtx.createImageData(w, h);
  const d = imgData.data;
  let p = offset;
  for (let i = 0; i < d.length; i += 4) {
    const v = (buf[p] << 8) | buf[p + 1];
    p += 2;
    d[i]     = (((v >> 11) & 0x1F) * 255 + 15) / 31;
    d[i + 1] = (((v >> 5)  & 0x3F) * 255 + 31) / 63;
    d[i + 2] = ((v & 0x1F) * 255 + 15) / 31;
    d[i + 3] = 255;
  }
  targetCtx.putImageData(imgData, 0, 0);
}

function setOpticsTocStatus(msg, level = 'info') {
  const el = document.getElementById('opticsTocStatus');
  if (!el) return;
  if (!msg) {
    el.classList.add('hidden');
    el.textContent = '';
    return;
  }
  el.className = 'toc-status' + (level === 'err' ? ' err' : (level === 'warn' ? ' warn' : ''));
  el.textContent = msg;
  el.classList.remove('hidden');
}

function stopOpticsSlotAnim() {
  if (opticsSlotAnimTimer !== null) {
    clearInterval(opticsSlotAnimTimer);
    opticsSlotAnimTimer = null;
  }
}

function closeOpticsSlotPreview() {
  stopOpticsSlotAnim();
  document.getElementById('opticsSlotPreviewWrap').classList.add('hidden');
}

function previewOpticsTocSlot(idx) {
  const it = opticsTocItems[idx];
  if (!it || !it.bytes || it.bytes.length < it.w * it.h * 2) return;
  stopOpticsSlotAnim();
  const w = it.w || 128, h = it.h || 160;
  const stride = (it.stride && it.stride >= w * h * 2) ? it.stride : (w * h * 2);
  slotPrevCanvas.width = w;
  slotPrevCanvas.height = h;
  const scale = Math.max(1, Math.min(3, Math.floor(180 / Math.max(w, h))));
  slotPrevCanvas.style.width = Math.round(w * (w >= 120 ? 1.125 : scale)) + 'px';
  slotPrevCanvas.style.height = Math.round(h * (h >= 120 ? 1.125 : scale)) + 'px';
  drawRgb565ToCtx(slotPrevCtx, it.bytes, 0, w, h);

  const titleEl = document.getElementById('opticsSlotPreviewTitle');
  const fpsNote = (it.frames > 1 && it.delayMs > 0) ? ` @ ${it.delayMs}ms (${formatFps(1000 / it.delayMs)} fps)` : '';
  titleEl.textContent = `Slot #${idx + 1}: ${it.name} (${w}×${h} • ${it.frames}f${fpsNote})`;
  document.getElementById('opticsSlotPreviewWrap').classList.remove('hidden');

  if (it.frames > 1) {
    let f = 0;
    const delay = Math.max(15, it.delayMs || 50);
    opticsSlotAnimTimer = setInterval(() => {
      if (!it.bytes || document.getElementById('opticsSlotPreviewWrap').classList.contains('hidden')) {
        stopOpticsSlotAnim();
        return;
      }
      f = (f + 1) % it.frames;
      drawRgb565ToCtx(slotPrevCtx, it.bytes, f * stride, w, h);
      titleEl.textContent = `Slot #${idx + 1}: ${it.name} (${w}×${h} • f${f + 1}/${it.frames}${fpsNote})`;
    }, delay);
  }
}

function renderOpticsTocList(tocInfo = null) {
  const list = document.getElementById('opticsTocList');
  const mapEl = document.getElementById('opticsTocMap');
  const usageEl = document.getElementById('opticsTocUsage');
  list.innerHTML = '';

  if (opticsTocItems.length === 0) {
    mapEl.classList.add('hidden');
    mapEl.textContent = '';
    usageEl.innerHTML = 'Tap <strong>Check TOC</strong> to inspect on-device GRAZ slots (4 KB peek, ~0.3s) without downloading pixels, then use <strong>&darr;</strong> or <strong>&uarr;</strong> per slot.';
    return;
  }

  const resolved = getGrazResolvedItems(opticsTocItems);
  let totalUsedBytes = 0;
  let maxEnd = 0;
  const lines = [];

  opticsTocItems.forEach((it, idx) => {
    const r = resolved[idx];
    const isRemote = !!(it.remoteOnly || !it.bytes || it.bytes.length < r.w * r.h * 2);
    const fpsStr = (r.frames > 1 && r.delayMs > 0) ? ` (${formatFps(1000 / r.delayMs)} fps)` : '';
    const hexAddr = r.addr.toString(16).toUpperCase().padStart(6, '0');
    const endHex = (r.addr + r.byteLen).toString(16).toUpperCase().padStart(6, '0');

    const div = document.createElement('div');
    div.className = 'item';

    const left = document.createElement('div');
    left.className = 'item-left';
    left.onclick = () => {
      if (isRemote) downloadOpticsSlot(idx);
      else previewOpticsTocSlot(idx);
    };

    if (!isRemote) {
      const tc = document.createElement('canvas');
      tc.className = 'item-thumb';
      tc.width = r.w;
      tc.height = r.h;
      const scale = Math.min(44 / r.w, 44 / r.h, 2);
      tc.style.width = Math.max(18, Math.round(r.w * scale)) + 'px';
      tc.style.height = Math.max(18, Math.round(r.h * scale)) + 'px';
      drawRgb565ToCtx(tc.getContext('2d'), it.bytes, 0, r.w, r.h);
      left.appendChild(tc);
    } else {
      const ph = document.createElement('div');
      ph.className = 'item-thumb-remote';
      ph.innerHTML = 'REMOTE<br>&darr; pull';
      left.appendChild(ph);
    }

    const info = document.createElement('div');
    const posStr = (r.x || r.y) ? ` @(${r.x},${r.y})` : '';
    const remBadge = isRemote ? ' <span style="color:var(--warn);font-size:0.7rem;">[REMOTE]</span>' : '';
    info.innerHTML = `
      <div><strong>#${idx + 1} ${it.name}</strong>${remBadge}</div>
      <div class="item-meta">0x${hexAddr} • ${r.w}×${r.h}${posStr} • ${r.frames}f${r.frames > 1 ? ' @ ' + r.delayMs + 'ms' + fpsStr : ''} • ${Math.round(r.byteLen / 1024)} KB</div>
    `;
    left.appendChild(info);

    const actions = document.createElement('div');
    actions.className = 'item-actions';

    const dlBtn = document.createElement('button');
    dlBtn.className = 'sec';
    dlBtn.textContent = '↓';
    dlBtn.title = `Download & preview Slot #${idx + 1} from vape`;
    dlBtn.onclick = () => downloadOpticsSlot(idx);

    const ulBtn = document.createElement('button');
    ulBtn.className = 'teal';
    ulBtn.textContent = '↑';
    ulBtn.title = `Upload selected Optics pattern/playlist into Slot #${idx + 1} in-place`;
    ulBtn.onclick = () => uploadOpticsSlot(idx);

    actions.appendChild(dlBtn);
    actions.appendChild(ulBtn);

    div.appendChild(left);
    div.appendChild(actions);
    list.appendChild(div);

    const timing = (r.frames > 1) ? ` ${r.frames}f @ ${r.delayMs}ms${fpsStr}` : ' 1f still';
    lines.push(`  #${idx + 1} 0x${hexAddr}..0x${endHex}  ${r.w}×${r.h}@(${r.x},${r.y})${timing}  (${Math.round(r.byteLen / 1024)} KB)${isRemote ? ' [REMOTE]' : ''}`);
    totalUsedBytes += r.byteLen;
    if (r.addr + r.byteLen > maxEnd) maxEnd = r.addr + r.byteLen;
  });

  const usedKb = Math.round(totalUsedBytes / 1024);
  const freeKb = Math.max(0, Math.round((GALLERY_TOC_ADDR - maxEnd) / 1024));
  const ver = (tocInfo && tocInfo.version) ? tocInfo.version : GALLERY_VERSION;
  usageEl.textContent = `${opticsTocItems.length} on-device slot(s) • ${usedKb} KB / ${(GALLERY_TOC_ADDR / 1024).toFixed(0)} KB used • ${freeKb} KB free`;
  mapEl.textContent = `GRAZ TOC v${ver} @ 0x3FE000 (${opticsTocItems.length} slots, ${usedKb} KB used, ${freeKb} KB free):\n` + lines.join('\n');
  mapEl.classList.remove('hidden');
}

window.addEventListener('beforeunload', () => {
  stopOpticsSlotAnim();
});

function buildGrazToc(count) {
  const buf = new Uint8Array(SECTOR_SIZE);
  buf.fill(0xFF);
  const dv = new DataView(buf.buffer);
  dv.setUint32(0, GALLERY_MAGIC, true);
  dv.setUint16(4, 1, true);
  dv.setUint16(6, count, true);
  for (let i = 0; i < count; i++) {
    const off = 8 + i * 16;
    dv.setUint32(off + 0,  i * FRAME_BYTES, true);
    dv.setUint8 (off + 4,  0);
    dv.setUint8 (off + 5,  0);
    dv.setUint8 (off + 6,  W);
    dv.setUint8 (off + 7,  H);
    dv.setUint16(off + 8,  1, true);
    dv.setUint16(off + 10, 0, true);
    dv.setUint32(off + 12, FRAME_BYTES, true);
  }
  return buf;
}

function triggerDownload(blob, filename) {
  const url = URL.createObjectURL(blob);
  const a = document.createElement('a');
  a.href = url; a.download = filename;
  document.body.appendChild(a); a.click();
  setTimeout(() => { document.body.removeChild(a); URL.revokeObjectURL(url); }, 1000);
}

function downloadCurrentPng() {
  slmCanvas.toBlob(b => triggerDownload(b, `${currentName}_128x160.png`), 'image/png');
  log(`Saved ${currentName}_128x160.png`);
}

function savePlaylist4MBBin() {
  if (playlist.length === 0) return;
  const img = new Uint8Array(FLASH_SIZE);
  img.fill(0xFF);
  playlist.forEach((it, i) => img.set(it.bytes, i * FRAME_BYTES));
  img.set(buildGrazToc(playlist.length), GALLERY_TOC_ADDR);
  const fname = `raz_optics_${playlist.length}patterns_4096KB.bin`;
  triggerDownload(new Blob([img], { type: 'application/octet-stream' }), fname);
  log(`Saved ${fname}`);
}

/* --- ESP32-C6 Direct SPI Flasher (16 KB Batches + Auto-Retry) --- */
async function spiInit() {
  let lastErr = '';
  for (let attempt = 1; attempt <= 2; attempt++) {
    const r = await fetch(apiUrl('/api/spi_init'), { method: 'POST' });
    const txt = await r.text();
    let j = null; try { j = JSON.parse(txt); } catch (_) {}
    if (r.ok && j && j.ok) return j;
    lastErr = j ? `SRAM loader failed (JEDEC=${j.jedec || 'NONE'})` : `HTTP ${r.status}: ${txt}`;
    if (attempt < 2) await new Promise(res => setTimeout(res, 250));
  }
  throw new Error(lastErr);
}

async function spiWriteBatch(startAddr, bytes) {
  let lastErr = '';
  for (let attempt = 1; attempt <= 5; attempt++) {
    try {
      const r = await fetch(apiUrl(`/api/spi_write_sector?addr=${startAddr}`), {
        method: 'POST',
        headers: { 'Content-Type': 'application/octet-stream' },
        body: bytes
      });
      if (r.ok) return;
      lastErr = `HTTP ${r.status}: ${await r.text()}`;
    } catch (e) { lastErr = e.message || String(e); }
    log(`Retry ${attempt}/5 @ 0x${startAddr.toString(16)} (${lastErr})`);
    await new Promise(res => setTimeout(res, 350 * attempt));
  }
  throw new Error(`Write failed @ 0x${startAddr.toString(16)}: ${lastErr}`);
}

async function spiDumpRange(startAddr, len, onProgress) {
  let lastErr = '';
  const url = apiUrl(`/api/spi_dump?addr=0x${(startAddr >>> 0).toString(16)}&len=${len >>> 0}`);
  for (let attempt = 1; attempt <= 2; attempt++) {
    try {
      const r = await fetch(url);
      if (!r.ok) {
        lastErr = `HTTP ${r.status}: ${await r.text()}`;
      } else if (r.body && typeof r.body.getReader === 'function') {
        const expected = parseInt(r.headers.get('Content-Length') || String(len), 10) || len;
        const out = new Uint8Array(expected);
        const reader = r.body.getReader();
        let got = 0;
        while (true) {
          const { done, value } = await reader.read();
          if (done) break;
          if (value && value.length > 0) {
            const take = Math.min(value.length, expected - got);
            if (take > 0) {
              out.set(value.subarray(0, take), got);
              got += take;
            }
            if (onProgress) onProgress(got, expected);
          }
        }
        if (got === expected) return out;
        lastErr = `Short stream (${got}/${expected} B)`;
      } else {
        const buf = new Uint8Array(await r.arrayBuffer());
        if (buf.length === len) {
          if (onProgress) onProgress(buf.length, len);
          return buf;
        }
        lastErr = `Short read (${buf.length}/${len} B)`;
      }
    } catch (e) {
      lastErr = e.message || String(e);
    }
    if (attempt < 2) await new Promise(res => setTimeout(res, 300));
  }
  throw new Error(`spi_dump(0x${startAddr.toString(16)}, ${len}) failed: ${lastErr}`);
}

async function spiFinish() {
  try { await fetch(apiUrl('/api/spi_finish'), { method: 'POST' }); } catch (_) {}
}

async function checkOpticsTocFromVape() {
  const btn = document.getElementById('btnOpticsCheckToc');
  btn.disabled = true;
  setProgress(5);
  let active = false;
  try {
    const t0 = Date.now();
    const j = await spiInit();
    active = true;
    const b = document.getElementById('espBadge');
    b.textContent = `SPI ${j.jedec}`;
    b.style.background = '#166534';
    log(`Checking GRAZ TOC @ 0x3FE000 (JEDEC=${j.jedec}, loader=${j.spi_loader || 'legacy'})...`);

    const tocSec = await spiDumpRange(GALLERY_TOC_ADDR, SECTOR_SIZE);
    await spiFinish();
    active = false;
    setProgress(100);

    const elapsedSec = Math.max(0.05, (Date.now() - t0) / 1000);
    const graz = parseGrazTocSector(tocSec);
    if (!graz) {
      const msg = `No valid GRAZ TOC found at 0x3FE000 (${elapsedSec.toFixed(1)}s) — current pattern & local playlist untouched.`;
      setOpticsTocStatus(msg, 'warn');
      log(msg);
      return;
    }

    stopOpticsSlotAnim();
    opticsTocItems = graz.entries.map(e => ({
      name: `Slot #${e.index + 1}${e.frames > 1 ? ' Anim' : ' Still'}`,
      flash_addr: e.flash_addr,
      x: e.x, y: e.y, w: e.w, h: e.h,
      frames: e.frames,
      delayMs: e.delayMs,
      stride: e.stride,
      fps: e.fps,
      byteLen: e.byteLen,
      remoteOnly: true,
      bytes: null
    }));
    renderOpticsTocList(graz);
    const usedKb = Math.round(graz.totalBytes / 1024);
    const freeKb = Math.max(0, Math.round((GALLERY_TOC_ADDR - graz.maxEnd) / 1024));
    const msg = `GRAZ TOC checked (${elapsedSec.toFixed(1)}s): ${graz.entryCount} slot(s), ${usedKb} KB used, ${freeKb} KB free (pixels not downloaded yet).`;
    setOpticsTocStatus(msg, 'info');
    log(msg);
  } catch (e) {
    const msg = `Check TOC error: ${e.message || e}`;
    setOpticsTocStatus(msg, 'err');
    log(msg);
  } finally {
    if (active) await spiFinish();
    btn.disabled = false;
  }
}

async function downloadOpticsSlot(idx) {
  const it = opticsTocItems[idx];
  if (!it) return;
  const resolved = getGrazResolvedItems(opticsTocItems);
  const r = resolved[idx];
  if (!r || r.byteLen <= 0 || r.addr + r.byteLen > GALLERY_TOC_ADDR) {
    const msg = `Slot #${idx + 1} download blocked: invalid bounds.`;
    setOpticsTocStatus(msg, 'err');
    log(msg);
    return;
  }

  let active = false;
  setProgress(2);
  try {
    const hexAddr = r.addr.toString(16).toUpperCase().padStart(6, '0');
    log(`Downloading Slot #${idx + 1} "${it.name}" (0x${hexAddr}, ${(r.byteLen / 1024).toFixed(1)} KB)...`);
    const j = await spiInit();
    active = true;
    const t0 = Date.now();
    let lastLogMs = t0;

    const data = await spiDumpRange(r.addr, r.byteLen, (got, total) => {
      const pct = Math.max(4, Math.round((got / Math.max(1, total)) * 96));
      setProgress(pct);
      const now = Date.now();
      if (now - lastLogMs >= 1500 || got === total) {
        lastLogMs = now;
        const sec = Math.max(0.05, (now - t0) / 1000);
        log(`Slot #${idx + 1}: ${(got / 1024).toFixed(0)}/${(total / 1024).toFixed(0)} KB (${pct}%, ${((got / 1024) / sec).toFixed(1)} KB/s)...`);
      }
    });
    await spiFinish();
    active = false;

    const elapsedSec = Math.max(0.05, (Date.now() - t0) / 1000);
    const kbps = (r.byteLen / 1024) / elapsedSec;

    it.flash_addr = r.addr;
    it.byteLen = data.length;
    it.bytes = data;
    it.remoteOnly = false;

    setProgress(100);
    renderOpticsTocList();
    previewOpticsTocSlot(idx);
    const doneMsg = `Downloaded Slot #${idx + 1} (0x${hexAddr}, ${(data.length / 1024).toFixed(1)} KB) in ${elapsedSec.toFixed(1)}s (${kbps.toFixed(1)} KB/s).`;
    setOpticsTocStatus(doneMsg, 'info');
    log(doneMsg);
  } catch (e) {
    const msg = `Slot #${idx + 1} download error: ${e.message || e}`;
    setOpticsTocStatus(msg, 'err');
    log(msg);
  } finally {
    if (active) await spiFinish();
  }
}

async function uploadOpticsSlot(idx) {
  const it = opticsTocItems[idx];
  if (!it) return;

  const srcMode = document.getElementById('opticsUploadSrc').value;
  let bytes = null;
  let frames = 1;
  let delayMs = 0;
  let label = currentName || 'optics_pattern';

  if (srcMode === 'playlist') {
    if (playlist.length === 0) {
      const msg = `Slot #${idx + 1} upload blocked: Optics Playlist is empty. Add patterns or switch Upload Source to "Current Pattern".`;
      setOpticsTocStatus(msg, 'err');
      log(msg);
      return;
    }
    frames = playlist.length;
    delayMs = frames > 1 ? Math.max(15, parseInt(document.getElementById('opticsAnimDelayMs').value, 10) || 100) : 0;
    bytes = new Uint8Array(frames * FRAME_BYTES);
    playlist.forEach((p, i) => bytes.set(p.bytes, i * FRAME_BYTES));
    label = `Optics_${frames}f`;
  } else {
    bytes = slmCanvasToRgb565BE();
    frames = 1;
    delayMs = 0;
  }

  // Strict slot capacity check BEFORE calling /api/spi_init or touching Flash
  const replacement = {
    name: label,
    x: 0,
    y: 0,
    w: W,
    h: H,
    frames,
    delayMs,
    stride: FRAME_BYTES,
    bytes
  };
  const planRes = applyGrazSlotInPlace(opticsTocItems, idx, replacement);
  if (!planRes.ok) {
    setOpticsTocStatus(planRes.error, 'err');
    log(planRes.error);
    setProgress(0);
    return;
  }

  let wakeLock = null;
  let active = false;
  setProgress(2);

  try {
    if ('wakeLock' in navigator) {
      try { wakeLock = await navigator.wakeLock.request('screen'); } catch (_) {}
    }

    const rmwPlan = planUnalignedSectorRMW(planRes.slotAddr, bytes.length, GALLERY_TOC_ADDR);
    const hexAddr = planRes.slotAddr.toString(16).toUpperCase().padStart(6, '0');
    log(`Uploading Slot #${idx + 1} "${label}" (${(bytes.length / 1024).toFixed(1)} KB, ${frames}f) in-place @ 0x${hexAddr} (${rmwPlan.sectorCount} sector(s))...`);

    const j = await spiInit();
    active = true;
    document.getElementById('espBadge').textContent = `SPI ${j.jedec}`;
    document.getElementById('espBadge').style.background = '#166534';
    const t0 = Date.now();

    let leadOrig = null;
    let trailOrig = null;
    if (rmwPlan.needLeadRead) {
      log(`Preserving unaligned leading sector 0x${rmwPlan.sectorStart.toString(16).toUpperCase()}...`);
      leadOrig = await spiDumpRange(rmwPlan.sectorStart, SECTOR_SIZE);
    }
    if (rmwPlan.needTrailRead && (!rmwPlan.singleSector || !rmwPlan.needLeadRead)) {
      const trailAddr = rmwPlan.sectorEnd - SECTOR_SIZE;
      log(`Preserving unaligned trailing sector 0x${trailAddr.toString(16).toUpperCase()}...`);
      trailOrig = await spiDumpRange(trailAddr, SECTOR_SIZE);
    }

    const merged = mergeSectorRMW(planRes.slotAddr, bytes, leadOrig, trailOrig, GALLERY_TOC_ADDR);
    const writeBuf = merged.buffer;
    const totalWriteBytes = writeBuf.length;

    const batchMax = 4 * SECTOR_SIZE;
    let written = 0;
    let lastLogMs = t0;
    while (written < totalWriteBytes) {
      const chunkLen = Math.min(batchMax, totalWriteBytes - written);
      await spiWriteBatch(rmwPlan.sectorStart + written, writeBuf.subarray(written, written + chunkLen));
      written += chunkLen;
      const pct = 10 + Math.round((written / Math.max(1, totalWriteBytes)) * 82);
      setProgress(pct);
      const now = Date.now();
      if (now - lastLogMs >= 1500 || written === totalWriteBytes) {
        lastLogMs = now;
        const sec = Math.max(0.05, (now - t0) / 1000);
        log(`Slot #${idx + 1} wrote ${(written / 1024).toFixed(0)}/${(totalWriteBytes / 1024).toFixed(0)} KB (${pct}%, ${((written / 1024) / sec).toFixed(1)} KB/s)...`);
      }
    }

    log(`Updating GRAZ TOC @ 0x3FE000 (anchored addresses; 0x3FF000 untouched)...`);
    await spiWriteBatch(GALLERY_TOC_ADDR, planRes.tocSector);
    await spiFinish();
    active = false;

    const elapsedSec = Math.max(0.05, (Date.now() - t0) / 1000);
    const kbps = ((totalWriteBytes + SECTOR_SIZE) / 1024) / elapsedSec;

    opticsTocItems = planRes.updatedItems;
    setProgress(100);
    renderOpticsTocList();
    previewOpticsTocSlot(idx);
    const okMsg = `Uploaded Slot #${idx + 1} "${label}" @ 0x${hexAddr} (${(bytes.length / 1024).toFixed(1)} KB, ${frames}f) in ${elapsedSec.toFixed(1)}s (${kbps.toFixed(1)} KB/s) — TOC updated & rebooted.`;
    setOpticsTocStatus(okMsg, 'info');
    log(okMsg);
  } catch (e) {
    const msg = `Slot #${idx + 1} upload error: ${e.message || e}`;
    setOpticsTocStatus(msg, 'err');
    log(msg);
  } finally {
    if (active) await spiFinish();
    if (wakeLock) { try { await wakeLock.release(); } catch (_) {} }
  }
}

async function probeVape() {
  const btn = document.getElementById('btnProbe');
  const b   = document.getElementById('espBadge');
  btn.disabled = true;
  let active = false;
  try {
    const j = await spiInit();
    active = true;
    b.textContent = `SPI ${j.jedec}`;
    b.style.background = '#166534';
    log(`Connected! JEDEC=${j.jedec} (${(j.size_bytes/1048576).toFixed(1)} MB)`);
  } catch (e) {
    b.textContent = 'Offline';
    b.style.background = '#991b1b';
    log(`Probe failed: ${e.message || e}`);
  } finally {
    if (active) await spiFinish();
    btn.disabled = false;
  }
}

async function flashItems(items) {
  let wakeLock = null, active = false;
  setProgress(2);
  try {
    if ('wakeLock' in navigator) {
      try { wakeLock = await navigator.wakeLock.request('screen'); } catch (_) {}
    }
    const j = await spiInit();
    active = true;
    document.getElementById('espBadge').textContent = `SPI ${j.jedec}`;
    document.getElementById('espBadge').style.background = '#166534';

    // Pack all items into one contiguous buffer (each item is 40960 B = exact 10x 4KB sectors)
    const totalBytes = items.length * FRAME_BYTES;
    const packed = new Uint8Array(totalBytes);
    items.forEach((it, i) => packed.set(it.bytes, i * FRAME_BYTES));

    const t0 = Date.now();
    for (let off = 0; off < totalBytes; off += 16384) {
      const len = Math.min(16384, totalBytes - off);
      await spiWriteBatch(off, packed.subarray(off, off + len));
      setProgress(Math.round(((off + len) / (totalBytes + SECTOR_SIZE)) * 100));
    }

    await spiWriteBatch(GALLERY_TOC_ADDR, buildGrazToc(items.length));
    await spiFinish();
    active = false;
    setProgress(100);
    log(`FLASHED ${items.length} pattern(s) in ${((Date.now() - t0) / 1000).toFixed(1)}s! Rebooted — 5× click for Gallery Mode (1× click cycles).`);
  } catch (e) {
    log(`Flash Error: ${e.message || e}`);
  } finally {
    if (active) await spiFinish();
    if (wakeLock) { try { await wakeLock.release(); } catch (_) {} }
  }
}

function confirmFullGalleryOverwrite(actionLabel) {
  if (opticsTocItems.length === 0) return true;
  const remoteSlots = hasRemoteOnlyGallerySlots(opticsTocItems);
  const remoteNote = remoteSlots.length > 0
    ? ` (${remoteSlots.length} remote slot(s) have not been downloaded locally)`
    : '';
  const ok = confirm(
    `${actionLabel} will overwrite the ENTIRE on-device GRAZ gallery (${opticsTocItems.length} slot(s)${remoteNote}) starting at 0x000000.\n\n` +
    `To replace just one slot safely without wiping others, click Cancel and use that slot's ↑ Upload button under "On-Device Gallery TOC (0x3FE000)".\n\n` +
    `Continue full gallery overwrite?`
  );
  if (!ok) {
    const msg = `${actionLabel} cancelled — use a slot's ↑ button under On-Device Gallery TOC for safe single-slot patching.`;
    setOpticsTocStatus(msg, 'warn');
    log(msg);
  }
  return ok;
}

async function flashCurrentInstant() {
  if (!confirmFullGalleryOverwrite('Flash Live')) return;
  const btn = document.getElementById('btnFlashSingle');
  btn.disabled = true;
  try {
    await flashItems([{ name: currentName, bytes: slmCanvasToRgb565BE() }]);
  } finally { btn.disabled = false; }
}

async function flashPlaylistToVape() {
  if (playlist.length === 0) return;
  if (!confirmFullGalleryOverwrite(`Flash Playlist (${playlist.length} patterns)`)) return;
  const btn = document.getElementById('btnFlashPlaylist');
  btn.disabled = true;
  try { await flashItems(playlist); }
  finally { btn.disabled = false; }
}

// Compute an initial example hologram on load
computeHologram();
</script>
</body>
</html>
)optics_eof";

