/* malloc for AmigaOS/newlib: Doug Lea's dlmalloc 2.8.6 (public domain) on exec memory.
 *
 * newlib's allocator (MemMap/Tree in libc_a-mallocr.o) took ~19% of VCMI's CPU time on the V4.
 * Linked before libc, this file provides malloc and the newlib-internal _malloc_r family, so
 * libc's allocator objects are not pulled in.
 *
 * Memory comes from AllocMem in pieces of at least DEFAULT_GRANULARITY; every piece is listed and
 * freed at exit (AmigaOS does not reclaim a program's memory), as newlib's __free_all did. */
#include <exec/memory.h>
#include <exec/nodes.h>
#include <proto/exec.h>
#include <stabs.h>
#include <errno.h>
#include <reent.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

struct piece
{
	struct piece *next, *prev;
	ULONG size;  /* bytes passed to AllocMem */
	ULONG arena; /* 1: carved from the arena (never given back alone); also keeps 8-byte alignment */
};

static struct piece *pieces; /* changed only under dlmalloc's lock */

/* one bit per 4 KB page lying wholly inside a piece: lets free() refuse foreign pointers cheaply */
static ULONG page_map[1 << 15];

static void mark_pages(struct piece *p, int on)
{
	ULONG first = ((ULONG)(p + 1) + 4095) >> 12, end = ((ULONG)p + p->size) >> 12;
	for (ULONG pg = first; pg < end; pg++)
		if (on)
			page_map[pg >> 5] |= 1UL << (pg & 31);
		else
			page_map[pg >> 5] &= ~(1UL << (pg & 31));
}

/* An AllocMem that fails is written to RAM:vcmi-allocfail.txt (size, free and largest block), as a
 * NULL from malloc deep inside a library is otherwise silent. dos.library calls under the malloc
 * lock: acceptable only on this rare path. */
#include <proto/dos.h>
static char *put_num(char *d, ULONG v)
{
	char t[12]; int n = 0;
	do { t[n++] = (char)('0' + v % 10); v /= 10; } while (v);
	while (n) *d++ = t[--n];
	return d;
}
static char *put_str(char *d, const char *s) { while (*s) *d++ = *s++; return d; }
static void mmap_failed(ULONG total)
{
	/* no printf: it may allocate, and the malloc lock is held here */
	char line[96], *d = line;
	d = put_str(d, "AllocMem "); d = put_num(d, total);
	d = put_str(d, " failed: free "); d = put_num(d, AvailMem(MEMF_ANY));
	d = put_str(d, " largest "); d = put_num(d, AvailMem(MEMF_ANY | MEMF_LARGEST));
	*d++ = '\n';
	int n = (int)(d - line);
	BPTR f = Open((CONST_STRPTR)"RAM:vcmi-allocfail.txt", MODE_READWRITE);
	if (f)
	{
		Seek(f, 0, OFFSET_END);
		Write(f, line, n);
		Close(f);
	}
}

/* VCMI_MMAPLOG set: every new heap piece is logged to RAM:vcmi-mmap.txt with the words on the stack
   that point near the code, so the code asking for the growth can be found offline (nm/addr2line
   against the unstripped binary; "ref" is the run-time address of dlmalloc). No malloc, no stdio. */
static int mmaplog_on(void)
{
	static int state = -1;
	extern struct DosLibrary *DOSBase;
	char v[8];
	if (state < 0 && DOSBase)
		state = GetVar((CONST_STRPTR)"VCMI_MMAPLOG", (STRPTR)v, sizeof(v), 0) >= 0;
	return state > 0;
}

static void mmap_log(ULONG size, ULONG ref)
{
	char line[640], *d = line;
	ULONG *sp = (ULONG *)__builtin_frame_address(0);
	int found = 0;
	d = put_str(d, "mmap "); d = put_num(d, size);
	d = put_str(d, " free "); d = put_num(d, AvailMem(MEMF_ANY));
	d = put_str(d, " ref "); d = put_num(d, ref);
	d = put_str(d, " stack");
	for (int i = 0; i < 512 && found < 40; i++)
	{
		ULONG w = sp[i];
		if (w > ref - 0x2800000 && w < ref + 0x2800000 && !(w & 1))
		{
			*d++ = ' ';
			d = put_num(d, w);
			found++;
		}
	}
	*d++ = '\n';
	BPTR f = Open((CONST_STRPTR)"RAM:vcmi-mmap.txt", MODE_READWRITE);
	if (f)
	{
		Seek(f, 0, OFFSET_END);
		Write(f, line, d - line);
		Close(f);
	}
}

/* The arena: one large AllocMem taken at the first allocation, before the program opens screens or
 * loads anything, from which the pieces are carved. Reason: on ApolloOS R10, opening an 800x600
 * screen left fast memory in pieces (366 MB free, largest block 614 KB), so later 1 MB AllocMem
 * calls failed and VCMI stalled. With the arena, the program's memory never depends on how the
 * system's free memory is split. Off unless the DOS variable VCMI_ARENA is set: on CoffinOS memory
 * didn't fragment and the arena measured no gain (2026-12-06, core 12846). "auto" = the largest
 * free block minus ARENA_HEADROOM (left for the system: screens, libraries, buffers), at most
 * ARENA_MAX; a number = that many MB. When the arena is used up, pieces come from AllocMem. */
#define ARENA_HEADROOM (64UL * 1024 * 1024)
#define ARENA_MAX (448UL * 1024 * 1024)
#define ARENA_MIN (32UL * 1024 * 1024)
static char *arena_base, *arena_next, *arena_end;
static ULONG arena_size;
static int arena_tried;

/* VCMI_ARENA: unset or 0 = off (the default; CoffinOS doesn't fragment), "auto" = the largest free
   block minus ARENA_HEADROOM (at most ARENA_MAX), a number = that many MB.
   Returns -1 for off, -2 for auto, else MB */
static long arena_setting(void)
{
	/* GetVar only when dos.library is open: the first malloc can come from a startup constructor */
	extern struct DosLibrary *DOSBase;
	char buf[16];
	if (!DOSBase || GetVar((CONST_STRPTR)"VCMI_ARENA", (STRPTR)buf, sizeof(buf), 0) <= 0)
		return -1;
	if ((buf[0] | 0x20) == 'a')
		return -2;
	long v = 0;
	for (const char *c = buf; *c >= '0' && *c <= '9'; c++)
		v = v * 10 + (*c - '0');
	return v > 0 ? v : -1;
}

static void arena_init(void)
{
	arena_tried = 1;
	long mb = arena_setting();
	ULONG want;
	if (mb == -1)
		return;
	if (mb > 0)
		want = (ULONG)mb * 1024 * 1024;
	else
	{
		ULONG largest = AvailMem(MEMF_ANY | MEMF_LARGEST);
		if (largest < ARENA_HEADROOM + ARENA_MIN)
			return;
		want = largest - ARENA_HEADROOM;
		if (want > ARENA_MAX)
			want = ARENA_MAX;
	}
	want &= ~4095UL;
	arena_base = AllocMem(want, MEMF_ANY);
	if (!arena_base)
		return;
	arena_size = want;
	arena_next = arena_base;
	arena_end = arena_base + want;
}

/* the header also keeps two pieces from looking contiguous, so dlmalloc never merges them */
static void *amiga_mmap(size_t size)
{
	ULONG total = (size + sizeof(struct piece) + 15) & ~15UL;
	struct piece *p = NULL;
	if (!arena_tried)
		arena_init();
	if (mmaplog_on())
		{ extern void *dlmalloc(size_t); mmap_log(size, (ULONG)&dlmalloc); }
	if (arena_base && (ULONG)(arena_end - arena_next) >= total)
	{
		p = (struct piece *)arena_next;
		arena_next += total;
		p->arena = 1;
	}
	else
	{
		total = size + sizeof(struct piece);
		p = AllocMem(total, MEMF_ANY);
		if (!p)
		{
			mmap_failed(total);
			return (void *)~(size_t)0;
		}
		p->arena = 0;
	}
	p->size = total;
	p->prev = NULL;
	p->next = pieces;
	if (pieces)
		pieces->prev = p;
	pieces = p;
	mark_pages(p, 1);
	return p + 1;
}

/* dlmalloc also tries to give back just the tail of a segment; AllocMem blocks can't be split,
 * so anything but a whole piece is refused (dlmalloc then keeps the memory) */
static int amiga_munmap(void *mem, size_t size)
{
	struct piece *p = pieces;
	while (p && (p + 1 != mem || (p->size != size + sizeof(struct piece) && !p->arena)))
		p = p->next;
	if (!p || p->arena)
		return -1; /* arena pieces stay with dlmalloc, which reuses them */
	mark_pages(p, 0);
	if (p->prev)
		p->prev->next = p->next;
	else
		pieces = p->next;
	if (p->next)
		p->next->prev = p->prev;
	FreeMem(p, p->size);
	return 0;
}

/* A test-and-set lock instead of an exec semaphore: ReleaseSemaphore hands the semaphore straight
 * to a waiting task, so two threads allocating at once switched tasks on every call (3 threads
 * churning took 7x as long as one doing all the work). Here the running task keeps the lock for
 * the rest of its time slice, and a task that finds it taken yields. All VCMI threads run at the
 * same priority, so the holder gets the CPU back; after a run of yields, Delay() covers the case
 * of a lower-priority holder. */
#include <proto/dos.h>
extern struct DosLibrary *DOSBase;

static void amiga_yield(void)
{
	Forbid();
	SysBase->SysFlags |= 1 << 15; /* reschedule on Permit, as libpthread's sched_yield does */
	Permit();
}

/* Who holds the lock, for hang reports: the task and the address dlmalloc/dlfree... returns to. */
volatile struct Task *__vcmi_mlock_owner;
volatile ULONG __vcmi_mlock_caller;

static int task_alive(struct Task *t)
{
	int alive = 0;
	Forbid();
	if (t == SysBase->ThisTask)
		alive = 1;
	for (struct Node *n = SysBase->TaskReady.lh_Head; !alive && n->ln_Succ; n = n->ln_Succ)
		alive = (struct Task *)n == t;
	for (struct Node *n = SysBase->TaskWait.lh_Head; !alive && n->ln_Succ; n = n->ln_Succ)
		alive = (struct Task *)n == t;
	Permit();
	return alive;
}

static char *hex(char *p, ULONG v)
{
	for (int i = 28; i >= 0; i -= 4)
		*p++ = "0123456789abcdef"[(v >> i) & 15];
	return p;
}

/* After ~10 s of waiting, say once who holds the lock: Games:VCMI/mlock.txt (dos.library only, no
   malloc, no stdio, since that would need this very lock). */
static void report_stuck(void)
{
	static volatile int done;
	if (done)
		return;
	done = 1;
	struct Task *o = (struct Task *)__vcmi_mlock_owner, *me = FindTask(NULL);
	ULONG caller = __vcmi_mlock_caller;
	int alive = o ? task_alive(o) : 0;
	char buf[256], *p = buf;
	const char *s = "malloc lock stuck: owner ";
	while (*s) *p++ = *s++;
	p = hex(p, (ULONG)o);
	s = alive ? " (alive) '" : " (GONE) '";
	while (*s) *p++ = *s++;
	/* a gone task's memory is freed but usually still intact: print its name anyway, printable only */
	if (o && TypeOfMem(o) && o->tc_Node.ln_Name && TypeOfMem(o->tc_Node.ln_Name))
		for (const char *n = o->tc_Node.ln_Name; *n >= ' ' && *n < 127 && p < buf + 120; n++) *p++ = *n;
	s = "' caller ";
	while (*s) *p++ = *s++;
	p = hex(p, caller);
	s = " waiter ";
	while (*s) *p++ = *s++;
	p = hex(p, (ULONG)me);
	s = " '";
	while (*s) *p++ = *s++;
	if (me->tc_Node.ln_Name)
		for (const char *n = me->tc_Node.ln_Name; *n && p < buf + 240; n++) *p++ = *n;
	*p++ = '\'';
	*p++ = '\n';
	BPTR fh = Open((CONST_STRPTR) "Games:VCMI/mlock.txt", MODE_NEWFILE);
	if (fh)
	{
		Write(fh, buf, p - buf);
		Close(fh);
	}
}

/* The lock is Forbid(): on one CPU a malloc call (microseconds) simply runs to the end without a
 * task switch, so no thread ever waits for another. The yield-and-Delay lock before it stalled a
 * thread for a whole 20 ms tick whenever the holder ran at a lower priority (seen in V4 profiles of
 * battles: dos.library Delay and timer.device time from this loop). The flag stays for the one way a
 * holder can lose the CPU inside: a Wait() in the debug heap report's file output, which breaks the
 * Forbid; then the waiter leaves Forbid and waits as the old lock did. */
static int amiga_lock(volatile char *l, ULONG caller)
{
	Forbid();
	for (unsigned n = 0; *l; n++)
	{
		Permit();
		if (n < 100)
			amiga_yield();
		else
			Delay(1);
		if (n == 100 + 500) /* 500 ticks = 10 s */
			report_stuck();
		Forbid();
	}
	*l = 1;
	__vcmi_mlock_owner = SysBase->ThisTask;
	__vcmi_mlock_caller = caller;
	return 0;
}

static void amiga_unlock(volatile char *l)
{
	__vcmi_mlock_owner = 0;
	*l = 0;
	Permit();
}

static int amiga_trylock(volatile char *l)
{
	Forbid();
	if (*l)
	{
		Permit();
		return 0;
	}
	*l = 1;
	__vcmi_mlock_owner = SysBase->ThisTask;
	__vcmi_mlock_caller = (ULONG)__builtin_return_address(0);
	return 1;
}

#define USE_LOCKS 2
#define MLOCK_T volatile char
#define INITIAL_LOCK(l) (*(l) = 0, 0)
#define DESTROY_LOCK(l) (0)
#define ACQUIRE_LOCK(l) amiga_lock((l), (ULONG)__builtin_return_address(0))
#define RELEASE_LOCK(l) amiga_unlock(l)
#define TRY_LOCK(l) amiga_trylock(l)
static MLOCK_T malloc_global_mutex;

/* Prefixed names: unprefixed, gcc turns the malloc+memset in dlmalloc's calloc into a call to
 * calloc itself (endless recursion). The standard names are defined below. */
#define USE_DL_PREFIX 1
#define HAVE_MORECORE 0
#define HAVE_MMAP 1
#define HAVE_MREMAP 0
#define MMAP(s) amiga_mmap(s)
#define DIRECT_MMAP(s) amiga_mmap(s)
#define MUNMAP(a, s) amiga_munmap((a), (s))
#define MMAP_CLEARS 0
#define DEFAULT_GRANULARITY (1024 * 1024)
/* Few OS calls under the lock: an AllocMem/FreeMem can Wait() (a semaphore in the memory system),
   which breaks the Forbid() lock and lets other threads find it taken (V4 battle profiles: Delay()
   time in amiga_lock). Every block comes from dlmalloc's segments, which are kept instead of
   trimmed: memory goes back to the system at exit. No direct mmap even for big blocks: a freed
   arena piece can't be given back on its own, so dlmalloc must keep it to reuse it. */
#define DEFAULT_MMAP_THRESHOLD MAX_SIZE_T
#define DEFAULT_TRIM_THRESHOLD MAX_SIZE_T
#define malloc_getpagesize 4096
#define LACKS_SYS_MMAN_H 1
#define LACKS_SYS_PARAM_H 1
#define LACKS_SCHED_H 1
#define LACKS_TIME_H 1 /* time() would only seed a magic value */
#define NO_MALLINFO 1
#define NO_MALLOC_STATS 1
#define MALLOC_FAILURE_ACTION errno = ENOMEM;

/* say what went wrong before aborting: the pointer and the caller of the last free/realloc */
static void *last_caller;
static int heap_walk_report(const char *where, int quiet); /* after malloc.c: needs its chunk macros */
static void amiga_hex(char *d, ULONG v) { for (int i = 7; i >= 0; i--, v >>= 4) d[i] = "0123456789abcdef"[v & 15]; }
static void amiga_heap_error(const char *what, void *ptr, int fatal)
{
	static int reported;
	if (!fatal && reported++)
		return;
	char msg[96] = "dlmalloc: ";
	int n = 10;
	while (*what) msg[n++] = *what++;
	memcpy(msg + n, " 00000000 from 00000000 (this 00000000 sysbase@ 00000000)\n", 59);
	amiga_hex(msg + n + 1, (ULONG)ptr);
	amiga_hex(msg + n + 15, (ULONG)last_caller);
	amiga_hex(msg + n + 30, (ULONG)&amiga_heap_error);
	amiga_hex(msg + n + 48, (ULONG)&SysBase);
	write(2, msg, n + 58); /* fd 2: a thread has no Output() */
	if (fatal)
	{
		/* Not abort(): it runs exit() and the static destructors with the malloc lock held, so the
		   first free() deadlocks this thread and every other one behind it (2026-11-24, the battle
		   "hang"). Find the damaged chunk instead, then trap: the crash catcher (crashcatch.c) writes
		   the stack and parks this thread; without it the system shows its Software Failure. The lock
		   stays held so no other thread builds on the broken heap. */
		heap_walk_report("dlmalloc's own check", 0);
		__asm__ volatile("illegal");
		for (;;)
			Wait(0);
	}
}
/* newlib's free ignored pointers it had not handed out, and libstdc++'s locale teardown frees a
 * static moneypunct cache when a game starts: free() checks pointers against the pieces (is_ours)
 * and reports such frees once. Anything dlmalloc itself still finds wrong is reported the same way. */
#define USAGE_ERROR_ACTION(m, p) amiga_heap_error("ignored free of", (p), 0)
#define CORRUPTION_ERROR_ACTION(m) amiga_heap_error("heap corrupted", 0, 1)

#include "../../deps/src/dlmalloc/malloc.c"

/* Walk every segment's chunks; at the first header that doesn't add up, write Games:VCMI/heap.txt:
   the bad chunk, the one before it and 256 bytes around the break, so its contents show what wrote
   there. dos.library only (no malloc, no stdio): called with the malloc lock held. */
static const char *volatile hc_last_good = "(none yet)";
static volatile unsigned long hc_count;

/* where heap_walk_report writes; a test program points it elsewhere */
const char *__vcmi_heap_report = "Games:VCMI/heap.txt";

static int heap_walk_report(const char *where, int quiet)
{
	static char buf[4096];
	char *p = buf;
#define PUTS(str) do { for (const char *q_ = (str); *q_ && p < buf + sizeof(buf) - 16; ) *p++ = *q_++; } while (0)
#define PUTX(v) do { if (p < buf + sizeof(buf) - 16) { amiga_hex(p, (ULONG)(v)); p += 8; } } while (0)
	mstate m = gm;
	PUTS("heap walk at: ");
	PUTS(where);
	PUTS("\nlast good check: ");
	PUTS(hc_last_good);
	PUTS("  checks so far ");
	PUTX(hc_count);
	PUTS("\ntop ");
	PUTX(m->top);
	PUTS(" topsize ");
	PUTX(m->topsize);
	PUTS(" last_caller ");
	PUTX(last_caller);
	PUTS("\n");
	int nseg = 0, bad = 0;
	for (msegmentptr sp = &m->seg; sp && !bad && nseg < 4096; sp = sp->next, nseg++)
	{
		char *base = sp->base, *end = sp->base + sp->size;
		if (!TypeOfMem(base) || !TypeOfMem(end - 1))
		{
			PUTS("segment not in RAM ");
			PUTX(base);
			PUTS("\n");
			bad = 1;
			break;
		}
		mchunkptr q = align_as_chunk(base), prev = 0;
		while ((char *)q >= base && (char *)q < end && q != m->top && q->head != FENCEPOST_HEAD)
		{
			size_t sz = chunksize(q);
			mchunkptr nx = (mchunkptr)((char *)q + sz);
			const char *why = 0;
			if (sz < MIN_CHUNK_SIZE || (sz & CHUNK_ALIGN_MASK))
				why = "bad size";
			else if ((char *)nx > end)
				why = "runs past segment";
			else if (nx != m->top && nx->head != FENCEPOST_HEAD && (cinuse(q) != 0) != (pinuse(nx) != 0))
				why = "next PINUSE disagrees";
			else if (!cinuse(q) && nx != m->top && nx->head != FENCEPOST_HEAD && nx->prev_foot != sz)
				why = "free chunk footer wrong";
			if (why)
			{
				PUTS("BAD chunk ");
				PUTX(q);
				PUTS(": ");
				PUTS(why);
				PUTS(" head ");
				PUTX(q->head);
				PUTS(" prev chunk ");
				PUTX(prev);
				PUTS(" head ");
				PUTX(prev ? prev->head : 0);
				PUTS(" segment ");
				PUTX(base);
				PUTS("-");
				PUTX(end);
				PUTS("\n");
				ULONG *d = (ULONG *)(((ULONG)q - 128) & ~3UL);
				for (int i = 0; i < 64; i++)
				{
					if (i % 8 == 0)
					{
						PUTS(i ? "\n" : "");
						PUTX(d + i);
						PUTS(":");
					}
					PUTS(" ");
					PUTX(TypeOfMem(d + i) ? d[i] : 0);
				}
				PUTS("\n");
				bad = 1;
				break;
			}
			prev = q;
			q = nx;
		}
	}
	/* small bins: every free chunk's links must point back at it (a write into freed memory breaks them) */
	for (bindex_t i = 0; !bad && i < NSMALLBINS; i++)
	{
		/* an empty bin keeps stale links to the chunk last taken from it (unlink_first_small_chunk
		   only clears the smallmap bit), so walk only the bins smallmap marks as holding chunks */
		if (!smallmap_is_marked(m, i))
			continue;
		sbinptr b = smallbin_at(m, i);
		int n = 0;
		for (mchunkptr q = b->fd; q != b && n < 100000; q = q->fd, n++)
		{
			if (!TypeOfMem(q) || q->fd->bk != q || q->bk->fd != q)
			{
				PUTS("BAD small-bin link: bin ");
				PUTX(i);
				PUTS(" chunk ");
				PUTX(q);
				PUTS(" fd ");
				PUTX(TypeOfMem(q) ? q->fd : 0);
				PUTS(" bk ");
				PUTX(TypeOfMem(q) ? q->bk : 0);
				PUTS("\n");
				ULONG *d = (ULONG *)(((ULONG)q - 64) & ~3UL);
				for (int k = 0; k < 48 && TypeOfMem(q); k++)
				{
					if (k % 8 == 0)
					{
						PUTS(k ? "\n" : "");
						PUTX(d + k);
						PUTS(":");
					}
					PUTS(" ");
					PUTX(TypeOfMem(d + k) ? d[k] : 0);
				}
				PUTS("\n");
				bad = 1;
				break;
			}
		}
	}
	/* tree bins (chunks of 256 bytes and up): each is a bitwise trie on the size, at most about
	   32 levels deep, whose nodes also head a ring of same-size chunks. An overwrite of freed
	   memory breaks the child/parent links (2026-11-25: an audio buffer overrun left float
	   samples in a root, and malloc then followed them round a cycle forever). Every pointer is
	   checked before it is followed; a node count cap catches cycles. */
	for (bindex_t i = 0; !bad && i < NTREEBINS; i++)
	{
		if (!treemap_is_marked(m, i))
			continue;
		tchunkptr stack[128];
		int depth = 0, nodes = 0;
		tchunkptr root = *treebin_at(m, i);
		const char *why = 0;
		tchunkptr t = root, parent = (tchunkptr)treebin_at(m, i);
		if (!root)
			why = "marked bin has no root";
		else
			stack[depth++] = root;
		while (!why && depth > 0)
		{
			t = stack[--depth];
			if (++nodes > 200000)
			{
				why = "too many nodes (cycle?)";
				break;
			}
			if (((ULONG)t & 1) || !TypeOfMem(t) || !TypeOfMem((char *)t + sizeof(struct malloc_tree_chunk) - 1))
			{
				why = "node not in RAM";
				break;
			}
			if (!segment_holding(m, (char *)t))
			{
				why = "node outside the heap";
				break;
			}
			parent = t->parent;
			if (cinuse(t))
				why = "node marked in use";
			else if (t->index != i)
				why = "node index is not its bin";
			else
			{
				bindex_t want;
				size_t sz = chunksize(t);
				compute_tree_index(sz, want);
				if (sz < MIN_LARGE_SIZE || want != i)
					why = "node size does not belong in this bin";
			}
			if (!why && t == root && t->parent != (tchunkptr)treebin_at(m, i))
				why = "root's parent is not its bin";
			/* the ring of same-size chunks hanging off this node */
			int ring = 0;
			for (tchunkptr u = t; !why; )
			{
				tchunkptr f = u->fd;
				if (((ULONG)f & 1) || !TypeOfMem(f) || f->bk != u || chunksize(f) != chunksize(t))
					why = "same-size ring broken";
				else if (++ring > 100000)
					why = "same-size ring too long (cycle?)";
				u = f;
				if (u == t)
					break;
			}
			for (int c = 0; !why && c < 2; c++)
			{
				tchunkptr k = t->child[c];
				if (!k)
					continue;
				if (((ULONG)k & 1) || !TypeOfMem(k) || !TypeOfMem((char *)k + sizeof(struct malloc_tree_chunk) - 1))
					why = "child not in RAM";
				else if (k->parent != t)
					why = "child's parent link is not this node";
				else if (depth >= (int)(sizeof(stack) / sizeof(stack[0])))
					why = "tree deeper than a trie can be";
				else
					stack[depth++] = k;
			}
		}
		if (why)
		{
			PUTS("BAD tree bin ");
			PUTX(i);
			PUTS(": ");
			PUTS(why);
			PUTS(" root ");
			PUTX(root);
			PUTS(" node ");
			PUTX(t);
			PUTS(" parent ");
			PUTX(parent);
			PUTS("\n");
			ULONG *d = (ULONG *)(((ULONG)t - 64) & ~3UL);
			for (int k = 0; k < 48 && TypeOfMem(t); k++)
			{
				if (k % 8 == 0)
				{
					PUTS(k ? "\n" : "");
					PUTX(d + k);
					PUTS(":");
				}
				PUTS(" ");
				PUTX(TypeOfMem(d + k) ? d[k] : 0);
			}
			PUTS("\n");
			bad = 1;
		}
	}
	if (!bad)
		PUTS("no bad chunk header, small-bin or tree-bin link found (damage in a mmapped chunk?)\n");
#undef PUTS
#undef PUTX
	if (bad || !quiet)
	{
		BPTR fh = Open((CONST_STRPTR) __vcmi_heap_report, MODE_NEWFILE);
		if (fh)
		{
			Write(fh, buf, p - buf);
			Close(fh);
		}
	}
	return bad;
}

/* VCMI_HEAPCHECK set: walk the heap at the call sites VCMI marks (every frame, every network pack)
   to bracket a heap overwrite; at the first damage write heap.txt and trap like a heap error.
   `where` must stay valid (a string literal or a type name). Off: one test of a cached flag. */
int __vcmi_heap_check(const char *where)
{
	static int enabled = -1;
	if (enabled < 0)
	{
		char v[8];
		enabled = GetVar((CONST_STRPTR) "VCMI_HEAPCHECK", (STRPTR)v, sizeof(v), 0) >= 0;
	}
	if (!enabled)
		return 0;
	ACQUIRE_LOCK(&gm->mutex);
	int bad = heap_walk_report(where, 1);
	if (!bad)
	{
		hc_last_good = where;
		hc_count++;
		RELEASE_LOCK(&gm->mutex);
		return 0;
	}
	/* keep the lock: no thread builds on the damage; the crash catcher reports this stack */
	__asm__ volatile("illegal");
	for (;;)
		Wait(0);
}

/* For tests: walk the heap now, whatever VCMI_HEAPCHECK says, and return 1 if it is damaged
   (the report goes to __vcmi_heap_report) instead of trapping. */
int __vcmi_heap_walk(const char *where)
{
	ACQUIRE_LOCK(&gm->mutex);
	int bad = heap_walk_report(where, 1);
	RELEASE_LOCK(&gm->mutex);
	return bad;
}

/* Is m inside a piece? Pages at the ends of a piece are only partly inside: walk the list then. */
static int is_ours(void *m)
{
	ULONG pg = (ULONG)m >> 12;
	if (page_map[pg >> 5] & (1UL << (pg & 31)))
		return 1;
	int found = 0;
	ACQUIRE_LOCK(&gm->mutex);
	for (struct piece *p = pieces; p && !found; p = p->next)
		found = (char *)m >= (char *)(p + 1) && (char *)m < (char *)p + p->size;
	RELEASE_LOCK(&gm->mutex);
	return found;
}

static int check_free(void *p, void *caller)
{
	/* every free records its caller (racy between threads, good enough for the error reports):
	   dlfree's own checks (double free, broken header) report it too */
	if (p)
		last_caller = caller;
	if (!p || is_ours(p))
		return 1;
	amiga_heap_error("ignored free of", p, 0);
	return 0;
}

static void *checked_realloc(void *p, size_t n, void *caller)
{
	if (check_free(p, caller))
		return dlrealloc(p, n);
	return dlmalloc(n); /* the old size is unknown, so nothing can be copied */
}

void *malloc(size_t n) { return dlmalloc(n); }
void free(void *p) { if (check_free(p, __builtin_return_address(0))) dlfree(p); }
/* C++ delete, defined here so the heap reports name the code that deleted, not libstdc++'s
   operator delete (mangled names; libstdc++'s own objects for them are then not linked) */
void _ZdlPv(void *p) { if (check_free(p, __builtin_return_address(0))) dlfree(p); }
void _ZdaPv(void *p) { if (check_free(p, __builtin_return_address(0))) dlfree(p); }
void _ZdlPvm(void *p, unsigned long n) { (void)n; if (check_free(p, __builtin_return_address(0))) dlfree(p); }
void _ZdaPvm(void *p, unsigned long n) { (void)n; if (check_free(p, __builtin_return_address(0))) dlfree(p); }
void *realloc(void *p, size_t n) { return checked_realloc(p, n, __builtin_return_address(0)); }
void *calloc(size_t c, size_t n) { return dlcalloc(c, n); }
void *memalign(size_t a, size_t n) { return dlmemalign(a, n); }
int posix_memalign(void **p, size_t a, size_t n) { return dlposix_memalign(p, a, n); }
void *valloc(size_t n) { return dlvalloc(n); }
void *pvalloc(size_t n) { return dlpvalloc(n); }
size_t malloc_usable_size(void *p) { return dlmalloc_usable_size(p); }
int malloc_trim(size_t pad) { return dlmalloc_trim(pad); }

/* newlib's internal entry points (stdio, strdup, ...) */
void *_malloc_r(struct _reent *r, size_t n) { (void)r; return dlmalloc(n); }
void _free_r(struct _reent *r, void *p) { (void)r; if (check_free(p, __builtin_return_address(0))) dlfree(p); }
void *_realloc_r(struct _reent *r, void *p, size_t n) { (void)r; return checked_realloc(p, n, __builtin_return_address(0)); }
void *_calloc_r(struct _reent *r, size_t c, size_t n) { (void)r; return dlcalloc(c, n); }
void *_memalign_r(struct _reent *r, size_t a, size_t n) { (void)r; return dlmemalign(a, n); }
void *_valloc_r(struct _reent *r, size_t n) { (void)r; return dlvalloc(n); }
void *_pvalloc_r(struct _reent *r, size_t n) { (void)r; return dlpvalloc(n); }
size_t _malloc_usable_size_r(struct _reent *r, void *p) { (void)r; return dlmalloc_usable_size(p); }
void *aligned_alloc(size_t a, size_t n) { return dlmemalign(a, n); }

/* same slot newlib's allocator used: after C++ destructors and the pthread join (-5, -6) */
void __dlmalloc_free_all(void)
{
	while (pieces)
	{
		struct piece *p = pieces;
		pieces = p->next;
		if (!p->arena)
			FreeMem(p, p->size);
	}
	if (arena_base)
		FreeMem(arena_base, arena_size);
	arena_base = NULL;
}
ADD2EXIT(__dlmalloc_free_all, -99);
