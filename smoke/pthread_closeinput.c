/* pthread_closeinput: the minimal example for the libpthread NP_CloseInput fix (deps/build-deps.sh pthread).
 * Build twice: with the toolchain library (-lpthread) and with -L../sysroot/lib -lpthread.
 * On ApolloOS R9.5 (core 12846) the toolchain one prints -1050152 -2100304 -3150456, the fixed one 0 0 0;
 * CoffinOS prints 0 0 0 with both. */
#include <proto/exec.h>
#include <proto/dos.h>
#include <pthread.h>
#include <stdio.h>
static void *f(void *a) { return a; }
int main(void)
{
	ULONG f0 = AvailMem(MEMF_ANY);
	for (int i = 0; i < 3; i++) {
		pthread_attr_t at; pthread_t t;
		pthread_attr_init(&at);
		pthread_attr_setstacksize(&at, 1024 * 1024);
		pthread_create(&t, &at, f, NULL);
		pthread_join(t, NULL);
		Delay(10); /* let the thread finish exiting */
		printf("%ld\n", (long)(AvailMem(MEMF_ANY) - f0));
	}
	return 0;
}
