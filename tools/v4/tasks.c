/* tasks: list every exec task with its state, signals and the top of its stack, plus the segments
 * of every CLI's loaded command, to find where a hung program's threads wait. */
#include <exec/execbase.h>
#include <exec/tasks.h>
#include <dos/dosextens.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <stdio.h>
#include <string.h>

extern struct ExecBase *SysBase;

#define MAXT 160
#define WORDS 8192
struct snap
{
	char name[40];
	UBYTE state;
	BYTE pri;
	ULONG task, sigwait, sigrecvd, sp, lower, upper;
	ULONG stack[WORDS];
	int nwords;
	ULONG seg[16][2];
	int nseg;
};
static struct snap t[MAXT];
static int n;

/* true if [a, a+len) lies inside one block of RAM exec knows about: the V4 has no MMU to turn a bad read
   into a bus error we survive, and we read with interrupts off, so never touch anything else */
static int ram(ULONG a, ULONG len)
{
	for (struct Node *nd = SysBase->MemList.lh_Head; nd->ln_Succ; nd = nd->ln_Succ)
	{
		struct MemHeader *mh = (struct MemHeader *)nd;
		if (a >= (ULONG)mh->mh_Lower && a + len <= (ULONG)mh->mh_Upper && a + len >= a)
			return 1;
	}
	return 0;
}

/* names of ROM tasks live in the Kickstart image, which is not in the MemList */
static int readable(ULONG a, ULONG len)
{
	return ram(a, len) || (a >= 0x00f00000 && a + len <= 0x01000000);
}

static void grab(struct Task *task)
{
	if (n >= MAXT)
		return;
	struct snap *s = &t[n++];
	const char *name = task->tc_Node.ln_Name && readable((ULONG)task->tc_Node.ln_Name, 40) ? task->tc_Node.ln_Name : "?";
	strncpy(s->name, name, sizeof(s->name) - 1);
	s->state = task->tc_State;
	s->pri = task->tc_Node.ln_Pri;
	s->task = (ULONG)task;
	s->sigwait = task->tc_SigWait;
	s->sigrecvd = task->tc_SigRecvd;
	s->sp = (ULONG)task->tc_SPReg;
	s->lower = (ULONG)task->tc_SPLower;
	s->upper = (ULONG)task->tc_SPUpper;
	/* the stack from sp up to its upper bound, or WORDS longs when the bounds are bogus (seen: a task's
	   bounds pointing at a heap block while sp was elsewhere); words outside RAM read as 0 */
	s->nwords = 0;
	if (!(s->sp & 1))
	{
		ULONG want = (s->sp < s->upper && s->upper - s->sp <= 4 * WORDS) ? (s->upper - s->sp) / 4 : WORDS;
		while (s->nwords < want && ram(s->sp + 4 * s->nwords, 4))
		{
			s->stack[s->nwords] = ((ULONG *)s->sp)[s->nwords];
			s->nwords++;
		}
	}
	s->nseg = 0;
	if (task->tc_Node.ln_Type == NT_PROCESS && ram((ULONG)task, sizeof(struct Process)))
	{
		struct CommandLineInterface *cli = BADDR(((struct Process *)task)->pr_CLI);
		if (cli && ram((ULONG)cli, sizeof(*cli)) && cli->cli_Module)
			for (BPTR seg = cli->cli_Module; seg && s->nseg < 16 && ram((ULONG)BADDR(seg) - 4, 8);
				 seg = *(BPTR *)BADDR(seg))
			{
				ULONG *p = BADDR(seg);
				s->seg[s->nseg][0] = (ULONG)(p + 1);
				s->seg[s->nseg][1] = p[-1] - 8;
				s->nseg++;
			}
	}
}

/* words on a task's stack that point at a SignalSemaphore: the one it waits for, and the ones it holds */
static void semaphores(struct snap *s)
{
	for (int k = 0; k < s->nwords; k++)
	{
		ULONG w = s->stack[k];
		if (w < 0x1000 || w > 0x7ff00000 || (w & 1))
			continue;
		struct SignalSemaphore *sem = (struct SignalSemaphore *)w;
		if (!ram(w, sizeof(*sem)) || sem->ss_Link.ln_Type != NT_SIGNALSEM)
			continue;
		struct Task *owner = sem->ss_Owner;
		int waiters = 0;
		for (struct Node *q = (struct Node *)sem->ss_WaitQueue.mlh_Head; ram((ULONG)q, 8) && q->ln_Succ && waiters < 50;
			 q = q->ln_Succ)
			waiters++;
		printf("SEM [%d] %08lx owner %08lx '%s' nest %d waiters %d\n", k, w, (ULONG)owner,
			owner && ram((ULONG)owner, sizeof(*owner)) && owner->tc_Node.ln_Name && readable((ULONG)owner->tc_Node.ln_Name, 1)
				? owner->tc_Node.ln_Name : "-", sem->ss_NestCount, waiters);
	}
}

int main(void)
{
	struct Node *node;
	Disable();
	grab(SysBase->ThisTask);
	for (node = SysBase->TaskReady.lh_Head; node->ln_Succ; node = node->ln_Succ)
		grab((struct Task *)node);
	for (node = SysBase->TaskWait.lh_Head; node->ln_Succ; node = node->ln_Succ)
		grab((struct Task *)node);
	Enable();

	for (int i = 0; i < n; i++)
	{
		struct snap *s = &t[i];
		printf("TASK %08lx '%s' state %d pri %d sigwait %08lx sigrecvd %08lx sp %08lx stack %08lx-%08lx\n",
			s->task, s->name, s->state, s->pri, s->sigwait, s->sigrecvd, s->sp, s->lower, s->upper);
		for (int k = 0; k < s->nseg; k++)
			printf("SEG %d %08lx %08lx\n", k, s->seg[k][0], s->seg[k][1]);
		if (s->state == TS_WAIT && (s->sigwait & SIGF_SINGLE))
			semaphores(s);
		printf("STACK");
		for (int k = 0; k < s->nwords; k++)
			printf(" %08lx", s->stack[k]);
		printf("\n");
	}
	return 0;
}
