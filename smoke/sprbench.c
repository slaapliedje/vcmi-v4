/* sprbench DIR: what Maggie could do for VCMI's HD (2x) sprites on the Apollo V4, against the CPU.
 * DIR holds one 256x256 HD sprite crop made by the host script hd/extract.py:
 *   sheet.dxt1  DXT1 with 1-bit alpha (what Maggie reads)
 *   sheet.dxt5  the original DXT5 blocks (what the HD Edition stores)
 *   sheet.rgba  ARGB8888 big-endian (what VCMI draws from today)
 * Target: a 1920x1080 RGB565 frame in fast RAM. Prints ns per sprite pixel for each method.
 * Drives Maggie's registers directly ($DFF250); nothing else may use Maggie while it runs.
 * Build: tools/cc.sh of the vampire-v4-dev skill (bebbo gcc, -m68060 -mhard-float, libnix). */
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/timer.h>
#include <devices/timer.h>
#include <exec/memory.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    APTR texture; APTR pixDest; APTR depthDest; UWORD unused0; UWORD startLength;
    UWORD texSize; UWORD mode; UWORD unused1; UWORD modulo;
    ULONG uDeltaDelta, vDeltaDelta, uCoord, vCoord; LONG uDelta, vDelta;
    UWORD light; WORD lightDelta; ULONG lightRGBA; ULONG depthStart; LONG depthDelta;
} MaggieHW;
#define M ((volatile MaggieHW *)0xDFF250)

struct Device *TimerBase;
static struct timerequest treq;
static ULONG eFreq;
static ULONG ticks(void) { struct EClockVal e; ReadEClock(&e); return e.ev_lo; }

#define FW 1920
#define FH 1080
#define S 256
#define KEY 0xF81F
static UWORD *fbA, *fbB;
static UBYTE *dxt1, *dxt5, *tailSink;
static ULONG *argb, *dec;
static UWORD *s565;                       /* RGB565, KEY where alpha < 128 */
static struct { UWORD x, len; } runs[S][16]; static UBYTE nruns[S];

static APTR allocs[16]; static int nAllocs;
static UBYTE *alloc64(ULONG n) { UBYTE *p = AllocVec(n + 64, MEMF_ANY | MEMF_CLEAR); if (p && nAllocs < 16) allocs[nAllocs++] = p; return p ? (UBYTE *)(((ULONG)p + 63) & ~63) : 0; }

static int load(const char *dir, const char *name, void *dst, LONG n)
{
    char path[256]; snprintf(path, sizeof path, "%s/%s", dir, name);
    BPTR f = Open((STRPTR)path, MODE_OLDFILE); if (!f) { printf("cannot open %s\n", path); return 0; }
    LONG got = Read(f, dst, n); Close(f); return got == n;
}

/* Maggie keeps the last 8 bytes of a span until another span starts: end every Maggie test with a
 * 1-pixel span into tailSink (allocated once, never freed) before the CPU reads the frame. */
static void fence(void)
{
    M->pixDest = tailSink; M->startLength = 1; M->startLength = 1;
    for (volatile int i = 0; i < 2000; i++) ;
}

/* sprite positions: a grid over the frame, sprites overlapping a little like a battle */
#define NSPR 40
static int sx[NSPR], sy[NSPR];

static void maggieDraw(UWORD *fb, int dst, int bilinear)
{
    volatile MaggieHW *m = M;
    m->texture = dxt1; m->texSize = 8; m->mode = 0x0004 | (bilinear ? 1 : 0); m->modulo = 2;
    m->uDeltaDelta = 0; m->vDeltaDelta = 0; m->lightRGBA = 0x00ffffff; m->light = 0xffff; m->lightDelta = 0;
    LONG step = (S << 16) / dst;          /* texels per pixel, 16.16; 256 texture: 8:24 = texel 16.16 */
    for (int i = 0; i < NSPR; i++) {
        UWORD *row = fb + sy[i] * FW + sx[i];
        ULONG v = step / 2;
        for (int y = 0; y < dst; y++, row += FW, v += step) {
            m->pixDest = row; m->uCoord = step / 2; m->vCoord = v; m->uDelta = step; m->vDelta = 0;
            m->startLength = dst;
        }
    }
    fence();
}

static void cpuKeyed(UWORD *fb)            /* per-pixel key test */
{
    for (int i = 0; i < NSPR; i++) {
        UWORD *row = fb + sy[i] * FW + sx[i]; const UWORD *src = s565;
        for (int y = 0; y < S; y++, row += FW, src += S)
            for (int x = 0; x < S; x++) { UWORD c = src[x]; if (c != KEY) row[x] = c; }
    }
}

static void cpuRuns(UWORD *fb)             /* opaque runs precomputed, copied with longs */
{
    for (int i = 0; i < NSPR; i++) {
        UWORD *row = fb + sy[i] * FW + sx[i]; const UWORD *src = s565;
        for (int y = 0; y < S; y++, row += FW, src += S)
            for (int r = 0; r < nruns[y]; r++) {
                UWORD *d = row + runs[y][r].x; const UWORD *s = src + runs[y][r].x; int n = runs[y][r].len;
                if (((ULONG)d ^ (ULONG)s) & 2) { while (n--) *d++ = *s++; continue; }
                if ((ULONG)d & 2) { *d++ = *s++; n--; }
                ULONG *dl = (ULONG *)d; const ULONG *sl = (const ULONG *)s;
                for (int k = n >> 1; k; k--) *dl++ = *sl++;
                if (n & 1) *(UWORD *)dl = *(const UWORD *)sl;
            }
    }
}

static void cpuScaled(UWORD *fb, int dst)  /* nearest-neighbour scaled, keyed */
{
    LONG step = (S << 16) / dst;
    for (int i = 0; i < NSPR; i++) {
        UWORD *row = fb + sy[i] * FW + sx[i]; ULONG v = step / 2;
        for (int y = 0; y < dst; y++, row += FW, v += step) {
            const UWORD *src = s565 + (v >> 16) * S; ULONG u = step / 2;
            for (int x = 0; x < dst; x++, u += step) { UWORD c = src[u >> 16]; if (c != KEY) row[x] = c; }
        }
    }
}

static void cpuAlpha(UWORD *fb)            /* ARGB8888 over RGB565, what an alpha sprite costs on the CPU */
{
    for (int i = 0; i < NSPR; i++) {
        UWORD *row = fb + sy[i] * FW + sx[i]; const ULONG *src = argb;
        for (int y = 0; y < S; y++, row += FW, src += S)
            for (int x = 0; x < S; x++) {
                ULONG c = src[x]; ULONG a = c >> 24;
                if (a == 0) continue;
                if (a == 255) { row[x] = (UWORD)(((c >> 8) & 0xF800) | ((c >> 5) & 0x07E0) | ((c >> 3) & 0x1F)); continue; }
                UWORD d = row[x];
                ULONG dr = (d >> 11) << 3, dg = ((d >> 5) & 63) << 2, db = (d & 31) << 3;
                ULONG r = dr + ((((c >> 16) & 255) - dr) * a >> 8);
                ULONG g = dg + ((((c >> 8) & 255) - dg) * a >> 8);
                ULONG b = db + (((c & 255) - db) * a >> 8);
                row[x] = (UWORD)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
            }
    }
}

static ULONG rgb(UWORD c) { ULONG r = (c >> 11) & 31, g = (c >> 5) & 63, b = c & 31; return (r << 19 | ((r << 14) & 0x70000)) | (g << 10 | ((g << 4) & 0x300)) | (b << 3 | b >> 2); }
static UWORD le16(const UBYTE *p) { return (UWORD)(p[0] | p[1] << 8); }

static void decodeDxt5(void)               /* like squish::DecompressImage, the HD loader's cost per sheet */
{
    const UBYTE *b = dxt5;
    for (int by = 0; by < S / 4; by++)
        for (int bx = 0; bx < S / 4; bx++, b += 16) {
            ULONG al[8]; ULONG a0 = b[0], a1 = b[1];
            al[0] = a0; al[1] = a1;
            if (a0 > a1) for (int k = 0; k < 6; k++) al[2 + k] = ((6 - k) * a0 + (k + 1) * a1) / 7;
            else { for (int k = 0; k < 4; k++) al[2 + k] = ((4 - k) * a0 + (k + 1) * a1) / 5; al[6] = 0; al[7] = 255; }
            unsigned long long abits = 0; for (int k = 0; k < 6; k++) abits |= (unsigned long long)b[2 + k] << (8 * k);
            ULONG c0 = rgb(le16(b + 8)), c1 = rgb(le16(b + 10)), pal[4];
            pal[0] = c0; pal[1] = c1;
            ULONG r0 = c0 >> 16, g0 = (c0 >> 8) & 255, b0 = c0 & 255, r1 = c1 >> 16, g1 = (c1 >> 8) & 255, b1 = c1 & 255;
            pal[2] = ((2 * r0 + r1) / 3) << 16 | ((2 * g0 + g1) / 3) << 8 | (2 * b0 + b1) / 3;
            pal[3] = ((r0 + 2 * r1) / 3) << 16 | ((g0 + 2 * g1) / 3) << 8 | (b0 + 2 * b1) / 3;
            ULONG bits = b[12] | b[13] << 8 | b[14] << 16 | (ULONG)b[15] << 24;
            ULONG *out = dec + by * 4 * S + bx * 4;
            for (int k = 0; k < 16; k++)
                out[(k >> 2) * S + (k & 3)] = al[(abits >> (3 * k)) & 7] << 24 | pal[(bits >> (2 * k)) & 3];
        }
}

static ULONG nsPer(ULONG t, ULONG pixels) { return (ULONG)((unsigned long long)t * 1000000000ULL / eFreq / pixels); }
static ULONG ms10(ULONG t) { return (ULONG)((unsigned long long)t * 10000ULL / eFreq); }
static void report(const char *what, ULONG t, ULONG pixels)
{
    ULONG m = ms10(t);
    printf("%-44s %4lu.%lu ms  %4lu ns/px\n", what, m / 10, m % 10, nsPer(t, pixels));
}
static void clear(UWORD *fb) { ULONG *p = (ULONG *)fb; for (int i = 0; i < FW * FH / 2; i++) p[i] = 0x04000400; }
static ULONG count(UWORD *fb) { ULONG n = 0; for (int i = 0; i < FW * FH; i++) n += fb[i] != 0x0400; return n; }

int main(int argc, char **argv)
{
    if (argc < 2) { printf("usage: sprbench DIR\n"); return 20; }
    if (OpenDevice((STRPTR)TIMERNAME, UNIT_ECLOCK, (struct IORequest *)&treq, 0)) return 20;
    TimerBase = treq.tr_node.io_Device;
    { struct EClockVal e; eFreq = ReadEClock(&e); }

    tailSink = AllocVec(256, MEMF_ANY | MEMF_CLEAR);  /* never freed: Maggie's span tail may land here */
    tailSink = (UBYTE *)(((ULONG)tailSink + 31) & ~31);
    fbA = (UWORD *)alloc64(FW * FH * 2); fbB = (UWORD *)alloc64(FW * FH * 2);
    dxt1 = alloc64(S * S / 2); dxt5 = alloc64(S * S); argb = (ULONG *)alloc64(S * S * 4);
    dec = (ULONG *)alloc64(S * S * 4); s565 = (UWORD *)alloc64(S * S * 2);
    if (!fbA || !fbB || !dxt1 || !dxt5 || !argb || !dec || !s565) { printf("out of memory\n"); goto out; }
    if (!load(argv[1], "sheet.dxt1", dxt1, S * S / 2) || !load(argv[1], "sheet.dxt5", dxt5, S * S) ||
        !load(argv[1], "sheet.rgba", argb, S * S * 4)) goto out;

    ULONG opaque = 0, soft = 0;
    for (int y = 0; y < S; y++) {
        nruns[y] = 0; int in = 0;
        for (int x = 0; x < S; x++) {
            ULONG c = argb[y * S + x], a = c >> 24;
            if (a >= 128) opaque++;
            if (a && a < 255) soft++;
            s565[y * S + x] = a < 128 ? KEY : (UWORD)(((c >> 8) & 0xF800) | ((c >> 5) & 0x07E0) | ((c >> 3) & 0x1F));
            if (a >= 128 && !in && nruns[y] < 16) { runs[y][nruns[y]].x = x; in = 1; }
            if ((a < 128 || x == S - 1) && in) { runs[y][nruns[y]].len = x - runs[y][nruns[y]].x + (a >= 128); nruns[y]++; in = 0; }
        }
    }
    printf("sprite 256x256: %lu drawn pixels (alpha >= 128), %lu soft-edged (0 < alpha < 255)\n", opaque, soft);
    for (int i = 0; i < NSPR; i++) { sx[i] = 40 + (i % 8) * 220; sy[i] = 40 + (i / 8) * 190; }
    const ULONG all = NSPR * S * S;          /* sprite pixels touched, transparent ones included */
    const int d18 = 230;                       /* 2x art shown at 1.8x (800x600 game as 1440x1080) */
    const ULONG all18 = NSPR * d18 * d18;
    printf("%d sprites per test on a %dx%d RGB565 frame; ns per sprite pixel (transparent included)\n\n", NSPR, FW, FH);

    Forbid(); Permit();
    ULONG t;
    for (int pass = 0; pass < 2; pass++) {   /* first pass warms caches; report the second */
        clear(fbA); t = ticks(); maggieDraw(fbA, S, 0); t = ticks() - t;
        if (pass) { report("Maggie 1:1 point (DXT1)", t, all); printf("   pixels drawn %lu, expected about %lu\n", count(fbA), opaque * NSPR); }
        clear(fbA); t = ticks(); maggieDraw(fbA, S, 1); t = ticks() - t;
        if (pass) report("Maggie 1:1 bilinear", t, all);
        clear(fbA); t = ticks(); maggieDraw(fbA, d18, 1); t = ticks() - t;
        if (pass) report("Maggie scaled 0.9 bilinear (2x art at 1.8x)", t, all18);
        clear(fbA); t = ticks(); cpuKeyed(fbA); t = ticks() - t;
        if (pass) { report("CPU 1:1 keyed RGB565, per pixel", t, all); printf("   pixels drawn %lu\n", count(fbA)); }
        clear(fbA); t = ticks(); cpuRuns(fbA); t = ticks() - t;
        if (pass) report("CPU 1:1 RGB565 opaque runs (long copy)", t, all);
        clear(fbA); t = ticks(); cpuScaled(fbA, d18); t = ticks() - t;
        if (pass) report("CPU scaled 0.9 nearest, keyed", t, all18);
        clear(fbA); t = ticks(); cpuAlpha(fbA); t = ticks() - t;
        if (pass) report("CPU 1:1 ARGB8888 alpha blend", t, all);
        t = ticks(); for (int k = 0; k < 10; k++) decodeDxt5(); t = ticks() - t;
        if (pass) report("CPU DXT5 decode to ARGB (load cost, x10)", t, 10 * S * S);

        /* both at once: Maggie draws the scaled set into fbA while the CPU draws runs into fbB.
         * Maggie takes one span at a time, so the CPU interleaves: write a span, then copy rows. */
        clear(fbA); clear(fbB);
        t = ticks();
        {
            volatile MaggieHW *m = M;
            m->texture = dxt1; m->texSize = 8; m->mode = 0x0005; m->modulo = 2;
            m->uDeltaDelta = 0; m->vDeltaDelta = 0; m->lightRGBA = 0x00ffffff; m->light = 0xffff; m->lightDelta = 0;
            LONG step = (S << 16) / d18;
            for (int i = 0; i < NSPR; i++) {
                UWORD *mrow = fbA + sy[i] * FW + sx[i]; ULONG v = step / 2;
                UWORD *crow = fbB + sy[i] * FW + sx[i]; const UWORD *src = s565;
                for (int y = 0; y < S; y++, crow += FW, src += S) {
                    if (y < d18) {
                        m->pixDest = mrow; m->uCoord = step / 2; m->vCoord = v; m->uDelta = step; m->vDelta = 0;
                        m->startLength = d18; mrow += FW; v += step;
                    }
                    for (int r = 0; r < nruns[y]; r++) {
                        UWORD *dd = crow + runs[y][r].x; const UWORD *ss = src + runs[y][r].x;
                        for (int n = runs[y][r].len; n; n--) *dd++ = *ss++;
                    }
                }
            }
            fence();
        }
        t = ticks() - t;
        if (pass) { report("Maggie scaled + CPU 1:1 runs at the same time", t, all); printf("   Maggie drew %lu, CPU drew %lu\n", count(fbA), count(fbB)); }
    }
out:
    {   /* flush Maggie's tail into tailSink before freeing the frames */
        volatile MaggieHW *m = M;
        m->mode = 0x0004; m->pixDest = tailSink + 32; m->startLength = 4; m->pixDest = tailSink; m->startLength = 4;
        for (volatile int i = 0; i < 2000; i++) ;
    }
    for (int i = 0; i < nAllocs; i++) FreeVec(allocs[i]);
    CloseDevice((struct IORequest *)&treq);
    return 0;
}
