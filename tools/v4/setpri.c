/* setpri: set a task's priority by address (as printed by tasks / v4mon).
 *   setpri 0180bc40 11
 * Only changes a task that is in exec's ready or wait list. */
#include <exec/execbase.h>
#include <exec/tasks.h>
#include <proto/exec.h>
#include <stdio.h>
#include <stdlib.h>

extern struct ExecBase *SysBase;

int main(int argc, char **argv)
{
	if (argc != 3)
	{
		printf("usage: setpri <hex task address> <priority>\n");
		return 10;
	}
	struct Task *want = (struct Task *)strtoul(argv[1], NULL, 16);
	int pri = atoi(argv[2]);
	struct Task *found = NULL;
	Disable();
	for (struct Node *n = SysBase->TaskReady.lh_Head; n->ln_Succ && !found; n = n->ln_Succ)
		if ((struct Task *)n == want)
			found = want;
	for (struct Node *n = SysBase->TaskWait.lh_Head; n->ln_Succ && !found; n = n->ln_Succ)
		if ((struct Task *)n == want)
			found = want;
	Enable();
	if (!found)
	{
		printf("setpri: no task at %08lx\n", (unsigned long)want);
		return 10;
	}
	int old = SetTaskPri(found, pri);
	printf("setpri: '%s' %d -> %d\n", found->tc_Node.ln_Name ? found->tc_Node.ln_Name : "?", old, pri);
	return 0;
}
