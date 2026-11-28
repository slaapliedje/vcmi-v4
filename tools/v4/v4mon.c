/* v4mon: watchdog and black box for hangs that starve the machine (no network, no input).
 *
 *   Run >NIL: v4mon [SECS=20] [DEMOTE] [REBOOT]        stop with: Echo >RAM:v4mon-quit x
 *
 * - a vertical-blank interrupt server records the running task 50-60 times a second (ring of 512)
 * - a canary process at priority 3 (just below the network driver at 4) stamps a heartbeat
 * - this process, at priority 30, checks the heartbeat every second. When it is SECS old,
 *   something at priority 4 or above hogs the CPU: it writes Games:v4mon/hang-N.txt (which tasks
 *   the interrupt caught running, every task's state and stack). With DEMOTE it then lowers the
 *   hog's priority to -5 so the machine (and the network) come back; with REBOOT it calls ColdReboot().
 * Heavy I/O also silences the canary for a few seconds (the IDE and network drivers busy-poll at
 * priorities 11 and 4), hence the 20 s default; DEMOTE never touches a driver or a handler.
 * It can't see a hang with interrupts off or a stopped CPU: then no file appears at all. */
#include <exec/execbase.h>
#include <exec/tasks.h>
#include <exec/interrupts.h>
#include <hardware/intbits.h>
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <dos/dostags.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

extern struct ExecBase *SysBase;

#define RING 512
struct vbdata
{
	volatile ULONG idx;
	volatile ULONG ring[RING];
};
static struct vbdata vb;

/* Interrupt server: A1 = is_Data. Store ThisTask, return 0 (Z set) so the chain goes on. */
__asm__(
	".text\n"
	".globl _vbserver\n"
	"_vbserver:\n"
	"	move.l	4.w,a0\n"
	"	move.l	276(a0),d0\n" /* SysBase->ThisTask */
	"	move.l	(a1),d1\n"
	"	addq.l	#1,(a1)\n"
	"	and.l	#511,d1\n"
	"	lsl.l	#2,d1\n"
	"	move.l	d0,4(a1,d1.l)\n"
	"	moveq	#0,d0\n"
	"	rts\n");
extern void vbserver(void);

static volatile ULONG beat;     /* canary heartbeat: DateStamp in ticks */
static volatile int stopping;
static volatile int canary_done;

static ULONG now_ticks(void)
{
	struct DateStamp ds;
	DateStamp(&ds);
	return ((ULONG)ds.ds_Days * 1440 + ds.ds_Minute) * 3000 + ds.ds_Tick;
}

static void canary(void)
{
	while (!stopping)
	{
		beat = now_ticks();
		Delay(25);
	}
	canary_done = 1;
}

/* ---- snapshot of every task (as port/tools/v4/tasks.c) ---- */
#define MAXT 160
#define WORDS 2048
struct snap
{
	char name[40];
	UBYTE state;
	BYTE pri;
	ULONG task, sigwait, sigrecvd, sp, lower, upper;
	ULONG stack[WORDS];
	ULONG seg[16][2];
	int nseg;
};
static struct snap t[MAXT];
static int n;

static void grab(struct Task *task)
{
	if (n >= MAXT)
		return;
	struct snap *s = &t[n++];
	const char *name = task->tc_Node.ln_Name ? task->tc_Node.ln_Name : "?";
	strncpy(s->name, name, sizeof(s->name) - 1);
	s->name[sizeof(s->name) - 1] = 0;
	s->state = task->tc_State;
	s->pri = task->tc_Node.ln_Pri;
	s->task = (ULONG)task;
	s->sigwait = task->tc_SigWait;
	s->sigrecvd = task->tc_SigRecvd;
	s->sp = (ULONG)task->tc_SPReg;
	s->lower = (ULONG)task->tc_SPLower;
	s->upper = (ULONG)task->tc_SPUpper;
	for (int i = 0; i < WORDS; i++)
		s->stack[i] = (s->sp + 4 * i + 4 <= s->upper) ? ((ULONG *)s->sp)[i] : 0;
	s->nseg = 0;
	if (task->tc_Node.ln_Type == NT_PROCESS)
	{
		struct CommandLineInterface *cli = BADDR(((struct Process *)task)->pr_CLI);
		if (cli && cli->cli_Module)
			for (BPTR seg = cli->cli_Module; seg && s->nseg < 16; seg = *(BPTR *)BADDR(seg))
			{
				ULONG *p = BADDR(seg);
				s->seg[s->nseg][0] = (ULONG)(p + 1);
				s->seg[s->nseg][1] = p[-1] - 8;
				s->nseg++;
			}
	}
}

static const char *name_of(ULONG task)
{
	for (int i = 0; i < n; i++)
		if (t[i].task == task)
			return t[i].name;
	return task ? "(not in task lists)" : "(none)";
}

struct count { ULONG task; int hits; };

/* drivers, filesystem handlers and anything above priority 10: never the hog to demote */
static int is_system(ULONG task)
{
	for (int i = 0; i < n; i++)
		if (t[i].task == task)
		{
			const char *s = t[i].name;
			if (t[i].pri > 10 || strstr(s, ".device") || strstr(s, " task") || strstr(s, "handler") ||
				strstr(s, "Handler") || (s[0] == 'D' && s[1] == 'H') || !strcmp(s, "RAM") || !strcmp(s, "ENV") ||
				!strcmp(s, "TCP") || !strncmp(s, "TCP/IP", 6) || !strcmp(s, "input.device") || !strcmp(s, "ramlib"))
				return 1;
			return 0;
		}
	return 1; /* not in the task lists: leave it alone */
}

int main(int argc, char **argv)
{
	int secs = 20, reboot = 0, demote = 0;
	for (int i = 1; i < argc; i++)
	{
		if (!strncasecmp(argv[i], "SECS=", 5))
			secs = atoi(argv[i] + 5);
		else if (!strcasecmp(argv[i], "REBOOT"))
			reboot = 1;
		else if (!strcasecmp(argv[i], "DEMOTE"))
			demote = 1;
	}
	if (secs < 2)
		secs = 2;

	struct Interrupt irq;
	memset(&irq, 0, sizeof(irq));
	irq.is_Node.ln_Type = NT_INTERRUPT;
	irq.is_Node.ln_Pri = -60;
	irq.is_Node.ln_Name = (char *)"v4mon";
	irq.is_Data = (APTR)&vb;
	irq.is_Code = (void (*)())vbserver;
	AddIntServer(INTB_VERTB, &irq);

	beat = now_ticks();
	struct Process *cp = CreateNewProcTags(NP_Entry, (ULONG)canary, NP_Name, (ULONG)"v4mon canary",
		NP_Priority, 3, NP_StackSize, 4096, TAG_END);
	if (!cp)
	{
		RemIntServer(INTB_VERTB, &irq);
		printf("v4mon: can't start the canary\n");
		return 20;
	}
	SetTaskPri(FindTask(NULL), 30);
	UnLock(CreateDir("Games:v4mon"));
	printf("v4mon: watching (canary pri 3, hang after %d s, then %s)\n", secs,
		reboot ? "report and reboot" : demote ? "report and demote the hog" : "report");
	fflush(stdout);

	int hangs = 0;
	while (1)
	{
		Delay(50);
		BPTR q = Lock("RAM:v4mon-quit", ACCESS_READ);
		if (q)
		{
			UnLock(q);
			DeleteFile("RAM:v4mon-quit");
			break;
		}
		LONG age = (LONG)(now_ticks() - beat);
		if (age < secs * 50)
			continue;

		/* hang: freeze the picture first */
		static ULONG ring[RING];
		ULONG idx;
		n = 0;
		Disable();
		idx = vb.idx;
		for (int i = 0; i < RING; i++)
			ring[i] = vb.ring[i];
		grab(SysBase->ThisTask);
		for (struct Node *nd = SysBase->TaskReady.lh_Head; nd->ln_Succ; nd = nd->ln_Succ)
			grab((struct Task *)nd);
		for (struct Node *nd = SysBase->TaskWait.lh_Head; nd->ln_Succ; nd = nd->ln_Succ)
			grab((struct Task *)nd);
		Enable();

		/* who the interrupt caught running, over the last RING samples */
		static struct count c[RING];
		int nc = 0;
		for (int i = 0; i < RING; i++)
		{
			int k;
			for (k = 0; k < nc && c[k].task != ring[i]; k++)
				;
			if (k == nc)
				c[nc++] = (struct count){ring[i], 0};
			c[k].hits++;
		}
		for (int i = 0; i < nc; i++)
			for (int j = i + 1; j < nc; j++)
				if (c[j].hits > c[i].hits)
				{
					struct count x = c[i];
					c[i] = c[j];
					c[j] = x;
				}
		struct Task *me = FindTask(NULL), *hog = NULL;
		for (int i = 0; i < nc && !hog; i++)
			if (c[i].task && c[i].task != (ULONG)me && !is_system(c[i].task))
				hog = (struct Task *)c[i].task;

		char path[64];
		sprintf(path, "Games:v4mon/hang-%d.txt", ++hangs);
		FILE *f = fopen(path, "w");
		if (f)
		{
			fprintf(f, "HANG canary silent %ld ticks, %lu vblanks so far\n", (long)age, (unsigned long)idx);
			for (int i = 0; i < nc && i < 12; i++)
				fprintf(f, "RUNNING %3d/%d %08lx '%s'\n", c[i].hits, RING, (unsigned long)c[i].task, name_of(c[i].task));
			fprintf(f, "RING (oldest first)");
			for (int i = 0; i < RING; i++)
				fprintf(f, "%s%08lx", i % 16 ? " " : "\n", (unsigned long)ring[(idx + i) % RING]);
			fprintf(f, "\n");
			for (int i = 0; i < n; i++)
			{
				struct snap *s = &t[i];
				fprintf(f, "TASK %08lx '%s' state %d pri %d sigwait %08lx sigrecvd %08lx sp %08lx stack %08lx-%08lx\n",
					(unsigned long)s->task, s->name, s->state, s->pri, (unsigned long)s->sigwait,
					(unsigned long)s->sigrecvd, (unsigned long)s->sp, (unsigned long)s->lower, (unsigned long)s->upper);
				for (int k = 0; k < s->nseg; k++)
					fprintf(f, "SEG %d %08lx %08lx\n", k, (unsigned long)s->seg[k][0], (unsigned long)s->seg[k][1]);
				fprintf(f, "STACK");
				for (int k = 0; k < WORDS && s->sp + 4 * k + 4 <= s->upper; k++)
					fprintf(f, " %08lx", (unsigned long)s->stack[k]);
				fprintf(f, "\n");
			}
			fprintf(f, "ACTION %s %08lx '%s'\n", reboot ? "reboot" : demote && hog ? "demote" : "none",
				(unsigned long)hog, name_of((ULONG)hog));
			fclose(f);
		}
		if (reboot)
		{
			Delay(100);
			ColdReboot();
		}
		if (demote && hog)
			SetTaskPri(hog, -5);
		beat = now_ticks(); /* give the canary time to come back before the next verdict */
	}

	stopping = 1;
	while (!canary_done)
		Delay(5);
	RemIntServer(INTB_VERTB, &irq);
	printf("v4mon: stopped\n");
	return 0;
}
