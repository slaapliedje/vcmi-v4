/* move16bench: is MOVE16 faster than the move.l loop in port/compat/src/fastcopy.c on the V4?
 *   move16bench
 * Copies an 800x600 RGB565 frame (600 rows of 1600 bytes) and the same area as 128-byte rows
 * (32-pixel map tiles), source and destination 16-byte aligned, 50 frames each, with the
 * library memcpy (libvcmicompat's) and with a MOVE16 loop. Prints MB/s. ASCII only. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <time.h>

/* n bytes, n a multiple of 64, both pointers 16-byte aligned */
static void copy16(void *dst, const void *src, size_t n)
{
	size_t blocks = n >> 6;
	__asm__ volatile(
		"1:\n\t"
		"move16 %0@+,%1@+\n\t"
		"move16 %0@+,%1@+\n\t"
		"move16 %0@+,%1@+\n\t"
		"move16 %0@+,%1@+\n\t"
		"subql #1,%2\n\t"
		"bnes 1b"
		: "+a"(src), "+a"(dst), "+d"(blocks)
		:
		: "cc", "memory");
}

static double run(int rowBytes, int useMove16, uint8_t *dst, const uint8_t *src)
{
	const int total = 800 * 600 * 2, rows = total / rowBytes;
	clock_t t0 = clock();
	for (int f = 0; f < 50; f++)
		for (int r = 0; r < rows; r++)
		{
			if (useMove16)
				copy16(dst + r * rowBytes, src + r * rowBytes, rowBytes);
			else
				memcpy(dst + r * rowBytes, src + r * rowBytes, rowBytes);
		}
	double s = (double)(clock() - t0) / CLOCKS_PER_SEC;
	return s > 0 ? 50.0 * total / s / 1e6 : 0.0;
}

int main(void)
{
	uint8_t *a = malloc(800 * 600 * 2 + 32), *b = malloc(800 * 600 * 2 + 32);
	if (!a || !b)
		return 20;
	uint8_t *src = (uint8_t *)(((uintptr_t)a + 15) & ~(uintptr_t)15);
	uint8_t *dst = (uint8_t *)(((uintptr_t)b + 15) & ~(uintptr_t)15);
	for (int i = 0; i < 800 * 600 * 2; i++)
		src[i] = (uint8_t)(i * 13);

	copy16(dst, src, 800 * 600 * 2);
	printf("move16 copy %s\n", memcmp(dst, src, 800 * 600 * 2) ? "WRONG" : "correct");
	printf("1600-byte rows: memcpy %.0f MB/s, move16 %.0f MB/s\n", run(1600, 0, dst, src), run(1600, 1, dst, src));
	printf(" 128-byte rows: memcpy %.0f MB/s, move16 %.0f MB/s\n", run(128, 0, dst, src), run(128, 1, dst, src));
	return 0;
}
