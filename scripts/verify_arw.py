#!/usr/bin/env python3
"""Zero-dependency Sony A7 II Uncompressed .ARW 12-bit vs 14-bit ADC verifier.

Usage:
  python3 scripts/verify_arw.py DSC00001.ARW [DSC00002.ARW ...]
  python3 scripts/verify_arw.py --self-test

Checks Sony TIFF/ARW tags and raw 16-bit Bayer strip samples to confirm whether
an Uncompressed .ARW file contains genuine 14-bit ADC samples (`BitsPerSample=14`,
uniform 2-LSB `mod 4` distribution) or Sony shifted 12-bit ADC samples
(`BitsPerSample=12`, `adc12 << 2`).
"""

import json
from pathlib import Path
import struct
import sys
from tempfile import TemporaryDirectory


def read_ifd(data: bytes, offset: int) -> dict[int, tuple[int, int, bytes]]:
    count, = struct.unpack_from("<H", data, offset)
    entries: dict[int, tuple[int, int, bytes]] = {}
    pos = offset + 2
    type_sizes = {1: 1, 2: 1, 3: 2, 4: 4, 5: 8, 7: 1, 9: 4, 10: 8}
    for _ in range(count):
        tag, typ, cnt, val_or_off = struct.unpack_from("<HHII", data, pos)
        pos += 12
        total = type_sizes.get(typ, 1) * cnt
        raw = struct.pack("<I", val_or_off)[:total] if total <= 4 else data[val_or_off : val_or_off + total]
        entries[tag] = (typ, cnt, raw)
    return entries


def tag_ints(entries: dict[int, tuple[int, int, bytes]], tag: int) -> list[int]:
    if tag not in entries:
        return []
    typ, cnt, raw = entries[tag]
    if typ == 3:
        return list(struct.unpack_from(f"<{cnt}H", raw))
    if typ == 4:
        return list(struct.unpack_from(f"<{cnt}I", raw))
    return []


def inspect_arw(path: Path) -> dict:
    data = path.read_bytes()
    if len(data) < 16 or data[:4] != b"II*\x00":
        raise ValueError(f"{path.name}: not a little-endian TIFF/ARW file")
    ifd0_off, = struct.unpack_from("<I", data, 4)
    ifd0 = read_ifd(data, ifd0_off)

    raw_ifd = ifd0
    for sub_off in tag_ints(ifd0, 0x014A):  # SubIFDs
        cand = read_ifd(data, sub_off)
        if 0x0103 in cand and 0x0111 in cand:
            raw_ifd = cand
            break

    width = (tag_ints(raw_ifd, 0x0100) or [0])[0]
    height = (tag_ints(raw_ifd, 0x0101) or [0])[0]
    bps = (tag_ints(raw_ifd, 0x0102) or [0])[0]
    comp = (tag_ints(raw_ifd, 0x0103) or [0])[0]
    strip_off = (tag_ints(raw_ifd, 0x0111) or [0])[0]
    strip_len = (tag_ints(raw_ifd, 0x0117) or [0])[0]

    if comp != 1:
        raise ValueError(
            f"{path.name}: Compression={comp} (Compressed RAW is always 12-bit; "
            "set RAW File Type = Uncompressed on camera)"
        )
    if bps not in (12, 14):
        raise ValueError(f"{path.name}: unexpected BitsPerSample={bps}")
    expected_bytes = width * height * 2
    if width <= 0 or height <= 0 or strip_len < expected_bytes or strip_off + expected_bytes > len(data):
        raise ValueError(f"{path.name}: invalid uncompressed strip geometry ({width}x{height})")

    shift = 0 if bps == 14 else 2
    raw_mod4 = [0, 0, 0, 0]
    adc_mod4 = [0, 0, 0, 0]
    active = 0

    # Sample central 50% area (stride 2 rows x 2 cols for fast <0.15s pure-Python check)
    r0, r1 = height // 4, (height * 3) // 4
    c0, c1 = width // 4, (width * 3) // 4
    max_code = (1 << 14) - 16
    row_bytes = width * 2
    mv = memoryview(data)

    for r in range(r0, r1, 2):
        base = strip_off + r * row_bytes + c0 * 2
        span = (c1 - c0) * 2
        words = struct.unpack_from(f"<{(c1 - c0)}H", mv, base)
        for c_idx in range(0, len(words), 2):
            v = words[c_idx]
            if 0 < v < max_code:
                raw_mod4[v & 3] += 1
                adc_mod4[(v >> shift) & 3] += 1
                active += 1

    if active < 1000:
        raise ValueError(f"{path.name}: too few non-clipped pixels ({active}) to verify ADC LSBs")

    raw_dist = [round(x / active, 4) for x in raw_mod4]
    adc_dist = [round(x / active, 4) for x in adc_mod4]
    genuine_14bit = (
        bps == 14
        and all(0.18 <= p <= 0.32 for p in raw_dist)
    )
    genuine_12bit_shifted = (
        bps == 12
        and raw_mod4[1] == 0 and raw_mod4[2] == 0 and raw_mod4[3] == 0
        and all(0.18 <= p <= 0.32 for p in adc_dist)
    )

    if bps == 14 and not genuine_14bit:
        raise ValueError(f"{path.name}: BitsPerSample=14 but 2-LSB distribution {raw_dist} is non-uniform!")
    if bps == 12 and not genuine_12bit_shifted:
        raise ValueError(f"{path.name}: BitsPerSample=12 but shifted ADC LSBs {adc_dist} / raw {raw_dist} unexpected!")

    return {
        "file": path.name,
        "dimensions": f"{width}x{height}",
        "bits_per_sample": bps,
        "adc_mode": "14-bit (ID 0x37 / 0x38)" if genuine_14bit else "12-bit shifted << 2 (ID 0x0b / 0x35)",
        "container_bit1_0_mod4": raw_dist,
        "active_adc_lsb_mod4": adc_dist,
        "sampled_pixels": active,
    }


def build_synthetic_arw(width: int, height: int, bps: int) -> bytes:
    shift = 0 if bps == 14 else 2
    pixels = bytearray(width * height * 2)
    state = 0x12345678
    for i in range(width * height):
        state = (1103515245 * state + 12345) & 0x7FFFFFFF
        noise = (state >> 16) & 0x3F
        adc = (512 >> shift) + 120 + noise
        val = adc << shift
        struct.pack_into("<H", pixels, i * 2, val)

    # Minimal TIFF + IFD0 (pointing directly to strip)
    entries = [
        (0x0100, 4, 1, width),
        (0x0101, 4, 1, height),
        (0x0102, 3, 1, bps),
        (0x0103, 3, 1, 1),
        (0x0111, 4, 1, 8 + 2 + 6 * 12 + 4),
        (0x0117, 4, 1, len(pixels)),
    ]
    hdr = bytearray(b"II*\x00\x08\x00\x00\x00")
    hdr.extend(struct.pack("<H", len(entries)))
    for tag, typ, cnt, val in entries:
        hdr.extend(struct.pack("<HHII", tag, typ, cnt, val))
    hdr.extend(b"\x00\x00\x00\x00")
    return bytes(hdr) + bytes(pixels)


def self_test() -> int:
    with TemporaryDirectory() as tmp:
        p14 = Path(tmp, "test14.ARW")
        p12 = Path(tmp, "test12.ARW")
        p14.write_bytes(build_synthetic_arw(128, 128, 14))
        p12.write_bytes(build_synthetic_arw(128, 128, 12))
        r14 = inspect_arw(p14)
        r12 = inspect_arw(p12)
        assert r14["bits_per_sample"] == 14 and "14-bit" in r14["adc_mode"]
        assert r12["bits_per_sample"] == 12 and "12-bit" in r12["adc_mode"]
    print("PASS: verify_arw --self-test (12-bit shifted vs genuine 14-bit ADC detection)")
    return 0


def main(argv: list[str]) -> int:
    if argv == ["--self-test"]:
        return self_test()
    if not argv or "-h" in argv or "--help" in argv:
        print(__doc__.strip())
        return 0 if argv else 2
    reports = [inspect_arw(Path(arg)) for arg in argv]
    print(json.dumps(reports if len(reports) > 1 else reports[0], indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
