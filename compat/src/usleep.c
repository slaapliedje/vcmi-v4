/* usleep and sleep through timer.device (UNIT_MICROHZ); newlib has both in one object, so both are here. newlib's waits whole 1/50 s ticks with Delay(), rounded up:
 * std::this_thread::sleep_for(1 ms) slept 20 ms and a 60 FPS frame cap gave 40. Each call has its own
 * port and request, so any task or thread may call it. */
#include <proto/exec.h>
#include <proto/dos.h>
#include <devices/timer.h>
#include <exec/io.h>
#include <sys/unistd.h>

static void timerWait(unsigned long secs, unsigned long micros)
{
	struct MsgPort *port;
	struct timerequest *tr;

	if (secs == 0 && micros == 0)
		return;
	port = CreateMsgPort();
	tr = port ? (struct timerequest *)CreateIORequest(port, sizeof(struct timerequest)) : NULL;
	if (tr && OpenDevice((CONST_STRPTR)TIMERNAME, UNIT_MICROHZ, (struct IORequest *)tr, 0) == 0) {
		tr->tr_node.io_Command = TR_ADDREQUEST;
		tr->tr_time.tv_secs = secs;
		tr->tr_time.tv_micro = micros;
		DoIO((struct IORequest *)tr);
		CloseDevice((struct IORequest *)tr);
	} else {
		Delay(secs * 50 + (micros + 19999) / 20000);
	}
	if (tr)
		DeleteIORequest((struct IORequest *)tr);
	if (port)
		DeleteMsgPort(port);
}

int usleep(useconds_t us)
{
	timerWait(us / 1000000, us % 1000000);
	return 0;
}

unsigned sleep(unsigned seconds)
{
	timerWait(seconds, 0);
	return 0;
}
