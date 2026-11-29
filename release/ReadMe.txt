VCMI for the Apollo Vampire V4
==============================

VCMI is an open source engine for Heroes of Might and Magic III (https://vcmi.eu). This is a
port to the Apollo Vampire V4 (68080, SAGA), version %VERSION%, built from VCMI 1.8.0 (upstream
commit bb42a42) with changes for the V4.

You need your own copy of Heroes III: Shadow of the Dragon or the Complete edition, for example
from GOG. This archive contains no Heroes III data.


What you need
-------------
- An Apollo Vampire V4 (Standalone, or a V4 accelerator with SAGA) with 512 MB of fast RAM.
- AmigaOS 3.x (tested on CoffinOS r65) with Picasso96 and an 800x600 16-bit screen mode.
- About 1.2 GB free on a hard disk partition: about 330 MB for the program and the game data,
  and about 870 MB for the music (stored uncompressed: the V4 plays it on its Arne sound chip
  without decoding).
- The Heroes III files: copy the installed game's folder to the Amiga (network, CF/SD card,
  CD). The GOG download is a Windows installer: install it on a PC, or unpack it with
  innoextract, then copy the folder.


Installing
----------
Double-click "Install-VCMI". It asks where to put VCMI, then where your Heroes III files are,
copies what the game needs (the .lod and .snd archives, the maps) and converts the music from
MP3 to AIFF (about 30 minutes on a V4; you can skip it and convert later).

To prepare everything on a PC instead (faster for the music), run

    python3 prepare-data.py "<Heroes III folder>" VCMI-data

from the PC drawer (needs Python 3 and ffmpeg), copy VCMI-data to the Amiga, and give that
folder to the installer.

To convert the music later on the Amiga, from the VCMI drawer:

    mp3toaiff "<Heroes III folder>/Mp3" Mp3


Playing
-------
Start VCMI from its icon. From a Shell, change to the VCMI drawer first (cd), then run VCMI: it
finds its files in the current drawer.

The game opens its own 800x600 screen. The first start takes about a minute (VCMI reads and
checks all of its data); a new game takes another 20 seconds or so to set up.

The keys are VCMI's: see https://vcmi.eu. F4 switches to a window, which is very slow on the
V4: press F4 again to go back to the full screen.

Settings and saved games are in the drawer "user". If something goes wrong, the log is
user/cache/VCMI_Client_log.txt.


Known limits
------------
- The intro video at startup is off: at full screen it plays too slowly. It can be turned on in
  user/config/settings.json ("video": {"showIntro": true}). The videos inside the game play.
- No online lobby; hot seat and games against the computer work.
- Computer players think for several seconds per turn, longer on big maps.


Source code
-----------
VCMI is free software under the GNU General Public License, version 2 or later (see
licenses/VCMI-license.txt). The source of this port, and this release, are at

    %SOURCEURL%

That is the patch against VCMI upstream commit bb42a42, the compatibility layer, the build
scripts of all libraries with their patches, and the tools. Licences of the libraries are in
licenses/.


Thanks
------
Special thanks to BigGun and the Apollo Team, for the Vampire and for their help with this port:
the SAGA display, MOVE16 and the 68080 way of writing copy loops.

VCMI is made by the VCMI team (https://github.com/vcmi/vcmi). Heroes of Might and Magic is a
trademark of its owners; this project is not affiliated with them.
