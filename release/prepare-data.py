#!/usr/bin/env python3
"""Prepare Heroes of Might and Magic III data for VCMI on the Apollo Vampire V4, on a PC.

    python3 prepare-data.py HOMM3_FOLDER OUTPUT_FOLDER [--no-music] [--videos] [--hd HD_FOLDER] [-j JOBS]

HOMM3_FOLDER is an installed copy of the game (Shadow of the Dragon or Complete, e.g. from GOG).
OUTPUT_FOLDER receives what VCMI needs, ready to copy to the Amiga:
    Data/   the .lod, .snd and .vid archives (graphics, sounds, videos)
    Maps/   the maps and campaigns
    Mp3/    the music as 16-bit PCM AIFF, 44.1 kHz: the Amiga plays it on Arne without decoding
            (named NAME.aiff, as the game looks for it)
    Video/  with --videos: the large videos converted to Cinepak (NAME.avi, sound as NAME.wav),
            which the V4 plays at full speed; the original Bink and Smacker ones at 640x360 and
            more play at about one frame a second. Encoding is slow: about half an hour with 24 threads.
With --hd, HD_FOLDER (the "data" folder of the Steam HD Edition) gives its 2x art for the optional HD
mode (about 380 MB: Data/*_x2.pak, Data/flags, Data/spriteFlagsInfo.txt).
The music and the videos need ffmpeg (https://ffmpeg.org) on the PATH; without it, use --no-music
and let the installer on the Amiga convert the MP3 files instead (slower).
The video archives (.vid) are copied without the videos never played on the V4: the Smacker
copies of Bink videos, and with --videos the ones converted.
"""
import argparse
import shutil
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent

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
    ap.add_argument("--videos", action="store_true", help="convert the large videos to Cinepak (slow)")
    ap.add_argument("--hd", type=Path, metavar="HD_FOLDER",
                    help="data folder of the Steam HD Edition: copy its 2x art for the HD mode")
    ap.add_argument("-j", "--jobs", type=int, help="videos encoded at a time (default: all cores)")
    a = ap.parse_args()
    sys.stdout.reconfigure(line_buffering=True)  # in order with the converters' output

    data = find_dir(a.homm3, "Data")
    if not data:
        sys.exit(f"No Data folder in {a.homm3}: point this at the installed game, not at the installer")
    present = {f.name.lower() for f in data.iterdir()}
    missing = [f for f in REQUIRED + EXPANSION if f not in present]
    if missing:
        sys.exit(f"Missing from {data}: {', '.join(missing)}. VCMI needs Shadow of the Dragon or the Complete edition")

    if (a.videos or not a.no_music) and not shutil.which("ffmpeg"):
        sys.exit("ffmpeg not found: install it, or run with --no-music (and without --videos)")
    print(f"Data: {copy_files(data, a.output / 'Data', {'.lod', '.snd'})} archives")
    vids = sorted(f for f in data.iterdir() if f.is_file() and f.suffix.lower() == ".vid")
    video = a.output / "Video"
    if a.videos and vids:
        print("Videos: converting the large ones to Cinepak (this takes a while)")
        video.mkdir(parents=True, exist_ok=True)
        jobs = ["-j", str(a.jobs)] if a.jobs else []
        subprocess.run([sys.executable, str(HERE / "convert-videos.py"), str(video)] + [str(v) for v in vids] + jobs,
                       check=True)
    for v in vids:
        subprocess.run([sys.executable, str(HERE / "slim-vid.py"), str(v), str(a.output / "Data" / v.name)]
                       + ([str(video)] if a.videos else []), check=True)
    if a.hd:
        out = a.output / "Data"
        paks = 0
        loc = find_dir(a.hd, "LOC")
        roots = [a.hd] + ([d for d in sorted(loc.iterdir()) if d.is_dir() and d.name.upper() == "EN"] if loc else [])
        for root in roots:
            for f in sorted(root.iterdir()):
                if f.is_file() and f.name.lower().endswith("_x2.pak"):
                    shutil.copy2(f, out / f.name)
                    paks += 1
        info = a.hd / "spriteFlagsInfo.txt"
        if info.is_file():
            shutil.copy2(info, out / info.name)
        flags = find_dir(a.hd, "flags")
        if flags:
            copy_files(flags, out / "flags", {".png"})
        if not paks:
            sys.exit(f"no *_x2.pak files in {a.hd}: --hd needs the HD Edition's data folder")
        print(f"HD art: {paks} archives (2x)")
    maps = find_dir(a.homm3, "Maps")
    if maps:
        print(f"Maps: {copy_files(maps, a.output / 'Maps', {'.h3m', '.h3c', '.tut'})} maps, campaigns and the tutorial")
    else:
        print("Maps: none found (the game still offers random maps)")

    mp3 = find_dir(a.homm3, "Mp3")
    if a.no_music or not mp3:
        print("Music: skipped" if a.no_music else "Music: no Mp3 folder found")
        print(f"Done: copy {a.output} to the Amiga and point the installer at it")
        return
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
