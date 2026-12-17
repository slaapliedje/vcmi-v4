# VCMI for the Apollo Vampire V4

A port of [VCMI](https://github.com/vcmi/vcmi), the open engine for Heroes of Might and Magic III,
to the Apollo Vampire V4 (68080 CPU, SAGA chipset) running AmigaOS 3.x.

You need your own copy of Heroes III (Shadow of the Dragon or Complete, for example from GOG).
The releases contain no Heroes III data. Download `VCMI-V4.lha` from the
[releases](../../releases), unpack it on the Amiga and run `Install-VCMI`; `ReadMe.txt` in the
archive explains the rest.

## Screenshots

Taken on a V4 Standalone under CoffinOS, 800x600 in 16 bits (the counter in the bottom left
corner is VCMI's frame rate).

<img src="docs/screenshots/menu.png" width="49%" alt="Main menu"> <img src="docs/screenshots/scenarios.png" width="49%" alt="Choosing a scenario">
<img src="docs/screenshots/map.png" width="49%" alt="Adventure map"> <img src="docs/screenshots/battle.png" width="49%" alt="Battle">

## What is different from upstream VCMI

- **Display:** frames are drawn as RGB565 into three buffers in fast RAM and shown through SAGA's
  chunky plane pointer (`$DFF1EC`), with the display mode written to `GFXMODE` (`$DFF1F4`).
  The battlefield records its drawing calls and redraws only the areas that changed since the
  frame in the buffer it draws into.
- **Sprites:** HoMM3's 8-bit sprites are converted once to RGB565 with `$F81F` as the transparent
  colour and 1-bit shadow masks, then drawn with `MOVE16.WM` on cores that have it (AMMX
  `load`/`storem3` otherwise).
- **Copies:** `memcpy` and rectangle copies with `MOVE16`, `MOVE16.count` and `dbra.l` loops, as
  the core developer recommends.
- **Sound:** effects and music play on Arne's hardware channels; the music is converted to 16-bit
  PCM AIFF so that it needs no decoding.
- **Video:** ffmpeg with the Smacker, Bink and Cinepak decoders; the large videos can be converted to
  Cinepak on a PC (`release/convert-videos.py`), which the V4 plays at full speed. Frames are converted to RGB565 (and
  scaled) with lookup tables, because swscale has no fast path to big-endian RGB565.
- **System:** dlmalloc instead of newlib's allocator, timers on the E clock, in-process network
  instead of TCP, thread priorities so the AI thinks in the GUI's spare time.

- **Startup:** file streams have their own 32 KB read buffer, because seek/tell through
  `std::filebuf` became a DOS call for every field of the archive indexes. The console thread
  starts only when `VCMI_CONSOLE` is set.

## HD mode (it has a need for speed)

`VCMI_HD` draws VCMI with the 2x art of the 2015 HD Edition (your own copy) at 1600x1280 and shows
it at 1280x1024, 50 Hz (the VCMI-HD icon; Install-VCMI copies the HD art when it finds it). It
works, but slowly. Measured on ApolloOS R9.5: menu about 26 FPS, adventure map 10 FPS, battles
about 3 FPS. It needs nearly all of the 512 MB: on CoffinOS it has run out of memory at the start
of a battle (ApolloOS went down to 28 MB free and carried on), and in an HD battle the quit request
was not acted on. Normal 800x600 play is not affected.

## ApolloOS

CoffinOS (AmigaOS 3.x) and ApolloOS R9.5 (core 12846) both work. Tested on ApolloOS: a new game,
the adventure map, a battle, music and sound effects. Frame rates there: menu 60 FPS, map 44 FPS
(CoffinOS 53), battle 50 FPS (CoffinOS 54); launch to menu 54 s (CoffinOS 42 s). Two ApolloOS
problems are worked around. ApolloOS's cybergraphics returns no mode for 800x600x16, so SDL picks
the mode itself. And ApolloOS never freed a thread that libpthread had started (1 MB each): the
port builds libpthread with `NP_CloseInput, FALSE`
(`compat/patches/aros-stuff-pthread-closeinput.patch`, upstream as AmigaPorts/aros-stuff#24).

## Layout

| Path | Contents |
|---|---|
| `patches/vcmi-amiga.patch` | The changes to VCMI, against upstream commit `bb42a42` |
| `cmake/` | CMake toolchain file for m68k-amigaos GCC 16.2 and build additions |
| `compat/` | Compatibility layer: allocator, timers, copy routines, POSIX gaps, SDK headers, patches for SDL2, SDL_mixer and Boost |
| `deps/build-deps.sh` | Downloads and cross-builds every library into `sysroot/` |
| `tbb-shim/` | Stand-in for Intel TBB |
| `release/` | Installer script, ReadMe, icon maker, MP3-to-AIFF converters (Amiga and PC), release script |
| `smoke/`, `harness/` | Test programs |
| `tools/` | V4 tools: profiler, probes, task lister, remote reset |
| `emu/` | Amiberry test rig |

## Building

1. Build the [AmigaPorts m68k-amigaos-gcc](https://github.com/AmigaPorts/m68k-amigaos-gcc)
   toolchain with GCC 16.2 and `THREADS=posix`, installed to `~/dev/toolchains/amigaos-gcc16`
   (or set `AMIGA_TC`).
2. Build the libraries: `deps/build-deps.sh`
3. Check out VCMI at commit `bb42a42` next to this repository and apply the patch:
   `git -C ../vcmi apply ../port/patches/vcmi-amiga.patch`
4. Configure and build the client:

   ```sh
   cmake -S ../vcmi -B build-lib -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo \
     -DCMAKE_TOOLCHAIN_FILE=$PWD/cmake/amigaos-gcc16.cmake \
     -DCMAKE_PROJECT_INCLUDE=$PWD/cmake/amiga-extras.cmake \
     -DENABLE_LAUNCHER=OFF -DENABLE_EDITOR=OFF -DENABLE_LOBBY=OFF \
     -DENABLE_TRANSLATIONS=OFF -DENABLE_MMAI=OFF -DENABLE_DISCORD=OFF -DENABLE_TEST=OFF \
     -DENABLE_STATIC_LIBS=ON
   ninja -C build-lib vcmiclient
   ```
5. Assemble a release: `release/make-release.sh VERSION [SOURCE_URL]`

## Thanks

Special thanks to BigGun and the Apollo Team, for the Vampire and for their help with this port.

## Licence

GPL version 2 or later, like VCMI (see `LICENSE`). The libraries keep their own licences; the
release archive carries them in `VCMI/licenses`.
