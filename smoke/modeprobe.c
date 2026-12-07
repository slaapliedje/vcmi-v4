/* modeprobe: which display mode does BestCModeIDTags pick for a size and depth, and which RTG modes
   exist? Read-only (opens no screen). Usage: modeprobe [width height depth]  (default 800 600 16)
   Written for the ApolloOS screen-mode bug: VCMI's 800x600 screen came up in SAGA mode $05 (640x480). */
#include <stdio.h>
#include <stdlib.h>
#include <exec/types.h>
#include <graphics/displayinfo.h>
#include <cybergraphx/cybergraphics.h>
#include <proto/exec.h>
#include <proto/graphics.h>
#include <proto/cybergraphics.h>

struct Library *CyberGfxBase;

static void show(const char *what, ULONG id)
{
	struct DimensionInfo dim;
	if (id == INVALID_ID) { printf("%s: INVALID_ID\n", what); return; }
	printf("%s: id %08lx", what, (unsigned long)id);
	if (IsCyberModeID(id))
		printf("  cgx %lux%lu depth %lu", (unsigned long)GetCyberIDAttr(CYBRIDATTR_WIDTH, id),
		       (unsigned long)GetCyberIDAttr(CYBRIDATTR_HEIGHT, id), (unsigned long)GetCyberIDAttr(CYBRIDATTR_DEPTH, id));
	if (GetDisplayInfoData(NULL, (UBYTE *)&dim, sizeof(dim), DTAG_DIMS, id) >= sizeof(dim))
		printf("  nominal %dx%d maxdepth %u", dim.Nominal.MaxX - dim.Nominal.MinX + 1,
		       dim.Nominal.MaxY - dim.Nominal.MinY + 1, (unsigned)dim.MaxDepth);
	printf("\n");
}

int main(int argc, char **argv)
{
	ULONG w = argc > 3 ? strtoul(argv[1], 0, 10) : 800, h = argc > 3 ? strtoul(argv[2], 0, 10) : 600;
	ULONG d = argc > 3 ? strtoul(argv[3], 0, 10) : 16;
	ULONG id;
	char label[64];
	CyberGfxBase = OpenLibrary((CONST_STRPTR)"cybergraphics.library", 0);
	if (!CyberGfxBase) { printf("no cybergraphics.library\n"); return 20; }
	printf("cybergraphics.library %u.%u\n", CyberGfxBase->lib_Version, CyberGfxBase->lib_Revision);
	sprintf(label, "BestCModeIDTags(%lu, %lu, %lu)", (unsigned long)w, (unsigned long)h, (unsigned long)d);
	show(label, BestCModeIDTags(CYBRBIDTG_NominalWidth, w, CYBRBIDTG_NominalHeight, h, CYBRBIDTG_Depth, d, TAG_DONE));
	printf("-- RTG modes with width %lu or height %lu:\n", (unsigned long)w, (unsigned long)h);
	for (id = NextDisplayInfo(INVALID_ID); id != INVALID_ID; id = NextDisplayInfo(id))
		if (IsCyberModeID(id) && (GetCyberIDAttr(CYBRIDATTR_WIDTH, id) == w || GetCyberIDAttr(CYBRIDATTR_HEIGHT, id) == h))
			show("  mode", id);
	CloseLibrary(CyberGfxBase);
	return 0;
}
