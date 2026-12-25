#!/usr/bin/env python3
"""A small package for test_update.c: make_vpk.py <out.vpk> <title ID> <word> [name of an extra file]
Each file holds the word, so that the test sees which package it comes from."""
import random
import struct
import sys
import zipfile

out, title, word = sys.argv[1:4]
keys, values, index = b"", b"", b""
for key, value in (("APP_VER", b"02.00\0\0\0"), ("TITLE_ID", title.encode() + b"\0" * (12 - len(title)))):
    index += struct.pack("<HBBIII", len(keys), 4, 2, len(value.rstrip(b"\0")) + 1, len(value), len(values))
    keys += key.encode() + b"\0"
    values += value
keys += b"\0" * (-len(keys) % 4)
start = 20 + len(index)
sfo = struct.pack("<IIIII", 0x46535000, 0x101, start, start + len(keys), 2) + index + keys + values
with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as z:
    z.writestr("sce_sys/param.sfo", sfo)
    z.writestr("eboot.bin", (word + " program ").encode() * 20000)
    z.writestr(zipfile.ZipInfo("assets/"), b"")
    z.writestr("assets/font.ttf", random.Random(word).randbytes(200000))
    z.writestr("assets/icon.png", word.encode(), zipfile.ZIP_STORED)
    z.writestr("sce_sys/livearea/contents/template.xml", word.encode())
    if len(sys.argv) > 4:
        z.writestr(sys.argv[4], word.encode())
