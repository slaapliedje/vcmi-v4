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
  Or ApolloOS R9.5: it starts about 10 seconds slower and the map runs a little slower.
- About 1.2 GB free on a hard disk partition: about 330 MB for the program and the game data,
  and about 870 MB for the music (stored uncompressed: the V4 plays it on its Arne sound chip
  without decoding). About 500 MB more for the converted videos (see below).
- The Heroes III files: copy the installed game's folder to the Amiga (network, CF/SD card,
  CD). The GOG download is a Windows installer: install it on a PC, or unpack it with
  innoextract, then copy the folder.


Which Heroes III files are needed
---------------------------------
From the installed game's folder (letter case does not matter):

    Data/H3bitmap.lod  Data/H3sprite.lod  Data/Heroes3.snd     needed (the base game)
    Data/H3ab_bmp.lod  Data/H3ab_spr.lod                       needed (Armageddon's Blade)
    Data/H3ab_ahd.snd                                          sounds of the expansions
    Data/*.vid                                                 the videos (VIDEO.VID, ...)
    Maps/*.h3m  Maps/*.h3c  Maps/*.tut                         maps, campaigns, tutorial
    Mp3/*.mp3                                                  the music

Nothing else is used: not the .exe or .dll files, not the manuals.


Installing
----------
Double-click "Install-VCMI". It asks where to put VCMI, then where your Heroes III files are,
copies what the game needs (the .lod and .snd archives, the maps) and converts the music from
MP3 to AIFF (about 30 minutes on a V4; you can skip it and convert later).

The quickest way is from your PC over the network: Install-VCMI offers "Sent from my PC with
v4send". It starts v4recv (the one in this archive, or SYS:Tools/v4recv from ApolloUpdate), which
shows a code. On the PC, run v4send (github.com/slaapliedje/v4send) in this archive's PC drawer:

    v4send heroes3                   (v4send --with videos heroes3 for the converted videos)

It finds Heroes III in your GOG library (Heroic, Galaxy) by itself, runs prepare-data.py there
(needs Python 3 and ffmpeg), so the music is converted on the PC in seconds, and sends the result
straight into the VCMI drawer: nothing is copied or converted on the Amiga afterwards.

To prepare everything on a PC by hand instead (faster for the music), run

    python3 prepare-data.py "<Heroes III folder>" VCMI-data

from the PC drawer (needs Python 3 and ffmpeg), copy VCMI-data to the Amiga, and give that
folder to the installer.

The videos: the large ones (the intro, the campaign films, 640x360 and more) are Bink and
Smacker, which the V4 decodes at only about one frame a second. prepare-data.py can convert them
to Cinepak, which the V4 plays at full speed:

    python3 prepare-data.py --videos "<Heroes III folder>" VCMI-data

This takes about half an hour on a PC with 24 threads (longer with fewer) and makes a drawer
"Video" (about 500 MB). The installer copies it and turns the intro on. Without it the small
videos in the game (the tavern, the campaign pictures) still play; the intro stays off.

To convert the music later on the Amiga, from the VCMI drawer:

    mp3toaiff "<Heroes III folder>/Mp3" Mp3


Playing
-------
Start VCMI from its icon. From a Shell, change to the VCMI drawer first (cd), then run VCMI: it
finds its files in the current drawer.

The game opens its own 800x600 screen. Starting takes about 45 seconds (VCMI reads and checks
all of its data); a new game takes another 20 seconds or so to set up.

The keys are VCMI's: see https://vcmi.eu. F4 switches to a window, which is very slow on the
V4: press F4 again to go back to the full screen.

VCMI's console commands (typed into the Shell it was started from) are off; to use them, run
"SetEnv VCMI_CONSOLE 1" before starting VCMI.

HD mode (it has a need for speed): the VCMI-HD icon starts the game with the 2x art of the
Heroes III HD Edition (2015, sold on Steam; your own copy) on a 1280x1024 screen. Install-VCMI
copies that art when the HD Edition's *_x2.pak files (from its "data" folder, about 380 MB) are
in the Data drawer of your Heroes III files; or use prepare-data.py --hd on a PC. It works, but
slowly: about 25 frames a second in the menu, under 10 on the adventure map and about 3 in
battles, so it is mostly for looking at the art for now. It needs nearly all of the 512 MB (on
CoffinOS it has run out of memory at the start of a battle), and quitting from a battle can
hang. The normal VCMI icon is not affected.

Settings and saved games are in the drawer "user". If something goes wrong, the log is
user/cache/VCMI_Client_log.txt.


Known limits
------------
- Without the converted videos, the intro at startup is off (it would play at about one frame
  a second) and the campaign films are slow. Convert them on a PC (see Installing). The intro
  is turned on or off in user/config/settings.json ("video": {"showIntro": true}).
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
