// blittest: do the 8-bit to ARGB8888 blit loops in vcmi/clientsdl2/render/PaletteBlit.h give the
// same pixels as the code they replace?
//   blittest
// COLORKEY and OPAQUE are compared with SDL_BlitSurface (8-bit source with a palette, no blending,
// with and without a colour key); ALPHA with VCMI's previous per-pixel ColorPutter loop. Random
// palettes, alpha values 0/128/255/other, random destinations, odd sizes and pitches, 200 rounds
// each. Prints PASS/FAIL per mode. ASCII only.
#include "../../vcmi/clientsdl2/render/PaletteBlit.h"

#include <SDL.h>
#include <cstdio>
#include <cstring>

static uint32_t seed = 12345;
static uint32_t rnd()
{
	seed = seed * 1103515245u + 12345u;
	return seed >> 8;
}

static void randomPalette(SDL_Palette * pal, bool withAlpha)
{
	SDL_Color c[256];
	static const uint8_t alphas[] = {0, 128, 255, 255, 255, 64, 200};
	for(int i = 0; i < 256; i++)
	{
		c[i].r = rnd();
		c[i].g = rnd();
		c[i].b = rnd();
		c[i].a = withAlpha ? alphas[rnd() % 7] : rnd();
	}
	SDL_SetPaletteColors(pal, c, 0, 256);
}

static int compare(SDL_Surface * a, SDL_Surface * b, const char * what, int round)
{
	for(int y = 0; y < a->h; y++)
	{
		const uint32_t * pa = (const uint32_t *)((const uint8_t *)a->pixels + y * a->pitch);
		const uint32_t * pb = (const uint32_t *)((const uint8_t *)b->pixels + y * b->pitch);
		for(int x = 0; x < a->w; x++)
			if(pa[x] != pb[x])
			{
				printf("%s round %d: pixel %d,%d is %08lx, expected %08lx\n", what, round, x, y, (unsigned long)pa[x], (unsigned long)pb[x]);
				return 1;
			}
	}
	return 0;
}

int main()
{
	if(SDL_Init(0) < 0)
	{
		printf("SDL_Init: %s\n", SDL_GetError());
		return 20;
	}
	int fails[3] = {0, 0, 0};
	const char * names[3] = {"ALPHA", "COLORKEY", "OPAQUE"};

	for(int round = 0; round < 200; round++)
	{
		const int w = 1 + rnd() % 70;
		const int h = 1 + rnd() % 40;
		SDL_Surface * src = SDL_CreateRGBSurfaceWithFormat(0, w, h, 8, SDL_PIXELFORMAT_INDEX8);
		SDL_Surface * mine = SDL_CreateRGBSurfaceWithFormat(0, w + 3, h, 32, SDL_PIXELFORMAT_ARGB8888);
		SDL_Surface * ref = SDL_CreateRGBSurfaceWithFormat(0, w + 3, h, 32, SDL_PIXELFORMAT_ARGB8888);
		for(int y = 0; y < h; y++)
			for(int x = 0; x < w; x++)
				((uint8_t *)src->pixels)[y * src->pitch + x] = rnd();

		for(int mode = 0; mode < 3; mode++)
		{
			randomPalette(src->format->palette, mode == 0);
			for(int y = 0; y < h; y++)
				for(int x = 0; x < w + 3; x++)
				{
					const uint32_t v = (rnd() << 8) ^ rnd();
					((uint32_t *)((uint8_t *)mine->pixels + y * mine->pitch))[x] = v;
					((uint32_t *)((uint8_t *)ref->pixels + y * ref->pitch))[x] = v;
				}
			const SDL_Color * colors = src->format->palette->colors;
			const uint8_t key = rnd();

			if(mode == 0)
			{
				PaletteBlitDetail::blitPaletteRows<PaletteBlitDetail::PaletteBlit::ALPHA>((const uint8_t *)src->pixels, src->pitch, (uint8_t *)mine->pixels, mine->pitch, w, h, colors, 0);
				for(int y = 0; y < h; y++)
				{
					uint8_t * p = (uint8_t *)ref->pixels + y * ref->pitch;
					for(int x = 0; x < w; x++)
					{
						const SDL_Color & tbc = colors[((uint8_t *)src->pixels)[y * src->pitch + x]];
						ColorPutter<4>::PutColorAlphaSwitch(p, tbc.r, tbc.g, tbc.b, tbc.a);
						p += 4;
					}
				}
			}
			else
			{
				if(mode == 1)
				{
					SDL_SetColorKey(src, SDL_TRUE, key);
					PaletteBlitDetail::blitPaletteRows<PaletteBlitDetail::PaletteBlit::COLORKEY>((const uint8_t *)src->pixels, src->pitch, (uint8_t *)mine->pixels, mine->pitch, w, h, colors, key);
				}
				else
				{
					SDL_SetColorKey(src, SDL_FALSE, 0);
					PaletteBlitDetail::blitPaletteRows<PaletteBlitDetail::PaletteBlit::OPAQUE>((const uint8_t *)src->pixels, src->pitch, (uint8_t *)mine->pixels, mine->pitch, w, h, colors, 0);
				}
				SDL_SetSurfaceBlendMode(src, SDL_BLENDMODE_NONE);
				if(SDL_BlitSurface(src, nullptr, ref, nullptr) != 0)
				{
					printf("SDL_BlitSurface: %s\n", SDL_GetError());
					return 20;
				}
			}
			if(compare(mine, ref, names[mode], round) && fails[mode]++ > 5)
				break;
		}
		SDL_FreeSurface(src);
		SDL_FreeSurface(mine);
		SDL_FreeSurface(ref);
	}
	for(int mode = 0; mode < 3; mode++)
		printf("%s: %s\n", names[mode], fails[mode] ? "FAIL" : "PASS");
	SDL_Quit();
	return fails[0] + fails[1] + fails[2] ? 10 : 0;
}
