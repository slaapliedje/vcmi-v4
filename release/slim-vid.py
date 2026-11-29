#!/usr/bin/env python3
"""slim-vid.py IN.vid OUT.vid [CONVERTED_FOLDER]: copy a Heroes III video archive without the
Smacker (.smk) videos that also exist as Bink (.bik). VCMI plays the Bink one when both exist, so
the copies are never used (in the Complete edition's VIDEO.VID: 32 videos, about 200 MB).
With CONVERTED_FOLDER (convert-videos.py output), videos converted there (NAME.avi) are left out
too: VCMI plays the converted ones from its Video drawer.

Format (as VCMI's CArchiveLoader::initVIDArchive reads it): uint32 count, then per entry a
40-byte NUL-padded name and an int32 offset, all little-endian; an entry ends where the next
offset (or the file) begins.
"""
import os
import struct
import sys


def main():
    src, dst = sys.argv[1], sys.argv[2]
    converted = set()
    if len(sys.argv) > 3:
        converted = {f.rsplit(".", 1)[0].upper().encode("latin1") for f in os.listdir(sys.argv[3])
                     if f.lower().endswith(".avi")}
    with open(src, "rb") as f:
        data = f.read()
    count = struct.unpack_from("<I", data, 0)[0]
    entries = []
    for i in range(count):
        name = data[4 + i * 44:4 + i * 44 + 40].split(b"\0")[0]
        offset = struct.unpack_from("<i", data, 4 + i * 44 + 40)[0]
        entries.append((name, offset))
    ends = sorted({o for _, o in entries} | {len(data)})
    size = {o: ends[ends.index(o) + 1] - o for o in ends[:-1]}

    bik = {n.rsplit(b".", 1)[0].upper() for n, _ in entries if n.lower().endswith(b".bik")}
    keep = [(n, o) for n, o in entries
            if not (n.lower().endswith(b".smk") and n.rsplit(b".", 1)[0].upper() in bik)
            and n.rsplit(b".", 1)[0].upper() not in converted]

    header = 4 + 44 * len(keep)
    out = bytearray(struct.pack("<I", len(keep)))
    pos = header
    for n, o in keep:
        out += n.ljust(40, b"\0") + struct.pack("<i", pos)
        pos += size[o]
    for n, o in keep:
        out += data[o:o + size[o]]
    with open(dst, "wb") as f:
        f.write(out)
    print(f"{src}: kept {len(keep)} of {count} videos, {len(data) >> 20} -> {len(out) >> 20} MB")


if __name__ == "__main__":
    main()
