/* fastcopy.c: memcpy for the 68080, replacing newlib's (libvcmicompat precedes libc on the link
 * line, and newlib's memcpy.o defines nothing else).
 *
 * Measured on the V4 (614400 bytes, fast RAM): newlib/libnix memcpy 214 MB/s, a move.l loop
 * unrolled 16 times 337 MB/s. The ApolloKnowledgeBase (core/best-practices/align-copy-destination.md)
 * says a misaligned destination costs 1.7-1.8x and a misaligned source almost nothing, and that
 * copies under 1 KB should not spend code on alignment. So: short copies go straight to a simple
 * loop; long ones align the destination to 8 bytes and then copy 64 bytes per iteration;
 * mutually 16-aligned ones of 64 bytes or more use MOVE16.
 * The 68020+ reads and writes longs at any even or odd address, so the source needs no alignment.
 * ASCII only. */
#include <stddef.h>
#include <stdint.h>

typedef uint32_t __attribute__((may_alias)) u32a;

/* gcc would otherwise turn the byte loops below back into a call to memcpy */
__attribute__((optimize("no-tree-loop-distribute-patterns")))
void *memcpy(void *restrict dst, const void *restrict src, size_t n)
{
	unsigned char *d = dst;
	const unsigned char *s = src;

	/* Same alignment modulo 16 (canvas and screen rows usually are): MOVE16. Measured on the V4 with
	   128-byte rows (32-pixel RGB565 tiles): 185 MB/s against 86 with the loops below; equal on long rows. */
	if (n >= 64 && (((uintptr_t)d ^ (uintptr_t)s) & 15) == 0)
	{
		while ((uintptr_t)d & 15)
		{
			*d++ = *s++;
			n--;
		}
		size_t blocks = n >> 6;
		if (blocks)
		{
			__asm__ volatile(
				"1:\n\t"
				"move16 %0@+,%1@+\n\t"
				"move16 %0@+,%1@+\n\t"
				"move16 %0@+,%1@+\n\t"
				"move16 %0@+,%1@+\n\t"
				"subql #1,%2\n\t"
				"bnes 1b"
				: "+a"(s), "+a"(d), "+d"(blocks)
				:
				: "cc", "memory");
		}
		n &= 63;
	}
	else if (n >= 256)
	{
		while ((uintptr_t)d & 7)
		{
			*d++ = *s++;
			n--;
		}
		u32a *dl = (u32a *)d;
		const u32a *sl = (const u32a *)s;
		size_t blocks = n >> 6;
		if (blocks)
		{
			/* post-increment pairs: the 080 fuses each pair into one 64-bit move */
			__asm__ volatile(
				"1:\n\t"
				".rept 16\n\t"
				"movel %0@+,%1@+\n\t"
				".endr\n\t"
				"subql #1,%2\n\t"
				"bnes 1b"
				: "+a"(sl), "+a"(dl), "+d"(blocks)
				:
				: "cc", "memory");
		}
		d = (unsigned char *)dl;
		s = (const unsigned char *)sl;
		n &= 63;
	}

	u32a *dl = (u32a *)d;
	const u32a *sl = (const u32a *)s;
	for (size_t longs = n >> 2; longs; longs--)
		*dl++ = *sl++;
	d = (unsigned char *)dl;
	s = (const unsigned char *)sl;
	for (n &= 3; n; n--)
		*d++ = *s++;
	return dst;
}
