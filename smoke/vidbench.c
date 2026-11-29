/* vidbench FILE...: decodes each video with the port's ffmpeg build and converts every frame to
 * RGB565 as VCMI's CVideoInstance does; prints the time per frame for decoding and for swscale,
 * against the frame time the video needs. */
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/imgutils.h>
#include <libswscale/swscale.h>
#include <stdio.h>
#include <time.h>

static double now(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec + t.tv_nsec / 1e9;
}

/* the library has no file protocol (VCMI reads through its own callbacks too) */
static int readCb(void *f, uint8_t *buf, int size)
{
	size_t n = fread(buf, 1, size, f);
	return n ? (int)n : AVERROR_EOF;
}

static int64_t seekCb(void *f, int64_t pos, int whence)
{
	if (whence == AVSEEK_SIZE) {
		long cur = ftell(f), end;
		fseek(f, 0, SEEK_END);
		end = ftell(f);
		fseek(f, cur, SEEK_SET);
		return end;
	}
	return fseek(f, (long)pos, whence & 3) ? -1 : ftell(f);
}

/* the same conversions as the port's CVideoHandler.cpp (VCMI_AMIGA) */
static int ty[256], trv[256], tgu[256], tgv[256], tbu[256];
static uint16_t cr[1024], cg[1024], cb[1024];
static int tablesFull = -1;

static void initTables(int full)
{
	double ys = full ? 1.0 : 255.0 / 219.0, cs = full ? 1.0 : 255.0 / 224.0;
	for (int i = 0; i < 256; i++) {
		double yv = (i - (full ? 0 : 16)) * ys, c = (i - 128) * cs;
		ty[i] = (int)(yv * 65536);
		trv[i] = (int)(1.402 * c * 65536);
		tgu[i] = (int)(-0.344136 * c * 65536);
		tgv[i] = (int)(-0.714136 * c * 65536);
		tbu[i] = (int)(1.772 * c * 65536);
	}
	for (int i = 0; i < 1024; i++) {
		int v = i - 384 < 0 ? 0 : i - 384 > 255 ? 255 : i - 384;
		cr[i] = (v >> 3) << 11;
		cg[i] = (v >> 2) << 5;
		cb[i] = v >> 3;
	}
	tablesFull = full;
}

static void yuvTo565(const AVFrame *f, uint16_t *out, int pitch, int w, int h, int full)
{
	if (tablesFull != full)
		initTables(full);
	for (int row = 0; row < h; row++) {
		const uint8_t *ys = f->data[0] + row * f->linesize[0];
		const uint8_t *us = f->data[1] + (row >> 1) * f->linesize[1];
		const uint8_t *vs = f->data[2] + (row >> 1) * f->linesize[2];
		uint16_t *d = (uint16_t *)((uint8_t *)out + row * pitch);
		for (int col = 0; col < w; col++) {
			int u = us[col >> 1], v = vs[col >> 1], yv = ty[ys[col]];
			d[col] = cr[((yv + trv[v]) >> 16) + 384] | cg[((yv + tgu[u] + tgv[v]) >> 16) + 384] | cb[((yv + tbu[u]) >> 16) + 384];
		}
	}
}

static void palTo565(const AVFrame *f, uint16_t *out, int pitch, int w, int h)
{
	uint16_t lut[256];
	const uint32_t *pal = (const uint32_t *)f->data[1];
	for (int i = 0; i < 256; i++)
		lut[i] = ((pal[i] >> 8) & 0xF800) | ((pal[i] >> 5) & 0x07E0) | ((pal[i] >> 3) & 0x001F);
	for (int row = 0; row < h; row++) {
		const uint8_t *s = f->data[0] + row * f->linesize[0];
		uint16_t *d = (uint16_t *)((uint8_t *)out + row * pitch);
		for (int col = 0; col < w; col++)
			d[col] = lut[s[col]];
	}
}

static void rgb24To565(const AVFrame *f, uint16_t *out, int pitch, int w, int h)
{
	for (int row = 0; row < h; row++) {
		const uint8_t *s = f->data[0] + row * f->linesize[0];
		uint16_t *d = (uint16_t *)((uint8_t *)out + row * pitch);
		for (int col = 0; col < w; col++, s += 3)
			d[col] = ((s[0] & 0xF8) << 8) | ((s[1] & 0xFC) << 3) | (s[2] >> 3);
	}
}

static void bench(const char *path, int flags, const char *flagName)
{
	FILE *file = fopen(path, "rb");
	if (!file) {
		printf("%s: cannot open\n", path);
		return;
	}
	AVIOContext *io = avio_alloc_context(av_malloc(4096), 4096, 0, file, readCb, NULL, seekCb);
	AVFormatContext *fmt = avformat_alloc_context();
	fmt->pb = io;
	if (avformat_open_input(&fmt, "video", NULL, NULL) < 0 || avformat_find_stream_info(fmt, NULL) < 0) {
		printf("%s: cannot open\n", path);
		return;
	}
	int vs = av_find_best_stream(fmt, AVMEDIA_TYPE_VIDEO, -1, -1, NULL, 0);
	AVStream *st = fmt->streams[vs];
	const AVCodec *codec = avcodec_find_decoder(st->codecpar->codec_id);
	AVCodecContext *cc = avcodec_alloc_context3(codec);
	avcodec_parameters_to_context(cc, st->codecpar);
	avcodec_open2(cc, codec, NULL);
	AVFrame *frame = av_frame_alloc();
	AVPacket *pkt = av_packet_alloc();
	struct SwsContext *sws = NULL;
	uint8_t *dst[4] = {0};
	int dstLines[4] = {0};
	double tDecode = 0, tScale = 0, tTable = 0;
	uint16_t *mine = NULL;
	long maxDiff = 0, sumDiff = 0, samples = 0;
	int frames = 0;

	while (av_read_frame(fmt, pkt) >= 0) {
		if (pkt->stream_index == vs) {
			double t0 = now();
			avcodec_send_packet(cc, pkt);
			while (avcodec_receive_frame(cc, frame) == 0) {
				double t1 = now();
				tDecode += t1 - t0;
				if (!sws) {
					sws = sws_getContext(cc->width, cc->height, cc->pix_fmt, cc->width, cc->height,
					                     AV_PIX_FMT_RGB565, flags, NULL, NULL, NULL);
					av_image_alloc(dst, dstLines, cc->width, cc->height, AV_PIX_FMT_RGB565, 16);
				}
				sws_scale(sws, (const uint8_t *const *)frame->data, frame->linesize, 0, cc->height, dst, dstLines);
				double t2 = now();
				tScale += t2 - t1;
				if (!mine)
					mine = av_malloc(cc->width * cc->height * 2);
				if (frame->format == AV_PIX_FMT_PAL8)
					palTo565(frame, mine, cc->width * 2, cc->width, cc->height);
				else if (frame->format == AV_PIX_FMT_RGB24)
					rgb24To565(frame, mine, cc->width * 2, cc->width, cc->height);
				else
					yuvTo565(frame, mine, cc->width * 2, cc->width, cc->height, frame->color_range == AVCOL_RANGE_JPEG);
				t0 = now();
				tTable += t0 - t2;
				for (int y = 0; y < cc->height; y += 7)
					for (int x = 0; x < cc->width; x += 5) {
						uint16_t a = ((uint16_t *)(dst[0] + y * dstLines[0]))[x], b = mine[y * cc->width + x];
						int dr = (a >> 11) - (b >> 11), dg = ((a >> 5) & 63) - ((b >> 5) & 63), db = (a & 31) - (b & 31);
						long dd = (dr < 0 ? -dr : dr) * 2 + (dg < 0 ? -dg : dg) + (db < 0 ? -db : db) * 2; /* in 6-bit steps */
						if (dd > maxDiff) maxDiff = dd;
						sumDiff += dd;
						samples++;
					}
				frames++;
			}
		}
		av_packet_unref(pkt);
	}
	double fps = av_q2d(st->avg_frame_rate);
	printf("%s %dx%d %s %.1f fps, %d frames: decode %.1f ms, %s %.1f ms per frame (budget %.1f ms)\n",
	       path, cc->width, cc->height, av_get_pix_fmt_name(cc->pix_fmt), fps, frames,
	       frames ? tDecode * 1000 / frames : 0, flagName, frames ? tScale * 1000 / frames : 0, fps > 0 ? 1000 / fps : 0);
	printf("    tables %.1f ms per frame; difference to swscale: mean %.2f, max %ld (6-bit steps, R+G+B)\n",
	       frames ? tTable * 1000 / frames : 0, samples ? (double)sumDiff / samples : 0, maxDiff);
	av_free(mine);
	av_freep(&dst[0]);
	sws_freeContext(sws);
	av_packet_free(&pkt);
	av_frame_free(&frame);
	avcodec_free_context(&cc);
	avformat_close_input(&fmt);
	av_freep(&io->buffer);
	avio_context_free(&io);
	fclose(file);
}

int main(int argc, char **argv)
{
	for (int i = 1; i < argc; i++) {
		bench(argv[i], SWS_BICUBIC | SWS_ACCURATE_RND | SWS_FULL_CHR_H_INT, "swscale");
	}
	return 0;
}
