#!/bin/bash
# Send one IPC command to the running emulator: emu/ipc.sh GET_CPU_REGS
E=$(cd "$(dirname "$0")" && pwd)
XDG_RUNTIME_DIR=$E/out/xdg exec python3 "$E/ipc.py" "$@"
