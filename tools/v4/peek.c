/* peek: read memory on the running V4 over rsh.
 *   peek                  ExecBase->LastAlert[0..3] (alert number, task, ...)
 *   peek <hexaddr> [n]    n longwords (default 16) from addr, 8 per line
 * Only reads. A bad address can still bus-error, so stay inside RAM/ROM you know is mapped. */
#include <exec/execbase.h>
#include <proto/exec.h>
#include <stdio.h>
#include <stdlib.h>

extern struct ExecBase *SysBase;

int main(int argc, char **argv)
{
	if (argc < 2)
	{
		printf("LastAlert %08lx %08lx %08lx %08lx\n", (unsigned long)SysBase->LastAlert[0],
			(unsigned long)SysBase->LastAlert[1], (unsigned long)SysBase->LastAlert[2],
			(unsigned long)SysBase->LastAlert[3]);
		printf("ThisTask %08lx  ExecBase %08lx\n", (unsigned long)SysBase->ThisTask, (unsigned long)SysBase);
		return 0;
	}
	unsigned long addr = strtoul(argv[1], NULL, 16) & ~3UL;
	int n = argc > 2 ? atoi(argv[2]) : 16;
	if (n < 1 || n > 4096)
		n = 16;
	volatile unsigned long *p = (volatile unsigned long *)addr;
	for (int i = 0; i < n; i++)
	{
		if (i % 8 == 0)
			printf("%s%08lx:", i ? "\n" : "", addr + 4 * i);
		printf(" %08lx", p[i]);
	}
	printf("\n");
	return 0;
}
