#!/bin/bash
# Run one job in the emulated Amiga (68060 + 68060.library, uaegfx RTG, OS 3.2) on a private Xvfb.
#   [TIMEOUT=s] [UAE="opt=val\nopt=val"] emu/run.sh <job-file>
# Output: emu/out/job.log (written when the job ends), amiberry.log, final.png (screen when the
# emulator had to be killed); VCMI logs in emu/vcmi/user/cache.
# While it runs: emu/shot.sh NAME, emu/ipc.sh CMD, touch emu/out/quit (VCMI quits).
set -euo pipefail
E=$(cd "$(dirname "$0")" && pwd)
cp "$1" "$E/boot/S/Job"
cfg=$E/out/run.uae; cp "$E/vcmi.uae" "$cfg"; [ -n "${UAE:-}" ] && printf "%b\n" "$UAE" >> "$cfg"
rm -f "$E/out/job.log" "$E/out/quit" "$E/out/final.png"
DISP=:${EMU_DISPLAY:-97}
XDG=$E/out/xdg; mkdir -p "$XDG"; chmod 700 "$XDG"
Xvfb $DISP -screen 0 1280x1024x24 -nolisten tcp > "$E/out/xvfb.log" 2>&1 &
XVFB=$!
trap 'kill $XVFB 2>/dev/null || true' EXIT
for i in $(seq 1 50); do [ -e /tmp/.X11-unix/X${DISP#:} ] && break; sleep 0.1; done
t0=$(date +%s)
env -u WAYLAND_DISPLAY DISPLAY=$DISP SDL_VIDEODRIVER=x11 XDG_RUNTIME_DIR="$XDG" \
  amiberry --log -G -f "$cfg" > "$E/out/amiberry.log" 2>&1 &
EMU=$!
status=exited
while kill -0 $EMU 2>/dev/null; do
  if [ $(( $(date +%s) - t0 )) -ge "${TIMEOUT:-1800}" ]; then
    "$E/shot.sh" final >/dev/null 2>&1 || true
    kill -9 $EMU 2>/dev/null || true; status="KILLED after ${TIMEOUT:-1800} s (screen: out/final.png)"
    break
  fi
  sleep 1
done
wait $EMU 2>/dev/null || true
echo "emulator: $(( $(date +%s) - t0 )) s, $status"
cat "$E/out/job.log" 2>/dev/null || true
