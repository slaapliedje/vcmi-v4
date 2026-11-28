/* POSIX functions newlib for m68k-amigaos lacks but Boost.Filesystem references (VCMI port).
 * None of them matter to VCMI; they report the most harmless truthful result. */
#include <errno.h>
#include <sys/types.h>

/* AmigaOS soft links are not exposed through newlib: nothing is ever a symlink. */
ssize_t readlink(const char *path, char *buf, size_t size)
{
	(void)path; (void)buf; (void)size;
	errno = EINVAL;
	return -1;
}

/* newlib's write() goes straight to dos.library Write(); there's no cache to flush. */
int fsync(int fd) { (void)fd; return 0; }

/* No Unix permission bits on AmigaOS filesystems that VCMI cares about. */
int fchmod(int fd, mode_t mode) { (void)fd; (void)mode; return 0; }

int ftruncate(int fd, off_t length) { (void)fd; (void)length; errno = ENOSYS; return -1; }
int truncate(const char *path, off_t length) { (void)path; (void)length; errno = ENOSYS; return -1; }

/* stdio stream locking. One process-wide recursive lock instead of one per FILE: coarser, still correct. */
#include <pthread.h>
#include <stdio.h>

static pthread_mutex_t stdio_lock;
static pthread_once_t stdio_lock_once = PTHREAD_ONCE_INIT;

static void stdio_lock_init(void)
{
	pthread_mutexattr_t attr;
	pthread_mutexattr_init(&attr);
	pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE);
	pthread_mutex_init(&stdio_lock, &attr);
	pthread_mutexattr_destroy(&attr);
}

void flockfile(FILE *f) { (void)f; pthread_once(&stdio_lock_once, stdio_lock_init); pthread_mutex_lock(&stdio_lock); }
void funlockfile(FILE *f) { (void)f; pthread_mutex_unlock(&stdio_lock); }
int ftrylockfile(FILE *f) { (void)f; pthread_once(&stdio_lock_once, stdio_lock_init); return pthread_mutex_trylock(&stdio_lock) ? -1 : 0; }

/* opendir(""): AmigaDOS reads the empty name as the current directory (stat("") works), but newlib
 * rejects it. VCMI's Amiga paths are relative to the current directory, so its root is "".
 * Linked with -Wl,--wrap=opendir. */
#include <dirent.h>
#include <limits.h>
#include <unistd.h>

DIR *__real_opendir(const char *name);

DIR *__wrap_opendir(const char *name)
{
	if(name && name[0] == '\0')
	{
		char cwd[PATH_MAX];
		if(getcwd(cwd, sizeof(cwd)))
			return __real_opendir(cwd);
	}
	return __real_opendir(name);
}
