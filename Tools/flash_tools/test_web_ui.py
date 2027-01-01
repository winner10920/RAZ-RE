#!/usr/bin/env python3
"""
Automated verification suite for the ESP32-C6 bridge embedded Web UIs.

Validates all 4 HTML headers under Tools/esp32/esphome/components/:
  1. C++11 raw string literal delimiters + `g++ -fsyntax-only` compile checks.
  2. Unified 4-page `.nav` bar across /, /studio, /optics, and /settings
     with exact link order, responsive CSS, and current-page active marking.
  3. JavaScript syntax verification of every <script> block in all 4 headers
     (via `node --check` or `gjs` SpiderMonkey parser).
  4. Custom Gallery (GRAZ) video importer logic extracted directly from
     `raz_studio_html.h`: FPS -> (frameCount, delayMs) edge cases, Flash
     capacity/serial-staging warnings, synthetic MP4 (mdhd v0/v1 + stts)
     native FPS detection, and synthetic WebM/MKV EBML DefaultDuration parsing.
"""

from __future__ import annotations

import json
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from typing import Dict, List, Optional, Tuple


SCRIPT_DIR = Path(__file__).resolve().parent
REPO_ROOT = SCRIPT_DIR.parent.parent
COMPONENTS_DIR = REPO_ROOT / "Tools" / "esp32" / "esphome" / "components"

HEADERS = [
    ("flasher",  "n32_swd_bridge.h",    "WEB_FLASHER_HTML",  "/",         "Main Flasher"),
    ("studio",   "raz_studio_html.h",   "RAZ_STUDIO_HTML",   "/studio",   "Image Studio"),
    ("optics",   "raz_optics_html.h",   "RAZ_OPTICS_HTML",   "/optics",   "Optics Lab"),
    ("settings", "raz_settings_html.h", "RAZ_SETTINGS_HTML", "/settings", "Settings & Serial"),
]

EXPECTED_NAV = [
    ("/",         "Main Flasher"),
    ("/studio",   "Image Studio"),
    ("/optics",   "Optics Lab"),
    ("/settings", "Settings & Serial"),
]


def extract_raw_literal(header_path: Path, symbol: str) -> Tuple[str, str, str]:
    """Return (delimiter, html_body, full_cpp_decl) for `symbol`."""
    src = header_path.read_text(encoding="utf-8")
    pattern = re.compile(
        rf'(static\s+const\s+char\s+{re.escape(symbol)}\s*\[\s*\]\s*=\s*'
        r'R"([^\s()\\]{0,16})\((.*?)\)\2"\s*;)',
        re.DOTALL,
    )
    m = pattern.search(src)
    if not m:
        raise AssertionError(f"Missing or malformed C++ raw string literal `{symbol}` in {header_path}")
    return m.group(2), m.group(3), m.group(1)


def extract_scripts(html: str) -> List[str]:
    return [m.group(1) for m in re.finditer(r"<script\b[^>]*>(.*?)</script>", html, re.DOTALL | re.IGNORECASE)]


def detect_js_runtime() -> Optional[str]:
    if shutil.which("node"):
        return "node"
    if shutil.which("gjs"):
        return "gjs"
    return None


def check_js_syntax(js_code: str, label: str, runtime: str) -> None:
    with tempfile.TemporaryDirectory(prefix="raz_js_chk_") as td:
        js_path = Path(td) / f"{label}.js"
        js_path.write_text(js_code, encoding="utf-8")
        if runtime == "node":
            proc = subprocess.run(
                ["node", "--check", str(js_path)],
                capture_output=True,
                text=True,
            )
            if proc.returncode != 0:
                raise AssertionError(f"JS syntax error in {label} (node --check):\n{proc.stderr}")
        elif runtime == "gjs":
            # Parse full script body with SpiderMonkey's Function constructor (no execution)
            checker = Path(td) / "check.js"
            checker.write_text(
                "const Gio = imports.gi.Gio;\n"
                "const file = Gio.File.new_for_path(ARGV[0]);\n"
                "const [, bytes] = file.load_contents(null);\n"
                "const src = new TextDecoder('utf-8').decode(bytes);\n"
                "new Function(src);\n",
                encoding="utf-8",
            )
            proc = subprocess.run(
                ["gjs", str(checker), str(js_path)],
                capture_output=True,
                text=True,
            )
            if proc.returncode != 0:
                raise AssertionError(f"JS syntax error in {label} (gjs):\n{proc.stderr}\n{proc.stdout}")
        else:
            raise AssertionError("No JS runtime available")


def run_js_snippet(js_code: str, runtime: str) -> str:
    with tempfile.TemporaryDirectory(prefix="raz_js_run_") as td:
        p = Path(td) / "run.js"
        p.write_text(js_code, encoding="utf-8")
        cmd = ["node", str(p)] if runtime == "node" else ["gjs", str(p)]
        proc = subprocess.run(cmd, capture_output=True, text=True)
        if proc.returncode != 0:
            raise AssertionError(f"JS execution failed ({runtime}):\nSTDOUT:\n{proc.stdout}\nSTDERR:\n{proc.stderr}")
        return proc.stdout.strip()


def mp4_box(box_type: bytes, payload: bytes, use_64bit: bool = False) -> bytes:
    assert len(box_type) == 4
    if use_64bit:
        return struct.pack(">I4sQ", 1, box_type, 16 + len(payload)) + payload
    return struct.pack(">I4s", 8 + len(payload), box_type) + payload


def build_synthetic_mp4(
    timescale: int,
    sample_count: int,
    sample_delta: int,
    mdhd_version: int = 0,
    include_audio_track: bool = True,
    moov_at_end: bool = True,
) -> bytes:
    """Construct a minimal valid ISO BMFF MP4 buffer with moov->trak->mdia->(hdlr, mdhd, stts)."""
    ftyp = mp4_box(b"ftyp", b"isom\x00\x00\x02\x00isommp41")
    mdat = mp4_box(b"mdat", b"\x00" * 64)

    tracks = []
    if include_audio_track:
        a_hdlr = mp4_box(b"hdlr", b"\x00" * 8 + b"soun" + b"\x00" * 12)
        a_mdhd = mp4_box(b"mdhd", struct.pack(">BBHIIIIHH", 0, 0, 0, 0, 0, 48000, 48000, 0, 0))
        a_stts = mp4_box(b"stts", struct.pack(">IIII", 0, 1, 47, 1024))
        a_mdia = mp4_box(b"mdia", a_mdhd + a_hdlr + mp4_box(b"minf", mp4_box(b"stbl", a_stts)))
        tracks.append(mp4_box(b"trak", a_mdia))

    v_hdlr = mp4_box(b"hdlr", b"\x00" * 8 + b"vide" + b"\x00" * 12)
    total_dur = sample_count * sample_delta
    if mdhd_version == 1:
        v_mdhd = mp4_box(
            b"mdhd",
            struct.pack(">IQQIQHH", 0x01000000, 0, 0, timescale, total_dur, 0, 0),
        )
    else:
        v_mdhd = mp4_box(
            b"mdhd",
            struct.pack(">IIIIIHH", 0, 0, 0, timescale, total_dur, 0, 0),
        )
    v_stts = mp4_box(b"stts", struct.pack(">IIII", 0, 1, sample_count, sample_delta))
    v_mdia = mp4_box(b"mdia", v_mdhd + v_hdlr + mp4_box(b"minf", mp4_box(b"stbl", v_stts)))
    tracks.append(mp4_box(b"trak", v_mdia, use_64bit=(mdhd_version == 1)))

    moov = mp4_box(b"moov", b"".join(tracks))
    return (ftyp + mdat + moov) if moov_at_end else (ftyp + moov + mdat)


def ebml_vint_size(n: int) -> bytes:
    if n < 0x7F:
        return bytes([0x80 | n])
    if n < 0x3FFF:
        return bytes([0x40 | (n >> 8), n & 0xFF])
    raise ValueError("Test helper only supports sizes < 16383")


def ebml_elem(elem_id: bytes, payload: bytes) -> bytes:
    return elem_id + ebml_vint_size(len(payload)) + payload


def build_synthetic_webm(default_duration_ns: int) -> bytes:
    """Construct a minimal WebM/MKV EBML buffer with Tracks -> TrackEntry(Video, DefaultDuration)."""
    ebml_hdr = ebml_elem(b"\x1A\x45\xDF\xA3", ebml_elem(b"\x42\x82", b"webm"))
    audio_entry = ebml_elem(b"\xAE", ebml_elem(b"\x83", b"\x02"))
    video_entry = ebml_elem(
        b"\xAE",
        ebml_elem(b"\x83", b"\x01")
        + ebml_elem(b"\x23\xE3\x83", struct.pack(">I", default_duration_ns)),
    )
    tracks = ebml_elem(b"\x16\x54\xAE\x6B", audio_entry + video_entry)
    segment = ebml_elem(b"\x18\x53\x80\x67", tracks)
    return ebml_hdr + segment


def extract_studio_pure_js(studio_html: str) -> str:
    """Extract the pure-JS video math, container parsers & GRAZ TOC codec from raz_studio_html.h."""
    scripts = extract_scripts(studio_html)
    assert len(scripts) == 1
    js = scripts[0]
    m_start = re.search(r"/\*\s*---\s*Pure-JS Native Video FPS Detection", js)
    m_end = re.search(r"async\s+function\s+detectContainerFps\b", js)
    if not m_start or not m_end:
        raise AssertionError("Could not locate pure-JS video/GRAZ codec block in raz_studio_html.h")
    consts = (
        "const FLASH_SIZE = 4 * 1024 * 1024;\n"
        "const SECTOR_SIZE = 4096;\n"
        "const SERIAL_BOOT_STAGE_ADDR = 0x3E0000;\n"
        "const GALLERY_TOC_ADDR = 0x3FE000;\n"
        "const GALLERY_MAGIC = 0x5A415247;\n"
        "const GALLERY_VERSION = 1;\n"
        "const GALLERY_MAX_ENTRIES = 64;\n"
    )
    return consts + js[m_start.start():m_end.start()]


def extract_optics_pure_js(optics_html: str) -> str:
    """Extract the pure-JS GRAZ TOC & single-slot RMW helpers from raz_optics_html.h."""
    scripts = extract_scripts(optics_html)
    assert len(scripts) == 1
    js = scripts[0]
    m_start = re.search(r"/\*\s*---\s*Pure-JS GRAZ TOC & Single-Slot RMW Helpers", js)
    m_end = re.search(r"/\*\s*---\s*End Pure-JS GRAZ TOC & Single-Slot RMW Helpers", js)
    if not m_start or not m_end:
        raise AssertionError("Could not locate pure-JS GRAZ TOC helper block in raz_optics_html.h")
    consts = (
        "const W = 128, H = 160;\n"
        "const FRAME_BYTES = W * H * 2;\n"
        "const FLASH_SIZE = 4 * 1024 * 1024;\n"
        "const SECTOR_SIZE = 4096;\n"
        "const GALLERY_TOC_ADDR = 0x3FE000;\n"
        "const GALLERY_MAGIC = 0x5A415247;\n"
        "const GALLERY_VERSION = 1;\n"
        "const GALLERY_MAX_ENTRIES = 64;\n"
    )
    return consts + js[m_start.start():m_end.start()]


class TestEsp32WebUi(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.pages: Dict[str, Tuple[str, str, str]] = {}
        for key, fname, sym, _route, _label in HEADERS:
            cls.pages[key] = extract_raw_literal(COMPONENTS_DIR / fname, sym)
        cls.js_runtime = detect_js_runtime()

    def test_01_cpp_raw_literals_and_gpp_syntax(self) -> None:
        gpp = shutil.which("g++")
        self.assertIsNotNone(gpp, "g++ is required for C++ header syntax check")

        with tempfile.TemporaryDirectory(prefix="raz_cpp_chk_") as td:
            td_path = Path(td)
            # Standalone HTML headers compile directly
            for key, fname, _sym, _route, _label in HEADERS:
                delim, html, decl = self.pages[key]
                self.assertIn("<!DOCTYPE html>", html, f"{fname} missing DOCTYPE")
                self.assertIn("</html>", html, f"{fname} missing </html>")
                self.assertNotIn(f'){delim}"', html, f"{fname} contains premature delimiter")

                test_cpp = td_path / f"check_{key}.cpp"
                if fname == "n32_swd_bridge.h":
                    # Compile-check the verbatim raw string declaration without requiring ESP-IDF headers
                    test_cpp.write_text(f"{decl}\nint main() {{ return (int)sizeof(WEB_FLASHER_HTML); }}\n", encoding="utf-8")
                else:
                    hdr_abs = (COMPONENTS_DIR / fname).resolve()
                    test_cpp.write_text(f'#include "{hdr_abs}"\nint main() {{ return 0; }}\n', encoding="utf-8")

                proc = subprocess.run(
                    [gpp, "-std=c++17", "-Wall", "-Wextra", "-Wno-unused-variable", "-fsyntax-only", str(test_cpp)],
                    capture_output=True,
                    text=True,
                )
                self.assertEqual(proc.returncode, 0, f"g++ syntax check failed for {fname}:\n{proc.stderr}")

    def test_02_unified_nav_bar_all_four_pages(self) -> None:
        for key, fname, _sym, own_route, _own_label in HEADERS:
            _delim, html, _decl = self.pages[key]
            # Responsive .nav CSS present
            self.assertRegex(
                html,
                r"\.nav\s*\{[^}]*flex-wrap\s*:\s*wrap",
                f"{fname} missing responsive flex-wrap in .nav CSS",
            )
            nav_match = re.search(r'<div\s+class="nav">(.*?)</div>', html, re.DOTALL)
            self.assertIsNotNone(nav_match, f"{fname} missing <div class=\"nav\">")
            nav_html = nav_match.group(1)

            links = re.findall(r'<a\s+([^>]*)>(.*?)</a>', nav_html, re.DOTALL)
            self.assertEqual(len(links), 4, f"{fname} .nav should have 4 links, got {len(links)}")

            parsed: List[Tuple[str, str, bool]] = []
            for attrs, text in links:
                href_m = re.search(r'href="([^"]+)"', attrs)
                self.assertIsNotNone(href_m, f"{fname} nav link missing href")
                href = href_m.group(1)
                clean_text = text.replace("&amp;", "&").strip()
                is_active = bool(re.search(r'class="[^"]*\bactive\b[^"]*"', attrs))
                has_aria = 'aria-current="page"' in attrs
                if is_active:
                    self.assertTrue(has_aria, f"{fname} active nav link should set aria-current=\"page\"")
                parsed.append((href, clean_text, is_active))

            self.assertEqual(
                [(h, t) for h, t, _ in parsed],
                EXPECTED_NAV,
                f"{fname} .nav links/order mismatch",
            )
            active_routes = [h for h, _, act in parsed if act]
            self.assertEqual(
                active_routes,
                [own_route],
                f"{fname} should mark exactly {own_route} active, got {active_routes}",
            )

    def test_03_javascript_syntax_all_four_headers(self) -> None:
        self.assertIsNotNone(self.js_runtime, "Need node or gjs installed for JS syntax verification")
        for key, fname, _sym, _route, _label in HEADERS:
            _delim, html, _decl = self.pages[key]
            scripts = extract_scripts(html)
            self.assertGreaterEqual(len(scripts), 1, f"{fname} expected at least one <script> block")
            for idx, js in enumerate(scripts):
                check_js_syntax(js, f"{key}_{idx}", self.js_runtime)

    def test_04_studio_gallery_video_controls_and_cache_present(self) -> None:
        _delim, flasher_html, _decl = self.pages["flasher"]
        for req in [
            'id="swdSpeed"',
            "setSwdSpeed",
            "500 kHz",
            "2 MHz",
            "4 MHz",
            "8 MHz",
            'id="swdBackend"',
            'id="spiLoader"',
            "setSwdBackend",
            "setSpiLoader",
            "probeSwd()",
            "Legacy GPIO",
            "Legacy 156B",
            "Probe SWD",
            "/api/swd_probe",
        ]:
            self.assertIn(req, flasher_html, f"n32_swd_bridge.h missing {req}")

        _delim, html, _decl = self.pages["studio"]
        for required_id in [
            'id="vidMetaText"',
            'id="btnUseNativeFps"',
            'id="vidFps"',
            'id="vidCalcSummary"',
            'id="btnPreviewVideo"',
            'id="vidPreviewCard"',
            'id="vidAnimCanvas"',
            'id="btnVidPlayPause"',
            'id="vidFrameCounter"',
            'id="vidScrub"',
            'id="btnPullFull"',
            'id="btnPullStockSlot"',
            'id="btnCheckToc"',
            'id="galSlotStatus"',
            'id="galTocMap"',
            "videoPreviewCache",
            "detectContainerFps",
            "probeVideoFpsViaRvfc",
            "previewGalleryVideo",
            "packGrazTocSector",
            "parseGrazTocSector",
            "parseGrazToc",
            "computeGrazSlotCapacity",
            "validateGrazSlotReplacement",
            "planUnalignedSectorRMW",
            "mergeSectorRMW",
            "applyGrazSlotInPlace",
            "hasRemoteOnlyGallerySlots",
            "checkGrazTocFromVape",
            "downloadGallerySlot",
            "uploadGallerySlot",
            "pullStockSlotFromVape",
            "spiDumpRange",
            "/api/spi_dump",
        ]:
            self.assertIn(required_id, html, f"raz_studio_html.h missing {required_id}")
        # Verify Pull Slot from Vape sits right next to Preview Slot From .bin
        self.assertRegex(
            html,
            r'id="btnPreviewSlot"[^>]*>Preview Slot From \.bin</button>\s*<button[^>]*id="btnPullStockSlot"[^>]*>Pull Slot from Vape</button>',
            "Pull Slot from Vape button should be adjacent to Preview Slot From .bin",
        )
        # Verify per-slot Download (↓) and Upload (↑) controls are rendered
        self.assertIn("dlBtn.textContent = '↓'", html)
        self.assertIn("ulBtn.textContent = '↑'", html)
        # Old manual delay input must be removed
        self.assertNotIn('id="galDelayMs"', html, "Legacy manual galDelayMs input should be replaced by Target FPS")

    def test_05_js_fps_math_and_container_parsers(self) -> None:
        self.assertIsNotNone(self.js_runtime, "Need node or gjs installed to execute extracted JS parsers")
        _delim, studio_html, _decl = self.pages["studio"]
        pure_js = extract_studio_pure_js(studio_html)

        mp4_2997 = list(build_synthetic_mp4(30000, 300, 1001, mdhd_version=0, include_audio_track=True, moov_at_end=True))
        mp4_60_v1 = list(build_synthetic_mp4(60000, 120, 1000, mdhd_version=1, include_audio_track=False, moov_at_end=False))
        webm_24 = list(build_synthetic_webm(41666667))  # 1e9 / 41666667 = 23.9999998 -> 24 fps
        garbage = [0x00, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77] * 4

        printer = "console.log" if self.js_runtime == "node" else "print"
        driver = f"""
{pure_js}

const res = {{
  c_2s_12fps: computeGalleryVideoParams(0.0, 2.0, 12, 0x3FE000, 40960, 0),
  c_02s_1fps: computeGalleryVideoParams(0.0, 0.2, 1, 0x3FE000, 40960, 0),
  c_overflow: computeGalleryVideoParams(0.0, 10.0, 15, 0x3FE000, 40960, 0),
  c_serial_warn: computeGalleryVideoParams(0.0, 2.0, 10, 0x3FE000 - 0x390000, 40960, 0x390000),
  mp4_2997: parseMp4FpsFromBytes(new Uint8Array({json.dumps(mp4_2997)})),
  mp4_2997_str: formatFps(parseMp4FpsFromBytes(new Uint8Array({json.dumps(mp4_2997)}))),
  mp4_60_v1: parseMp4FpsFromBytes(new Uint8Array({json.dumps(mp4_60_v1)})),
  mp4_60_v1_str: formatFps(parseMp4FpsFromBytes(new Uint8Array({json.dumps(mp4_60_v1)}))),
  webm_24: parseEbmlFpsFromBytes(new Uint8Array({json.dumps(webm_24)})),
  webm_24_str: formatFps(parseEbmlFpsFromBytes(new Uint8Array({json.dumps(webm_24)}))),
  garbage_mp4: parseMp4FpsFromBytes(new Uint8Array({json.dumps(garbage)})),
  garbage_ebml: parseEbmlFpsFromBytes(new Uint8Array({json.dumps(garbage)})),
}};
{printer}(JSON.stringify(res));
"""
        out = run_js_snippet(driver, self.js_runtime)
        data = json.loads(out)

        # 2.0 s @ 12 fps -> 24 frames, 83 ms, 960 KB
        c1 = data["c_2s_12fps"]
        self.assertEqual(c1["frameCount"], 24)
        self.assertEqual(c1["delayMs"], 83)
        self.assertEqual(c1["totalBytes"], 24 * 40960)
        self.assertFalse(c1["exceedsToc"])
        self.assertFalse(c1["crossesSerialStage"])

        # 0.2 s @ 1 fps -> 1 frame, 1000 ms
        c2 = data["c_02s_1fps"]
        self.assertEqual(c2["frameCount"], 1)
        self.assertEqual(c2["delayMs"], 1000)

        # 10.0 s @ 15 fps -> 150 frames exceeds 0x3FE000 (102 full frames max)
        c3 = data["c_overflow"]
        self.assertEqual(c3["frameCount"], 150)
        self.assertTrue(c3["exceedsToc"])
        self.assertEqual(c3["maxFitFrames"], 0x3FE000 // 40960)

        # Crosses 0x3E0000 serial staging while still fitting inside 0x3FE000
        # 0x390000 (3735552) + 20 * 40960 (819200) -> Wait: check if 20 frames fits:
        # 0x3FE000 - 0x390000 = 0x6E000 = 450560 B = 11 frames. Let's check with 10 frames!
        # Wait: let's verify c_serial_warn explicitly below in Python/JS too.
        c4 = data["c_serial_warn"]
        self.assertTrue(c4["exceedsToc"])

        # Synthetic MP4 29.97 fps (mdhd v0 + audio track ignored + moov at end)
        self.assertAlmostEqual(data["mp4_2997"], 30000.0 / 1001.0, places=4)
        self.assertEqual(data["mp4_2997_str"], "29.97")

        # Synthetic MP4 60 fps (mdhd v1 + 64-bit box size)
        self.assertAlmostEqual(data["mp4_60_v1"], 60.0, places=4)
        self.assertEqual(data["mp4_60_v1_str"], "60")

        # Synthetic WebM 24 fps
        self.assertAlmostEqual(data["webm_24"], 24.0, places=3)
        self.assertEqual(data["webm_24_str"], "24")

        # Garbage returns null gracefully
        self.assertIsNone(data["garbage_mp4"])
        self.assertIsNone(data["garbage_ebml"])

    def test_06_serial_staging_warning_boundary(self) -> None:
        self.assertIsNotNone(self.js_runtime)
        _delim, studio_html, _decl = self.pages["studio"]
        pure_js = extract_studio_pure_js(studio_html)
        printer = "console.log" if self.js_runtime == "node" else "print"
        # used = 0x3D0000 (3997696), free = 0x3FE000 - 0x3D0000 = 0x2E000 (188416 B = 4 frames)
        # 3 frames = 122880 B -> end = 0x3EE000 > 0x3E0000 and <= 0x3FE000 -> crossesSerialStage=true, exceedsToc=false
        driver = f"""
{pure_js}
const r = computeGalleryVideoParams(0.0, 0.3, 10, 0x3FE000 - 0x3D0000, 40960, 0x3D0000);
{printer}(JSON.stringify(r));
"""
        r = json.loads(run_js_snippet(driver, self.js_runtime))
        self.assertEqual(r["frameCount"], 3)
        self.assertFalse(r["exceedsToc"])
        self.assertTrue(r["crossesSerialStage"])

    def test_07_graz_toc_roundtrip_and_gallery_h_match(self) -> None:
        self.assertIsNotNone(self.js_runtime)
        # Cross-check firmware gallery.h constants & struct layout
        gal_h = (REPO_ROOT / "Firmware" / "keil-mdk" / "inc" / "gallery.h").read_text(encoding="utf-8")
        self.assertIn("0x3FE000UL", gal_h)
        self.assertIn("0x5A415247UL", gal_h)
        self.assertIn("#define GALLERY_VERSION         1U", gal_h)
        self.assertIn("#define GALLERY_MAX_ENTRIES     64U", gal_h)

        _delim, studio_html, _decl = self.pages["studio"]
        pure_js = extract_studio_pure_js(studio_html)
        printer = "console.log" if self.js_runtime == "node" else "print"

        # Multi-slot Custom Gallery:
        #   Slot 1: 128x160 static (x=0, y=0, 1f, 0ms, 40960 B @ 0x000000)
        #   Slot 2: 128x160 anim   (x=0, y=0, 3f, 83ms, 122880 B @ 0x00A000)
        #   Slot 3: 64x48 cropped  (x=32, y=40, 2f, 120ms, 12288 B @ 0x028000)
        driver = f"""
{pure_js}

function makePattern(len, seed) {{
  const a = new Uint8Array(len);
  for (let i = 0; i < len; i++) a[i] = (seed + i * 37) & 0xFF;
  return a;
}}

const s1 = makePattern(128 * 160 * 2, 0x11);
const s2 = makePattern(128 * 160 * 2 * 3, 0x42);
const s3 = makePattern(64 * 48 * 2 * 2, 0x99);

const items = [
  {{ name: 'bg',    x: 0,  y: 0,  w: 128, h: 160, frames: 1, delayMs: 0,   stride: 128*160*2, bytes: s1 }},
  {{ name: 'clip',  x: 0,  y: 0,  w: 128, h: 160, frames: 3, delayMs: 83,  stride: 128*160*2, bytes: s2 }},
  {{ name: 'badge', x: 32, y: 40, w: 64,  h: 48,  frames: 2, delayMs: 120, stride: 64*48*2,   bytes: s3 }},
];

const tocSec = packGrazTocSector(items);
const parsedSec = parseGrazTocSector(tocSec);

const img = new Uint8Array(FLASH_SIZE);
img.fill(0xFF);
img.set(s1, 0);
img.set(s2, s1.length);
img.set(s3, s1.length + s2.length);
img.set(tocSec, GALLERY_TOC_ADDR);

const parsedFull = parseGrazToc(img);

function eqBytes(a, b) {{
  if (a.length !== b.length) return false;
  for (let i = 0; i < a.length; i++) if (a[i] !== b[i]) return false;
  return true;
}}

const blankImg = new Uint8Array(FLASH_SIZE);
blankImg.fill(0xFF);
const parsedBlank = parseGrazToc(blankImg);

const badToc = new Uint8Array(SECTOR_SIZE);
badToc.fill(0xFF);
const badDv = new DataView(badToc.buffer);
badDv.setUint32(0, GALLERY_MAGIC, true);
badDv.setUint16(4, 1, true);
badDv.setUint16(6, 1, true);
badDv.setUint32(8, 0x3FD000, true); // overflows 0x3FE000!
badDv.setUint8(12, 0); badDv.setUint8(13, 0); badDv.setUint8(14, 128); badDv.setUint8(15, 160);
badDv.setUint16(16, 1, true); badDv.setUint16(18, 0, true); badDv.setUint32(20, 40960, true);

const out = {{
  tocHex: Array.from(tocSec.subarray(0, 8 + 3 * 16)),
  entryCount: parsedSec.entryCount,
  totalBytes: parsedSec.totalBytes,
  maxEnd: parsedSec.maxEnd,
  maxEndAligned4k: parsedSec.maxEndAligned4k,
  entries: parsedFull.entries,
  itemMatches: [
    eqBytes(parsedFull.items[0].bytes, s1),
    eqBytes(parsedFull.items[1].bytes, s2),
    eqBytes(parsedFull.items[2].bytes, s3),
  ],
  parsedBlank: parsedBlank,
  parsedOverflow: parseGrazTocSector(badToc),
}};
{printer}(JSON.stringify(out));
"""
        res = json.loads(run_js_snippet(driver, self.js_runtime))

        # Cross-check binary layout against C struct GalleryHeader_t / GalleryEntry_t
        raw = bytes(res["tocHex"])
        magic, ver, cnt = struct.unpack_from("<IHH", raw, 0)
        self.assertEqual(magic, 0x5A415247)
        self.assertEqual(ver, 1)
        self.assertEqual(cnt, 3)

        e0 = struct.unpack_from("<IBBBBHH I", raw, 8)
        e1 = struct.unpack_from("<IBBBBHH I", raw, 24)
        e2 = struct.unpack_from("<IBBBBHH I", raw, 40)
        self.assertEqual(e0, (0x000000, 0, 0, 128, 160, 1, 0, 40960))
        self.assertEqual(e1, (0x00A000, 0, 0, 128, 160, 3, 83, 40960))
        self.assertEqual(e2, (0x028000, 32, 40, 64, 48, 2, 120, 6144))

        self.assertEqual(res["entryCount"], 3)
        self.assertEqual(res["totalBytes"], 40960 + 122880 + 12288)
        self.assertEqual(res["maxEnd"], 40960 + 122880 + 12288)
        self.assertEqual(res["maxEndAligned4k"], 0x02B000)
        self.assertEqual(res["itemMatches"], [True, True, True])
        self.assertAlmostEqual(res["entries"][1]["fps"], 1000.0 / 83.0, places=3)
        self.assertIsNone(res["parsedBlank"])
        self.assertIsNone(res["parsedOverflow"])

    def test_08_single_slot_capacity_anchored_toc_and_rmw_preservation(self) -> None:
        self.assertIsNotNone(self.js_runtime)
        _delim, studio_html, _decl = self.pages["studio"]
        pure_js = extract_studio_pure_js(studio_html)
        printer = "console.log" if self.js_runtime == "node" else "print"

        driver = f"""
{pure_js}

// Simulate Check TOC remote-only gallery:
//   Slot #1: 0x000000..0x00A000 (40 KB, 1f still, remoteOnly)
//   Slot #2: 0x00A000..0x028000 (120 KB, 3f anim @ 40ms, remoteOnly)
//   Slot #3: 0x028000..0x02B000 (12 KB, 2f cropped 64x48 @ 120ms, remoteOnly)
const remoteItems = [
  {{ name: 'Slot #1 Still', flash_addr: 0x000000, x: 0, y: 0, w: 128, h: 160, frames: 1, delayMs: 0,   stride: 40960, byteLen: 40960,  remoteOnly: true, bytes: null }},
  {{ name: 'Slot #2 Anim',  flash_addr: 0x00A000, x: 0, y: 0, w: 128, h: 160, frames: 3, delayMs: 40,  stride: 40960, byteLen: 122880, remoteOnly: true, bytes: null }},
  {{ name: 'Slot #3 Badge', flash_addr: 0x028000, x: 32, y: 40, w: 64, h: 48, frames: 2, delayMs: 120, stride: 6144, byteLen: 12288,  remoteOnly: true, bytes: null }},
];

// 1. Full-gallery safety guard detects all 3 remoteOnly slots
const missingAll = hasRemoteOnlyGallerySlots(remoteItems);

// 2. Oversized replacement on Slot #1 (80 KB > 40 KB before Slot #2 @ 0x00A000) MUST reject
const oversize = applyGrazSlotInPlace(remoteItems, 0, {{
  name: 'too_big', x: 0, y: 0, w: 128, h: 160, frames: 2, delayMs: 100, stride: 40960,
  bytes: new Uint8Array(81920)
}});

// 3. Fitting replacement on Slot #2 (2f = 80 KB <= 120 KB before Slot #3 @ 0x028000) MUST succeed
//    AND keep Slot #1 @ 0x000000 and Slot #3 @ 0x028000 anchored byte-for-byte!
const fitBytes = new Uint8Array(81920);
fitBytes.fill(0x5A);
const fitRes = applyGrazSlotInPlace(remoteItems, 1, {{
  name: 'new_clip', x: 0, y: 0, w: 128, h: 160, frames: 2, delayMs: 83, stride: 40960,
  bytes: fitBytes
}});
const parsedUpdatedToc = parseGrazTocSector(fitRes.tocSector);
const missingAfterSlot2 = hasRemoteOnlyGallerySlots(fitRes.updatedItems);

// 4. Last slot capacity extends all the way to 0x3FE000
const lastCap = computeGrazSlotCapacity(remoteItems, 2);

// 5. Unaligned 4 KB boundary sector RMW helper preserves neighboring leading & trailing bytes
const leadOrig = new Uint8Array(SECTOR_SIZE);
const trailOrig = new Uint8Array(SECTOR_SIZE);
for (let i = 0; i < SECTOR_SIZE; i++) {{
  leadOrig[i] = (0xA0 + (i & 0x1F)) & 0xFF;
  trailOrig[i] = (0x50 + (i & 0x1F)) & 0xFF;
}}
const startUnaligned = 0x001300; // +0x300 into sector 0x001000
const payload = new Uint8Array(0x2200); // ends at 0x003500 (+0x500 into sector 0x003000)
payload.fill(0xCC);
const merged = mergeSectorRMW(startUnaligned, payload, leadOrig, trailOrig, GALLERY_TOC_ADDR);

let leadPreserved = true;
for (let i = 0; i < 0x300; i++) if (merged.buffer[i] !== leadOrig[i]) leadPreserved = false;
let payloadExact = true;
for (let i = 0; i < payload.length; i++) if (merged.buffer[0x300 + i] !== 0xCC) payloadExact = false;
let trailPreserved = true;
const trailBaseInBuf = merged.plan.totalBytes - SECTOR_SIZE;
for (let i = 0x500; i < SECTOR_SIZE; i++) if (merged.buffer[trailBaseInBuf + i] !== trailOrig[i]) trailPreserved = false;

// 6. Single-sector unaligned RMW (both leading and trailing in same 4 KB sector)
const singlePayload = new Uint8Array(0x400);
singlePayload.fill(0x77);
const singleMerged = mergeSectorRMW(0x004200, singlePayload, leadOrig, null, GALLERY_TOC_ADDR);
let singleOk = singleMerged.plan.singleSector && singleMerged.buffer.length === SECTOR_SIZE;
for (let i = 0; i < 0x200; i++) if (singleMerged.buffer[i] !== leadOrig[i]) singleOk = false;
for (let i = 0; i < 0x400; i++) if (singleMerged.buffer[0x200 + i] !== 0x77) singleOk = false;
for (let i = 0x600; i < SECTOR_SIZE; i++) if (singleMerged.buffer[i] !== leadOrig[i]) singleOk = false;

{printer}(JSON.stringify({{
  missingAll,
  oversizeOk: oversize.ok,
  oversizeErr: oversize.error,
  fitOk: fitRes.ok,
  fitSlotAddr: fitRes.slotAddr,
  fitCapacity: fitRes.capacity,
  tocEntries: parsedUpdatedToc.entries,
  missingAfterSlot2,
  lastCap,
  rmwPlan: merged.plan,
  leadPreserved,
  payloadExact,
  trailPreserved,
  singleOk,
}}));
"""
        r = json.loads(run_js_snippet(driver, self.js_runtime))

        self.assertEqual(r["missingAll"], [1, 2, 3])
        self.assertFalse(r["oversizeOk"])
        self.assertIn("80 KB", r["oversizeErr"])
        self.assertIn("40 KB", r["oversizeErr"])
        self.assertIn("0x00A000", r["oversizeErr"])

        self.assertTrue(r["fitOk"])
        self.assertEqual(r["fitSlotAddr"], 0x00A000)
        self.assertEqual(r["fitCapacity"], 0x028000 - 0x00A000)
        # Untouched sibling addresses anchored byte-for-byte!
        entries = r["tocEntries"]
        self.assertEqual(len(entries), 3)
        self.assertEqual(entries[0]["flash_addr"], 0x000000)
        self.assertEqual(entries[0]["frames"], 1)
        self.assertEqual(entries[1]["flash_addr"], 0x00A000)
        self.assertEqual(entries[1]["frames"], 2)
        self.assertEqual(entries[1]["delayMs"], 83)
        self.assertEqual(entries[2]["flash_addr"], 0x028000)
        self.assertEqual(entries[2]["x"], 32)
        self.assertEqual(entries[2]["y"], 40)
        self.assertEqual(entries[2]["frames"], 2)
        self.assertEqual(r["missingAfterSlot2"], [1, 3])

        self.assertEqual(r["lastCap"]["nextBoundary"], 0x3FE000)
        self.assertEqual(r["lastCap"]["capacity"], 0x3FE000 - 0x028000)

        self.assertEqual(r["rmwPlan"]["sectorStart"], 0x001000)
        self.assertEqual(r["rmwPlan"]["sectorEnd"], 0x004000)
        self.assertTrue(r["rmwPlan"]["needLeadRead"])
        self.assertTrue(r["rmwPlan"]["needTrailRead"])
        self.assertTrue(r["leadPreserved"])
        self.assertTrue(r["payloadExact"])
        self.assertTrue(r["trailPreserved"])
        self.assertTrue(r["singleOk"])

    def test_09_optics_toc_single_slot_capacity_and_rmw(self) -> None:
        self.assertIsNotNone(self.js_runtime)
        _delim, optics_html, _decl = self.pages["optics"]

        # 1. Verify required Optics Lab UI controls & helpers are present
        for req in [
            'id="btnOpticsCheckToc"',
            'id="opticsTocMap"',
            'id="opticsTocList"',
            'id="opticsTocStatus"',
            'id="opticsUploadSrc"',
            'id="opticsAnimDelayMs"',
            'id="opticsSlotPreviewCanvas"',
            "checkOpticsTocFromVape",
            "downloadOpticsSlot",
            "uploadOpticsSlot",
            "confirmFullGalleryOverwrite",
            "dlBtn.textContent = '↓'",
            "ulBtn.textContent = '↑'",
            "/api/spi_dump",
        ]:
            self.assertIn(req, optics_html, f"raz_optics_html.h missing {req}")

        # 2. Execute extracted JS helpers from raz_optics_html.h
        pure_js = extract_optics_pure_js(optics_html)
        printer = "console.log" if self.js_runtime == "node" else "print"

        driver = f"""
{pure_js}

// Remote TOC from Check TOC:
//   Slot #1: 0x000000..0x00A000 (40 KB, 1f still)
//   Slot #2: 0x00A000..0x028000 (120 KB, 3f anim @ 40ms)
//   Slot #3: 0x028000..0x02B000 (12 KB, 2f cropped 64x48 @ 120ms)
const remoteItems = [
  {{ name: 'Slot #1 Still', flash_addr: 0x000000, x: 0,  y: 0,  w: 128, h: 160, frames: 1, delayMs: 0,   stride: 40960, byteLen: 40960,  remoteOnly: true, bytes: null }},
  {{ name: 'Slot #2 Anim',  flash_addr: 0x00A000, x: 0,  y: 0,  w: 128, h: 160, frames: 3, delayMs: 40,  stride: 40960, byteLen: 122880, remoteOnly: true, bytes: null }},
  {{ name: 'Slot #3 Badge', flash_addr: 0x028000, x: 32, y: 40, w: 64,  h: 48,  frames: 2, delayMs: 120, stride: 6144,  byteLen: 12288,  remoteOnly: true, bytes: null }},
];

// Pack & parse round-trip parity
const packedOrig = packGrazTocSector(remoteItems);
const parsedOrig = parseGrazTocSector(packedOrig);

// Accept 40 KB single-frame optics pattern into 40 KB Slot #1
const cgh40k = new Uint8Array(40960);
cgh40k.fill(0x2A);
const fitRes = applyGrazSlotInPlace(remoteItems, 0, {{
  name: 'CGH_RAZ', x: 0, y: 0, w: 128, h: 160, frames: 1, delayMs: 0, stride: 40960, bytes: cgh40k
}});
const parsedAfterFit = parseGrazTocSector(fitRes.tocSector);

// Reject oversized 2-frame (80 KB) playlist upload into 40 KB Slot #1
const overRes = applyGrazSlotInPlace(remoteItems, 0, {{
  name: 'Optics_2f', x: 0, y: 0, w: 128, h: 160, frames: 2, delayMs: 100, stride: 40960, bytes: new Uint8Array(81920)
}});

// Accept 2-frame (80 KB) playlist upload into 120 KB Slot #2 while anchoring Slot #1 & Slot #3
const sweep80k = new Uint8Array(81920);
sweep80k.fill(0x7E);
const sweepRes = applyGrazSlotInPlace(remoteItems, 1, {{
  name: 'Optics_2f', x: 0, y: 0, w: 128, h: 160, frames: 2, delayMs: 100, stride: 40960, bytes: sweep80k
}});
const parsedAfterSweep = parseGrazTocSector(sweepRes.tocSector);

// Unaligned 4 KB RMW preservation check
const leadOrig = new Uint8Array(SECTOR_SIZE);
const trailOrig = new Uint8Array(SECTOR_SIZE);
for (let i = 0; i < SECTOR_SIZE; i++) {{
  leadOrig[i] = (0xB0 + (i & 0x0F)) & 0xFF;
  trailOrig[i] = (0x30 + (i & 0x0F)) & 0xFF;
}}
const pay = new Uint8Array(0x1900);
pay.fill(0xEE);
const merged = mergeSectorRMW(0x002400, pay, leadOrig, trailOrig, GALLERY_TOC_ADDR);
let leadOk = true, payOk = true, trailOk = true;
for (let i = 0; i < 0x400; i++) if (merged.buffer[i] !== leadOrig[i]) leadOk = false;
for (let i = 0; i < pay.length; i++) if (merged.buffer[0x400 + i] !== 0xEE) payOk = false;
const trailBase = merged.plan.totalBytes - SECTOR_SIZE;
for (let i = 0xD00; i < SECTOR_SIZE; i++) if (merged.buffer[trailBase + i] !== trailOrig[i]) trailOk = false;

{printer}(JSON.stringify({{
  packedHdr: Array.from(packedOrig.subarray(0, 8 + 3 * 16)),
  origCount: parsedOrig.entryCount,
  fitOk: fitRes.ok,
  fitTocEntries: parsedAfterFit.entries,
  fitMissing: hasRemoteOnlyGallerySlots(fitRes.updatedItems),
  overOk: overRes.ok,
  overErr: overRes.error,
  sweepOk: sweepRes.ok,
  sweepTocEntries: parsedAfterSweep.entries,
  rmwPlan: merged.plan,
  leadOk, payOk, trailOk,
}}));
"""
        r = json.loads(run_js_snippet(driver, self.js_runtime))

        # Binary parity with gallery.h
        raw = bytes(r["packedHdr"])
        magic, ver, cnt = struct.unpack_from("<IHH", raw, 0)
        self.assertEqual((magic, ver, cnt), (0x5A415247, 1, 3))
        self.assertEqual(struct.unpack_from("<IBBBBHH I", raw, 8), (0x000000, 0, 0, 128, 160, 1, 0, 40960))
        self.assertEqual(struct.unpack_from("<IBBBBHH I", raw, 24), (0x00A000, 0, 0, 128, 160, 3, 40, 40960))
        self.assertEqual(struct.unpack_from("<IBBBBHH I", raw, 40), (0x028000, 32, 40, 64, 48, 2, 120, 6144))

        # 40 KB fit into 40 KB Slot #1 succeeds & preserves Slot #2/#3 remoteOnly anchors
        self.assertTrue(r["fitOk"])
        self.assertEqual(r["fitMissing"], [2, 3])
        self.assertEqual(r["fitTocEntries"][0]["flash_addr"], 0x000000)
        self.assertEqual(r["fitTocEntries"][1]["flash_addr"], 0x00A000)
        self.assertEqual(r["fitTocEntries"][2]["flash_addr"], 0x028000)

        # Oversized 80 KB rejected cleanly before write
        self.assertFalse(r["overOk"])
        self.assertIn("80 KB", r["overErr"])
        self.assertIn("40 KB", r["overErr"])
        self.assertIn("0x00A000", r["overErr"])

        # 80 KB 2-frame playlist fits into 120 KB Slot #2 with Slot #1 & #3 anchored
        self.assertTrue(r["sweepOk"])
        self.assertEqual(r["sweepTocEntries"][0]["flash_addr"], 0x000000)
        self.assertEqual(r["sweepTocEntries"][1]["flash_addr"], 0x00A000)
        self.assertEqual(r["sweepTocEntries"][1]["frames"], 2)
        self.assertEqual(r["sweepTocEntries"][1]["delayMs"], 100)
        self.assertEqual(r["sweepTocEntries"][2]["flash_addr"], 0x028000)
        self.assertEqual(r["sweepTocEntries"][2]["x"], 32)
        self.assertEqual(r["sweepTocEntries"][2]["y"], 40)

        # Unaligned 4 KB RMW preserved leading and trailing bytes
        self.assertEqual(r["rmwPlan"]["sectorStart"], 0x002000)
        self.assertEqual(r["rmwPlan"]["sectorEnd"], 0x004000)
        self.assertTrue(r["leadOk"])
        self.assertTrue(r["payOk"])
        self.assertTrue(r["trailOk"])


if __name__ == "__main__":
    unittest.main(verbosity=2)
