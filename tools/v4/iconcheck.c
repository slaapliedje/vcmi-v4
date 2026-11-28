/* iconcheck: loads icons through icon.library and reports what it understood (type, size, default
   tool, tool types, colour images). For checking icons made by port/release/mkicon.py.
   Build: m68k-amigaos-gcc -O2 -m68060 -noixemul -fbbb=- -Wall -o iconcheck iconcheck.c   ASCII only. */
#include <proto/exec.h>
#include <proto/icon.h>
#include <workbench/workbench.h>
#include <workbench/icon.h>
#include <stdio.h>
#include <string.h>

struct Library *IconBase;

int main(int argc, char **argv)
{
    IconBase = OpenLibrary((STRPTR)"icon.library", 44);
    if (!IconBase) { printf("icon.library 44 not available\n"); return 20; }
    printf("icon.library %u.%u\n", IconBase->lib_Version, IconBase->lib_Revision);
    for (int a = 1; a < argc; a++) {
        char name[256];
        strncpy(name, argv[a], sizeof(name) - 1); name[sizeof(name) - 1] = 0;
        size_t n = strlen(name);
        if (n > 5 && !strcmp(name + n - 5, ".info")) name[n - 5] = 0; /* GetDiskObject wants the object name */
        struct DiskObject *d = GetDiskObject((STRPTR)name);
        if (!d) { printf("%s: GetDiskObject failed\n", argv[a]); continue; }
        ULONG w = 0, h = 0, mapped = 0, pal = 0;
        APTR img1 = NULL, img2 = NULL;
        IconControl(d, ICONCTRLA_GetWidth, &w, ICONCTRLA_GetHeight, &h, ICONCTRLA_IsPaletteMapped, &mapped,
                    ICONCTRLA_GetPaletteSize1, &pal, ICONCTRLA_GetImageData1, &img1, ICONCTRLA_GetImageData2, &img2, TAG_DONE);
        printf("%s: type %u, gadget %dx%d, stack %ld, colour %lux%lu palette-mapped %lu colours %lu, images %s/%s\n", argv[a],
               (unsigned)d->do_Type, d->do_Gadget.Width, d->do_Gadget.Height, (long)d->do_StackSize, (unsigned long)w,
               (unsigned long)h, (unsigned long)mapped, (unsigned long)pal, img1 ? "yes" : "no", img2 ? "yes" : "no");
        if (d->do_DefaultTool) printf("  default tool: %s\n", d->do_DefaultTool);
        if (d->do_ToolTypes) for (int i = 0; d->do_ToolTypes[i]; i++) printf("  tool type: %s\n", d->do_ToolTypes[i]);
        FreeDiskObject(d);
    }
    CloseLibrary(IconBase);
    return 0;
}
