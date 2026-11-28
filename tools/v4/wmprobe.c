/* wmprobe: tests MOVE16.WM.COUNT Dc,(Aa),(Ab), the word-masked leftover copy of the alpha cores
 * (encoding from the core developer, 2026-11-28):
 *   %0000 1100 1101 0aaa  %0ccc 0100 0001 0bbb      here move16.wm.count d1,(a0),(a1) = $0CD0,$1411
 * Finds out which source words it leaves unwritten (the transparent value), whether that depends on
 * a register, and checks counts 0-15 at every alignment against guard bytes. Only on core 12875 or
 * later: on older cores the words act as other instructions.
 * Build: m68k-amigaos-gcc -O2 -m68060 -mhard-float -noixemul -fbbb=- -Wall -o wmprobe wmprobe.c
 * ASCII only. */
#include <proto/exec.h>
#include <exec/execbase.h>
#include <exec/memory.h>
#include <stdio.h>
#include <string.h>

volatile ULONG trapped, trapNum, resumePC, outA0, outA1;
extern void probeTrap(void);
/* wmcount(src, dst, n, d2, d3): d2/d3 preset so that a register-held key shows up */
extern void wmcount(const UBYTE *src, UBYTE *dst, ULONG n, ULONG d2v, ULONG d3v);
/* wm16(src, dst): move16.wm (a0)+,(a1)+ = $0ED8,$D419 */
extern void wm16(const UBYTE *src, UBYTE *dst);
asm("   .text\n   .even\n"
    "   .globl _probeTrap\n_probeTrap:\n   move.l (sp)+,_trapNum\n   move.l #1,_trapped\n   move.l _resumePC,2(sp)\n   rte\n"
    "   .globl _wmcount\n_wmcount:\n   movem.l d2-d7/a2-a6,-(sp)\n   lea 9f(pc),a0\n   move.l a0,_resumePC\n"
    "   move.l 4+44(sp),a0\n   move.l 8+44(sp),a1\n   move.l 12+44(sp),d1\n   move.l 16+44(sp),d2\n   move.l 20+44(sp),d3\n"
    "   .short 0x0cd0,0x1411\n   move.l a0,_outA0\n   move.l a1,_outA1\n9: movem.l (sp)+,d2-d7/a2-a6\n   rts\n"
    "   .globl _wm16\n_wm16:\n   movem.l d2-d7/a2-a6,-(sp)\n   lea 9f(pc),a0\n   move.l a0,_resumePC\n"
    "   move.l 4+44(sp),a0\n   move.l 8+44(sp),a1\n"
    "   .short 0x0ed8,0xd419\n   move.l a0,_outA0\n   move.l a1,_outA1\n9: movem.l (sp)+,d2-d7/a2-a6\n   rts\n");

static UBYTE *src, *dst;

int main(void)
{
    UWORD core = *(volatile UWORD *)0xDFF3EA;
    printf("wmprobe: core %u\n", (unsigned)core);
    if (core < 12875) { printf("needs core 12875 or later\n"); return 5; }
    UBYTE *raw = AllocVec(512, MEMF_ANY | MEMF_CLEAR);
    if (!raw) return 20;
    src = (UBYTE *)(((ULONG)raw + 63) & ~63UL); dst = src + 192;
    struct Task *me = FindTask(NULL);
    APTR oldTrap = me->tc_TrapCode;
    me->tc_TrapCode = (APTR)probeTrap;

    /* 1. which word values are skipped: 7 words (count 14), each a candidate */
    static const UWORD candidates[] = { 0xF81F, 0x0000, 0xFFFF, 0x1234, 0xF800, 0x001F, 0x07E0, 0xF81E, 0x1FF8, 0xAAAA, 0x5555 };
    const int nc = sizeof(candidates) / sizeof(candidates[0]);
    for (int key = 0; key < 2; key++) {
        ULONG d2v = key ? 0x12341234 : 0, d3v = key ? 0x12341234 : 0;
        printf("d2/d3 = %08lx:", (unsigned long)d2v);
        for (int i = 0; i < nc; i++) {
            UWORD *s = (UWORD *)(src + 32), *d = (UWORD *)(dst + 32);
            for (int k = 0; k < 8; k++) { s[k] = candidates[i]; d[k] = 0xEEEE; }
            trapped = 0;
            wmcount(src + 32, dst + 32, 14, d2v, d3v);
            if (trapped) { printf(" trap %lu\n", (unsigned long)trapNum); me->tc_TrapCode = oldTrap; return 10; }
            int written = 0;
            for (int k = 0; k < 7; k++) written += d[k] == candidates[i];
            printf(" %04x:%s", candidates[i], written == 7 ? "copied" : written == 0 ? "SKIPPED" : "partly");
        }
        printf("\n");
    }
    printf("address registers after count 14: src %+ld, dst %+ld\n", (long)(outA0 - (ULONG)(src + 32)), (long)(outA1 - (ULONG)(dst + 32)));

    /* 2. counts 0-15 at every alignment: source of non-key words with $F81F at every 3rd word */
    int exact = 0, total = 0, shown = 0;
    for (int n = 0; n < 16; n++)
        for (int so = 0; so < 16; so += 1)
            for (int dt = 0; dt < 16; dt++) {
                for (int i = 0; i < 128; i++) { src[i] = (UBYTE)(i * 7 + 1); dst[i] = 0xEE; }
                /* key words at even source offsets every 6 bytes, relative to the copy start */
                for (int w = 0; w + 1 < 16; w += 6) { src[32 + so + w] = 0xF8; src[32 + so + w + 1] = 0x1F; }
                wmcount(src + 32 + so, dst + 32 + dt, n, 0, 0);
                int ok = 1;
                for (int i = 0; i < 128 && ok; i++) {
                    int rel = i - 32 - dt;
                    UBYTE want = 0xEE;
                    if (rel >= 0 && rel < n) {
                        int w = rel & ~1; /* word position in the copy */
                        int isKey = (w % 6 == 0) && w + 1 < 16;
                        want = isKey ? 0xEE : src[32 + so + rel];
                    }
                    if (dst[i] != want) ok = 0;
                }
                total++;
                if (ok) exact++;
                else if (shown++ < 6) {
                    printf("  count %d src+%d dst+%d:", n, so, dt);
                    for (int i = 30; i < 32 + dt + n + 2; i++) printf(" %02x", dst[i]);
                    printf("\n");
                }
            }
    printf("counts 0-15, all alignments, $F81F words skipped as words of the copy: %d of %d as expected\n", exact, total);

    /* 3. move16.wm: 16 bytes, all alignments, key words at varying word positions of the copy */
    trapped = 0;
    wm16(src + 32, dst + 32);
    if (trapped) { printf("move16.wm: trap %lu\n", (unsigned long)trapNum); me->tc_TrapCode = oldTrap; return 10; }
    printf("move16.wm: address registers after one: src %+ld, dst %+ld\n", (long)(outA0 - (ULONG)(src + 32)), (long)(outA1 - (ULONG)(dst + 32)));
    exact = 0; total = 0; shown = 0;
    for (int pattern = 0; pattern < 256; pattern++) /* bit k: word k of the 8 is $F81F */
        for (int so = 0; so < 16; so++)
            for (int dt = 0; dt < 16; dt += (pattern & 15) ? 5 : 1) {
                for (int i = 0; i < 128; i++) { src[i] = (UBYTE)(i * 7 + 1); dst[i] = 0xEE; }
                for (int k = 0; k < 8; k++)
                    if (pattern & (1 << k)) { src[32 + so + 2 * k] = 0xF8; src[32 + so + 2 * k + 1] = 0x1F; }
                    else if (src[32 + so + 2 * k] == 0xF8 && src[32 + so + 2 * k + 1] == 0x1F) src[32 + so + 2 * k + 1] = 0x1E;
                wm16(src + 32 + so, dst + 32 + dt);
                int ok = 1;
                for (int i = 0; i < 128 && ok; i++) {
                    int rel = i - 32 - dt;
                    UBYTE want = 0xEE;
                    if (rel >= 0 && rel < 16)
                        want = (pattern & (1 << (rel >> 1))) ? 0xEE : src[32 + so + rel];
                    if (dst[i] != want) ok = 0;
                }
                total++;
                if (ok) exact++;
                else if (shown++ < 6) {
                    printf("  pattern %02x src+%d dst+%d:", pattern, so, dt);
                    for (int i = 30; i < 32 + dt + 18; i++) printf(" %02x", dst[i]);
                    printf("\n");
                }
            }
    printf("move16.wm: %d of %d copies as expected (every $F81F word pattern, all source alignments)\n", exact, total);
    me->tc_TrapCode = oldTrap;
    FreeVec(raw);
    return 0;
}
