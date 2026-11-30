#!/usr/bin/env python3
"""convert-videos.py OUTPUT_FOLDER ARCHIVE.vid...: converts the large Heroes III videos to Cinepak
for the Apollo Vampire V4, on a PC with ffmpeg.

Bink and Smacker at 640x360 and more decode too slowly on the 68080 (the intro: about one frame a
second); Cinepak decodes a 640x360 frame in about 14 ms. Each large video becomes NAME.avi
(Cinepak, same size and frame rate) and, if it has sound, NAME.wav (16-bit PCM: VCMI plays a
video's sound from a WAV of the same name when there is one, without decoding the video's).
Copy the output into VCMI's "Video" drawer: VCMI then plays these instead of the archive's.
Small videos (the tavern, the campaign pictures) play fast enough as they are and are left out.
Encoding Cinepak is slow (about 22 minutes for the intro alone); the videos are encoded in parallel.
"""
import argparse
import concurrent.futures
import json
import os
import struct
import subprocess
import sys
import tempfile

MIN_PIXELS = 120000  # 400x300 and up


def vid_entries(path):
    with open(path, "rb") as f:
        data = f.read()
    count = struct.unpack_from("<I", data, 0)[0]
    entries = [(data[4 + i * 44:4 + i * 44 + 40].split(b"\0")[0].decode("latin1"),
                struct.unpack_from("<i", data, 4 + i * 44 + 40)[0]) for i in range(count)]
    ends = sorted({o for _, o in entries} | {len(data)})
    return [(name, data[o:ends[ends.index(o) + 1]]) for name, o in entries]


def probe(path):
    out = subprocess.run(["ffprobe", "-v", "error", "-show_entries", "stream=codec_type,width,height",
                          "-of", "json", path], capture_output=True, text=True, check=True).stdout
    streams = json.loads(out).get("streams", [])
    video = next((s for s in streams if s.get("codec_type") == "video"), None)
    audio = any(s.get("codec_type") == "audio" for s in streams)
    return (video["width"] * video["height"] if video else 0), audio


def convert(src, name, out, has_audio):
    base = os.path.join(out, os.path.splitext(name)[0])
    if not os.path.exists(base + ".avi"):
        subprocess.run(["ffmpeg", "-v", "error", "-y", "-threads", "1", "-i", src, "-an", "-c:v", "cinepak",
                        "-f", "avi", base + ".avi.part"], check=True)
        os.replace(base + ".avi.part", base + ".avi")
    if has_audio and not os.path.exists(base + ".wav"):
        subprocess.run(["ffmpeg", "-v", "error", "-y", "-i", src, "-vn", "-c:a", "pcm_s16le", "-f", "wav",
                        base + ".wav.part"], check=True)
        os.replace(base + ".wav.part", base + ".wav")
    return name


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("output")
    ap.add_argument("archives", nargs="+")
    ap.add_argument("-j", "--jobs", type=int, default=os.cpu_count())
    a = ap.parse_args()
    os.makedirs(a.output, exist_ok=True)

    with tempfile.TemporaryDirectory(dir=a.output) as tmp:
        work = []
        seen = set()
        for archive in a.archives:
            for name, data in vid_entries(archive):
                stem = os.path.splitext(name)[0].upper()
                if stem in seen:  # Smacker copy of a Bink video: never played
                    continue
                src = os.path.join(tmp, name)
                with open(src, "wb") as f:
                    f.write(data)
                pixels, audio = probe(src)
                if pixels >= MIN_PIXELS:
                    seen.add(stem)
                    work.append((src, name, audio, len(data)))
        work.sort(key=lambda w: -w[3])  # longest first
        print(f"{len(work)} videos to convert, {a.jobs} at a time")
        with concurrent.futures.ThreadPoolExecutor(a.jobs) as pool:
            jobs = [pool.submit(convert, src, name, a.output, audio) for src, name, audio, _ in work]
            for i, job in enumerate(concurrent.futures.as_completed(jobs), 1):
                print(f"{i}/{len(jobs)} {job.result()}", flush=True)


if __name__ == "__main__":
    sys.exit(main())
