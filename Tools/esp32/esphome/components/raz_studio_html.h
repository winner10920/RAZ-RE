#pragma once
static const char RAZ_STUDIO_HTML[] = R"studio_eof(
<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,maximum-scale=1">
<title>RAZ Image &amp; Animation Studio v3</title>
<style>
  :root { --bg:#0f172a; --card:#1e293b; --accent:#38bdf8; --ok:#22c55e; --warn:#f59e0b; --purp:#a78bfa; --teal:#2dd4bf; --err:#ef4444; --txt:#f1f5f9; --mut:#94a3b8; }
  * { box-sizing:border-box; }
  body { font-family:system-ui,-apple-system,sans-serif; background:var(--bg); color:var(--txt); margin:0; padding:12px; }
  .wrap { max-width:580px; margin:0 auto; }
  h1 { font-size:1.12rem; margin:0 0 10px; display:flex; justify-content:space-between; align-items:center; gap:6px; flex-wrap:wrap; }
  .badges { display:flex; gap:6px; }
  .badge { font-size:0.73rem; padding:4px 9px; border-radius:99px; background:#334155; font-weight:700; }
  .nav { display:flex; gap:6px; flex-wrap:wrap; margin-bottom:10px; }
  .nav a { flex:1 1 110px; text-align:center; text-decoration:none; padding:7px 6px; border-radius:7px; background:#1e293b; border:1px solid #334155; color:var(--mut); font-size:0.77rem; font-weight:700; }
  .nav a:hover { border-color:var(--accent); color:var(--txt); }
  .nav a.active { background:var(--accent); color:#0f172a; border-color:var(--accent); pointer-events:none; cursor:default; }
  .card { background:var(--card); border:1px solid #334155; border-radius:10px; padding:12px; margin-bottom:12px; }
  .card h2 { font-size:0.94rem; margin:0 0 8px; color:var(--accent); display:flex; justify-content:space-between; align-items:center; }
  .card.work h2 { color:var(--teal); }
  .card.gal h2 { color:var(--purp); }
  .tabs { display:grid; grid-template-columns:1fr 1fr; gap:8px; margin-bottom:12px; }
  .tab { padding:10px; border:1px solid #334155; border-radius:8px; background:#1e293b; color:var(--mut); font-weight:700; cursor:pointer; text-align:center; font-size:0.86rem; }
  .tab.active { background:var(--accent); color:#0f172a; border-color:var(--accent); }
  .tab.active.purp { background:var(--purp); border-color:var(--purp); }
  .pills { display:flex; gap:6px; flex-wrap:wrap; margin:6px 0 8px; }
  .pill { padding:5px 10px; border-radius:99px; border:1px solid #475569; background:#0f172a; color:var(--mut); font-size:0.75rem; font-weight:700; cursor:pointer; }
  .pill.active { background:var(--accent); color:#0f172a; border-color:var(--accent); }
  label { display:block; font-size:0.76rem; color:var(--mut); margin-bottom:3px; }
  input[type="text"], input[type="number"], select { width:100%; padding:8px; border-radius:6px; border:1px solid #475569; background:#0f172a; color:var(--txt); font-family:monospace; margin-bottom:8px; font-size:0.83rem; }
  input[type="file"] { width:100%; padding:6px; border-radius:6px; border:1px dashed #475569; background:#0f172a; color:var(--txt); margin-bottom:8px; font-size:0.82rem; }
  input[type="range"] { width:100%; margin:2px 0 8px; accent-color:var(--accent); }
  .chk-row { display:flex; align-items:center; gap:7px; font-size:0.78rem; color:var(--mut); margin:6px 0 2px; }
  .chk-row input { width:auto; margin:0; accent-color:var(--teal); }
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
  .preview-wrap { display:flex; flex-direction:column; align-items:center; background:#020617; border-radius:8px; padding:10px; border:1px solid #334155; margin-bottom:10px; }
  canvas { image-rendering:pixelated; border:1px solid #475569; background:#000; max-width:100%; }
  .thumb-grid { display:grid; grid-template-columns:repeat(auto-fill, minmax(66px, 1fr)); gap:6px; max-height:220px; overflow-y:auto; padding:6px; background:#020617; border:1px solid #334155; border-radius:8px; margin-top:6px; }
  .thumb { display:flex; flex-direction:column; align-items:center; gap:3px; padding:4px; border-radius:6px; border:2px solid #1e293b; background:#0f172a; cursor:pointer; text-align:center; }
  .thumb.selected { border-color:var(--accent); background:#172554; }
  .thumb.edited { border-color:var(--ok); }
  .thumb canvas { max-width:54px; max-height:54px; border:none; }
  .thumb-lbl { font-size:0.63rem; color:var(--mut); line-height:1.15; word-break:break-word; }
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
  .hint { font-size:0.76rem; color:var(--mut); margin-bottom:8px; line-height:1.35; }
  .vid-meta { display:flex; align-items:center; justify-content:space-between; gap:8px; flex-wrap:wrap; background:#0f172a; border:1px solid #334155; border-radius:7px; padding:7px 9px; margin-bottom:8px; font-size:0.75rem; color:var(--txt); font-family:monospace; }
  .vid-meta button { flex:0 0 auto; min-width:auto; padding:4px 8px; font-size:0.72rem; }
  .vid-calc { font-size:0.75rem; font-family:monospace; background:#0f172a; border:1px solid #334155; border-radius:7px; padding:7px 9px; margin:4px 0 8px; color:var(--teal); line-height:1.35; }
  .vid-calc.warn { border-color:var(--warn); color:var(--warn); }
  .vid-calc.err { border-color:var(--err); color:var(--err); }
  .vid-preview-card { background:#020617; border:1px solid #334155; border-radius:8px; padding:10px; margin:8px 0 6px; display:flex; flex-direction:column; align-items:center; gap:6px; }
  .vid-preview-hdr { width:100%; display:flex; justify-content:space-between; align-items:center; gap:6px; flex-wrap:wrap; font-size:0.74rem; font-weight:700; color:var(--teal); }
  .vid-ctrl-row { width:100%; display:flex; align-items:center; gap:8px; }
  .vid-ctrl-row button { flex:0 0 auto; min-width:74px; padding:6px 10px; font-size:0.76rem; }
  .vid-counter { flex:1; text-align:right; font-family:monospace; font-size:0.75rem; color:var(--txt); }
  pre { background:#020617; padding:9px; border-radius:6px; font-size:0.74rem; max-height:170px; overflow:auto; margin:0; color:var(--mut); white-space:pre-wrap; word-break:break-word; }
  .hidden { display:none !important; }
</style>
</head>
<body>
<div class="wrap">
  <h1>
    RAZ Studio v3
    <span class="badges">
      <span id="layoutBadge" class="badge">XD0011V5</span>
      <span id="espBadge" class="badge">Offline</span>
    </span>
  </h1>

  <div class="nav">
    <a href="/">Main Flasher</a>
    <a href="/studio" class="active" aria-current="page">Image Studio</a>
    <a href="/optics">Optics Lab</a>
    <a href="/settings">Settings &amp; Serial</a>
  </div>

  <!-- ESP32-C6 Bridge Connection -->
  <div class="card">
    <label>ESP32-C6 Bridge URL (Port 8080)</label>
    <div class="row2" style="grid-template-columns:1fr auto;align-items:center;">
      <input type="text" id="espUrl" value="http://192.168.1.50:8080" style="margin-bottom:0;">
      <button class="sec" id="btnDetect" onclick="detectConnectedVape()" style="flex:0 0 auto;">Detect Vape</button>
    </div>
  </div>

  <!-- Working 4 MB SPI Flash Image Manager -->
  <div class="card work">
    <h2>Working 4 MB SPI Flash Image</h2>
    <div id="workStatus" class="hint">No base .bin loaded — load a stock .bin to visually browse &amp; edit all icons/animations offline, or flash slots directly to a vape.</div>
    <input type="file" id="workBinFile" accept=".bin,.binF" class="hidden" onchange="loadWorkingBinFile(this.files[0])">
    <input type="file" id="manifestFile" accept=".json" class="hidden" onchange="importManifestFile(this.files[0])">
    <div class="btn-row">
      <button class="sec" onclick="document.getElementById('workBinFile').click()">Load Base .bin</button>
      <button class="sec" id="btnPullWork" onclick="pullWorkingBinFromVape(false)">Pull From Vape</button>
      <button class="sec" id="btnPullFull" onclick="pullWorkingBinFromVape(true)">Pull Full 4 MB</button>
      <button class="teal" id="btnSaveWork" onclick="saveWorkingBin()" disabled>Save Full .bin</button>
    </div>
    <div class="btn-row">
      <button class="ok" id="btnFlashDirty" onclick="flashWorkingBin(true)" disabled>Flash Edited Only</button>
      <button class="warn" id="btnFlashFull" onclick="flashWorkingBin(false)" disabled>Flash Full .bin &rarr; Vape</button>
    </div>
    <label class="chk-row">
      <input type="checkbox" id="chkPreserveSettings" checked>
      Preserve target vape's SET1 settings sector (0x3FF000) during Full Flash
    </label>
    <div class="bar-bg"><div id="progBar" class="bar-fill"></div></div>
  </div>

  <!-- Mode Tabs -->
  <div class="tabs">
    <div id="tabStock" class="tab active" onclick="setMode('stock')">Stock Asset Patcher</div>
    <div id="tabGallery" class="tab" onclick="setMode('gallery')">Custom Gallery (GRAZ)</div>
  </div>

  <!-- Stock Layout, Filter & Visual Icon/Asset Selector -->
  <div id="stockPanel" class="card">
    <h2>1. Firmware Variant &amp; Asset Picker</h2>
    <div class="row2">
      <div>
        <label>Firmware Layout (Auto-Detected)</label>
        <select id="layoutSelect" onchange="onLayoutChange()">
          <option value="v5">XD0011V5 (38 slots)</option>
          <option value="v9">XD0011V9 (40 slots)</option>
          <option value="v9_nohdr">V9 No-Header / NY Mint (38 slots)</option>
          <option value="old_nohdr">Older No-Header / 54f (41 slots)</option>
        </select>
      </div>
      <div>
        <label>Custom Manifest</label>
        <button class="sec" onclick="document.getElementById('manifestFile').click()" style="width:100%;">Import manifest.json</button>
      </div>
    </div>

    <div class="pills">
      <span class="pill active" id="flt_all"   onclick="setSlotFilter('all')">All</span>
      <span class="pill"        id="flt_main"  onclick="setSlotFilter('main')">BGs &amp; Anims</span>
      <span class="pill"        id="flt_icons" onclick="setSlotFilter('icons')">Static Icons</span>
      <span class="pill"        id="flt_small" onclick="setSlotFilter('small')">Theme / Digits</span>
    </div>

    <label>Selected Asset Slot</label>
    <select id="stockSlot" onchange="onSlotChange(true)"></select>

    <div class="btn-row">
      <button class="sec" id="btnPreviewSlot" onclick="previewExistingSlot()" disabled>Preview Slot From .bin</button>
      <button class="teal" id="btnPullStockSlot" onclick="pullStockSlotFromVape()">Pull Slot from Vape</button>
      <button class="sec" id="btnSaveSlotPng" onclick="saveExistingSlotPng()" disabled>Save Slot PNG</button>
    </div>

    <div id="thumbWrap" class="hidden">
      <div class="hint" style="margin:8px 0 2px;">Tap any thumbnail from your loaded .bin to select it (green border = edited):</div>
      <div id="thumbGrid" class="thumb-grid"></div>
    </div>
  </div>

  <!-- Media Editor & RGB565 Live Preview -->
  <div class="card">
    <h2>2. Load Replacement Photo / Video &amp; Adjust</h2>
    <input type="file" id="mediaFile" accept="image/*,video/*" onchange="loadMedia(this.files[0])">

    <div class="preview-wrap">
      <canvas id="previewCanvas" width="128" height="160" style="width:192px;height:240px;"></canvas>
      <div id="previewInfo" class="hint" style="margin:6px 0 0;">128×160 • Big-Endian RGB565 Preview</div>
    </div>

    <div class="row3">
      <div>
        <label>Fit Mode</label>
        <select id="fitMode" onchange="renderPreview()">
          <option value="cover">Cover (Crop)</option>
          <option value="contain">Contain (Fit)</option>
          <option value="stretch">Stretch</option>
        </select>
      </div>
      <div>
        <label>Rotate</label>
        <select id="rotDeg" onchange="renderPreview()">
          <option value="0">0°</option>
          <option value="90">90°</option>
          <option value="180">180°</option>
          <option value="270">270°</option>
        </select>
      </div>
      <div>
        <label>Zoom (<span id="zoomVal">1.00</span>×)</label>
        <input type="range" id="zoom" min="0.5" max="3.0" step="0.05" value="1.0" oninput="renderPreview()">
      </div>
    </div>

    <div class="row2">
      <div>
        <label>Pan X (<span id="panXVal">0</span>)</label>
        <input type="range" id="panX" min="-100" max="100" step="1" value="0" oninput="renderPreview()">
      </div>
      <div>
        <label>Pan Y (<span id="panYVal">0</span>)</label>
        <input type="range" id="panY" min="-100" max="100" step="1" value="0" oninput="renderPreview()">
      </div>
    </div>

    <div class="row2">
      <div>
        <label>Brightness (<span id="briVal">100</span>%)</label>
        <input type="range" id="bri" min="40" max="180" step="2" value="100" oninput="renderPreview()">
      </div>
      <div>
        <label>Contrast (<span id="conVal">100</span>%)</label>
        <input type="range" id="con" min="50" max="180" step="2" value="100" oninput="renderPreview()">
      </div>
    </div>

    <!-- Video / Animation Controls -->
    <div id="videoControls" class="hidden" style="border-top:1px solid #334155;padding-top:8px;margin-top:4px;">
      <div id="vidMetaRow" class="vid-meta">
        <span id="vidMetaText">No video loaded</span>
        <button id="btnUseNativeFps" class="sec hidden" onclick="applyNativeFps()">Match Native</button>
      </div>
      <div class="row3">
        <div>
          <label>Start (sec)</label>
          <input type="number" id="vidStart" value="0" step="0.1" min="0" oninput="onVideoParamChange(true)">
        </div>
        <div>
          <label>End (sec)</label>
          <input type="number" id="vidEnd" value="2.0" step="0.1" min="0.1" oninput="onVideoParamChange(false)">
        </div>
        <div id="stockVidFramesWrap">
          <label>Frames</label>
          <input type="number" id="vidFrames" value="42" min="1" max="100" disabled>
        </div>
        <div id="galVidFpsWrap" class="hidden">
          <label>Target FPS</label>
          <input type="number" id="vidFps" value="12" step="0.5" min="0.5" max="30" oninput="onVideoParamChange(false)">
        </div>
      </div>
      <div id="vidCalcSummary" class="vid-calc hidden">Calc: —</div>
      <div id="vidPreviewCard" class="vid-preview-card hidden">
        <div class="vid-preview-hdr">
          <span>RGB565 Live Preview</span>
          <span id="vidPreviewState" class="badge">Ready</span>
        </div>
        <canvas id="vidAnimCanvas" width="128" height="160" style="width:160px;height:200px;"></canvas>
        <div class="vid-ctrl-row">
          <button id="btnVidPlayPause" class="sec" onclick="toggleVideoPreviewPlay()">Pause</button>
          <span id="vidFrameCounter" class="vid-counter">Frame 0 / 0 (0 ms)</span>
        </div>
        <input type="range" id="vidScrub" min="0" max="0" step="1" value="0" oninput="onVidScrub(this.value)" style="margin:2px 0 0;">
      </div>
    </div>

    <!-- Stock Action Buttons -->
    <div id="stockActions" class="btn-row">
      <button class="teal" id="btnApplyWork" onclick="applySlotToWorkingBin()">Apply to Working .bin</button>
      <button class="ok" id="btnFlashStock" onclick="flashStockSlotDirect()">Flash Slot Direct (RMW)</button>
      <button class="sec" onclick="exportCurrentSlotBin()">Export Slot .bin</button>
    </div>

    <!-- Gallery Add & Preview Buttons -->
    <div id="galleryAddActions" class="btn-row hidden">
      <button class="teal hidden" id="btnPreviewVideo" onclick="previewGalleryVideo()" disabled>Preview Video</button>
      <button class="purp" id="btnAddGallery" onclick="addToGallery()">+ Add to Gallery</button>
    </div>
  </div>

  <!-- Custom Gallery Playlist & TOC Flasher -->
  <div id="galleryPanel" class="card gal hidden">
    <h2>3. Gallery Playlist &amp; TOC (0x3FE000)</h2>
    <div id="galUsage" class="hint">0 / 102 full-screen frames used (0 KB / 4088 KB)</div>
    <div id="galSlotStatus" class="vid-calc hidden"></div>
    <div id="galTocMap" class="toc-map hidden"></div>
    <div id="galList"></div>
    <div class="btn-row">
      <button class="sec" id="btnCheckToc" onclick="checkGrazTocFromVape()">Check TOC</button>
      <button class="ok" id="btnFlashGallery" onclick="flashGalleryAll()">Flash Gallery &rarr; Vape</button>
      <button class="teal" id="btnSaveGalleryBin" onclick="saveGalleryAs4MBBin()">Save 4MB Gallery .bin</button>
      <button class="sec" onclick="clearGallery()">Clear</button>
    </div>
  </div>

  <div class="card">
    <h2>Log</h2>
    <pre id="logBox">Ready. Load a base 4MB .bin to browse &amp; edit all icons/animations offline, or tap Detect Vape.</pre>
  </div>
</div>

<video id="srcVideo" muted playsinline class="hidden"></video>

<script>
const FLASH_SIZE             = 4 * 1024 * 1024;
const SECTOR_SIZE            = 4096;
const SERIAL_BOOT_STAGE_ADDR = 0x3E0000;
const GALLERY_TOC_ADDR       = 0x3FE000;
const SETTINGS_SECTOR_ADDR   = 0x3FF000;
const GALLERY_MAGIC          = 0x5A415247; // "GRAZ"
const GALLERY_VERSION        = 1;
const GALLERY_MAX_ENTRIES    = 64;

function mkRange(idPre, namePre, startAddr, count, step, w, h, group, frames = 1) {
  const arr = [];
  for (let i = 0; i < count; i++) {
    const num = String(i).padStart(2, '0');
    arr.push({ id: `${idPre}_${num}`, name: `${namePre} #${num}`, addr: startAddr + i * step, w, h, frames, group });
  }
  return arr;
}

// Verified exact asset tables from all 10 extracted flavor manifests
const LAYOUTS = {
  v5: {
    label: "XD0011V5",
    slots: [
      { id:"norm_bg",    name:"Normal Background",  addr:0x000008, w:128, h:160, frames:1,  group:"main" },
      { id:"boost_bg",   name:"Boost Background",   addr:0x00A008, w:128, h:160, frames:1,  group:"main" },
      { id:"norm_ban",   name:"Normal Idle Banner", addr:0x026A68, w:128, h:35,  frames:32, group:"main" },
      { id:"boost_ban",  name:"Boost Idle Banner",  addr:0x06CA68, w:128, h:35,  frames:32, group:"main" },
      { id:"norm_anim",  name:"Normal Puff Anim",   addr:0x0B2A68, w:128, h:160, frames:42, group:"main" },
      { id:"boost_anim", name:"Boost Puff Anim",    addr:0x256A68, w:128, h:160, frames:42, group:"main" },
      ...mkRange("mode",  "Mode Icon",         0x0204E8, 2,  0x2E40, 74, 80, "icons"),
      ...mkRange("batt",  "Batt Icon",         0x014008, 14, 0x0708, 30, 30, "icons"),
      ...mkRange("juice", "E-Juice Icon",      0x01A278, 14, 0x0708, 30, 30, "icons"),
      ...mkRange("theme", "Theme Icon",        0x026168, 2,  0x0480, 24, 24, "small")
    ]
  },
  v9: {
    label: "XD0011V9",
    slots: [
      { id:"norm_bg",    name:"Normal Background",  addr:0x000008, w:128, h:160, frames:1,  group:"main" },
      { id:"boost_bg",   name:"Boost Background",   addr:0x00A008, w:128, h:160, frames:1,  group:"main" },
      { id:"norm_ban",   name:"Normal Idle Banner", addr:0x026A68, w:118, h:32,  frames:32, group:"main" },
      { id:"boost_ban",  name:"Boost Idle Banner",  addr:0x061A68, w:118, h:32,  frames:32, group:"main" },
      { id:"norm_anim",  name:"Normal Puff Anim",   addr:0x09CA68, w:128, h:160, frames:42, group:"main" },
      { id:"boost_anim", name:"Boost Puff Anim",    addr:0x240A68, w:128, h:160, frames:42, group:"main" },
      ...mkRange("mode",  "Mode Icon",         0x0204E8, 2,  0x2E40, 74, 80, "icons"),
      ...mkRange("batt",  "Batt Icon",         0x014008, 14, 0x0708, 30, 30, "icons"),
      ...mkRange("juice", "E-Juice Icon",      0x01A278, 14, 0x0708, 30, 30, "icons"),
      ...mkRange("theme", "Status/Theme Icon", 0x3E4A68, 4,  0x0480, 24, 24, "small")
    ]
  },
  v9_nohdr: {
    label: "V9 No-Hdr",
    slots: [
      { id:"norm_bg",    name:"Normal Background",  addr:0x000000, w:128, h:160, frames:1,  group:"main" },
      { id:"boost_bg",   name:"Boost Background",   addr:0x00A000, w:128, h:160, frames:1,  group:"main" },
      { id:"norm_ban",   name:"Normal Idle Banner", addr:0x026A60, w:118, h:32,  frames:32, group:"main" },
      { id:"boost_ban",  name:"Boost Idle Banner",  addr:0x061A60, w:118, h:32,  frames:32, group:"main" },
      { id:"norm_anim",  name:"Normal Puff Anim",   addr:0x09CA60, w:128, h:160, frames:42, group:"main" },
      { id:"boost_anim", name:"Boost Puff Anim",    addr:0x240A60, w:128, h:160, frames:42, group:"main" },
      ...mkRange("mode",  "Mode Icon",         0x0204E0, 2,  0x2E40, 74, 80, "icons"),
      ...mkRange("batt",  "Batt Icon",         0x014000, 14, 0x0708, 30, 30, "icons"),
      ...mkRange("juice", "E-Juice Icon",      0x01A270, 14, 0x0708, 30, 30, "icons"),
      ...mkRange("theme", "Theme Icon",        0x026160, 2,  0x0480, 24, 24, "small")
    ]
  },
  old_nohdr: {
    label: "Old No-Hdr",
    slots: [
      { id:"norm_bg",    name:"Normal Background",  addr:0x000000, w:128, h:160, frames:1,  group:"main" },
      { id:"puff_all",   name:"Full Puff Anim",     addr:0x124710, w:128, h:160, frames:54, group:"main" },
      ...mkRange("ban",   "Banner Anim",       0x08B0B0, 10, 0xF570, 42, 68, "main", 11),
      ...mkRange("mode",  "Mode Icon",         0x014640, 2,  0x2EE0, 75, 80, "icons"),
      ...mkRange("iconA", "Batt/Juice Icon",   0x00A000, 14, 0x0BE0, 40, 38, "icons"),
      ...mkRange("iconB", "UI Icon 43x36",     0x01A400, 2,  0x0C18, 43, 36, "icons"),
      ...mkRange("iconC", "UI Icon 72x36",     0x01BC30, 2,  0x1440, 72, 36, "icons"),
      ...[0x3408CA, 0x340B54, 0x340C58, 0x340D5C, 0x340E60, 0x340F64, 0x341068, 0x34116C, 0x341270].map((a, i) => ({
        id: `dig_0${i}`, name: `Small Digit #0${i}`, addr: a, w: 10, h: 13, frames: 1, group: "small"
      }))
    ]
  }
};

let appMode       = 'stock';
let activeLayout  = 'v5';
let slotFilter    = 'all';
let mediaType     = null; // 'image' | 'video'
let srcImg        = null;
let mediaName     = 'asset';
let mediaFileName = '';
let mediaFileKey  = '';
let currentMediaUrl = null;
let videoNativeFps  = null;
let videoDetectSeq  = 0;
let videoPreviewCache = null; // { bytes, frameCount, delayMs, w, h, paramKey, mediaName }
let vidPreviewTimer   = null;
let vidPreviewPlaying = false;
let vidPreviewIdx     = 0;
let slotAnimTimer     = null;
let galleryItems  = [];

let workingFlash  = null;     // Uint8Array(4 MB)
let workingName   = 'raz_spiflash';
let workingIsGraz = false;
let dirtySectors  = new Set();
let editedSlotIds = new Set();

const canvas = document.getElementById('previewCanvas');
const ctx    = canvas.getContext('2d', { willReadFrequently: true });
const vidAnimCanvas = document.getElementById('vidAnimCanvas');
const vidAnimCtx    = vidAnimCanvas.getContext('2d');
const srcVid = document.getElementById('srcVideo');

/* --- Auto-bind Bridge URL (same-origin relative paths when hosted on /studio) --- */
const isHostedOnBridge =
  location.protocol === 'http:' &&
  (location.port === '8080' || location.pathname.startsWith('/studio'));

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

function isSectorErasedFF(buf, off) {
  for (let i = 0; i < SECTOR_SIZE; i++) if (buf[off + i] !== 0xFF) return false;
  return true;
}

function detectLayoutFromSectors(sec0, sec380k) {
  const hdr = String.fromCharCode(...sec0.subarray(0, 8));
  if (hdr === 'XD0011V5') return { key: 'v5', magic: hdr };
  if (hdr === 'XD0011V9') return { key: 'v9', magic: hdr };
  let ffCount = 0;
  for (let i = 0; i < sec380k.length; i++) if (sec380k[i] === 0xFF) ffCount++;
  return (ffCount / sec380k.length > 0.95)
    ? { key: 'old_nohdr', magic: '(no header)' }
    : { key: 'v9_nohdr',  magic: '(no header)' };
}

function getFilteredSlots() {
  const all = LAYOUTS[activeLayout].slots;
  if (slotFilter === 'all') return all;
  return all.filter(s => s.group === slotFilter);
}

function populateSlotDropdown(keepId) {
  const sel = document.getElementById('stockSlot');
  const slots = getFilteredSlots();
  sel.innerHTML = '';

  const groups = { main: [], icons: [], small: [] };
  slots.forEach(s => (groups[s.group] || groups.icons).push(s));

  const labels = { main: 'Backgrounds & Animations', icons: 'Static Icons', small: 'Theme / Small Digits' };
  Object.keys(groups).forEach(gk => {
    if (groups[gk].length === 0) return;
    const og = document.createElement('optgroup');
    og.label = labels[gk];
    groups[gk].forEach(s => {
      const opt = document.createElement('option');
      opt.value = s.id;
      const mark = editedSlotIds.has(s.id) ? '✓ ' : '';
      opt.textContent = `${mark}${s.name} (0x${s.addr.toString(16).toUpperCase().padStart(6,'0')}, ${s.w}×${s.h}${s.frames > 1 ? ', ' + s.frames + 'f' : ''})`;
      og.appendChild(opt);
    });
    sel.appendChild(og);
  });

  if (keepId && slots.some(s => s.id === keepId)) sel.value = keepId;
  renderThumbGrid();
  onSlotChange(false);
}

function setSlotFilter(f) {
  slotFilter = f;
  ['all', 'main', 'icons', 'small'].forEach(k => {
    document.getElementById('flt_' + k).classList.toggle('active', k === f);
  });
  populateSlotDropdown(document.getElementById('stockSlot').value);
}

function applyLayout(key, sourceNote) {
  if (!LAYOUTS[key]) return;
  activeLayout = key;
  const sel = document.getElementById('layoutSelect');
  if (Array.from(sel.options).some(o => o.value === key)) sel.value = key;
  const badge = document.getElementById('layoutBadge');
  badge.textContent = LAYOUTS[key].label;
  badge.style.background = '#1e40af';
  populateSlotDropdown(null);
  if (sourceNote) log(`Layout: ${LAYOUTS[key].label} (${LAYOUTS[key].slots.length} slots — ${sourceNote})`);
}

function onLayoutChange() {
  applyLayout(document.getElementById('layoutSelect').value, 'manual');
}

function getSelectedSlot() {
  const id = document.getElementById('stockSlot').value;
  return LAYOUTS[activeLayout].slots.find(s => s.id === id) || LAYOUTS[activeLayout].slots[0];
}

function getTargetDims() {
  if (appMode === 'stock') {
    const s = getSelectedSlot();
    return { w: s.w, h: s.h, frames: s.frames };
  }
  const calc = (mediaType === 'video') ? getGalleryVideoCalc() : null;
  return {
    w: 128,
    h: 160,
    frames: calc ? calc.frameCount : 1
  };
}

function sizePreviewCanvas(w, h) {
  canvas.width  = w;
  canvas.height = h;
  const maxDim = Math.max(w, h);
  let scale = Math.max(1, Math.min(8, Math.floor(220 / maxDim)));
  if (maxDim >= 120) scale = (h < 60) ? 2.5 : 1.5;
  canvas.style.width  = Math.round(w * scale) + 'px';
  canvas.style.height = Math.round(h * scale) + 'px';
}

function setMode(m) {
  stopVideoPreviewPlayback();
  stopSlotAnimPreview();
  appMode = m;
  document.getElementById('tabStock').className   = 'tab' + (m === 'stock' ? ' active' : '');
  document.getElementById('tabGallery').className = 'tab' + (m === 'gallery' ? ' active purp' : '');
  document.getElementById('stockPanel').classList.toggle('hidden', m !== 'stock');
  document.getElementById('stockActions').classList.toggle('hidden', m !== 'stock');
  document.getElementById('galleryPanel').classList.toggle('hidden', m !== 'gallery');
  document.getElementById('galleryAddActions').classList.toggle('hidden', m !== 'gallery');
  document.getElementById('stockVidFramesWrap').classList.toggle('hidden', m !== 'stock');
  document.getElementById('galVidFpsWrap').classList.toggle('hidden', m !== 'gallery');
  if (m !== 'gallery') {
    document.getElementById('vidPreviewCard').classList.add('hidden');
  } else if (videoPreviewCache && mediaType === 'video') {
    document.getElementById('vidPreviewCard').classList.remove('hidden');
  }
  updateVideoMetaAndCalcUI();
  onSlotChange(false);
}

function onSlotChange(autoPreviewFromBin) {
  const d = getTargetDims();
  sizePreviewCanvas(d.w, d.h);
  document.getElementById('previewInfo').textContent = `${d.w}×${d.h} • ${d.frames} frame(s) • BE RGB565`;

  const vf = document.getElementById('vidFrames');
  if (appMode === 'stock') {
    vf.value = d.frames;
    vf.disabled = true;
  }

  highlightSelectedThumb();
  if (mediaType) {
    renderPreview();
  } else if (autoPreviewFromBin && workingFlash && appMode === 'stock') {
    previewExistingSlot();
  }
}

function updateWorkingUI() {
  const has = workingFlash !== null;
  document.getElementById('btnSaveWork').disabled    = !has;
  document.getElementById('btnFlashFull').disabled   = !has;
  document.getElementById('btnPreviewSlot').disabled = !has;
  document.getElementById('btnSaveSlotPng').disabled = !has;
  document.getElementById('btnFlashDirty').disabled  = !(has && dirtySectors.size > 0);
  document.getElementById('thumbWrap').classList.toggle('hidden', !has);

  const st = document.getElementById('workStatus');
  if (!has) {
    st.textContent = 'No base .bin loaded — load a stock .bin to visually browse & edit all icons/animations offline, or flash slots directly to a vape.';
  } else {
    const layoutTag = workingIsGraz ? `GRAZ (${galleryItems.length} slots)` : LAYOUTS[activeLayout].label;
    const edits = editedSlotIds.size > 0
      ? `${editedSlotIds.size} slot(s) edited • ${dirtySectors.size} dirty 4KB sectors`
      : 'Unmodified base image';
    st.textContent = `Loaded: ${workingName} (${(workingFlash.length / 1024).toFixed(0)} KB • ${layoutTag}) — ${edits}`;
  }
}

/* --- Visual Thumbnail Grid (Rendered Live From Working .bin) --- */

function drawRgb565ToCtx(targetCtx, buf, offset, w, h) {
  if (offset + w * h * 2 > buf.length) return;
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

function renderThumbGrid() {
  const grid = document.getElementById('thumbGrid');
  grid.innerHTML = '';
  if (!workingFlash) return;

  const selId = document.getElementById('stockSlot').value;
  getFilteredSlots().forEach(s => {
    const div = document.createElement('div');
    div.className = 'thumb' + (s.id === selId ? ' selected' : '') + (editedSlotIds.has(s.id) ? ' edited' : '');
    div.dataset.slotId = s.id;
    div.onclick = () => {
      document.getElementById('stockSlot').value = s.id;
      highlightSelectedThumb();
      previewExistingSlot();
      const d = getTargetDims();
      document.getElementById('vidFrames').value = d.frames;
    };

    const tc = document.createElement('canvas');
    tc.width  = s.w;
    tc.height = s.h;
    const scale = Math.min(52 / s.w, 52 / s.h, 3);
    tc.style.width  = Math.max(18, Math.round(s.w * scale)) + 'px';
    tc.style.height = Math.max(18, Math.round(s.h * scale)) + 'px';
    drawRgb565ToCtx(tc.getContext('2d'), workingFlash, s.addr, s.w, s.h);

    const lbl = document.createElement('div');
    lbl.className = 'thumb-lbl';
    lbl.textContent = s.name.replace('Background', 'BG').replace('Idle Banner', 'Ban').replace('Puff Anim', 'Anim') + (s.frames > 1 ? ` (${s.frames}f)` : '');

    div.appendChild(tc);
    div.appendChild(lbl);
    grid.appendChild(div);
  });
}

function highlightSelectedThumb() {
  const selId = document.getElementById('stockSlot').value;
  document.querySelectorAll('#thumbGrid .thumb').forEach(el => {
    el.classList.toggle('selected', el.dataset.slotId === selId);
  });
}

function stopSlotAnimPreview() {
  if (slotAnimTimer !== null) {
    clearInterval(slotAnimTimer);
    slotAnimTimer = null;
  }
}

function previewExistingSlot() {
  if (!workingFlash) return;
  stopSlotAnimPreview();
  const s = getSelectedSlot();
  sizePreviewCanvas(s.w, s.h);
  const stride = s.w * s.h * 2;
  drawRgb565ToCtx(ctx, workingFlash, s.addr, s.w, s.h);
  const infoEl = document.getElementById('previewInfo');
  const hexAddr = s.addr.toString(16).toUpperCase().padStart(6, '0');
  infoEl.textContent =
    `Working .bin: ${s.name} (0x${hexAddr}, ${s.w}×${s.h}${s.frames > 1 ? ', f1/' + s.frames : ''})`;
  if (s.frames > 1) {
    let f = 0;
    const delay = s.delayMs && s.delayMs >= 15 ? s.delayMs : 55;
    slotAnimTimer = setInterval(() => {
      if (!workingFlash || appMode !== 'stock') {
        stopSlotAnimPreview();
        return;
      }
      f = (f + 1) % s.frames;
      drawRgb565ToCtx(ctx, workingFlash, s.addr + f * stride, s.w, s.h);
      infoEl.textContent =
        `Working .bin: ${s.name} (0x${hexAddr}, ${s.w}×${s.h}, f${f + 1}/${s.frames})`;
    }, delay);
  }
}

async function pullStockSlotFromVape() {
  const slot = getSelectedSlot();
  if (!slot) return;
  const byteLen = slot.w * slot.h * 2 * slot.frames;
  if (byteLen <= 0 || slot.addr + byteLen > FLASH_SIZE) {
    log(`Invalid stock slot bounds: ${slot.name} (0x${slot.addr.toString(16)}, ${byteLen} B)`);
    return;
  }
  const btn = document.getElementById('btnPullStockSlot');
  btn.disabled = true;
  setProgress(2);
  let loaderActive = false;

  try {
    const j = await spiInit();
    loaderActive = true;
    const b = document.getElementById('espBadge');
    b.textContent = `SPI ${j.jedec}`;
    b.style.background = '#166534';
    const hexAddr = slot.addr.toString(16).toUpperCase().padStart(6, '0');
    log(`Pulling stock slot "${slot.name}" (0x${hexAddr}, ${(byteLen / 1024).toFixed(1)} KB)...`);

    const t0 = Date.now();
    const data = await spiDumpRange(slot.addr, byteLen, (got, total) => {
      setProgress(Math.max(5, Math.round((got / Math.max(1, total)) * 95)));
    });
    await spiFinish();
    loaderActive = false;

    const elapsedSec = Math.max(0.05, (Date.now() - t0) / 1000);
    const kbps = (byteLen / 1024) / elapsedSec;

    if (!workingFlash) {
      workingFlash = new Uint8Array(FLASH_SIZE);
      workingFlash.fill(0xFF);
      workingName = `raz_spiflash_${j.jedec.replace(/^0x/i, '')}`;
      workingIsGraz = false;
      dirtySectors.clear();
      editedSlotIds.clear();
    }
    workingFlash.set(data, slot.addr);

    setProgress(100);
    updateWorkingUI();
    renderThumbGrid();
    previewExistingSlot();
    log(`Pulled stock slot "${slot.name}" (0x${hexAddr}, ${(byteLen / 1024).toFixed(1)} KB) in ${elapsedSec.toFixed(1)}s (${kbps.toFixed(1)} KB/s) — preview updated.`);
  } catch (e) {
    log(`Pull stock slot error: ${e.message || e}`);
  } finally {
    if (loaderActive) await spiFinish();
    btn.disabled = false;
  }
}

function saveExistingSlotPng() {
  if (!workingFlash) return;
  const s = getSelectedSlot();
  const tmp = document.createElement('canvas');
  tmp.width = s.w;
  tmp.height = s.h;
  drawRgb565ToCtx(tmp.getContext('2d'), workingFlash, s.addr, s.w, s.h);
  tmp.toBlob(blob => {
    const url = URL.createObjectURL(blob);
    const a = document.createElement('a');
    a.href = url;
    a.download = `${s.id}_0x${s.addr.toString(16)}_${s.w}x${s.h}.png`;
    document.body.appendChild(a);
    a.click();
    setTimeout(() => { document.body.removeChild(a); URL.revokeObjectURL(url); }, 1000);
    log(`Saved PNG: ${a.download}`);
  }, 'image/png');
}

/* --- Import manifest.json From flash_asset_tool.py --- */

async function importManifestFile(file) {
  if (!file) return;
  try {
    const entries = JSON.parse(await file.text());
    if (!Array.isArray(entries) || entries.length === 0) throw new Error('Empty or invalid manifest.json');

    const byIdx = new Map();
    entries.forEach(e => {
      if (!byIdx.has(e.idx)) {
        const w = parseInt(e.w, 10), h = parseInt(e.h, 10);
        const frames = parseInt(e.frames || 1, 10);
        const cat = String(e.category || `Asset_${e.idx}`).replace(/_f\d+$/, '');
        const group = (frames > 1 || (w >= 120 && h >= 100)) ? 'main' : ((w <= 24 && h <= 24) ? 'small' : 'icons');
        byIdx.set(e.idx, {
          id: `mf_${e.idx}`,
          name: cat,
          addr: parseInt(e.offset, 16),
          w, h, frames, group
        });
      }
    });

    const slots = Array.from(byIdx.values());
    LAYOUTS.custom = { label: "Custom JSON", slots };
    const sel = document.getElementById('layoutSelect');
    if (!Array.from(sel.options).some(o => o.value === 'custom')) {
      const opt = document.createElement('option');
      opt.value = 'custom';
      opt.textContent = `Imported Manifest (${slots.length} slots)`;
      sel.appendChild(opt);
    } else {
      sel.querySelector('option[value="custom"]').textContent = `Imported Manifest (${slots.length} slots)`;
    }
    applyLayout('custom', `imported ${file.name}`);
  } catch (e) {
    log(`Manifest import error: ${e.message}`);
  }
}

/* --- Load / Pull / Save Working 4 MB .bin --- */

async function loadWorkingBinFile(file) {
  if (!file) return;
  try {
    const raw = new Uint8Array(await file.arrayBuffer());
    if (raw.length < 0x390000) throw new Error(`Expected 4 MB SPI dump, got ${raw.length} bytes.`);
    workingFlash = new Uint8Array(FLASH_SIZE);
    workingFlash.fill(0xFF);
    workingFlash.set(raw.subarray(0, Math.min(raw.length, FLASH_SIZE)));
    workingName = file.name.replace(/\.[^.]+$/, '');
    dirtySectors.clear();
    editedSlotIds.clear();

    const graz = parseGrazToc(workingFlash);
    if (graz) {
      loadGrazIntoGallery(graz, workingFlash, `from ${file.name}`);
      updateWorkingUI();
      return;
    }

    workingIsGraz = false;
    const det = detectLayoutFromSectors(
      workingFlash.subarray(0, 4096),
      workingFlash.subarray(0x380000, 0x381000)
    );
    applyLayout(det.key, `from ${file.name}, header=${det.magic}`);
    updateWorkingUI();
    previewExistingSlot();
  } catch (e) {
    log(`Load .bin error: ${e.message}`);
  }
}

function triggerDownload(bytes, filename) {
  const blob = new Blob([bytes], { type: 'application/octet-stream' });
  const url = URL.createObjectURL(blob);
  const a = document.createElement('a');
  a.href = url;
  a.download = filename;
  document.body.appendChild(a);
  a.click();
  setTimeout(() => { document.body.removeChild(a); URL.revokeObjectURL(url); }, 1000);
}

function saveWorkingBin() {
  if (!workingFlash) return;
  const tag = editedSlotIds.size > 0 ? '_patched' : '_backup';
  const lbl = workingIsGraz ? 'GRAZ' : LAYOUTS[activeLayout].label.replace(/\s+/g, '');
  const fname = `${workingName}_${lbl}${tag}.bin`;
  triggerDownload(workingFlash, fname);
  log(`Saved 4 MB image to phone: ${fname}`);
}

/* --- Pure-JS Native Video FPS Detection, Gallery Video Math & GRAZ TOC Codec --- */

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
    return { ok: false, ...cap, newByteLen: 0, error: `Slot #${targetIndex + 1} upload blocked: empty asset.` };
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
    error: `Slot #${targetIndex + 1} upload blocked: new asset is ${reqKb} KB, but Slot #${targetIndex + 1} only has ${availKb} KB available before ${boundDesc}. Clear space in the TOC and try again.`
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
      // Anchor untouched sibling address & metadata so remote slots on Flash remain 100% valid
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

function parseGrazToc(buf4mb) {
  if (!buf4mb || buf4mb.length < GALLERY_TOC_ADDR + SECTOR_SIZE) return null;
  const tocSec = buf4mb.subarray(GALLERY_TOC_ADDR, GALLERY_TOC_ADDR + SECTOR_SIZE);
  const toc = parseGrazTocSector(tocSec);
  if (!toc) return null;
  const items = toc.entries.map(e => ({
    name: `Slot #${e.index + 1}${e.frames > 1 ? ' Anim' : ' Still'}`,
    flash_addr: e.flash_addr,
    x: e.x,
    y: e.y,
    w: e.w,
    h: e.h,
    frames: e.frames,
    delayMs: e.delayMs,
    stride: e.stride,
    fps: e.fps,
    bytes: buf4mb.slice(e.flash_addr, e.flash_addr + e.byteLen)
  }));
  return { ...toc, items };
}

function formatFps(fps) {
  if (!Number.isFinite(fps) || fps <= 0) return 'Unknown';
  const roundedInt = Math.round(fps);
  if (Math.abs(fps - roundedInt) < 0.02) return String(roundedInt);
  return fps.toFixed(2).replace(/0$/, '');
}

function computeGalleryVideoParams(startSec, endSec, targetFps, freeBytes, frameBytes = 128 * 160 * 2, usedBytes = 0) {
  const s = Number.isFinite(startSec) ? Math.max(0, startSec) : 0;
  const e = Number.isFinite(endSec) ? endSec : (s + 2.0);
  const fps = Number.isFinite(targetFps) ? Math.min(30, Math.max(0.25, targetFps)) : 12;
  const duration = Math.max(0.05, e - s);
  const frameCount = Math.max(1, Math.round(duration * fps));
  const delayMs = Math.max(10, Math.round(1000 / fps));
  const safeFree = Math.max(0, freeBytes);
  const maxFitFrames = Math.max(0, Math.floor(safeFree / frameBytes));
  const totalBytes = frameCount * frameBytes;
  const exceedsToc = totalBytes > safeFree;
  const crossesSerialStage = !exceedsToc && ((usedBytes + totalBytes) > SERIAL_BOOT_STAGE_ADDR);
  return {
    startSec: s,
    endSec: Math.max(s + 0.05, e),
    duration,
    targetFps: fps,
    frameCount,
    delayMs,
    totalBytes,
    freeBytes: safeFree,
    maxFitFrames,
    exceedsToc,
    crossesSerialStage
  };
}

function readBoxHeader(u8, pos, end) {
  if (pos + 8 > end) return null;
  const dv = new DataView(u8.buffer, u8.byteOffset, u8.byteLength);
  let size = dv.getUint32(pos, false);
  const type = String.fromCharCode(u8[pos + 4], u8[pos + 5], u8[pos + 6], u8[pos + 7]);
  let hdrLen = 8;
  if (size === 1) {
    if (pos + 16 > end) return null;
    const hi = dv.getUint32(pos + 8, false);
    const lo = dv.getUint32(pos + 12, false);
    size = hi * 4294967296 + lo;
    hdrLen = 16;
  } else if (size === 0) {
    size = end - pos;
  }
  if (size < hdrLen || pos + size > end) return null;
  return { type, start: pos, dataStart: pos + hdrLen, end: pos + size, size };
}

function parseMp4FpsFromBytes(u8) {
  if (!u8 || u8.length < 16) return null;
  const dv = new DataView(u8.buffer, u8.byteOffset, u8.byteLength);

  function parseMdia(start, end) {
    let isVideo = false;
    let timescale = 0;
    let mdhdDur = 0;
    let sttsSamples = 0;
    let sttsDelta = 0;

    function scanStbl(s, e) {
      let p = s;
      while (p + 8 <= e) {
        const b = readBoxHeader(u8, p, e);
        if (!b) break;
        if (b.type === 'stts' && b.dataStart + 8 <= b.end) {
          const count = dv.getUint32(b.dataStart + 4, false);
          let off = b.dataStart + 8;
          for (let i = 0; i < count && off + 8 <= b.end; i++, off += 8) {
            const sc = dv.getUint32(off, false);
            const sd = dv.getUint32(off + 4, false);
            sttsSamples += sc;
            sttsDelta += sc * sd;
          }
        }
        p = b.end;
      }
    }

    function scanMinf(s, e) {
      let p = s;
      while (p + 8 <= e) {
        const b = readBoxHeader(u8, p, e);
        if (!b) break;
        if (b.type === 'stbl') scanStbl(b.dataStart, b.end);
        p = b.end;
      }
    }

    let p = start;
    while (p + 8 <= end) {
      const b = readBoxHeader(u8, p, end);
      if (!b) break;
      if (b.type === 'hdlr' && b.dataStart + 12 <= b.end) {
        const htype = String.fromCharCode(
          u8[b.dataStart + 8], u8[b.dataStart + 9], u8[b.dataStart + 10], u8[b.dataStart + 11]
        );
        if (htype === 'vide') isVideo = true;
      } else if (b.type === 'mdhd' && b.dataStart + 20 <= b.end) {
        const ver = u8[b.dataStart];
        if (ver === 1 && b.dataStart + 32 <= b.end) {
          timescale = dv.getUint32(b.dataStart + 20, false);
          const hi = dv.getUint32(b.dataStart + 24, false);
          const lo = dv.getUint32(b.dataStart + 28, false);
          mdhdDur = hi * 4294967296 + lo;
        } else if (ver === 0) {
          timescale = dv.getUint32(b.dataStart + 12, false);
          mdhdDur = dv.getUint32(b.dataStart + 16, false);
        }
      } else if (b.type === 'minf') {
        scanMinf(b.dataStart, b.end);
      }
      p = b.end;
    }

    if (!isVideo || timescale <= 0 || sttsSamples <= 0) return null;
    const denom = (sttsDelta > 0) ? sttsDelta : mdhdDur;
    if (denom <= 0) return null;
    const fps = (timescale * sttsSamples) / denom;
    return (fps >= 0.5 && fps <= 240) ? fps : null;
  }

  function scanContainer(start, end) {
    let p = start;
    while (p + 8 <= end) {
      const b = readBoxHeader(u8, p, end);
      if (!b) break;
      if (b.type === 'moov' || b.type === 'trak') {
        const res = scanContainer(b.dataStart, b.end);
        if (res !== null) return res;
      } else if (b.type === 'mdia') {
        const res = parseMdia(b.dataStart, b.end);
        if (res !== null) return res;
      }
      p = b.end;
    }
    return null;
  }

  return scanContainer(0, u8.length);
}

function readEbmlVint(u8, pos, end, maskLeadingBit) {
  if (pos >= end) return null;
  const first = u8[pos];
  if (first === 0) return null;
  let len = 1;
  let mask = 0x80;
  while (len <= 8 && (first & mask) === 0) {
    mask >>= 1;
    len++;
  }
  if (len > 8 || pos + len > end) return null;
  let val = maskLeadingBit ? (first & (mask - 1)) : first;
  for (let i = 1; i < len; i++) val = val * 256 + u8[pos + i];
  return { val, len };
}

function parseEbmlFpsFromBytes(u8) {
  if (!u8 || u8.length < 16) return null;
  if (!(u8[0] === 0x1A && u8[1] === 0x45 && u8[2] === 0xDF && u8[3] === 0xA3)) return null;

  function readUintBE(start, len) {
    let v = 0;
    for (let i = 0; i < len; i++) v = v * 256 + u8[start + i];
    return v;
  }

  function parseTrackEntry(start, end) {
    let trackType = 0;
    let defaultDurNs = 0;
    let p = start;
    while (p < end) {
      const id = readEbmlVint(u8, p, end, false);
      if (!id) break;
      const sz = readEbmlVint(u8, p + id.len, end, true);
      if (!sz) break;
      const dStart = p + id.len + sz.len;
      const dEnd = Math.min(end, dStart + sz.val);
      if (id.val === 0x83 && dEnd > dStart) trackType = readUintBE(dStart, dEnd - dStart);
      else if (id.val === 0x23E383 && dEnd > dStart) defaultDurNs = readUintBE(dStart, dEnd - dStart);
      p = dEnd;
    }
    if (trackType === 1 && defaultDurNs > 0) {
      const fps = 1e9 / defaultDurNs;
      if (fps >= 0.5 && fps <= 240) return fps;
    }
    return null;
  }

  function scanEbml(start, end, depth) {
    if (depth > 4) return null;
    let p = start;
    while (p < end) {
      const id = readEbmlVint(u8, p, end, false);
      if (!id) break;
      const sz = readEbmlVint(u8, p + id.len, end, true);
      if (!sz) break;
      const dStart = p + id.len + sz.len;
      const unknownSz = (sz.val === (Math.pow(2, 7 * sz.len) - 1));
      const dEnd = unknownSz ? end : Math.min(end, dStart + sz.val);
      if (id.val === 0x18538067 || id.val === 0x1654AE6B) { // Segment / Tracks
        const res = scanEbml(dStart, dEnd, depth + 1);
        if (res !== null) return res;
      } else if (id.val === 0xAE) { // TrackEntry
        const res = parseTrackEntry(dStart, dEnd);
        if (res !== null) return res;
      }
      if (dEnd <= p) break;
      p = dEnd;
    }
    return null;
  }

  return scanEbml(0, u8.length, 0);
}

async function detectContainerFps(file) {
  try {
    const headLen = Math.min(file.size, 262144);
    const head = new Uint8Array(await file.slice(0, headLen).arrayBuffer());
    if (head.length >= 4 && head[0] === 0x1A && head[1] === 0x45 && head[2] === 0xDF && head[3] === 0xA3) {
      return parseEbmlFpsFromBytes(head);
    }

    // Walk top-level ISO BMFF boxes (MP4/MOV/M4V) to read only the moov box
    let pos = 0;
    for (let step = 0; step < 64 && pos + 8 <= file.size; step++) {
      const hdr = new Uint8Array(await file.slice(pos, Math.min(file.size, pos + 16)).arrayBuffer());
      if (hdr.length < 8) break;
      const dv = new DataView(hdr.buffer, hdr.byteOffset, hdr.byteLength);
      let size = dv.getUint32(0, false);
      const type = String.fromCharCode(hdr[4], hdr[5], hdr[6], hdr[7]);
      let hdrLen = 8;
      if (size === 1 && hdr.length >= 16) {
        size = dv.getUint32(8, false) * 4294967296 + dv.getUint32(12, false);
        hdrLen = 16;
      } else if (size === 0) {
        size = file.size - pos;
      }
      if (size < hdrLen) break;
      if (type === 'moov') {
        if (size <= 16 * 1024 * 1024) {
          const moovBytes = new Uint8Array(await file.slice(pos, pos + size).arrayBuffer());
          return parseMp4FpsFromBytes(moovBytes);
        }
        break;
      }
      pos += size;
    }
  } catch (_) {}
  return null;
}

async function probeVideoFpsViaRvfc(videoEl, timeoutMs = 500) {
  if (!videoEl || typeof videoEl.requestVideoFrameCallback !== 'function') return null;
  const savedTime = videoEl.currentTime || 0;
  const savedMuted = videoEl.muted;
  return new Promise(resolve => {
    let done = false;
    let handle = null;
    const times = [];
    const finish = (fps) => {
      if (done) return;
      done = true;
      clearTimeout(timer);
      if (handle !== null && typeof videoEl.cancelVideoFrameCallback === 'function') {
        try { videoEl.cancelVideoFrameCallback(handle); } catch (_) {}
      }
      try { videoEl.pause(); } catch (_) {}
      videoEl.muted = savedMuted;
      try { videoEl.currentTime = savedTime; } catch (_) {}
      resolve(fps);
    };
    const timer = setTimeout(() => {
      if (times.length >= 3) {
        const dts = [];
        for (let i = 1; i < times.length; i++) {
          const dt = times[i] - times[i - 1];
          if (dt > 0.002 && dt < 2.0) dts.push(dt);
        }
        if (dts.length > 0) {
          dts.sort((a, b) => a - b);
          const med = dts[Math.floor(dts.length / 2)];
          const fps = 1 / med;
          if (fps >= 0.5 && fps <= 240) { finish(fps); return; }
        }
      }
      finish(null);
    }, timeoutMs);

    const onFrame = (_now, meta) => {
      if (done) return;
      if (meta && Number.isFinite(meta.mediaTime)) {
        if (times.length === 0 || meta.mediaTime > times[times.length - 1] + 0.001) {
          times.push(meta.mediaTime);
        }
      }
      if (times.length >= 6) {
        const dts = [];
        for (let i = 1; i < times.length; i++) {
          const dt = times[i] - times[i - 1];
          if (dt > 0.002 && dt < 2.0) dts.push(dt);
        }
        dts.sort((a, b) => a - b);
        const fps = dts.length ? (1 / dts[Math.floor(dts.length / 2)]) : null;
        finish((fps && fps >= 0.5 && fps <= 240) ? fps : null);
        return;
      }
      handle = videoEl.requestVideoFrameCallback(onFrame);
    };

    try {
      videoEl.muted = true;
      handle = videoEl.requestVideoFrameCallback(onFrame);
      const p = videoEl.play();
      if (p && typeof p.catch === 'function') p.catch(() => finish(null));
    } catch (_) {
      finish(null);
    }
  });
}

function getGalleryUsedBytes() {
  const resolved = getGrazResolvedItems(galleryItems);
  return resolved.reduce((maxEnd, r) => Math.max(maxEnd, r.addr + r.byteLen), 0);
}

function getGalleryVideoCalc() {
  const startSec  = parseFloat(document.getElementById('vidStart').value);
  const endSec    = parseFloat(document.getElementById('vidEnd').value);
  const targetFps = parseFloat(document.getElementById('vidFps').value);
  const usedBytes = getGalleryUsedBytes();
  const freeBytes = Math.max(0, GALLERY_TOC_ADDR - usedBytes);
  const frameBytes = 128 * 160 * 2;
  return computeGalleryVideoParams(startSec, endSec, targetFps, freeBytes, frameBytes, usedBytes);
}

function getGalleryVideoParamKey() {
  const c = getGalleryVideoCalc();
  return [
    mediaFileKey,
    c.startSec.toFixed(3),
    c.endSec.toFixed(3),
    c.targetFps.toFixed(3),
    c.frameCount,
    c.delayMs,
    document.getElementById('fitMode').value,
    document.getElementById('rotDeg').value,
    document.getElementById('zoom').value,
    document.getElementById('panX').value,
    document.getElementById('panY').value,
    document.getElementById('bri').value,
    document.getElementById('con').value,
    128, 160
  ].join('|');
}

function updateVideoMetaAndCalcUI() {
  const isVid = (mediaType === 'video');
  const isGalVid = (appMode === 'gallery' && isVid);

  const previewBtn = document.getElementById('btnPreviewVideo');
  previewBtn.classList.toggle('hidden', !isGalVid);
  previewBtn.disabled = !isGalVid;

  const metaTxt = document.getElementById('vidMetaText');
  const matchBtn = document.getElementById('btnUseNativeFps');
  if (isVid && srcVid.readyState >= 1) {
    const durStr = Number.isFinite(srcVid.duration) ? `${srcVid.duration.toFixed(1)}s` : '?s';
    const nativeStr = (videoNativeFps === 'detecting')
      ? 'Detecting...'
      : (Number.isFinite(videoNativeFps) ? `${formatFps(videoNativeFps)} fps` : 'Unknown');
    metaTxt.textContent = `Loaded: ${mediaFileName} • ${durStr} • ${srcVid.videoWidth}×${srcVid.videoHeight} • Native: ${nativeStr}`;
    const showMatch = isGalVid && Number.isFinite(videoNativeFps);
    matchBtn.classList.toggle('hidden', !showMatch);
    if (showMatch) {
      const clamped = Math.min(30, Math.max(0.5, Math.round(videoNativeFps * 2) / 2));
      matchBtn.textContent = `Use ${formatFps(clamped)} fps`;
    }
  } else {
    metaTxt.textContent = 'No video loaded';
    matchBtn.classList.add('hidden');
  }

  const calcEl = document.getElementById('vidCalcSummary');
  if (!isGalVid) {
    calcEl.classList.add('hidden');
    return;
  }

  const c = getGalleryVideoCalc();
  const usedKb = Math.round(c.totalBytes / 1024);
  const freeKb = Math.round(c.freeBytes / 1024);
  let msg = `Calc: ${c.frameCount} frame${c.frameCount === 1 ? '' : 's'} • ${c.delayMs} ms/frame (${formatFps(c.targetFps)} fps) • ${usedKb} KB (${freeKb} KB free)`;
  calcEl.className = 'vid-calc';
  if (c.exceedsToc) {
    calcEl.classList.add('err');
    msg += ` — EXCEEDS 0x3FE000 TOC! Max ${c.maxFitFrames} frames fit`;
  } else if (c.crossesSerialStage) {
    calcEl.classList.add('warn');
    msg += ' — Note: crosses 0x3E0000 serial-flash staging area';
  }
  calcEl.textContent = msg;
  calcEl.classList.remove('hidden');
  document.getElementById('previewInfo').textContent = `128×160 • ${c.frameCount} frame(s) @ ${c.delayMs}ms • BE RGB565`;
}

function applyNativeFps() {
  if (!Number.isFinite(videoNativeFps)) return;
  const clamped = Math.min(30, Math.max(0.5, Math.round(videoNativeFps * 2) / 2));
  document.getElementById('vidFps').value = String(clamped);
  onVideoParamChange(false);
}

function stopVideoPreviewPlayback() {
  if (vidPreviewTimer !== null) {
    clearInterval(vidPreviewTimer);
    vidPreviewTimer = null;
  }
  vidPreviewPlaying = false;
  const btn = document.getElementById('btnVidPlayPause');
  if (btn) btn.textContent = 'Play';
}

function invalidateVideoPreview(clearAll) {
  stopVideoPreviewPlayback();
  if (clearAll) {
    videoPreviewCache = null;
    vidPreviewIdx = 0;
    document.getElementById('vidPreviewCard').classList.add('hidden');
    document.getElementById('vidScrub').max = '0';
    document.getElementById('vidScrub').value = '0';
    document.getElementById('vidFrameCounter').textContent = 'Frame 0 / 0 (0 ms)';
  } else if (videoPreviewCache) {
    const st = document.getElementById('vidPreviewState');
    st.textContent = 'Stale — params changed';
    st.style.background = '#92400e';
  }
}

function showVideoPreviewFrame(idx) {
  if (!videoPreviewCache || videoPreviewCache.frameCount <= 0) return;
  const n = videoPreviewCache.frameCount;
  vidPreviewIdx = ((idx % n) + n) % n;
  const stride = videoPreviewCache.w * videoPreviewCache.h * 2;
  drawRgb565ToCtx(vidAnimCtx, videoPreviewCache.bytes, vidPreviewIdx * stride, videoPreviewCache.w, videoPreviewCache.h);
  document.getElementById('vidFrameCounter').textContent =
    `Frame ${vidPreviewIdx + 1} / ${n} (${videoPreviewCache.delayMs} ms)`;
  document.getElementById('vidScrub').value = String(vidPreviewIdx);
}

function startVideoPreviewPlayback() {
  stopVideoPreviewPlayback();
  if (!videoPreviewCache || videoPreviewCache.frameCount <= 0) return;
  showVideoPreviewFrame(vidPreviewIdx);
  if (videoPreviewCache.frameCount <= 1) return;
  vidPreviewPlaying = true;
  document.getElementById('btnVidPlayPause').textContent = 'Pause';
  vidPreviewTimer = setInterval(() => {
    if (!videoPreviewCache || appMode !== 'gallery') {
      stopVideoPreviewPlayback();
      return;
    }
    showVideoPreviewFrame(vidPreviewIdx + 1);
  }, Math.max(10, videoPreviewCache.delayMs));
}

function toggleVideoPreviewPlay() {
  if (!videoPreviewCache) return;
  if (vidPreviewPlaying) stopVideoPreviewPlayback();
  else startVideoPreviewPlayback();
}

function onVidScrub(val) {
  if (!videoPreviewCache) return;
  const idx = parseInt(val, 10) || 0;
  showVideoPreviewFrame(idx);
}

function onVideoParamChange(shouldSeek) {
  if (videoPreviewCache && videoPreviewCache.paramKey !== getGalleryVideoParamKey()) {
    invalidateVideoPreview(false);
  }
  updateVideoMetaAndCalcUI();
  if (shouldSeek) seekPreview();
}

/* --- Media Loading & RGB565 Encoding --- */

function loadMedia(file) {
  if (!file) return;
  invalidateVideoPreview(true);
  stopSlotAnimPreview();
  if (currentMediaUrl) {
    try { URL.revokeObjectURL(currentMediaUrl); } catch (_) {}
    currentMediaUrl = null;
  }

  mediaName     = file.name.replace(/\.[^.]+$/, '');
  mediaFileName = file.name;
  mediaFileKey  = `${file.name}:${file.size}:${file.lastModified}`;
  const url     = URL.createObjectURL(file);
  currentMediaUrl = url;

  if (file.type.startsWith('video/')) {
    mediaType = 'video';
    srcImg = null;
    videoNativeFps = 'detecting';
    const seq = ++videoDetectSeq;
    srcVid.src = url;
    srcVid.onloadedmetadata = async () => {
      if (seq !== videoDetectSeq) return;
      document.getElementById('videoControls').classList.remove('hidden');
      const dur = Number.isFinite(srcVid.duration) ? srcVid.duration : 2.0;
      document.getElementById('vidStart').value = '0';
      document.getElementById('vidEnd').value   = Math.min(dur, 2.5).toFixed(1);
      updateVideoMetaAndCalcUI();
      onSlotChange(false);
      seekPreview();

      let fps = await detectContainerFps(file);
      if (seq !== videoDetectSeq) return;
      if (fps === null) {
        fps = await probeVideoFpsViaRvfc(srcVid, 500);
        if (seq !== videoDetectSeq) return;
      }
      videoNativeFps = fps;
      updateVideoMetaAndCalcUI();
      seekPreview();
      log(`Loaded video "${file.name}" (${srcVid.videoWidth}×${srcVid.videoHeight}, ${dur.toFixed(2)}s, Native: ${fps ? formatFps(fps) + ' fps' : 'Unknown'})`);
    };
  } else {
    mediaType = 'image';
    videoNativeFps = null;
    document.getElementById('videoControls').classList.add('hidden');
    updateVideoMetaAndCalcUI();
    const img = new Image();
    img.onload = () => {
      srcImg = img;
      onSlotChange(false);
      log(`Loaded image "${file.name}" (${img.naturalWidth}×${img.naturalHeight})`);
    };
    img.src = url;
  }
}

function seekPreview() {
  if (mediaType !== 'video') return;
  const t = parseFloat(document.getElementById('vidStart').value) || 0;
  srcVid.onseeked = () => renderPreview();
  srcVid.currentTime = Math.min(t, Math.max(0, (srcVid.duration || 0.1) - 0.01));
}

function drawSourceToCanvas(source, sw, sh) {
  const dw = canvas.width, dh = canvas.height;
  const fit  = document.getElementById('fitMode').value;
  const rot  = parseInt(document.getElementById('rotDeg').value, 10) * Math.PI / 180;
  const zoom = parseFloat(document.getElementById('zoom').value);
  const panX = parseInt(document.getElementById('panX').value, 10);
  const panY = parseInt(document.getElementById('panY').value, 10);
  const bri  = document.getElementById('bri').value;
  const con  = document.getElementById('con').value;

  document.getElementById('zoomVal').textContent = zoom.toFixed(2);
  document.getElementById('panXVal').textContent = panX;
  document.getElementById('panYVal').textContent = panY;
  document.getElementById('briVal').textContent  = bri;
  document.getElementById('conVal').textContent  = con;

  ctx.save();
  ctx.filter = 'none';
  ctx.fillStyle = '#000';
  ctx.fillRect(0, 0, dw, dh);

  ctx.filter = `brightness(${bri}%) contrast(${con}%)`;
  ctx.translate(dw / 2 + panX, dh / 2 + panY);
  ctx.rotate(rot);

  const rotated = (Math.abs(Math.sin(rot)) > 0.5);
  const effW = rotated ? dh : dw;
  const effH = rotated ? dw : dh;

  let drawW = effW, drawH = effH;
  if (fit !== 'stretch') {
    const scale = (fit === 'cover') ? Math.max(effW / sw, effH / sh) : Math.min(effW / sw, effH / sh);
    drawW = sw * scale;
    drawH = sh * scale;
  }
  drawW *= zoom;
  drawH *= zoom;

  ctx.drawImage(source, -drawW / 2, -drawH / 2, drawW, drawH);
  ctx.restore();
}

function canvasToRgb565BE() {
  const imgData = ctx.getImageData(0, 0, canvas.width, canvas.height);
  const d = imgData.data;
  const out = new Uint8Array(canvas.width * canvas.height * 2);
  let o = 0;
  for (let i = 0; i < d.length; i += 4) {
    const r = d[i], g = d[i + 1], b = d[i + 2];
    const v = ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
    out[o++] = (v >> 8) & 0xFF;
    out[o++] = v & 0xFF;
    d[i]     = (r & 0xF8);
    d[i + 1] = (g & 0xFC);
    d[i + 2] = (b & 0xF8);
  }
  ctx.putImageData(imgData, 0, 0);
  return out;
}

function renderPreview() {
  if (videoPreviewCache && appMode === 'gallery' && mediaType === 'video' && videoPreviewCache.paramKey !== getGalleryVideoParamKey()) {
    invalidateVideoPreview(false);
  }
  if (mediaType === 'image' && srcImg) {
    drawSourceToCanvas(srcImg, srcImg.naturalWidth, srcImg.naturalHeight);
    canvasToRgb565BE();
  } else if (mediaType === 'video' && srcVid.readyState >= 2) {
    drawSourceToCanvas(srcVid, srcVid.videoWidth, srcVid.videoHeight);
    canvasToRgb565BE();
  }
}

function seekVideoAsync(timeSec) {
  return new Promise(resolve => {
    srcVid.onseeked = () => resolve();
    srcVid.currentTime = Math.min(Math.max(0, timeSec), Math.max(0, (srcVid.duration || 0.1) - 0.01));
  });
}

async function encodeCurrentAsset(targetFrames, progMax = 35) {
  const frameBytes = canvas.width * canvas.height * 2;
  const out = new Uint8Array(frameBytes * targetFrames);

  if (mediaType === 'image' && srcImg) {
    drawSourceToCanvas(srcImg, srcImg.naturalWidth, srcImg.naturalHeight);
    const single = canvasToRgb565BE();
    for (let f = 0; f < targetFrames; f++) out.set(single, f * frameBytes);
    return out;
  }

  if (mediaType === 'video' && srcVid.readyState >= 2) {
    const t0 = parseFloat(document.getElementById('vidStart').value) || 0;
    const t1 = Math.max(t0 + 0.05, parseFloat(document.getElementById('vidEnd').value) || srcVid.duration || 2.0);
    for (let f = 0; f < targetFrames; f++) {
      const frac = targetFrames > 1 ? f / (targetFrames - 1) : 0;
      await seekVideoAsync(t0 + frac * (t1 - t0));
      drawSourceToCanvas(srcVid, srcVid.videoWidth, srcVid.videoHeight);
      out.set(canvasToRgb565BE(), f * frameBytes);
      setProgress(Math.round(((f + 1) / targetFrames) * progMax));
    }
    return out;
  }

  throw new Error('Load a replacement photo or video first.');
}

/* --- ESP32-C6 Bridge SPI Helpers (with retries + explicit error reporting) --- */

async function spiInit() {
  let lastErr = '';
  for (let attempt = 1; attempt <= 2; attempt++) {
    const r = await fetch(apiUrl('/api/spi_init'), { method: 'POST' });
    const txt = await r.text();
    let j = null;
    try { j = JSON.parse(txt); } catch (_) {}
    if (r.ok && j && j.ok) return j;
    lastErr = j ? `SRAM loader failed (JEDEC=${j.jedec || 'NONE'})` : `HTTP ${r.status}: ${txt}`;
    if (attempt < 2) {
      log(`SPI init retry (${lastErr})...`);
      await new Promise(res => setTimeout(res, 250));
    }
  }
  throw new Error(lastErr);
}

async function spiReadSector(sectorAddr) {
  let lastErr = '';
  for (let attempt = 1; attempt <= 3; attempt++) {
    try {
      const r = await fetch(apiUrl(`/api/spi_read_sector?addr=${sectorAddr}`));
      if (r.ok) {
        const buf = new Uint8Array(await r.arrayBuffer());
        if (buf.length === SECTOR_SIZE) return buf;
        lastErr = `Short read (${buf.length} B)`;
      } else {
        lastErr = `HTTP ${r.status}: ${await r.text()}`;
      }
    } catch (e) {
      lastErr = e.message || String(e);
    }
    if (attempt < 3) await new Promise(res => setTimeout(res, 250 * attempt));
  }
  throw new Error(`spi_read_sector(0x${sectorAddr.toString(16)}) failed: ${lastErr}`);
}

async function spiWriteBatch(startAddr, bytes, preErased = false) {
  let lastErr = '';
  const url = apiUrl(`/api/spi_write_sector?addr=${startAddr}${preErased ? '&pre_erased=1' : ''}`);
  for (let attempt = 1; attempt <= 5; attempt++) {
    try {
      const r = await fetch(url, {
        method: 'POST',
        headers: { 'Content-Type': 'application/octet-stream' },
        body: bytes
      });
      if (r.ok) return;
      lastErr = `HTTP ${r.status}: ${await r.text()}`;
    } catch (e) {
      lastErr = e.message || String(e);
    }
    log(`Retry ${attempt}/5 @ 0x${startAddr.toString(16)} (${lastErr})`);
    await new Promise(res => setTimeout(res, 350 * attempt));
  }
  throw new Error(`spi_write_sector(0x${startAddr.toString(16)}) failed after 5 retries: ${lastErr}`);
}

async function spiErase64k(blockAddr, preserveSettings = true) {
  // Never erase 0x3F0000 block via 0xD8 when preserving 0x3FF000 SET1/SNK1
  if (preserveSettings && blockAddr === 0x3F0000) return false;
  try {
    const r = await fetch(apiUrl(`/api/spi_erase_64k?addr=${blockAddr}&preserve_settings=${preserveSettings ? 1 : 0}`), {
      method: 'POST'
    });
    return r.ok;
  } catch (_) {
    return false;
  }
}

async function spiWriteSector(sectorAddr, data4k) {
  return spiWriteBatch(sectorAddr, data4k);
}

async function spiFinish() {
  try {
    await fetch(apiUrl('/api/spi_finish'), { method: 'POST' });
  } catch (_) {}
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

function setGalSlotStatus(msg, level = 'info') {
  const el = document.getElementById('galSlotStatus');
  if (!el) return;
  if (!msg) {
    el.classList.add('hidden');
    el.textContent = '';
    return;
  }
  el.className = 'vid-calc' + (level === 'err' ? ' err' : (level === 'warn' ? ' warn' : ''));
  el.textContent = msg;
  el.classList.remove('hidden');
}

function loadGrazIntoGallery(graz, flashBuf, sourceNote) {
  workingIsGraz = true;
  setGalSlotStatus('');
  galleryItems = graz.entries.map(e => ({
    name: `Slot #${e.index + 1}${e.frames > 1 ? ' Anim' : ' Still'}`,
    flash_addr: e.flash_addr,
    x: e.x,
    y: e.y,
    w: e.w,
    h: e.h,
    frames: e.frames,
    delayMs: e.delayMs,
    stride: e.stride,
    fps: e.fps,
    byteLen: e.byteLen,
    remoteOnly: !flashBuf,
    bytes: flashBuf ? flashBuf.slice(e.flash_addr, e.flash_addr + e.byteLen) : null
  }));
  const badge = document.getElementById('layoutBadge');
  badge.textContent = `GRAZ (${graz.entryCount})`;
  badge.style.background = '#6d28d9';
  setMode('gallery');
  renderGalleryList(graz);
  if (galleryItems.length > 0 && galleryItems[0].bytes && galleryItems[0].bytes.length >= galleryItems[0].w * galleryItems[0].h * 2) {
    previewGalleryItem(0);
  }
  const usedKb = Math.round(graz.totalBytes / 1024);
  log(`Layout: Custom Gallery (GRAZ) — ${graz.entryCount} slots, ${usedKb} KB used (${sourceNote})`);
}

function loadGrazMetadataOnly(graz, elapsedSec, extraNote = '') {
  workingIsGraz = true;
  galleryItems = graz.entries.map(e => ({
    name: `Slot #${e.index + 1}${e.frames > 1 ? ' Anim' : ' Still'}`,
    flash_addr: e.flash_addr,
    x: e.x,
    y: e.y,
    w: e.w,
    h: e.h,
    frames: e.frames,
    delayMs: e.delayMs,
    stride: e.stride,
    fps: e.fps,
    byteLen: e.byteLen,
    remoteOnly: true,
    bytes: null
  }));
  const badge = document.getElementById('layoutBadge');
  badge.textContent = `GRAZ (${graz.entryCount})`;
  badge.style.background = '#6d28d9';
  setMode('gallery');
  renderGalleryList(graz);
  const usedKb = Math.round(graz.totalBytes / 1024);
  const freeKb = Math.max(0, Math.round((GALLERY_TOC_ADDR - graz.maxEnd) / 1024));
  const msg = `GRAZ TOC checked (${elapsedSec.toFixed(1)}s): ${graz.entryCount} slot(s), ${usedKb} KB used, ${freeKb} KB free (pixels not downloaded yet — tap ↓ per slot or Pull From Vape)${extraNote ? ' ' + extraNote : ''}.`;
  setGalSlotStatus(msg, 'info');
  log(msg);
}

async function checkGrazTocFromVape() {
  const btn = document.getElementById('btnCheckToc');
  btn.disabled = true;
  setProgress(5);
  let loaderActive = false;

  try {
    const t0 = Date.now();
    const j = await spiInit();
    loaderActive = true;
    const b = document.getElementById('espBadge');
    b.textContent = `SPI ${j.jedec}`;
    b.style.background = '#166534';
    log(`Checking GRAZ TOC @ 0x3FE000 (JEDEC=${j.jedec}, loader=${j.spi_loader || 'legacy'})...`);

    const tocSec = await spiDumpRange(GALLERY_TOC_ADDR, SECTOR_SIZE);
    await spiFinish();
    loaderActive = false;
    setProgress(100);

    const elapsedSec = Math.max(0.05, (Date.now() - t0) / 1000);
    const graz = parseGrazTocSector(tocSec);
    if (!graz) {
      const msg = `No valid GRAZ TOC found at 0x3FE000 (${elapsedSec.toFixed(1)}s) — local playlist untouched.`;
      setGalSlotStatus(msg, 'warn');
      log(msg);
      return;
    }
    loadGrazMetadataOnly(graz, elapsedSec);
  } catch (e) {
    const msg = `Check TOC error: ${e.message || e}`;
    setGalSlotStatus(msg, 'err');
    log(msg);
  } finally {
    if (loaderActive) await spiFinish();
    btn.disabled = false;
  }
}

async function detectConnectedVape() {
  const btn = document.getElementById('btnDetect');
  const b   = document.getElementById('espBadge');
  btn.disabled = true;
  let loaderActive = false;

  try {
    const targetDesc = espBase() || location.origin;
    log(`Probing vape via ${targetDesc}/api/spi_init ...`);
    const t0 = Date.now();

    const j = await spiInit();
    loaderActive = true;
    b.textContent = `SPI ${j.jedec}`;
    b.style.background = '#166534';
    log(`Target connected! JEDEC=${j.jedec} (${(j.size_bytes / 1048576).toFixed(1)} MB, loader=${j.spi_loader || 'legacy'}). Checking GRAZ TOC @ 0x3FE000...`);

    const tocSec = await spiDumpRange(GALLERY_TOC_ADDR, SECTOR_SIZE);
    const graz = parseGrazTocSector(tocSec);
    if (graz) {
      const elapsedSec = Math.max(0.05, (Date.now() - t0) / 1000);
      loadGrazMetadataOnly(graz, elapsedSec, `[JEDEC=${j.jedec}]`);
      return;
    }

    workingIsGraz = false;
    const sec0 = await spiDumpRange(0, SECTOR_SIZE);
    const hdr = String.fromCharCode(...sec0.subarray(0, 8));
    let sec380k = new Uint8Array(SECTOR_SIZE);
    if (hdr !== 'XD0011V5' && hdr !== 'XD0011V9') {
      sec380k = await spiDumpRange(0x380000, SECTOR_SIZE);
    }

    const det = detectLayoutFromSectors(sec0, sec380k);
    applyLayout(det.key, `JEDEC=${j.jedec}, header=${det.magic}`);
  } catch (e) {
    const msg = e.message || String(e);
    const isNetErr = /Failed to fetch|NetworkError|Load failed/i.test(msg);
    b.textContent = isNetErr ? 'Bridge Offline' : 'Probe Error';
    b.style.background = '#991b1b';
    log(`Detect failed (${apiUrl('/api/spi_init')}): ${msg}`);
  } finally {
    if (loaderActive) await spiFinish();
    btn.disabled = false;
  }
}

async function flashWorkingBin(dirtyOnly) {
  if (!workingFlash) return;
  const preserveSettings = document.getElementById('chkPreserveSettings').checked;
  const b1 = document.getElementById('btnFlashDirty');
  const b2 = document.getElementById('btnFlashFull');
  b1.disabled = b2.disabled = true;
  setProgress(1);

  let wakeLock = null;
  let loaderActive = false;
  let writtenSectors = 0;
  let lastOkAddr = 0;

  try {
    if ('wakeLock' in navigator) {
      try {
        wakeLock = await navigator.wakeLock.request('screen');
        log('Screen Wake Lock active.');
      } catch (_) {}
    }

    let sectors = [];
    if (dirtyOnly) {
      sectors = Array.from(dirtySectors).sort((a, b) => a - b);
    } else {
      const limit = preserveSettings ? SETTINGS_SECTOR_ADDR : FLASH_SIZE;
      for (let addr = 0; addr < limit; addr += SECTOR_SIZE) {
        if (!isSectorErasedFF(workingFlash, addr)) sectors.push(addr);
      }
    }
    if (sectors.length === 0) throw new Error('No sectors to write.');

    const j = await spiInit();
    loaderActive = true;
    log(`Flashing ${sectors.length} sector(s) (${dirtyOnly ? 'Edited Only' : 'Full Image'}) to JEDEC=${j.jedec}...`);
    const t0 = Date.now();

    // Pre-erase full 64 KB blocks with 0xD8 during Full Flash (strictly skipping 0x3F0000 when preserving 0x3FF000)
    const erased64k = new Set();
    if (!dirtyOnly && j.loader_v2) {
      const max64kEnd = preserveSettings ? 0x3F0000 : FLASH_SIZE;
      const neededBlocks = new Set();
      for (const sAddr of sectors) {
        const blk = sAddr & ~0xFFFF;
        if (blk + 0x10000 <= max64kEnd) neededBlocks.add(blk);
      }
      if (neededBlocks.size > 0) {
        log(`Fast 64 KB Block Erase (0xD8) on ${neededBlocks.size} block(s)...`);
        for (const blk of Array.from(neededBlocks).sort((a, b) => a - b)) {
          if (await spiErase64k(blk, preserveSettings)) erased64k.add(blk);
        }
      }
    }

    let i = 0;
    let batchesDone = 0;
    while (i < sectors.length) {
      const runStart = sectors[i];
      const runBlk = runStart & ~0xFFFF;
      let runCount = 1;

      while (
        runCount < 4 &&
        (i + runCount) < sectors.length &&
        sectors[i + runCount] === runStart + (runCount * SECTOR_SIZE) &&
        ((sectors[i + runCount] & ~0xFFFF) === runBlk)
      ) {
        runCount++;
      }

      const runLen = runCount * SECTOR_SIZE;
      await spiWriteBatch(runStart, workingFlash.subarray(runStart, runStart + runLen), erased64k.has(runBlk));

      i += runCount;
      writtenSectors = i;
      lastOkAddr = runStart + runLen;
      batchesDone++;

      const pct = Math.round((writtenSectors / sectors.length) * 100);
      setProgress(pct);
      if ((batchesDone & 7) === 0 || writtenSectors === sectors.length) {
        const elapsed = Math.max(0.1, (Date.now() - t0) / 1000);
        const kbps = (writtenSectors * 4) / elapsed;
        log(`Wrote ${writtenSectors}/${sectors.length} sectors (${pct}%, ${kbps.toFixed(1)} KB/s)`);
      }
    }

    await spiFinish();
    loaderActive = false;
    log(`FLASH COMPLETE! Wrote ${sectors.length} sectors in ${((Date.now() - t0) / 1000).toFixed(1)}s and rebooted vape.`);
  } catch (e) {
    log(`Flash error: ${e.message || e}`);
    if (writtenSectors > 0) {
      log(`Progress saved up to 0x${lastOkAddr.toString(16)} (${writtenSectors} sectors).`);
    }
  } finally {
    if (loaderActive) await spiFinish();
    if (wakeLock) {
      try { await wakeLock.release(); } catch (_) {}
    }
    updateWorkingUI();
  }
}

async function pullWorkingBinFromVape(forceFull = false) {
  const btn = document.getElementById('btnPullWork');
  const btnFull = document.getElementById('btnPullFull');
  btn.disabled = btnFull.disabled = true;
  setProgress(1);
  let wakeLock = null;
  let loaderActive = false;

  try {
    if ('wakeLock' in navigator) {
      try { wakeLock = await navigator.wakeLock.request('screen'); } catch (_) {}
    }
    const j = await spiInit();
    loaderActive = true;
    const t0 = Date.now();
    let lastLogMs = t0;
    let buf = null;
    let pulledBytes = 0;

    const onProg = (got, total) => {
      const pct = Math.max(2, Math.round((got / Math.max(1, total)) * 100));
      setProgress(pct);
      const now = Date.now();
      if (now - lastLogMs >= 2000 || got === total) {
        lastLogMs = now;
        const sec = Math.max(0.05, (now - t0) / 1000);
        const kbps = (got / 1024) / sec;
        log(`Streaming ${(got / 1024).toFixed(0)}/${(total / 1024).toFixed(0)} KB (${pct}%, ${kbps.toFixed(1)} KB/s)...`);
      }
    };

    if (!forceFull) {
      log(`Checking 0x3FE000 GRAZ TOC (JEDEC=${j.jedec}, loader=${j.spi_loader || 'legacy'})...`);
      const tocSec = await spiDumpRange(GALLERY_TOC_ADDR, SECTOR_SIZE);
      const graz = parseGrazTocSector(tocSec);
      if (graz && graz.maxEndAligned4k > 0) {
        log(`GRAZ TOC detected (${graz.entryCount} slots, ${Math.round(graz.totalBytes / 1024)} KB used) — fast-pulling used region (${Math.round(graz.maxEndAligned4k / 1024)} KB) only...`);
        const usedData = await spiDumpRange(0, graz.maxEndAligned4k, onProg);
        buf = new Uint8Array(FLASH_SIZE);
        buf.fill(0xFF);
        buf.set(usedData, 0);
        buf.set(tocSec, GALLERY_TOC_ADDR);
        pulledBytes = usedData.length + tocSec.length;
      }
    }

    if (!buf) {
      log(`Streaming full 4 MB SPI Flash (JEDEC=${j.jedec}, loader=${j.spi_loader || 'legacy'})...`);
      buf = await spiDumpRange(0, FLASH_SIZE, onProg);
      pulledBytes = buf.length;
    }

    await spiFinish();
    loaderActive = false;

    const elapsedSec = Math.max(0.05, (Date.now() - t0) / 1000);
    const kbps = (pulledBytes / 1024) / elapsedSec;

    workingFlash = buf;
    workingName  = `raz_spiflash_${j.jedec.replace(/^0x/i,'')}`;
    dirtySectors.clear();
    editedSlotIds.clear();
    setProgress(100);

    const graz = parseGrazToc(workingFlash);
    if (graz) {
      loadGrazIntoGallery(graz, workingFlash, `pulled in ${elapsedSec.toFixed(1)}s, ${kbps.toFixed(1)} KB/s`);
      updateWorkingUI();
      return;
    }

    workingIsGraz = false;
    const det = detectLayoutFromSectors(
      workingFlash.subarray(0, 4096),
      workingFlash.subarray(0x380000, 0x381000)
    );
    applyLayout(det.key, `pulled in ${elapsedSec.toFixed(1)}s, ${kbps.toFixed(1)} KB/s, header=${det.magic}`);
    updateWorkingUI();
    previewExistingSlot();
  } catch (e) {
    log(`Pull error: ${e.message || e}`);
  } finally {
    if (loaderActive) await spiFinish();
    if (wakeLock) {
      try { await wakeLock.release(); } catch (_) {}
    }
    btn.disabled = btnFull.disabled = false;
  }
}

async function applySlotToWorkingBin() {
  if (!workingFlash) {
    alert('Load a base 4 MB .bin (or Pull From Vape) first, or use "Flash Slot Direct (RMW)".');
    return;
  }
  const slot = getSelectedSlot();
  const btn  = document.getElementById('btnApplyWork');
  btn.disabled = true;
  setProgress(5);
  try {
    sizePreviewCanvas(slot.w, slot.h);
    log(`Encoding ${slot.frames}f for ${slot.name} (${slot.w}×${slot.h})...`);
    const payload = await encodeCurrentAsset(slot.frames);
    if (slot.addr + payload.length > workingFlash.length) throw new Error('Slot exceeds 4 MB flash.');

    workingFlash.set(payload, slot.addr);
    const firstSec = slot.addr & ~0xFFF;
    const lastSec  = (slot.addr + payload.length - 1) & ~0xFFF;
    for (let sec = firstSec; sec <= lastSec; sec += SECTOR_SIZE) dirtySectors.add(sec);
    editedSlotIds.add(slot.id);

    setProgress(100);
    updateWorkingUI();
    populateSlotDropdown(slot.id);
    log(`Applied ${slot.name} (${payload.length} B @ 0x${slot.addr.toString(16)}) to Working .bin.`);
  } catch (e) {
    log(`Apply error: ${e.message || e}`);
  } finally {
    btn.disabled = false;
  }
}

async function spiWriteRangeRMW(startAddr, payload, progBase, progSpan) {
  const endAddr      = startAddr + payload.length;
  const firstSector  = startAddr & ~0xFFF;
  const lastSector   = (endAddr - 1) & ~0xFFF;
  const totalSectors = ((lastSector - firstSector) / SECTOR_SIZE) + 1;

  let done = 0;
  for (let sec = firstSector; sec <= lastSector; sec += SECTOR_SIZE) {
    const sliceStart = Math.max(sec, startAddr);
    const sliceEnd   = Math.min(sec + SECTOR_SIZE, endAddr);
    const len        = sliceEnd - sliceStart;
    let sectorBuf    = (len < SECTOR_SIZE) ? await spiReadSector(sec) : new Uint8Array(SECTOR_SIZE);

    sectorBuf.set(payload.subarray(sliceStart - startAddr, sliceStart - startAddr + len), sliceStart - sec);
    await spiWriteSector(sec, sectorBuf);

    done++;
    setProgress(progBase + Math.round((done / totalSectors) * progSpan));
  }
}

async function flashStockSlotDirect() {
  const slot = getSelectedSlot();
  const btn  = document.getElementById('btnFlashStock');
  btn.disabled = true;
  setProgress(2);
  let loaderActive = false;

  try {
    sizePreviewCanvas(slot.w, slot.h);
    log(`Encoding ${slot.frames}f for ${slot.name} (${LAYOUTS[activeLayout].label})...`);
    const payload = await encodeCurrentAsset(slot.frames);
    const j = await spiInit();
    loaderActive = true;
    log(`SPI Loader OK (${j.jedec}). Writing ${payload.length} B @ 0x${slot.addr.toString(16)}...`);
    await spiWriteRangeRMW(slot.addr, payload, 35, 63);
    await spiFinish();
    loaderActive = false;
    setProgress(100);
    log(`SUCCESS! Patched ${slot.name} directly on vape and rebooted.`);
  } catch (e) {
    log(`Direct Flash Error: ${e.message || e}`);
  } finally {
    if (loaderActive) await spiFinish();
    btn.disabled = false;
  }
}

async function exportCurrentSlotBin() {
  try {
    const d = getTargetDims();
    const payload = await encodeCurrentAsset(d.frames);
    const fname = `${mediaName}_${d.w}x${d.h}_${d.frames}f_rgb565be.bin`;
    triggerDownload(payload, fname);
    log(`Exported raw slot asset: ${fname} (${payload.length} B)`);
  } catch (e) {
    log(`Export Error: ${e.message}`);
  }
}

/* --- Custom Gallery TOC Builder & Video Preview --- */

async function previewGalleryVideo() {
  if (appMode !== 'gallery' || mediaType !== 'video' || srcVid.readyState < 2) {
    log('Load a video in Custom Gallery mode first.');
    return;
  }
  const calc = getGalleryVideoCalc();
  if (calc.exceedsToc) {
    log(`Preview blocked: ${calc.frameCount} frames (${Math.round(calc.totalBytes / 1024)} KB) exceeds free flash (${Math.round(calc.freeBytes / 1024)} KB; max ${calc.maxFitFrames} frames). Reduce duration or Target FPS.`);
    return;
  }

  const btnPrev = document.getElementById('btnPreviewVideo');
  const btnAdd  = document.getElementById('btnAddGallery');
  btnPrev.disabled = btnAdd.disabled = true;
  stopVideoPreviewPlayback();
  setProgress(2);

  try {
    sizePreviewCanvas(128, 160);
    const paramKey = getGalleryVideoParamKey();
    log(`Processing ${calc.frameCount} RGB565 preview frame(s) (${calc.delayMs} ms/frame, ${formatFps(calc.targetFps)} fps)...`);
    const bytes = await encodeCurrentAsset(calc.frameCount, 100);

    videoPreviewCache = {
      bytes,
      frameCount: calc.frameCount,
      delayMs: calc.delayMs,
      w: 128,
      h: 160,
      paramKey,
      mediaName
    };
    vidPreviewIdx = 0;

    vidAnimCanvas.width = 128;
    vidAnimCanvas.height = 160;
    const scrub = document.getElementById('vidScrub');
    scrub.max = String(Math.max(0, calc.frameCount - 1));
    scrub.value = '0';

    const st = document.getElementById('vidPreviewState');
    st.textContent = 'Cached — instant add';
    st.style.background = '#166534';
    document.getElementById('vidPreviewCard').classList.remove('hidden');

    startVideoPreviewPlayback();
    setProgress(100);
    log(`Preview ready: ${calc.frameCount}f @ ${calc.delayMs}ms (${Math.round(bytes.length / 1024)} KB). Click "+ Add to Gallery" for instant insert.`);
  } catch (e) {
    log(`Preview Error: ${e.message || e}`);
  } finally {
    btnPrev.disabled = !(appMode === 'gallery' && mediaType === 'video');
    btnAdd.disabled = false;
  }
}

async function addToGallery() {
  const btn = document.getElementById('btnAddGallery');
  const btnPrev = document.getElementById('btnPreviewVideo');
  btn.disabled = true;
  if (btnPrev) btnPrev.disabled = true;
  setProgress(5);
  try {
    sizePreviewCanvas(128, 160);
    let frames = 1;
    let delayMs = 0;
    let bytes = null;
    let usedCache = false;

    if (mediaType === 'video') {
      const calc = getGalleryVideoCalc();
      if (calc.exceedsToc) {
        throw new Error(`Exceeds 0x3FE000 TOC capacity (${calc.frameCount}f = ${Math.round(calc.totalBytes / 1024)} KB > ${Math.round(calc.freeBytes / 1024)} KB free; max ${calc.maxFitFrames}f).`);
      }
      const paramKey = getGalleryVideoParamKey();
      if (videoPreviewCache && videoPreviewCache.paramKey === paramKey) {
        bytes = videoPreviewCache.bytes;
        frames = videoPreviewCache.frameCount;
        delayMs = videoPreviewCache.delayMs;
        usedCache = true;
      } else {
        frames = calc.frameCount;
        delayMs = frames > 1 ? calc.delayMs : 0;
        bytes = await encodeCurrentAsset(frames, 100);
        videoPreviewCache = {
          bytes,
          frameCount: frames,
          delayMs: calc.delayMs,
          w: 128,
          h: 160,
          paramKey,
          mediaName
        };
      }
    } else {
      bytes = await encodeCurrentAsset(1, 100);
      const used = getGalleryUsedBytes();
      if (used + bytes.length > GALLERY_TOC_ADDR) {
        throw new Error('Exceeds 4 MB SPI Flash capacity! Reduce frames or remove an item.');
      }
    }

    const nextAddr = getGalleryUsedBytes();
    galleryItems.push({
      name: mediaName, flash_addr: nextAddr, x: 0, y: 0, w: 128, h: 160, frames, delayMs: frames > 1 ? delayMs : 0,
      stride: 128 * 160 * 2, byteLen: bytes.length, remoteOnly: false, bytes
    });
    renderGalleryList();
    updateVideoMetaAndCalcUI();
    setProgress(100);
    log(`Added "${mediaName}" (${frames}f${frames > 1 ? ' @ ' + delayMs + 'ms' : ''}, ${(bytes.length / 1024).toFixed(0)} KB) to Gallery${usedCache ? ' (cached — instant)' : ''}.`);
  } catch (e) {
    log(`Add Error: ${e.message}`);
  } finally {
    btn.disabled = false;
    if (btnPrev) btnPrev.disabled = !(appMode === 'gallery' && mediaType === 'video');
  }
}

function removeGalleryItem(idx) {
  stopSlotAnimPreview();
  galleryItems.splice(idx, 1);
  setGalSlotStatus('');
  renderGalleryList();
  updateVideoMetaAndCalcUI();
}
function clearGallery() {
  stopSlotAnimPreview();
  galleryItems = [];
  setGalSlotStatus('');
  renderGalleryList();
  updateVideoMetaAndCalcUI();
}

window.addEventListener('beforeunload', () => {
  stopVideoPreviewPlayback();
  stopSlotAnimPreview();
  if (currentMediaUrl) {
    try { URL.revokeObjectURL(currentMediaUrl); } catch (_) {}
    currentMediaUrl = null;
  }
});

function previewGalleryItem(idx) {
  const it = galleryItems[idx];
  if (!it || !it.bytes || it.bytes.length < it.w * it.h * 2) return;
  stopSlotAnimPreview();
  sizePreviewCanvas(it.w, it.h);
  const stride = (it.stride && it.stride >= it.w * it.h * 2) ? it.stride : (it.w * it.h * 2);
  drawRgb565ToCtx(ctx, it.bytes, 0, it.w, it.h);
  const fpsNote = (it.frames > 1 && it.delayMs > 0) ? ` @ ${it.delayMs}ms (${formatFps(1000 / it.delayMs)} fps)` : '';
  const infoEl = document.getElementById('previewInfo');
  infoEl.textContent =
    `GRAZ #${idx + 1}: ${it.name} (${it.w}×${it.h} @(${it.x || 0},${it.y || 0}) • ${it.frames}f${fpsNote})`;
  if (it.frames > 1) {
    let f = 0;
    const delay = Math.max(15, it.delayMs || 50);
    slotAnimTimer = setInterval(() => {
      if (appMode !== 'gallery' || !it.bytes) {
        stopSlotAnimPreview();
        return;
      }
      f = (f + 1) % it.frames;
      drawRgb565ToCtx(ctx, it.bytes, f * stride, it.w, it.h);
      infoEl.textContent =
        `GRAZ #${idx + 1}: ${it.name} (${it.w}×${it.h} • f${f + 1}/${it.frames}${fpsNote})`;
    }, delay);
  }
}

async function downloadGallerySlot(idx) {
  const it = galleryItems[idx];
  if (!it) return;
  const resolved = getGrazResolvedItems(galleryItems);
  const r = resolved[idx];
  if (!r || r.byteLen <= 0 || r.addr + r.byteLen > GALLERY_TOC_ADDR) {
    const msg = `Slot #${idx + 1} download blocked: invalid bounds (0x${(r ? r.addr : 0).toString(16)}, ${r ? r.byteLen : 0} B).`;
    setGalSlotStatus(msg, 'err');
    log(msg);
    return;
  }

  let loaderActive = false;
  setProgress(2);
  try {
    const hexAddr = r.addr.toString(16).toUpperCase().padStart(6, '0');
    log(`Downloading Slot #${idx + 1} "${it.name}" (0x${hexAddr}, ${(r.byteLen / 1024).toFixed(1)} KB)...`);
    const j = await spiInit();
    loaderActive = true;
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
    loaderActive = false;

    const elapsedSec = Math.max(0.05, (Date.now() - t0) / 1000);
    const kbps = (r.byteLen / 1024) / elapsedSec;

    it.flash_addr = r.addr;
    it.byteLen = data.length;
    it.bytes = data;
    it.remoteOnly = false;
    if (workingFlash && r.addr + data.length <= FLASH_SIZE) {
      workingFlash.set(data, r.addr);
    }

    setProgress(100);
    renderGalleryList();
    previewGalleryItem(idx);
    const doneMsg = `Downloaded Slot #${idx + 1} (0x${hexAddr}, ${(data.length / 1024).toFixed(1)} KB) in ${elapsedSec.toFixed(1)}s (${kbps.toFixed(1)} KB/s).`;
    setGalSlotStatus(doneMsg, 'info');
    log(doneMsg);
  } catch (e) {
    const msg = `Slot #${idx + 1} download error: ${e.message || e}`;
    setGalSlotStatus(msg, 'err');
    log(msg);
  } finally {
    if (loaderActive) await spiFinish();
  }
}

async function uploadGallerySlot(idx) {
  const it = galleryItems[idx];
  if (!it) return;
  const hasMedia = (mediaType === 'image' && srcImg) || (mediaType === 'video' && srcVid.readyState >= 2);
  if (!hasMedia) {
    const msg = `Slot #${idx + 1} upload blocked: load an image or video in Section 2 first.`;
    setGalSlotStatus(msg, 'err');
    log(msg);
    return;
  }

  let loaderActive = false;
  let wakeLock = null;
  setProgress(2);

  try {
    sizePreviewCanvas(128, 160);
    let frames = 1;
    let delayMs = 0;
    let bytes = null;
    let usedCache = false;

    if (mediaType === 'video') {
      const calc = getGalleryVideoCalc();
      const capCheckPre = validateGrazSlotReplacement(galleryItems, idx, calc.frameCount * 128 * 160 * 2);
      if (!capCheckPre.ok) {
        setGalSlotStatus(capCheckPre.error, 'err');
        log(capCheckPre.error);
        setProgress(0);
        return;
      }
      const paramKey = getGalleryVideoParamKey();
      if (videoPreviewCache && videoPreviewCache.paramKey === paramKey) {
        bytes = videoPreviewCache.bytes;
        frames = videoPreviewCache.frameCount;
        delayMs = videoPreviewCache.delayMs;
        usedCache = true;
      } else {
        frames = calc.frameCount;
        delayMs = frames > 1 ? calc.delayMs : 0;
        log(`Encoding ${frames}f @ ${delayMs}ms for Slot #${idx + 1}...`);
        bytes = await encodeCurrentAsset(frames, 25);
        videoPreviewCache = {
          bytes,
          frameCount: frames,
          delayMs: calc.delayMs,
          w: 128,
          h: 160,
          paramKey,
          mediaName
        };
      }
    } else {
      bytes = await encodeCurrentAsset(1, 20);
    }

    // Strict slot capacity check BEFORE touching SPI Flash
    const replacement = {
      name: mediaName || it.name,
      x: 0,
      y: 0,
      w: 128,
      h: 160,
      frames,
      delayMs: frames > 1 ? delayMs : 0,
      stride: 128 * 160 * 2,
      bytes
    };
    const planRes = applyGrazSlotInPlace(galleryItems, idx, replacement);
    if (!planRes.ok) {
      setGalSlotStatus(planRes.error, 'err');
      log(planRes.error);
      setProgress(0);
      return;
    }

    if ('wakeLock' in navigator) {
      try { wakeLock = await navigator.wakeLock.request('screen'); } catch (_) {}
    }

    const rmwPlan = planUnalignedSectorRMW(planRes.slotAddr, bytes.length, GALLERY_TOC_ADDR);
    const hexAddr = planRes.slotAddr.toString(16).toUpperCase().padStart(6, '0');
    log(`Uploading Slot #${idx + 1} "${replacement.name}" (${(bytes.length / 1024).toFixed(1)} KB${usedCache ? ', cached' : ''}) in-place @ 0x${hexAddr} (${rmwPlan.sectorCount} sector(s))...`);

    const j = await spiInit();
    loaderActive = true;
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

    // Stream-write affected 4 KB sectors in 16 KB batches
    const batchMax = 4 * SECTOR_SIZE;
    let written = 0;
    let lastLogMs = t0;
    while (written < totalWriteBytes) {
      const chunkLen = Math.min(batchMax, totalWriteBytes - written);
      await spiWriteBatch(rmwPlan.sectorStart + written, writeBuf.subarray(written, written + chunkLen), false);
      written += chunkLen;
      const pct = 25 + Math.round((written / Math.max(1, totalWriteBytes)) * 68);
      setProgress(pct);
      const now = Date.now();
      if (now - lastLogMs >= 1500 || written === totalWriteBytes) {
        lastLogMs = now;
        const sec = Math.max(0.05, (now - t0) / 1000);
        log(`Slot #${idx + 1} wrote ${(written / 1024).toFixed(0)}/${(totalWriteBytes / 1024).toFixed(0)} KB (${pct}%, ${((written / 1024) / sec).toFixed(1)} KB/s)...`);
      }
    }

    log(`Updating GRAZ TOC @ 0x3FE000 (anchored addresses; 0x3FF000 untouched)...`);
    await spiWriteSector(GALLERY_TOC_ADDR, planRes.tocSector);
    await spiFinish();
    loaderActive = false;

    const elapsedSec = Math.max(0.05, (Date.now() - t0) / 1000);
    const kbps = ((totalWriteBytes + SECTOR_SIZE) / 1024) / elapsedSec;

    galleryItems = planRes.updatedItems;
    if (workingFlash && rmwPlan.sectorEnd <= FLASH_SIZE) {
      workingFlash.set(writeBuf, rmwPlan.sectorStart);
      workingFlash.set(planRes.tocSector, GALLERY_TOC_ADDR);
    }

    setProgress(100);
    renderGalleryList();
    updateVideoMetaAndCalcUI();
    previewGalleryItem(idx);
    const okMsg = `Uploaded Slot #${idx + 1} "${replacement.name}" @ 0x${hexAddr} (${(bytes.length / 1024).toFixed(1)} KB, ${frames}f) in ${elapsedSec.toFixed(1)}s (${kbps.toFixed(1)} KB/s) — TOC updated & rebooted.`;
    setGalSlotStatus(okMsg, 'info');
    log(okMsg);
  } catch (e) {
    const msg = `Slot #${idx + 1} upload error: ${e.message || e}`;
    setGalSlotStatus(msg, 'err');
    log(msg);
  } finally {
    if (loaderActive) await spiFinish();
    if (wakeLock) {
      try { await wakeLock.release(); } catch (_) {}
    }
  }
}

function renderGalleryTocSummary(tocInfo) {
  const el = document.getElementById('galTocMap');
  if (!tocInfo || !tocInfo.entries || tocInfo.entries.length === 0) {
    el.classList.add('hidden');
    el.textContent = '';
    return;
  }
  const lines = [`GRAZ TOC v${tocInfo.version} @ 0x3FE000 (${tocInfo.entryCount} slots, ${Math.round(tocInfo.totalBytes / 1024)} KB used, ${Math.max(0, Math.round((GALLERY_TOC_ADDR - tocInfo.maxEnd) / 1024))} KB free):`];
  tocInfo.entries.forEach(e => {
    const a0 = '0x' + e.flash_addr.toString(16).toUpperCase().padStart(6, '0');
    const a1 = '0x' + (e.flash_addr + e.byteLen).toString(16).toUpperCase().padStart(6, '0');
    const timing = (e.frames > 1) ? ` ${e.frames}f @ ${e.delayMs}ms (${formatFps(e.fps)} fps)` : ' 1f still';
    const remTag = e.remoteOnly ? ' [REMOTE]' : '';
    lines.push(`  #${e.index + 1} ${a0}..${a1}  ${e.w}×${e.h}@(${e.x},${e.y})${timing}  (${Math.round(e.byteLen / 1024)} KB)${remTag}`);
  });
  el.textContent = lines.join('\n');
  el.classList.remove('hidden');
}

function renderGalleryList(tocInfo = null) {
  const list = document.getElementById('galList');
  list.innerHTML = '';
  const resolved = getGrazResolvedItems(galleryItems);
  let totalFrames = 0;
  let totalUsedBytes = 0;
  let maxEnd = 0;
  const mapEntries = [];

  galleryItems.forEach((it, idx) => {
    const r = resolved[idx];
    const isRemote = !!(it.remoteOnly || !it.bytes || it.bytes.length < r.w * r.h * 2);
    const fpsStr = (r.frames > 1 && r.delayMs > 0) ? ` (${formatFps(1000 / r.delayMs)} fps)` : '';
    const div = document.createElement('div');
    div.className = 'item';

    const left = document.createElement('div');
    left.className = 'item-left';
    left.onclick = () => {
      if (isRemote) downloadGallerySlot(idx);
      else previewGalleryItem(idx);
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
      <div class="item-meta">0x${r.addr.toString(16).toUpperCase().padStart(6,'0')} • ${r.w}×${r.h}${posStr} • ${r.frames}f${r.frames > 1 ? ' @ ' + r.delayMs + 'ms' + fpsStr : ''} • ${Math.round(r.byteLen / 1024)} KB</div>
    `;
    left.appendChild(info);

    const actions = document.createElement('div');
    actions.className = 'item-actions';

    const dlBtn = document.createElement('button');
    dlBtn.className = 'sec';
    dlBtn.textContent = '↓';
    dlBtn.title = `Download Slot #${idx + 1} from vape`;
    dlBtn.onclick = () => downloadGallerySlot(idx);

    const ulBtn = document.createElement('button');
    ulBtn.className = 'teal';
    ulBtn.textContent = '↑';
    ulBtn.title = `Upload Section 2 media into Slot #${idx + 1} in-place`;
    ulBtn.onclick = () => uploadGallerySlot(idx);

    const rmBtn = document.createElement('button');
    rmBtn.className = 'err';
    rmBtn.textContent = '✕';
    rmBtn.title = `Remove Slot #${idx + 1}`;
    rmBtn.onclick = () => removeGalleryItem(idx);

    actions.appendChild(dlBtn);
    actions.appendChild(ulBtn);
    actions.appendChild(rmBtn);

    div.appendChild(left);
    div.appendChild(actions);
    list.appendChild(div);

    mapEntries.push({
      index: idx,
      flash_addr: r.addr,
      x: r.x, y: r.y, w: r.w, h: r.h,
      frames: r.frames,
      delayMs: r.delayMs,
      byteLen: r.byteLen,
      remoteOnly: isRemote,
      fps: (r.frames > 1 && r.delayMs > 0) ? (1000 / r.delayMs) : 0
    });
    totalUsedBytes += r.byteLen;
    if (r.addr + r.byteLen > maxEnd) maxEnd = r.addr + r.byteLen;
    totalFrames += r.frames;
  });

  const freeKb = Math.max(0, Math.round((GALLERY_TOC_ADDR - maxEnd) / 1024));
  document.getElementById('galUsage').textContent =
    `${totalFrames} / 102 full-screen frames used (${(totalUsedBytes / 1024).toFixed(0)} KB / ${(GALLERY_TOC_ADDR / 1024).toFixed(0)} KB • ${freeKb} KB free)`;

  if (mapEntries.length > 0) {
    renderGalleryTocSummary({
      version: (tocInfo && tocInfo.version) ? tocInfo.version : GALLERY_VERSION,
      entryCount: mapEntries.length,
      entries: mapEntries,
      totalBytes: totalUsedBytes,
      maxEnd
    });
  } else {
    renderGalleryTocSummary(null);
  }
}

function buildGalleryTocSector() {
  return packGrazTocSector(galleryItems);
}

function saveGalleryAs4MBBin() {
  if (galleryItems.length === 0) { alert('Add at least one photo or video first.'); return; }
  const missing = hasRemoteOnlyGallerySlots(galleryItems);
  if (missing.length > 0) {
    const msg = `Save blocked: Slot(s) #${missing.join(', #')} are remote-only (not downloaded yet). Tap ↓ on each remote slot or click "Pull From Vape" before exporting a full 4 MB image.`;
    setGalSlotStatus(msg, 'err');
    log(msg);
    return;
  }
  const img = new Uint8Array(FLASH_SIZE);
  img.fill(0xFF);
  dirtySectors.clear();
  editedSlotIds.clear();

  const resolved = getGrazResolvedItems(galleryItems);
  galleryItems.forEach((it, idx) => {
    const addr = resolved[idx].addr;
    img.set(it.bytes, addr);
    for (let s = addr & ~0xFFF; s < addr + it.bytes.length; s += SECTOR_SIZE) dirtySectors.add(s);
  });
  img.set(buildGalleryTocSector(), GALLERY_TOC_ADDR);
  dirtySectors.add(GALLERY_TOC_ADDR);
  editedSlotIds.add('gallery_toc');

  workingFlash = img;
  workingName  = `raz_gallery_${galleryItems.length}items`;
  workingIsGraz = true;
  updateWorkingUI();

  const fname = `${workingName}_4096KB.bin`;
  triggerDownload(img, fname);
  log(`Saved 4 MB Gallery image (${fname}) and loaded into Working .bin.`);
}

async function flashGalleryAll() {
  if (galleryItems.length === 0) { alert('Add at least one photo or video first.'); return; }
  const missing = hasRemoteOnlyGallerySlots(galleryItems);
  if (missing.length > 0) {
    const msg = `Full flash blocked: Slot(s) #${missing.join(', #')} are remote-only (pixels not downloaded yet). Download the remaining slot(s) via ↓ (or click "Pull From Vape") before flashing the full gallery — or use a slot's ↑ Upload button to patch just that slot.`;
    setGalSlotStatus(msg, 'err');
    log(msg);
    return;
  }
  const btn = document.getElementById('btnFlashGallery');
  btn.disabled = true;
  setProgress(2);
  let wakeLock = null;
  let loaderActive = false;

  try {
    if ('wakeLock' in navigator) {
      try { wakeLock = await navigator.wakeLock.request('screen'); } catch (_) {}
    }
    const j = await spiInit();
    loaderActive = true;
    const resolved = getGrazResolvedItems(galleryItems);
    const totalBytes = resolved.reduce((s, r) => s + r.byteLen, 0);
    const maxEnd = resolved.reduce((m, r) => Math.max(m, r.addr + r.byteLen), 0);

    // Pre-erase full 64 KB blocks covered by the Gallery payload (strictly never 0x3F0000!)
    if (j.loader_v2 && maxEnd >= 0x10000) {
      const maxBlkEnd = Math.min(0x3F0000, maxEnd & ~0xFFFF);
      for (let blk = 0; blk < maxBlkEnd; blk += 0x10000) {
        await spiErase64k(blk, true);
      }
    }

    let writtenBytes = 0;

    for (let i = 0; i < galleryItems.length; i++) {
      const it = galleryItems[i];
      const flashAddr = resolved[i].addr;
      log(`Flashing #${i + 1} "${it.name}" @ 0x${flashAddr.toString(16)} (${it.bytes.length} B)...`);
      const span = Math.max(1, Math.round((it.bytes.length / Math.max(1, totalBytes)) * 90));
      const base = 5 + Math.round((writtenBytes / Math.max(1, totalBytes)) * 90);
      await spiWriteRangeRMW(flashAddr, it.bytes, base, span);
      writtenBytes += it.bytes.length;
    }

    log(`Writing GRAZ TOC (${galleryItems.length} entries) @ 0x${GALLERY_TOC_ADDR.toString(16)}...`);
    await spiWriteSector(GALLERY_TOC_ADDR, buildGalleryTocSector());
    await spiFinish();
    loaderActive = false;
    setProgress(100);
    log(`GALLERY FLASH COMPLETE! Rebooted MCU — press button 10× fast to view.`);
  } catch (e) {
    log(`GALLERY ERROR: ${e.message || e}`);
  } finally {
    if (loaderActive) await spiFinish();
    if (wakeLock) {
      try { await wakeLock.release(); } catch (_) {}
    }
    btn.disabled = false;
  }
}

applyLayout('v5');
updateWorkingUI();
</script>
</body>
</html>
)studio_eof";
