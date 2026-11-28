/* jointest: SDL_WaitThread from a task other than the creator, and SDL_DetachThread.
 *   jointest
 * Test 1: main creates "worker" (runs 0.5 s); a second thread "joiner" calls SDL_WaitThread(worker).
 *         Before the fix the joiner waited on a signal bit only main owned and hung forever.
 * Test 2: main detaches a thread that is still running, and one that has already ended.
 * Test 3: 40 create+join rounds from main (the old code used one of main's signal bits per thread).
 * Each step prints as it goes; a hang shows which one. ASCII only. */
#include <SDL.h>
#include <stdio.h>

static int SDLCALL worker(void *arg)
{
	SDL_Delay((Uint32)(size_t)arg);
	return 7;
}

static SDL_Thread *target;

static int SDLCALL joiner(void *arg)
{
	int st = -1;
	(void)arg;
	printf("joiner: waiting for worker\n");
	fflush(stdout);
	SDL_WaitThread(target, &st);
	printf("joiner: worker returned %d\n", st);
	fflush(stdout);
	return st == 7 ? 0 : 1;
}

int main(int argc, char **argv)
{
	int st = -1, i, bad = 0;
	(void)argc;
	(void)argv;
	if (SDL_Init(0) < 0)
	{
		printf("SDL_Init: %s\n", SDL_GetError());
		return 20;
	}
	target = SDL_CreateThread(worker, "worker", (void *)(size_t)500);
	SDL_Thread *j = SDL_CreateThread(joiner, "joiner", NULL);
	SDL_WaitThread(j, &st);
	printf("test 1 (join from another task): %s\n", st == 0 ? "ok" : "FAILED");
	bad |= st != 0;

	SDL_DetachThread(SDL_CreateThread(worker, "det-running", (void *)(size_t)300));
	SDL_Thread *e = SDL_CreateThread(worker, "det-ended", (void *)(size_t)0);
	SDL_Delay(200);
	SDL_DetachThread(e);
	SDL_Delay(500);
	printf("test 2 (detach running and ended): ok (no crash)\n");

	for (i = 0; i < 40; i++)
	{
		SDL_Thread *t = SDL_CreateThread(worker, "round", (void *)(size_t)0);
		if (!t)
		{
			printf("test 3: create failed at %d: %s\n", i, SDL_GetError());
			bad = 1;
			break;
		}
		st = -1;
		SDL_WaitThread(t, &st);
		if (st != 7)
		{
			printf("test 3: round %d returned %d\n", i, st);
			bad = 1;
			break;
		}
	}
	if (i == 40)
		printf("test 3 (40 create+join): ok\n");
	SDL_Quit();
	printf("%s\n", bad ? "FAILED" : "all ok");
	return bad ? 10 : 0;
}
