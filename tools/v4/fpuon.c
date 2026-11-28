/* fpuon: enable the 68060 FPU without 68060.library (for UAE without an MMU, where the JIT works).
 * Clears PCR.DFP and tells exec there is an FPU, so it saves FPU state on task switches.
 * Only for code built with -m68060 (no FPU instructions the 060 lacks). */
#include <exec/execbase.h>
#include <proto/exec.h>
#include <stdio.h>

extern struct ExecBase *SysBase;

static ULONG pcr;
static void __attribute__((interrupt)) on(void)
{
	__asm__ volatile(
		".short 0x4e7a,0x0808\n\t" /* movec pcr,d0 */
		"bclr #1,%%d0\n\t"
		".short 0x4e7b,0x0808\n\t" /* movec d0,pcr */
		"move.l %%d0,%0\n\t"
		: "=m"(pcr) : : "d0", "cc");
}

int main(void)
{
	UWORD before = SysBase->AttnFlags;
	Supervisor((ULONG (*)())on);
	Disable();
	SysBase->AttnFlags |= AFF_68010 | AFF_68020 | AFF_68030 | AFF_68040 | AFF_68881 | AFF_68882 | AFF_FPU40 | (1 << 7);
	Enable();
	printf("PCR %08lx, AttnFlags %04x -> %04x\n", (unsigned long)pcr, before, SysBase->AttnFlags);
	return 0;
}
