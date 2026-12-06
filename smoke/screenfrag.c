/* screenfrag: does opening an 800x600 16-bit RTG screen (as SDL2's AmigaOS 3 backend does) break up
 * fast memory? Prints free fast memory and the largest free fast block before and after each step:
 * OpenScreenTags, OpenWindowTags (borderless, full screen), AllocBitMap 800x600 (friend of the
 * screen), then the same after closing everything.
 * ASCII only. */
#include <exec/memory.h>
#include <intuition/intuition.h>
#include <intuition/screens.h>
#include <graphics/gfx.h>
#include <cybergraphx/cybergraphics.h>
#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <proto/cybergraphics.h>
#include <stdio.h>

struct Library *CyberGfxBase;

static void mem(const char *what)
{
	printf("%-22s fast free %10lu largest %10lu\n", what, (unsigned long)AvailMem(MEMF_FAST),
	       (unsigned long)AvailMem(MEMF_FAST | MEMF_LARGEST));
}

int main(void)
{
	CyberGfxBase = OpenLibrary((CONST_STRPTR)"cybergraphics.library", 41);
	if (!CyberGfxBase) { printf("no cybergraphics.library\n"); return 20; }
	mem("start");
	ULONG modeid = BestCModeIDTags(CYBRBIDTG_NominalWidth, 800, CYBRBIDTG_NominalHeight, 600, CYBRBIDTG_Depth, 16, TAG_DONE);
	printf("mode id %08lx\n", (unsigned long)modeid);
	struct Screen *s = OpenScreenTags(NULL, SA_Title, (ULONG)"frag", SA_Quiet, TRUE, SA_ShowTitle, FALSE, SA_Depth, 16,
	                                  SA_DisplayID, modeid, SA_Type, CUSTOMSCREEN, SA_Exclusive, TRUE, SA_Draggable, FALSE,
	                                  SA_AutoScroll, FALSE, TAG_DONE);
	if (!s) { printf("OpenScreenTags failed\n"); CloseLibrary(CyberGfxBase); return 20; }
	mem("after OpenScreen");
	struct Window *w = OpenWindowTags(NULL, WA_CustomScreen, (ULONG)s, WA_Left, 0, WA_Top, 0, WA_Width, 800, WA_Height, 600,
	                                  WA_Borderless, TRUE, WA_Backdrop, TRUE, WA_Activate, TRUE, WA_RMBTrap, TRUE, TAG_DONE);
	mem(w ? "after OpenWindow" : "OpenWindow FAILED");
	struct BitMap *bm = AllocBitMap(800, 600, 16, BMF_MINPLANES, s->RastPort.BitMap);
	mem(bm ? "after AllocBitMap" : "AllocBitMap FAILED");
	if (bm) FreeBitMap(bm);
	if (w) CloseWindow(w);
	CloseScreen(s);
	mem("after closing");
	CloseLibrary(CyberGfxBase);
	return 0;
}
