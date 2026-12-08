/* sdlloop: VCMI's frame loop without VCMI, to find what drains system memory on ApolloOS.
 *   sdlloop MODE SECONDS     MODE: full (events + surface update), events (no drawing),
 *                            update (drawing, no event pumping), idle (window open, only SDL_Delay)
 * Opens an 800x600 fullscreen window like VCMI, runs ~60 frames/s, and appends free memory every
 * 5 s to RAM:sdlloop.txt (opened and closed per line, so a freeze keeps what was written). ASCII only. */
#include <SDL.h>
#include <string.h>
#include <stdlib.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <exec/memory.h>

static void note(const char *mode, int t, unsigned frames)
{
	char line[128];
	BPTR f;
	int n = SDL_snprintf(line, sizeof(line), "%s %3d s: frames %u free %lu largest %lu\n", mode, t, frames,
	                     (unsigned long)AvailMem(MEMF_ANY), (unsigned long)AvailMem(MEMF_ANY | MEMF_LARGEST));
	f = Open((CONST_STRPTR)"RAM:sdlloop.txt", MODE_READWRITE);
	if (f) { Seek(f, 0, OFFSET_END); Write(f, line, n); Close(f); }
}

int main(int argc, char **argv)
{
	const char *mode = argc > 1 ? argv[1] : "full";
	int seconds = argc > 2 ? atoi(argv[2]) : 120;
	int ev = !strcmp(mode, "full") || !strcmp(mode, "events"), up = !strcmp(mode, "full") || !strcmp(mode, "update");
	unsigned frames = 0;
	Uint32 start, last = 0;
	SDL_Window *w;
	SDL_Event e;
	if (SDL_Init(SDL_INIT_VIDEO) != 0) return 20;
	w = SDL_CreateWindow("sdlloop", 0, 0, 800, 600, SDL_WINDOW_FULLSCREEN);
	if (!w) { SDL_Quit(); return 20; }
	note(mode, 0, 0);
	start = SDL_GetTicks();
	while (SDL_GetTicks() - start < (Uint32)seconds * 1000) {
		if (ev) while (SDL_PollEvent(&e)) {}
		if (up) {
			SDL_Surface *s = SDL_GetWindowSurface(w);
			if (s) { SDL_FillRect(s, NULL, SDL_MapRGB(s->format, frames & 255, 64, 128)); SDL_UpdateWindowSurface(w); }
		}
		SDL_Delay(16);
		frames++;
		if (SDL_GetTicks() - start >= last + 5000) { last += 5000; note(mode, last / 1000, frames); }
	}
	note(mode, seconds, frames);
	SDL_DestroyWindow(w);
	SDL_Quit();
	return 0;
}
