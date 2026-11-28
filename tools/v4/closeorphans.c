/* closeorphans [address]: close screens titled "SDL" that have no windows (left by a program that
   exited), or the windowless screen at address (hex) when its title is gone with its program. */
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <proto/exec.h>
#include <proto/intuition.h>
#include <intuition/intuitionbase.h>

struct IntuitionBase *IntuitionBase;

int main(int argc, char **argv)
{
    struct Screen *s, *found[16]; ULONG lock; int n = 0, i;
    unsigned long want = argc > 1 ? strtoul(argv[1], NULL, 16) : 0;
    IntuitionBase = (struct IntuitionBase *)(void *)OpenLibrary((CONST_STRPTR)"intuition.library", 39);
    if (!IntuitionBase) return 20;
    lock = LockIBase(0);
    for (s = IntuitionBase->FirstScreen; s && n < 16; s = s->NextScreen)
        if (!s->FirstWindow && s != IntuitionBase->ActiveScreen &&
            (want ? (unsigned long)s == want : (s->Title && !strcmp((char *)s->Title, "SDL")))) found[n++] = s;
    UnlockIBase(lock);
    for (i = 0; i < n; i++)
        printf("CloseScreen %p -> %d\n", (void *)found[i], (int)CloseScreen(found[i]));
    printf("%d orphan screens\n", n);
    CloseLibrary((struct Library *)IntuitionBase);
    return 0;
}
