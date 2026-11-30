#!/usr/bin/env python3
"""Packs PNGs into a Windows .ico (PNG-compressed entries, Vista+). Usage: make-ico.py out.ico in1.png ..."""
import struct, sys

out, pngs = sys.argv[1], sys.argv[2:]
images = []
for p in pngs:
    data = open(p, "rb").read()
    assert data[:8] == b"\x89PNG\r\n\x1a\n", p
    w, h = struct.unpack(">II", data[16:24])  # IHDR
    images.append((w, h, data))
header = struct.pack("<HHH", 0, 1, len(images))
offset = len(header) + 16 * len(images)
entries, blobs = b"", b""
for w, h, data in images:
    # 256 is stored as 0 in the one-byte size fields
    entries += struct.pack("<BBBBHHII", w % 256, h % 256, 0, 0, 1, 32, len(data), offset + len(blobs))
    blobs += data
open(out, "wb").write(header + entries + blobs)
print(f"  {out} ({', '.join(str(w) for w, _, _ in images)})")
