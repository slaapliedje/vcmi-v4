/* pixfmt: find the real byte order of a 32-bit RTG screen, as SDL's OS3 backend opens it.
 *   pixfmt [w h]     (default 800 600, VCMI's resolution)
 * Picks the mode like SDL's OS3_OpenFullscreen (BestCModeIDTags depth 32), opens the screen with
 * SDL's tags, writes one pixel 0xFF112233 (A R G B) through WritePixelArray(RECTFMT_ARGB), which
 * the RTG system converts itself, then reads the raw VRAM bytes back under LockBitMapTags and
 * prints them beside what LBMI_PIXFMT, CYBRMATTR_PIXFMT and CYBRIDATTR_PIXFMT claim.
 * Raw bytes ff 11 22 33 = ARGB32 (11), 33 22 11 ff = BGRA32 (12), 11 22 33 ff = RGBA32 (13).
 * The screen is open for about a second. ASCII only. */
#include <exec/types.h>
#include <intuition/intuition.h>
#include <intuition/screens.h>
#include <graphics/displayinfo.h>
#include <cybergraphx/cybergraphics.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <proto/cybergraphics.h>
#include <stdio.h>
#include <stdlib.h>

struct Library *CyberGfxBase;

int main(int argc, char **argv)
{
	int w = argc > 2 ? atoi(argv[1]) : 800, h = argc > 2 ? atoi(argv[2]) : 600;
	CyberGfxBase = OpenLibrary((CONST_STRPTR) "cybergraphics.library", 40);
	if (!CyberGfxBase)
	{
		printf("no cybergraphics.library\n");
		return 20;
	}
	if (w < 640) w = 640;
	if (h < 480) h = 480;
	ULONG id = BestCModeIDTags(CYBRBIDTG_NominalWidth, w, CYBRBIDTG_NominalHeight, h, CYBRBIDTG_Depth, 32, TAG_DONE);
	printf("mode %08lx for %dx%dx32\n", id, w, h);
	if (id == INVALID_ID)
	{
		CloseLibrary(CyberGfxBase);
		return 10;
	}
	printf("mode attrs: %lux%lu depth %lu bppix %lu CYBRIDATTR_PIXFMT %lu\n", GetCyberIDAttr(CYBRIDATTR_WIDTH, id),
		GetCyberIDAttr(CYBRIDATTR_HEIGHT, id), GetCyberIDAttr(CYBRIDATTR_DEPTH, id), GetCyberIDAttr(CYBRIDATTR_BPPIX, id),
		GetCyberIDAttr(CYBRIDATTR_PIXFMT, id));

	struct Screen *scr = OpenScreenTags(NULL, SA_Title, (ULONG) "pixfmt", SA_Quiet, TRUE, SA_ShowTitle, FALSE, SA_Depth, 32UL,
		SA_DisplayID, id, SA_Type, CUSTOMSCREEN, SA_Exclusive, TRUE, SA_Draggable, FALSE, SA_AutoScroll, FALSE, TAG_DONE);
	if (!scr)
	{
		printf("OpenScreenTags failed\n");
		CloseLibrary(CyberGfxBase);
		return 10;
	}
	struct BitMap *bm = scr->RastPort.BitMap;
	ULONG px = 0xFF112233UL;
	WritePixelArray(&px, 0, 0, 4, &scr->RastPort, 0, 0, 1, 1, RECTFMT_ARGB);

	ULONG base = 0, bpr = 0, fmt = 0, bpp = 0;
	UBYTE raw[8] = {0};
	LONG iscgx = GetCyberMapAttr(bm, CYBRMATTR_ISCYBERGFX);
	ULONG mfmt = GetCyberMapAttr(bm, CYBRMATTR_PIXFMT), mbpp = GetCyberMapAttr(bm, CYBRMATTR_BPPIX);
	APTR lock = LockBitMapTags(bm, LBMI_BASEADDRESS, (ULONG)&base, LBMI_BYTESPERROW, (ULONG)&bpr, LBMI_PIXFMT, (ULONG)&fmt,
		LBMI_BYTESPERPIX, (ULONG)&bpp, TAG_DONE);
	if (lock)
	{
		if (base)
			for (int i = 0; i < 8; i++)
				raw[i] = ((volatile UBYTE *)base)[i];
		UnLockBitMap(lock);
	}
	/* and the way back: what ReadPixelArray(RECTFMT_ARGB) returns for that pixel */
	ULONG back = 0;
	ReadPixelArray(&back, 0, 0, 4, &scr->RastPort, 0, 0, 1, 1, RECTFMT_ARGB);
	Delay(50);
	CloseScreen(scr);

	printf("bitmap: iscgx %ld CYBRMATTR_PIXFMT %lu bppix %lu\n", (long)iscgx, mfmt, mbpp);
	printf("lock %s: LBMI_PIXFMT %lu bytesperpix %lu bytesperrow %lu base %08lx\n", lock ? "ok" : "FAILED", fmt, bpp, bpr, base);
	printf("wrote ARGB ff112233, raw VRAM bytes: %02x %02x %02x %02x  (next %02x %02x %02x %02x)\n", raw[0], raw[1],
		raw[2], raw[3], raw[4], raw[5], raw[6], raw[7]);
	printf("ReadPixelArray ARGB gives %08lx\n", back);
	CloseLibrary(CyberGfxBase);
	return 0;
}
