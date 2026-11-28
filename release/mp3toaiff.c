/* mp3toaiff: converts the Heroes III music (MP3) to 16-bit PCM AIFF on the Amiga, for VCMI on the
 * Apollo V4, which plays AIFF on Arne without decoding.
 *
 *   mp3toaiff FROM TO        FROM, TO: drawers; every NAME.mp3 in FROM becomes TO/NAME.aiff
 *
 * Tracks whose AIFF already exists are skipped, so an interrupted run can be started again. Each
 * file is written as NAME.part and renamed when complete. The format is that of port/release/
 * prepare-data.py (ffmpeg): FORM, COMM (18 bytes), SSND; sample rate and channels of the MP3.
 * Decoder: minimp3 (CC0, https://github.com/lieff/minimp3), as bundled with SDL_mixer.
 * ASCII only.
 */
#define MINIMP3_IMPLEMENTATION
#define MINIMP3_NO_SIMD
#include "minimp3.h"

#include <dirent.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#ifdef __amigaos__
#include <proto/dos.h>
#endif

static void be32(unsigned char *p, uint32_t v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }
static void be16(unsigned char *p, unsigned v) { p[0] = v >> 8; p[1] = v; }

/* 80-bit IEEE extended, as AIFF stores the sample rate */
static void extended(unsigned char *p, uint32_t rate)
{
	int exponent = 16383 + 31;
	uint32_t mantissa = rate;
	memset(p, 0, 10);
	if (!rate)
		return;
	while (!(mantissa & 0x80000000u)) { mantissa <<= 1; exponent--; }
	be16(p, exponent);
	be32(p + 2, mantissa);
}

static void header(unsigned char *h, int channels, uint32_t rate, uint32_t frames)
{
	const uint32_t data = frames * channels * 2;
	memcpy(h, "FORM", 4); be32(h + 4, 4 + 26 + 16 + data); memcpy(h + 8, "AIFF", 4);
	memcpy(h + 12, "COMM", 4); be32(h + 16, 18); be16(h + 20, channels); be32(h + 22, frames); be16(h + 26, 16);
	extended(h + 28, rate);
	memcpy(h + 38, "SSND", 4); be32(h + 42, 8 + data); be32(h + 46, 0); be32(h + 50, 0);
}

/* 0 on success */
static int convert(const char *from, const char *to)
{
	FILE *in = fopen(from, "rb");
	if (!in) { printf("  cannot open %s\n", from); return 1; }
	fseek(in, 0, SEEK_END);
	long size = ftell(in);
	fseek(in, 0, SEEK_SET);
	unsigned char *mp3 = malloc(size > 0 ? size : 1);
	if (!mp3 || fread(mp3, 1, size, in) != (size_t)size) { fclose(in); free(mp3); printf("  cannot read %s\n", from); return 1; }
	fclose(in);

	char part[1100];
	snprintf(part, sizeof(part), "%s.part", to);
	FILE *out = fopen(part, "wb");
	if (!out) { free(mp3); printf("  cannot write %s\n", part); return 1; }
	static unsigned char h[54];
	memset(h, 0, sizeof(h));
	fwrite(h, 1, sizeof(h), out); /* filled in at the end */
	setvbuf(out, NULL, _IOFBF, 256 * 1024);

	static mp3dec_t dec;
	static mp3d_sample_t pcm[MINIMP3_MAX_SAMPLES_PER_FRAME];
	mp3dec_init(&dec);
	int channels = 0;
	uint32_t rate = 0, frames = 0;
	long at = 0;
	int failed = 0;
	while (at < size)
	{
		mp3dec_frame_info_t info;
		int samples = mp3dec_decode_frame(&dec, mp3 + at, size - at, pcm, &info);
		if (!info.frame_bytes)
			break;
		at += info.frame_bytes;
		if (!samples)
			continue; /* ID3 tag or a frame that only fills the bit reservoir */
		if (!channels) { channels = info.channels; rate = info.hz; }
		if (info.channels != channels) { printf("  channel count changes inside %s\n", from); failed = 1; break; }
		/* minimp3 gives native 16-bit samples: big-endian here, as AIFF wants them */
		if (fwrite(pcm, 2 * channels, samples, out) != (size_t)samples) { printf("  disk full?\n"); failed = 1; break; }
		frames += samples;
	}
	free(mp3);
	if (!failed && !frames) { printf("  no audio in %s\n", from); failed = 1; }
	if (!failed)
	{
		header(h, channels, rate, frames);
		fseek(out, 0, SEEK_SET);
		failed = fwrite(h, 1, sizeof(h), out) != sizeof(h);
	}
	if (fclose(out) || failed) { remove(part); return 1; }
	remove(to);
#ifdef __amigaos__
	/* newlib's rename() is link() + unlink(), and AmigaDOS has no link() */
	if (!Rename((CONST_STRPTR)part, (CONST_STRPTR)to)) {
#else
	if (rename(part, to)) {
#endif
		printf("  cannot rename %s\n", part); return 1; }
	return 0;
}

int main(int argc, char **argv)
{
	if (argc != 3) { printf("usage: mp3toaiff FROM TO\n"); return 20; }
	if (strlen(argv[1]) > 800 || strlen(argv[2]) > 800) { printf("mp3toaiff: path too long\n"); return 20; }
	DIR *dir = opendir(argv[1]);
	if (!dir) { printf("mp3toaiff: no drawer %s\n", argv[1]); return 20; }
	static char names[256][108];
	int count = 0;
	for (struct dirent *e; (e = readdir(dir)) && count < 256;)
	{
		size_t n = strlen(e->d_name);
		if (n > 4 && n < 100 && !strcasecmp(e->d_name + n - 4, ".mp3"))
			strcpy(names[count++], e->d_name);
	}
	closedir(dir);
	if (!count) { printf("mp3toaiff: no MP3 files in %s\n", argv[1]); return 5; }

	int done = 0, errors = 0;
	const time_t start = time(NULL);
	for (int i = 0; i < count; i++)
	{
		char from[1024], to[1024];
		const char *sep1 = argv[1][strlen(argv[1]) - 1] == ':' || argv[1][strlen(argv[1]) - 1] == '/' ? "" : "/";
		const char *sep2 = argv[2][strlen(argv[2]) - 1] == ':' || argv[2][strlen(argv[2]) - 1] == '/' ? "" : "/";
		snprintf(from, sizeof(from), "%s%s%s", argv[1], sep1, names[i]);
		snprintf(to, sizeof(to), "%s%s%.*s.aiff", argv[2], sep2, (int)strlen(names[i]) - 4, names[i]);
		FILE *existing = fopen(to, "rb");
		if (existing) { fclose(existing); done++; continue; }
		printf("%d/%d %s (%ld s so far)\n", i + 1, count, names[i], (long)(time(NULL) - start));
		fflush(stdout);
		if (convert(from, to)) errors++; else done++;
	}
	printf("mp3toaiff: %d of %d tracks ready, %d failed, %ld s\n", done, count, errors, (long)(time(NULL) - start));
	return errors ? 10 : 0;
}
