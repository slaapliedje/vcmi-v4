#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
int main(void)
{
	write(1, "start\n", 6);
	void *p = malloc(100);
	write(1, "malloc ok\n", 10);
	free(p);
	printf("printf ok %p\n", p);
	return 0;
}
