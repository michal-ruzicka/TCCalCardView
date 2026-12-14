#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Michal Růžička <ruzicka.mich@gmail.com>
"""Generates the synthetic avatar pictures embedded in the example vCards.

The examples must not show real people, so their "photos" are drawn here:
a colored background with a simple geometric figure. Written with the
standard library only (zlib for PNG, a small baseline encoder for JPEG), so
that anyone can re-run it and get the very same bytes.

    python3 src/tools/make_example_images.py NAME
    NAME: avatar-jpeg | avatar-png | logo-png | small-gif

prints the picture as base64 on stdout, wrapped at 72 characters.
"""
import base64
import math
import struct
import sys
import zlib


def figure(w, h, bg, fg, shape, shaded=True):
    """RGB pixels of a simple, obviously artificial avatar."""
    px = []
    cx, cy = w / 2, h / 2
    for y in range(h):
        row = []
        for x in range(w):
            dx, dy = x + 0.5 - cx, y + 0.5 - cy
            inside = False
            if shape == "person":
                head = dx * dx + (dy + h * 0.12) ** 2 < (w * 0.2) ** 2
                body = dy > h * 0.12 and dx * dx / (w * 0.36) ** 2 + (dy - h * 0.5) ** 2 / (h * 0.38) ** 2 < 1
                inside = head or body
            elif shape == "diamond":
                inside = abs(dx) / (w * 0.32) + abs(dy) / (h * 0.32) < 1
            elif shape == "ring":
                r = math.hypot(dx, dy)
                inside = w * 0.18 < r < w * 0.34
            shade = 1 - 0.25 * (y / h) if shaded else 1
            c = fg if inside else tuple(int(v * shade) for v in bg)
            row.append(c)
        px.append(row)
    return px


def png(px):
    h, w = len(px), len(px[0])
    raw = b"".join(b"\x00" + bytes(v for p in row for v in p) for row in px)

    def chunk(kind, data):
        c = kind + data
        return struct.pack(">I", len(data)) + c + struct.pack(">I", zlib.crc32(c) & 0xFFFFFFFF)

    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))


def gif(px):
    """Uncompressed-ish GIF89a with a 4-color palette (LZW with clear codes)."""
    h, w = len(px), len(px[0])
    palette = []
    idx = []
    for row in px:
        for p in row:
            if p not in palette:
                palette.append(p)
            idx.append(palette.index(p))
    while len(palette) < 4:
        palette.append((0, 0, 0))
    if len(palette) > 4:
        raise ValueError("small-gif needs at most 4 colors")
    # LZW with code size 2, emitting a clear code every 2 pixels keeps the
    # code width at 3 bits and the encoder trivial.
    bits, nbits, out = 0, 0, bytearray()

    def emit(code):
        nonlocal bits, nbits
        bits |= code << nbits
        nbits += 3
        while nbits >= 8:
            out.append(bits & 0xFF)
            bits >>= 8
            nbits -= 8

    for i, v in enumerate(idx):
        if i % 2 == 0:
            emit(4)  # clear
        emit(v)
    emit(5)  # end
    if nbits:
        out.append(bits & 0xFF)
    blocks = b"".join(bytes([len(out[i:i + 255])]) + bytes(out[i:i + 255]) for i in range(0, len(out), 255))
    return (b"GIF89a" + struct.pack("<HHBBB", w, h, 0xF1, 0, 0) + bytes(v for p in palette for v in p)
            + b"\x2c" + struct.pack("<HHHHB", 0, 0, w, h, 0) + b"\x02" + blocks + b"\x00\x3b")


# --- A small baseline JPEG encoder (YCbCr 4:4:4, standard tables) ----------------

ZIGZAG = [0, 1, 8, 16, 9, 2, 3, 10, 17, 24, 32, 25, 18, 11, 4, 5, 12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6, 7, 14,
          21, 28, 35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60,
          61, 54, 47, 55, 62, 63]
QL = [16, 11, 10, 16, 24, 40, 51, 61, 12, 12, 14, 19, 26, 58, 60, 55, 14, 13, 16, 24, 40, 57, 69, 56, 14, 17, 22, 29, 51,
      87, 80, 62, 18, 22, 37, 56, 68, 109, 103, 77, 24, 35, 55, 64, 81, 104, 113, 92, 49, 64, 78, 87, 103, 121, 120, 101,
      72, 92, 95, 98, 112, 100, 103, 99]
QC = [17, 18, 24, 47, 99, 99, 99, 99, 18, 21, 26, 66, 99, 99, 99, 99, 24, 26, 56, 99, 99, 99, 99, 99, 47, 66, 99, 99, 99,
      99, 99, 99] + [99] * 32
DC_L = ([0, 1, 5, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0], list(range(12)))
DC_C = ([0, 3, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0], list(range(12)))
AC_L = ([0, 2, 1, 3, 3, 2, 4, 3, 5, 5, 4, 4, 0, 0, 1, 0x7d], bytes.fromhex(
    "01020300041105122131410613516107227114328191a1082342b1c11552d1f02433627282090a161718191a25262728292a3435363738393a"
    "434445464748494a535455565758595a636465666768696a737475767778797a838485868788898a92939495969798999aa2a3a4a5a6a7a8a9"
    "aab2b3b4b5b6b7b8b9bac2c3c4c5c6c7c8c9cad2d3d4d5d6d7d8d9dae1e2e3e4e5e6e7e8e9eaf1f2f3f4f5f6f7f8f9fa"))
AC_C = ([0, 2, 1, 2, 4, 4, 3, 4, 7, 5, 4, 4, 0, 1, 2, 0x77], bytes.fromhex(
    "000102031104052131061241510761711322328108144291a1b1c109233352f0156272d10a162434e125f11718191a262728292a3536373839"
    "3a434445464748494a535455565758595a636465666768696a737475767778797a82838485868788898a92939495969798999aa2a3a4a5a6a7"
    "a8a9aab2b3b4b5b6b7b8b9bac2c3c4c5c6c7c8c9cad2d3d4d5d6d7d8d9dae2e3e4e5e6e7e8e9eaf2f3f4f5f6f7f8f9fa"))


def huff_codes(spec):
    counts, symbols = spec
    codes, code, k = {}, 0, 0
    for length in range(1, 17):
        for _ in range(counts[length - 1]):
            codes[symbols[k]] = (code, length)
            code += 1
            k += 1
        code <<= 1
    return codes


class BitWriter:
    def __init__(self):
        self.out, self.acc, self.n = bytearray(), 0, 0

    def put(self, code, length):
        self.acc = (self.acc << length) | code
        self.n += length
        while self.n >= 8:
            b = (self.acc >> (self.n - 8)) & 0xFF
            self.out.append(b)
            if b == 0xFF:
                self.out.append(0)
            self.n -= 8

    def flush(self):
        if self.n:
            self.put((1 << (8 - self.n)) - 1, 8 - self.n)


def category(v):
    v = abs(v)
    n = 0
    while v:
        n += 1
        v >>= 1
    return n


def jpeg(px):
    h, w = len(px), len(px[0])
    assert w % 8 == 0 and h % 8 == 0
    planes = [[[0.0] * w for _ in range(h)] for _ in range(3)]
    for y in range(h):
        for x in range(w):
            r, g, b = px[y][x]
            planes[0][y][x] = 0.299 * r + 0.587 * g + 0.114 * b - 128
            planes[1][y][x] = -0.168736 * r - 0.331264 * g + 0.5 * b
            planes[2][y][x] = 0.5 * r - 0.418688 * g - 0.081312 * b
    cos = [[math.cos((2 * x + 1) * u * math.pi / 16) for x in range(8)] for u in range(8)]
    tables = [(huff_codes(DC_L), huff_codes(AC_L), QL), (huff_codes(DC_C), huff_codes(AC_C), QC),
              (huff_codes(DC_C), huff_codes(AC_C), QC)]
    bw = BitWriter()
    prev = [0, 0, 0]
    for by in range(0, h, 8):
        for bx in range(0, w, 8):
            for c in range(3):
                dc_t, ac_t, q = tables[c]
                coef = [0] * 64
                for v in range(8):
                    for u in range(8):
                        s = 0.0
                        for y in range(8):
                            for x in range(8):
                                s += planes[c][by + y][bx + x] * cos[u][x] * cos[v][y]
                        cu = 1 / math.sqrt(2) if u == 0 else 1
                        cv = 1 / math.sqrt(2) if v == 0 else 1
                        coef[v * 8 + u] = int(round(0.25 * cu * cv * s / q[v * 8 + u]))
                zz = [coef[ZIGZAG[i]] for i in range(64)]
                diff = zz[0] - prev[c]
                prev[c] = zz[0]
                n = category(diff)
                bw.put(*dc_t[n])
                if n:
                    bw.put(diff if diff > 0 else diff + (1 << n) - 1, n)
                run = 0
                for i in range(1, 64):
                    if zz[i] == 0:
                        run += 1
                        continue
                    while run > 15:
                        bw.put(*ac_t[0xF0])
                        run -= 16
                    n = category(zz[i])
                    bw.put(*ac_t[(run << 4) | n])
                    bw.put(zz[i] if zz[i] > 0 else zz[i] + (1 << n) - 1, n)
                    run = 0
                if run:
                    bw.put(*ac_t[0x00])
    bw.flush()

    def seg(marker, data):
        return struct.pack(">BBH", 0xFF, marker, len(data) + 2) + data

    def dht(cls_id, spec):
        counts, symbols = spec
        return bytes([cls_id]) + bytes(counts) + bytes(symbols)

    out = b"\xff\xd8"
    out += seg(0xE0, b"JFIF\x00\x01\x01\x00\x00\x01\x00\x01\x00\x00")
    out += seg(0xDB, b"\x00" + bytes(QL[ZIGZAG[i]] for i in range(64)) + b"\x01" + bytes(QC[ZIGZAG[i]] for i in range(64)))
    out += seg(0xC0, struct.pack(">BHHB", 8, h, w, 3) + b"\x01\x11\x00\x02\x11\x01\x03\x11\x01")
    out += seg(0xC4, dht(0x00, DC_L) + dht(0x10, AC_L) + dht(0x01, DC_C) + dht(0x11, AC_C))
    out += seg(0xDA, b"\x03\x01\x00\x02\x11\x03\x11\x00\x3f\x00")
    return out + bytes(bw.out) + b"\xff\xd9"


def main():
    name = sys.argv[1] if len(sys.argv) > 1 else ""
    if name == "avatar-jpeg":
        data = jpeg(figure(48, 48, (46, 111, 223), (250, 236, 210), "person"))
    elif name == "avatar-png":
        data = png(figure(48, 48, (29, 122, 62), (255, 255, 255), "person"))
    elif name == "logo-png":
        data = png(figure(40, 40, (138, 90, 0), (253, 241, 214), "diamond"))
    elif name == "small-gif":
        data = gif(figure(16, 16, (179, 38, 30), (255, 255, 255), "ring", shaded=False))
    else:
        sys.exit(__doc__)
    text = base64.b64encode(data).decode("ascii")
    print("\n".join(text[i:i + 72] for i in range(0, len(text), 72)))


if __name__ == "__main__":
    main()
