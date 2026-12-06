/* shrinkbench: cost of VCMI HD mode's 5:4 RGB565 shrink (1600x1280 -> 1280x1024) on the V4, C and 68080 asm.
 * Each variant runs 10 times; the results must be equal. */
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/timer.h>
#include <devices/timer.h>
#include <exec/memory.h>
#include <stdio.h>
#include <string.h>
struct Device *TimerBase; static struct timerequest treq; static ULONG eFreq;
static ULONG ticks(void) { struct EClockVal e; ReadEClock(&e); return e.ev_lo; }
#define SW 1600
#define SH 1280
#define DW 1280
#define DH 1024
static UWORD *src, *dst, *ref;
static void cpuC(void) {
    for (int y = 0; y < DH; y++) {
        const UWORD *s = src + (y + y / 4) * SW; ULONG *d = (ULONG *)(dst + y * DW);
        for (int g = DW / 4; g; g--, s += 5, d += 2) { d[0] = *(const ULONG *)s; d[1] = *(const ULONG *)(s + 2); }
    }
}
static void asmA(void) {
    for (int y = 0; y < DH; y++) {
        const UWORD *s = src + (y + y / 4) * SW; UWORD *d = dst + y * DW; long n = DW / 4 - 1;
        __asm__ volatile("1: move.l (%0)+,(%1)+\n\tmove.l (%0)+,(%1)+\n\taddq.l #2,%0\n\tdbra %2,1b\n" : "+a"(s), "+a"(d), "+d"(n) : : "cc", "memory");
    }
}
static void asmM(void) {                       /* 4 groups per turn, addresses by displacement */
    for (int y = 0; y < DH; y++) {
        const UWORD *s = src + (y + y / 4) * SW; UWORD *d = dst + y * DW; long n = DW / 16 - 1;
        __asm__ volatile("1: move.l (%0),(%1)+\n\tmove.l 4(%0),(%1)+\n\tmove.l 10(%0),(%1)+\n\tmove.l 14(%0),(%1)+\n"
                         "\tmove.l 20(%0),(%1)+\n\tmove.l 24(%0),(%1)+\n\tmove.l 30(%0),(%1)+\n\tmove.l 34(%0),(%1)+\n"
                         "\tlea 40(%0),%0\n\tdbra %2,1b\n" : "+a"(s), "+a"(d), "+d"(n) : : "cc", "memory");
    }
}
static void full(void) { memcpy(dst, src, DW * DH * 2); } /* reference: plain copy of as many bytes */
static void run(const char *name, void (*f)(void), int check) {
    f(); ULONG t = ticks(); for (int i = 0; i < 10; i++) f(); t = ticks() - t;
    ULONG us10 = (ULONG)((unsigned long long)t * 1000000ULL / eFreq / 10);
    int bad = check && memcmp(dst, ref, DW * DH * 2);
    printf("%-34s %3lu.%03lu ms%s\n", name, us10 / 1000, us10 % 1000, bad ? "  WRONG" : "");
}
int main(void) {
    if (OpenDevice((STRPTR)TIMERNAME, UNIT_ECLOCK, (struct IORequest *)&treq, 0)) return 20;
    TimerBase = treq.tr_node.io_Device; { struct EClockVal e; eFreq = ReadEClock(&e); }
    UBYTE *m1 = AllocVec(SW * SH * 2 + 64, MEMF_ANY), *m2 = AllocVec(DW * DH * 2 + 64, MEMF_ANY), *m3 = AllocVec(DW * DH * 2 + 64, MEMF_ANY);
    if (!m1 || !m2 || !m3) { printf("out of memory\n"); goto out; }
    src = (UWORD *)(((ULONG)m1 + 63) & ~63); dst = (UWORD *)(((ULONG)m2 + 63) & ~63); ref = (UWORD *)(((ULONG)m3 + 63) & ~63);
    for (int i = 0; i < SW * SH; i++) src[i] = (UWORD)(i * 2654435761UL >> 13);
    for (int y = 0; y < DH; y++) for (int x = 0; x < DW; x++) ref[y * DW + x] = src[(y + y / 4) * SW + x + x / 4];
    run("C, long words", cpuC, 1); run("asm, (a0)+ and addq", asmA, 1); run("asm, 16 pixels a turn", asmM, 1); run("memcpy of the same bytes", full, 0);
out:
    if (m1) FreeVec(m1); if (m2) FreeVec(m2); if (m3) FreeVec(m3);
    CloseDevice((struct IORequest *)&treq); return 0;
}
