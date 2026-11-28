# CMake toolchain file: AmigaOS 3 / Apollo Vampire V4, AmigaPorts GCC 16.2 (THREADS=posix).
#   cmake -DCMAKE_TOOLCHAIN_FILE=<port>/cmake/amigaos-gcc16.cmake ...
set(CMAKE_SYSTEM_NAME Generic)          # CMake has no AmigaOS platform module
set(CMAKE_SYSTEM_PROCESSOR m68k)
set(AMIGA TRUE)

set(AMIGA_TC "$ENV{HOME}/dev/toolchains/amigaos-gcc16" CACHE PATH "GCC 16.2 m68k-amigaos prefix")
set(AMIGA_SYSROOT "$ENV{HOME}/dev/homm3/port/sysroot" CACHE PATH "cross-built dependencies")

set(CMAKE_C_COMPILER   "${AMIGA_TC}/bin/m68k-amigaos-gcc")
set(CMAKE_CXX_COMPILER "${AMIGA_TC}/bin/m68k-amigaos-g++")
set(CMAKE_AR           "${AMIGA_TC}/bin/m68k-amigaos-ar")
set(CMAKE_RANLIB       "${AMIGA_TC}/bin/m68k-amigaos-ranlib")
set(CMAKE_STRIP        "${AMIGA_TC}/bin/m68k-amigaos-strip")
set(CMAKE_EXECUTABLE_SUFFIX "")

# -m68060, never -m68080: gcc's 080 opcodes are Line-A and trap on current cores.
# newlib (the default runtime) for POSIX coverage; same -mcrt at compile and link.
set(AMIGA_CPU_FLAGS "-m68060 -mhard-float -mcrt=newlib")
# _GNU_SOURCE: newlib hides usleep/ftruncate/symlink/... otherwise (glibc's g++ defines it implicitly).
# sysroot/include comes first so its pthread.h wrapper (no cancellation-point macros) wins.
# amiga_ilp32_types.h: int32_t = int, as on 32-bit Linux (m68k-amigaos defaults to long; VCMI assumes int)
set(AMIGA_COMMON_FLAGS "${AMIGA_CPU_FLAGS} -D_GNU_SOURCE -include ${AMIGA_SYSROOT}/include/amiga_ilp32_types.h -isystem ${AMIGA_SYSROOT}/include")
set(CMAKE_C_FLAGS_INIT   "${AMIGA_COMMON_FLAGS}")
set(CMAKE_CXX_FLAGS_INIT "${AMIGA_COMMON_FLAGS}")

# Toolchain bug (found 2026-11-22): once anything links libpthread's pthread_cancel
# (std::thread does), libgcc's unwinder thinks threads are active and calls
# pthread_once / pthread_mutex_* through WEAK references that never pull those
# objects out of libpthread.a -> the first `throw` jumps to address 0 (hang on the
# V4, "continuation stub trapped at 0xc4" under volamos). Force them in.
set(AMIGA_PTHREAD_FIX
    "-Wl,-u,_pthread_once -Wl,-u,_pthread_key_create -Wl,-u,_pthread_getspecific -Wl,-u,_pthread_setspecific -Wl,-u,_pthread_mutex_lock -Wl,-u,_pthread_mutex_unlock")
# --wrap=opendir: libvcmicompat maps opendir("") to the current directory (newlib rejects "")
set(CMAKE_EXE_LINKER_FLAGS_INIT "${AMIGA_CPU_FLAGS} ${AMIGA_PTHREAD_FIX} -Wl,--wrap=opendir -L${AMIGA_SYSROOT}/lib")
# libvcmicompat: readlink/fsync/fchmod/(f)truncate that newlib lacks; must follow Boost on the line
# -lfreetype: SDL2_ttf's bundled FreeType, which VCMI's FindSDL2_ttf module does not know about
# -u: thread_local destructor fix in libvcmicompat (compat/src/tls_order.c), C++ programs only
# -u _usleep: usleep through timer.device (compat/src/usleep.c), not newlib's whole 20 ms ticks
# --wrap=gettimeofday: microsecond time from the E clock (compat/src/hirestime.c), not newlib's 20 ms DateStamp
# -u ___vcmi_crashcatch, --wrap=pthread_create: crash reports instead of Software Failure (compat/src/crashcatch.c)
set(CMAKE_CXX_STANDARD_LIBRARIES "-Wl,-u,___vcmi_tls_order -Wl,-u,_usleep -Wl,--wrap=gettimeofday -Wl,-u,___wrap_gettimeofday -Wl,-u,___vcmi_crashcatch -Wl,--wrap=pthread_create -lfreetype -lvcmicompat -lpthread")
set(CMAKE_C_STANDARD_LIBRARIES "-lvcmicompat -lpthread")

set(CMAKE_FIND_ROOT_PATH "${AMIGA_SYSROOT}" "${AMIGA_TC}/m68k-amigaos")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
# Byte order: VCMI's CMakeLists runs test_big_endian() and defines VCMI_ENDIAN_BIG itself.

# Everything is static on AmigaOS (no shared C++ runtime); Boost was built runtime-link=static.
set(Boost_USE_STATIC_LIBS ON CACHE BOOL "")
set(Boost_USE_STATIC_RUNTIME ON CACHE BOOL "")

# Everything links statically here (VCMI builds libvcmi as a shared library elsewhere), so
# libraries that reference each other (vcmi <-> servercommon <-> clientcommon <-> AI) need a group.
set(CMAKE_CXX_LINK_EXECUTABLE
    "<CMAKE_CXX_COMPILER> <FLAGS> <CMAKE_CXX_LINK_FLAGS> <LINK_FLAGS> <OBJECTS> -o <TARGET> -Wl,--start-group <LINK_LIBRARIES> -Wl,--end-group")
