#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 The RadioFoundry Authors
"""Pack the generated CJK face into the blob a board keeps in program flash outside the app image.

The generated table (core/ui/cjk_font_data.c, or the larger core/ui/cjk_font_data_gbk.c the GD-88 names in
CJK_FACE_SOURCE) holds the face as two arrays: the sorted code points and their 16x16 glyphs. A board with
CONFIG_CJK_FACE_FLASH does not link that file: it reads the face where the board's board.mk puts it
(CJK_FACE_FLASH_ADDR), and the app region keeps the space. This tool reads the arrays and writes the blob, which the
stub writes into the radio once (stub/stubtool.py --write-cjk).

The blob is little-endian: a 32-byte header, the code points (u16 each), padding to 4 bytes, then the glyphs (32 bytes
each, the layout of core/ui/cjk_font.h). The header is 8 u32 words:

    0  magic "CJKF"           4  version (1)
    8  glyph size in bytes   12  glyph count
   16  code-point offset     20  glyph bits offset
   24  body length           28  additive sum of the body's bytes

    tools/cjkblob.py --source core/ui/cjk_font_data_gbk.c \
        --output build/gd88/rfoundry_gd88_cjk.bin --addr 0x03110000 --size 0xD0000
"""
import argparse
import os
import re
import struct
import sys

MAGIC = b"CJKF"
VERSION = 1
GLYPH_BYTES = 32
HEADER = 32


def array(text, name):
    """The 0x.. values of a generated C array, comments removed"""
    m = re.search(r"\b%s\s*\[\s*\]\s*=\s*\{(.*?)\};" % re.escape(name), text, re.S)
    if not m:
        raise ValueError("%s[] not found in the source" % name)
    body = re.sub(r"/\*.*?\*/", "", m.group(1), flags=re.S)
    body = re.sub(r"//[^\n]*", "", body)
    return [int(x, 16) for x in re.findall(r"0x([0-9A-Fa-f]+)", body)]


def read_face(path):
    """(code points, glyph bytes, count) from a generated core/ui/cjk_font_data.c"""
    with open(path, encoding="utf-8") as f:
        text = f.read()
    cp = array(text, "cjk_font_cp")
    bits = array(text, "cjk_font_bits")
    m = re.search(r"\bcjk_font_count\s*=\s*(\d+)\s*;", text)
    if not m:
        raise ValueError("cjk_font_count not found in %s" % path)
    count = int(m.group(1))
    if count != len(cp):
        raise ValueError("%d code points in cjk_font_cp but cjk_font_count is %d" % (len(cp), count))
    if len(bits) != count * GLYPH_BYTES:
        raise ValueError("%d glyph bytes: %d glyphs of %d bytes need %d"
                         % (len(bits), count, GLYPH_BYTES, count * GLYPH_BYTES))
    if not count or count > 0xFFFF:
        raise ValueError("the count must be 1 to 65535, not %d" % count)
    for i, c in enumerate(cp):
        if c > 0xFFFF:
            raise ValueError("U+%X is outside the BMP the face holds" % c)
        if i and cp[i - 1] >= c:
            raise ValueError("the code points are not sorted at U+%04X" % c)
    if any(b > 0xFF for b in bits):
        raise ValueError("a glyph byte is over 0xFF")
    return cp, bytes(bits), count


def pack(cp, bits, count):
    """The blob: header, code points, padding, glyphs"""
    cp_bytes = struct.pack("<%dH" % count, *cp)
    pad = b"\0" * (-len(cp_bytes) % 4)
    bits_off = HEADER + len(cp_bytes) + len(pad)
    body = cp_bytes + pad + bits
    header = MAGIC + struct.pack("<IIIIIII", VERSION, GLYPH_BYTES, count, HEADER, bits_off, len(body),
                                 sum(body) & 0xFFFFFFFF)
    return header + body


def main():
    ap = argparse.ArgumentParser(description="Pack the generated CJK face into the external flash blob "
                                             "(docs/dev/translating.md)")
    ap.add_argument("--source", default="core/ui/cjk_font_data.c", help="the generated table")
    ap.add_argument("--output", required=True, help="the blob to write")
    ap.add_argument("--addr", type=lambda s: int(s, 0), help="where the blob goes (for the size line)")
    ap.add_argument("--size", type=lambda s: int(s, 0), help="the region's size in bytes; the blob must fit")
    a = ap.parse_args()
    try:
        cp, bits, count = read_face(a.source)
        blob = pack(cp, bits, count)
        if a.size is not None and len(blob) > a.size:
            raise ValueError("the blob is %d bytes, over the region's %d" % (len(blob), a.size))
        out_dir = os.path.dirname(a.output)
        if out_dir:
            os.makedirs(out_dir, exist_ok=True)
        with open(a.output, "wb") as f:
            f.write(blob)
    except (OSError, ValueError) as e:
        print("cjkblob: %s" % e, file=sys.stderr)
        return 1
    where = ""
    if a.addr is not None:
        where = " at 0x%08X-0x%08X" % (a.addr, a.addr + len(blob))
        if a.size is not None:
            where += " (%d bytes allowed)" % a.size
    print("%s: %d glyphs, %d bytes%s" % (a.output, count, len(blob), where))
    return 0


if __name__ == "__main__":
    sys.exit(main())
