// sprite565test: checks vcmi/clientsdl2/render/Sprite565.cpp (the RGB565 sprite path) on the machine
// it runs on. Compiles that file itself, not a copy.
//   sprite565test
// 1. Row kernels: AMMX against C (only on a 68080) for the keyed colour copy and the 50%/25% shadow
//    passes, widths 1-67, destination word offsets 0-3, mask start pixel 0-3.
// 2. Whole draws: random 8-bit sprites (all alpha classes: 0, 255, black 128, black 64, others) and
//    colour-key sprites, random clipping, against a per-pixel reference written here from the rules.
// 3. Speed: a 96x128 sprite with shadow drawn 2000 times, AMMX and C row kernels.
// Prints PASS/FAIL per part. ASCII only.
#include "../../vcmi/clientsdl2/render/Sprite565.h"
#include "../../vcmi/lib/Rect.h"

#include <SDL.h>
#include <cstdio>
#include <cstring>
#include <ctime>

static uint32_t seed = 2026;
static uint32_t rnd()
{
	seed = seed * 1103515245u + 12345u;
	return seed >> 8;
}

static uint16_t ref565(const SDL_Color & c)
{
	uint16_t v = ((c.r & 0xF8) << 8) | ((c.g & 0xFC) << 3) | (c.b >> 3);
	return v == 0xF81F ? 0xF83F : v;
}
static uint16_t refHalf(uint16_t v) { return (v & 0xF7DE) >> 1; }
static uint16_t refQuarter(uint16_t v) { return refHalf(v) + ((v & 0xE79C) >> 2); }
static uint16_t refBlend(uint16_t d, const SDL_Color & c)
{
	int r = ((d >> 11) & 0x1F) << 3, g = ((d >> 5) & 0x3F) << 2, b = (d & 0x1F) << 3;
	r += ((c.r - r) * c.a) >> 8;
	g += ((c.g - g) * c.a) >> 8;
	b += ((c.b - b) * c.a) >> 8;
	return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
}

static int rowKernels()
{
	if(!Sprite565::hasAmmx())
	{
		printf("row kernels: no AMMX here, skipped\n");
		return 0;
	}
	int fails = 0;
	uint16_t src[80], dA[96], dC[96];
	uint8_t mask[24];
	for(int kind = 0; kind < 3; kind++)
		for(int w = 1; w <= 67; w++)
			for(int off = 0; off < 4; off++)
				for(int first = 0; first < (kind ? 4 : 1); first++)
					for(int round = 0; round < 6; round++)
					{
						for(int i = 0; i < 80; i++)
							src[i] = (rnd() & 3) ? (uint16_t)rnd() : 0xF81F;
						for(int i = 0; i < 24; i++)
						{
							uint8_t m = 0;
							for(int p = 0; p < 4; p++)
								if(rnd() & 1)
									m |= 0xC0 >> (p * 2);
							mask[i] = m;
						}
						for(int i = 0; i < 96; i++)
							dA[i] = dC[i] = (uint16_t)rnd();
						if(kind == 0)
						{
							Sprite565::colorRow(src, dA + 4 + off, w, true, true);
							Sprite565::colorRow(src, dC + 4 + off, w, true, false);
						}
						else
						{
							// AMMX only runs from mask pixel 0; other starts must give the C result too
							Sprite565::shadowRow(mask, first, dA + 4 + off, w, kind == 2, true);
							Sprite565::shadowRow(mask, first, dC + 4 + off, w, kind == 2, false);
						}
						if(memcmp(dA, dC, sizeof(dA)) && fails++ < 8)
						{
							int i = 0;
							while(dA[i] == dC[i])
								i++;
							printf("FAIL %s w=%d off=%d first=%d: word %d is %04x, C gives %04x\n", kind == 0 ? "colour" : kind == 1 ? "shadow50" : "shadow25",
								w, off, first, i - 4 - off, dA[i], dC[i]);
						}
					}
	printf("row kernels (AMMX vs C): %s\n", fails ? "FAIL" : "PASS");
	return fails;
}

static int wholeDraws()
{
	int fails = 0;
	static const uint8_t alphas[] = {0, 255, 255, 255, 128, 64, 200, 0};
	for(int round = 0; round < 300; round++)
	{
		const int w = 1 + rnd() % 60, h = 1 + rnd() % 40;
		const bool paletteAlpha = round & 1;
		SDL_Surface * src = SDL_CreateRGBSurfaceWithFormat(0, w, h, 8, SDL_PIXELFORMAT_INDEX8);
		SDL_Color pal[256];
		for(int i = 0; i < 256; i++)
		{
			const uint8_t a = alphas[rnd() % 8];
			const bool shadow = (a == 128 || a == 64) && (rnd() & 1);
			pal[i].r = shadow ? 0 : rnd();
			pal[i].g = shadow ? 0 : rnd();
			pal[i].b = shadow ? 0 : rnd();
			pal[i].a = a;
		}
		for(int y = 0; y < h; y++)
			for(int x = 0; x < w; x++)
				((uint8_t *)src->pixels)[y * src->pitch + x] = rnd();
		const int key = paletteAlpha ? -1 : (int)(rnd() & 0xFF);

		SDL_Surface * dA = SDL_CreateRGBSurfaceWithFormat(0, 90, 70, 16, SDL_PIXELFORMAT_RGB565);
		SDL_Surface * dR = SDL_CreateRGBSurfaceWithFormat(0, 90, 70, 16, SDL_PIXELFORMAT_RGB565);
		for(int y = 0; y < 70; y++)
			for(int x = 0; x < 90; x++)
			{
				const uint16_t v = rnd();
				((uint16_t *)((uint8_t *)dA->pixels + y * dA->pitch))[x] = v;
				((uint16_t *)((uint8_t *)dR->pixels + y * dR->pitch))[x] = v;
			}
		SDL_Rect clip = {(int)(rnd() % 20), (int)(rnd() % 15), 50 + (int)(rnd() % 40), 40 + (int)(rnd() % 30)};
		SDL_SetClipRect(dA, &clip);
		SDL_GetClipRect(dA, &clip);

		const int sx = rnd() % (w + 1) / 2, sy = rnd() % (h + 1) / 2;
		const Rect srcRect(sx, sy, w - sx, h - sy);
		const Point at((int)(rnd() % 80) - 10, (int)(rnd() % 60) - 10);

		Sprite565::Image img = Sprite565::convert(src, pal, paletteAlpha, key);
		Sprite565::draw(img, pal, srcRect, dA, at);

		// reference: every source pixel of srcRect whose destination lies inside the clip rectangle
		for(int y = sy; y < h; y++)
			for(int x = sx; x < w; x++)
			{
				const int dx = at.x + x - sx, dy = at.y + y - sy;
				if(dx < clip.x || dy < clip.y || dx >= clip.x + clip.w || dy >= clip.y + clip.h)
					continue;
				uint16_t & d = ((uint16_t *)((uint8_t *)dR->pixels + dy * dR->pitch))[dx];
				const uint8_t index = ((uint8_t *)src->pixels)[y * src->pitch + x];
				const SDL_Color & c = pal[index];
				const bool black = !c.r && !c.g && !c.b;
				if(!paletteAlpha)
				{
					if(index != key)
						d = ref565(c);
				}
				else if(c.a == 255)
					d = ref565(c);
				else if(c.a == 0)
					;
				else if(c.a == 128 && black)
					d = refHalf(d);
				else if(c.a == 64 && black)
					d = refQuarter(d);
				else
					d = refBlend(d, c);
			}
		for(int y = 0; y < 70; y++)
			if(memcmp((uint8_t *)dA->pixels + y * dA->pitch, (uint8_t *)dR->pixels + y * dR->pitch, 180))
			{
				if(fails++ < 8)
					printf("FAIL draw round %d (%dx%d, %s): row %d differs\n", round, w, h, paletteAlpha ? "alpha" : "key", y);
				break;
			}
		SDL_FreeSurface(src);
		SDL_FreeSurface(dA);
		SDL_FreeSurface(dR);
	}
	printf("whole draws (vs reference, %s kernels): %s\n", Sprite565::hasAmmx() ? "AMMX" : "C", fails ? "FAIL" : "PASS");
	return fails;
}

static void speed()
{
	static uint16_t frame[800 * 600];
	static uint16_t sprite[96 * 128];
	static uint8_t shadow[24 * 128];
	for(int i = 0; i < 96 * 128; i++)
		sprite[i] = (i % 96 < 20 || i % 96 > 76) ? 0xF81F : (uint16_t)rnd();
	for(int i = 0; i < 24 * 128; i++)
		shadow[i] = (i % 24 < 5) ? 0xFF : 0;
	for(int ammx = Sprite565::hasAmmx() ? 1 : 0; ammx >= 0; ammx--)
	{
		clock_t t0 = clock();
		for(int n = 0; n < 2000; n++)
			for(int y = 0; y < 128; y++)
			{
				uint16_t * out = frame + (y + (n % 400)) * 800 + (n % 600);
				Sprite565::shadowRow(shadow + y * 24, 0, out, 96, false, ammx);
				Sprite565::colorRow(sprite + y * 96, out, 96, true, ammx);
			}
		double s = (double)(clock() - t0) / CLOCKS_PER_SEC;
		printf("96x128 sprite with shadow, %s: %.1f us per draw\n", ammx ? "AMMX" : "C", s * 1e6 / 2000);
	}
}

int main()
{
	SDL_Init(0);
	int fails = rowKernels() + wholeDraws();
	speed();
	SDL_Quit();
	printf("%s\n", fails ? "FAILED" : "all ok");
	return fails ? 10 : 0;
}
