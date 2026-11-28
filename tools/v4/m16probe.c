/* m16probe: tests the MOVE16 variants announced for the alpha cores (12876 and later) next to the
 * 68040 MOVE16 the 68080 already has:
 *   new MOVE16 (Aa)+,(Ab)+       %0000 1110 1101 1aaa  %0101 0100 0001 1bbb
 *   MOVE16.count Dc,(Aa),(Ab)    %0000 0100 1101 0aaa  %0ccc 0100 0001 0bbb   (leftover 0-15 bytes)
 *   68040 MOVE16 (Ax)+,(Ay)+     $F620|x  $8000|y<<12                          (16-byte aligned)
 * For each: whether the core runs it (an illegal instruction is caught and reported), what it writes
 * at every source/destination alignment (guard bytes around the target), how far it moves the address
 * registers, and copy speed against a move.l loop, timed with the 68080 cycle counter (CCC).
 * Build: m68k-amigaos-gcc -O2 -m68060 -mhard-float -noixemul -fbbb=- -Wall -o m16probe m16probe.c
 */
#include <proto/exec.h>
#include <exec/execbase.h>
#include <exec/memory.h>
#include <stdio.h>
#include <string.h>

extern struct ExecBase *SysBase;
volatile ULONG trapped, trapNum, resumePC, outA0, outA1;
extern void probeTrap(void);
extern void m16new(const UBYTE *src, UBYTE *dst);
extern void m16old(const UBYTE *src, UBYTE *dst);
extern void m16cnt(const UBYTE *src, UBYTE *dst, ULONG n);
extern void cpyNew(const UBYTE *src, UBYTE *dst, ULONG blocks);
extern void cpyOld(const UBYTE *src, UBYTE *dst, ULONG blocks);
extern void cpyMoveL(const UBYTE *src, UBYTE *dst, ULONG blocks);
extern ULONG ccc(void);

/* a trap sets `trapped`, records its number and resumes at resumePC (set by each test before the
 * instruction). Frame after the trap number: SR (2), PC (4) */
asm("   .text\n   .even\n"
    "   .globl _probeTrap\n_probeTrap:\n   move.l (sp)+,_trapNum\n   move.l #1,_trapped\n   move.l _resumePC,2(sp)\n   rte\n"
    "   .globl _ccc\n_ccc:\n   .short 0x4e7a,0x0809\n   rts\n"
    /* m16new(src, dst): new MOVE16 (a0)+,(a1)+ */
    "   .globl _m16new\n_m16new:\n   movem.l d2-d7/a2-a6,-(sp)\n   lea 9f(pc),a0\n   move.l a0,_resumePC\n   move.l 4+44(sp),a0\n   move.l 8+44(sp),a1\n   .short 0x0ed8,0x5419\n   move.l a0,_outA0\n   move.l a1,_outA1\n9: movem.l (sp)+,d2-d7/a2-a6\n   rts\n"
    /* m16old(src, dst): 68040 MOVE16 (a0)+,(a1)+ */
    "   .globl _m16old\n_m16old:\n   lea 9f(pc),a0\n   move.l a0,_resumePC\n   move.l 4(sp),a0\n   move.l 8(sp),a1\n"
    "   .short 0xf620,0x9000\n   move.l a0,_outA0\n   move.l a1,_outA1\n9: rts\n"
    /* m16cnt(src, dst, n): MOVE16.count d1,(a0),(a1) */
    "   .globl _m16cnt\n_m16cnt:\n   movem.l d2-d7/a2-a6,-(sp)\n   lea 9f(pc),a0\n   move.l a0,_resumePC\n   move.l 4+44(sp),a0\n   move.l 8+44(sp),a1\n   move.l 12+44(sp),d1\n   .short 0x04d0,0x1411\n   move.l a0,_outA0\n   move.l a1,_outA1\n9: movem.l (sp)+,d2-d7/a2-a6\n   rts\n"
    /* copy loops: blocks of 16 bytes */
    "   .globl _cpyNew\n_cpyNew:\n   movem.l d2-d7/a2-a6,-(sp)\n   move.l 4+44(sp),a0\n   move.l 8+44(sp),a1\n   move.l 12+44(sp),d0\n"
    "1: .short 0x0ed8,0x5419\n   subq.l #1,d0\n   bne.s 1b\n   movem.l (sp)+,d2-d7/a2-a6\n   rts\n"
    "   .globl _cpyOld\n_cpyOld:\n   move.l 4(sp),a0\n   move.l 8(sp),a1\n   move.l 12(sp),d0\n"
    "1: .short 0xf620,0x9000\n   subq.l #1,d0\n   bne.s 1b\n   rts\n"
    "   .globl _cpyMoveL\n_cpyMoveL:\n   move.l 4(sp),a0\n   move.l 8(sp),a1\n   move.l 12(sp),d0\n"
    "1: move.l (a0)+,(a1)+\n   move.l (a0)+,(a1)+\n   move.l (a0)+,(a1)+\n   move.l (a0)+,(a1)+\n   subq.l #1,d0\n   bne.s 1b\n   rts\n");

#define GUARD 0xEE
static UBYTE *src, *dst; /* 64-byte aligned work areas */

static void fillSrc(void) { for (int i = 0; i < 128; i++) src[i] = (UBYTE)(i + 1); }
static void fillDst(void) { memset(dst, GUARD, 128); }

/* the bytes the copy changed, relative to the target address, as "first..last" or a list of runs */
static void describe(char *out, int target)
{
    int n = 0; out[0] = 0;
    for (int i = 0; i < 128; i++) {
        if (dst[i] == GUARD) continue;
        int j = i; while (j + 1 < 128 && dst[j + 1] != GUARD) j++;
        n += sprintf(out + n, "%s%d..%d(src %d..)", n ? "," : "", i - target, j - target, dst[i] - 1);
        i = j;
    }
    if (!n) strcpy(out, "nothing");
}

/* one 16-byte MOVE16 at source offset so, target offset dt: 1 if it copied exactly those 16 bytes */
static int exact16(int so, int dt) { for (int i = 0; i < 128; i++) { int want = (i >= dt && i < dt + 16) ? so + (i - dt) + 1 : GUARD; if (dst[i] != (UBYTE)want) return 0; } return 1; }
static int exactN(int so, int dt, int n) { for (int i = 0; i < 128; i++) { int want = (i >= dt && i < dt + n) ? so + (i - dt) + 1 : GUARD; if (dst[i] != (UBYTE)want) return 0; } return 1; }

static int testMove16(const char *name, void (*fn)(const UBYTE *, UBYTE *))
{
    fillSrc(); fillDst(); trapped = 0;
    fn(src + 32, dst + 32);
    if (trapped) { printf("%s: not supported (trap vector %lu)\n", name, (unsigned long)(trapNum)); return 0; }
    int exact = 0, total = 0; char d[256];
    printf("%s: runs. Address registers after one: src %+ld, dst %+ld\n", name,
           (long)(outA0 - (ULONG)(src + 32)), (long)(outA1 - (ULONG)(dst + 32)));
    for (int so = 0; so < 16; so++)
        for (int dt = 0; dt < 16; dt++) {
            fillDst();
            fn(src + 32 + so, dst + 32 + dt);
            total++;
            if (exact16(32 + so, 32 + dt)) exact++;
            else if (exact + 8 > total || (so == 1 && dt <= 3) || (so == dt && so < 4)) { /* a few samples of what it does */
                describe(d, 32 + dt);
                printf("  src+%d -> dst+%d wrote %s\n", so, dt, d);
            }
        }
    printf("  exact 16-byte copies: %d of %d alignments (source and target offsets 0-15)\n", exact, total);
    if (!exact) printf("  (no copy at all: this core decodes the words as some other instruction)\n");
    return exact > 0;
}

static void testCount(void)
{
    fillSrc(); fillDst(); trapped = 0;
    m16cnt(src + 32, dst + 32, 5);
    if (trapped) { printf("move16.count: not supported (trap vector %lu)\n", (unsigned long)trapNum); return; }
    printf("move16.count: runs. Address registers after count 5: src %+ld, dst %+ld\n",
           (long)(outA0 - (ULONG)(src + 32)), (long)(outA1 - (ULONG)(dst + 32)));
    char d[256];
    for (int n = 0; n <= 20; n++) {
        int exact = 0, total = 0, shown = 0;
        for (int so = 0; so < 16; so++)
            for (int dt = 0; dt < 16; dt++) {
                fillDst();
                m16cnt(src + 32 + so, dst + 32 + dt, n);
                total++;
                if (exactN(32 + so, 32 + dt, n)) exact++;
                else if (shown++ < 2) { describe(d, 32 + dt); printf("  count %d, src+%d -> dst+%d wrote %s\n", n, so, dt, d); }
            }
        printf("  count %2d: exact at %d of %d alignments\n", n, exact, total);
    }
}

/* CCC runs at 99.2 MHz; libnix printf has no floating point: MB/s as an integer */
static ULONG mbps(ULONG bytes, ULONG cycles) { return cycles ? (ULONG)((unsigned long long)bytes * 992 / 10 / cycles) : 0; }

static void timeCopy(const char *name, void (*fn)(const UBYTE *, UBYTE *, ULONG), UBYTE *s, UBYTE *t, ULONG bytes, int reps)
{
    fn(s, t, bytes / 16); /* warm up */
    ULONG best = 0xFFFFFFFF;
    for (int r = 0; r < reps; r++) {
        Disable(); ULONG c0 = ccc(); fn(s, t, bytes / 16); ULONG c1 = ccc(); Enable();
        if (c1 - c0 < best) best = c1 - c0;
    }
    int ok = memcmp(s, t, bytes) == 0;
    printf("  %-34s %5lu MB/s%s\n", name, (unsigned long)mbps(bytes, best), ok ? "" : "  (copy WRONG)");
}

int main(void)
{
    printf("m16probe: core %u\n", (unsigned)*(volatile UWORD *)0xDFF3EA);
    struct Task *me = FindTask(NULL);
    APTR oldTrap = me->tc_TrapCode;
    UBYTE *raw = AllocVec(512, MEMF_ANY | MEMF_CLEAR);
    const ULONG big = 4u << 20;
    UBYTE *rawS = AllocVec(big + 64, MEMF_ANY), *rawT = AllocVec(big + 64, MEMF_ANY);
    if (!raw || !rawS || !rawT) { printf("no memory\n"); return 20; }
    src = (UBYTE *)(((ULONG)raw + 63) & ~63UL); dst = src + 192;
    me->tc_TrapCode = (APTR)probeTrap;

    testMove16("68040 move16 (a0)+,(a1)+", m16old);
    int haveNew = testMove16("new move16 (a0)+,(a1)+", m16new);
    testCount();
    me->tc_TrapCode = oldTrap;

    UBYTE *S = (UBYTE *)(((ULONG)rawS + 63) & ~63UL), *T = (UBYTE *)(((ULONG)rawT + 63) & ~63UL);
    for (ULONG i = 0; i < big; i++) S[i] = (UBYTE)(i * 7 + 3);
    static const ULONG sizes[] = { 1600, 16384, 65536, 262144, 1048576, 4194240 };
    for (int p = 0; p < 6; p++) {
        ULONG bytes = sizes[p];
        int reps = bytes > 300000 ? 5 : 50;
        printf("copy %lu bytes, best of %d (interrupts off while timed):\n", (unsigned long)bytes, reps);
        timeCopy("move.l x4, aligned", cpyMoveL, S, T, bytes, reps);
        timeCopy("move.l x4, src+2 dst+0", cpyMoveL, S + 2, T, bytes, reps);
        timeCopy("68040 move16, aligned", cpyOld, S, T, bytes, reps);
        timeCopy("68040 move16, src+2 dst+0", cpyOld, S + 2, T, bytes, reps);
        if (haveNew) {
            timeCopy("new move16, aligned", cpyNew, S, T, bytes, reps);
            timeCopy("new move16, src+2 dst+0", cpyNew, S + 2, T, bytes, reps);
        }
    }
    /* a cold source: each copy reads 1600 bytes from a different place in 4 MB (like sprite and screen rows) */
    printf("1600-byte copies from all over 4 MB (cold source), 2600 per run, best of 5:\n");
    for (int v = 0; v < (haveNew ? 3 : 2); v++) {
        void (*fn)(const UBYTE *, UBYTE *, ULONG) = v == 0 ? cpyMoveL : v == 1 ? cpyOld : cpyNew;
        ULONG best = 0xFFFFFFFF;
        for (int r = 0; r < 5; r++) {
            Disable(); ULONG c0 = ccc();
            for (ULONG o = 0; o + 1600 <= big - 64; o += 1600) fn(S + o, T + (o & 0xFFFF), 100);
            ULONG c1 = ccc(); Enable();
            if (c1 - c0 < best) best = c1 - c0;
        }
        printf("  %-34s %5lu MB/s\n", v == 0 ? "move.l x4" : v == 1 ? "68040 move16" : "new move16", (unsigned long)mbps((big - 64) / 1600 * 1600, best));
    }
    FreeVec(rawS); FreeVec(rawT); FreeVec(raw);
    return 0;
}
