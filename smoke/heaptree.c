/* heaptree: does the VCMI_HEAPCHECK walker (port/compat/src/dlmalloc_amiga.c) catch damage in
 * dlmalloc's tree bins, the large free chunks it never used to check?
 *   heaptree [reportfile]     (default RAM:heaptree.txt)
 * Fills the tree bins with freed blocks of 300-40000 bytes (each kept apart by a live block so
 * they don't merge), checks that a clean heap passes, then breaks one free chunk's tree links in
 * three ways seen or likely on the V4, checks each is caught, and restores them. Prints PASS or
 * FAIL per case. ASCII only. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern int __vcmi_heap_walk(const char *where);
extern const char *__vcmi_heap_report;

#define N 64

int main(int argc, char **argv)
{
	static void *keep[N], *gap[N];
	int fails = 0;
	__vcmi_heap_report = argc > 1 ? argv[1] : "RAM:heaptree.txt";

	for (int i = 0; i < N; i++)
	{
		keep[i] = malloc(300 + i * 620);
		gap[i] = malloc(16);
	}
	for (int i = 0; i < N; i++)
		free(keep[i]); /* each stays a separate free chunk: its neighbours are live */

	int bad = __vcmi_heap_walk("clean heap");
	printf("clean heap: %s\n", bad ? "FAIL (reported damage)" : "PASS");
	fails += bad;

	/* a free chunk's user area starts with fd, bk, child[0], child[1], parent, index */
	void **u = (void **)keep[N / 2];
	void *save[6];
	memcpy(save, u, sizeof(save));

	struct
	{
		const char *name;
		int slot;
		void *value;
	} cases[] = {
		{"child points at itself (cycle)", 2, u - 2},
		{"child is float samples", 3, (void *)0x3e179000UL},
		{"parent overwritten", 4, (void *)0xbe0b8000UL},
	};
	for (unsigned c = 0; c < sizeof(cases) / sizeof(cases[0]); c++)
	{
		u[cases[c].slot] = cases[c].value;
		bad = __vcmi_heap_walk(cases[c].name);
		memcpy(u, save, sizeof(save));
		printf("%s: %s\n", cases[c].name, bad ? "PASS (caught)" : "FAIL (missed)");
		fails += !bad;
	}

	bad = __vcmi_heap_walk("restored heap");
	printf("restored heap: %s\n", bad ? "FAIL (reported damage)" : "PASS");
	fails += bad;

	for (int i = 0; i < N; i++)
		free(gap[i]);
	printf("%s\n", fails ? "FAILED" : "all ok");
	return fails ? 10 : 0;
}
