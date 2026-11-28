/* fastcopy.c: memcpy for the 68080, replacing newlib's (libvcmicompat precedes libc on the link
 * line, and newlib's memcpy.o defines nothing else), and a rectangle copy for VCMI's plain blits.
 *
 * Written as the core developer (Gunnar, 2026-11-28) says: MOVE16 has no alignment requirement, so
 * no alignment preparation of either pointer; one MOVE16 per 16 bytes in the loop form of
 * ApolloKnowledgeBase core/best-practices/close-loops-with-dbra.md (bra.s to a dbra.l); the 0-15
 * bytes left with one MOVE16.count where the core has it (alpha core 12875 and later), else with
 * move.l and move.b. Measured with port/tools/v4/m16probe: MOVE16 copies exactly at every source
 * and destination alignment on cores 12846 and 12875.
 *
 * Default: MOVE16.count for the rest where a self-test at startup shows that the core has it, else
 * MOVE16 with a move.l and move.b rest. The DOS variable VCMI_COPY overrides it for comparisons:
 * "move16" (no MOVE16.count), "movel" (move.l only, 64 bytes per iteration), "cycle" (the program
 * switches between all three, __vcmi_copy_mode_set). The 080 encodings are written as words (gcc's assembler does not know them):
 *   dbra.l Dn,label       $51C8|n, then the displacement with bit 0 set (PRM dbcc-l.md)
 *   move16.count Dc,(Aa),(Ab)  $04D0|a, c<<12|$0410|b (Apollo team; acts as CMP2 on core 12846)
 * ASCII only. */
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <proto/dos.h>

enum { COPY_MOVE16 = 0, COPY_MOVEL = 1, COPY_NEW = 2 };
static int copyMode = COPY_MOVE16;
static int newAvailable = -1; /* MOVE16.count self-test: -1 not run */
static int cycle = 0;
static int wmAvailable = 0; /* MOVE16.WM for sprites (__vcmi_copy_rect_keyed) */

/* "1:" .. "2:" around the body; DBRA_L(reg) closes the loop at 2: back to 1: */
#define DBRA_L_D0 ".short 0x51c8\n\t.short (1b - .) + 1\n\t"

/* MOVE16 per 16 bytes, then MOVE16.count (withCount) or move.l / move.b for the rest */
static inline __attribute__((always_inline)) void copyMove16(unsigned char *d, const unsigned char *s, size_t n, int withCount)
{
	register const unsigned char *a0 __asm__("a0") = s;
	register unsigned char *a1 __asm__("a1") = d;
	register size_t d0 __asm__("d0") = n >> 4;
	register size_t d1 __asm__("d1") = n & 15;
	if (withCount)
		__asm__ volatile(
			"bra.s 2f\n"
			"1:\n\t"
			"move16 (%0)+,(%1)+\n"
			"2:\n\t"
			DBRA_L_D0
			".short 0x04d0,0x1411" /* move16.count d1,(a0),(a1) */
			: "+a"(a0), "+a"(a1), "+d"(d0)
			: "d"(d1)
			: "cc", "memory");
	else
		__asm__ volatile(
			"bra.s 2f\n"
			"1:\n\t"
			"move16 (%0)+,(%1)+\n"
			"2:\n\t"
			DBRA_L_D0
			"move.l %3,%2\n\t"
			"lsr.l #2,%2\n\t"
			"bra.s 4f\n"
			"3:\n\t"
			"move.l (%0)+,(%1)+\n"
			"4:\n\t"
			"dbra %2,3b\n\t"
			"and.w #3,%3\n\t"
			"bra.s 6f\n"
			"5:\n\t"
			"move.b (%0)+,(%1)+\n"
			"6:\n\t"
			"dbra %3,5b"
			: "+a"(a0), "+a"(a1), "+d"(d0), "+d"(d1)
			:
			: "cc", "memory");
}

/* 64 bytes per iteration with move.l (the 080 fuses the pairs into 64-bit moves), then the rest */
static inline __attribute__((always_inline)) void copyMoveL(unsigned char *d, const unsigned char *s, size_t n)
{
	register const unsigned char *a0 __asm__("a0") = s;
	register unsigned char *a1 __asm__("a1") = d;
	register size_t d0 __asm__("d0") = n >> 6;
	register size_t d1 __asm__("d1") = n & 63;
	__asm__ volatile(
		"bra.s 2f\n"
		"1:\n\t"
		".rept 16\n\t"
		"move.l (%0)+,(%1)+\n\t"
		".endr\n"
		"2:\n\t"
		DBRA_L_D0
		"move.l %3,%2\n\t"
		"lsr.l #2,%2\n\t"
		"bra.s 4f\n"
		"3:\n\t"
		"move.l (%0)+,(%1)+\n"
		"4:\n\t"
		"dbra %2,3b\n\t"
		"and.w #3,%3\n\t"
		"bra.s 6f\n"
		"5:\n\t"
		"move.b (%0)+,(%1)+\n"
		"6:\n\t"
		"dbra %3,5b"
		: "+a"(a0), "+a"(a1), "+d"(d0), "+d"(d1)
		:
		: "cc", "memory");
}

void *memcpy(void *restrict dst, const void *restrict src, size_t n)
{
	if (copyMode == COPY_NEW)
		copyMove16(dst, src, n, 1);
	else if (copyMode == COPY_MOVEL)
		copyMoveL(dst, src, n);
	else
		copyMove16(dst, src, n, 0);
	return dst;
}

/* rows of rowBytes bytes, each pointer advancing by its pitch per row; no overlap. With MOVE16.count:
   one routine for the rectangle, rows (Y, dbra.l) around 16-byte blocks (X, dbra.l), the core
   developer's form; MOVE16.count leaves the pointers where the blocks ended, so the step to the
   next row is pitch - blocks * 16 */
void __vcmi_copy_rect(void *dst, long dstPitch, const void *src, long srcPitch, size_t rowBytes, size_t rows)
{
	if (!rows || !rowBytes)
		return;
	if (copyMode == COPY_NEW)
	{
		register const unsigned char *a0 __asm__("a0") = src;
		register unsigned char *a1 __asm__("a1") = dst;
		register size_t d1 __asm__("d1") = rowBytes & 15;
		register size_t d2 __asm__("d2") = rowBytes >> 4;
		register long d3 __asm__("d3") = srcPitch - (long)(rowBytes & ~(size_t)15);
		register long d4 __asm__("d4") = dstPitch - (long)(rowBytes & ~(size_t)15);
		register size_t d5 __asm__("d5") = rows;
		__asm__ volatile(
			"bra.s 4f\n"
			"3:\n\t"
			"move.l %3,%%d0\n\t"
			"bra.s 2f\n"
			"1:\n\t"
			"move16 (%0)+,(%1)+\n"
			"2:\n\t"
			DBRA_L_D0
			".short 0x04d0,0x1411\n\t" /* move16.count d1,(a0),(a1) */
			"add.l %4,%0\n\t"
			"add.l %5,%1\n"
			"4:\n\t"
			".short 0x51cd\n\t" /* dbra.l d5,3b */
			".short (3b - .) + 1"
			: "+a"(a0), "+a"(a1), "+d"(d5)
			: "d"(d2), "d"(d3), "d"(d4), "d"(d1)
			: "d0", "cc", "memory");
		return;
	}
	unsigned char *d = dst;
	const unsigned char *s = src;
	if (rowBytes == (size_t)dstPitch && dstPitch == srcPitch)
	{
		memcpy(d, s, rowBytes * rows); /* contiguous rows: one copy */
		return;
	}
	for (; rows; rows--, d += dstPitch, s += srcPitch)
		memcpy(d, s, rowBytes);
}

/* Keyed rectangle (sprites): like __vcmi_copy_rect, but words equal to $F81F are not written:
   move16.wm (Aa)+,(Ab)+ = $0ED8|a,$D418|b and move16.wm.count Dc,(Aa),(Ab) = $0CD0|a,c<<12|$0410|b
   (core developer, 2026-11-28; port/tools/v4/wmprobe: exact at every alignment on core 12875).
   Returns 0 when the core lacks them: the caller then draws the sprite its own way */
int __vcmi_copy_rect_keyed(void *dst, long dstPitch, const void *src, long srcPitch, size_t rowBytes, size_t rows)
{
	if (!wmAvailable)
		return 0;
	if (!rows || !rowBytes)
		return 1;
	register const unsigned char *a0 __asm__("a0") = src;
	register unsigned char *a1 __asm__("a1") = dst;
	register size_t d1 __asm__("d1") = rowBytes & 15;
	register size_t d2 __asm__("d2") = rowBytes >> 4;
	register long d3 __asm__("d3") = srcPitch - (long)(rowBytes & ~(size_t)15);
	register long d4 __asm__("d4") = dstPitch - (long)(rowBytes & ~(size_t)15);
	register size_t d5 __asm__("d5") = rows;
	__asm__ volatile(
		"bra.s 4f\n"
		"3:\n\t"
		"move.l %3,%%d0\n\t"
		"bra.s 2f\n"
		"1:\n\t"
		".short 0x0ed8,0xd419\n" /* move16.wm (a0)+,(a1)+ */
		"2:\n\t"
		DBRA_L_D0
		".short 0x0cd0,0x1411\n\t" /* move16.wm.count d1,(a0),(a1) */
		"add.l %4,%0\n\t"
		"add.l %5,%1\n"
		"4:\n\t"
		".short 0x51cd\n\t" /* dbra.l d5,3b */
		".short (3b - .) + 1"
		: "+a"(a0), "+a"(a1), "+d"(d5)
		: "d"(d2), "d"(d3), "d"(d4), "d"(d1)
		: "d0", "cc", "memory");
	return 1;
}

static int selfTestWm(void)
{
	if (*(volatile uint16_t *)0xDFF3EA < 12875)
		return 0;
	/* 21 words, every 3rd one the key; target offset 3 bytes, all checked */
	uint16_t s16[24];
	unsigned char t[64];
	for (int i = 0; i < 24; i++) s16[i] = (i % 3 == 0) ? 0xF81F : (uint16_t)(0x1000 + i);
	memset(t, 0xEE, sizeof(t));
	wmAvailable = 1;
	__vcmi_copy_rect_keyed(t + 3, 64, s16, 48, 42, 1);
	wmAvailable = 0;
	const unsigned char *sb = (const unsigned char *)s16;
	int ok = t[2] == 0xEE && t[45] == 0xEE;
	for (int i = 0; i < 42 && ok; i++)
		ok = t[3 + i] == (((i >> 1) % 3 == 0) ? 0xEE : sb[i]);
	return ok;
}

/* MOVE16.count, checked on the core only after its number: on older cores the words act as other
   instructions */
static int selfTestCount(void)
{
	if (*(volatile uint16_t *)0xDFF3EA < 12875)
		return 0;
	unsigned char a[64], b[64];
	for (int i = 0; i < 64; i++) { a[i] = (unsigned char)(i * 5 + 1); b[i] = 0; }
	copyMove16(b + 3, a + 1, 37, 1);
	int ok = b[2] == 0 && b[40] == 0;
	for (int i = 0; i < 37; i++)
		ok &= b[3 + i] == a[1 + i];
	return ok;
}

static int wmTested = 0; /* the self-test result, kept while comparisons switch wmAvailable */

/* modes 0-2 as above; 3 = MOVE16.count copies with sprites drawn without MOVE16.WM */
int __vcmi_copy_mode_set(int mode)
{
	wmAvailable = wmTested && mode == COPY_NEW;
	if (mode == 3)
		mode = COPY_NEW;
	if (mode == COPY_NEW && newAvailable != 1)
		mode = COPY_MOVE16;
	copyMode = mode;
	return copyMode == COPY_NEW && !wmAvailable && wmTested ? 3 : copyMode;
}

int __vcmi_copy_cycle(void)
{
	return cycle;
}

/* called by the program once dos.library is open (VCMI: start of main) */
void __vcmi_copy_mode_init(void)
{
	char value[16];
	newAvailable = selfTestCount();
	wmAvailable = wmTested = newAvailable && selfTestWm();
	if (GetVar((STRPTR)"VCMI_NOWM", (STRPTR)value, sizeof(value), 0) >= 0)
		wmAvailable = 0; /* comparisons: sprites with AMMX instead */
	if (newAvailable)
		copyMode = COPY_NEW; /* in a battle 3-5 % faster per frame than MOVE16 or move.l alone (core 12875) */
	if (GetVar((STRPTR)"VCMI_COPY", (STRPTR)value, sizeof(value), 0) <= 0)
		return;
	if (!strcmp(value, "move16"))
		copyMode = COPY_MOVE16;
	if (!strcmp(value, "movel"))
		copyMode = COPY_MOVEL;
	else if (!strcmp(value, "cycle"))
	{
		copyMode = COPY_MOVE16;
		wmAvailable = 0;
		cycle = 1;
	}
	else if (!strcmp(value, "wmcycle"))
		cycle = 2; /* sprites with and without MOVE16.WM, alternating */
}
