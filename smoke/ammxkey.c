/* ammxkey: does the 68080 cookie-cut copy of RGB565 sprites work as the Apollo PRM describes, and
 * how fast is it compared with plain C?   (V4 only: AMMX does not exist on other 68k CPUs)
 *   ammxkey
 * The loop the Vampire engineers suggested, per 4 pixels:
 *     load    (a0)+,e0          ; $FE18,$0801
 *     storem3 e0,#2,(a1)+       ; $FE19,$8226  writes each word unless it is $F81F
 * Encodings from ApolloKnowledgeBase core/cpu-68080/prm/ammx/{ammx-format,load,storem3}.md:
 * register numbers 0-7 are D0-D7, 8-31 E0-E23; storem3 mode 2 = 16-bit colour, $F81F transparent.
 * Correctness: rows of every width 1-67 with random pixels (a quarter $F81F), destination at every
 * word offset 0-3, guard words around the destination; compared with a C loop.
 * Speed: an 800x600 frame of sprite rows, 20 times, AMMX against C. ASCII only. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <time.h>

#define KEY 0xF81Fu

static void keyC(const uint16_t *s, uint16_t *d, int n)
{
	for (int i = 0; i < n; i++)
		if (s[i] != KEY)
			d[i] = s[i];
}

/* n4 groups of 4 pixels with load/storem3, then the rest in C */
static void keyAmmx(const uint16_t *s, uint16_t *d, int n)
{
	int n4 = n >> 2;
	if (n4)
	{
		register const uint16_t *a0 __asm__("a0") = s;
		register uint16_t *a1 __asm__("a1") = d;
		register int cnt __asm__("d1") = n4;
		__asm__ volatile(
			"1:\n\t"
			".short 0xFE18,0x0801\n\t" /* load (a0)+,e0 */
			".short 0xFE19,0x8226\n\t" /* storem3 e0,#2,(a1)+ */
			"subql #1,%2\n\t"
			"bnes 1b"
			: "+a"(a0), "+a"(a1), "+d"(cnt)
			:
			: "cc", "memory");
		s = a0;
		d = a1;
	}
	keyC(s, d, n & 3);
}

static uint32_t seed = 4711;
static uint16_t rnd16(void)
{
	seed = seed * 1103515245u + 12345u;
	uint16_t v = (uint16_t)(seed >> 12);
	return (seed >> 30) == 0 ? KEY : v; /* about a quarter transparent */
}

int main(void)
{
	static uint16_t src[80], dstA[80 + 16], dstC[80 + 16];
	int fails = 0;

	for (int w = 1; w <= 67; w++)
		for (int off = 0; off < 4; off++)
			for (int round = 0; round < 20; round++)
			{
				for (int i = 0; i < w; i++)
					src[i] = rnd16();
				for (int i = 0; i < 80 + 16; i++)
					dstA[i] = dstC[i] = (uint16_t)(0x1234 + i * 77);
				keyAmmx(src, dstA + 4 + off, w);
				keyC(src, dstC + 4 + off, w);
				if (memcmp(dstA, dstC, sizeof(dstA)))
				{
					if (fails++ < 8)
					{
						int i = 0;
						while (dstA[i] == dstC[i])
							i++;
						printf("FAIL w=%d off=%d: word %d is %04x, expected %04x\n", w, off, i - 4 - off, dstA[i], dstC[i]);
					}
				}
			}
	printf("correctness: %s\n", fails ? "FAIL" : "PASS");

	/* speed: 600 rows of 800 pixels, source and destination separate, 20 frames */
	uint16_t *s = malloc(800 * 600 * 2 + 16), *d = malloc(800 * 600 * 2 + 16);
	if (!s || !d)
		return 20;
	for (int i = 0; i < 800 * 600; i++)
		s[i] = rnd16();
	clock_t t0 = clock();
	for (int f = 0; f < 20; f++)
		for (int y = 0; y < 600; y++)
			keyAmmx(s + y * 800, d + y * 800, 800);
	clock_t t1 = clock();
	for (int f = 0; f < 20; f++)
		for (int y = 0; y < 600; y++)
			keyC(s + y * 800, d + y * 800, 800);
	clock_t t2 = clock();
	double a = (double)(t1 - t0) / CLOCKS_PER_SEC, c = (double)(t2 - t1) / CLOCKS_PER_SEC;
	printf("800x600 keyed frame: AMMX %.2f ms, C %.2f ms (%.1fx)\n", a * 1000 / 20, c * 1000 / 20, a > 0 ? c / a : 0.0);
	return fails ? 10 : 0;
}
