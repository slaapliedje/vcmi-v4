#!/bin/bash
# Screenshot the running emulator: emu/shot.sh NAME -> emu/out/NAME.png
E=$(cd "$(dirname "$0")" && pwd)
env -u WAYLAND_DISPLAY DISPLAY=:${EMU_DISPLAY:-97} import -window root "$E/out/${1:-shot}.png" && echo "$E/out/${1:-shot}.png"
