/* spin: test hog for v4mon. Raises itself to priority 10 and busy-loops for N seconds of
 * wall time (measured with DateStamp, without ever waiting). */
#include <exec/tasks.h>
#include <dos/dos.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv)
{
	int secs = argc > 1 ? atoi(argv[1]) : 20;
	struct DateStamp a, b;
	SetTaskPri(FindTask(NULL), 10);
	DateStamp(&a);
	do
		DateStamp(&b);
	while ((b.ds_Minute - a.ds_Minute) * 3000 + (b.ds_Tick - a.ds_Tick) < secs * 50);
	printf("spin: done, pri now %d\n", FindTask(NULL)->tc_Node.ln_Pri);
	return 0;
}
