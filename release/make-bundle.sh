#!/bin/sh
# make-bundle.sh HOMM3_FOLDER [MP3_AIFF_FOLDER]: a ready-to-run VCMI drawer WITH your own Heroes III
# data, packed as release/out/VCMI-bundle.lha, for copying to another of your own Amigas.
# It contains the game's data: for personal use only, never distribute it.
# Run make-release.sh first; the bundle is its VCMI drawer plus Data (.lod/.snd/.vid), Maps and
# the default settings. Music only if a folder of converted AIFF files is given.
# Videos converted by convert-videos.py (VIDEOS, default release/out/cvid) go into the Video
# drawer, are left out of the archives, and the intro is turned on.
set -eu
H3=${1:?usage: make-bundle.sh HOMM3_FOLDER [MP3_AIFF_FOLDER]}
AIFF=${2:-}
PORT=$(cd "$(dirname "$0")/.." && pwd)
OUT=$PORT/release/out
REL=$OUT/VCMI-V4
B=$OUT/bundle
VIDEOS=${VIDEOS:-$OUT/cvid}
[ -d "$VIDEOS" ] || VIDEOS=
LHA=${LHA:-$HOME/dev/toolchains/amigaos-gcc16/bin/lha}
[ -f "$REL/VCMI/VCMI" ] || { echo "run make-release.sh first" >&2; exit 1; }

find_dir() { # base name: subfolder in any letter case
	find "$1" -maxdepth 1 -type d -iname "$2" | head -1
}

rm -rf "$B" "$OUT/VCMI-bundle.lha"
mkdir -p "$B"
cp -r "$REL/VCMI" "$B/VCMI"
cp "$REL/VCMI.info" "$B/VCMI.info"
mkdir -p "$B/VCMI/Data" "$B/VCMI/Maps" "$B/VCMI/user/config"
cp "$REL/Defaults/settings.json" "$B/VCMI/user/config/settings.json"

D=$(find_dir "$H3" Data)
[ -n "$D" ] || { echo "no Data folder in $H3" >&2; exit 1; }
find "$D" -maxdepth 1 -type f \( -iname '*.lod' -o -iname '*.snd' \) -exec cp {} "$B/VCMI/Data/" \;
# videos without the Smacker copies of Bink videos (never played)
find "$D" -maxdepth 1 -type f -iname '*.vid' | while IFS= read -r v; do
	python3 "$PORT/release/slim-vid.py" "$v" "$B/VCMI/Data/$(basename "$v")" ${VIDEOS:+"$VIDEOS"}
done
if [ -n "$VIDEOS" ]; then
	mkdir -p "$B/VCMI/Video"
	find "$VIDEOS" -maxdepth 1 -type f \( -iname '*.avi' -o -iname '*.wav' \) -exec cp {} "$B/VCMI/Video/" \;
	python3 - "$B/VCMI/user/config/settings.json" <<'PY'
import json, sys
s = json.load(open(sys.argv[1]))
s.setdefault("video", {})["showIntro"] = True
json.dump(s, open(sys.argv[1], "w"), indent="\t")
PY
fi
M=$(find_dir "$H3" Maps)
[ -n "$M" ] && find "$M" -maxdepth 1 -type f \( -iname '*.h3m' -o -iname '*.h3c' -o -iname '*.tut' \) -exec cp {} "$B/VCMI/Maps/" \;
if [ -n "$AIFF" ]; then
	mkdir -p "$B/VCMI/Mp3"
	find "$AIFF" -maxdepth 1 -type f -iname '*.aiff' -exec cp {} "$B/VCMI/Mp3/" \;
fi

(cd "$B" && "$LHA" ao5q "$OUT/VCMI-bundle.lha" VCMI VCMI.info)
ls -l "$OUT/VCMI-bundle.lha"
