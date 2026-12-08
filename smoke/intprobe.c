/* intprobe: read the interrupt and DMA enables that matter for Arne (read-only).
   INTENAR/INTREQR/DMACONR (classic), INTENA2R/INTREQ2R/DMACON2R (Arne channels 4-15 = bits 0-11, Ethernet = 13). */
#include <stdio.h>
#include <exec/types.h>
#define R16(a) (*(volatile UWORD *)(a))
int main(void)
{
	printf("INTENAR %04x INTREQR %04x DMACONR %04x\n", R16(0xDFF01C), R16(0xDFF01E), R16(0xDFF002));
	printf("INTENA2R %04x INTREQ2R %04x DMACON2R %04x\n", R16(0xDFF21C), R16(0xDFF21E), R16(0xDFF202));
	return 0;
}
