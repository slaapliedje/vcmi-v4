/* crashcatch: report a CPU exception in VCMI instead of the system's "Software Failure" requester.
 *
 * exec calls tc_TrapCode in supervisor mode with the exception number at 0(SP) and the CPU's
 * frame after it (SR.w, PC.l, format/vector.w, then 4 more bytes for formats 2/3 and 8 more for
 * the 68060's access-fault format 4: fault address, FSLW). The handler pops the number and RTEs
 * (Libraries Manual, "Trap Handlers"). Ours records the frame and the registers, points the
 * return PC at crash_report() and the user stack at a static one, so the report runs in the
 * crashed task in user mode even when its own stack is gone. crash_report writes the file named
 * by $VCMI_CRASHFILE (default "crash.txt" in the current directory), prints the same to
 * stdout, then waits for ever: the machine stays up (network, rsh) so we can look at it.
 *
 * Installed for the main task by a constructor and for every pthread by the --wrap=pthread_create
 * wrapper below (both need -u / --wrap on the link line, see cmake/amigaos-gcc16.cmake).
 * TRAP #0-15 (vectors 32-47) go on to the handler that was there before. */
#include <exec/execbase.h>
#include <exec/tasks.h>
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern struct ExecBase *SysBase;

struct crashrec
{
	ULONG regs[15]; /* d0-d7, a0-a6 at the fault */
	ULONG vector;   /* exception number exec pushed */
	ULONG pc;
	ULONG x1, x2;   /* format 2/3: address; format 4: fault address, FSLW */
	ULONG usp;
	UWORD sr, fv;
	struct Task *task;
};

volatile struct crashrec __vcmi_crash;
volatile ULONG __vcmi_crash_busy;   /* first crash wins; later ones just park */
APTR __vcmi_crash_prev;             /* the tc_TrapCode we replaced (for TRAP #n) */
ULONG __vcmi_crash_stack[4096];     /* 16 KB user stack for crash_report */
static struct Task *main_task;      /* its CLI has the segment list; threads have no CLI */

void __vcmi_crash_report(void);
void __vcmi_crash_park(void);
void __vcmi_crash_trap(void);

__asm__(
	".text\n"
	".globl ___vcmi_crash_trap\n"
	"___vcmi_crash_trap:\n"
	"	cmp.l	#32,(sp)\n"
	"	blo.s	1f\n"
	"	cmp.l	#47,(sp)\n"
	"	bhi.s	1f\n"
	"	move.l	___vcmi_crash_prev,-(sp)\n" /* TRAP #n: chain (rts jumps to it, number still on stack) */
	"	rts\n"
	"1:	movem.l	d0-d7/a0-a6,___vcmi_crash\n"
	"	tas	___vcmi_crash_busy\n"
	"	bne.s	2f\n"
	"	lea	___vcmi_crash+60,a0\n"
	"	move.l	(sp),(a0)+\n"       /* vector */
	"	move.l	6(sp),(a0)+\n"      /* pc */
	"	move.l	12(sp),(a0)+\n"     /* x1 */
	"	move.l	16(sp),(a0)+\n"     /* x2 */
	"	move.l	usp,a1\n"
	"	move.l	a1,(a0)+\n"         /* usp */
	"	move.w	4(sp),(a0)+\n"      /* sr */
	"	move.w	10(sp),(a0)+\n"     /* format/vector */
	"	move.l	4.w,a1\n"
	"	move.l	276(a1),(a0)\n"     /* SysBase->ThisTask */
	"	move.l	#___vcmi_crash_report,6(sp)\n"
	"	bra.s	3f\n"
	"2:	move.l	#___vcmi_crash_park,6(sp)\n"
	"3:	lea	___vcmi_crash_stack+16376,a0\n"
	"	move.l	a0,usp\n"
	"	andi.w	#0x3fff,4(sp)\n"    /* no trace bits on the way out */
	"	movem.l	___vcmi_crash,d0-d7/a0-a6\n"
	"	addq.l	#4,sp\n"
	"	rte\n");

void __vcmi_crash_park(void)
{
	for (;;)
		Wait(0);
}

static const char *vector_name(ULONG v)
{
	switch (v)
	{
	case 2: return "bus error / access fault (bad pointer)";
	case 3: return "address error (odd address)";
	case 4: return "illegal instruction";
	case 5: return "divide by zero";
	case 6: return "CHK";
	case 7: return "TRAPV";
	case 8: return "privilege violation";
	case 9: return "trace";
	case 10: return "line A (unimplemented)";
	case 11: return "line F (unimplemented FPU/MMU instruction)";
	case 14: return "format error";
	default: return v >= 48 && v <= 54 ? "FPU exception" : "?";
	}
}

static int add(char *buf, int n, int max, const char *fmt, ...)
	__attribute__((format(printf, 4, 5)));
#include <stdarg.h>
static int add(char *buf, int n, int max, const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	int k = vsnprintf(buf + n, n < max ? max - n : 0, fmt, ap);
	va_end(ap);
	return n + (k > 0 ? k : 0) < max ? n + (k > 0 ? k : 0) : max;
}

static char report[24576];

void __vcmi_crash_report(void)
{
	volatile struct crashrec *c = &__vcmi_crash;
	struct Task *t = c->task;
	int n = 0, max = sizeof(report);
	n = add(report, n, max, "CRASH task %08lx '%s': exception %lu = %s\n", (ULONG)t,
		t && t->tc_Node.ln_Name ? t->tc_Node.ln_Name : "?", c->vector, vector_name(c->vector));
	n = add(report, n, max, "PC %08lx SR %04x format %x vector-offset %03x  x1 %08lx x2 %08lx\n", c->pc, c->sr,
		c->fv >> 12, c->fv & 0xfff, c->x1, c->x2);
	for (int i = 0; i < 8; i++)
		n = add(report, n, max, "D%d %08lx%s", i, c->regs[i], i == 7 ? "\n" : " ");
	for (int i = 0; i < 7; i++)
		n = add(report, n, max, "A%d %08lx ", i, c->regs[8 + i]);
	n = add(report, n, max, "A7(usp) %08lx\n", c->usp);
	n = add(report, n, max, "STACKBOUNDS %08lx-%08lx\n", (ULONG)t->tc_SPLower, (ULONG)t->tc_SPUpper);
	struct Task *st = t->tc_Node.ln_Type == NT_PROCESS && ((struct Process *)t)->pr_CLI ? t : main_task;
	if (st && st->tc_Node.ln_Type == NT_PROCESS)
	{
		struct CommandLineInterface *cli = BADDR(((struct Process *)st)->pr_CLI);
		if (cli && cli->cli_Module)
		{
			int k = 0;
			for (BPTR seg = cli->cli_Module; seg && k < 16; seg = *(BPTR *)BADDR(seg), k++)
			{
				ULONG *p = BADDR(seg);
				n = add(report, n, max, "SEG %d %08lx %08lx\n", k, (ULONG)(p + 1), p[-1] - 8);
			}
		}
	}
	/* the crashed stack, from usp up, as far as it lies in RAM we can read safely */
	ULONG sp = c->usp & ~1UL;
	if (TypeOfMem((APTR)sp))
	{
		n = add(report, n, max, "STACK");
		for (int i = 0; i < 1536 && TypeOfMem((APTR)(sp + 4 * i)); i++)
			n = add(report, n, max, " %08lx", ((ULONG *)sp)[i]);
		n = add(report, n, max, "\n");
	}
	else
		n = add(report, n, max, "STACK (usp not in RAM)\n");

	char name[128] = "crash.txt";
	if (GetVar((CONST_STRPTR) "VCMI_CRASHFILE", (STRPTR)name, sizeof(name), 0) < 0)
		strcpy(name, "crash.txt");
	BPTR fh = Open((CONST_STRPTR)name, MODE_NEWFILE);
	if (fh)
	{
		Write(fh, report, n);
		Close(fh);
	}
	BPTR out = Output();
	if (out)
	{
		Write(out, report, n < 1024 ? n : 1024);
		Write(out, (APTR) "\n(full report in the crash file; this task now waits)\n", 54);
	}
	__vcmi_crash_park();
}

/* Install on the calling task. */
void __vcmi_crash_install(void)
{
	struct Task *me = FindTask(NULL);
	if (me->tc_TrapCode != (APTR)__vcmi_crash_trap)
	{
		if (!__vcmi_crash_prev)
			__vcmi_crash_prev = me->tc_TrapCode;
		me->tc_TrapCode = (APTR)__vcmi_crash_trap;
	}
}

__attribute__((constructor(102))) void __vcmi_crashcatch(void)
{
	char v[8];
	if (GetVar((CONST_STRPTR) "VCMI_NOCRASHCATCH", (STRPTR)v, sizeof(v), 0) >= 0)
		return;
	main_task = FindTask(NULL);
	__vcmi_crash_install();
}

/* VCMI runs in the shell's own process: hand the shell its old handler back before our code goes */
__attribute__((destructor(102))) void __vcmi_crashcatch_end(void)
{
	struct Task *me = FindTask(NULL);
	if (me->tc_TrapCode == (APTR)__vcmi_crash_trap && __vcmi_crash_prev)
		me->tc_TrapCode = __vcmi_crash_prev;
}

/* pthread_create wrapper: start every thread with the handler installed. */
struct start
{
	void *(*fn)(void *);
	void *arg;
};

static void *start_thread(void *p)
{
	struct start s = *(struct start *)p;
	free(p);
	if (__vcmi_crash_prev)
		__vcmi_crash_install();
	return s.fn(s.arg);
}

int __real_pthread_create(pthread_t *, const pthread_attr_t *, void *(*)(void *), void *);

int __wrap_pthread_create(pthread_t *th, const pthread_attr_t *attr, void *(*fn)(void *), void *arg)
{
	struct start *s = malloc(sizeof(*s));
	if (!s)
		return __real_pthread_create(th, attr, fn, arg);
	s->fn = fn;
	s->arg = arg;
	int r = __real_pthread_create(th, attr, start_thread, s);
	if (r)
		free(s);
	return r;
}
