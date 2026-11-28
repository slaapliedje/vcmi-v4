#!/usr/bin/env python3
"""Amiga .info icons: classic DiskObject with a planar image, plus OS 3.5 colour images (FORM ICON).

    mkicon.py parse FILE.info                       show what an icon contains (checks every byte)
    mkicon.py make KIND IMAGE.png OUT.info [--tool T] [--tt NAME=VALUE ...] [--stack N]
                                                    KIND: tool, project, drawer

Layout taken from the NDK 3.2 (workbench/workbench.h, intuition/intuition.h) and the AROS
icon.library sources (workbench/libs/icon/diskobjio.c for the order of the parts, diskobj35io.c
for FORM ICON with FACE and IMAG chunks). The colour image is stored uncompressed (ImageFormat 0)
with a raw RGB palette; index 0 is transparent. The classic image is a 4-colour planar version
for systems without colour icon support. ASCII only.
"""
import struct
import sys

WB_DISKMAGIC = 0xE310
KINDS = {"disk": 1, "drawer": 2, "tool": 3, "project": 4, "garbage": 5, "device": 6, "kick": 7, "appicon": 8}


# ---------------------------------------------------------------- parsing (for checking)
class Reader:
    def __init__(self, data):
        self.d = data
        self.at = 0

    def take(self, n):
        b = self.d[self.at:self.at + n]
        if len(b) != n:
            raise ValueError("short file at %d" % self.at)
        self.at += n
        return b

    def unpack(self, fmt):
        return struct.unpack(">" + fmt, self.take(struct.calcsize(">" + fmt)))

    def string(self):
        (n,) = self.unpack("L")
        return self.take(n).rstrip(b"\0").decode("latin-1")


def parse(data):
    r = Reader(data)
    out = {}
    magic, version = r.unpack("HH")
    if magic != WB_DISKMAGIC:
        raise ValueError("not an icon")
    g = r.unpack("LhhhhHHHLLLlLHL")  # Gadget, 44 bytes
    (_, left, top, w, h, flags, act, gtype, render, select, text, mutex, special, gid, userdata) = g
    dtype, _pad = r.unpack("BB")
    deftool, tooltypes, cx, cy, drawerdata, toolwindow, stack = r.unpack("LLllLLl")
    out.update(type=dtype, gadget=(w, h, flags), current=(cx, cy), stack=stack, revision=userdata & 255)
    if drawerdata:
        r.take(48 + 8)  # NewWindow + CurrentX/Y
    images = []
    for present in (render, select):
        if present:
            il, it, iw, ih, depth, idata, pick, onoff, nxt = r.unpack("hhhhhLBBL")
            size = ((iw + 15) >> 4) * ih * depth * 2 if idata else 0
            r.take(size)
            images.append((iw, ih, depth, pick, onoff))
    out["classic"] = images
    if deftool:
        out["defaulttool"] = r.string()
    if tooltypes:
        (n,) = r.unpack("L")
        out["tooltypes"] = [r.string() for _ in range(n // 4 - 1)]
    if toolwindow:
        out["toolwindow"] = r.string()
    if drawerdata and 0 < (userdata & 255) <= 1:
        out["drawerflags"] = r.unpack("LH")
    rest = data[r.at:]
    if rest[:4] == b"FORM" and rest[8:12] == b"ICON":
        flen = struct.unpack(">L", rest[4:8])[0]
        at = 12
        chunks = []
        while at + 8 <= 8 + flen:
            cid = rest[at:at + 4]
            clen = struct.unpack(">L", rest[at + 4:at + 8])[0]
            body = rest[at + 8:at + 8 + clen]
            if cid == b"FACE":
                fw, fh, fflags, aspect, maxpal = struct.unpack(">BBBBH", body[:6])
                chunks.append(("FACE", fw + 1, fh + 1, fflags, maxpal + 1))
            elif cid == b"IMAG":
                tc, ncol, iflags, ifmt, pfmt, depth, nimg, npal = struct.unpack(">BBBBBBHH", body[:10])
                chunks.append(("IMAG", "transparent" if iflags & 1 else "-", tc, ncol + 1, "palette" if iflags & 2 else "-",
                               ifmt, pfmt, depth, nimg + 1, npal + 1 if iflags & 2 else 0, clen))
                fw1, fh1 = chunks[0][1], chunks[0][2]
                pixels = decode35(body[10:10 + nimg + 1], depth, fw1 * fh1) if ifmt == 1 else list(body[10:10 + fw1 * fh1])
                out.setdefault("decoded", []).append("%d of %d pixels, max index %d" % (len(pixels), fw1 * fh1, max(pixels)))
            else:
                chunks.append((cid.decode("latin-1"), clen))
            at += 8 + clen + (clen & 1)
        out["form"] = chunks
        r.at += 8 + flen + (flen & 1)
    out["unparsed bytes"] = len(data) - r.at
    return out


# ---------------------------------------------------------------- RLE of FORM ICON images
# Ports of Decode35()/Encode35() from AROS workbench/libs/icon/diskobj35io.c ("based on ModifyIcon by
# Dirk Stoecker"): a PackBits-like run code on a bit stream of `bits`-wide entries
def decode35(buf, bits, entries):
    out = []
    cop = loop = numbits = 0
    bitbuf = 0
    mask = (1 << bits) - 1
    pos = 0
    numbytes = len(buf)
    while (numbytes or (cop and numbits >= bits)) and len(out) < entries:
        if not cop:
            if numbits < 8:
                bitbuf = ((bitbuf << 8) | buf[pos]) & 0xFFFFFFFF; pos += 1; numbytes -= 1
                numbits += 8
            byte = (bitbuf >> (numbits - 8)) & 0xFF
            numbits -= 8
            if byte <= 127:
                cop = byte + 1
            elif byte > 128:
                loop = 256 - byte + 1
            else:
                continue
        if cop:
            loop += 1
        if numbits < bits:
            bitbuf = ((bitbuf << 8) | buf[pos]) & 0xFFFFFFFF; pos += 1; numbytes -= 1
            numbits += 8
        byte = (bitbuf >> (numbits - bits)) & mask
        while loop and len(out) < entries:
            out.append(byte)
            loop -= 1
        if cop:
            cop -= 1
        numbits -= bits
    return out


def encode35(src, depth):
    """returns (format, bytes): format 1 = run-length coded, 0 = raw when that is smaller"""
    size = len(src)
    buf = bytearray()
    numcopy, numequal, bitbuf, numbits, k = 0, 1, 0, 0, 0
    i = 1
    while numequal or numcopy:
        if i < size and numequal and src[i - 1] == src[i]:
            numequal += 1; i += 1
        elif i < size and numequal * depth <= 16:
            numcopy += numequal; numequal = 1; i += 1
        else:
            if i == size and numcopy + numequal <= 128 and (numequal - 1) * depth <= 8:
                numcopy += numequal; numequal = 0
            if numcopy:
                j = min(numcopy, 128)
                bitbuf = ((bitbuf << 8) | (j - 1)) & 0xFFFFFFFF
                numcopy -= j
            else:
                j = min(numequal, 128)
                bitbuf = ((bitbuf << 8) | ((256 - (j - 1)) & 0xFF)) & 0xFFFFFFFF
                numequal -= j
                k += j - 1
                j = 1
            buf.append((bitbuf >> numbits) & 0xFF)
            while j:
                j -= 1
                numbits += depth
                bitbuf = ((bitbuf << depth) | src[k]) & 0xFFFFFFFF; k += 1
                if numbits >= 8:
                    numbits -= 8
                    buf.append((bitbuf >> numbits) & 0xFF)
            if i < size and not numcopy and not numequal:
                numequal = 1; i += 1
    if numbits:
        buf.append((bitbuf << (8 - numbits)) & 0xFF)
    if len(buf) > size:
        return 0, bytes(src)
    return 1, bytes(buf)


# ---------------------------------------------------------------- writing
def quantize(png, size):
    from PIL import Image
    img = Image.open(png).convert("RGBA").resize((size, size), Image.LANCZOS)
    alpha = img.getchannel("A")
    rgb = img.convert("RGB").quantize(colors=255, method=Image.MEDIANCUT, dither=Image.NONE)
    pal = rgb.getpalette()[:255 * 3]
    idx = [p + 1 for p in rgb.get_flattened_data()]  # 0 = transparent
    for i, a in enumerate(alpha.get_flattened_data()):
        if a < 128:
            idx[i] = 0
    palette = [(0, 0, 0)] + [tuple(pal[i * 3:i * 3 + 3]) for i in range(len(pal) // 3)]
    used = max(idx) + 1
    return idx, palette[:used], img


def classic_planes(img, size):
    """4 colours of the default Workbench palette (grey, black, white, blue): 2 bitplanes"""
    wbpal = [(0xAA, 0xAA, 0xAA), (0, 0, 0), (0xFF, 0xFF, 0xFF), (0x66, 0x88, 0xBB)]
    words = (size + 15) >> 4
    planes = [bytearray(words * 2 * size) for _ in range(2)]
    for y in range(size):
        for x in range(size):
            r, g, b, a = img.getpixel((x, y))
            if a < 128:
                c = 0
            else:
                c = min(range(1, 4), key=lambda i: (wbpal[i][0] - r) ** 2 + (wbpal[i][1] - g) ** 2 + (wbpal[i][2] - b) ** 2)
            for p in range(2):
                if c & (1 << p):
                    planes[p][y * words * 2 + (x >> 3)] |= 0x80 >> (x & 7)
    return bytes(planes[0] + planes[1])


def chunk(cid, body):
    return cid + struct.pack(">L", len(body)) + body + (b"\0" if len(body) & 1 else b"")


def make(kind, png, out, tool=None, tooltypes=(), stack=0, size=48):
    idx, palette, img = quantize(png, size)
    planes = classic_planes(img, size)
    dtype = KINDS[kind]
    drawer = kind in ("drawer", "disk", "garbage")
    b = bytearray()
    b += struct.pack(">HH", WB_DISKMAGIC, 1)
    # Gadget: hit box = image size, GFLG_GADGIMAGE (4) | GFLG_GADGHCOMP 0; RELVERIFY|GADGIMMEDIATE (3); BOOLGADGET (1)
    b += struct.pack(">LhhhhHHHLLLlLHL", 0, 0, 0, size, size, 0x0004, 0x0003, 0x0001, 1, 0, 0, 0, 0, 0, 1)
    b += struct.pack(">BB", dtype, 0)
    b += struct.pack(">LLllLLl", 1 if tool else 0, 1 if tooltypes else 0, -2147483648, -2147483648,
                     1 if drawer else 0, 0, stack)
    if drawer:
        # NewWindow (48 bytes): position, size, pens, IDCMP, flags, pointers, title, screen, bitmap, min/max, type
        b += struct.pack(">hhhhBBLLLLLLLhhHHH", 50, 50, 400, 200, 0xFF, 0xFF, 0, 0, 0, 0, 0, 0, 0, 90, 40, 0xFFFF, 0xFFFF, 1)
        b += struct.pack(">ll", 0, 0)
    b += struct.pack(">hhhhhLBBL", 0, 0, size, size, 2, 1, 3, 0, 0)
    b += planes
    if tool:
        s = tool.encode("latin-1") + b"\0"
        b += struct.pack(">L", len(s)) + s
    if tooltypes:
        b += struct.pack(">L", (len(tooltypes) + 1) * 4)
        for t in tooltypes:
            s = t.encode("latin-1") + b"\0"
            b += struct.pack(">L", len(s)) + s
    if drawer:
        b += struct.pack(">LH", 0, 0)  # dd_Flags: inherit show mode, dd_ViewModes: by default
    # FORM ICON
    face = struct.pack(">BBBBH", size - 1, size - 1, 0, 0x11, len(palette) * 3 - 1)  # aspect 1:1
    def imag(pal):
        depth = max(1, (len(pal) - 1).bit_length())
        ifmt, imgbytes = encode35(idx, depth)
        if ifmt == 0:
            depth = 8  # raw data is a byte per pixel
        assert ifmt == 0 or decode35(imgbytes, depth, len(idx)) == idx, "RLE round trip"
        pfmt, palbytes = encode35(b"".join(struct.pack("BBB", *c) for c in pal), 8)
        return struct.pack(">BBBBBBHH", 0, len(pal) - 1, 3, ifmt, pfmt, depth, len(imgbytes) - 1, len(palbytes) - 1) + imgbytes + palbytes
    # selected: the same picture brightened, as Workbench shows a selected colour icon
    selected = [palette[0]] + [tuple(min(255, int(c * 1.35) + 20) for c in rgbc) for rgbc in palette[1:]]
    form = b"ICON" + chunk(b"FACE", face) + chunk(b"IMAG", imag(palette)) + chunk(b"IMAG", imag(selected))
    b += b"FORM" + struct.pack(">L", len(form)) + form
    open(out, "wb").write(b)
    return parse(bytes(b))


def main():
    a = sys.argv[1:]
    if len(a) >= 2 and a[0] == "parse":
        for f in a[1:]:
            print(f)
            for k, v in parse(open(f, "rb").read()).items():
                print("  %s: %s" % (k, v))
    elif len(a) >= 4 and a[0] == "make":
        kind, png, out = a[1:4]
        tool, tts, stack = None, [], 0
        i = 4
        while i < len(a):
            if a[i] == "--tool":
                tool = a[i + 1]; i += 2
            elif a[i] == "--tt":
                tts.append(a[i + 1]); i += 2
            elif a[i] == "--stack":
                stack = int(a[i + 1]); i += 2
            else:
                sys.exit("unknown argument " + a[i])
        info = make(kind, png, out, tool, tts, stack)
        for k, v in info.items():
            print("  %s: %s" % (k, v))
    else:
        sys.exit(__doc__)


if __name__ == "__main__":
    main()
