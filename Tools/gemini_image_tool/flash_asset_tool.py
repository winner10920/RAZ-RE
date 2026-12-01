#!/usr/bin/env python3
"""
SPI Flash RGB565 (Big-Endian) Auto-Analyzer, Extractor & Injector.

Subcommands:
  scan-fw    <mcu.bin> <flash.bin> -o <out_dir>   # Exact extraction via MCU descriptor tables
  scan-blind <flash.bin>           -o <out_dir>   # Blind autocorrelation scan on raw SPI flash
  inject     <flash.bin> <manifest.json> -o <new_flash.bin>  # Re-pack edited PNGs into flash
"""

import argparse
import json
import struct
from pathlib import Path

import numpy as np
from PIL import Image


# ---------- RGB565 (Big-Endian) Codec ----------

def decode_rgb565_be(raw: bytes, w: int, h: int) -> Image.Image:
    px = np.frombuffer(raw[: w * h * 2], dtype=">u2").reshape((h, w))
    r = (((px >> 11) & 0x1F) * 255 + 15) // 31
    g = (((px >> 5) & 0x3F) * 255 + 31) // 63
    b = ((px & 0x1F) * 255 + 15) // 31
    rgb = np.stack([r, g, b], axis=-1).astype(np.uint8)
    return Image.fromarray(rgb, mode="RGB")


def encode_rgb565_be(img: Image.Image, w: int, h: int) -> bytes:
    img = img.convert("RGB")
    if img.size != (w, h):
        img = img.resize((w, h), Image.Resampling.LANCZOS)
    arr = np.asarray(img, dtype=np.uint16)
    r5 = (arr[:, :, 0] >> 3) & 0x1F
    g6 = (arr[:, :, 1] >> 2) & 0x3F
    b5 = (arr[:, :, 2] >> 3) & 0x1F
    px = (r5 << 11) | (g6 << 5) | b5
    return px.astype(">u2").tobytes()


def bytes_to_luma(raw: bytes) -> np.ndarray:
    px = np.frombuffer(raw[: (len(raw) // 2) * 2], dtype=">u2")
    r = ((px >> 11) & 0x1F).astype(np.float32) * (255.0 / 31.0)
    g = ((px >> 5) & 0x3F).astype(np.float32) * (255.0 / 63.0)
    b = (px & 0x1F).astype(np.float32) * (255.0 / 31.0)
    return 0.299 * r + 0.587 * g + 0.114 * b


# ---------- Method 1: Exact MCU Descriptor Table Scanner ----------

def scan_mcu_tables(mcu_bytes: bytes, flash_size: int):
    """
    Finds arrays of packed 8-byte {uint16 w, uint16 h, uint32 spi_addr} structs
    inside an ARM Cortex-M firmware binary.
    """
    found = []
    seen = set()
    n = len(mcu_bytes)
    i = 0

    while i + 16 <= n:
        w, h, addr = struct.unpack_from("<HHI", mcu_bytes, i)
        size = w * h * 2

        if 8 <= w <= 160 and 8 <= h <= 160 and size > 0 and addr + size <= flash_size:
            # Check if followed by at least one consecutive valid descriptor
            run = [(w, h, addr, size)]
            j = i + 8
            while j + 8 <= n:
                nw, nh, naddr = struct.unpack_from("<HHI", mcu_bytes, j)
                nsize = nw * nh * 2
                prev_w, prev_h, prev_addr, prev_size = run[-1]
                # Consecutive back-to-back or strictly monotonic within flash
                if (
                    8 <= nw <= 160
                    and 8 <= nh <= 160
                    and naddr + nsize <= flash_size
                    and (naddr == prev_addr + prev_size or (naddr > prev_addr and nw == prev_w and nh == prev_h))
                ):
                    run.append((nw, nh, naddr, nsize))
                    j += 8
                else:
                    break

            if len(run) >= 2:
                table_base = i
                for k, (rw, rh, raddr, rsize) in enumerate(run):
                    key = (raddr, rw, rh)
                    if key not in seen:
                        seen.add(key)
                        found.append({
                            "offset": raddr,
                            "length": rsize,
                            "w": rw,
                            "h": rh,
                            "category": f"FW_Table_0x{table_base:04X}_{k}",
                        })
                i = j
                continue
        i += 2

    found.sort(key=lambda e: e["offset"])
    return found


# ---------- Method 2: Blind Raw Flash Autocorrelation Scanner ----------

def detect_width(raw: bytes, min_w: int = 10, max_w: int = 160):
    """Estimate image row width W (in pixels) via horizontal-gradient autocorrelation."""
    y = bytes_to_luma(raw)
    if len(y) < max_w * 4 or np.std(y) < 2.0:
        return None, 0.0

    dx = np.diff(y)
    dx -= dx.mean()
    if np.linalg.norm(dx) < 1e-3:
        return None, 0.0

    # Fast autocorrelation via FFT
    n = 1 << (len(dx) * 2 - 1).bit_length()
    fft = np.fft.rfft(dx, n=n)
    ac = np.fft.irfft(fft * np.conj(fft), n=n)[: max_w + 2]
    ac /= ac[0] + 1e-9

    # Find local peaks in [min_w..max_w]
    scores = ac[min_w : max_w + 1]
    best_val = float(np.max(scores))
    if best_val < 0.20:
        return None, best_val

    # Pick the smallest local peak >= 80% of global max (avoids locking onto 2W/3W)
    for w in range(min_w, max_w + 1):
        val = ac[w]
        if val >= 0.80 * best_val and val >= ac[w - 1] and val >= ac[w + 1]:
            return w, float(val)

    return int(np.argmax(scores) + min_w), best_val


def detect_animation_height(raw: bytes, w: int, min_h: int = 12, max_h: int = 160):
    """If a region contains repeated animation frames of width W, find frame height H."""
    y = bytes_to_luma(raw)
    num_rows = len(y) // w
    if num_rows < min_h * 2:
        return None

    rows = y[: num_rows * w].reshape((num_rows, w))
    max_test_h = min(max_h, num_rows // 2)

    best_h = None
    best_corr = 0.0
    for h in range(min_h, max_test_h + 1):
        a = rows[:-h].ravel()
        b = rows[h:].ravel()
        a_std = a - a.mean()
        b_std = b - b.mean()
        denom = float(np.linalg.norm(a_std) * np.linalg.norm(b_std))
        if denom < 1e-6:
            continue
        corr = float(np.dot(a_std, b_std) / denom)
        if corr > best_corr:
            best_corr = corr
            best_h = h

    # Threshold 0.72 strongly indicates consecutive animation frames
    if best_h is not None and best_corr >= 0.72:
        return best_h
    return None


def is_erased(chunk: bytes) -> bool:
    arr = np.frombuffer(chunk, dtype=np.uint8)
    return float(np.mean((arr == 0xFF) | (arr == 0x00))) > 0.98


def scan_blind(flash_bytes: bytes, chunk_size: int = 4096):
    # Check for 8-byte ASCII magic header (e.g., "XD0011V5")
    start_off = 0
    header = flash_bytes[:8]
    if all(0x20 <= b <= 0x7E for b in header):
        print(f"[+] Detected 8-byte ASCII header: {header.decode('ascii')!r} -> starting at 0x00008")
        start_off = 8

    # 1. Classify chunks by estimated width W
    segments = []
    pos = start_off
    flash_len = len(flash_bytes)

    while pos + chunk_size <= flash_len:
        chunk = flash_bytes[pos : pos + chunk_size]
        if is_erased(chunk):
            pos += chunk_size
            continue

        w, conf = detect_width(chunk)
        if w is not None:
            if segments and segments[-1]["w"] == w and segments[-1]["end"] == pos:
                segments[-1]["end"] = pos + chunk_size
            else:
                segments.append({"start": pos, "end": pos + chunk_size, "w": w, "conf": conf})
        pos += chunk_size

    # 2. Split segments into frames/assets
    assets = []
    for seg_idx, seg in enumerate(segments):
        s, e, w = seg["start"], seg["end"], seg["w"]
        region = flash_bytes[s:e]
        anim_h = detect_animation_height(region, w)

        if anim_h:
            frame_bytes = w * anim_h * 2
            n_frames = (e - s) // frame_bytes
            for f in range(n_frames):
                assets.append({
                    "offset": s + f * frame_bytes,
                    "length": frame_bytes,
                    "w": w,
                    "h": anim_h,
                    "category": f"AutoAnim_{seg_idx}_{w}x{anim_h}_f{f}",
                })
        else:
            # Cap single static preview height at 160 px
            h = min(160, (e - s) // (w * 2))
            if h >= 8:
                assets.append({
                    "offset": s,
                    "length": w * h * 2,
                    "w": w,
                    "h": h,
                    "category": f"AutoImg_{seg_idx}_{w}x{h}",
                })

    return assets


# ---------- Export & Re-Injection ----------

def export_assets(flash_bytes: bytes, assets: list, out_dir: Path):
    out_dir.mkdir(parents=True, exist_ok=True)
    manifest = []
    vscode_lines = ["const map = ["]

    for idx, a in enumerate(assets):
        off, w, h = a["offset"], a["w"], a["h"]
        length = w * h * 2
        if off + length > len(flash_bytes):
            continue

        fname = f"{idx:03d}_0x{off:06X}_{w}x{h}_{a['category']}.png"
        img = decode_rgb565_be(flash_bytes[off : off + length], w, h)
        img.save(out_dir / fname)

        entry = {
            "idx": idx,
            "file": fname,
            "offset": f"0x{off:06X}",
            "length": f"0x{length:04X}",
            "w": w,
            "h": h,
            "category": a["category"],
        }
        manifest.append(entry)
        vscode_lines.append(
            f"  {{ idx:{idx}, offset:0x{off:05X}, length:0x{length:04X}, w:{w}, h:{h}, category:'{a['category']}' }},"
        )

    vscode_lines.append("];")
    (out_dir / "manifest.json").write_text(json.dumps(manifest, indent=2))
    (out_dir / "vscode_map.js").write_text("\n".join(vscode_lines))
    print(f"[+] Exported {len(manifest)} PNGs + manifest.json + vscode_map.js -> {out_dir}")


def inject_assets(flash_bytes: bytearray, manifest_path: Path, out_bin: Path):
    manifest = json.loads(manifest_path.read_text())
    base_dir = manifest_path.parent
    patched = 0

    for entry in manifest:
        img_path = base_dir / entry["file"]
        if not img_path.exists():
            continue
        off = int(entry["offset"], 16)
        w, h = int(entry["w"]), int(entry["h"])
        raw = encode_rgb565_be(Image.open(img_path), w, h)
        flash_bytes[off : off + len(raw)] = raw
        patched += 1

    out_bin.write_bytes(flash_bytes)
    print(f"[+] Patched {patched} images into {out_bin} ({len(flash_bytes)} bytes)")


def main():
    p = argparse.ArgumentParser(description="SPI Flash RGB565 Auto-Detector & Editor")
    sub = p.add_subparsers(dest="cmd", required=True)

    p_fw = sub.add_parser("scan-fw", help="Extract exact image tables from MCU firmware + SPI flash")
    p_fw.add_argument("mcu_bin", type=Path)
    p_fw.add_argument("flash_bin", type=Path)
    p_fw.add_argument("-o", "--out", type=Path, default=Path("extracted_fw"))

    p_bl = sub.add_parser("scan-blind", help="Blindly detect RGB565 images from raw SPI flash")
    p_bl.add_argument("flash_bin", type=Path)
    p_bl.add_argument("-o", "--out", type=Path, default=Path("extracted_blind"))

    p_in = sub.add_parser("inject", help="Re-pack edited PNGs from manifest.json into a new flash binary")
    p_in.add_argument("flash_bin", type=Path)
    p_in.add_argument("manifest", type=Path)
    p_in.add_argument("-o", "--out", type=Path, default=Path("flash_patched.bin"))

    args = p.parse_args()

    if args.cmd == "scan-fw":
        flash_bytes = args.flash_bin.read_bytes()
        assets = scan_mcu_tables(args.mcu_bin.read_bytes(), len(flash_bytes))
        export_assets(flash_bytes, assets, args.out)
    elif args.cmd == "scan-blind":
        flash_bytes = args.flash_bin.read_bytes()
        assets = scan_blind(flash_bytes)
        export_assets(flash_bytes, assets, args.out)
    elif args.cmd == "inject":
        flash_bytes = bytearray(args.flash_bin.read_bytes())
        inject_assets(flash_bytes, args.manifest, args.out)


if __name__ == "__main__":
    main()
