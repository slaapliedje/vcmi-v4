/* seekbench FILE [ENTRIES]: reads a Heroes III .lod index the way VCMI's archive loader does
 * through libstdc++ (each field: Seek to the position, Read a small block, Seek back), with plain
 * dos.library calls, and prints the time every 500 entries. Compares file systems / OSes. */
#include <proto/dos.h>
#include <proto/exec.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

static double now(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec + t.tv_nsec / 1e9;
}

static ULONG le32(const UBYTE *p)
{
	return p[0] | p[1] << 8 | p[2] << 16 | (ULONG)p[3] << 24;
}

int main(int argc, char **argv)
{
	if (argc < 2) {
		printf("usage: seekbench FILE [ENTRIES]\n");
		return 20;
	}
	BPTR fh = Open((CONST_STRPTR)argv[1], MODE_OLDFILE);
	if (!fh) {
		printf("cannot open %s\n", argv[1]);
		return 20;
	}
	static UBYTE buf[8192];
	Seek(fh, 8, OFFSET_BEGINNING);
	Read(fh, buf, 4);
	ULONG total = le32(buf);
	if (argc > 2 && (ULONG)atol(argv[2]) < total)
		total = atol(argv[2]);
	printf("%s: %lu entries\n", argv[1], (unsigned long)total);
	fflush(stdout);

	double t0 = now(), tl = t0;
	long seeks = 0;
	for (ULONG i = 0; i < total; i++) {
		LONG pos = 0x5c + i * 32;
		/* like std::filebuf: every field read is a tell (Seek 0 CURRENT), a Seek to the position
		 * and a buffer refill (Read of up to 8 KB) */
		for (int field = 0; field < 5; field++) {
			Seek(fh, 0, OFFSET_CURRENT);
			Seek(fh, pos + (field ? 12 + field * 4 : 0), OFFSET_BEGINNING);
			if (Read(fh, buf, sizeof buf) <= 0) {
				printf("read failed at entry %lu, IoErr %ld\n", (unsigned long)i, (long)IoErr());
				Close(fh);
				return 10;
			}
			seeks += 2;
		}
		if ((i + 1) % 500 == 0) {
			double t = now();
			printf("%5lu entries %7.2f s (last 500: %.0f ms, %.2f ms per entry)\n", (unsigned long)i + 1, t - t0,
			       (t - tl) * 1000, (t - tl) * 1000 / 500);
			fflush(stdout);
			tl = t;
		}
	}
	printf("done: %lu entries, %ld seeks, %.2f s\n", (unsigned long)total, seeks, now() - t0);
	Close(fh);
	return 0;
}
