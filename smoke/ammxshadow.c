/* ammxshadow: the 68080 shadow pass for RGB565 sprites, as the Vampire engineers suggested:
 * darken the background 50% where a 1-bit-per-byte mask says so.   (V4 only)
 *   ammxshadow
 * Per 4 pixels (8 bytes):
 *     move.b  (a2)+,d0            ; mask byte, one bit per destination byte
 *     pand    (a1),e6,e3          ; $FE11,$EB08   background & $F7DE (clear each field's lowest bit)
 *     lsrq    e5,e3,e3            ; $FE0D,$BB39   64-bit shift right by e5 = 1
 *     storem  e3,d0,(a1)+         ; $FE19,$B005   write the bytes whose mask bit is 1
 * Encodings from ApolloKnowledgeBase core/cpu-68080/prm/ammx/{ammx-format,pand,lsdq,storem,load}.md
 * (register numbers 0-7 D0-D7, 8-31 E0-E23). Which mask bit belongs to which byte is what this
 * checks: the PRM example has bit 7 = first byte. Prints PASS/FAIL, then a speed comparison.
 * ASCII only. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <time.h>

/* reference: pixel i is shadowed when its two mask bits are set; bit 7 of mask byte k is pixel 4k */
static void shadowC(const uint8_t *mask, uint16_t *d, int n)
{
	for (int i = 0; i < n; i++)
		if (mask[i >> 2] & (0x80 >> ((i & 3) * 2)))
			d[i] = (uint16_t)((d[i] & 0xF7DE) >> 1);
}

static const uint16_t consts[8] __attribute__((aligned(8))) = {0xF7DE, 0xF7DE, 0xF7DE, 0xF7DE, 0, 0, 0, 1};

static void shadowAmmx(const uint8_t *mask, uint16_t *d, int n)
{
	int n4 = n >> 2;
	if (n4)
	{
		register const uint16_t *a3 __asm__("a3") = consts;
		register uint16_t *a1 __asm__("a1") = d;
		register const uint8_t *a2 __asm__("a2") = mask;
		register int cnt __asm__("d1") = n4;
		__asm__ volatile(
			".short 0xFE1B,0x0E01\n\t" /* load (a3)+,e6 : $F7DE x4 */
			".short 0xFE13,0x0D01\n\t" /* load (a3),e5  : 1 */
			"1:\n\t"
			"moveb %2@+,%%d0\n\t"
			".short 0xFE11,0xEB08\n\t" /* pand (a1),e6,e3 */
			".short 0xFE0D,0xBB39\n\t" /* lsrq e5,e3,e3 */
			".short 0xFE19,0xB005\n\t" /* storem e3,d0,(a1)+ */
			"subql #1,%3\n\t"
			"bnes 1b"
			: "+a"(a3), "+a"(a1), "+a"(a2), "+d"(cnt)
			:
			: "d0", "cc", "memory");
		d = a1;
		mask = a2;
	}
	/* the tail: the next mask byte covers the remaining 1-3 pixels */
	for (int i = 0; i < (n & 3); i++)
		if (mask[0] & (0x80 >> (i * 2)))
			d[i] = (uint16_t)((d[i] & 0xF7DE) >> 1);
}

static uint32_t seed = 815;
static uint32_t rnd(void)
{
	seed = seed * 1103515245u + 12345u;
	return seed >> 8;
}

int main(void)
{
	static uint8_t mask[32];
	static uint16_t dA[80 + 16], dC[80 + 16];
	int fails = 0;

	for (int w = 1; w <= 67; w++)
		for (int off = 0; off < 4; off++)
			for (int round = 0; round < 20; round++)
			{
				/* each pixel either shadowed (both bits) or not */
				memset(mask, 0, sizeof(mask));
				for (int i = 0; i < w; i++)
					if (rnd() & 1)
						mask[i >> 2] |= (uint8_t)(0xC0 >> ((i & 3) * 2));
				for (int i = 0; i < 80 + 16; i++)
					dA[i] = dC[i] = (uint16_t)rnd();
				shadowAmmx(mask, dA + 4 + off, w);
				shadowC(mask, dC + 4 + off, w);
				if (memcmp(dA, dC, sizeof(dA)))
				{
					if (fails++ < 8)
					{
						int i = 0;
						while (dA[i] == dC[i])
							i++;
						printf("FAIL w=%d off=%d: word %d is %04x, expected %04x\n", w, off, i - 4 - off, dA[i], dC[i]);
					}
				}
			}
	printf("correctness: %s\n", fails ? "FAIL" : "PASS");

	uint8_t *m = malloc(800 * 600 / 4 + 4);
	uint16_t *d = malloc(800 * 600 * 2 + 16);
	if (!m || !d)
		return 20;
	for (int i = 0; i < 800 * 600 / 4; i++)
		m[i] = (uint8_t)rnd();
	for (int i = 0; i < 800 * 600; i++)
		d[i] = (uint16_t)rnd();
	clock_t t0 = clock();
	for (int f = 0; f < 20; f++)
		for (int y = 0; y < 600; y++)
			shadowAmmx(m + y * 200, d + y * 800, 800);
	clock_t t1 = clock();
	for (int f = 0; f < 20; f++)
		for (int y = 0; y < 600; y++)
			shadowC(m + y * 200, d + y * 800, 800);
	clock_t t2 = clock();
	double a = (double)(t1 - t0) / CLOCKS_PER_SEC, c = (double)(t2 - t1) / CLOCKS_PER_SEC;
	printf("800x600 shadow pass: AMMX %.2f ms, C %.2f ms (%.1fx)\n", a * 1000 / 20, c * 1000 / 20, a > 0 ? c / a : 0.0);
	return fails ? 10 : 0;
}
