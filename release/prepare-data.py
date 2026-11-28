#!/usr/bin/env python3
"""Prepare Heroes of Might and Magic III data for VCMI on the Apollo Vampire V4, on a PC.

    python3 prepare-data.py HOMM3_FOLDER OUTPUT_FOLDER [--no-music]

HOMM3_FOLDER is an installed copy of the game (Shadow of the Dragon or Complete, e.g. from GOG).
OUTPUT_FOLDER receives what VCMI needs, ready to copy to the Amiga:
    Data/   the .lod and .snd archives (videos are left out: the V4 build does not play them)
    Maps/   the maps and campaigns
    Mp3/    the music as 16-bit PCM AIFF, 44.1 kHz: the Amiga plays it on Arne without decoding
            (named NAME.aiff, as the game looks for it)
The music needs ffmpeg (https://ffmpeg.org) on the PATH; without it, use --no-music and let the
installer on the Amiga convert the MP3 files instead (slower).
"""
import argparse
import shutil
import subprocess
import sys
from pathlib import Path

REQUIRED = ["h3bitmap.lod", "h3sprite.lod", "heroes3.snd"]  # Restoration of Erathia core
EXPANSION = ["h3ab_bmp.lod", "h3ab_spr.lod"]  # Armageddon's Blade: needed for SoD/Complete content


def find_dir(base, name):
    """the subfolder `name` of base, in any letter case"""
    for p in base.iterdir():
        if p.is_dir() and p.name.lower() == name.lower():
            return p
    return None


def copy_files(src, dst, suffixes):
    dst.mkdir(parents=True, exist_ok=True)
    n = 0
    for f in sorted(src.iterdir()):
        if f.is_file() and f.suffix.lower() in suffixes:
            target = dst / f.name
            if not target.exists() or target.stat().st_size != f.stat().st_size:
                shutil.copy2(f, target)
            n += 1
    return n


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("homm3", type=Path)
    ap.add_argument("output", type=Path)
    ap.add_argument("--no-music", action="store_true", help="copy no music (convert it on the Amiga)")
    a = ap.parse_args()

    data = find_dir(a.homm3, "Data")
    if not data:
        sys.exit(f"No Data folder in {a.homm3}: point this at the installed game, not at the installer")
    present = {f.name.lower() for f in data.iterdir()}
    missing = [f for f in REQUIRED + EXPANSION if f not in present]
    if missing:
        sys.exit(f"Missing from {data}: {', '.join(missing)}. VCMI needs Shadow of the Dragon or the Complete edition")

    print(f"Data: {copy_files(data, a.output / 'Data', {'.lod', '.snd'})} archives")
    maps = find_dir(a.homm3, "Maps")
    if maps:
        print(f"Maps: {copy_files(maps, a.output / 'Maps', {'.h3m', '.h3c', '.tut'})} maps, campaigns and the tutorial")
    else:
        print("Maps: none found (the game still offers random maps)")

    mp3 = find_dir(a.homm3, "Mp3")
    if a.no_music or not mp3:
        print("Music: skipped" if a.no_music else "Music: no Mp3 folder found")
        return
    if not shutil.which("ffmpeg"):
        sys.exit("ffmpeg not found: install it, or run with --no-music and convert on the Amiga")
    out = a.output / "Mp3"
    out.mkdir(parents=True, exist_ok=True)
    tracks = sorted(f for f in mp3.iterdir() if f.is_file() and f.suffix.lower() == ".mp3")
    for i, f in enumerate(tracks, 1):
        target = out / (f.stem + ".aiff")
        print(f"Music {i}/{len(tracks)}: {f.name}")
        if target.exists() and target.stat().st_size > 0:
            continue
        tmp = target.with_suffix(".part")
        # no metadata chunks: the game reads the COMM and SSND chunks only
        subprocess.run(["ffmpeg", "-loglevel", "error", "-y", "-i", str(f), "-map_metadata", "-1",
                        "-c:a", "pcm_s16be", "-ar", "44100", "-write_id3v2", "0", "-f", "aiff", str(tmp)],
                       check=True)
        tmp.rename(target)
    print(f"Done: copy {a.output} to the Amiga and point the installer at it")


if __name__ == "__main__":
    main()
