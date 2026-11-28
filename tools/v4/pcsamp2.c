/* pcsamp2: pcsamp that also records the running task (SysBase->ThisTask) with each PC: "PCS2",
 * samples are (PC, task) pairs. From pcsamp: a PC-sampling profiler for AmigaOS 3.x on the Vampire V4 (68080) or any 68010+.
 *
 *   pcsamp [RATE=hz] [MAX=samples] OUT program [arguments...]
 *
 * Loads the program (LoadSeg), runs it in this process (RunCommand) with the arguments, and while
 * it runs samples the interrupted program counter at RATE Hz (default 10000): a CIA-B timer raises
 * level-6 interrupts, and the level-6 autovector (VBR + $78) is patched with a few instructions that
 * store the stacked PC and then jump to the original handler, which sees the frame unchanged.
 * Afterwards OUT gets: "PCS1", rate, sample count, segment count, each segment's (start, size),
 * then the samples (32-bit PCs, big-endian), in time order. pcsamp.py maps them to symbols.
 *
 * Run it from the program's directory: the program runs as this process, so its current
 * directory, PROGDIR: (this tool's directory) and Input/Output are ours.
 * Not sampled: code running with interrupts disabled (Disable(), level 6+ handlers).
 * Build: m68k-amigaos-gcc -O2 -m68060 -mhard-float -noixemul -Wall -Wno-format -o pcsamp pcsamp.c
 */
#include <exec/execbase.h>
#include <exec/interrupts.h>
#include <exec/memory.h>
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <hardware/cia.h>
#include <resources/cia.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/cia.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern struct ExecBase *SysBase;

volatile ULONG *pcsPtr, *pcsEnd;        /* read/written by the level-6 handler */
ULONG pcsOld;                           /* the original level-6 vector */
void pcsHandler(void);
ULONG getVBR(void);

__asm__(
    "   .text\n"
    "   .even\n"
    "   .globl _pcsHandler\n"
    "_pcsHandler:\n"
    "   move.l a0,-(sp)\n"
    "   move.l _pcsPtr,a0\n"
    "   cmp.l _pcsEnd,a0\n"
    "   bcc.s 1f\n"
    "   move.l (6,sp),(a0)+\n"          /* frame: a0 (4), SR (2), PC (4) */
    "   move.l a1,-(sp)\n"
    "   move.l 4.w,a1\n"
    "   move.l 276(a1),(a0)+\n"         /* SysBase->ThisTask */
    "   move.l (sp)+,a1\n"
    "   move.l a0,_pcsPtr\n"
    "1: move.l (sp)+,a0\n"
    "   move.l _pcsOld,-(sp)\n"
    "   rts\n"                          /* into the original handler, frame untouched */
    "   .globl _getVBR\n"
    "_getVBR:\n"
    "   movec vbr,d0\n"
    "   rte\n");

static void ciaServer(void) {}          /* the ICR bit has to be owned; the sampling is in the vector */

#define CIAB ((volatile struct CIA *)0xBFD000)

int main(int argc, char **argv)
{
    ULONG rate = 10000, maxSamples = 4u << 20;
    int a = 1;
    for (; a < argc; a++) {
        if (!strncmp(argv[a], "RATE=", 5)) rate = strtoul(argv[a] + 5, NULL, 0);
        else if (!strncmp(argv[a], "MAX=", 4)) maxSamples = strtoul(argv[a] + 4, NULL, 0);
        else break;
    }
    if (argc - a < 2 || rate < 100 || rate > 50000) {
        printf("usage: pcsamp [RATE=hz] [MAX=samples] OUT program [arguments...]\n");
        return 20;
    }
    const char *outName = argv[a], *prog = argv[a + 1];
    if (!(SysBase->AttnFlags & AFF_68010)) { printf("pcsamp: needs a 68010 or later (VBR)\n"); return 20; }

    /* the program's arguments as one line, as the shell would pass them */
    static char args[1024];
    args[0] = 0;
    for (int i = a + 2; i < argc; i++) {
        if (strlen(args) + strlen(argv[i]) + 4 >= sizeof(args)) break;
        if (args[0]) strcat(args, " ");
        strcat(args, argv[i]);
    }
    strcat(args, "\n");

    BPTR seg = LoadSeg((STRPTR)prog);
    if (!seg) { printf("pcsamp: cannot load %s\n", prog); return 20; }
    ULONG segs[64][2];
    int nSegs = 0;
    for (BPTR s = seg; s && nSegs < 64; s = *(BPTR *)BADDR(s)) {
        ULONG *p = (ULONG *)BADDR(s);
        segs[nSegs][0] = (ULONG)(p + 1);        /* the hunk's first byte */
        segs[nSegs][1] = p[-1] - 8;             /* allocation size minus the size and next longwords */
        nSegs++;
    }

    ULONG *buf = (ULONG *)AllocVec(maxSamples * 8, MEMF_ANY);
    if (!buf) { printf("pcsamp: no memory for %lu samples\n", (unsigned long)maxSamples); UnLoadSeg(seg); return 20; }

    struct Library *ciab = (struct Library *)OpenResource((STRPTR)CIABNAME);
    struct Interrupt irq;
    memset(&irq, 0, sizeof(irq));
    irq.is_Node.ln_Type = NT_INTERRUPT;
    irq.is_Node.ln_Name = (char *)"pcsamp";
    irq.is_Code = (void (*)())ciaServer;
    int timer = -1;
    if (ciab) {
        if (!AddICRVector(ciab, CIAICRB_TA, &irq)) timer = 0;
        else if (!AddICRVector(ciab, CIAICRB_TB, &irq)) timer = 1;
    }
    if (timer < 0) { printf("pcsamp: no free CIA-B timer\n"); FreeVec(buf); UnLoadSeg(seg); return 20; }

    ULONG eclock = SysBase->ex_EClockFrequency ? SysBase->ex_EClockFrequency : 709379;
    ULONG ticks = (eclock + rate / 2) / rate;
    if (ticks < 2) ticks = 2;
    if (ticks > 65535) ticks = 65535;
    double realRate = (double)eclock / ticks;

    ULONG vbr = Supervisor((ULONG (*)())getVBR);
    volatile ULONG *vec = (volatile ULONG *)(vbr + 0x78);

    pcsPtr = buf; pcsEnd = buf + 2 * maxSamples;
    Disable();
    pcsOld = *vec;
    *vec = (ULONG)pcsHandler;
    CacheClearU();
    if (timer == 0) {
        CIAB->ciacra = 0;                           /* stop, continuous mode */
        CIAB->ciatalo = ticks & 0xFF;
        CIAB->ciatahi = ticks >> 8;
        CIAB->ciacra = CIACRAF_LOAD | CIACRAF_START;
    } else {
        CIAB->ciacrb = 0;
        CIAB->ciatblo = ticks & 0xFF;
        CIAB->ciatbhi = ticks >> 8;
        CIAB->ciacrb = CIACRBF_LOAD | CIACRBF_START;
    }
    Enable();

    LONG rc = RunCommand(seg, 65536, (STRPTR)args, strlen(args));

    Disable();
    if (timer == 0) CIAB->ciacra = 0; else CIAB->ciacrb = 0;
    BOOL restored = FALSE;
    if (*vec == (ULONG)pcsHandler) { *vec = pcsOld; restored = TRUE; }
    CacheClearU();
    Enable();
    RemICRVector(ciab, timer == 0 ? CIAICRB_TA : CIAICRB_TB, &irq);

    ULONG n = (ULONG)(pcsPtr - buf) / 2;
    BPTR f = Open((STRPTR)outName, MODE_NEWFILE);
    if (f) {
        ULONG hdr[4] = { 0x50435332, (ULONG)(realRate + 0.5), n, (ULONG)nSegs };   /* "PCS2" */
        Write(f, hdr, sizeof(hdr));
        Write(f, segs, nSegs * 8);
        Write(f, buf, n * 8);
        Close(f);
    }
    /* libnix's printf has no floating point: integers only */
    printf("pcsamp: %s returned %ld; %lu samples at %lu Hz (CIA-B timer %s, E clock %lu), %ld segments, %s\n",
           prog, (long)rc, (unsigned long)n, (unsigned long)(realRate + 0.5), timer ? "B" : "A", (unsigned long)eclock,
           (long)nSegs, f ? outName : "(could not write)");
    for (int i = 0; i < nSegs; i++) printf("  segment %ld: %08lx size %lu\n", (long)i, segs[i][0], segs[i][1]);
    if (!restored) printf("pcsamp: the level-6 vector was changed by someone else meanwhile; left as it is\n");
    if (n == maxSamples) printf("pcsamp: buffer full, later samples dropped (MAX=)\n");

    FreeVec(buf);
    UnLoadSeg(seg);
    return 0;
}
