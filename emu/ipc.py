#!/usr/bin/env python3
"""Send one command to a running Amiberry over its IPC socket and print the reply.
Arguments are tab-separated on the wire (the server upper-cases the command word).

Usage: emu/ipc.py <COMMAND> [args...]
   e.g. emu/ipc.py HELP
        emu/ipc.py SCREENSHOT /tmp/shot.png
"""
import os
import socket
import sys

SOCK = os.path.join(os.environ.get("XDG_RUNTIME_DIR", "/run/user/1000"), "amiberry.sock")


def send(line: str, timeout: float = 10.0) -> str:
    with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as s:
        s.settimeout(timeout)
        s.connect(SOCK)
        s.sendall((line + "\n").encode())
        chunks = []
        try:
            while True:
                data = s.recv(65536)
                if not data:
                    break
                chunks.append(data)
                if data.endswith(b"\n"):
                    break  # Amiberry 8.5 keeps the socket open after one reply line
        except socket.timeout:
            pass
        return b"".join(chunks).decode(errors="replace")


if __name__ == "__main__":
    print(send("\t".join(sys.argv[1:])), end="")
