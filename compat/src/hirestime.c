/* gettimeofday with microseconds. newlib's counts whole 1/50 s ticks (DateStamp), and std::chrono's
 * steady_clock and system_clock both come from it: frame pacing and animation timing were quantised to 20 ms.
 * The date is newlib's, taken once; the time since then is timer.device's E clock, which never jumps.
 * Linked with -Wl,--wrap=gettimeofday. */
#include <sys/time.h>
#include <proto/exec.h>
#include <devices/timer.h>

/* SDL has its own TimerBase: the inline calls below use this one */
#define TimerBase hirestimeTimerBase
static struct Device *hirestimeTimerBase;
#include <proto/timer.h>

int __real_gettimeofday(struct timeval *tv, struct timezone *tz);

static struct timerequest timerRequest;
static struct timeval baseTime;
static unsigned long long baseTicks;
static unsigned long ticksPerSecond;

static unsigned long long readTicks(void)
{
	struct EClockVal v;
	ReadEClock(&v);
	return (unsigned long long)v.ev_hi << 32 | v.ev_lo;
}

__attribute__((constructor)) static void hirestimeInit(void)
{
	struct EClockVal v;
	if (OpenDevice((CONST_STRPTR)TIMERNAME, UNIT_ECLOCK, (struct IORequest *)&timerRequest, 0) != 0)
		return;
	hirestimeTimerBase = timerRequest.tr_node.io_Device;
	__real_gettimeofday(&baseTime, NULL);
	ticksPerSecond = ReadEClock(&v);
	baseTicks = (unsigned long long)v.ev_hi << 32 | v.ev_lo;
}

__attribute__((destructor)) static void hirestimeExit(void)
{
	if (hirestimeTimerBase) {
		hirestimeTimerBase = NULL;
		CloseDevice((struct IORequest *)&timerRequest);
	}
}

int __wrap_gettimeofday(struct timeval *tv, struct timezone *tz)
{
	unsigned long long micros;
	if (!hirestimeTimerBase || !ticksPerSecond)
		return __real_gettimeofday(tv, tz);
	if (tz)
		__real_gettimeofday(NULL, tz);
	if (tv) {
		const unsigned long long ticks = readTicks() - baseTicks;
		micros = (unsigned long long)baseTime.tv_usec + ticks / ticksPerSecond * 1000000ULL + ticks % ticksPerSecond * 1000000ULL / ticksPerSecond;
		tv->tv_sec = baseTime.tv_sec + (time_t)(micros / 1000000ULL);
		tv->tv_usec = (suseconds_t)(micros % 1000000ULL);
	}
	return 0;
}
