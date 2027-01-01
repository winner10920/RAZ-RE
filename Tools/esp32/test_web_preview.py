#!/usr/bin/env python3
"""
Automated verification suite for Tools/esp32/preview_web_ui.py.

Verifies:
  1. Direct extraction of all 4 embedded HTML pages from the C++ headers.
  2. Mock ESP32 bridge HTTP server routes and JSON/binary API contracts.
  3. Rendered PNG integrity (dimensions, connected badges, live canvas output).
  4. End-to-end live source-modification check: editing a C++ header in a
     temporary copy measurably updates the rendered PNG output.
"""

from __future__ import annotations

import json
import shutil
import tempfile
import unittest
import urllib.request
from pathlib import Path

import numpy as np
from PIL import Image

import preview_web_ui as pw


class TestEsp32WebPreview(unittest.TestCase):
    def test_extract_all_four_pages(self) -> None:
        pages = pw.extract_all_pages(pw.DEFAULT_COMPONENTS_DIR)
        self.assertEqual(set(pages.keys()), {"flasher", "studio", "optics", "settings"})
        for key, html in pages.items():
            self.assertIn("<!DOCTYPE html>", html, f"{key} missing DOCTYPE")
            self.assertIn("</html>", html, f"{key} missing closing </html>")
            self.assertGreater(len(html), 4000, f"{key} HTML unexpectedly short")

    def test_mock_bridge_http_api(self) -> None:
        state = pw.MockBridgeState(
            components_dir=pw.DEFAULT_COMPONENTS_DIR,
            flash_bin=None,
            live_reload=True,
        )
        server, port, _ = pw.start_mock_server(state)
        base = f"http://127.0.0.1:{port}"
        try:
            # HTML routes
            for spec in pw.PAGE_SPECS:
                with urllib.request.urlopen(f"{base}{spec.route}") as resp:
                    self.assertEqual(resp.status, 200)
                    body = resp.read().decode("utf-8")
                    self.assertIn("<!DOCTYPE html>", body)

            # Status JSON
            with urllib.request.urlopen(f"{base}/api/status") as resp:
                st = json.loads(resp.read().decode("utf-8"))
                self.assertTrue(st["connected"])
                self.assertEqual(st["dpidr"], "0x0BB11477")

            # SPI init + SET1 sector read
            req = urllib.request.Request(f"{base}/api/spi_init", method="POST")
            with urllib.request.urlopen(req) as resp:
                spi = json.loads(resp.read().decode("utf-8"))
                self.assertTrue(spi["ok"])
                self.assertEqual(spi["size_bytes"], pw.FLASH_SIZE)

            with urllib.request.urlopen(f"{base}/api/spi_read_sector?addr={pw.SETTINGS_ADDR}") as resp:
                sec = resp.read()
                self.assertEqual(len(sec), pw.SECTOR_SIZE)
                self.assertEqual(sec[:4], b"SET1")

            # Streaming /api/spi_dump TOC + arbitrary slot range + single-slot write round-trip
            with urllib.request.urlopen(f"{base}/api/spi_dump?addr=0x3FE000&len=4096") as resp:
                self.assertEqual(resp.status, 200)
                self.assertEqual(len(resp.read()), 4096)

            slot_payload = bytes([0xA5, 0x5A]) * 2048  # 4096 B test slot at 0x010000
            req = urllib.request.Request(
                f"{base}/api/spi_write_sector?addr={0x010000}",
                data=slot_payload,
                headers={"Content-Type": "application/octet-stream"},
                method="POST",
            )
            with urllib.request.urlopen(req) as resp:
                self.assertEqual(resp.status, 200)
            with urllib.request.urlopen(f"{base}/api/spi_dump?addr=0x010000&len=4096") as resp:
                self.assertEqual(resp.read(), slot_payload)

            # Bridge mode switch + serial send
            req = urllib.request.Request(f"{base}/api/bridge_mode?mode=normal", method="POST")
            with urllib.request.urlopen(req) as resp:
                bm = json.loads(resp.read().decode("utf-8"))
                self.assertTrue(bm["ok"])
                self.assertEqual(bm["code"], 1)

            req = urllib.request.Request(
                f"{base}/api/serial_send",
                data=b"!PING",
                headers={"Content-Type": "text/plain"},
                method="POST",
            )
            with urllib.request.urlopen(req) as resp:
                sr = json.loads(resp.read().decode("utf-8"))
                self.assertTrue(sr["ok"])
                self.assertEqual(sr["replies"], ["PONG"])
        finally:
            server.shutdown()
            server.server_close()

    def test_committed_previews_and_live_canvases(self) -> None:
        expected = [
            "web_flasher.png",
            "web_studio.png",
            "web_optics.png",
            "web_settings.png",
            "web_overview.png",
        ]
        for fname in expected:
            p = pw.DEFAULT_OUT_DIR / fname
            self.assertTrue(p.is_file(), f"Missing generated preview: {p}")
            with Image.open(p) as im:
                self.assertGreaterEqual(im.width, 600)
                self.assertGreaterEqual(im.height, 800)

        # Verify Optics page actually computed and painted green CGH hologram pixels
        with Image.open(pw.DEFAULT_OUT_DIR / "web_optics.png") as im:
            arr = np.asarray(im.convert("RGB"))
            # Dual preview canvases live in the upper-middle region of /optics
            roi = arr[220:460, 40:560]
            strong_green = (roi[:, :, 1] > 120) & (roi[:, :, 0] < 60) & (roi[:, :, 2] < 60)
            self.assertGreater(
                int(strong_green.sum()),
                3000,
                "Expected green Gerchberg-Saxton hologram & laser projection pixels on /optics",
            )

        # Verify Studio page loaded working .bin thumbnails and non-blank preview canvas
        with Image.open(pw.DEFAULT_OUT_DIR / "web_studio.png") as im:
            arr = np.asarray(im.convert("RGB"))
            # Connected green SPI badge at top-right
            badge_roi = arr[40:95, 450:595]
            green_badge = (badge_roi[:, :, 1] > 80) & (badge_roi[:, :, 0] < 50)
            self.assertGreater(int(green_badge.sum()), 200, "Expected green SPI badge on /studio")

    def test_live_source_modification_reflected_in_render(self) -> None:
        with tempfile.TemporaryDirectory(prefix="raz_web_preview_test_") as td:
            tmp_dir = Path(td)
            comp_copy = tmp_dir / "components"
            shutil.copytree(pw.DEFAULT_COMPONENTS_DIR, comp_copy)

            out_before = tmp_dir / "before"
            out_after = tmp_dir / "after"

            pw.render_previews(
                components_dir=comp_copy,
                out_dir=out_before,
                pages=["settings"],
                demo_state=False,
                chrome=False,
                overview=False,
            )

            # Mutate the background color directly inside the C++ header copy
            hdr = comp_copy / "raz_settings_html.h"
            orig_txt = hdr.read_text(encoding="utf-8")
            self.assertIn("--bg:#0f172a;", orig_txt)
            hdr.write_text(
                orig_txt.replace("--bg:#0f172a;", "--bg:#4c0519;", 1),
                encoding="utf-8",
            )

            pw.render_previews(
                components_dir=comp_copy,
                out_dir=out_after,
                pages=["settings"],
                demo_state=False,
                chrome=False,
                overview=False,
            )

            im_before = np.asarray(Image.open(out_before / "web_settings.png").convert("RGB"), dtype=np.int16)
            im_after = np.asarray(Image.open(out_after / "web_settings.png").convert("RGB"), dtype=np.int16)
            self.assertEqual(im_before.shape, im_after.shape)

            # Red channel should jump significantly where the dark-slate background became crimson
            red_delta = float(im_after[:, :, 0].mean() - im_before[:, :, 0].mean())
            self.assertGreater(
                red_delta,
                5.0,
                f"Expected red channel increase after modifying --bg in raz_settings_html.h (got {red_delta:.2f})",
            )


if __name__ == "__main__":
    unittest.main(verbosity=2)
