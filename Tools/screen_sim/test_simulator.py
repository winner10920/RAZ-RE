#!/usr/bin/env python3
"""
Automated accuracy & source-reflection test suite for RAZ-RE Screen Simulator.

Verifies:
  1. Every mode renders at native 128x160 resolution with accurate RGB565 colors/geometry.
  2. Settings UI header, cursor highlight, and 11x5 infinity glyph match settings.c pixel-for-pixel.
  3. Q15 FFT engine accuracy: pure 5 kHz tone on 20 kHz span lands on exact bin 32 with caret & red peak.
  4. Compile-time firmware overrides (-DFFT_USE_PGA=1, -DFFT_INPUT_PIN_SELECT=FFT_INPUT_PA1) work.
  5. Serial RPC command responses (!PING -> OK PONG) and !RECT drawing match exact coordinates.
  6. Serial Bootloader staging progress bar fills proportionally to received CRC16 DATA frames.
  7. Live source-code modification test: editing a color in a temp copy of settings.c
     immediately changes the rendered screen pixels.
"""

from __future__ import annotations

import shutil
import sys
import tempfile
import unittest
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import simulate_screens as sim_mod

# RGB565 constants from Firmware/keil-mdk/inc/nv3029.h
COLOR_BLACK     = 0x0000
COLOR_NAVY      = 0x000F
COLOR_DARKCYAN  = 0x03EF
COLOR_DARKGREY  = 0x7BEF
COLOR_LIGHTGREY = 0xC618
COLOR_BLUE      = 0x001F
COLOR_GREEN     = 0x07E0
COLOR_CYAN      = 0x07FF
COLOR_RED       = 0xF800
COLOR_MAGENTA   = 0xF81F
COLOR_YELLOW    = 0xFFE0
COLOR_WHITE     = 0xFFFF
COLOR_ORANGE    = 0xFD20


class TestRazScreenSimulator(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.sim = sim_mod.RazScreenSimulator()

    def test_dashboard_normal_and_charging(self) -> None:
        self.sim.render_dashboard(charging=False, swd_connected=True, sleep_remaining_sec=8)
        fb = self.sim.framebuffer_rgb565()
        self.assertEqual(fb.shape, (160, 128))
        # Row 0 (BAT) uses COLOR_GREEN
        self.assertTrue(np.any(fb[0:8, 0:90] == COLOR_GREEN))
        # Row 10 (VDD/PA0) uses COLOR_CYAN
        self.assertTrue(np.any(fb[10:18, 0:100] == COLOR_CYAN))
        # Row 40 (LCD ID) uses COLOR_YELLOW
        self.assertTrue(np.any(fb[40:48, 0:120] == COLOR_YELLOW))
        # Bottom CHRG label (x=78..125, y=140..155) is RED when unplugged
        self.assertTrue(np.any(fb[140:156, 78:126] == COLOR_RED))
        self.assertFalse(np.any(fb[140:156, 78:126] == COLOR_GREEN))
        # Sleep countdown (x=80..104, y=120..136) is YELLOW when unplugged
        self.assertTrue(np.any(fb[120:136, 80:104] == COLOR_YELLOW))

        # Charging state switches CHRG and "--" countdown to GREEN
        self.sim.render_dashboard_charging()
        fb_chrg = self.sim.framebuffer_rgb565()
        self.assertTrue(np.any(fb_chrg[140:156, 78:126] == COLOR_GREEN))
        self.assertTrue(np.any(fb_chrg[120:136, 80:104] == COLOR_GREEN))

    def test_home_screen_wallpaper_dark_and_hold_bar(self) -> None:
        # 1. Home Screen with SPI Flash wallpaper, FFT selected (index 2)
        self.sim.render_home(selected_app=2, wallpaper=True, charging=False, batt_pct=84)
        fb = self.sim.framebuffer_rgb565()
        self.assertEqual(fb.shape, (160, 128))
        self.assertEqual(self.sim.lcd_oob_count(), 0)
        # Top status bar (y=0..14): dark slate bg, green SWD, white clock, green battery bar
        self.assertTrue(np.any(fb[3:11, 2:20] == COLOR_GREEN))
        self.assertTrue(np.any(fb[3:11, 49:79] == COLOR_WHITE))
        self.assertTrue(np.any(fb[5:9, 112:122] == COLOR_GREEN))
        # Selected app title pill (y=19..31): cyan border for FFT + white title
        self.assertEqual(int(fb[19, 8]), COLOR_CYAN)
        self.assertTrue(np.any(fb[22:30, 10:116] == COLOR_WHITE))
        # Tile 2 (col 2, row 0 -> x=66..93, y=38..77) has yellow highlight border
        self.assertEqual(int(fb[38, 66]), COLOR_YELLOW)
        self.assertEqual(int(fb[77, 93]), COLOR_YELLOW)
        # Bottom footer bar (y=144..159) has lightgrey text
        self.assertTrue(np.any(fb[149:157, 10:118] == COLOR_LIGHTGREY))

        # 2. Dark background mode + charging bolt + live 1.0s hold progress bar
        self.sim.render_home(selected_app=7, wallpaper=False, charging=True, hold_ms=730)
        fb_d = self.sim.framebuffer_rgb565()
        self.assertEqual(self.sim.lcd_oob_count(), 0)
        # Selected tile 7 (Snake: col 3, row 1 -> x=97..124, y=86..125) has yellow border
        self.assertEqual(int(fb_d[86, 97]), COLOR_YELLOW)
        # Live hold progress bar (y=145..146) partially filled with cyan (~73% of 128 px)
        cyan_px = int(np.sum(fb_d[145, :] == COLOR_CYAN))
        self.assertGreater(cyan_px, 75)
        self.assertLess(cyan_px, 115)

        # Verify HomeScreen_Prev() wraps backward (7 -> 6) with zero OOB
        self.sim.lib.HomeScreen_Prev()
        self.assertEqual(int(self.sim.lib.HomeScreen_GetSelected()), 6)
        self.assertEqual(self.sim.lcd_oob_count(), 0)

    def test_dashboard_and_low_batt(self) -> None:
        # Critical low battery screen (< 3.10 V)
        self.sim.render_low_batt()
        fb_lo = self.sim.framebuffer_rgb565()
        self.assertTrue(np.any(fb_lo[56:72, 10:118] == COLOR_RED))
        self.assertTrue(np.any(fb_lo[84:92, 18:84] == COLOR_YELLOW))

    def test_settings_page2_and_snake_layouts(self) -> None:
        # Settings Page 2: cyan header, HOME BG ON, PAD GPIO ON (selected row 1)
        self.sim.render_settings_p2(pad_gpio_on=True, cursor_row=1)
        fb_p2 = self.sim.framebuffer_rgb565()
        self.assertEqual(self.sim.lcd_oob_count(), 0)
        self.assertEqual(int(fb_p2[0, 0]), COLOR_CYAN)
        self.assertTrue(np.any(fb_p2[15:26, 74:104] == COLOR_GREEN))
        # Row 1 (y = 15 + 14 = 29..39) selected in BLUE with GREEN ON
        self.assertEqual(int(fb_p2[29, 127]), COLOR_BLUE)
        self.assertTrue(np.any(fb_p2[29:40, 74:104] == COLOR_GREEN))

        # Snake gameplay screen: navy header, darkcyan border, 8x8 pixel-art snake & apple sprites
        self.sim.render_snake(game_over=False)
        fb_snk = self.sim.framebuffer_rgb565()
        self.assertEqual(self.sim.lcd_oob_count(), 0)
        self.assertEqual(int(fb_snk[0, 0]), COLOR_NAVY)
        self.assertEqual(int(fb_snk[14, 2]), COLOR_DARKCYAN)
        field = fb_snk[16:144, 4:124]
        # Snake sprite palette: dark outline (0x0360), vibrant green (0x0660), lime sheen (0x8FE4),
        # crisp white eye sclera / apple highlight (0xFFFF), red apple/tongue (0xF800), brown stem (0x8280)
        self.assertTrue(np.any(field == 0x0360), "Missing dark green snake outline")
        self.assertTrue(np.any(field == 0x0660), "Missing vibrant green snake body/head")
        self.assertTrue(np.any(field == 0x8FE4), "Missing lime highlight / apple leaf")
        self.assertTrue(np.any(field == 0xFFFF), "Missing white eye sclera / apple highlight")
        self.assertTrue(np.any(field == 0xF800), "Missing red apple body / snake tongue")
        self.assertTrue(np.any(field == 0x8280), "Missing brown apple stem")
        self.assertTrue(np.all(fb_snk[147, :] == COLOR_DARKGREY))

        # Snake Game Over + Top-5 High Scores screen
        self.sim.render_snake(game_over=True)
        fb_go = self.sim.framebuffer_rgb565()
        self.assertEqual(self.sim.lcd_oob_count(), 0)
        self.assertTrue(np.any(fb_go[2:18, 10:118] == COLOR_YELLOW))
        self.assertTrue(np.any(fb_go[53:61, 16:118] == COLOR_CYAN))
        self.assertTrue(np.any(fb_go[67:135, 4:120] == COLOR_WHITE))

    def test_uart_mode_banner(self) -> None:
        self.sim.render_uart_mode()
        fb = self.sim.framebuffer_rgb565()
        self.assertTrue(np.any(fb[70:86, 12:120] == COLOR_CYAN))
        # Surrounding margins remain black
        self.assertTrue(np.all(fb[0:50, :] == COLOR_BLACK))

    def test_settings_pixel_accuracy(self) -> None:
        self.sim.render_settings(cursor_row=5, tv1_auto=True, bright_steps=2)
        fb = self.sim.framebuffer_rgb565()

        # Header bar y=0..8 is COLOR_CYAN with BLACK "SETTINGS" text
        self.assertEqual(int(fb[0, 0]), COLOR_CYAN)
        self.assertEqual(int(fb[4, 10]), COLOR_CYAN)
        self.assertTrue(np.any(fb[1:9, 28:76] == COLOR_BLACK))

        # Row 5 (TV1 PA5, y = 11 + 5*10 = 61..69) has BLUE highlight, YELLOW '>', CYAN 'AUTO'
        self.assertEqual(int(fb[61, 127]), COLOR_BLUE)
        self.assertTrue(np.any(fb[61:69, 0:6] == COLOR_YELLOW))
        self.assertTrue(np.any(fb[61:69, 74:104] == COLOR_CYAN))

        # Row 4 (SER SLP, y = 51..59) draws exact 11x5 green infinity glyph at x=81..91, y=52..56
        k_inf_glyph = [0x038E, 0x0451, 0x0421, 0x0451, 0x038E]
        for r, bits in enumerate(k_inf_glyph):
            for c in range(11):
                expected = COLOR_GREEN if (bits & (1 << (10 - c))) else COLOR_BLACK
                self.assertEqual(int(fb[52 + r, 81 + c]), expected, f"inf glyph mismatch at ({r},{c})")

        # Footer divider at y=141 is COLOR_DARKGREY
        self.assertTrue(np.all(fb[141, :] == COLOR_DARKGREY))

    def test_fft_pure_tone_bin_and_caret_accuracy(self) -> None:
        # Pure 5000 Hz sine on range 4 (20 kHz span, Fs = 40000 Hz) -> exact bin k = 32
        self.sim.render_fft(
            range_idx=4,
            tones_hz_amp=[(5000.0, 0.85)],
            noise_amp=0.0,
            frames=2,
        )
        fb = self.sim.framebuffer_rgb565()

        # Header bar is COLOR_NAVY
        self.assertEqual(int(fb[0, 0]), COLOR_NAVY)
        # Top border y=20 darkgrey, axis y=136 lightgrey, footer divider y=149 darkgrey
        self.assertTrue(np.all(fb[20, :] == COLOR_DARKGREY))
        self.assertTrue(np.all(fb[136, :] == COLOR_LIGHTGREY))
        self.assertTrue(np.all(fb[149, :] == COLOR_DARKGREY))

        # Dominant peak caret sits at x=32, y=21..23 in COLOR_YELLOW
        self.assertEqual(int(fb[21, 31]), COLOR_YELLOW)
        self.assertEqual(int(fb[21, 32]), COLOR_YELLOW)
        self.assertEqual(int(fb[21, 33]), COLOR_YELLOW)
        self.assertEqual(int(fb[22, 32]), COLOR_YELLOW)
        self.assertEqual(int(fb[23, 32]), COLOR_YELLOW)

        # Bin 32 bar climbs through GREEN, YELLOW, and RED zones
        col32 = fb[24:136, 32]
        self.assertTrue(np.any(col32 == COLOR_GREEN))
        self.assertTrue(np.any(col32 == COLOR_YELLOW))
        self.assertTrue(np.any(col32 == COLOR_RED))

        # Quiet distant bins (x=90..115) are completely silent (black)
        self.assertTrue(np.all(fb[24:136, 90:115] == COLOR_BLACK))

        # Secondary action (2x click, FFT_USE_PGA == 0) cycles active pin (PA0 -> PA1) with zero OOB draws
        self.sim.render_fft(range_idx=4, tones_hz_amp=[(5000.0, 0.85)], noise_amp=0.0, frames=2, hold_mode=True)
        fb_pin = self.sim.framebuffer_rgb565()
        self.assertEqual(self.sim.lcd_oob_count(), 0)
        self.assertTrue(np.any(fb_pin[1:9, 72:126] == COLOR_GREEN))
        # Verify strict non-overlapping zones: header (0..9), readout (10..19), border (20),
        # axis (136), footer divider (149), footer text (151..158), bottom margin (159)
        self.assertTrue(np.all(fb_pin[19, :] == COLOR_BLACK))
        self.assertTrue(np.all(fb_pin[148, :] == COLOR_BLACK))
        self.assertTrue(np.all(fb_pin[159, :] == COLOR_BLACK))

    def test_oscilloscope_layout_trigger_and_hold(self) -> None:
        self.sim.render_scope(range_idx=3, freq_hz=1000.0, vpp_v=2.40, waveform="sine", frames=2)
        fb = self.sim.framebuffer_rgb565()
        self.assertEqual(fb.shape, (160, 128))
        self.assertEqual(self.sim.lcd_oob_count(), 0)

        # Header bar (y=0..9) is NAVY with CYAN "OSC", GREEN pin, and GREEN "TRG" badge
        self.assertEqual(int(fb[0, 0]), COLOR_NAVY)
        self.assertTrue(np.any(fb[1:9, 2:60] == COLOR_CYAN))
        self.assertTrue(np.any(fb[1:9, 74:122] == COLOR_GREEN))
        # Measurement line (y=11..18) has WHITE text and zero overlap with row 19 / border 20
        self.assertTrue(np.any(fb[11:19, 2:126] == COLOR_WHITE))
        self.assertTrue(np.all(fb[19, :] == COLOR_BLACK))
        self.assertTrue(np.all(fb[20, :] == COLOR_DARKGREY))
        # Waveform area (y=21..136) has GREEN connected trace & YELLOW left-edge trigger tick
        self.assertGreater(int(np.sum(fb[21:137, :] == COLOR_GREEN)), 120)
        self.assertTrue(np.any(fb[21:137, 0:3] == COLOR_YELLOW))
        # Axis line (y=137), footer divider (y=149), footer text (y=151..158), row 159 clean
        self.assertTrue(np.all(fb[137, :] == COLOR_LIGHTGREY))
        self.assertTrue(np.all(fb[148, :] == COLOR_BLACK))
        self.assertTrue(np.all(fb[149, :] == COLOR_DARKGREY))
        self.assertTrue(np.any(fb[151:159, 4:124] == COLOR_DARKGREY))
        self.assertTrue(np.all(fb[159, :] == COLOR_BLACK))

        # HOLD mode switches header badge to YELLOW
        self.sim.render_scope(range_idx=3, freq_hz=1000.0, vpp_v=2.40, hold_mode=True)
        fb_h = self.sim.framebuffer_rgb565()
        self.assertEqual(self.sim.lcd_oob_count(), 0)
        self.assertTrue(np.any(fb_h[1:9, 98:124] == COLOR_YELLOW))

    def test_tdr_open_short_matched_and_fast_layouts(self) -> None:
        # 1. OPEN cable fault (42.5m on range 1, VF=0.66, ZERO calibrated)
        self.sim.render_tdr(fault="open", distance_m=42.5, range_idx=1, vf_idx=0, zero_cal=True)
        fb = self.sim.framebuffer_rgb565()
        self.assertEqual(fb.shape, (160, 128))
        self.assertEqual(self.sim.lcd_oob_count(), 0)

        # Header (y=0..9): NAVY bg, CYAN title + Z badge, GREEN "COIL .66"
        self.assertEqual(int(fb[0, 0]), COLOR_NAVY)
        self.assertTrue(np.any(fb[1:9, 2:56] == COLOR_CYAN))
        self.assertTrue(np.any(fb[1:9, 68:118] == COLOR_GREEN))
        self.assertTrue(np.any(fb[1:9, 120:126] == COLOR_CYAN))
        # Status line (y=11..18): YELLOW "OPEN ...m ...ft" with zero leftover GREEN from ZEROED!
        self.assertTrue(np.any(fb[11:19, 2:120] == COLOR_YELLOW))
        self.assertFalse(np.any(fb[11:19, :] == COLOR_GREEN))
        # Live 2 px scan progress bar at y=19..20 completes in CYAN after sweep
        self.assertTrue(np.all(fb[19:21, :] == COLOR_CYAN))
        # Pulsing yellow activity spinner in header at x=58..63
        self.assertTrue(np.any(fb[1:9, 58:64] == COLOR_YELLOW))
        # Marker strip (y=21..23): CYAN t0 tick + YELLOW fault caret
        self.assertTrue(np.any(fb[21:24, 5:14] == COLOR_CYAN))
        self.assertTrue(np.any(fb[21:24, 20:50] == COLOR_YELLOW))
        # Graph area (y=24..135): GREEN trace + DARKCYAN 50% ref + YELLOW vertical dashed marker
        self.assertGreater(int(np.sum(fb[24:136, :] == COLOR_GREEN)), 120)
        self.assertTrue(np.any(fb[24:136, :] == COLOR_DARKCYAN))
        self.assertTrue(np.any(fb[24:136, 20:50] == COLOR_YELLOW))
        # Axis (y=136), footer divider (y=149), footer text (y=151..158), clean margins
        self.assertTrue(np.all(fb[136, :] == COLOR_LIGHTGREY))
        self.assertTrue(np.all(fb[148, :] == COLOR_BLACK))
        self.assertTrue(np.all(fb[149, :] == COLOR_DARKGREY))
        self.assertTrue(np.any(fb[151:159, 4:124] == COLOR_DARKGREY))
        self.assertTrue(np.all(fb[159, :] == COLOR_BLACK))

        # 2. SHORT cable fault (18.0m on 2x zoom range 0) -> RED status/caret + ORANGE trace
        self.sim.render_tdr(fault="short", distance_m=18.0, range_idx=0, vf_idx=0, zero_cal=True)
        fb_s = self.sim.framebuffer_rgb565()
        self.assertEqual(self.sim.lcd_oob_count(), 0)
        self.assertTrue(np.any(fb_s[11:19, 2:120] == COLOR_RED))
        self.assertTrue(np.any(fb_s[21:24, 20:70] == COLOR_RED))
        self.assertGreater(int(np.sum(fb_s[24:136, :] == COLOR_ORANGE)), 120)

        # 3. MATCHED load -> CYAN status line, no fault caret in y=21..23
        self.sim.render_tdr(fault="matched", range_idx=1, vf_idx=0, zero_cal=True)
        fb_m = self.sim.framebuffer_rgb565()
        self.assertEqual(self.sim.lcd_oob_count(), 0)
        self.assertTrue(np.any(fb_m[11:19, 2:120] == COLOR_CYAN))
        self.assertFalse(np.any(fb_m[21:24, :] == COLOR_YELLOW))
        self.assertFalse(np.any(fb_m[21:24, :] == COLOR_RED))

        # 4. FAST (PA4->PA0) mode -> YELLOW header indicator ("PA4  .70")
        self.sim.render_tdr(fault="open", distance_m=28.0, range_idx=0, vf_idx=1, fast_mode=True)
        fb_f = self.sim.framebuffer_rgb565()
        self.assertEqual(self.sim.lcd_oob_count(), 0)
        self.assertTrue(np.any(fb_f[1:9, 68:118] == COLOR_YELLOW))

    def test_fft_compile_time_pga_and_pin_override(self) -> None:
        sim_pga = sim_mod.RazScreenSimulator(
            extra_cflags=["-DFFT_USE_PGA=1", "-DFFT_INPUT_PIN_SELECT=FFT_INPUT_PA1"]
        )
        sim_pga.render_fft(range_idx=4, pga_steps=2)
        fb_pga = sim_pga.framebuffer_rgb565()
        # With FFT_USE_PGA=1, header right side ("PA1 x4") is COLOR_YELLOW
        self.assertTrue(np.any(fb_pga[1:9, 74:120] == COLOR_YELLOW))

    def test_serial_rpc_commands_and_drawing(self) -> None:
        self.sim.render_serial_terminal(
            commands=[
                "!PING",
                "!CLR 0000",
                "!RECT 10 20 30 40 F800",
                "!TXT 12 24 1 FFFF F800 OK",
            ]
        )
        tx_log = self.sim.lib.sim_srpc_get_tx_log().decode("ascii", errors="replace")
        self.assertIn("OK PONG", tx_log)

        fb = self.sim.framebuffer_rgb565()
        # Inside !RECT 10 20 30 40 F800 (away from text) is pure COLOR_RED
        self.assertTrue(np.all(fb[40:60, 10:40] == COLOR_RED))
        # Outside rectangle is COLOR_BLACK
        self.assertEqual(int(fb[19, 10]), COLOR_BLACK)
        self.assertEqual(int(fb[20, 9]), COLOR_BLACK)

    def test_serial_boot_waiting_and_staging_progress(self) -> None:
        self.sim.render_serial_boot(waiting_only=True)
        fb_wait = self.sim.framebuffer_rgb565()
        # Yellow header bar y=0..10
        self.assertEqual(int(fb_wait[0, 0]), COLOR_YELLOW)
        # Progress bar interior (y=97..106, x=5..122) is completely black while waiting
        self.assertTrue(np.all(fb_wait[97:107, 5:123] == COLOR_BLACK))

        # Staging at ~65% fills roughly 65% of the 118 px interior with COLOR_GREEN
        self.sim.render_serial_boot(progress_pct=65)
        fb_prog = self.sim.framebuffer_rgb565()
        green_cols = int(np.sum(fb_prog[100, 5:123] == COLOR_GREEN))
        self.assertGreaterEqual(green_cols, 70)
        self.assertLessEqual(green_cols, 85)

    def test_gallery_streams_real_flash_artwork(self) -> None:
        self.assertTrue(self.sim.flash_loaded, "Expected stock 4 MB XD0011 flash dump to auto-load")
        self.sim.render_gallery(entry_index=0)
        fb0 = self.sim.framebuffer_rgb565()
        self.sim.render_gallery(entry_index=1)
        fb1 = self.sim.framebuffer_rgb565()

        # Both frames have substantial colorful non-black artwork and differ from each other
        self.assertGreater(int(np.sum(fb0 != COLOR_BLACK)), 4000)
        self.assertGreater(int(np.sum(fb1 != COLOR_BLACK)), 4000)
        self.assertGreater(int(np.sum(fb0 != fb1)), 1500)

    def test_source_code_change_reflected_on_screen(self) -> None:
        """Prove that editing firmware C source immediately changes rendered screen pixels."""
        orig_fw = sim_mod._repo_root() / "Firmware" / "keil-mdk"
        with tempfile.TemporaryDirectory(prefix="raz_sim_src_test_") as tmp:
            tmp_fw = Path(tmp) / "keil-mdk"
            shutil.copytree(orig_fw / "inc", tmp_fw / "inc")
            shutil.copytree(orig_fw / "src", tmp_fw / "src")

            # Modify settings.c header bar color from COLOR_CYAN -> COLOR_MAGENTA
            settings_c = tmp_fw / "src" / "settings.c"
            text = settings_c.read_text()
            self.assertIn("LCD_FillRect(0U, 0U, NV3029_WIDTH, 9U, COLOR_CYAN);", text)
            settings_c.write_text(
                text.replace(
                    "LCD_FillRect(0U, 0U, NV3029_WIDTH, 9U, COLOR_CYAN);",
                    "LCD_FillRect(0U, 0U, NV3029_WIDTH, 9U, COLOR_MAGENTA);",
                    1,
                )
            )

            sim_modded = sim_mod.RazScreenSimulator(fw_dir=tmp_fw)
            sim_modded.render_settings()
            fb = sim_modded.framebuffer_rgb565()

            # Top-left header bar pixel must now be COLOR_MAGENTA instead of COLOR_CYAN!
            self.assertEqual(int(fb[0, 0]), COLOR_MAGENTA)
            self.assertEqual(int(fb[4, 10]), COLOR_MAGENTA)


if __name__ == "__main__":
    unittest.main(verbosity=2)
