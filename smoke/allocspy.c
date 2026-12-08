/* allocspy: which code holds system memory? Hooks exec AllocMem/FreeMem/AllocVec/FreeVec, keeps a
 * table of live blocks with the caller's return address, and after SECONDS writes the callers that
 * hold the most memory (and those that allocated most in the window) to OUTFILE.
 *   allocspy SECONDS OUTFILE [SKIP]   SKIP: seconds to wait before hooking (default 0)
 * Blocks allocated before the hooks went in are not known; only memory taken while hooked counts.
 * Each caller line names the ROM module (Resident) or loaded segment the address lies in.
 * The hooks are taken out at the end only if nobody patched over them; otherwise the program stays.
 * Keep runs short: every allocation in the system goes through here under Disable(). ASCII only. */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/execbase.h>
#include <exec/resident.h>
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LVO_ALLOCMEM (-198)
#define LVO_FREEMEM (-210)
#define LVO_ALLOCVEC (-684)
#define LVO_FREEVEC (-690)

#define HBITS 17
#define HSIZE (1UL << HBITS)
#define NCALL 4096

struct blk { ULONG addr, size; UWORD caller; UWORD used; };
struct caller { ULONG pc, allocs, bytes, live, livecount; struct Task *task; };

static struct blk *tab;
static struct caller *calls;
static ULONG ncalls, dropped, tabfull, nested_skip;
static volatile int active;

APTR origAllocMem, origFreeMem, origAllocVec, origFreeVec;

static ULONG hash(ULONG a) { return ((a >> 3) * 2654435761UL) >> (32 - HBITS); }

static UWORD caller_idx(ULONG pc)
{
	struct Task *t = SysBase->ThisTask;
	for (ULONG i = 0; i < ncalls; i++)
		if (calls[i].pc == pc && calls[i].task == t)
			return (UWORD)i;
	if (ncalls >= NCALL) { dropped++; return 0xFFFF; }
	calls[ncalls].pc = pc;
	calls[ncalls].task = t;
	return (UWORD)ncalls++;
}

/* called from the stubs; result 0 = failed allocation */
void spy_alloc(ULONG res, ULONG size, ULONG ret)
{
	if (!res || !active) return;
	if (ret - (ULONG)origAllocVec < 512) { nested_skip++; return; } /* AllocMem inside AllocVec */
	Disable();
	UWORD c = caller_idx(ret);
	if (c != 0xFFFF) { calls[c].allocs++; calls[c].bytes += size; calls[c].live += size; calls[c].livecount++; }
	ULONG h = hash(res), n;
	for (n = 0; n < HSIZE && tab[h].used; n++) h = (h + 1) & (HSIZE - 1);
	if (n < HSIZE) { tab[h].addr = res; tab[h].size = size; tab[h].caller = c; tab[h].used = 1; }
	else tabfull++;
	Enable();
}

void spy_free(ULONG addr)
{
	if (!addr || !active) return;
	Disable();
	ULONG h = hash(addr);
	for (ULONG n = 0; n < HSIZE && tab[h].used; n++, h = (h + 1) & (HSIZE - 1))
	{
		if (tab[h].used == 1 && tab[h].addr == addr)
		{
			UWORD c = tab[h].caller;
			if (c != 0xFFFF) { calls[c].live -= tab[h].size; calls[c].livecount--; }
			tab[h].used = 2; /* tombstone: keeps probe chains intact */
			break;
		}
	}
	Enable();
}

/* Stubs. AllocMem(d0 size, d1 flags), FreeMem(a1 mem, d0 size), AllocVec(d0, d1), FreeVec(a1).
 * a6 = SysBase on entry and stays so. d0/d1/a0/a1 are scratch in both conventions. */
__asm__(
"	.text\n"
"	.globl	_stubAllocMem\n"
"_stubAllocMem:\n"
"	move.l	d0,-(sp)\n"            /* size */
"	move.l	_origAllocMem,a0\n"
"	jsr	(a0)\n"
"	move.l	(sp)+,d1\n"            /* size */
"	move.l	d0,-(sp)\n"            /* keep result */
"	move.l	4(sp),-(sp)\n"         /* ret */
"	move.l	d1,-(sp)\n"            /* size */
"	move.l	d0,-(sp)\n"            /* result */
"	jsr	_spy_alloc\n"
"	lea	12(sp),sp\n"
"	move.l	(sp)+,d0\n"
"	rts\n"
"	.globl	_stubAllocVec\n"
"_stubAllocVec:\n"
"	move.l	d0,-(sp)\n"
"	move.l	_origAllocVec,a0\n"
"	jsr	(a0)\n"
"	move.l	(sp)+,d1\n"
"	move.l	d0,-(sp)\n"
"	move.l	4(sp),-(sp)\n"
"	move.l	d1,-(sp)\n"
"	move.l	d0,-(sp)\n"
"	jsr	_spy_alloc\n"
"	lea	12(sp),sp\n"
"	move.l	(sp)+,d0\n"
"	rts\n"
"	.globl	_stubFreeMem\n"
"_stubFreeMem:\n"
"	movem.l	d0/a1,-(sp)\n"
"	move.l	a1,-(sp)\n"
"	jsr	_spy_free\n"
"	addq.l	#4,sp\n"
"	movem.l	(sp)+,d0/a1\n"
"	move.l	_origFreeMem,a0\n"
"	jmp	(a0)\n"
"	.globl	_stubFreeVec\n"
"_stubFreeVec:\n"
"	move.l	a1,-(sp)\n"
"	move.l	a1,-(sp)\n"
"	jsr	_spy_free\n"
"	addq.l	#4,sp\n"
"	move.l	(sp)+,a1\n"
"	move.l	_origFreeVec,a0\n"
"	jmp	(a0)\n"
);
extern void stubAllocMem(void), stubFreeMem(void), stubAllocVec(void), stubFreeVec(void);

static const char *where(ULONG pc, ULONG *off)
{
	/* ROM / RAM residents */
	ULONG *rm = (ULONG *)SysBase->ResModules;
	struct Resident *best = NULL;
	for (; rm && *rm; rm++)
	{
		ULONG v = *rm;
		if (v & 0x80000000UL) { rm = (ULONG *)(v & 0x7FFFFFFFUL) - 1; continue; }
		struct Resident *r = (struct Resident *)v;
		if ((ULONG)r <= pc && pc < (ULONG)r->rt_EndSkip && (!best || (ULONG)r > (ULONG)best)) best = r;
	}
	if (best) { *off = pc - (ULONG)best; return best->rt_Name ? (const char *)best->rt_Name : "?"; }
	/* loaded segments of each process */
	static char buf[64];
	struct Node *n;
	struct List *lists[2] = { &SysBase->TaskReady, &SysBase->TaskWait };
	for (int li = 0; li < 2; li++)
		for (n = lists[li]->lh_Head; n->ln_Succ; n = n->ln_Succ)
		{
			struct Process *p = (struct Process *)n;
			if (n->ln_Type != NT_PROCESS) continue;
			BPTR seg = 0;
			if (p->pr_CLI) seg = ((struct CommandLineInterface *)BADDR(p->pr_CLI))->cli_Module;
			if (!seg) { BPTR *sl = (BPTR *)BADDR(p->pr_SegList); if (sl && sl[0] >= 4) seg = sl[3]; }
			ULONG base = 0;
			for (int hunk = 0; seg; hunk++)
			{
				ULONG *s = (ULONG *)BADDR(seg);
				ULONG len = s[-1];
				if (pc >= (ULONG)s && pc < (ULONG)s - 4 + len)
				{
					snprintf(buf, sizeof(buf), "%s hunk %d", n->ln_Name ? n->ln_Name : "?", hunk);
					*off = pc - (ULONG)(s + 1);
					(void)base;
					return buf;
				}
				seg = *s;
			}
		}
	*off = pc;
	return "unknown";
}

static int by_live(const void *a, const void *b)
{
	const struct caller *x = a, *y = b;
	return (x->live < y->live) - (x->live > y->live);
}

int main(int argc, char **argv)
{
	int secs = argc > 1 ? atoi(argv[1]) : 20;
	const char *out = argc > 2 ? argv[2] : "RAM:allocspy.txt";
	int skip = argc > 3 ? atoi(argv[3]) : 0;
	tab = AllocMem(HSIZE * sizeof(struct blk), MEMF_ANY | MEMF_CLEAR);
	calls = AllocMem(NCALL * sizeof(struct caller), MEMF_ANY | MEMF_CLEAR);
	if (!tab || !calls) { printf("no memory\n"); return 20; }
	if (skip) Delay(skip * 50);
	ULONG free0 = AvailMem(MEMF_ANY);
	Forbid();
	origAllocMem = SetFunction((struct Library *)SysBase, LVO_ALLOCMEM, (APTR)stubAllocMem);
	origFreeMem = SetFunction((struct Library *)SysBase, LVO_FREEMEM, (APTR)stubFreeMem);
	origAllocVec = SetFunction((struct Library *)SysBase, LVO_ALLOCVEC, (APTR)stubAllocVec);
	origFreeVec = SetFunction((struct Library *)SysBase, LVO_FREEVEC, (APTR)stubFreeVec);
	CacheClearU();
	active = 1;
	Permit();
	for (int i = 0; i < secs && !(SetSignal(0, 0) & SIGBREAKF_CTRL_C); i++) Delay(50);
	active = 0;
	ULONG free1 = AvailMem(MEMF_ANY);
	/* snapshot under Disable, then format */
	static struct caller snap[NCALL];
	Disable();
	ULONG nc = ncalls;
	memcpy(snap, calls, nc * sizeof(struct caller));
	Enable();
	qsort(snap, nc, sizeof(struct caller), by_live);
	FILE *f = fopen(out, "w");
	if (!f) f = stdout;
	fprintf(f, "allocspy %d s: free %lu -> %lu (%ld), callers %lu, dropped %lu, table full %lu, nested %lu\n",
	        secs, free0, free1, (long)(free1 - free0), nc, dropped, tabfull, nested_skip);
	fprintf(f, "orig AllocMem %08lx FreeMem %08lx AllocVec %08lx FreeVec %08lx\n",
	        (ULONG)origAllocMem, (ULONG)origFreeMem, (ULONG)origAllocVec, (ULONG)origFreeVec);
	fprintf(f, "%-10s %-10s %8s %10s %8s %10s  task / where\n", "pc", "live", "liveN", "bytes", "allocs", "");
	for (ULONG i = 0; i < nc && i < 40; i++)
	{
		ULONG off;
		const char *w = where(snap[i].pc, &off);
		const char *tn = snap[i].task && snap[i].task->tc_Node.ln_Name ? snap[i].task->tc_Node.ln_Name : "?";
		fprintf(f, "%08lx %10lu %8lu %10lu %8lu  %s / %s+%lx\n", snap[i].pc, snap[i].live, snap[i].livecount,
		        snap[i].bytes, snap[i].allocs, tn, w, off);
	}
	if (f != stdout) fclose(f);
	/* unhook if ours is still in place */
	Forbid();
	APTR a = SetFunction((struct Library *)SysBase, LVO_ALLOCMEM, origAllocMem);
	APTR b = SetFunction((struct Library *)SysBase, LVO_FREEMEM, origFreeMem);
	APTR c = SetFunction((struct Library *)SysBase, LVO_ALLOCVEC, origAllocVec);
	APTR d = SetFunction((struct Library *)SysBase, LVO_FREEVEC, origFreeVec);
	int ours = a == (APTR)stubAllocMem && b == (APTR)stubFreeMem && c == (APTR)stubAllocVec && d == (APTR)stubFreeVec;
	if (!ours)
	{
		/* someone patched over us: put their vectors back and never unload */
		SetFunction((struct Library *)SysBase, LVO_ALLOCMEM, a);
		SetFunction((struct Library *)SysBase, LVO_FREEMEM, b);
		SetFunction((struct Library *)SysBase, LVO_ALLOCVEC, c);
		SetFunction((struct Library *)SysBase, LVO_FREEVEC, d);
		Permit();
		Wait(0);
	}
	Permit();
	Delay(50); /* let any task still inside a stub leave it */
	FreeMem(calls, NCALL * sizeof(struct caller));
	FreeMem(tab, HSIZE * sizeof(struct blk));
	return 0;
}
