/* tone [channel] [seconds]: 440 Hz sine, 16-bit stereo, 44.1 kHz, on an Arne channel (default 15),
   volume $C0C0. Checks DMACON2R first; refuses a busy channel and channel 7 (AHI). */
#include <proto/exec.h>
#include <proto/dos.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#define R16(a) (*(volatile unsigned short *)(a))
#define R32(a) (*(volatile unsigned long *)(a))
int main(int argc, char **argv)
{
	int ch = argc > 1 ? atoi(argv[1]) : 15, secs = argc > 2 ? atoi(argv[2]) : 3;
	if (ch < 4 || ch > 15 || ch == 7) { printf("channel 4-15, not 7\n"); return 10; }
	unsigned short busy = R16(0xDFF202);
	printf("DMACON2R %04x\n", busy);
	if (busy & (1 << (ch - 4))) { printf("channel %d busy\n", ch); return 10; }
	const int frames = 44100 / 10 * 10; /* 1 s, 100 whole cycles of 441 frames... 440 Hz approx */
	void *mem = AllocVec(frames * 4 + 16, MEMF_ANY | MEMF_CLEAR);
	short *d = (short *)(((unsigned long)mem + 15) & ~15UL);
	for (int i = 0; i < frames; i++) { short v = (short)(12000 * sin(2 * 3.14159265 * 441.0 * i / 44100.0)); d[2*i] = v; d[2*i+1] = v; }
	unsigned long base = 0xDFF400 + ch * 0x10;
	R32(base) = (unsigned long)d; R32(base + 4) = frames / 2; R16(base + 8) = 0xC0C0;
	R16(base + 0xA) = 5; R16(base + 0xC) = 80;
	R16(0xDFF296) = 0x8000 | (1 << (ch - 4));
	printf("playing on %d: DMACON2R %04x\n", ch, R16(0xDFF202));
	Delay(50 * secs);
	R16(0xDFF296) = 1 << (ch - 4); R16(base + 8) = 0;
	Delay(5);
	FreeVec(mem);
	printf("done\n");
	return 0;
}
