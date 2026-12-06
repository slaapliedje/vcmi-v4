/* allocfrag: does exec's allocator keep one large free block while a program takes 1 MB pieces?
 * Takes up to 300 pieces of 1 MB + 16 bytes with AllocMem(MEMF_ANY) (as VCMI's allocator does),
 * prints free memory and the largest free block every 10 pieces, then frees everything.
 * With "small", one 64-byte AllocMem is taken after every piece as well.
 * ASCII only. */
#include <exec/memory.h>
#include <proto/exec.h>
#include <stdio.h>
#include <string.h>

#define MAXP 300
#define PIECE (1024UL * 1024UL + 16UL)

int main(int argc, char **argv)
{
	static APTR big[MAXP], small[MAXP];
	int withSmall = argc > 1 && strcmp(argv[1], "small") == 0;
	int n = 0;
	printf("start: free %lu largest %lu\n", (unsigned long)AvailMem(MEMF_ANY), (unsigned long)AvailMem(MEMF_ANY | MEMF_LARGEST));
	for (; n < MAXP; n++)
	{
		big[n] = AllocMem(PIECE, MEMF_ANY);
		if (!big[n])
		{
			printf("piece %d: AllocMem(%lu) FAILED: free %lu largest %lu\n", n, PIECE, (unsigned long)AvailMem(MEMF_ANY),
			       (unsigned long)AvailMem(MEMF_ANY | MEMF_LARGEST));
			break;
		}
		small[n] = withSmall ? AllocMem(64, MEMF_ANY) : NULL;
		if (n % 10 == 9 || n < 3)
			printf("after %3d pieces: at %08lx  free %lu largest %lu\n", n + 1, (unsigned long)big[n],
			       (unsigned long)AvailMem(MEMF_ANY), (unsigned long)AvailMem(MEMF_ANY | MEMF_LARGEST));
	}
	for (int i = 0; i < n; i++)
	{
		FreeMem(big[i], PIECE);
		if (small[i])
			FreeMem(small[i], 64);
	}
	printf("end: free %lu largest %lu\n", (unsigned long)AvailMem(MEMF_ANY), (unsigned long)AvailMem(MEMF_ANY | MEMF_LARGEST));
	return 0;
}
