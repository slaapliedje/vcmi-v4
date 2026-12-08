/* threadleak: does memory come back after a thread ends?  threadleak MODE [N]
 * MODE: detached (pthread, detached, 1 MB stack, like VCMI's TBB stand-in), joined (pthread_join),
 * proc (dos CreateNewProc with NP_StackSize 1 MB, no pthread), procinput (proc plus libpthread's
 * NP_Input trick). Starts N (default 10) threads one
 * after the other, each ending at once, and prints free memory before, after each and at the end. */
#include <exec/memory.h>
#include <dos/dostags.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static volatile int done;
static void *pt(void *a) { (void)a; done++; return NULL; }
static void procentry(void) { Forbid(); done++; }
static void procentry_cis(void) { ((struct Process *)FindTask(NULL))->pr_CIS = 0; Forbid(); done++; }   /* exits under Forbid: parent sees done only after it's gone */

int main(int argc, char **argv)
{
	const char *mode = argc > 1 ? argv[1] : "detached";
	int n = argc > 2 ? atoi(argv[2]) : 10;
	ULONG f0 = AvailMem(MEMF_ANY);
	printf("%s: free %lu\n", mode, f0);
	for (int i = 0; i < n; i++) {
		int before = done;
		if (!strcmp(mode, "procinput")) {
			/* what libpthread does: the thread id goes in as NP_Input, the child clears pr_CIS */
			if (!CreateNewProcTags(NP_Entry, (ULONG)procentry_cis, NP_StackSize, 1024 * 1024, NP_Input, (ULONG)(i + 1), NP_Name, (ULONG)"threadleak", TAG_DONE)) { printf("CreateNewProc failed\n"); return 20; }
		} else if (!strcmp(mode, "procinputnc")) {
			if (!CreateNewProcTags(NP_Entry, (ULONG)procentry_cis, NP_StackSize, 1024 * 1024, NP_Input, (ULONG)(i + 1), NP_CloseInput, FALSE, NP_Name, (ULONG)"threadleak", TAG_DONE)) { printf("CreateNewProc failed\n"); return 20; }
		} else if (!strcmp(mode, "proc")) {
			if (!CreateNewProcTags(NP_Entry, (ULONG)procentry, NP_StackSize, 1024 * 1024, NP_Name, (ULONG)"threadleak", TAG_DONE)) { printf("CreateNewProc failed\n"); return 20; }
		} else {
			pthread_attr_t at; pthread_t t;
			pthread_attr_init(&at);
			pthread_attr_setstacksize(&at, 1024 * 1024);
			if (!strcmp(mode, "detached")) pthread_attr_setdetachstate(&at, PTHREAD_CREATE_DETACHED);
			if (pthread_create(&t, &at, pt, NULL)) { printf("pthread_create failed\n"); return 20; }
			pthread_attr_destroy(&at);
			if (!strcmp(mode, "joined")) pthread_join(t, NULL);
		}
		while (done == before) Delay(1);
		Delay(25);
		printf("  %2d: free %lu (%ld)\n", i + 1, AvailMem(MEMF_ANY), (long)(AvailMem(MEMF_ANY) - f0));
	}
	Delay(100);
	printf("%s end: free %lu (%ld)\n", mode, AvailMem(MEMF_ANY), (long)(AvailMem(MEMF_ANY) - f0));
	return 0;
}
