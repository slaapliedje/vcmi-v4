/* timerleak: does a per-call timer.device sequence leak memory? (ApolloOS investigation)
   Usage: timerleak MODE [calls]   MODE: full = port+request+OpenDevice+wait+close+free (compat usleep),
   port = CreateMsgPort/DeleteMsgPort only, open = one port+request, OpenDevice/CloseDevice per call,
   wait = one open request, TR_ADDREQUEST per call. Prints free memory every 600 calls. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <exec/memory.h>
#include <devices/timer.h>
#include <proto/exec.h>

static void report(int i) { printf("%5d calls: free %lu largest %lu\n", i, (unsigned long)AvailMem(MEMF_ANY), (unsigned long)AvailMem(MEMF_ANY | MEMF_LARGEST)); }

int main(int argc, char **argv)
{
	const char *mode = argc > 1 ? argv[1] : "full";
	int calls = argc > 2 ? atoi(argv[2]) : 3000, i;
	struct MsgPort *port = NULL; struct timerequest *tr = NULL;
	if (strcmp(mode, "full") && strcmp(mode, "port")) {
		port = CreateMsgPort(); tr = (struct timerequest *)CreateIORequest(port, sizeof(*tr));
		if (!strcmp(mode, "wait") && OpenDevice((CONST_STRPTR)TIMERNAME, UNIT_MICROHZ, (struct IORequest *)tr, 0)) return 20;
	}
	report(0);
	for (i = 1; i <= calls; i++) {
		if (!strcmp(mode, "port")) { struct MsgPort *p = CreateMsgPort(); DeleteMsgPort(p); }
		else if (!strcmp(mode, "full")) {
			struct MsgPort *p = CreateMsgPort(); struct timerequest *t = (struct timerequest *)CreateIORequest(p, sizeof(*t));
			if (!OpenDevice((CONST_STRPTR)TIMERNAME, UNIT_MICROHZ, (struct IORequest *)t, 0)) {
				t->tr_node.io_Command = TR_ADDREQUEST; t->tr_time.tv_secs = 0; t->tr_time.tv_micro = 9000;
				DoIO((struct IORequest *)t); CloseDevice((struct IORequest *)t);
			}
			DeleteIORequest((struct IORequest *)t); DeleteMsgPort(p);
		} else if (!strcmp(mode, "open")) {
			if (!OpenDevice((CONST_STRPTR)TIMERNAME, UNIT_MICROHZ, (struct IORequest *)tr, 0)) CloseDevice((struct IORequest *)tr);
		} else {
			tr->tr_node.io_Command = TR_ADDREQUEST; tr->tr_time.tv_secs = 0; tr->tr_time.tv_micro = 9000; DoIO((struct IORequest *)tr);
		}
		if (i % 600 == 0) report(i);
	}
	if (!strcmp(mode, "wait")) CloseDevice((struct IORequest *)tr);
	if (tr) DeleteIORequest((struct IORequest *)tr);
	if (port) DeleteMsgPort(port);
	report(calls);
	return 0;
}
