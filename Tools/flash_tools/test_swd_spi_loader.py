#!/usr/bin/env python3
"""
Host verification suite for the ESP32-C6 Dedicated GPIO SWD engine &
N32G031K8 High-Speed SRAM SPI Flash Loader (v2 / "RAZ2").

Verifies:
  1. SRAM loader binary size (<= 1280 B), zero overlap across the 8 KB SRAM map
     (0x20000000..0x20001FFF), stack headroom (>= 2048 B), and byte-for-byte
     identity between sram_loader.bin and n32_sram_loader_bin.h.
  2. ESP32-C6 Dedicated GPIO API usage and clean UART/1-Wire handoff
     (dedic_gpio_del_bundle called before UART/float muxing) in n32_swd_bridge.h.
  3. 64 KB Block Erase (0xD8) vs 4 KB Sector Erase (0x20) safety planner —
     explicitly proving 0x3FF000 (SET1/SNK1) is NEVER erased by 0xD8 when
     preserve_settings=true.
  4. 1 KB (0x400) TAR auto-increment boundary chunking and ping-pong double
     buffering (BufA / BufB alternation, partial tails, all-0xFF skipping, and
     zero write-after-in-flight hazards).
"""

from __future__ import annotations

import re
import unittest
from pathlib import Path
from typing import List, Tuple


SCRIPT_DIR = Path(__file__).resolve().parent
REPO_ROOT = SCRIPT_DIR.parent.parent
ESP32_DIR = REPO_ROOT / "Tools" / "esp32"
COMPONENTS_DIR = ESP32_DIR / "esphome" / "components"
LOADER_DIR = ESP32_DIR / "sram_loader"

BRIDGE_HDR = COMPONENTS_DIR / "n32_swd_bridge.h"
LOADER_HDR = COMPONENTS_DIR / "n32_sram_loader_bin.h"
LOADER_BIN = LOADER_DIR / "sram_loader.bin"
BRIDGE_YAML = ESP32_DIR / "esphome" / "n32-swd-bridge.yaml"

FLASH_TOTAL = 0x400000
BLOCK_64K = 0x10000
SECTOR_4K = 0x1000
PRESERVED_BLOCK_ADDR = 0x3F0000
SETTINGS_SECTOR_ADDR = 0x3FF000


def parse_loader_header(path: Path) -> Tuple[dict, bytes]:
    src = path.read_text(encoding="utf-8")
    consts = {}
    for m in re.finditer(r"static\s+constexpr\s+uint32_t\s+(SRAM_LOADER_V2_\w+)\s*=\s*(0x[0-9A-Fa-f]+|\d+)UL?;", src):
        consts[m.group(1)] = int(m.group(2), 0)

    arr_m = re.search(r"static\s+const\s+uint8_t\s+SRAM_LOADER_CODE\[\d+\]\s*=\s*\{(.*?)\};", src, re.DOTALL)
    if not arr_m:
        raise AssertionError(f"SRAM_LOADER_CODE array not found in {path}")
    hex_bytes = re.findall(r"0x([0-9A-Fa-f]{2})", arr_m.group(1))
    return consts, bytes(int(h, 16) for h in hex_bytes)


def can_use_64k_erase(block_addr: int, region_end: int, preserve_settings: bool) -> bool:
    """Exact mirror of n32_swd::spi_can_use_64k_erase() in n32_swd_bridge.h."""
    if (block_addr & (BLOCK_64K - 1)) != 0:
        return False
    if block_addr < 0 or block_addr >= FLASH_TOTAL:
        return False
    if block_addr + BLOCK_64K > region_end:
        return False
    if preserve_settings and block_addr == PRESERVED_BLOCK_ADDR:
        return False
    return True


def plan_erases(region_start: int, region_end: int, preserve_settings: bool) -> List[Tuple[str, int]]:
    """Plan 0xD8 (64 KB) and 0x20 (4 KB) erases across a 4 KB-aligned region."""
    assert (region_start & 0xFFF) == 0 and (region_end & 0xFFF) == 0
    ops: List[Tuple[str, int]] = []
    addr = region_start
    while addr < region_end:
        if can_use_64k_erase(addr, region_end, preserve_settings):
            ops.append(("0xD8_64K", addr))
            addr += BLOCK_64K
        else:
            if preserve_settings and addr == SETTINGS_SECTOR_ADDR:
                addr += SECTOR_4K
                continue
            ops.append(("0x20_4K", addr))
            addr += SECTOR_4K
    return ops


def tar_1kb_chunks(addr: int, length: int) -> List[Tuple[int, int]]:
    """Exact mirror of 1 KB (0x400) TAR auto-increment chunking in swd_read_block/swd_write_block."""
    chunks: List[Tuple[int, int]] = []
    offset = 0
    # Unaligned leading bytes (handled via 8-bit transfers)
    while offset < length and ((addr + offset) & 3) != 0:
        chunks.append((addr + offset, 1))
        offset += 1
    # 32-bit auto-increment chunks bounded by 1 KB (0x400) TAR wrap boundary
    while offset + 4 <= length:
        cur_addr = addr + offset
        rem_in_page = 0x400 - (cur_addr & 0x3FF)
        rem_total = (length - offset) & ~3
        chunk_bytes = min(rem_total, rem_in_page)
        chunks.append((cur_addr, chunk_bytes))
        offset += chunk_bytes
    # Unaligned trailing bytes
    while offset < length:
        chunks.append((addr + offset, 1))
        offset += 1
    return chunks


def simulate_pingpong_program(
    spi_addr: int,
    payload: bytes,
    buf_a: int = 0x20000600,
    buf_b: int = 0x20000E00,
    buf_size: int = 2048,
) -> Tuple[bytearray, List[Tuple[str, int, int, int]]]:
    """
    Simulate spi_flash_program_pingpong() and assert zero hazard on in-flight SRAM buffer.
    Returns (simulated_flash_slice, trace_of_ops).
    """
    flash = bytearray([0xFF] * len(payload))
    sram = {buf_a: bytearray(buf_size), buf_b: bytearray(buf_size)}
    trace: List[Tuple[str, int, int, int]] = []

    off = 0
    cur_buf, nxt_buf = buf_a, buf_b
    inflight = None  # (spi_off, buf_addr, chunk_len)

    while off < len(payload):
        chunk = min(buf_size, len(payload) - off)
        slice_bytes = payload[off : off + chunk]

        if all(b == 0xFF for b in slice_bytes):
            trace.append(("SKIP_FF", spi_addr + off, 0, chunk))
            off += chunk
            continue

        # Hazard check: NEVER overwrite a buffer currently being programmed by N32G031!
        if inflight is not None:
            assert cur_buf != inflight[1], f"Ping-pong hazard: uploading to in-flight buffer 0x{cur_buf:08X}!"

        sram[cur_buf][:chunk] = slice_bytes
        trace.append(("SWD_UPLOAD", spi_addr + off, cur_buf, chunk))

        if inflight is not None:
            in_off, in_buf, in_len = inflight
            flash[in_off : in_off + in_len] = sram[in_buf][:in_len]
            trace.append(("WAIT_DONE", spi_addr + in_off, in_buf, in_len))
            inflight = None

        trace.append(("START_PROG", spi_addr + off, cur_buf, chunk))
        inflight = (off, cur_buf, chunk)
        off += chunk
        cur_buf, nxt_buf = nxt_buf, cur_buf

    if inflight is not None:
        in_off, in_buf, in_len = inflight
        flash[in_off : in_off + in_len] = sram[in_buf][:in_len]
        trace.append(("WAIT_DONE", spi_addr + in_off, in_buf, in_len))

    return flash, trace


class TestSwdAndSpiLoader(unittest.TestCase):
    def test_01_loader_binary_matches_header_and_sram_map(self) -> None:
        self.assertTrue(LOADER_HDR.is_file(), f"Missing {LOADER_HDR}")
        self.assertTrue(LOADER_BIN.is_file(), f"Missing {LOADER_BIN}")

        consts, hdr_bytes = parse_loader_header(LOADER_HDR)
        bin_bytes = LOADER_BIN.read_bytes()

        # Byte-for-byte identity
        self.assertEqual(hdr_bytes, bin_bytes, "n32_sram_loader_bin.h does not match sram_loader.bin!")

        # Exact 8 KB SRAM map checks (0x20000000 .. 0x20001FFF)
        code_addr = consts["SRAM_LOADER_V2_CODE_ADDR"]
        code_max = consts["SRAM_LOADER_V2_CODE_MAX"]
        mb_addr = consts["SRAM_LOADER_V2_MB_ADDR"]
        bufa = consts["SRAM_LOADER_V2_BUFA_ADDR"]
        bufb = consts["SRAM_LOADER_V2_BUFB_ADDR"]
        buf_sz = consts["SRAM_LOADER_V2_BUF_SIZE"]
        stack_top = consts["SRAM_LOADER_V2_STACK_TOP"]
        magic = consts["SRAM_LOADER_V2_MAGIC"]

        self.assertEqual(code_addr, 0x20000000)
        self.assertEqual(code_max, 1280)
        self.assertEqual(mb_addr, 0x20000500)
        self.assertEqual(bufa, 0x20000600)
        self.assertEqual(bufb, 0x20000E00)
        self.assertEqual(buf_sz, 2048)
        self.assertEqual(stack_top, 0x20002000)
        self.assertEqual(magic, 0x52415A32)  # "RAZ2"

        # Binary fits cleanly inside code region
        self.assertGreater(len(bin_bytes), 256)
        self.assertLessEqual(len(bin_bytes), code_max)

        # Strict non-overlap & stack headroom >= 2048 B
        self.assertLessEqual(code_addr + len(bin_bytes), mb_addr)
        self.assertLessEqual(mb_addr + 32, bufa)
        self.assertEqual(bufa + buf_sz, bufb)
        stack_bytes = stack_top - (bufb + buf_sz)
        self.assertGreaterEqual(stack_bytes, 2048, f"Loader stack margin too small: {stack_bytes} B")

    def test_02_bridge_and_yaml_dedicated_gpio_and_handoff(self) -> None:
        bridge = BRIDGE_HDR.read_text(encoding="utf-8")
        yaml_txt = BRIDGE_YAML.read_text(encoding="utf-8")

        self.assertIn('#include "n32_sram_loader_bin.h"', bridge)
        self.assertIn("components/n32_sram_loader_bin.h", yaml_txt)
        self.assertIn("SWD Clock Speed", yaml_txt)

        # Verify both default-to-legacy flags and exact 156-byte legacy loader
        self.assertRegex(bridge, r"swd_use_dedic_gpio\s*=\s*false\s*;")
        self.assertRegex(bridge, r"spi_use_fast_loader\s*=\s*false\s*;")

        leg_m = re.search(
            r"static\s+const\s+uint16_t\s+SPI_SRAM_LOADER_LEGACY\[78\]\s*=\s*\{(.*?)\};",
            bridge,
            re.DOTALL,
        )
        self.assertIsNotNone(leg_m, "Missing restored 156-byte SPI_SRAM_LOADER_LEGACY[78] array")
        leg_body = re.sub(r"//.*", "", leg_m.group(1))
        leg_words = [int(h, 16) for h in re.findall(r"0x([0-9A-Fa-f]{4})", leg_body)]
        self.assertEqual(len(leg_words), 78)
        # Verify key header/literal-pool words of the proven 156-byte Thumb-1 stub
        self.assertEqual(leg_words[0], 0x4C23)
        self.assertEqual(leg_words[-6:], [0x0400, 0x2000, 0x3000, 0x4000, 0xAAAA, 0x0000])

        # Verify swd_pins_init() skips dedic_gpio allocation when !swd_use_dedic_gpio
        m_init = re.search(r"inline void swd_pins_init\(\)\s*\{(.*?)\n\}\n", bridge, re.DOTALL)
        self.assertIsNotNone(m_init)
        self.assertIn("if (!swd_use_dedic_gpio)", m_init.group(1))
        self.assertIn("swd_pins_init_legacy();", m_init.group(1))

        # Verify YAML exposes both HA switches defaulting OFF
        self.assertIn("SWD Dedicated GPIO Mode", yaml_txt)
        self.assertIn("SPI Fast Ping-Pong Loader", yaml_txt)
        self.assertIn("restore_mode: ALWAYS_OFF", yaml_txt)

        # Verify ESP32-C6 Dedicated GPIO oen_sel=1 fix, GPIO.enable_w1ts/w1tc turnaround, and loopback check
        for tok in [
            "func_out_sel_cfg[(uint32_t)pin_swclk].oen_sel = 1",
            "func_out_sel_cfg[(uint32_t)pin_swdio].oen_sel = 1",
            "GPIO.enable_w1ts.val",
            "GPIO.enable_w1tc.val",
            "dedic_gpio_get_out_mask",
            "dedic_gpio_get_in_mask",
            "swd_run_dedic_loopback_check",
            "clk_out_sel",
            "dio_out_sel",
        ]:
            self.assertIn(tok, bridge, f"n32_swd_bridge.h missing ESP32-C6 dedic_gpio fix token: {tok}")

        # Dedicated GPIO APIs, fallback guard & SWD probe endpoints
        for tok in [
            "SOC_DEDICATED_GPIO_SUPPORTED",
            '#include "driver/dedic_gpio.h"',
            '#include "hal/dedic_gpio_cpu_ll.h"',
            "dedic_gpio_new_bundle",
            "dedic_gpio_del_bundle",
            "dedic_gpio_cpu_ll_write_mask",
            "dedic_gpio_cpu_ll_read_in",
            "SWD_SPEED_500K",
            "SWD_SPEED_2M",
            "SWD_SPEED_4M",
            "SWD_SPEED_8M",
            "swd_try_stepup_speed",
            "swd_set_backend",
            "spi_set_fast_loader",
            "swd_run_probe",
            "spi_legacy_loader_boot",
            "spi_v2_loader_boot",
            "spi_can_use_64k_erase",
            "spi_flash_erase_64k",
            "spi_flash_program_pingpong",
            "/api/swd_speed",
            "/api/swd_backend",
            "/api/spi_loader",
            "/api/swd_config",
            "/api/swd_probe",
            "/api/swd_diag",
            "/api/spi_erase_64k",
        ]:
            self.assertIn(tok, bridge, f"n32_swd_bridge.h missing {tok}")

        # Verify swd_dedic_deinit() is invoked inside bridge_set_mode() and bridge_force_swd_release()
        m_set = re.search(r"inline void bridge_set_mode\(.*?\n\}\n", bridge, re.DOTALL)
        self.assertIsNotNone(m_set)
        self.assertIn("swd_dedic_deinit()", m_set.group(0))
        self.assertIn("swd_pins_init()", m_set.group(0))

        m_force = re.search(r"inline bool bridge_force_swd_release\(.*?\n\}\n", bridge, re.DOTALL)
        self.assertIsNotNone(m_force)
        self.assertIn("swd_dedic_deinit()", m_force.group(0))

    def test_03_64k_vs_4k_erase_safety_preserves_0x3ff000(self) -> None:
        # Full 4 MB flash with preserve_settings=True
        ops = plan_erases(0x000000, FLASH_TOTAL, preserve_settings=True)
        d8_addrs = [a for op, a in ops if op == "0xD8_64K"]
        s20_addrs = [a for op, a in ops if op == "0x20_4K"]

        # 0x000000..0x3E0000 (63 blocks) use fast 64 KB 0xD8 erase
        self.assertEqual(len(d8_addrs), 63)
        self.assertEqual(d8_addrs[0], 0x000000)
        self.assertEqual(d8_addrs[-1], 0x3E0000)
        # 0x3F0000 MUST NEVER be erased via 0xD8 when preserve_settings=True
        self.assertNotIn(PRESERVED_BLOCK_ADDR, d8_addrs)
        # 0x3F0000..0x3FE000 (15 sectors) fall back to 4 KB 0x20 erase; 0x3FF000 is untouched
        self.assertEqual(len(s20_addrs), 15)
        self.assertEqual(s20_addrs[0], 0x3F0000)
        self.assertEqual(s20_addrs[-1], 0x3FE000)
        self.assertNotIn(SETTINGS_SECTOR_ADDR, s20_addrs)

        # Simulate actual flash bytes to prove SET1/SNK1 at 0x3FF000 survive intact
        sim_flash = bytearray([0xAA] * FLASH_TOTAL)
        sim_flash[SETTINGS_SECTOR_ADDR : SETTINGS_SECTOR_ADDR + 4] = b"SET1"
        sim_flash[SETTINGS_SECTOR_ADDR + 0x800 : SETTINGS_SECTOR_ADDR + 0x804] = b"SNK1"
        for op, addr in ops:
            sz = BLOCK_64K if op == "0xD8_64K" else SECTOR_4K
            sim_flash[addr : addr + sz] = b"\xFF" * sz
        self.assertEqual(sim_flash[SETTINGS_SECTOR_ADDR : SETTINGS_SECTOR_ADDR + 4], b"SET1")
        self.assertEqual(sim_flash[SETTINGS_SECTOR_ADDR + 0x800 : SETTINGS_SECTOR_ADDR + 0x804], b"SNK1")
        self.assertTrue(all(b == 0xFF for b in sim_flash[:SETTINGS_SECTOR_ADDR]))

        # Unaligned or partial block must fall back to 4 KB 0x20
        self.assertFalse(can_use_64k_erase(0x001000, FLASH_TOTAL, True))
        self.assertFalse(can_use_64k_erase(0x000000, 0x008000, True))
        # When preserve_settings=False, 0x3F0000 IS allowed for full 4 MB overwrite
        self.assertTrue(can_use_64k_erase(PRESERVED_BLOCK_ADDR, FLASH_TOTAL, False))

    def test_04_tar_1kb_boundary_chunking(self) -> None:
        # Aligned 2048 B buffer at 0x20000600 -> crosses 0x20000800 & 0x20000C00
        c = tar_1kb_chunks(0x20000600, 2048)
        self.assertEqual(c, [(0x20000600, 512), (0x20000800, 1024), (0x20000C00, 512)])
        # Verify NO 32-bit chunk ever crosses a 1 KB (0x400) TAR boundary
        for base, sz in c:
            self.assertEqual(base >> 10, (base + sz - 1) >> 10)
        self.assertEqual(sum(sz for _, sz in c), 2048)

        # Unaligned start + unaligned tail across 1 KB boundary
        c2 = tar_1kb_chunks(0x200003FD, 1033)
        self.assertEqual(sum(sz for _, sz in c2), 1033)
        for base, sz in c2:
            if sz >= 4:
                self.assertEqual(base & 3, 0)
                self.assertEqual(base >> 10, (base + sz - 1) >> 10)

    def test_05_pingpong_double_buffer_alternation_and_skip_ff(self) -> None:
        # 16 KB batch: chunk0=data, chunk1=all-0xFF (skipped), chunk2..6=data, chunk7=partial 777 B
        chunks = [
            bytes([0x11] * 2048),
            bytes([0xFF] * 2048),
            bytes([0x22] * 2048),
            bytes([0x33] * 2048),
            bytes([0x44] * 2048),
            bytes([0xFF] * 2048),
            bytes([0x55] * 2048),
            bytes([0x66] * 777),
        ]
        payload = b"".join(chunks)
        out_flash, trace = simulate_pingpong_program(0x010000, payload)

        # Exact byte-for-byte match
        self.assertEqual(bytes(out_flash), payload)

        # Exactly 2 skipped all-0xFF chunks and 6 uploaded/programmed chunks
        skips = [t for t in trace if t[0] == "SKIP_FF"]
        uploads = [t for t in trace if t[0] == "SWD_UPLOAD"]
        starts = [t for t in trace if t[0] == "START_PROG"]
        waits = [t for t in trace if t[0] == "WAIT_DONE"]
        self.assertEqual(len(skips), 2)
        self.assertEqual(len(uploads), 6)
        self.assertEqual(len(starts), 6)
        self.assertEqual(len(waits), 6)

        # Buffers strictly alternate BufA -> BufB -> BufA -> BufB ...
        expected_bufs = [0x20000600, 0x20000E00, 0x20000600, 0x20000E00, 0x20000600, 0x20000E00]
        self.assertEqual([t[2] for t in uploads], expected_bufs)
        self.assertEqual(uploads[-1][3], 777)  # Partial last chunk preserved


if __name__ == "__main__":
    unittest.main(verbosity=2)
