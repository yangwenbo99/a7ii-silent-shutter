#!/usr/bin/env python3
"""Deterministic 96x96 RGBA PNG launcher icon generator for Silent Shutter.

Generates res/drawable-nodpi/ic_launcher.png from pure math so the repository
needs no opaque graphics editor asset.
"""

import math
from pathlib import Path
import struct
import zlib


def png_chunk(tag: bytes, payload: bytes) -> bytes:
    crc = zlib.crc32(tag + payload) & 0xFFFFFFFF
    return struct.pack(">I", len(payload)) + tag + payload + struct.pack(">I", crc)


def generate_icon(size: int = 96) -> bytes:
    cx = cy = (size - 1) * 0.5
    rows = bytearray()
    for y in range(size):
        rows.append(0)  # filter type 0 (None)
        for x in range(size):
            dx = x - cx
            dy = y - cy
            # Rounded square signed distance
            qx = max(abs(dx) - 28.0, 0.0)
            qy = max(abs(dy) - 28.0, 0.0)
            dist_card = math.hypot(qx, qy) - 16.0

            if dist_card > 1.0:
                rows.extend((0, 0, 0, 0))
                continue

            card_alpha = max(0.0, min(1.0, 0.5 - dist_card))
            r, g, b = 22.0, 27.0, 36.0

            # Outer subtle border on rounded card
            if -2.2 <= dist_card <= 0.5:
                t = max(0.0, 1.0 - abs(dist_card + 0.8) / 1.4)
                r += (70.0 - r) * t * 0.6
                g += (82.0 - g) * t * 0.6
                b += (102.0 - b) * t * 0.6

            rad = math.hypot(dx, dy)
            # Shutter aperture ring (amber/orange accent)
            ring_outer = 26.0
            ring_inner = 18.5
            if ring_inner - 1.0 <= rad <= ring_outer + 1.0:
                a_out = max(0.0, min(1.0, ring_outer + 0.5 - rad))
                a_in = max(0.0, min(1.0, rad - (ring_inner - 0.5)))
                t = a_out * a_in
                # Aperture blade gaps
                ang = (math.atan2(dy, dx) + math.pi) * (6.0 / (2.0 * math.pi))
                frac = abs((ang % 1.0) - 0.5)
                if frac < 0.06:
                    t *= frac / 0.06
                r = r * (1.0 - t) + 255.0 * t
                g = g * (1.0 - t) + 163.0 * t
                b = b * (1.0 - t) + 56.0 * t

            # Inner sensor core dot (emerald/white)
            if rad <= 10.5:
                t = max(0.0, min(1.0, 10.5 - rad))
                r = r * (1.0 - t) + 61.0 * t
                g = g * (1.0 - t) + 220.0 * t
                b = b * (1.0 - t) + 151.0 * t

            # Diagonal "silent" slash across the shutter ring (with dark halo)
            slash_proj = (dx + dy) * 0.70710678
            slash_along = (dx - dy) * 0.70710678
            if abs(slash_along) <= 30.0:
                d_slash = abs(slash_proj)
                if d_slash <= 6.2:
                    t_halo = max(0.0, min(1.0, 6.2 - d_slash))
                    r = r * (1.0 - t_halo) + 18.0 * t_halo
                    g = g * (1.0 - t_halo) + 22.0 * t_halo
                    b = b * (1.0 - t_halo) + 30.0 * t_halo
                if d_slash <= 3.0:
                    t_bar = max(0.0, min(1.0, 3.0 - d_slash))
                    r = r * (1.0 - t_bar) + 244.0 * t_bar
                    g = g * (1.0 - t_bar) + 246.0 * t_bar
                    b = b * (1.0 - t_bar) + 250.0 * t_bar

            rows.extend((
                int(round(max(0.0, min(255.0, r)))),
                int(round(max(0.0, min(255.0, g)))),
                int(round(max(0.0, min(255.0, b)))),
                int(round(max(0.0, min(255.0, card_alpha * 255.0)))),
            ))

    ihdr = struct.pack(">IIBBBBB", size, size, 8, 6, 0, 0, 0)
    idat = zlib.compress(bytes(rows), level=9)
    return (
        b"\x89PNG\r\n\x1a\n"
        + png_chunk(b"IHDR", ihdr)
        + png_chunk(b"IDAT", idat)
        + png_chunk(b"IEND", b"")
    )


def main() -> int:
    here = Path(__file__).resolve().parents[1]
    out = here / "res/drawable-nodpi/ic_launcher.png"
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_bytes(generate_icon(96))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
