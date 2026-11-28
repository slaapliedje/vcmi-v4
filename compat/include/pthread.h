// Wrapper for the AmigaOS libpthread header (VCMI port).
// The real header turns close/read/sleep/usleep/open/fcntl/... into function-like macros
// that call pthread_testcancel() first. That breaks C++ (`::usleep(1)`, a member named
// `close(...)` in libstdc++'s <locale>). VCMI never cancels threads: drop the macros.
#include_next <pthread.h>
#undef close
#undef fsync
#undef read
#undef select
#undef sleep
#undef usleep
#undef creat
#undef fcntl
#undef open
#undef nanosleep
#undef readv
#undef system
#undef accept
#undef connect
#undef CloseSocket
#undef recv
#undef recvfrom
#undef recvmsg
#undef send
#undef sendmsg
#undef sendto
#undef WaitSelect
#undef write
#undef writev
#undef pause
#undef wait
#undef waitpid
