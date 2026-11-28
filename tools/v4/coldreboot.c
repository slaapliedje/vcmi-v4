/* coldreboot: reset the machine now, for when C:reboot waits forever on a hung program */
#include <proto/exec.h>
#include <proto/dos.h>
int main(void)
{
	Delay(5 * 50); /* let the file systems write back what they hold */
	ColdReboot();
	return 0;
}
