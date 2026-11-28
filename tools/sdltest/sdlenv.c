/* sdlenv: does SDL see AmigaDOS variables? SetEnv SDL_AUDIODRIVER none, then run:
   expect "SDL_Init(AUDIO) failed: Audio target 'none' not available". */
#include <SDL.h>
#include <stdio.h>
int main(int argc, char **argv)
{
	(void)argc; (void)argv;
	const char *v = SDL_getenv("SDL_AUDIODRIVER");
	printf("SDL_getenv(SDL_AUDIODRIVER) = %s\n", v ? v : "(null)");
	if (SDL_Init(SDL_INIT_AUDIO) < 0)
		printf("SDL_Init(AUDIO) failed: %s\n", SDL_GetError());
	else
	{
		printf("SDL_Init(AUDIO) ok, driver %s\n", SDL_GetCurrentAudioDriver());
		SDL_Quit();
	}
	return 0;
}
