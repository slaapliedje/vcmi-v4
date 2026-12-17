#!/bin/sh
# make-release.sh VERSION: assembles the release drawer port/release/out/VCMI-V4 (program, VCMI's
# own data, icons, installer, licences) and the source archive port/release/out/VCMI-V4-src.tar.gz.
# The LHA archive itself is packed on the Amiga (LhA keeps Amiga protection bits and comments):
#   LhA -r a VCMI-V4.lha VCMI-V4 VCMI-V4.info
set -eu
VERSION=${1:?usage: make-release.sh VERSION [SOURCE_URL]}
SOURCEURL=${2:-"(the GitHub address of the port, to be filled in)"}
PORT=$(cd "$(dirname "$0")/.." && pwd)
VCMI=$PORT/../vcmi
OUT=$PORT/release/out
R=$OUT/VCMI-V4
STRIP=${STRIP:-$HOME/dev/toolchains/amigaos-gcc16/bin/m68k-amigaos-strip}
CC=${CC:-$HOME/dev/toolchains/amigaos-gcc16/bin/m68k-amigaos-gcc}
ICON=$VCMI/clientapp/icons/vcmiclient.64x64.png
MKICON="python3 $PORT/release/mkicon.py make"
V4SEND=${V4SEND:-$PORT/../../v4send}   # v4recv, to receive the files from v4send on a PC (github.com/slaapliedje/v4send)

rm -rf "$R" "$OUT/VCMI-V4-src.tar.gz"
mkdir -p "$R/VCMI/licenses" "$R/Defaults" "$R/PC"

# program and converter
"$STRIP" -o "$R/VCMI/VCMI" "$PORT/build-lib/bin/vcmiclient"
"$CC" -m68060 -mhard-float -mcrt=newlib -O2 -fomit-frame-pointer -Wall -Wno-unused-function \
	-I "$PORT/deps/src/SDL_mixer/src/codecs/minimp3" -o "$R/VCMI/mp3toaiff" "$PORT/release/mp3toaiff.c"
"$STRIP" "$R/VCMI/mp3toaiff"

# VCMI's own data (no Heroes III data)
cp -r "$VCMI/config" "$R/VCMI/config"
mkdir -p "$R/VCMI/Mods"
cp -r "$VCMI/Mods/vcmi" "$R/VCMI/Mods/vcmi"
cp -r "$VCMI/scripts" "$R/VCMI/scripts"

# texts
sed -e "s/%VERSION%/$VERSION/" -e "s|%SOURCEURL%|$SOURCEURL|" "$PORT/release/ReadMe.txt" > "$R/ReadMe.txt"
cp "$R/ReadMe.txt" "$R/VCMI/ReadMe.txt"
sed "s/%VERSION%/$VERSION/" "$PORT/release/Install-VCMI" > "$R/Install-VCMI"
cp "$PORT/release/defaults/settings.json" "$R/Defaults/settings.json"
python3 - "$R/Defaults/settings.json" "$R/Defaults/settings-intro.json" <<'PY'
import json, sys
s = json.load(open(sys.argv[1]))
s.setdefault("video", {})["showIntro"] = True
json.dump(s, open(sys.argv[2], "w"), indent="\t")
PY
cp "$PORT/release/VCMI-HD" "$R/VCMI/VCMI-HD"
cp "$PORT/release/prepare-data.py" "$PORT/release/convert-videos.py" "$PORT/release/slim-vid.py" "$PORT/release/heroes3.manifest" "$R/PC/"
# v4recv next to the installer (it also uses SYS:Tools/v4recv from ApolloUpdate), with its icon
make -s -C "$V4SEND" build/amiga/v4recv build/mkicon
cp "$V4SEND/build/amiga/v4recv" "$R/v4recv" && "$V4SEND/build/mkicon" "$R/v4recv.info"

# licences
L=$R/VCMI/licenses
D=$PORT/deps/src
cp "$VCMI/license.txt" "$L/VCMI-license.txt"
cp "$VCMI/AUTHORS.h" "$L/VCMI-AUTHORS.txt"
cp "$D/sdl2-aos3-feature/LICENSE.txt" "$L/SDL2.txt"
cp "$D/SDL_mixer/LICENSE.txt" "$L/SDL_mixer.txt"
cp "$D/SDL_image/LICENSE.txt" "$L/SDL_image.txt"
cp "$D/SDL_ttf/LICENSE.txt" "$L/SDL_ttf.txt"
for f in "$D"/SDL_ttf/external/freetype/LICENSE.TXT "$D"/SDL_ttf/external/freetype/docs/FTL.TXT; do
	[ -f "$f" ] && cp "$f" "$L/freetype-$(basename "$f")"
done
cp "$D/boost_1_86_0/LICENSE_1_0.txt" "$L/Boost.txt"
sed -n '/^\* Copyright (C) 1994-/,/SOFTWARE\./p' "$D/lua-5.4.7/src/lua.h" > "$L/Lua.txt"
cp "$D/libiconv-1.17/COPYING.LIB" "$L/libiconv-LGPL.txt"
cp "$D/zlib-1.3.1/LICENSE" "$L/zlib.txt"
cp "$D/libsquish-1.15/LICENSE.txt" "$L/libsquish.txt"
cp "$D/SDL_mixer/src/codecs/minimp3/LICENSE" "$L/minimp3-CC0.txt"
sed -n '1,/^\*\//p' "$D/dlmalloc/malloc.c" | head -12 > "$L/dlmalloc.txt"

# icons: VCMI's own logo (GPL, from the VCMI repository)
$MKICON tool "$ICON" "$R/VCMI/VCMI.info" --stack 65536 > /dev/null
$MKICON project "$ICON" "$R/VCMI/VCMI-HD.info" --tool C:IconX --stack 65536 > /dev/null
$MKICON drawer "$ICON" "$R/VCMI.info" > /dev/null
$MKICON drawer "$ICON" "$R/Defaults/VCMI.info" > /dev/null
$MKICON drawer "$ICON" "$OUT/VCMI-V4.info" > /dev/null
$MKICON project "$ICON" "$R/Install-VCMI.info" --tool C:Installer --tt APPNAME=VCMI --tt MINUSER=AVERAGE --tt DEFUSER=AVERAGE > /dev/null
$MKICON project "$ICON" "$R/ReadMe.txt.info" --tool SYS:Utilities/MultiView > /dev/null
cp "$R/ReadMe.txt.info" "$R/VCMI/ReadMe.txt.info"

# source: the port repository as committed (it holds the VCMI patch); published with the binary
git -C "$PORT" archive --format=tar --prefix=VCMI-V4-src/ HEAD | gzip -9 > "$OUT/VCMI-V4-src.tar.gz"

du -sh "$R" "$OUT/VCMI-V4-src.tar.gz"
