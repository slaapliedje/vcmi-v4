/* screen16: does SDL's OS3 driver open a 16-bit RGB565 screen when asked, and how long does
 * presenting a frame take?
 *   screen16 [depth]      (depth 16 or 32, default 16)
 * Sets the hint SDL_OS3_SCREEN_DEPTH, opens an 800x600 fullscreen window, prints the window
 * surface's pixel format, draws five vertical bars (red, green, blue, white, magenta $F81F),
 * presents 100 frames and prints the time per present, then holds the picture 4 s. ASCII only. */
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv)
{
	const char *depth = argc > 1 ? argv[1] : "16";
	SDL_SetHint("SDL_OS3_SCREEN_DEPTH", depth);
	if (SDL_Init(SDL_INIT_VIDEO) < 0)
	{
		printf("SDL_Init: %s\n", SDL_GetError());
		return 20;
	}
	SDL_Window *win = SDL_CreateWindow("screen16", 0, 0, 800, 600, SDL_WINDOW_FULLSCREEN);
	if (!win)
	{
		printf("SDL_CreateWindow: %s\n", SDL_GetError());
		return 20;
	}
	SDL_Surface *s = SDL_GetWindowSurface(win);
	if (!s)
	{
		printf("SDL_GetWindowSurface: %s\n", SDL_GetError());
		return 20;
	}
	printf("requested depth %s: surface %dx%d %s, %d bytes/pixel, pitch %d\n", depth, s->w, s->h,
		SDL_GetPixelFormatName(s->format->format), s->format->BytesPerPixel, s->pitch);

	const Uint32 colours[5] = {
		SDL_MapRGB(s->format, 255, 0, 0), SDL_MapRGB(s->format, 0, 255, 0), SDL_MapRGB(s->format, 0, 0, 255),
		SDL_MapRGB(s->format, 255, 255, 255), SDL_MapRGB(s->format, 255, 0, 255)};
	for (int i = 0; i < 5; i++)
	{
		SDL_Rect r = {i * 160, 0, 160, 600};
		SDL_FillRect(s, &r, colours[i]);
	}
	printf("magenta maps to %08lx\n", (unsigned long)colours[4]);

	Uint32 t0 = SDL_GetTicks();
	for (int i = 0; i < 100; i++)
		SDL_UpdateWindowSurface(win);
	Uint32 t1 = SDL_GetTicks();
	printf("100 presents: %lu ms, %.2f ms each\n", (unsigned long)(t1 - t0), (t1 - t0) / 100.0);

	SDL_Delay(4000);
	SDL_DestroyWindow(win);
	SDL_Quit();
	return 0;
}
