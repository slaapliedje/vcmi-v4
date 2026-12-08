#!/bin/bash
# Cross-build VCMI's dependencies for AmigaOS / Vampire V4 (GCC 16.2, newlib) into port/sysroot.
#   ./build-deps.sh            build everything not built yet
#   ./build-deps.sh boost      (re)build one package: pthread zlib minizip iconv boost lua tbb ffmpeg
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
PORT=$(dirname "$HERE")
TC=$HOME/dev/toolchains/amigaos-gcc16
SYSROOT=$PORT/sysroot
SRC=$HERE/src
DL=$HERE/download
STAMP=$HERE/stamps
JOBS=$(nproc)
mkdir -p "$SYSROOT"/{include,lib} "$SRC" "$DL" "$STAMP"

export PATH=$TC/bin:$PATH
HOST=m68k-amigaos
CPU="-m68060 -mhard-float -mcrt=newlib"
POSIX="-D_GNU_SOURCE"   # newlib hides usleep/ftruncate/symlink/... otherwise (g++ on glibc defines it implicitly)
export CC="$HOST-gcc" CXX="$HOST-g++" AR="$HOST-ar" RANLIB="$HOST-ranlib" STRIP="$HOST-strip"
# int32_t = int everywhere (see compat/include/amiga_ilp32_types.h); C++ symbol names depend on it
ILP32="-include $PORT/compat/include/amiga_ilp32_types.h"
export CFLAGS="$CPU $ILP32 -O2 -fomit-frame-pointer" CXXFLAGS="$CPU $ILP32 -O2 -fomit-frame-pointer"
export LDFLAGS="$CPU"
# port/compat: pthread.h without cancellation macros, POSIX Boost platform config
mkdir -p "$SYSROOT/include" && cp "$PORT"/compat/include/pthread.h "$SYSROOT/include/"

ZLIB_V=1.3.1
ICONV_V=1.17
BOOST_V=1.86.0
LUA_V=5.4.7
FFMPEG_V=7.1.1
AROS_STUFF_COMMIT=10a3e262c49e7778034d033691a1e16a6dc7c0c6

fetch() { # url sha256
	local f=$DL/$(basename "$1")
	[ -f "$f" ] || curl -fL --retry 3 -o "$f" "$1"
	echo "$2  $f" | sha256sum -c --quiet -
	echo "$f"
}
unpack() { # archive -> dir name printed
	local d=$SRC/$2
	[ -d "$d" ] || tar -xf "$1" -C "$SRC"
	echo "$d"
}
done_() { touch "$STAMP/$1"; echo "== $1 done"; }
want() { [ -n "${ONLY:-}" ] && { [ "$ONLY" = "$1" ]; return; }; [ ! -f "$STAMP/$1" ]; }

build_zlib() {
	local a; a=$(fetch https://zlib.net/fossils/zlib-$ZLIB_V.tar.gz 9a93b2b7dfdac77ceba5a558a580e74667dd6fede4585b91eefb60f03b72df23)
	local d; d=$(unpack "$a" zlib-$ZLIB_V)
	cd "$d"
	make distclean >/dev/null 2>&1 || true
	CHOST=$HOST ./configure --static --prefix="$SYSROOT"
	make -j"$JOBS" libz.a
	make install
	done_ zlib
}

build_minizip() { # zlib's contrib/minizip; VCMI looks for <minizip/unzip.h> and libminizip
	local d=$SRC/zlib-$ZLIB_V/contrib/minizip b=$SRC/minizip-build
	rm -rf "$b"; mkdir -p "$b" "$SYSROOT/include/minizip"
	for f in ioapi unzip zip; do
		$CC $CFLAGS -DIOAPI_NO_64 -DUSE_FILE32API -I"$SYSROOT/include" -c "$d/$f.c" -o "$b/$f.o"
	done
	$AR rcs "$SYSROOT/lib/libminizip.a" "$b"/*.o
	cp "$d"/{ioapi,unzip,zip,crypt}.h "$SYSROOT/include/minizip/"
	done_ minizip
}

build_iconv() {
	local a; a=$(fetch https://ftp.gnu.org/pub/gnu/libiconv/libiconv-$ICONV_V.tar.gz 8f74213b56238c85a50a5329f77e06198771e70dd9a739779f4c02f65d971313)
	local d; d=$(unpack "$a" libiconv-$ICONV_V)
	cd "$d"
	make distclean >/dev/null 2>&1 || true
	# K&R "extern size_t mbrtowc ();" is a conflicting (void) prototype under GCC 15+'s default C23
	CFLAGS="$CFLAGS -std=gnu17" ./configure --host=$HOST --prefix="$SYSROOT" --enable-static --disable-shared --disable-nls
	make -j"$JOBS" -C libcharset   # provides localcharset.h for lib/
	cp libcharset/include/localcharset.h include/   # the top-level Makefile normally does this
	make -j"$JOBS" -C lib
	make -C lib install
	cp include/iconv.h "$SYSROOT/include/"
	cp libcharset/include/localcharset.h "$SYSROOT/include/" 2>/dev/null || true
	cp libcharset/lib/.libs/libcharset.a "$SYSROOT/lib/" 2>/dev/null || true
	done_ iconv
}

build_boost() {
	local u=${BOOST_V//./_}
	local a; a=$(fetch https://archives.boost.io/release/$BOOST_V/source/boost_$u.tar.bz2 1bed88e40401b2cb7a1f76d4bab499e352fa4d0c5f31c0dbae64e24d34d7513b)
	local d; d=$(unpack "$a" boost_$u)
	cd "$d"
	# Boost's 2002 AmigaOS config disables threads, <cwchar> and std::wstring; use ours (POSIX + pthreads)
	cp "$PORT/compat/include/boost_platform_amigaos.hpp" boost/config/platform/amigaos.hpp
	# b2's feature checks only compile: newlib declares fdopendir() but doesn't implement it
	sed -i '/has_fdopendir_nofollow/d' libs/filesystem/build/Jamfile.v2
	for pf in "$PORT"/compat/patches/boost-*.patch; do patch -p1 -N -r - < "$pf" || true; done
	[ -x b2 ] || ./bootstrap.sh --with-libraries=filesystem,program_options >/dev/null
	cat > user-config.jam <<EOF
using gcc : amiga : $TC/bin/$HOST-g++ : <archiver>$TC/bin/$HOST-ar <ranlib>$TC/bin/$HOST-ranlib ;
EOF
	./b2 -j"$JOBS" --user-config=user-config.jam --prefix="$SYSROOT" \
		toolset=gcc-amiga address-model=32 target-os=linux threading=multi link=static runtime-link=static variant=release \
		cxxflags="$CXXFLAGS -std=c++20 $POSIX -I$SYSROOT/include" cflags="$CFLAGS -I$SYSROOT/include" \
		--with-filesystem --with-program_options \
		-sNO_BZIP2=1 install || true
	for l in filesystem program_options; do [ -f "$SYSROOT/lib/libboost_$l.a" ] || { echo "!! libboost_$l.a missing"; return 1; }; done
	done_ boost
}

build_lua() {
	local a; a=$(fetch https://www.lua.org/ftp/lua-$LUA_V.tar.gz 9fbf5e28ef86c69858f6d3d34eccc32e911c1a28b4120ff3e84aaa70cfbf1e30)
	local d; d=$(unpack "$a" lua-$LUA_V)
	cd "$d/src"
	make clean >/dev/null
	make -j"$JOBS" liblua.a CC="$CC" AR="$AR rcu" RANLIB="$RANLIB" MYCFLAGS="$CFLAGS" MYLIBS=   # no LUA_USE_C89: it shrinks lua_Integer to 32 bits while VCMI compiles against the stock luaconf.h
	cp liblua.a "$SYSROOT/lib/"
	cp lua.h luaconf.h lualib.h lauxlib.h lua.hpp "$SYSROOT/include/"
	done_ lua
}

build_compat() { # port/compat: libc gaps (libvcmicompat.a) and header fixes
	local b=$SRC/compat-build; rm -rf "$b"; mkdir -p "$b"
	# dlmalloc replaces newlib's allocator (compat/src/dlmalloc_amiga.c includes it from here)
	local m; m=$(fetch https://gee.cs.oswego.edu/pub/misc/malloc-2.8.6.c 103602c3fcbe200d5e257cdd7353d84bcc033d887bea3b245321319bf5401f47)
	mkdir -p "$SRC/dlmalloc"; cp "$m" "$SRC/dlmalloc/malloc.c"
	# throwcount.c sits between a throw and its catch: it needs unwind tables (-fexceptions)
	for f in "$PORT"/compat/src/*.c; do x=; [ "$(basename "$f")" = throwcount.c ] && x=-fexceptions; $CC $CFLAGS $x -c "$f" -o "$b/$(basename "${f%.c}").o"; done
	$AR rcs "$SYSROOT/lib/libvcmicompat.a" "$b"/*.o
	cp "$PORT"/compat/include/pthread.h "$PORT"/compat/include/amiga_ilp32_types.h "$PORT"/compat/include/vcmi_fastcopy.h "$SYSROOT/include/"
	cp -r "$PORT"/compat/amiga-sdk/include/. "$SYSROOT/include/"   # CyberGraphX, SDI, AHI headers
	done_ compat
}

# --- SDL2 stack -------------------------------------------------------------------------
cmake_dep() { # name srcdir [cmake args...]: configure, build and install a CMake project into the sysroot
	local name=$1 src=$2; shift 2
	rm -rf "$HERE/build-$name"; mkdir -p "$HERE/build-$name"; cd "$HERE/build-$name"
	cmake -G Ninja "$src" -DCMAKE_TOOLCHAIN_FILE="$PORT/cmake/amigaos-gcc16.cmake" -DCMAKE_BUILD_TYPE=Release \
		-DCMAKE_INSTALL_PREFIX="$SYSROOT" -DBUILD_SHARED_LIBS=OFF -DSDL2_DIR="$SYSROOT/lib/cmake/SDL2" "$@"
	ninja && ninja install
}

build_sdl2() { # AmigaPorts SDL2 2.33 for AmigaOS 3 (RTG video, AHI/Paula audio, Exec threads)
	local d=$SRC/sdl2-aos3-feature
	[ -d "$d" ] || git clone -q --depth 3 -b feature/AmigaOS3 https://github.com/AmigaPorts/SDL "$d"
	(cd "$d" && git apply --check "$PORT/compat/patches/sdl2-aos3-gcc16.patch" 2>/dev/null && git apply "$PORT/compat/patches/sdl2-aos3-gcc16.patch" || true)
	cmake_dep sdl2 "$d" -DAMIGAOS3=ON -DSDL_AMIGAOS3_LIBRARY=OFF -DSDL_AMIGAOS3_AGA=OFF -DSDL_SHARED=OFF -DSDL_STATIC=ON -DSDL_TEST=OFF -DSDL_TESTS=OFF
	done_ sdl2
}

sdl_addon() { # repo branch
	[ -d "$SRC/$1" ] || git clone -q --depth 1 -b "$2" --recurse-submodules --shallow-submodules "https://github.com/libsdl-org/$1" "$SRC/$1"
}

build_sdl2_image() { # PNG/JPG through the built-in stb decoder
	sdl_addon SDL_image release-2.8.x
	cmake_dep SDL_image "$SRC/SDL_image" -DSDL2IMAGE_VENDORED=OFF -DSDL2IMAGE_BACKEND_STB=ON -DSDL2IMAGE_AVIF=OFF -DSDL2IMAGE_JXL=OFF \
		-DSDL2IMAGE_TIF=OFF -DSDL2IMAGE_WEBP=OFF -DSDL2IMAGE_SAMPLES=OFF -DSDL2IMAGE_TESTS=OFF
	done_ sdl2_image
}

build_sdl2_mixer() { # WAV, MP3 (dr_mp3) and OGG (stb_vorbis), all built in
	sdl_addon SDL_mixer release-2.8.x
	# release-2.8.x sizes Mix_LoadWAV's conversion buffer from an unset wavecvt.len (heap overrun);
	# fixed on the SDL2 branch by 04a5288d6 (PR #913), not cherry-picked to 2.8.x
	(cd "$SRC/SDL_mixer" && git apply --check "$PORT/compat/patches/sdl2-mixer-loadwav-alloc.patch" 2>/dev/null && git apply "$PORT/compat/patches/sdl2-mixer-loadwav-alloc.patch" || true)
	cmake_dep SDL_mixer "$SRC/SDL_mixer" -DSDL2MIXER_VENDORED=OFF -DSDL2MIXER_OPUS=OFF -DSDL2MIXER_FLAC=OFF -DSDL2MIXER_MOD=OFF \
		-DSDL2MIXER_MIDI=OFF -DSDL2MIXER_WAVPACK=OFF -DSDL2MIXER_GME=OFF -DSDL2MIXER_VORBIS=STB -DSDL2MIXER_MP3=ON \
		-DSDL2MIXER_MP3_DRMP3=ON -DSDL2MIXER_MP3_MPG123=OFF -DSDL2MIXER_SAMPLES=OFF
	done_ sdl2_mixer
}

build_sdl2_ttf() { # bundled FreeType, no HarfBuzz
	sdl_addon SDL_ttf release-2.24.x
	cmake_dep SDL_ttf "$SRC/SDL_ttf" -DSDL2TTF_VENDORED=ON -DSDL2TTF_HARFBUZZ=OFF -DSDL2TTF_SAMPLES=OFF
	done_ sdl2_ttf
}

build_libsquish() { # DXT decoding for HD Edition assets (VCMI client)
	local a; a=$(fetch https://downloads.sourceforge.net/project/libsquish/libsquish-1.15.tgz 628796eeba608866183a61d080d46967c9dda6723bc0a3ec52324c85d2147269)
	local d=$SRC/libsquish-1.15
	[ -d "$d" ] || { mkdir -p "$d" && tar -xzf "$a" -C "$d"; }
	cmake_dep libsquish "$d" -DBUILD_SQUISH_WITH_SSE2=OFF -DBUILD_SQUISH_WITH_OPENMP=OFF -DBUILD_SQUISH_EXTRA=OFF -DCMAKE_POLICY_VERSION_MINIMUM=3.5
	done_ libsquish
}

build_ffmpeg() { # Heroes III videos: Smacker and Bink with their audio, Cinepak in AVI for converted ones; no threads, no asm
	local a; a=$(fetch https://ffmpeg.org/releases/ffmpeg-$FFMPEG_V.tar.xz 733984395e0dbbe5c046abda2dc49a5544e7e0e1e2366bba849222ae9e3a03b1)
	local d; d=$(unpack "$a" ffmpeg-$FFMPEG_V)
	cd "$d"
	for pf in "$PORT"/compat/patches/ffmpeg-*.patch; do patch -p1 -N -r - < "$pf" || true; done
	make distclean >/dev/null 2>&1 || true
	./configure --prefix="$SYSROOT" --enable-cross-compile --cross-prefix=$HOST- --arch=m68k \
		--target-os=none --pkg-config=false --disable-autodetect --disable-everything \
		--disable-programs --disable-doc --disable-network --disable-avdevice --disable-avfilter \
		--disable-pthreads --disable-w32threads --disable-os2threads --disable-asm --disable-debug \
		--enable-static --disable-shared --enable-avcodec --enable-avformat --enable-swscale --enable-swresample \
		--enable-decoder=bink,binkaudio_rdft,binkaudio_dct,smacker,smackaud,cinepak \
		--enable-demuxer=bink,smacker,avi \
		--extra-cflags="$CPU $ILP32 $POSIX -O2 -fomit-frame-pointer" --extra-ldflags="$CPU"
	make -j"$JOBS"
	make install
	done_ ffmpeg
}

build_pthread() { # the toolchain's libpthread (AmigaPorts/aros-stuff, same commit) plus NP_CloseInput FALSE:
	# without it ApolloOS never frees an ended thread, 1 MB of stack each (VCMI starts one every 5 s)
	local d=$SRC/aros-stuff
	[ -d "$d" ] || { git clone -q https://github.com/AmigaPorts/aros-stuff "$d" && git -C "$d" checkout -q "$AROS_STUFF_COMMIT"; }
	(cd "$d" && git apply --check "$PORT/compat/patches/aros-stuff-pthread-closeinput.patch" 2>/dev/null && git apply "$PORT/compat/patches/aros-stuff-pthread-closeinput.patch" || true)
	grep -q "NP_CloseInput, FALSE" "$d/pthreads/pthread_thread.c"
	# the library's own flags (-Os), as the toolchain builds it: not ours
	(cd "$d/pthreads" && env -u CFLAGS -u CXXFLAGS -u LDFLAGS make -f Makefile.m68k-amigaos clean >/dev/null &&
		env -u CFLAGS -u CXXFLAGS -u LDFLAGS make -f Makefile.m68k-amigaos -j"$JOBS" >/dev/null)
	cp "$d/pthreads/lib/libpthread.a" "$SYSROOT/lib/"
	done_ pthread
}

build_tbb() { # header-only serial stand-in, see port/tbb-shim
	rm -rf "$SYSROOT/include/tbb"
	cp -r "$PORT/tbb-shim/include/tbb" "$SYSROOT/include/"
	mkdir -p "$SYSROOT/lib/cmake/TBB"
	cp "$PORT/tbb-shim/TBBConfig.cmake" "$PORT/tbb-shim/TBBConfigVersion.cmake" "$SYSROOT/lib/cmake/TBB/"
	done_ tbb
}

ONLY=${1:-}
for p in compat pthread zlib minizip iconv boost lua tbb sdl2 sdl2_image sdl2_mixer sdl2_ttf libsquish ffmpeg; do
	if want $p; then ( build_$p ); fi   # plain subshell: set -e stays active inside (a "|| ..." here would disable it)
done
echo "sysroot: $SYSROOT"
