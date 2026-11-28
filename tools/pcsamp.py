#!/usr/bin/env python3
"""Histogram of a pcsamp file by function, for an unstripped amigaos binary.

    pcsamp.py SAMPLES BINARY.debug [--skip SEC] [--last SEC] [--top N] [--hot N] [--bucket B]

--skip drops the first SEC seconds (loading), --last keeps only the final SEC seconds.
--hot N lists, for the N heaviest functions, their heaviest B-byte address buckets (default 32)
with the disassembly of each, which separates inlined code inside a big function.
Samples outside the program's segments are counted as "outside" (ROM, libraries, interrupts).
"""
import os
import argparse, bisect, struct, subprocess, sys

TC = os.path.join(os.environ.get("AMIGA_TC", os.path.expanduser("~/dev/toolchains/amigaos-gcc16")), "bin", "m68k-amigaos-")

ap = argparse.ArgumentParser()
ap.add_argument('samples'); ap.add_argument('binary')
ap.add_argument('--skip', type=float, default=0.0)
ap.add_argument('--last', type=float, default=0.0)
ap.add_argument('--until', type=float, default=0.0)
ap.add_argument('--top', type=int, default=30)
ap.add_argument('--hot', type=int, default=3)
ap.add_argument('--bucket', type=int, default=32)
o = ap.parse_args()

data = open(o.samples, 'rb').read()
magic, rate, n, nsegs = struct.unpack('>4I', data[:16])
if magic != 0x50435331: sys.exit('not a pcsamp file')
segs = [struct.unpack('>2I', data[16 + 8 * i: 24 + 8 * i]) for i in range(nsegs)]
pcs = struct.unpack('>%dI' % n, data[16 + 8 * nsegs: 16 + 8 * nsegs + 4 * n])
first = int(o.skip * rate)
if o.last: first = max(first, n - int(o.last * rate))
pcs = pcs[first:int(o.until * rate)] if o.until else pcs[first:]
print('%d samples at %d Hz (%.1f s), using %d (%.1f s) from %.1f s' % (n, rate, n / rate, len(pcs), len(pcs) / rate, first / rate))

# code symbols, hunk 0 relative (the map and nm agree: .text starts at 0)
syms = []
for line in subprocess.run([TC + 'nm', '-C', '-n', o.binary], capture_output=True, text=True).stdout.splitlines():
    p = line.split(' ', 2)
    if len(p) == 3 and p[1] in 'tTwW':
        syms.append((int(p[0], 16), p[2]))
syms.sort()
addrs = [a for a, _ in syms]
text0, size0 = segs[0]

byfn, outside, offs = {}, 0, []
for pc in pcs:
    off = pc - text0
    if 0 <= off < size0:
        i = bisect.bisect_right(addrs, off) - 1
        name = syms[i][1] if i >= 0 else '?'
        byfn[name] = byfn.get(name, 0) + 1
        offs.append(off)
    else:
        seg = next((k for k, (s, z) in enumerate(segs) if s <= pc < s + z), None)
        if seg is not None:
            key = '(segment %d)' % seg
            byfn[key] = byfn.get(key, 0) + 1
        else:
            outside += 1

total = len(pcs) or 1
print('outside the program: %d (%.1f%%)' % (outside, 100.0 * outside / total))
ranked = sorted(byfn.items(), key=lambda kv: -kv[1])
for name, c in ranked[:o.top]:
    print('%6.2f%%  %7d  %s' % (100.0 * c / total, c, name))

starts = {name: a for a, name in syms}
for name, c in ranked[:o.hot]:
    if name not in starts: continue
    a0 = starts[name]
    i = addrs.index(a0)
    a1 = addrs[i + 1] if i + 1 < len(addrs) else a0 + 0x10000
    b = {}
    for off in offs:
        if a0 <= off < a1:
            k = (off - a0) // o.bucket
            b[k] = b.get(k, 0) + 1
    print('\n== %s (%d samples): heaviest %d-byte pieces' % (name, c, o.bucket))
    for k, cnt in sorted(b.items(), key=lambda kv: -kv[1])[:6]:
        lo = a0 + k * o.bucket
        print('-- +0x%x: %d samples (%.1f%% of the run)' % (lo - a0, cnt, 100.0 * cnt / total))
        dis = subprocess.run([TC + 'objdump', '-d', '--start-address=%d' % lo, '--stop-address=%d' % (lo + o.bucket), o.binary],
                             capture_output=True, text=True).stdout.splitlines()
        for line in dis:
            if line[:1] == ' ' and ':' in line:
                print('   ' + line.strip()[:90])
