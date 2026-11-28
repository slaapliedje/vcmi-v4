/* Diagnostic: counts C++ throws by type and throwing address, written to RAM:vcmithrows.txt at exit.
 * Linked only with -Wl,--wrap=__cxa_throw (the battle profile showed the unwinder at 1.5%). */
#include <stdio.h>
#include <stdlib.h>
#include <proto/exec.h>

#define SLOTS 64
static struct { void *caller; const char *type; unsigned long count; } slots[SLOTS];
static unsigned long overflow;
static int registered;

extern void __real___cxa_throw(void *obj, void *tinfo, void (*dest)(void *)) __attribute__((noreturn));

/* also called by the client when a test run is ended through RAM:vcmiquit: that exit path skips atexit */
void __vcmi_throwcount_dump(void)
{
	FILE *f = fopen("RAM:vcmithrows.txt", "w");
	int i, j;
	if(!f)
		return;
	for(i = 0; i < SLOTS && slots[i].caller; i++)
		for(j = i + 1; j < SLOTS && slots[j].caller; j++)
			if(slots[j].count > slots[i].count)
			{
				void *c = slots[i].caller; const char *t = slots[i].type; unsigned long n = slots[i].count;
				slots[i] = slots[j];
				slots[j].caller = c; slots[j].type = t; slots[j].count = n;
			}
	for(i = 0; i < SLOTS && slots[i].caller; i++)
		fprintf(f, "%8lu  %08lx  %s\n", slots[i].count, (unsigned long)slots[i].caller, slots[i].type ? slots[i].type : "?");
	fprintf(f, "%8lu  (other)\n", overflow);
	fclose(f);
}

void __wrap___cxa_throw(void *obj, void *tinfo, void (*dest)(void *))
{
	void *caller = __builtin_return_address(0);
	/* Itanium ABI std::type_info: vtable pointer, then the mangled name */
	const char *type = tinfo ? ((const char * const *)tinfo)[1] : 0;
	int i;

	Forbid();
	if(!registered)
	{
		registered = 1;
		atexit(__vcmi_throwcount_dump);
	}
	for(i = 0; i < SLOTS; i++)
	{
		if(slots[i].caller == caller || !slots[i].caller)
		{
			slots[i].caller = caller;
			slots[i].type = type;
			slots[i].count++;
			break;
		}
	}
	if(i == SLOTS)
		overflow++;
	Permit();

	__real___cxa_throw(obj, tinfo, dest);
}
