/* fastcopytest: compat/src/fastcopy.c against a byte copy, in all three modes, for lengths 0-300 and
   4093-4099 at source and destination offsets 0-15, with guard bytes around the target. ASCII only. */
#include <stdio.h>
#include <string.h>
#include <stdint.h>
int __vcmi_copy_mode_set(int mode);
void __vcmi_copy_mode_init(void);
void __vcmi_copy_rect(void *dst, long dstPitch, const void *src, long srcPitch, size_t rowBytes, size_t rows);

static unsigned char src[8192], dst[8192];

int main(void)
{
	__vcmi_copy_mode_init(); /* SetEnv VCMI_COPY cycle: runs the MOVE16.count self-test */
	for (int i = 0; i < (int)sizeof(src); i++) src[i] = (unsigned char)(i * 7 + 3);
	static const char *names[] = { "move16", "movel", "move16+count" };
	int bad = 0;
	for (int mode = 0; mode < 3; mode++)
	{
		int got = __vcmi_copy_mode_set(mode), cases = 0, wrong = 0;
		for (int n = 0; n <= 4099; n = n == 300 ? 4093 : n + 1)
			for (int so = 0; so < 16; so++)
				for (int dt = 0; dt < 16; dt++)
				{
					memset(dst, 0xEE, n + 64);
					void *r = memcpy(dst + 32 + dt, src + 32 + so, n);
					int ok = r == dst + 32 + dt;
					for (int i = 0; i < n + 64 && ok; i++)
					{
						int inside = i >= 32 + dt && i < 32 + dt + n;
						ok = dst[i] == (inside ? src[32 + so + i - 32 - dt] : 0xEE);
					}
					cases++;
					if (!ok && wrong++ < 3)
						printf("  %s: wrong at n %d src+%d dst+%d\n", names[got], n, so, dt);
				}
		/* rectangles: widths 0-70 and 1600, heights 1-5, source pitch 1603, target pitch 1777, offsets 0-3 */
		for (int w = 0; w <= 1600; w = w == 70 ? 1600 : w + 1)
			for (int h = 1; h <= 5; h++)
				for (int o = 0; o < 4; o++)
				{
					static unsigned char big[16384];
					memset(big, 0xEE, sizeof(big));
					__vcmi_copy_rect(big + 16 + o, 1777, src + o * 3, 1603 / 2, w, h); /* source pitch 801: rows overlap in src, fine for reading */
					for (int y = 0; y < h + 1; y++)
						for (int x = 0; x < 1777 && 16 + y * 1777 + x < (int)sizeof(big); x++)
						{
							int inside = y < h && x >= o && x < o + w;
							unsigned char want = inside ? src[o * 3 + y * 801 + x - o] : 0xEE;
							if (big[16 + y * 1777 + x] != want) { if (wrong++ < 3) printf("  rect w %d h %d o %d wrong at %d,%d\n", w, h, o, x, y); y = h + 1; break; }
						}
					cases++;
				}
		printf("mode %d requested, %s used: %d copies, %d wrong\n", mode, names[got], cases, wrong);
		bad += wrong;
	}
	return bad ? 10 : 0;
}
