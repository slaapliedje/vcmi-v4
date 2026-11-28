/* lvos: print every library/device vector that points into [LO, HI). */
#include <exec/execbase.h>
#include <proto/exec.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
extern struct ExecBase *SysBase;
static char buf[65536]; static int len;
static void out(const char *f, ...) { va_list a; va_start(a, f); if (len < (int)sizeof(buf) - 200) len += vsprintf(buf + len, f, a); va_end(a); }
static ULONG lo, hi;
static void scan(struct List *l)
{
	for (struct Node *n = l->lh_Head; n->ln_Succ; n = n->ln_Succ) {
		struct Library *b = (struct Library *)n;
		for (UWORD i = 1; i <= b->lib_NegSize / 6 && i < 400; i++) {
			UBYTE *v = (UBYTE *)b - 6 * i;
			if (*(UWORD *)v != 0x4EF9) continue;
			ULONG t = *(ULONG *)(v + 2);
			if (t >= lo && t < hi) out("%08lx %s -%d\n", t, n->ln_Name, 6 * i);
		}
	}
}
int main(int argc, char **argv)
{
	lo = strtoul(argv[1], 0, 16); hi = strtoul(argv[2], 0, 16);
	Forbid(); scan(&SysBase->LibList); scan(&SysBase->DeviceList); Permit();
	fwrite(buf, 1, len, stdout);
	return 0;
}
