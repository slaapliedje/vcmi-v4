/* lsscreens: list Intuition's open screens and their windows (read-only). */
#include <stdio.h>
#include <proto/exec.h>
#include <proto/intuition.h>
#include <intuition/intuitionbase.h>

struct IntuitionBase *IntuitionBase;

int main(void)
{
    struct Screen *s; struct Window *w; ULONG lock; int n = 0;
    IntuitionBase = (struct IntuitionBase *)OpenLibrary("intuition.library", 39);
    if (!IntuitionBase) return 20;
    lock = LockIBase(0);
    for (s = IntuitionBase->FirstScreen; s; s = s->NextScreen) {
        printf("screen %p %dx%d depth %d title '%s'%s\n", (void *)s, s->Width, s->Height,
               s->RastPort.BitMap ? s->RastPort.BitMap->Depth : -1,
               s->Title ? (char *)s->Title : (s->DefaultTitle ? (char *)s->DefaultTitle : ""),
               s == IntuitionBase->ActiveScreen ? " (active)" : "");
        for (w = s->FirstWindow; w; w = w->NextWindow)
            printf("  window %p %dx%d '%s'\n", (void *)w, w->Width, w->Height, w->Title ? (char *)w->Title : "");
        n++;
    }
    UnlockIBase(lock);
    printf("%d screens\n", n);
    CloseLibrary((struct Library *)IntuitionBase);
    return 0;
}
