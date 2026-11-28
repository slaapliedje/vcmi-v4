/* copytest: is libvcmicompat's memcpy (port/compat/src/fastcopy.c) correct, and how fast is it?
 *   copytest [MB]      (MB: size of the speed test, default 2; 0 skips it)
 * Correctness: every size 0-1100 and a few large ones, at every source and destination offset
 * 0-7, compared with a byte loop; the bytes just outside the destination must stay untouched.
 * Speed: copies an MB-sized block 20 times and prints MB/s. Prints PASS/FAIL. ASCII only. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static unsigned char *src, *dst, *ref;

static int check(size_t n, int so, int doff)
{
	memset(dst, 0xAA, n + 32);
	memset(ref, 0xAA, n + 32);
	for (size_t i = 0; i < n; i++)
		ref[8 + doff + i] = src[so + i];
	void *r = memcpy(dst + 8 + doff, src + so, n);
	if (r != dst + 8 + doff)
		return 0;
	return memcmp(dst, ref, n + 32) == 0;
}

int main(int argc, char **argv)
{
	int mb = argc > 1 ? atoi(argv[1]) : 2;
	const size_t big[] = {4095, 4096, 4097, 65536 + 13, 800 * 4 * 3 + 5};
	size_t maxn = 65536 + 64;
	src = malloc(maxn + 64);
	dst = malloc(maxn + 64);
	ref = malloc(maxn + 64);
	if (!src || !dst || !ref)
	{
		printf("out of memory\n");
		return 20;
	}
	for (size_t i = 0; i < maxn + 64; i++)
		src[i] = (unsigned char)(i * 7 + 3);

	int fails = 0;
	for (int so = 0; so < 8; so++)
		for (int doff = 0; doff < 8; doff++)
		{
			for (size_t n = 0; n <= 1100; n++)
				if (!check(n, so, doff))
				{
					if (fails++ < 10)
						printf("FAIL n=%lu src+%d dst+%d\n", (unsigned long)n, so, doff);
				}
			for (unsigned b = 0; b < sizeof(big) / sizeof(big[0]); b++)
				if (!check(big[b], so, doff))
				{
					if (fails++ < 10)
						printf("FAIL n=%lu src+%d dst+%d\n", (unsigned long)big[b], so, doff);
				}
		}
	printf("correctness: %s\n", fails ? "FAIL" : "PASS");

	if (mb > 0)
	{
		size_t n = (size_t)mb << 20;
		unsigned char *a = malloc(n + 16), *b = malloc(n + 16);
		if (a && b)
		{
			memset(a, 1, n);
			memset(b, 2, n);
			clock_t t0 = clock();
			for (int i = 0; i < 20; i++)
				memcpy(b + (i & 1) * 8, a, n);
			double s = (double)(clock() - t0) / CLOCKS_PER_SEC;
			printf("speed: %d MB x 20 in %.2f s = %.0f MB/s\n", mb, s, s > 0 ? 20.0 * mb / s : 0.0);
		}
	}
	return fails ? 10 : 0;
}
